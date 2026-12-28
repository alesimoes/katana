/* produtos em lote na CPU (mm_n) e os nucleos que o servem: cada linha de W e aberta uma vez e atende os B tokens.
   Nasceu no qwen4exp; serve qualquer modelo (o qwen35moe tambem passa por aqui) e os especialistas do qwen4exp usam os
   mesmos nucleos (q4_krow, q4_bf1/q4_bf2x4, mm_open). Fica antes do qwen4exp.c e do forward.c no TU. */
static void matmat(float *out, const Mat *W, const float *X, XQ *xqs, int *prepared, int B, int rows, int cols);
/* opcoes de velocidade (KATANA_Q4_OPT; mascaras alternadas pelo q4bench). Todas dao o mesmo resultado dentro do arredondamento:
   1 lotes grandes no prompt (KATANA_Q4_BATCH, padrao 256), 2 produtos em lote com a linha aberta uma vez tambem em Q4_K/Q5_K/Q6_K
   e BF16 em AVX-512, 4 DeltaNet por cabeca e por canal (todos os tokens do lote de uma vez), 8 trabalho serial por token repartido
   entre as threads, 16 especialistas em blocos com saida local, 32 leitura antecipada dos especialistas ainda nao tocados,
   64 Q2_0 e IQ4_NL em 8 bits (VBMI), 128 geracao com a placa (vk_qwen4exp.c), 8192 quentes enviados antes do roteamento (vk_moe_pre),
   16384 camada de atencao do lote sem leituras no meio (vk_q4att.c) */
enum { QO_BATCH = 1, QO_KERN = 2, QO_DN = 4, QO_PAR = 8, QO_EXP = 16, QO_AHEAD = 32, QO_K8 = 64, QO_GPU = 128, QO_GPUB = 256 /* prompt em lote com a placa */,
       /* partes do lote com a placa (q4bench/q4bdiff A/B): DeltaNet, nucleo da atencao, q4mv em lote, residual */
       QO_BDN = 512, QO_BATT = 1024, QO_BMV = 2048, QO_BRES = 4096, QO_PREHOT = 8192, QO_ACH = 16384, QO_ONE = 1 << 20 /* q4bench: prompt token a token */ };
static int q4_opt = -1;

/* ---- produtos em lote: cada linha e aberta uma vez e atende os B tokens ---- */
#ifdef __AVX2__
static float q4_dot_bf16(const uint8_t *row, const float *x, int n) {
    __m256 a0 = _mm256_setzero_ps(), a1 = _mm256_setzero_ps();
    int j = 0;
    for (; j + 16 <= n; j += 16) {
        const __m256i w = _mm256_loadu_si256((const __m256i *)(row + 2 * j));
        a0 = _mm256_fmadd_ps(_mm256_castsi256_ps(_mm256_slli_epi32(_mm256_cvtepu16_epi32(_mm256_castsi256_si128(w)), 16)), _mm256_loadu_ps(x + j), a0);
        a1 = _mm256_fmadd_ps(_mm256_castsi256_ps(_mm256_slli_epi32(_mm256_cvtepu16_epi32(_mm256_extracti128_si256(w, 1)), 16)), _mm256_loadu_ps(x + j + 8), a1);
    }
    a0 = _mm256_add_ps(a0, a1);
    __m128 lo = _mm_add_ps(_mm256_castps256_ps128(a0), _mm256_extractf128_ps(a0, 1));
    lo = _mm_hadd_ps(lo, lo); lo = _mm_hadd_ps(lo, lo);
    float s = _mm_cvtss_f32(lo);
    for (; j < n; j++) { uint16_t h; memcpy(&h, row + 2 * j, 2); s += bf16_to_f32(h) * x[j]; }
    return s;
}
#else
/* sem AVX2 (porte ARM, 2026-11-27): mesmo somatorio (linha em BF16 contra x em fp32), sem SIMD. */
static float q4_dot_bf16(const uint8_t *row, const float *x, int n) {
    float s = 0.0f;
    for (int j = 0; j < n; j++) { uint16_t h; memcpy(&h, row + 2 * j, 2); s += bf16_to_f32(h) * x[j]; }
    return s;
}
#endif
static void mm_prepare(XQ *xqs, const float *X, int B, int cols);
#if HAVE_LOWBIT
/* Q4_K, Q5_K e Q6_K abertos como nos tipos de poucos bits: 256 inteiros de 16 bits com a escala inteira do sub-bloco ja
   multiplicada e um fator so por bloco; o minimo (Q4_K, Q5_K) entra pela soma das ativacoes de cada 32 (xq.bs32).
   Limites: Q6_K 128 x 32 por produto, 16 produtos por faixa: abaixo de 2^31 com ativacao de 32512. */
