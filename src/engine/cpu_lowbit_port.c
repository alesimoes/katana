/* ---------- tipos de poucos bits fora do x86: C puro (referencia) e NEON (incluido por cpu_lowbit.c) ----------
   A mesma conta do caminho AVX2 de cpu_lowbit.c, com o mesmo resultado bit a bit:
   - os decodificadores escrevem os mesmos 256 inteiros de 16 bits (grade, sinal e escala inteira do sub-bloco);
   - o produto soma em 8 faixas de 32 bits: a faixa k recebe os pares (2k, 2k+1) de cada grupo de 16 pesos, como o
     madd do AVX2 (e o dpwssd do VNNI de 256 bits);
   - cada faixa vira float e entra no acumulador por multiplicacao e soma fundidas, na mesma ordem;
   - a soma final das 8 faixas segue a arvore do hsum256: (a0+a4 + a1+a5) + (a2+a6 + a3+a7).
   lbp_* e C puro: a referencia do teste de igualdade (katana lbtest) em qualquer maquina. lbn_* e NEON (AArch64):
   vmlal_s16 nos produtos, vmull_s8 e vqtbl1q_s8 na decodificacao. Nao ha produto de 16 bits de uma instrucao no NEON
   (o SDOT e de 8 bits e os pesos com a escala ja multiplicada nao cabem em 8).
   A referencia e compilada sem fast-math: a ordem das somas em float faz parte do resultado. */
#if defined(__GNUC__) && !defined(__clang__)
#define LBP_STRICT __attribute__((optimize("no-fast-math", "fp-contract=off")))
#else
#define LBP_STRICT
#endif
#if defined(__GNUC__)
#define LBP_UNUSED __attribute__((unused))
#define LBP_INL static inline __attribute__((always_inline))
#else
#define LBP_UNUSED
#define LBP_INL static inline
#endif
#if defined(__ARM_NEON) && defined(__aarch64__)
#define LBP_NEON 1
#else
#define LBP_NEON 0
#endif

/* 8 valores de grade (um byte cada, o primeiro no byte baixo de g), 8 bits de sinal e a escala inteira -> 8 int16 */
LBP_INL void lbp_put8(int16_t *w, uint64_t g, unsigned sg, int sc, const int simd) {
#if LBP_NEON
    if (simd) {
        const uint8x8_t bit = vcreate_u8(0x8040201008040201ULL);
        const int8x8_t v = vreinterpret_s8_u64(vcreate_u64(g));
        const uint8x8_t m = vtst_u8(vdup_n_u8((uint8_t)sg), bit);
        vst1q_s16(w, vmull_s8(vbsl_s8(m, vneg_s8(v), v), vdup_n_s8((int8_t)sc)));
        return;
    }
#else
    (void)simd;
#endif
    for (int j = 0; j < 8; j++) {
        const int v = (int8_t)(g >> (8 * j));
        w[j] = (int16_t)(((sg >> j) & 1 ? -v : v) * sc);
    }
}
/* 16 bytes de indices de 4 bits -> 32 int16: os 16 nibbles baixos e depois os 16 altos, pela tabela do IQ4, vezes a escala */
LBP_INL void lbp_nib32(int16_t *w, const uint8_t *q, int sc, const int simd) {
#if LBP_NEON
    if (simd) {
        const int8x16_t tbl = vld1q_s8(q_iq4nl_vals);
        const uint8x16_t v = vld1q_u8(q);
        const int8x16_t lo = vqtbl1q_s8(tbl, vandq_u8(v, vdupq_n_u8(15))), hi = vqtbl1q_s8(tbl, vshrq_n_u8(v, 4));
        const int16x8_t s = vdupq_n_s16((int16_t)sc);
        vst1q_s16(w, vmulq_s16(vmovl_s8(vget_low_s8(lo)), s)); vst1q_s16(w + 8, vmulq_s16(vmovl_high_s8(lo), s));
        vst1q_s16(w + 16, vmulq_s16(vmovl_s8(vget_low_s8(hi)), s)); vst1q_s16(w + 24, vmulq_s16(vmovl_high_s8(hi), s));
        return;
    }
#else
    (void)simd;
#endif
    for (int j = 0; j < 16; j++) {
        w[j] = (int16_t)(q_iq4nl_vals[q[j] & 15] * sc);
        w[j + 16] = (int16_t)(q_iq4nl_vals[q[j] >> 4] * sc);
    }
}

