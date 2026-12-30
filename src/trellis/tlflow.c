/* ============================ trellis: transformador de fluxo e amostrador (CPU) ===============================
 * O gerador de objetos 3D (docs/trellis.md) usa o mesmo transformador em tres lugares: a estrutura (grade densa 16^3 de 8 canais),
 * o latente de forma e o latente de material (voxels esparsos, 32 canais; o de material recebe o de forma colado na entrada).
 * Como o lote e 1, "esparso" aqui e so uma lista de fichas com coordenadas inteiras (x, y, z): a conta e a mesma do caso denso,
 * cuja ficha i tem as coordenadas (i / R^2, i / R % R, i % R).
 *
 * Um bloco (dim 1536, 12 cabecas de 128, 30 blocos no modelo de verdade; tudo lido das formas dos pesos):
 *   mods = blocks.b.modulation + mod(t)                    6 vetores: desloca, escala e portao da atencao; os mesmos do MLP
 *   h += portao * to_out( atencao( rms(q), rms(k), v ) )   entrada LN(h) * (1 + escala) + desloca; q e k giram pelo RoPE 3D
 *   h += to_out( atencao cruzada com a imagem )            entrada LN(h) com ganho e vies (norm2); q e k com rms, sem RoPE
 *   h += portao * mlp( LN(h) * (1 + escala) + desloca )    GELU na forma com tanh
 * rms(x) = x / max(|x|, 1e-12) * gamma[cabeca] * sqrt(128).  RoPE: 21 frequencias por eixo (1 / 10000^(j/21)), angulo = coordenada
 * * frequencia, pares (2k, 2k+1); o par que sobra (64 - 63) nao gira. mod(t) = adaLN( silu( mlp( senoidal(t, 256) ) ) ), t em [0, 1000].
 * Saida: out_layer( LN(h) ) com eps 1e-5 (as normas de dentro dos blocos usam 1e-6).
 *
 * Com placa NVIDIA a rede inteira roda nela (tlc_flow, tlflow_cu.c); nas outras placas, pelo Vulkan (tlfv_flow, tlflow_vk.c). O que esta
 * aqui e a CPU: a referencia e a reserva para quando nao ha placa ou ela falha. Os produtos com os pesos sao os do FLUX (fxd_lin, render/fxdit.c); a atencao e a simples.
 *
 * Estado: confere com a referencia em numpy (tools/trellis/tiny_ref.py) em modelos minusculos de pesos aleatorios, denso e esparso,
 * e o amostrador tambem. Com os pesos de verdade nada foi rodado. */

typedef struct { FxDit F; int dim, heads, hd, nblk, inc, outc, cond, mlp, res; } TlFlow;
typedef struct { float *mod, *emb, *blk0; } TlfProbe;      /* destinos opcionais: [6 dim], [n][dim], [n][dim] */

static int tlc_flow(const TlFlow *M, const float *x, const int *coords, int n, float t, const float *cond, int m, float *out, const TlfProbe *pr);      /* tlflow_cu.c */
static void tlc_release(void);
static int tlfv_flow(const TlFlow *M, const float *x, const int *coords, int n, float t, const float *cond, int m, float *out, const TlfProbe *pr);      /* tlflow_vk.c */
static void tlfv_release(void);