static int q4_ktype(uint32_t t) { return t == T_Q4_K || t == T_Q5_K || t == T_Q6_K; }
static void q4_kdec(uint32_t type, const uint8_t *src, int16_t *w, float *f, float *fm, int *mn) {
    const __m256i m4 = _mm256_set1_epi8(15);
    *fm = 0.0f;
    if (type == T_Q6_K) {
        const __m256i m2 = _mm256_set1_epi8(3), o32 = _mm256_set1_epi8(32);
        const int8_t *sc = (const int8_t *)(src + 192);
        *f = h2f(src + 208);
        for (int c = 0; c < 2; c++, w += 128, sc += 8) {
            const __m256i a = _mm256_loadu_si256((const __m256i *)(src + 64 * c)), b = _mm256_loadu_si256((const __m256i *)(src + 64 * c + 32));
            const __m256i h = _mm256_loadu_si256((const __m256i *)(src + 128 + 32 * c));
#define Q4_HI(sh) _mm256_slli_epi16(_mm256_and_si256(_mm256_srli_epi16(h, sh), m2), 4)
            lb_store32(w, _mm256_sub_epi8(_mm256_or_si256(_mm256_and_si256(a, m4), Q4_HI(0)), o32), sc[0], sc[1]);
            lb_store32(w + 32, _mm256_sub_epi8(_mm256_or_si256(_mm256_and_si256(b, m4), Q4_HI(2)), o32), sc[2], sc[3]);
            lb_store32(w + 64, _mm256_sub_epi8(_mm256_or_si256(_mm256_and_si256(_mm256_srli_epi16(a, 4), m4), Q4_HI(4)), o32), sc[4], sc[5]);
            lb_store32(w + 96, _mm256_sub_epi8(_mm256_or_si256(_mm256_and_si256(_mm256_srli_epi16(b, 4), m4), Q4_HI(6)), o32), sc[6], sc[7]);
#undef Q4_HI
        }
        return;
    }
    const int five = type == T_Q5_K;
    *f = h2f(src); *fm = h2f(src + 2);
    for (int j = 0; j < 8; j += 2) {
        int s1, s2;
        k4_scale_min(j, src + 4, &s1, &mn[j]); k4_scale_min(j + 1, src + 4, &s2, &mn[j + 1]);
        const __m256i v = _mm256_loadu_si256((const __m256i *)(src + (five ? 48 : 16) + 16 * j));
        __m256i lo = _mm256_and_si256(v, m4), hi = _mm256_and_si256(_mm256_srli_epi16(v, 4), m4);
        if (five) {
            const __m256i h = _mm256_loadu_si256((const __m256i *)(src + 16)), one = _mm256_set1_epi8(1);
            lo = _mm256_or_si256(lo, _mm256_slli_epi16(_mm256_and_si256(_mm256_srli_epi16(h, j), one), 4));
            hi = _mm256_or_si256(hi, _mm256_slli_epi16(_mm256_and_si256(_mm256_srli_epi16(h, j + 1), one), 4));
        }
        lb_store32(w + 32 * j, lo, s1, s1);
        lb_store32(w + 32 * j + 32, hi, s2, s2);
    }
}
/* uma linha (tipos K ou de poucos bits) contra ate Q4_TB tokens: cada bloco de 256 pesos e aberto uma vez e passa por todos os
   tokens (a ativacao do bloco, 512 bytes por token, fica na L2); 4 tokens por vez. Mesmos inteiros do lb_row/dot_row */