LBP_INL void lbp_iq2xxs(const uint8_t *src, int16_t *w, float *f, const int simd) {
    f[0] = h2f(src) * 0.125f;
    for (int ib = 0; ib < 8; ib++) {
        uint32_t a0, a1; memcpy(&a0, src + 2 + 8 * ib, 4); memcpy(&a1, src + 6 + 8 * ib, 4);
        const int sc = 2 * (int)(a1 >> 28) + 1;
        for (int k = 0; k < 4; k++)
            lbp_put8(w + 32 * ib + 8 * k, q_iq2xxs_grid[(a0 >> (8 * k)) & 255], q_ksigns[(a1 >> (7 * k)) & 127], sc, simd);
    }
}
LBP_INL void lbp_iq2xs(const uint8_t *src, int16_t *w, float *f, const int simd) {
    f[0] = h2f(src) * 0.125f;
    const uint8_t *scl = src + 66;
    for (int ib = 0; ib < 8; ib++) {
        uint16_t q[4]; memcpy(q, src + 2 + 8 * ib, 8);
        for (int k = 0; k < 4; k++)
            lbp_put8(w + 32 * ib + 8 * k, q_iq2xs_grid[q[k] & 511], q_ksigns[q[k] >> 9], 2 * (k < 2 ? scl[ib] & 15 : scl[ib] >> 4) + 1, simd);
    }
}
LBP_INL void lbp_iq2s(const uint8_t *src, int16_t *w, float *f, const int simd) {
    f[0] = h2f(src) * 0.125f;
    const uint8_t *qs = src + 2, *sgn = src + 34, *qh = src + 66, *scl = src + 74;
    for (int ib = 0; ib < 8; ib++, qs += 4, sgn += 4) {
        const uint32_t h = qh[ib];
        for (int k = 0; k < 4; k++)
            lbp_put8(w + 32 * ib + 8 * k, q_iq2s_grid[qs[k] | ((h << (8 - 2 * k)) & 0x300)], sgn[k], 2 * (k < 2 ? scl[ib] & 15 : scl[ib] >> 4) + 1, simd);
    }
}
LBP_INL void lbp_iq3xxs(const uint8_t *src, int16_t *w, float *f, const int simd) {
    f[0] = h2f(src) * 0.25f;
    const uint8_t *qs = src + 2, *ss = src + 66;
    for (int ib = 0; ib < 8; ib++, qs += 8) {
        uint32_t a; memcpy(&a, ss + 4 * ib, 4);
        const int sc = 2 * (int)(a >> 28) + 1;
        for (int k = 0; k < 4; k++)
            lbp_put8(w + 32 * ib + 8 * k, (uint64_t)q_iq3xxs_grid[qs[2 * k]] | ((uint64_t)q_iq3xxs_grid[qs[2 * k + 1]] << 32),
                     q_ksigns[(a >> (7 * k)) & 127], sc, simd);
    }
}
LBP_INL void lbp_iq3s(const uint8_t *src, int16_t *w, float *f, const int simd) {
    f[0] = h2f(src);
    const uint8_t *qs = src + 2, *qh = src + 66, *sgn = src + 74, *scl = src + 106;
    for (int g = 0; g < 8; g++) {
        const int p = g / 2, sc = 1 + 2 * (g & 1 ? scl[p] >> 4 : scl[p] & 15);
        for (int k = 0; k < 4; k++) {
            const unsigned i0 = qs[8 * g + 2 * k] | (((unsigned)qh[g] << (8 - 2 * k)) & 256);
            const unsigned i1 = qs[8 * g + 2 * k + 1] | (((unsigned)qh[g] << (7 - 2 * k)) & 256);
            lbp_put8(w + 32 * g + 8 * k, (uint64_t)q_iq3s_grid[i0] | ((uint64_t)q_iq3s_grid[i1] << 32), sgn[4 * g + k], sc, simd);
        }
    }
}
LBP_INL void lbp_iq4xs(const uint8_t *src, int16_t *w, float *f, const int simd) {
    f[0] = h2f(src);
    for (int ib = 0; ib < 8; ib++) lbp_nib32(w + 32 * ib, src + 8 + 16 * ib, iq4xs_scale(src, ib), simd);
}
LBP_INL void lbp_iq4nl(const uint8_t *src, int16_t *w, float *f, int n, const int simd) {
    for (int g = 0; g < n / 32; g++, src += 18) { f[g] = h2f(src); lbp_nib32(w + 32 * g, src + 2, 1, simd); }
}
/* Q2_0: 16 bytes = 64 elementos de 2 bits (0..3), valor = campo - 1 */
LBP_INL void lbp_q20(const uint8_t *src, int16_t *w, float *f, int n, const int simd) {
    for (int u = 0; u < n / 64; u++, src += 18) {
        f[2 * u] = f[2 * u + 1] = h2f(src);
#if LBP_NEON
        if (simd) {
            const uint8x16_t b = vld1q_u8(src + 2), m3 = vdupq_n_u8(3);
            /* os 4 campos de cada byte, depois intercalados de volta na ordem dos elementos */
            const uint8x16_t c0 = vandq_u8(b, m3), c1 = vandq_u8(vshrq_n_u8(b, 2), m3), c2 = vandq_u8(vshrq_n_u8(b, 4), m3), c3 = vshrq_n_u8(b, 6);
            const uint8x16x2_t e02 = vzipq_u8(c0, c2), e13 = vzipq_u8(c1, c3);
            const uint8x16x2_t lo = vzipq_u8(e02.val[0], e13.val[0]), hi = vzipq_u8(e02.val[1], e13.val[1]);
            const int16x8_t one = vdupq_n_s16(1);
            const uint8x16_t v[4] = { lo.val[0], lo.val[1], hi.val[0], hi.val[1] };
            for (int k = 0; k < 4; k++) {
                vst1q_s16(w + 64 * u + 16 * k, vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(v[k]))), one));
                vst1q_s16(w + 64 * u + 16 * k + 8, vsubq_s16(vreinterpretq_s16_u16(vmovl_high_u8(v[k])), one));
            }
            continue;
        }