/* ---------- pecas comuns do modulo ---------- */
static const SdgInfo *tl_t(const SdgFile *g, const char *fmt, ...) {
    char nm[200]; va_list ap; va_start(ap, fmt); vsnprintf(nm, sizeof nm, fmt, ap); va_end(ap);
    const SdgInfo *t = sdg_find(g, nm);
    if (!t) fprintf(stderr, "trellis: tensor %s nao existe no GGUF\n", nm);
    return t;
}
/* tensor pequeno inteiro em float (memoria nova); NULL se falta ou se nao tem n valores */
static float *tl_vec(const SdgFile *g, uint64_t n, const char *fmt, ...) {
    char nm[200]; va_list ap; va_start(ap, fmt); vsnprintf(nm, sizeof nm, fmt, ap); va_end(ap);
    uint64_t got = 0; float *f = sdg_floats(g, nm, &got);
    if (f && got != n) { fprintf(stderr, "trellis: tensor %s tem %llu valores, esperado %llu\n", nm, (unsigned long long)got, (unsigned long long)n); free(f); return NULL; }
    return f;
}
/* Y[n][saida] = X[n][entrada] W^T + vies; <base>.weight e, se bias, <base>.bias. Confere a largura da entrada. 1 = ok */
static int tl_lin(const FxDit *F, float *Y, const float *X, int n, int in, int bias, const char *fmt, ...) {
    char base[180]; va_list ap; va_start(ap, fmt); vsnprintf(base, sizeof base, fmt, ap); va_end(ap);
    const SdgInfo *w = tl_t(&F->g, "%s.weight", base);
    if (!w) return 0;
    if (w->nd != 2 || (int)w->dim[0] != in) { fprintf(stderr, "trellis: %s.weight com forma inesperada (entrada %d)\n", base, in); return 0; }
    fxd_lin(F, Y, X, n, w);
    if (!bias) return 1;
    const int out = (int)w->dim[1];
    float *b = tl_vec(&F->g, (uint64_t)out, "%s.bias", base);
    if (!b) return 0;
    for (int r = 0; r < n; r++) { float *y = Y + (size_t)r * out; for (int i = 0; i < out; i++) y[i] += b[i]; }
    free(b);
    return 1;
}
/* norma de camada por linha de d valores, com eps dado; w e b (ganho e vies) podem ser NULL; silu = 1 aplica SiLU depois. Y pode ser X */
typedef struct { float *Y; const float *X, *w, *b; int d, silu; double eps; } TlLn;
static void tl_ln_job(void *cx, int r0, int r1) {
    const TlLn *j = cx; const int d = j->d;
    for (int r = r0; r < r1; r++) {
        const float *x = j->X + (size_t)r * d; float *y = j->Y + (size_t)r * d;
        double s = 0, s2 = 0;
        for (int i = 0; i < d; i++) { s += x[i]; s2 += (double)x[i] * x[i]; }
        const double mean = s / d, var = s2 / d - mean * mean;
        const float m = (float)mean, inv = (float)(1.0 / sqrt((var > 0 ? var : 0) + j->eps));
        for (int i = 0; i < d; i++) {
            float v = (x[i] - m) * inv;
            if (j->w) v = v * j->w[i] + j->b[i];
            if (j->silu) v = v / (1.0f + expf(-v));
            y[i] = v;
        }
    }
}
static void tl_ln(float *Y, const float *X, int n, int d, double eps, const float *w, const float *b, int silu) {
    TlLn j = { Y, X, w, b, d, silu, eps }; pool_for(tl_ln_job, &j, n, 8);
}

/* atencao: Q [n] linhas de passo ldq, K e V [m] linhas de passo ldk e ldv, cada uma com nh cabecas de hd lado a lado; O [n][nh*hd] */
typedef struct { const float *Q, *K, *V; float *O; int n, m, nh, hd; size_t ldq, ldk, ldv; } TlAtt;
static void tl_att_job(void *cx, int i0, int i1) {
    const TlAtt *j = cx; const int n = j->n, m = j->m, hd = j->hd;
    float *sc = xalloc((size_t)m, 4);
    const float scale = 1.0f / sqrtf((float)hd);
    for (int i = i0; i < i1; i++) {                          /* i = cabeca * n + consulta */
        const int h = i / n, q = i % n;
        const float *qv = j->Q + (size_t)q * j->ldq + (size_t)h * hd;
        float mx = -1e30f;
        for (int k = 0; k < m; k++) {
            const float *kv = j->K + (size_t)k * j->ldk + (size_t)h * hd;
            float s = 0; for (int d = 0; d < hd; d++) s += qv[d] * kv[d];
            sc[k] = s * scale; if (sc[k] > mx) mx = sc[k];
        }
        double den = 0; for (int k = 0; k < m; k++) { sc[k] = expf(sc[k] - mx); den += sc[k]; }
        const float inv = (float)(1.0 / den);
        float *o = j->O + ((size_t)q * j->nh + (size_t)h) * hd;
        for (int d = 0; d < hd; d++) o[d] = 0;
        for (int k = 0; k < m; k++) {
            const float w = sc[k] * inv; const float *vv = j->V + (size_t)k * j->ldv + (size_t)h * hd;
            for (int d = 0; d < hd; d++) o[d] += w * vv[d];
        }
    }
    free(sc);
}
static void tl_attention(float *O, const float *Q, size_t ldq, const float *K, size_t ldk, const float *V, size_t ldv, int n, int m, int nh, int hd) {
    TlAtt j = { Q, K, V, O, n, m, nh, hd, ldq, ldk, ldv }; pool_for(tl_att_job, &j, n * nh, 4);
}