#define Q4_TB 256
/* Q2_0 e IQ4_NL em 8 bits: o peso vira byte sem sinal (codigo 0..3; valor da tabela + 128) e a ativacao de 16 bits entra como
   alto*256 + baixo (xq.qh/ql): dois dpbusd por 64 pesos, sem abrir em 16 bits. O deslocamento sai pela soma das ativacoes (xq.bs16).
   O inteiro de cada grupo e o mesmo do caminho de 16 bits. So para ate 3 tokens: com mais, o de 16 bits (um produto so por token) ganha. */
#define Q4_VB __attribute__((target("avx2,fma,f16c,avx512f,avx512bw,avx512vl,avx512vnni,avx512vbmi")))
static int q4_vbmi(void) {
    static int v = -1;
    if (v < 0) { __builtin_cpu_init(); v = cpu_vnni && lb_mode() == 3 && __builtin_cpu_supports("avx512vbmi"); }
    return v;
}
Q4_VB static void q4_row8(uint32_t type, const uint8_t *row, const XQ *xqs, int n, int cols, float *out) {
    __m512 acc[Q4_TB];
    for (int t = 0; t < n; t++) acc[t] = _mm512_setzero_ps();
    const int nl = type == T_IQ4_NL;
    const __m512i sh2 = _mm512_set1_epi64(0x0E0C0A0806040200LL), m3 = _mm512_set1_epi8(3), m15 = _mm512_set1_epi8(15);
    const __m512i rep = _mm512_set_epi16(7, 7, 7, 7, 6, 6, 6, 6, 5, 5, 5, 5, 4, 4, 4, 4, 3, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1, 1, 0, 0, 0, 0);
    const __m512i tbl = _mm512_add_epi8(_mm512_broadcast_i32x4(_mm_loadu_si128((const __m128i *)q_iq4nl_vals)), _mm512_set1_epi8((char)128));
    const __m512i z = _mm512_setzero_si512();
    for (int c = 0; c < cols; c += 64) {
        __m512i w; __m512 f;
        if (nl) {
            const __m128i v0 = _mm_loadu_si128((const __m128i *)(row + 2)), v1 = _mm_loadu_si128((const __m128i *)(row + 20));
            const __m512i x = _mm512_inserti64x4(_mm512_castsi256_si512(_mm256_set_m128i(_mm_srli_epi16(v0, 4), v0)), _mm256_set_m128i(_mm_srli_epi16(v1, 4), v1), 1);
            w = _mm512_shuffle_epi8(tbl, _mm512_and_si512(x, m15));
            f = _mm512_mask_mov_ps(_mm512_set1_ps(h2f(row)), 0xFF00, _mm512_set1_ps(h2f(row + 18)));
            row += 36;
        } else {
            w = _mm512_and_si512(_mm512_multishift_epi64_epi8(sh2, _mm512_permutexvar_epi16(rep, _mm512_castsi128_si512(_mm_loadu_si128((const __m128i *)(row + 2))))), m3);
            f = _mm512_set1_ps(h2f(row));
            row += 18;
        }
        const int b = c >> 8, s = c >> 4;
        for (int t = 0; t < n; t++) {
            const XQ *x = xqs + t;
            __m512i p = _mm512_dpbusd_epi32(z, w, _mm512_loadu_si512((const void *)(x->qh + c)));
            p = _mm512_dpbusd_epi32(_mm512_slli_epi32(p, 8), w, _mm512_loadu_si512((const void *)(x->ql + c)));
            const int32_t *bs = x->bs16 + s;
            p = _mm512_sub_epi32(p, nl ? _mm512_mask_set1_epi32(_mm512_maskz_set1_epi32(1, 128 * (bs[0] + bs[1])), 0x100, 128 * (bs[2] + bs[3]))
                                       : _mm512_maskz_set1_epi32(1, bs[0] + bs[1] + bs[2] + bs[3]));
            acc[t] = _mm512_fmadd_ps(_mm512_cvtepi32_ps(p), _mm512_mul_ps(f, _mm512_set1_ps(x->xs[b])), acc[t]);
        }
    }
    for (int t = 0; t < n; t++) out[t] = _mm512_reduce_add_ps(acc[t]);
}
LB_512 static void q4_krow(const Mat *W, const uint8_t *row, const XQ *xqs, int n, int cols, float *out) {
    if (n <= 3 && (W->type == T_Q2_0 || (W->type == T_IQ4_NL && cols % 64 == 0)) && (q4_opt & QO_K8) && q4_vbmi()) { q4_row8(W->type, row, xqs, n, cols, out); return; }
    int16_t w[256] __attribute__((aligned(64)));
    __m512 acc[Q4_TB];
    float corr[Q4_TB], fs[8];
    const int kt = q4_ktype(W->type);
    const LbT *T = kt ? NULL : lb_by_type(W->type);
    const int unit = kt ? 256 : T->unit, fold = kt || T->fold;
    const size_t ub = kt ? (W->type == T_Q6_K ? 210 : W->type == T_Q5_K ? 176 : 144) : T->ub;
    for (int t = 0; t < n; t++) { acc[t] = _mm512_setzero_ps(); corr[t] = 0.0f; }
    for (int c = 0; c < cols; c += 256) {
        const int len = cols - c < 256 ? cols - c : 256, ng = len / 32, b = c >> 8;
        float fm = 0.0f; int mn[8];
        const uint8_t *src = row + (size_t)(c / unit) * ub;
        if (kt) q4_kdec(W->type, src, w, fs, &fm, mn); else T->dec5(src, w, fs, len);
        __m512i wv[8];
        for (int g = 0; g < ng; g++) wv[g] = _mm512_load_si512((const void *)(w + 32 * g));
        int t = 0;
        for (; t + 4 <= n; t += 4) {
            const XQ *x = xqs + t;
            const int16_t *x0 = x[0].q + c, *x1 = x[1].q + c, *x2 = x[2].q + c, *x3 = x[3].q + c;
#define Q4_X(p, g) _mm512_loadu_si512((const void *)((p) + 32 * (g)))
            if (fold) {
                __m512i p0 = _mm512_setzero_si512(), p1 = p0, p2 = p0, p3 = p0;
                for (int g = 0; g < ng; g++) {
                    p0 = _mm512_dpwssd_epi32(p0, wv[g], Q4_X(x0, g)); p1 = _mm512_dpwssd_epi32(p1, wv[g], Q4_X(x1, g));
                    p2 = _mm512_dpwssd_epi32(p2, wv[g], Q4_X(x2, g)); p3 = _mm512_dpwssd_epi32(p3, wv[g], Q4_X(x3, g));
                }
                acc[t] = _mm512_fmadd_ps(_mm512_cvtepi32_ps(p0), _mm512_set1_ps(fs[0] * x[0].xs[b]), acc[t]);
                acc[t + 1] = _mm512_fmadd_ps(_mm512_cvtepi32_ps(p1), _mm512_set1_ps(fs[0] * x[1].xs[b]), acc[t + 1]);
                acc[t + 2] = _mm512_fmadd_ps(_mm512_cvtepi32_ps(p2), _mm512_set1_ps(fs[0] * x[2].xs[b]), acc[t + 2]);
                acc[t + 3] = _mm512_fmadd_ps(_mm512_cvtepi32_ps(p3), _mm512_set1_ps(fs[0] * x[3].xs[b]), acc[t + 3]);
            } else {
                const __m512i z = _mm512_setzero_si512();
                __m512 b0 = _mm512_setzero_ps(), b1 = b0, b2 = b0, b3 = b0;
                for (int g = 0; g < ng; g++) {
                    const __m512 fg = _mm512_set1_ps(fs[g]);
                    b0 = _mm512_fmadd_ps(_mm512_cvtepi32_ps(_mm512_dpwssd_epi32(z, wv[g], Q4_X(x0, g))), fg, b0);
                    b1 = _mm512_fmadd_ps(_mm512_cvtepi32_ps(_mm512_dpwssd_epi32(z, wv[g], Q4_X(x1, g))), fg, b1);
                    b2 = _mm512_fmadd_ps(_mm512_cvtepi32_ps(_mm512_dpwssd_epi32(z, wv[g], Q4_X(x2, g))), fg, b2);
                    b3 = _mm512_fmadd_ps(_mm512_cvtepi32_ps(_mm512_dpwssd_epi32(z, wv[g], Q4_X(x3, g))), fg, b3);
                }
                acc[t] = _mm512_fmadd_ps(b0, _mm512_set1_ps(x[0].xs[b]), acc[t]);
                acc[t + 1] = _mm512_fmadd_ps(b1, _mm512_set1_ps(x[1].xs[b]), acc[t + 1]);
                acc[t + 2] = _mm512_fmadd_ps(b2, _mm512_set1_ps(x[2].xs[b]), acc[t + 2]);
                acc[t + 3] = _mm512_fmadd_ps(b3, _mm512_set1_ps(x[3].xs[b]), acc[t + 3]);
            }
        }
        for (; t < n; t++) {
            const XQ *x = xqs + t;
            if (fold) {
                __m512i p0 = _mm512_setzero_si512();
                for (int g = 0; g < ng; g++) p0 = _mm512_dpwssd_epi32(p0, wv[g], Q4_X(x->q + c, g));
                acc[t] = _mm512_fmadd_ps(_mm512_cvtepi32_ps(p0), _mm512_set1_ps(fs[0] * x->xs[b]), acc[t]);
            } else {
                __m512 b0 = _mm512_setzero_ps();
                for (int g = 0; g < ng; g++) b0 = _mm512_fmadd_ps(_mm512_cvtepi32_ps(_mm512_dpwssd_epi32(_mm512_setzero_si512(), wv[g], Q4_X(x->q + c, g))), _mm512_set1_ps(fs[g]), b0);
                acc[t] = _mm512_fmadd_ps(b0, _mm512_set1_ps(x->xs[b]), acc[t]);
            }
        }
#undef Q4_X
        if (fm != 0.0f)
            for (t = 0; t < n; t++) {
                int64_t sm = 0;
                for (int j = 0; j < 8; j++) sm += (int64_t)mn[j] * xqs[t].bs32[8 * b + j];
                corr[t] += fm * xqs[t].xs[b] * (float)sm;
            }
    }
    for (int t = 0; t < n; t++) out[t] = _mm512_reduce_add_ps(acc[t]) - corr[t];
}
static int q4_tile = 32;     /* tokens por ladrilho nos produtos densos (KATANA_Q4_TILE, no maximo Q4_TB) */
typedef struct { float *out; const Mat *W; XQ *xqs; int B, rows, cols; } Q4Kj;
static void q4_k_job(void *cx, int i0, int i1) {
    const Q4Kj *j = cx;
    float tmp[Q4_TB], loc[Q4_TB * 16];      /* 16 linhas por vez: uma linha de cache por token na gravacao */
    const int tb = q4_tile;
    for (int t0 = 0; t0 < j->B; t0 += tb) {
        const int n = j->B - t0 < tb ? j->B - t0 : tb;
        for (int i = i0; i < i1; i += 16) {
            const int nr = i1 - i < 16 ? i1 - i : 16;
            for (int k = 0; k < nr; k++) {
                q4_krow(j->W, j->W->q + (size_t)(i + k) * j->W->stride, j->xqs + t0, n, j->cols, tmp);
                for (int t = 0; t < n; t++) loc[16 * t + k] = tmp[t];
            }
            for (int t = 0; t < n; t++) memcpy(j->out + (size_t)(t0 + t) * j->rows + i, loc + 16 * t, nr * sizeof(float));
        }
    }
}
static int q4_kern_ok(const Mat *W) { return (q4_opt & QO_KERN) && lb_mode() == 3 && mat_int(W) && (q4_ktype(W->type) || lowbit_ok(W->type)); }
/* BF16: nt tokens (1 a 4) contra 2 linhas; a conversao da linha serve todos */
LB_512 static void q4_bf2x4(const uint8_t *r0, const uint8_t *r1, const float *x, size_t xs, int nt, int n, float *o0, float *o1) {
    __m512 a[4], b[4];
    for (int t = 0; t < nt; t++) a[t] = b[t] = _mm512_setzero_ps();
    int j = 0;
#define Q4_CV(p) _mm512_castsi512_ps(_mm512_slli_epi32(_mm512_cvtepu16_epi32(_mm256_loadu_si256((const __m256i *)(p))), 16))
    if (nt == 4)
        for (; j + 16 <= n; j += 16) {
            const __m512 w0 = Q4_CV(r0 + 2 * j), w1 = Q4_CV(r1 + 2 * j);
            const __m512 x0 = _mm512_loadu_ps(x + j), x1 = _mm512_loadu_ps(x + xs + j), x2 = _mm512_loadu_ps(x + 2 * xs + j), x3 = _mm512_loadu_ps(x + 3 * xs + j);
            a[0] = _mm512_fmadd_ps(w0, x0, a[0]); a[1] = _mm512_fmadd_ps(w0, x1, a[1]); a[2] = _mm512_fmadd_ps(w0, x2, a[2]); a[3] = _mm512_fmadd_ps(w0, x3, a[3]);
            b[0] = _mm512_fmadd_ps(w1, x0, b[0]); b[1] = _mm512_fmadd_ps(w1, x1, b[1]); b[2] = _mm512_fmadd_ps(w1, x2, b[2]); b[3] = _mm512_fmadd_ps(w1, x3, b[3]);
        }
    else
        for (; j + 16 <= n; j += 16) {
            const __m512 w0 = Q4_CV(r0 + 2 * j), w1 = Q4_CV(r1 + 2 * j);
            for (int t = 0; t < nt; t++) {
                const __m512 xv = _mm512_loadu_ps(x + t * xs + j);
                a[t] = _mm512_fmadd_ps(w0, xv, a[t]); b[t] = _mm512_fmadd_ps(w1, xv, b[t]);
            }
        }
    for (int t = 0; t < nt; t++) {
        o0[t] = _mm512_reduce_add_ps(a[t]); o1[t] = _mm512_reduce_add_ps(b[t]);
        for (int k = j; k < n; k++) {
            uint16_t h; memcpy(&h, r0 + 2 * k, 2); o0[t] += bf16_to_f32(h) * x[t * xs + k];
            memcpy(&h, r1 + 2 * k, 2); o1[t] += bf16_to_f32(h) * x[t * xs + k];
        }
    }
}
/* uma linha e um token: 4 acumuladores (a latencia do fma nao limita) */
LB_512 static float q4_bf1(const uint8_t *r, const float *x, int n) {
    __m512 a0 = _mm512_setzero_ps(), a1 = a0, a2 = a0, a3 = a0;
    int j = 0;
    for (; j + 64 <= n; j += 64) {
        a0 = _mm512_fmadd_ps(Q4_CV(r + 2 * j), _mm512_loadu_ps(x + j), a0); a1 = _mm512_fmadd_ps(Q4_CV(r + 2 * j + 32), _mm512_loadu_ps(x + j + 16), a1);
        a2 = _mm512_fmadd_ps(Q4_CV(r + 2 * j + 64), _mm512_loadu_ps(x + j + 32), a2); a3 = _mm512_fmadd_ps(Q4_CV(r + 2 * j + 96), _mm512_loadu_ps(x + j + 48), a3);
    }
    for (; j + 16 <= n; j += 16) a0 = _mm512_fmadd_ps(Q4_CV(r + 2 * j), _mm512_loadu_ps(x + j), a0);
    float s = _mm512_reduce_add_ps(_mm512_add_ps(_mm512_add_ps(a0, a1), _mm512_add_ps(a2, a3)));
    for (; j < n; j++) { uint16_t h; memcpy(&h, r + 2 * j, 2); s += bf16_to_f32(h) * x[j]; }
    return s;
}
#undef Q4_CV
/* Q8_0: nt tokens (1 a 4) contra 2 linhas, em float (o peso d*q e exato em float32; so muda a ordem da soma). n multiplo de 32 */
LB_512 static void q4_q82x4(const uint8_t *r0, const uint8_t *r1, const float *x, size_t xs, int nt, int n, float *o0, float *o1) {
    __m512 a[4], b[4];
    for (int t = 0; t < nt; t++) a[t] = b[t] = _mm512_setzero_ps();
#define Q4_C8(p) _mm512_cvtepi32_ps(_mm512_cvtepi8_epi32(_mm_loadu_si128((const __m128i *)(p))))
    for (int j = 0; j < n; j += 32, r0 += 34, r1 += 34) {
        const __m512 d0 = _mm512_set1_ps(h2f(r0)), d1 = _mm512_set1_ps(h2f(r1));
        const __m512 w00 = _mm512_mul_ps(Q4_C8(r0 + 2), d0), w01 = _mm512_mul_ps(Q4_C8(r0 + 18), d0);
        const __m512 w10 = _mm512_mul_ps(Q4_C8(r1 + 2), d1), w11 = _mm512_mul_ps(Q4_C8(r1 + 18), d1);
        for (int t = 0; t < nt; t++) {
            const __m512 x0 = _mm512_loadu_ps(x + t * xs + j), x1 = _mm512_loadu_ps(x + t * xs + j + 16);
            a[t] = _mm512_fmadd_ps(w01, x1, _mm512_fmadd_ps(w00, x0, a[t]));
            b[t] = _mm512_fmadd_ps(w11, x1, _mm512_fmadd_ps(w10, x0, b[t]));
        }
    }
#undef Q4_C8
    for (int t = 0; t < nt; t++) { o0[t] = _mm512_reduce_add_ps(a[t]); o1[t] = _mm512_reduce_add_ps(b[t]); }
}
typedef struct { float *out; const Mat *W; const float *X; int B, rows, cols; } Q4Bj;
static void q4_bf_job(void *cx, int i0, int i1) {
    const Q4Bj *j = cx;
    float o0[4], o1[4];
    if (j->B == 1) { for (int i = i0; i < i1; i++) j->out[i] = q4_bf1(j->W->q + (size_t)i * j->W->stride, j->X, j->cols); return; }
    for (int t = 0; t < j->B; t += 4) {
        const int nt = j->B - t < 4 ? j->B - t : 4;
        for (int i = i0; i < i1; i += 2) {
            const int i2 = i + 1 < i1 ? i + 1 : i;
            if (j->W->type == T_Q8_0) q4_q82x4(j->W->q + (size_t)i * j->W->stride, j->W->q + (size_t)i2 * j->W->stride, j->X + (size_t)t * j->cols, j->cols, nt, j->cols, o0, o1);
            else q4_bf2x4(j->W->q + (size_t)i * j->W->stride, j->W->q + (size_t)i2 * j->W->stride, j->X + (size_t)t * j->cols, j->cols, nt, j->cols, o0, o1);
            for (int k = 0; k < nt; k++) { j->out[(size_t)(t + k) * j->rows + i] = o0[k]; j->out[(size_t)(t + k) * j->rows + i2] = o1[k]; }
        }
    }
}
#else
static int q4_kern_ok(const Mat *W) { (void)W; return 0; }
#define Q4_TB LB_MAXB
#endif
static __thread float *q4_row; static __thread int q4_rcap;
/* linha r de W em float: a propria (float32) ou aberta na memoria da thread */
static const float *mm_open(const Mat *W, size_t r, int cols) {
    if (W->f) return W->f + r * cols;
    if (q4_rcap < cols) { free(q4_row); q4_row = xalloc(cols, sizeof(float)); q4_rcap = cols; }
    dequant(W->type, W->q + r * W->stride, q4_row, cols);
    return q4_row;
}
typedef struct { float *out; const Mat *W; const float *X; int B, rows, cols; } Q4Mm;
static void q4_mm_job(void *cx, int i0, int i1) {
    const Q4Mm *j = cx;
    for (int i = i0; i < i1; i++) {
        if (j->W->q && j->W->type == T_BF16) {
            for (int t = 0; t < j->B; t++) j->out[(size_t)t * j->rows + i] = q4_dot_bf16(j->W->q + (size_t)i * j->W->stride, j->X + (size_t)t * j->cols, j->cols);
            continue;
        }
        const float *w = mm_open(j->W, i, j->cols);
        for (int t = 0; t < j->B; t++) j->out[(size_t)t * j->rows + i] = dot(w, j->X + (size_t)t * j->cols, j->cols);
    }
}
/* out [B][rows] = W X [B][cols]: produto em lote de qualquer modelo. Q4_K/Q5_K/Q6_K e tipos de poucos bits em ladrilhos
   (AVX-512), BF16 e Q8_0 com a linha convertida uma vez, outros tipos inteiros pelo matmat (fallback), float pela linha aberta.
   xqs e prep como no matmat */