#else
        (void)simd;
#endif
        for (int e = 0; e < 64; e++) w[64 * u + e] = (int16_t)(((src[2 + e / 4] >> (2 * (e % 4))) & 3) - 1);
    }
}

typedef void (*LbpDec)(const uint8_t *src, int16_t *w, float *f, int n);
typedef struct { uint32_t type; int unit, ub, fold; LbpDec dec, decn; } LbpT;      /* dec: C puro; decn: NEON (ou o mesmo C) */
#define LBP_DEC(NAME, CALL_C, CALL_N) \
    LBP_UNUSED static void lbp_dec_##NAME(const uint8_t *src, int16_t *w, float *f, int n) { (void)n; CALL_C; } \
    LBP_UNUSED static void lbn_dec_##NAME(const uint8_t *src, int16_t *w, float *f, int n) { (void)n; CALL_N; }
LBP_DEC(iq2xxs, lbp_iq2xxs(src, w, f, 0), lbp_iq2xxs(src, w, f, 1))
LBP_DEC(iq2xs, lbp_iq2xs(src, w, f, 0), lbp_iq2xs(src, w, f, 1))
LBP_DEC(iq2s, lbp_iq2s(src, w, f, 0), lbp_iq2s(src, w, f, 1))
LBP_DEC(iq3xxs, lbp_iq3xxs(src, w, f, 0), lbp_iq3xxs(src, w, f, 1))
LBP_DEC(iq3s, lbp_iq3s(src, w, f, 0), lbp_iq3s(src, w, f, 1))
LBP_DEC(iq4xs, lbp_iq4xs(src, w, f, 0), lbp_iq4xs(src, w, f, 1))
LBP_DEC(iq4nl, lbp_iq4nl(src, w, f, n, 0), lbp_iq4nl(src, w, f, n, 1))
LBP_DEC(q20, lbp_q20(src, w, f, n, 0), lbp_q20(src, w, f, n, 1))