/* ---------- pecas do fluxo ---------- */
/* rms por cabeca (gamma [nh][hd]) e, se cs != NULL, o giro do RoPE: X [n] linhas de passo ld, no lugar */
typedef struct { float *X; const float *gamma, *cs, *sn; int nh, hd; size_t ld; } TlfQk;
static void tlf_qk_job(void *cx, int i0, int i1) {
    const TlfQk *j = cx; const int hd = j->hd; const float root = sqrtf((float)hd);
    for (int i = i0; i < i1; i++) {                          /* i = ficha * nh + cabeca */
        const int tok = i / j->nh, h = i % j->nh;
        float *x = j->X + (size_t)tok * j->ld + (size_t)h * hd;
        const float *g = j->gamma + (size_t)h * hd;
        double s = 0; for (int k = 0; k < hd; k++) s += (double)x[k] * x[k];
        double nrm = sqrt(s); if (nrm < 1e-12) nrm = 1e-12;
        const float inv = (float)(1.0 / nrm) * root;
        for (int k = 0; k < hd; k++) x[k] = x[k] * inv * g[k];
        if (!j->cs) continue;
        const float *c = j->cs + (size_t)tok * (hd / 2), *sn = j->sn + (size_t)tok * (hd / 2);
        for (int k = 0; k < hd / 2; k++) { const float a = x[2 * k], b = x[2 * k + 1]; x[2 * k] = a * c[k] - b * sn[k]; x[2 * k + 1] = a * sn[k] + b * c[k]; }
    }
}
static void tlf_qk(float *X, size_t ld, int n, int nh, int hd, const float *gamma, const float *cs, const float *sn) {
    TlfQk j = { X, gamma, cs, sn, nh, hd, ld }; pool_for(tlf_qk_job, &j, n * nh, 16);
}
/* tabelas cos/sin [n][hd/2] das coordenadas [n][3] */
static void tlf_rope_table(float *cs, float *sn, const int *coords, int n, int hd) {
    const int fd = hd / 2 / 3, half = hd / 2;
    for (int i = 0; i < n; i++) {
        float *c = cs + (size_t)i * half, *s = sn + (size_t)i * half;
        for (int k = 0; k < half; k++) { c[k] = 1.0f; s[k] = 0.0f; }
        for (int a = 0; a < 3; a++)
            for (int k = 0; k < fd; k++) {
                const double ang = (double)coords[(size_t)i * 3 + a] / pow(10000.0, (double)k / (double)fd);
                c[a * fd + k] = (float)cos(ang); s[a * fd + k] = (float)sin(ang);
            }
    }
}
static float tlf_gelu(float v) { return 0.5f * v * (1.0f + tanhf(0.7978845608f * (v + 0.044715f * v * v * v))); }
typedef struct { float *X; size_t n; } TlfAct;
static void tlf_gelu_job(void *cx, int r0, int r1) { const TlfAct *j = cx; for (size_t i = (size_t)r0 * 4096; i < (size_t)r1 * 4096 && i < j->n; i++) j->X[i] = tlf_gelu(j->X[i]); }

static int tlf_open(TlFlow *M, const char *path) {
    memset(M, 0, sizeof *M);
    if (!fxd_open(&M->F, path)) return 0;
    const SdgFile *g = &M->F.g;
    const SdgInfo *in = sdg_find(g, "input_layer.weight"), *out = sdg_find(g, "out_layer.weight"), *gm = sdg_find(g, "blocks.0.self_attn.q_rms_norm.gamma");
    const SdgInfo *kv = sdg_find(g, "blocks.0.cross_attn.to_kv.weight"), *up = sdg_find(g, "blocks.0.mlp.mlp.0.weight"), *te = sdg_find(g, "t_embedder.mlp.0.weight");
    if (!in || !out || !gm || !kv || !up || !te || in->nd != 2 || gm->nd != 2 || !sdg_find(g, "adaLN_modulation.1.weight") || !sdg_find(g, "blocks.0.modulation")) {
        fprintf(stderr, "trellis: %s nao e um transformador de fluxo com modulacao partilhada e rms em q/k (faltam tensores)\n", path); return 0;
    }
    M->inc = (int)in->dim[0]; M->dim = (int)in->dim[1]; M->outc = (int)out->dim[1];
    M->hd = (int)gm->dim[0]; M->heads = (int)gm->dim[1]; M->cond = (int)kv->dim[0]; M->mlp = (int)up->dim[1];
    if (M->hd < 6 || M->hd % 2 || M->heads * M->hd != M->dim || (int)te->dim[0] != 256) { fprintf(stderr, "trellis: %s: cabecas %d x %d nao fecham com dim %d, ou passo com largura diferente de 256\n", path, M->heads, M->hd, M->dim); return 0; }
    while (M->nblk < 512) { char nm[80]; snprintf(nm, sizeof nm, "blocks.%d.modulation", M->nblk); if (!sdg_find(g, nm)) break; M->nblk++; }
    M->res = (int)sdg_kv_u32(g, "trellis.resolution", 0);
    return 1;
}