static void mm_n(float *out, const Mat *W, const float *X, XQ *xqs, int *prep, int B, int rows, int cols) {
    int chunk = rows / (pool.n * 8 + 1), minc = 32768 / ((long)cols * B) + 1;
#if HAVE_LOWBIT
    if (q4_kern_ok(W) && (B > 1 || !q4_ktype(W->type)) && !cpu_exact) {      /* um token: o produto VNNI dos tipos K e mais rapido */
        if (!*prep) { mm_prepare(xqs, X, B, cols); *prep = 1; }
        Q4Kj k = { out, W, xqs, B, rows, cols };
        if (chunk > 64) chunk = 64;
        pool_for(q4_k_job, &k, rows, chunk > minc ? chunk : minc);
        if (W->lr) lr_cpu(out, W->lr, X, B, rows, cols);      /* adaptador da especializacao: o matmat soma o dele, os nucleos daqui nao */
        return;
    }
    /* BF16 (qualquer lote) e Q8_0 (lote; no x86 o produto inteiro nao o liga, a linha seguiria aberta por token) em float */
    if ((q4_opt & QO_KERN) && W->q && (W->type == T_BF16 || (W->type == T_Q8_0 && B > 1 && cols % 32 == 0)) && lb_mode() == 3 && !cpu_exact) {
        Q4Bj k = { out, W, X, B, rows, cols };
        const int lim = 524288 / (int)(W->type == T_Q8_0 ? (size_t)cols / 32 * 34 : (size_t)cols * 2) + 1;        /* linhas por bloco: cabem na L2 enquanto os tokens passam */
        if (chunk > lim) chunk = lim;
        if (chunk < minc) chunk = minc;
        pool_for(q4_bf_job, &k, rows, (chunk + 1) & ~1);
        if (W->lr) lr_cpu(out, W->lr, X, B, rows, cols);
        return;
    }
#endif
    if (mat_int(W)) { matmat(out, W, X, xqs, prep, B, rows, cols); return; }
    Q4Mm j = { out, W, X, B, rows, cols };
    pool_for(q4_mm_job, &j, rows, chunk > minc ? chunk : minc);
    if (W->lr) lr_cpu(out, W->lr, X, B, rows, cols);
}