LBP_UNUSED static const LbpT lbp_tab[] = {
    { T_IQ2_XXS, 256, 66, 1, lbp_dec_iq2xxs, lbn_dec_iq2xxs }, { T_IQ2_XS, 256, 74, 1, lbp_dec_iq2xs, lbn_dec_iq2xs },
    { T_IQ2_S, 256, 82, 1, lbp_dec_iq2s, lbn_dec_iq2s }, { T_IQ3_XXS, 256, 98, 1, lbp_dec_iq3xxs, lbn_dec_iq3xxs },
    { T_IQ3_S, 256, 110, 1, lbp_dec_iq3s, lbn_dec_iq3s }, { T_IQ4_XS, 256, 136, 1, lbp_dec_iq4xs, lbn_dec_iq4xs },
    { T_IQ4_NL, 32, 18, 0, lbp_dec_iq4nl, lbn_dec_iq4nl }, { T_Q2_0, 64, 18, 0, lbp_dec_q20, lbn_dec_q20 } };
LBP_UNUSED static const LbpT *lbp_by_type(uint32_t type) {
    for (size_t i = 0; i < sizeof lbp_tab / sizeof lbp_tab[0]; i++) if (lbp_tab[i].type == type) return &lbp_tab[i];
    return NULL;
}

/* ---- referencia em C puro: 8 faixas explicitas ---- */
LBP_STRICT LBP_UNUSED static float lbp_hsum8(const float *a) {
    volatile float l0 = a[0] + a[4], l1 = a[1] + a[5], l2 = a[2] + a[6], l3 = a[3] + a[7];
    volatile float s01 = l0 + l1, s23 = l2 + l3;
    return s01 + s23;
}
/* soma em p[8] os produtos de 32 pesos por 32 ativacoes: a faixa k recebe os pares (2k, 2k+1) dos dois grupos de 16 */
LBP_INL void lbp_dot32(int32_t *p, const int16_t *w, const int16_t *x) {
    for (int k = 0; k < 8; k++)
        p[k] += (int32_t)w[2 * k] * x[2 * k] + (int32_t)w[2 * k + 1] * x[2 * k + 1] +
                (int32_t)w[16 + 2 * k] * x[16 + 2 * k] + (int32_t)w[17 + 2 * k] * x[17 + 2 * k];
}
/* um trecho de ate 256 pesos ja decodificado (w, f) contra uma ativacao: atualiza as 8 faixas de acc */
LBP_STRICT LBP_UNUSED static void lbp_chunk(const int16_t *w, const float *f, int fold, const int16_t *x, float xsc, int n, float *acc) {
    if (fold) {
        int32_t p[8] = { 0 };
        const float s = f[0] * xsc;
        for (int g = 0; g < n; g += 32) lbp_dot32(p, w + g, x + g);
        for (int k = 0; k < 8; k++) acc[k] = fmaf((float)p[k], s, acc[k]);
    } else {
        float ba[8] = { 0 };
        for (int g = 0; g < n; g += 32) {
            int32_t p[8] = { 0 };
            lbp_dot32(p, w + g, x + g);
            for (int k = 0; k < 8; k++) ba[k] = fmaf((float)p[k], f[g / 32], ba[k]);
        }
        for (int k = 0; k < 8; k++) acc[k] = fmaf(ba[k], xsc, acc[k]);
    }
}
LBP_UNUSED static float lbp_row(const LbpT *T, const uint8_t *row, const XQ *q, int cols) {
    int16_t w[256]; float f[8], acc[8] = { 0 };
    for (int c = 0; c < cols; c += 256) {
        const int n = cols - c < 256 ? cols - c : 256;
        T->dec(row + (size_t)(c / T->unit) * T->ub, w, f, n);
        lbp_chunk(w, f, T->fold, q->q + c, q->xs[c >> 8], n, acc);
    }
    return lbp_hsum8(acc);
}
LBP_UNUSED static void lbp_row_b(const LbpT *T, const uint8_t *row, XQ *xqs, int t0, int t1, int cols, float *out) {
    int16_t w[256]; float f[8], acc[LB_MAXB][8];
    memset(acc, 0, sizeof acc);
    for (int c = 0; c < cols; c += 256) {
        const int n = cols - c < 256 ? cols - c : 256;
        T->dec(row + (size_t)(c / T->unit) * T->ub, w, f, n);
        for (int t = t0; t < t1; t++) lbp_chunk(w, f, T->fold, xqs[t].q + c, xqs[t].xs[c >> 8], n, acc[t - t0]);
    }
    for (int t = 0; t < t1 - t0; t++) out[t] = lbp_hsum8(acc[t]);
}

#if LBP_NEON
/* ---- NEON: as 8 faixas em dois vetores de 4; os produtos de cada grupo de 8 pesos ficam em dois acumuladores
   (elementos 0..3 e 4..7) e a soma dos pares vem no fim com vpaddq_s32 (soma inteira, a ordem nao muda o resultado) ---- */