/* fecha o modelo: solta os paineis da CPU e os pesos da placa (o arquivo mapeado fica; e do processo) */
static void tlf_close(TlFlow *M) { (void)M; fxd_wdrop(); tlc_release(); tlfv_release(); }

/* modulacao do passo: mod(t) [6 dim] */
static int tlf_mod(const TlFlow *M, float t, float *mod) {
    const FxDit *F = &M->F; const int D = M->dim;
    float emb[256], *t1 = xalloc((size_t)D, 4), *t2 = xalloc((size_t)D, 4);
    for (int i = 0; i < 128; i++) { const double ang = (double)t * exp(-log(10000.0) * (double)i / 128.0); emb[i] = (float)cos(ang); emb[128 + i] = (float)sin(ang); }
    int r = tl_lin(F, t1, emb, 1, 256, 1, "t_embedder.mlp.0");
    for (int i = 0; i < D; i++) t1[i] = fxd_silu(t1[i]);
    r = r && tl_lin(F, t2, t1, 1, D, 1, "t_embedder.mlp.2");
    for (int i = 0; i < D; i++) t2[i] = fxd_silu(t2[i]);
    r = r && tl_lin(F, mod, t2, 1, D, 1, "adaLN_modulation.1");
    free(t1); free(t2);
    return r;
}
/* a ida: x [n][inc] (para o material, ruido e forma ja colados), coords [n][3], t em [0, 1000], cond [m][cond]; out [n][outc]. 1 = ok */
static int tlf_forward(const TlFlow *M, const float *x, const int *coords, int n, float t, const float *cond, int m, float *out, const TlfProbe *pr) {
    const FxDit *F = &M->F; const SdgFile *g = &F->g;
    const int D = M->dim, H = M->heads, hd = M->hd; const size_t D1 = (size_t)D;
    int ok = 0;
    if (tlc_flow(M, x, coords, n, t, cond, m, out, pr) || tlfv_flow(M, x, coords, n, t, cond, m, out, pr)) return 1;
    float *h = xalloc((size_t)n * D, 4), *a = xalloc((size_t)n * D, 4), *y = xalloc((size_t)n * D, 4), *o = xalloc((size_t)n * D, 4);
    float *qkv = xalloc((size_t)n * 3 * D, 4), *kv = xalloc((size_t)m * 2 * D, 4), *u = xalloc((size_t)n * M->mlp, 4);
    float *cs = xalloc((size_t)n * (hd / 2), 4), *sn = xalloc((size_t)n * (hd / 2), 4), *mod = xalloc(6 * D1, 4), *mods = xalloc(6 * D1, 4);
    float *gq = NULL, *gk = NULL, *nw = NULL, *nb = NULL, *bm = NULL;
    if (!tlf_mod(M, t, mod)) goto done;
    if (!tl_lin(F, h, x, n, M->inc, 1, "input_layer")) goto done;
    if (pr && pr->mod) memcpy(pr->mod, mod, 6 * D1 * 4);
    if (pr && pr->emb) memcpy(pr->emb, h, (size_t)n * D * 4);
    tlf_rope_table(cs, sn, coords, n, hd);
    for (int b = 0; b < M->nblk; b++) {
        bm = tl_vec(g, 6 * D1, "blocks.%d.modulation", b);
        if (!bm) goto done;
        for (size_t i = 0; i < 6 * D1; i++) mods[i] = bm[i] + mod[i];
        free(bm); bm = NULL;
        /* atencao propria */
        gq = tl_vec(g, (uint64_t)H * hd, "blocks.%d.self_attn.q_rms_norm.gamma", b); gk = tl_vec(g, (uint64_t)H * hd, "blocks.%d.self_attn.k_rms_norm.gamma", b);
        if (!gq || !gk) goto done;
        fxd_ln_mod(a, h, n, D, mods, mods + D1);
        if (!tl_lin(F, qkv, a, n, D, 1, "blocks.%d.self_attn.to_qkv", b)) goto done;
        tlf_qk(qkv, 3 * D1, n, H, hd, gq, cs, sn); tlf_qk(qkv + D1, 3 * D1, n, H, hd, gk, cs, sn);
        tl_attention(o, qkv, 3 * D1, qkv + D1, 3 * D1, qkv + 2 * D1, 3 * D1, n, n, H, hd);
        if (!tl_lin(F, y, o, n, D, 1, "blocks.%d.self_attn.to_out", b)) goto done;
        fxd_axpy_gate(h, mods + 2 * D1, y, n, D);
        free(gq); free(gk); gq = gk = NULL;
        /* atencao cruzada com as fichas da imagem */
        gq = tl_vec(g, (uint64_t)H * hd, "blocks.%d.cross_attn.q_rms_norm.gamma", b); gk = tl_vec(g, (uint64_t)H * hd, "blocks.%d.cross_attn.k_rms_norm.gamma", b);
        nw = tl_vec(g, D1, "blocks.%d.norm2.weight", b); nb = tl_vec(g, D1, "blocks.%d.norm2.bias", b);
        if (!gq || !gk || !nw || !nb) goto done;
        tl_ln(a, h, n, D, 1e-6, nw, nb, 0);
        if (!tl_lin(F, y, a, n, D, 1, "blocks.%d.cross_attn.to_q", b) || !tl_lin(F, kv, cond, m, M->cond, 1, "blocks.%d.cross_attn.to_kv", b)) goto done;
        tlf_qk(y, D1, n, H, hd, gq, NULL, NULL); tlf_qk(kv, 2 * D1, m, H, hd, gk, NULL, NULL);
        tl_attention(o, y, D1, kv, 2 * D1, kv + D1, 2 * D1, n, m, H, hd);
        if (!tl_lin(F, y, o, n, D, 1, "blocks.%d.cross_attn.to_out", b)) goto done;
        for (size_t i = 0; i < (size_t)n * D; i++) h[i] += y[i];
        free(gq); free(gk); free(nw); free(nb); gq = gk = nw = nb = NULL;
        /* MLP */
        fxd_ln_mod(a, h, n, D, mods + 3 * D1, mods + 4 * D1);
        if (!tl_lin(F, u, a, n, D, 1, "blocks.%d.mlp.mlp.0", b)) goto done;
        { TlfAct j = { u, (size_t)n * M->mlp }; pool_for(tlf_gelu_job, &j, (int)(((size_t)n * M->mlp + 4095) / 4096), 4); }
        if (!tl_lin(F, y, u, n, M->mlp, 1, "blocks.%d.mlp.mlp.2", b)) goto done;
        fxd_axpy_gate(h, mods + 5 * D1, y, n, D);
        if (b == 0 && pr && pr->blk0) memcpy(pr->blk0, h, (size_t)n * D * 4);
    }
    tl_ln(a, h, n, D, 1e-5, NULL, NULL, 0);
    ok = tl_lin(F, out, a, n, D, 1, "out_layer");
done:
    free(h); free(a); free(y); free(o); free(qkv); free(kv); free(u); free(cs); free(sn); free(mod); free(mods); free(gq); free(gk); free(nw); free(nb); free(bm);
    return ok;
}