/* produto do laco de camadas em lote: com qd (modo hibrido: qwen35 denso, qwen4exp com a placa) a matriz que esta na VRAM
   num formato do produto em lote vai pelo qd_mul, com a entrada subida uma vez (qd_in) para todos os produtos dela; as
   outras, e tudo sem qd, pelo mm_n da CPU. prep: bit 0 = entrada ja quantizada em xqs (mm_n), bit 1 = entrada ja na
   placa; quem chama zera prep quando a entrada muda */
/* produto em lote na placa para as matrizes fora do formato do qd_mul (qwen4exp: as do q4mv, poucas linhas); 1 = feito */
static int (*ln_mul_alt)(float *out, const Mat *W, const float *X, int B, int rows, int cols);
static void ln_mul(int qd, float *out, const Mat *W, const float *X, XQ *xqs, int *prep, int B, int rows, int cols) {
    if (qd && B <= vkqd.P && qd_gpu_ok(W, rows, cols)) {
        if (!(*prep & 2)) { qd_in(X, cols); *prep |= 2; }
        qd_mul(out, W, B, rows);
        return;
    }
    if (qd && ln_mul_alt && ln_mul_alt(out, W, X, B, rows, cols)) return;
    int p = *prep & 1;
    mm_n(out, W, X, xqs, &p, B, rows, cols);
    *prep = (*prep & 2) | (p != 0);
}
/* ln_mul em duas partes, para a CPU trabalhar enquanto a placa faz o produto: ln_mul_send devolve 1 se o produto foi
   despachado para a placa (o resultado vem com ln_mul_recv; ate la os outros produtos vao com qd = 0) e 0 se ja saiu
   pela CPU */
static int ln_mul_send(int qd, float *out, const Mat *W, const float *X, XQ *xqs, int *prep, int B, int rows, int cols) {
    if (qd && B <= vkqd.P && qd_gpu_ok(W, rows, cols)) {
        if (!(*prep & 2)) { qd_in(X, cols); *prep |= 2; }
        qd_mul_send(W, B, rows);
        return 1;
    }
    ln_mul(0, out, W, X, xqs, prep, B, rows, cols);
    return 0;
}
static void ln_mul_recv(int sent, float *out, int B, int rows) { if (sent) qd_mul_recv(out, B, rows); }