typedef struct { int32x4_t a0, a1, b0, b1; } LbnP;
static inline void lbn_dot32(LbnP *p, const int16_t *w, const int16_t *x) {
    for (int h = 0; h < 32; h += 16) {
        const int16x8_t wa = vld1q_s16(w + h), wb = vld1q_s16(w + h + 8), xa = vld1q_s16(x + h), xb = vld1q_s16(x + h + 8);
        p->a0 = vmlal_s16(p->a0, vget_low_s16(wa), vget_low_s16(xa)); p->a1 = vmlal_high_s16(p->a1, wa, xa);
        p->b0 = vmlal_s16(p->b0, vget_low_s16(wb), vget_low_s16(xb)); p->b1 = vmlal_high_s16(p->b1, wb, xb);
    }
}
static inline float lbn_hsum(float32x4_t lo, float32x4_t hi) {
    const float32x4_t l = vaddq_f32(lo, hi), s = vpaddq_f32(l, l);     /* s = (l0+l1, l2+l3, ...) */
    return vgetq_lane_f32(s, 0) + vgetq_lane_f32(s, 1);
}
static inline void lbn_chunk(const int16_t *w, const float *f, int fold, const int16_t *x, float xsc, int n, float32x4_t *lo, float32x4_t *hi) {
    const int32x4_t z = vdupq_n_s32(0);
    if (fold) {
        LbnP p = { z, z, z, z };
        const float32x4_t s = vdupq_n_f32(f[0] * xsc);
        for (int g = 0; g < n; g += 32) lbn_dot32(&p, w + g, x + g);
        *lo = vfmaq_f32(*lo, vcvtq_f32_s32(vpaddq_s32(p.a0, p.a1)), s);
        *hi = vfmaq_f32(*hi, vcvtq_f32_s32(vpaddq_s32(p.b0, p.b1)), s);
    } else {
        float32x4_t bl = vdupq_n_f32(0.0f), bh = bl;
        for (int g = 0; g < n; g += 32) {
            LbnP p = { z, z, z, z };
            const float32x4_t s = vdupq_n_f32(f[g / 32]);
            lbn_dot32(&p, w + g, x + g);
            bl = vfmaq_f32(bl, vcvtq_f32_s32(vpaddq_s32(p.a0, p.a1)), s);
            bh = vfmaq_f32(bh, vcvtq_f32_s32(vpaddq_s32(p.b0, p.b1)), s);
        }
        const float32x4_t s = vdupq_n_f32(xsc);
        *lo = vfmaq_f32(*lo, bl, s); *hi = vfmaq_f32(*hi, bh, s);
    }
}
static float lbn_row(const LbpT *T, const uint8_t *row, const XQ *q, int cols) {
    int16_t w[256] __attribute__((aligned(64))); float f[8];
    float32x4_t lo = vdupq_n_f32(0.0f), hi = lo;
    for (int c = 0; c < cols; c += 256) {
        const int n = cols - c < 256 ? cols - c : 256;
        T->decn(row + (size_t)(c / T->unit) * T->ub, w, f, n);
        lbn_chunk(w, f, T->fold, q->q + c, q->xs[c >> 8], n, &lo, &hi);
    }
    return lbn_hsum(lo, hi);
}
static void lbn_row_b(const LbpT *T, const uint8_t *row, XQ *xqs, int t0, int t1, int cols, float *out) {
    int16_t w[256] __attribute__((aligned(64))); float f[8];
    float32x4_t lo[LB_MAXB], hi[LB_MAXB];
    for (int t = 0; t < t1 - t0; t++) lo[t] = hi[t] = vdupq_n_f32(0.0f);
    for (int c = 0; c < cols; c += 256) {
        const int n = cols - c < 256 ? cols - c : 256;
        T->decn(row + (size_t)(c / T->unit) * T->ub, w, f, n);
        for (int t = t0; t < t1; t++) lbn_chunk(w, f, T->fold, xqs[t].q + c, xqs[t].xs[c >> 8], n, &lo[t - t0], &hi[t - t0]);
    }
    for (int t = 0; t < t1 - t0; t++) out[t] = lbn_hsum(lo[t], hi[t]);
}
#endif