/* ---------- amostrador: Euler sobre o fluxo, guia sem classificador so dentro de um intervalo de t, reescala do desvio ----------
 * t vai de 1 a 0 em `steps` passos iguais, entortados por rescale_t: t' = r t / (1 + (r - 1) t). A cada passo a rede da a velocidade v
 * e x anda (t - t_ant) * v. Com lo <= t <= hi e forca != 1: v = forca * v_cond + (1 - forca) * v_vazio (condicao toda zero); se
 * rescale > 0 o x0 previsto com a guia tem o desvio padrao trazido para o do x0 so com a condicao, misturado com peso `rescale`.
 * x0 = (1 - smin) x - (smin + (1 - smin) t) v. O desvio e sobre todos os valores; so entra como razao, entao dividir por n (o caso
 * esparso do codigo publico) ou n - 1 (o denso) da o mesmo. Os limites tem folga de 1e-6: com 12 passos e rescale_t 3 (forma e
 * material) t cai exatamente em 0.9 e em 0.6, e 0.6 em float32 e maior que 0.6 em double: sem a folga esse passo ficava sem guia. */
typedef int (*TlModelFn)(void *cx, const float *x, float t1000, const float *cond, float *v);
typedef struct { int steps; float gs, rescale, lo, hi, rescale_t, smin; } TlSampler;
static double tl_std(const float *a, const float *b, double ka, double kb, size_t n) {      /* desvio amostral de ka*a + kb*b */
    double s = 0, s2 = 0;
    for (size_t i = 0; i < n; i++) { const double v = ka * a[i] + kb * b[i]; s += v; s2 += v * v; }
    const double var = (s2 - s * s / (double)n) / (double)(n > 1 ? n - 1 : 1);
    return sqrt(var > 0 ? var : 0);
}
/* x [nel] entra como ruido e sai como amostra; cond e neg (a condicao vazia) sao passados a rede como estao. 1 = ok */
static int tl_sample(TlModelFn fn, void *cx, float *x, size_t nel, const float *cond, const float *neg, const TlSampler *s) {
    float *vp = xalloc(nel, 4), *vn = xalloc(nel, 4); int ok = 0;
    const double r = s->rescale_t, smin = s->smin;
    for (int i = 0; i < s->steps; i++) {
        double t = 1.0 - (double)i / s->steps, tp = 1.0 - (double)(i + 1) / s->steps;
        if (i + 1 == s->steps) tp = 0.0;
        t = r * t / (1.0 + (r - 1.0) * t); tp = r * tp / (1.0 + (r - 1.0) * tp);
        if (!fn(cx, x, (float)(1000.0 * t), cond, vp)) goto done;
        if (t >= (double)s->lo - 1e-6 && t <= (double)s->hi + 1e-6 && s->gs != 1.0f) {
            if (!fn(cx, x, (float)(1000.0 * t), neg, vn)) goto done;
            const double gs = s->gs, k = smin + (1.0 - smin) * t;
            for (size_t j = 0; j < nel; j++) vn[j] = (float)(gs * vp[j] + (1.0 - gs) * vn[j]);       /* vn = velocidade guiada */
            if (s->rescale > 0 && s->gs != 0.0f) {
                const double sp = tl_std(x, vp, 1.0 - smin, -k, nel), sc = tl_std(x, vn, 1.0 - smin, -k, nel), rs = s->rescale;
                const double f = sc > 0 ? rs * sp / sc + (1.0 - rs) : 1.0;
                for (size_t j = 0; j < nel; j++) { const double xs = (1.0 - smin) * x[j], x0 = (xs - k * vn[j]) * f; vn[j] = (float)((xs - x0) / k); }
            }
            for (size_t j = 0; j < nel; j++) x[j] -= (float)((t - tp) * vn[j]);
        } else for (size_t j = 0; j < nel; j++) x[j] -= (float)((t - tp) * vp[j]);
    }
    ok = 1;
done:
    free(vp); free(vn);
    return ok;
}
/* a rede de fluxo como funcao do amostrador: x e a parte amostrada [n][outc]; concat (ou NULL) [n][inc - outc] e colado a cada chamada */
typedef struct { const TlFlow *M; const int *coords; int n, m; const float *concat; } TlfCall;
static int tlf_call(void *cx, const float *x, float t1000, const float *cond, float *v) {
    const TlfCall *c = cx; const TlFlow *M = c->M;
    if (!c->concat) return tlf_forward(M, x, c->coords, c->n, t1000, cond, c->m, v, NULL);
    const int nx = M->outc, nc = M->inc - M->outc;
    float *in = xalloc((size_t)c->n * M->inc, 4);
    for (int i = 0; i < c->n; i++) { memcpy(in + (size_t)i * M->inc, x + (size_t)i * nx, (size_t)nx * 4); memcpy(in + (size_t)i * M->inc + nx, c->concat + (size_t)i * nc, (size_t)nc * 4); }
    const int ok = tlf_forward(M, in, c->coords, c->n, t1000, cond, c->m, v, NULL);
    free(in);
    return ok;
}
