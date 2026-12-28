/* ============================ render: transformador do Krea 2 Turbo (CPU, etapa K1) ===============================
 * katana render krea-dit check <krea.gguf>           confere, so pelo cabecalho, se o GGUF tem todos os tensores com as formas esperadas
 * katana render krea-dit selftest <pasta>            roda o modelo minusculo de <pasta>/tiny.gguf e compara com a referencia em float32
 *                                                    (a pasta e escrita por tools/krea/tiny_ref.py, sem pesos de verdade)
 *
 * O Krea 2 e um transformador de fluxo unico: texto e imagem numa so sequencia (texto primeiro), 28 blocos iguais. Diferencas para o
 * FLUX.2 klein (fxdit.c): nao ha blocos duplos; a atencao tem menos cabecas de chave/valor que de consulta (48 e 12: cada cabeca de
 * chave/valor serve 4 de consulta) e um portao sigmoide na saida; a norma e RMS com ganho (1 + scale); o texto chega como 12 camadas do
 * codificador por token e e fundido antes (2 blocos sobre as camadas de cada token, uma soma pesada das camadas, 2 blocos sobre os tokens).
 * Os produtos com os pesos sao os mesmos do FLUX: fxd_lin (CPU; Vulkan so para Q4_K e Q5_K) e fxd_mv. O GGUF "Q4_K_S" do Turbo e misto:
 * os 28 blocos vem em Q2_K, Q3_K e IQ4_XS (um tensor em Q5_K), a fusao do texto em BF16 e o resto em F32.
 *
 * Tamanhos lidos das formas dos pesos (os do Turbo): dim 6144 = 48 cabecas x 128, 12 cabecas de chave/valor, MLP 16384 (SwiGLU),
 * texto 2560 = 20 cabecas x 128 em 12 camadas, MLP do texto 6912, entrada 64 = latente de 16 canais em blocos 2x2, 28 blocos.
 * RoPE em 3 eixos (indice, linha, coluna) de 32 + 48 + 48, theta 1000; os tokens de texto ficam na posicao 0 dos tres eixos.
 *
 * Interface:  krd_open(K, caminho)   krd_forward(K, img, Ni, th, tw, txt, Nt, t, out)
 *   img [Ni][inch] latente em blocos (Ni = th * tw, linha por linha);  txt [Nt][camadas][tdim];  t em [0, 1] (sigma);  out [Ni][inch].
 *
 * Estado: a ida na CPU confere com a referencia em numpy num modelo minusculo de pesos aleatorios. Com os pesos de verdade nada foi
 * rodado; a ativacao GELU (forma com tanh) e o mapeamento das cabecas agrupadas seguem a leitura da arquitetura e ainda precisam de um
 * tensor de referencia do modelo de verdade. */

typedef struct {
    FxDit F;
    int dim, heads, kvh, hd, mlp, inch, nblk;      /* fluxo principal */
    int tdim, theads, tkvh, tmlp, tlayers;         /* fusao do texto (cabeca de hd tambem) */
    int tedim;                                     /* embedding senoidal do passo */
    int ax[3];                                     /* dims do RoPE por eixo; soma = hd */
} KrDit;

#define KRD_EPS 1e-5f

static const SdgInfo *krd_t(const KrDit *K, const char *fmt, const char *pre, int a) {
    char nm[200]; snprintf(nm, sizeof nm, fmt, pre, a);
    const SdgInfo *t = sdg_find(&K->F.g, nm);
    if (!t) fprintf(stderr, "krea: tensor %s nao existe no GGUF\n", nm);
    return t;
}
/* tensor pequeno (ganho, vies, modulacao) inteiro em float, de qualquer tipo que fxd_row le; NULL se falta ou o tamanho nao e n */
static float *krd_vec(const KrDit *K, const char *fmt, const char *pre, int a, uint64_t n) {
    const SdgInfo *t = krd_t(K, fmt, pre, a);
    if (!t) return NULL;
    if (sdg_elems(t) != n) { fprintf(stderr, "krea: tensor %s tem %llu valores, esperado %llu\n", t->name, (unsigned long long)sdg_elems(t), (unsigned long long)n); return NULL; }
    float *f = xalloc((size_t)n, 4);
    fxd_row(t, sdg_data(&K->F.g, t), 0, (int)n, f);
    return f;
}

static int krd_open(KrDit *K, const char *path) {
    memset(K, 0, sizeof *K);
    g_fxd_wdef = 0;       /* sem paineis em cache: em f32 seriam 51 GB; desquantizar a cada produto custa pouco perto do produto com mais de mil fichas */
    if (!fxd_open(&K->F, path)) return 0;
    const SdgFile *g = &K->F.g;
    const SdgInfo *first = sdg_find(g, "first.weight"), *qn = sdg_find(g, "blocks.0.attn.qknorm.qnorm.scale"), *wk = sdg_find(g, "blocks.0.attn.wk.weight"), *up = sdg_find(g, "blocks.0.mlp.up.weight");
    const SdgInfo *pj = sdg_find(g, "txtfusion.projector.weight"), *tq = sdg_find(g, "txtfusion.layerwise_blocks.0.attn.wq.weight"), *tk = sdg_find(g, "txtfusion.layerwise_blocks.0.attn.wk.weight"), *tu = sdg_find(g, "txtfusion.layerwise_blocks.0.mlp.up.weight"), *tm = sdg_find(g, "tmlp.0.weight");
    if (!first || !qn || !wk || !up || !pj || !tq || !tk || !tu || !tm || first->nd != 2) {
        fprintf(stderr, "krea: %s nao tem os tensores do transformador do Krea 2 (first.weight, blocks.0.attn..., txtfusion..., tmlp...)\n", path); return 0;
    }
    K->inch = (int)first->dim[0]; K->dim = (int)first->dim[1]; K->hd = (int)sdg_elems(qn);
    if (K->hd < 16 || K->hd % 16 || K->dim % K->hd) { fprintf(stderr, "krea: tamanho de cabeca %d nao serve para dim %d\n", K->hd, K->dim); return 0; }
    K->heads = K->dim / K->hd; K->kvh = (int)wk->dim[1] / K->hd; K->mlp = (int)up->dim[1];
    K->tlayers = (int)sdg_elems(pj); K->tdim = (int)tq->dim[0]; K->theads = K->tdim / K->hd; K->tkvh = (int)tk->dim[1] / K->hd; K->tmlp = (int)tu->dim[1];
    K->tedim = (int)tm->dim[0];
    if (K->kvh < 1 || K->heads % K->kvh || K->tkvh < 1 || K->theads < 1 || K->theads % K->tkvh || K->tdim % K->hd || K->tedim % 2) { fprintf(stderr, "krea: cabecas inconsistentes (%d/%d, texto %d/%d)\n", K->heads, K->kvh, K->theads, K->tkvh); return 0; }
    while (K->nblk < 512) { char nm[80]; snprintf(nm, sizeof nm, "blocks.%d.attn.wq.weight", K->nblk); if (!sdg_find(g, nm)) break; K->nblk++; }
    const int unit = K->hd / 16;
    K->ax[0] = K->hd - 12 * unit; K->ax[1] = 6 * unit; K->ax[2] = 6 * unit;
    return 1;
}

/* ---------- pecas ---------- */
static float krd_gelu(float v) { return 0.5f * v * (1.0f + tanhf(0.7978845608f * (v + 0.044715f * v * v * v))); }

/* RMSNorm com ganho (1 + scale): X[n][d] no lugar; se mul/add (por coluna) vierem, aplica tambem a modulacao: y = y * (1 + mul) + add */
typedef struct { float *X; const float *sc, *mul, *add; int d; } KrdRms;
static void krd_rms_job(void *cx, int r0, int r1) {
    const KrdRms *j = cx; const int d = j->d;
    for (int r = r0; r < r1; r++) {
        float *x = j->X + (size_t)r * d;
        double s = 0; for (int i = 0; i < d; i++) s += (double)x[i] * x[i];
        const float inv = (float)(1.0 / sqrt(s / d + KRD_EPS));
        if (j->mul) for (int i = 0; i < d; i++) x[i] = x[i] * inv * (1.0f + j->sc[i]) * (1.0f + j->mul[i]) + j->add[i];
        else for (int i = 0; i < d; i++) x[i] = x[i] * inv * (1.0f + j->sc[i]);
    }
}
static void krd_rms(float *X, int n, int d, const float *sc, const float *mul, const float *add) { KrdRms j = { X, sc, mul, add, d }; pool_for(krd_rms_job, &j, n, 8); }

/* RoPE: tabelas cos/sin [n][hd/2] das posicoes [n][3]; o eixo a ocupa ax[a]/2 pares, frequencia 1/theta^(2j/ax[a]) */
static void krd_rope_table(const KrDit *K, float *cs, float *sn, const float *ids, int n) {
    for (int i = 0; i < n; i++) {
        int o = 0;
        for (int a = 0; a < 3; a++) {
            for (int jj = 0; jj < K->ax[a] / 2; jj++) {
                const double ang = (double)ids[(size_t)i * 3 + a] / pow(1000.0, (double)(2 * jj) / (double)K->ax[a]);
                cs[(size_t)i * (K->hd / 2) + o + jj] = (float)cos(ang); sn[(size_t)i * (K->hd / 2) + o + jj] = (float)sin(ang);
            }
            o += K->ax[a] / 2;
        }
    }
}

/* atencao com cabecas agrupadas. Q [n][nh*hd], K/V [n][nkv*hd]; a cabeca de consulta h usa a de chave/valor h / (nh/nkv). O [n][nh*hd].
 * Uma tarefa por (cabeca, consulta), sem materializar a matriz n x n. E a versao simples (referencia na CPU); a rapida e a da placa. */
typedef struct { const float *Q, *K, *V; float *O; int n, nh, nkv, hd; } KrdAtt;
static void krd_att_job(void *cx, int i0, int i1) {
    const KrdAtt *j = cx; const int n = j->n, hd = j->hd, grp = j->nh / j->nkv; const size_t dq = (size_t)j->nh * hd, dk = (size_t)j->nkv * hd;
    float *sc = xalloc((size_t)n, 4);
    const float scale = 1.0f / sqrtf((float)hd);
    for (int i = i0; i < i1; i++) {                          /* i = cabeca * n + consulta */
        const int h = i / n, q = i % n, hk = h / grp;
        const float *qv = j->Q + (size_t)q * dq + (size_t)h * hd;
        float mx = -1e30f;
        for (int k = 0; k < n; k++) {
            const float *kv = j->K + (size_t)k * dk + (size_t)hk * hd;
            float s = 0; for (int d = 0; d < hd; d++) s += qv[d] * kv[d];
            sc[k] = s * scale; if (sc[k] > mx) mx = sc[k];
        }
        double den = 0; for (int k = 0; k < n; k++) { sc[k] = expf(sc[k] - mx); den += sc[k]; }
        const float inv = (float)(1.0 / den);
        float *o = j->O + (size_t)q * dq + (size_t)h * hd;
        for (int d = 0; d < hd; d++) o[d] = 0;
        for (int k = 0; k < n; k++) {
            const float w = sc[k] * inv; const float *vv = j->V + (size_t)k * dk + (size_t)hk * hd;
            for (int d = 0; d < hd; d++) o[d] += w * vv[d];
        }
    }
    free(sc);
}

/* norma por cabeca de q ou k (ganho 1 + scale de hd valores) e, se cs != NULL, a rotacao do RoPE: X[n][nh*hd] no lugar */
typedef struct { float *X; const float *sc, *cs, *sn; int nh, hd; } KrdQk;
static void krd_qk_job(void *cx, int i0, int i1) {
    const KrdQk *j = cx; const int hd = j->hd;
    for (int i = i0; i < i1; i++) {                          /* i = token * nh + cabeca */
        const int tok = i / j->nh;
        float *x = j->X + (size_t)i * hd;
        double s = 0; for (int k = 0; k < hd; k++) s += (double)x[k] * x[k];
        const float inv = (float)(1.0 / sqrt(s / hd + KRD_EPS));
        for (int k = 0; k < hd; k++) x[k] = x[k] * inv * (1.0f + j->sc[k]);
        if (!j->cs) continue;
        const float *c = j->cs + (size_t)tok * (hd / 2), *sn = j->sn + (size_t)tok * (hd / 2);
        for (int k = 0; k < hd / 2; k++) { const float a = x[2 * k], b = x[2 * k + 1]; x[2 * k] = a * c[k] - b * sn[k]; x[2 * k + 1] = a * sn[k] + b * c[k]; }
    }
}

typedef struct { float *Y; const float *G; size_t n; } KrdSg;
static void krd_sg_job(void *cx, int r0, int r1) { const KrdSg *j = cx; for (size_t i = (size_t)r0 * 4096; i < (size_t)r1 * 4096 && i < j->n; i++) j->Y[i] *= 1.0f / (1.0f + expf(-j->G[i])); }
typedef struct { float *Y; const float *A, *B; size_t n; } KrdSw;
static void krd_sw_job(void *cx, int r0, int r1) { const KrdSw *j = cx; for (size_t i = (size_t)r0 * 4096; i < (size_t)r1 * 4096 && i < j->n; i++) j->Y[i] = fxd_silu(j->A[i]) * j->B[i]; }

/* a atencao de um bloco: Y[n][d] = wo( atencao(wq x, wk x, wv x) * sigmoid(gate x) ). pre = prefixo do bloco ("blocks.3", "txtfusion.refiner_blocks.0") */
static int krd_attn(const KrDit *K, const char *pre, float *Y, const float *X, int n, int d, int nh, int nkv, const float *cs, const float *sn) {
    const int hd = K->hd, dk = nkv * hd;
    const SdgInfo *wq = krd_t(K, "%s.attn.wq.weight", pre, 0), *wk = krd_t(K, "%s.attn.wk.weight", pre, 0), *wv = krd_t(K, "%s.attn.wv.weight", pre, 0), *wg = krd_t(K, "%s.attn.gate.weight", pre, 0), *wo = krd_t(K, "%s.attn.wo.weight", pre, 0);
    float *qs = krd_vec(K, "%s.attn.qknorm.qnorm.scale", pre, 0, (uint64_t)hd), *ks = krd_vec(K, "%s.attn.qknorm.knorm.scale", pre, 0, (uint64_t)hd);
    if (!wq || !wk || !wv || !wg || !wo || !qs || !ks) { free(qs); free(ks); return 0; }
    if ((int)wq->dim[0] != d || (int)wq->dim[1] != d || (int)wk->dim[1] != dk || (int)wv->dim[1] != dk || (int)wg->dim[1] != d || (int)wo->dim[1] != d) { fprintf(stderr, "krea: %s.attn com formas inesperadas\n", pre); free(qs); free(ks); return 0; }
    float *Q = xalloc((size_t)n * d, 4), *Kk = xalloc((size_t)n * dk, 4), *V = xalloc((size_t)n * dk, 4), *O = xalloc((size_t)n * d, 4), *G = xalloc((size_t)n * d, 4);
    fxd_lin(&K->F, Q, X, n, wq); fxd_lin(&K->F, Kk, X, n, wk); fxd_lin(&K->F, V, X, n, wv); fxd_lin(&K->F, G, X, n, wg);
    { KrdQk j = { Q, qs, cs, sn, nh, hd }; pool_for(krd_qk_job, &j, n * nh, 16); }
    { KrdQk j = { Kk, ks, cs, sn, nkv, hd }; pool_for(krd_qk_job, &j, n * nkv, 16); }
    { KrdAtt j = { Q, Kk, V, O, n, nh, nkv, hd }; pool_for(krd_att_job, &j, n * nh, 4); }
    { KrdSg j = { O, G, (size_t)n * d }; pool_for(krd_sg_job, &j, (int)(((size_t)n * d + 4095) / 4096), 4); }
    fxd_lin(&K->F, Y, O, n, wo);
    free(Q); free(Kk); free(V); free(O); free(G); free(qs); free(ks);
    return 1;
}

/* o MLP de um bloco: Y[n][d] = down( silu(gate x) * up x ) */
static int krd_mlp(const KrDit *K, const char *pre, float *Y, const float *X, int n, int d, int m) {
    const SdgInfo *wg = krd_t(K, "%s.mlp.gate.weight", pre, 0), *wu = krd_t(K, "%s.mlp.up.weight", pre, 0), *wd = krd_t(K, "%s.mlp.down.weight", pre, 0);
    if (!wg || !wu || !wd) return 0;
    if ((int)wg->dim[0] != d || (int)wg->dim[1] != m || (int)wu->dim[1] != m || (int)wd->dim[0] != m || (int)wd->dim[1] != d) { fprintf(stderr, "krea: %s.mlp com formas inesperadas\n", pre); return 0; }
    float *A = xalloc((size_t)n * m, 4), *B = xalloc((size_t)n * m, 4);
    fxd_lin(&K->F, A, X, n, wg); fxd_lin(&K->F, B, X, n, wu);
    { KrdSw j = { A, A, B, (size_t)n * m }; pool_for(krd_sw_job, &j, (int)(((size_t)n * m + 4095) / 4096), 4); }
    fxd_lin(&K->F, Y, A, n, wd);
    free(A); free(B);
    return 1;
}

/* um bloco: x[n][d] no lugar. mods (so no fluxo principal) = 6 vetores de d: escala, deslocamento e portao da atencao, e os mesmos do MLP.
 * Sem mods (fusao do texto): x += atencao(norma(x)); x += mlp(norma(x)) */
static int krd_block(const KrDit *K, const char *pre, float *x, int n, int d, int nh, int nkv, int m, const float *mods, const float *cs, const float *sn) {
    float *s1 = krd_vec(K, "%s.prenorm.scale", pre, 0, (uint64_t)d), *s2 = krd_vec(K, "%s.postnorm.scale", pre, 0, (uint64_t)d);
    if (!s1 || !s2) { free(s1); free(s2); return 0; }
    float *a = xalloc((size_t)n * d, 4), *y = xalloc((size_t)n * d, 4); int ok = 0;
    memcpy(a, x, (size_t)n * d * 4);
    krd_rms(a, n, d, s1, mods, mods ? mods + d : NULL);
    if (!krd_attn(K, pre, y, a, n, d, nh, nkv, cs, sn)) goto out;
    if (mods) fxd_axpy_gate(x, mods + 2 * (size_t)d, y, n, d); else for (size_t i = 0; i < (size_t)n * d; i++) x[i] += y[i];
    memcpy(a, x, (size_t)n * d * 4);
    krd_rms(a, n, d, s2, mods ? mods + 3 * (size_t)d : NULL, mods ? mods + 4 * (size_t)d : NULL);
    if (!krd_mlp(K, pre, y, a, n, d, m)) goto out;
    if (mods) fxd_axpy_gate(x, mods + 5 * (size_t)d, y, n, d); else for (size_t i = 0; i < (size_t)n * d; i++) x[i] += y[i];
    ok = 1;
out:
    free(a); free(y); free(s1); free(s2);
    return ok;
}

/* Y[n][rows] = X W^T + vies */
static int krd_linb(const KrDit *K, float *Y, const float *X, int n, const char *wname, const char *bname) {
    const SdgInfo *w = krd_t(K, "%s", wname, 0);
    if (!w) return 0;
    const int rows = (int)w->dim[1];
    float *b = krd_vec(K, "%s", bname, 0, (uint64_t)rows);
    if (!b) return 0;
    if (n == 1) fxd_mv(&K->F, Y, X, w); else fxd_lin(&K->F, Y, X, n, w);
    for (int r = 0; r < n; r++) for (int i = 0; i < rows; i++) Y[(size_t)r * rows + i] += b[i];
    free(b);
    return 1;
}

/* sondas do teste: copias de estados intermediarios (qualquer uma pode ser NULL) */
typedef struct { float *temb, *tvec, *txt_fused, *txt_emb, *x_emb, *blk0, *blk_last; } KrdProbe;
static void krd_pc(float *dst, const float *src, size_t n) { if (dst) memcpy(dst, src, n * 4); }

static int krd_forward(const KrDit *K, const float *img, int Ni, int th, int tw, const float *txt, int Nt, float t, float *out, const KrdProbe *pr) {
    const int D = K->dim, TD = K->tdim, L = K->tlayers, N = Nt + Ni; int ok = 0; char pre[80];
    if (th * tw != Ni) { fprintf(stderr, "krea: %d fichas nao sao %d x %d\n", Ni, th, tw); return 0; }
    float *te = xalloc((size_t)K->tedim, 4), *h = xalloc((size_t)D, 4), *temb = xalloc((size_t)D, 4), *tvec = xalloc((size_t)6 * D, 4), *mods = xalloc((size_t)6 * D, 4);
    float *c = NULL, *fused = NULL, *x = NULL, *cs = NULL, *sn = NULL, *ids = NULL, *tmp = NULL;
    /* 1. passo: senoidal (cos, sin) de t * 1000, linear, GELU, linear; as modulacoes saem de linear(GELU(temb)) */
    { const int half = K->tedim / 2; const float tf = t * 1000.0f;
      for (int i = 0; i < half; i++) { const float a = tf * expf(-logf(10000.0f) * (float)i / (float)half); te[i] = cosf(a); te[half + i] = sinf(a); } }
    if (!krd_linb(K, h, te, 1, "tmlp.0.weight", "tmlp.0.bias")) goto out;
    for (int i = 0; i < D; i++) h[i] = krd_gelu(h[i]);
    if (!krd_linb(K, temb, h, 1, "tmlp.2.weight", "tmlp.2.bias")) goto out;
    for (int i = 0; i < D; i++) h[i] = krd_gelu(temb[i]);
    if (!krd_linb(K, tvec, h, 1, "tproj.1.weight", "tproj.1.bias")) goto out;
    krd_pc(pr ? pr->temb : NULL, temb, (size_t)D); krd_pc(pr ? pr->tvec : NULL, tvec, (size_t)6 * D);
    /* 2. fusao do texto: cada token e uma sequencia das L camadas; depois a soma pesada das camadas; depois os tokens entre si */
    c = xalloc((size_t)Nt * L * TD, 4); memcpy(c, txt, (size_t)Nt * L * TD * 4);
    for (int b = 0; b < 64; b++) {
        snprintf(pre, sizeof pre, "txtfusion.layerwise_blocks.%d", b);
        char nm[120]; snprintf(nm, sizeof nm, "%s.attn.wq.weight", pre); if (!sdg_find(&K->F.g, nm)) break;
        for (int tk = 0; tk < Nt; tk++) if (!krd_block(K, pre, c + (size_t)tk * L * TD, L, TD, K->theads, K->tkvh, K->tmlp, NULL, NULL, NULL)) goto out;
    }
    { float *pw = krd_vec(K, "%s", "txtfusion.projector.weight", 0, (uint64_t)L);
      if (!pw) goto out;
      fused = xalloc((size_t)Nt * TD, 4);
      for (int tk = 0; tk < Nt; tk++) for (int l = 0; l < L; l++) { const float *s = c + ((size_t)tk * L + l) * TD; float *d = fused + (size_t)tk * TD; for (int i = 0; i < TD; i++) d[i] += pw[l] * s[i]; }
      free(pw); }
    for (int b = 0; b < 64; b++) {
        snprintf(pre, sizeof pre, "txtfusion.refiner_blocks.%d", b);
        char nm[120]; snprintf(nm, sizeof nm, "%s.attn.wq.weight", pre); if (!sdg_find(&K->F.g, nm)) break;
        if (!krd_block(K, pre, fused, Nt, TD, K->theads, K->tkvh, K->tmlp, NULL, NULL, NULL)) goto out;
    }
    krd_pc(pr ? pr->txt_fused : NULL, fused, (size_t)Nt * TD);
    /* 3. texto para a largura do fluxo (norma, linear, GELU, linear) e a entrada da imagem; sequencia = texto, imagem */
    x = xalloc((size_t)N * D, 4); tmp = xalloc((size_t)Nt * D, 4);
    { float *s = krd_vec(K, "%s", "txtmlp.0.scale", 0, (uint64_t)TD); if (!s) goto out; krd_rms(fused, Nt, TD, s, NULL, NULL); free(s); }
    if (!krd_linb(K, tmp, fused, Nt, "txtmlp.1.weight", "txtmlp.1.bias")) goto out;
    for (size_t i = 0; i < (size_t)Nt * D; i++) tmp[i] = krd_gelu(tmp[i]);
    if (!krd_linb(K, x, tmp, Nt, "txtmlp.3.weight", "txtmlp.3.bias")) goto out;
    if (!krd_linb(K, x + (size_t)Nt * D, img, Ni, "first.weight", "first.bias")) goto out;
    krd_pc(pr ? pr->txt_emb : NULL, x, (size_t)Nt * D); krd_pc(pr ? pr->x_emb : NULL, x + (size_t)Nt * D, (size_t)Ni * D);
    /* 4. RoPE: texto em (0, 0, 0); imagem em (0, linha, coluna) */
    ids = xalloc((size_t)N * 3, 4); cs = xalloc((size_t)N * (K->hd / 2), 4); sn = xalloc((size_t)N * (K->hd / 2), 4);
    for (int i = 0; i < th; i++) for (int j = 0; j < tw; j++) { float *p = ids + ((size_t)Nt + (size_t)i * tw + j) * 3; p[1] = (float)i; p[2] = (float)j; }
    krd_rope_table(K, cs, sn, ids, N);
    /* 5. blocos */
    for (int b = 0; b < K->nblk; b++) {
        snprintf(pre, sizeof pre, "blocks.%d", b);
        float *ml = krd_vec(K, "%s.mod.lin", pre, 0, (uint64_t)6 * D);
        if (!ml) goto out;
        for (int i = 0; i < 6 * D; i++) mods[i] = tvec[i] + ml[i];
        free(ml);
        if (!krd_block(K, pre, x, N, D, K->heads, K->kvh, K->mlp, mods, cs, sn)) goto out;
        if (b == 0) krd_pc(pr ? pr->blk0 : NULL, x, (size_t)N * D);
        if (g_fxd_prof) fprintf(stderr, "[krea] bloco %d/%d\n", b + 1, K->nblk);
    }
    krd_pc(pr ? pr->blk_last : NULL, x, (size_t)N * D);
    /* 6. saida: so as fichas da imagem; norma modulada por (modulation.lin + temb): linha 0 = escala, linha 1 = deslocamento; linear */
    { float *lm = krd_vec(K, "%s", "last.modulation.lin", 0, (uint64_t)2 * D), *ls = krd_vec(K, "%s", "last.norm.scale", 0, (uint64_t)D);
      if (!lm || !ls) { free(lm); free(ls); goto out; }
      for (int i = 0; i < D; i++) { lm[i] += temb[i]; lm[D + i] += temb[i]; }
      krd_rms(x + (size_t)Nt * D, Ni, D, ls, lm, lm + D);
      free(lm); free(ls); }
    if (!krd_linb(K, out, x + (size_t)Nt * D, Ni, "last.linear.weight", "last.linear.bias")) goto out;
    ok = 1;
out:
    free(te); free(h); free(temb); free(tvec); free(mods); free(c); free(fused); free(x); free(cs); free(sn); free(ids); free(tmp);
    return ok;
}

/* ---------- check: so o cabecalho do GGUF ---------- */
static int krd_want(const KrDit *K, const char *name, int nd, uint64_t d0, uint64_t d1, int *bad) {
    const SdgInfo *t = sdg_find(&K->F.g, name);
    if (!t) { if (*bad < 12) printf("  falta: %s\n", name); (*bad)++; return 0; }
    const int okd = nd == 1 ? sdg_elems(t) == d0 : (t->nd == 2 && t->dim[0] == d0 && t->dim[1] == d1);
    if (!okd) { if (*bad < 12) printf("  forma inesperada: %s [%llu, %llu] (esperado [%llu%s%llu])\n", name, (unsigned long long)t->dim[0], (unsigned long long)(t->nd > 1 ? t->dim[1] : 0), (unsigned long long)d0, nd == 1 ? " x " : ", ", (unsigned long long)(nd == 1 ? 1 : d1)); (*bad)++; return 0; }
    if (!qbytes(t->type, (size_t)t->dim[0])) { if (*bad < 12) printf("  tipo %u nao suportado (ou linha de %llu que nao fecha os blocos dele): %s\n", t->type, (unsigned long long)t->dim[0], name); (*bad)++; return 0; }
    return 1;
}
static void krd_want_block(const KrDit *K, const char *pre, int d, int nh, int nkv, int m, int mod, int *n, int *bad) {
    char nm[200]; const uint64_t D = (uint64_t)d, hd = (uint64_t)K->hd;
#define KW(suf, nd, a, b) do { snprintf(nm, sizeof nm, "%s." suf, pre); (*n)++; krd_want(K, nm, nd, a, b, bad); } while (0)
    KW("prenorm.scale", 1, D, 0); KW("postnorm.scale", 1, D, 0);
    KW("attn.wq.weight", 2, D, (uint64_t)nh * hd); KW("attn.wk.weight", 2, D, (uint64_t)nkv * hd); KW("attn.wv.weight", 2, D, (uint64_t)nkv * hd);
    KW("attn.gate.weight", 2, D, D); KW("attn.wo.weight", 2, D, D);
    KW("attn.qknorm.qnorm.scale", 1, hd, 0); KW("attn.qknorm.knorm.scale", 1, hd, 0);
    KW("mlp.gate.weight", 2, D, (uint64_t)m); KW("mlp.up.weight", 2, D, (uint64_t)m); KW("mlp.down.weight", 2, (uint64_t)m, D);
    if (mod) KW("mod.lin", 1, 6 * D, 0);
#undef KW
}
static int krd_check(const char *path) {
    KrDit K;
    if (!krd_open(&K, path)) return 1;
    printf("krea: %s\n  %d tensores; dim %d = %d cabecas x %d (%d de chave/valor), MLP %d, %d blocos, entrada %d\n  texto: %d camadas de %d = %d cabecas (%d de chave/valor), MLP %d; passo %d; RoPE %d+%d+%d\n",
           path, K.F.g.n, K.dim, K.heads, K.hd, K.kvh, K.mlp, K.nblk, K.inch, K.tlayers, K.tdim, K.theads, K.tkvh, K.tmlp, K.tedim, K.ax[0], K.ax[1], K.ax[2]);
    int n = 0, bad = 0; char pre[80]; const uint64_t D = (uint64_t)K.dim, TD = (uint64_t)K.tdim;
#define KW(name, nd, a, b) do { n++; krd_want(&K, name, nd, a, b, &bad); } while (0)
    KW("first.weight", 2, (uint64_t)K.inch, D); KW("first.bias", 1, D, 0);
    KW("tmlp.0.weight", 2, (uint64_t)K.tedim, D); KW("tmlp.0.bias", 1, D, 0); KW("tmlp.2.weight", 2, D, D); KW("tmlp.2.bias", 1, D, 0);
    KW("tproj.1.weight", 2, D, 6 * D); KW("tproj.1.bias", 1, 6 * D, 0);
    KW("txtfusion.projector.weight", 1, (uint64_t)K.tlayers, 0);
    KW("txtmlp.0.scale", 1, TD, 0); KW("txtmlp.1.weight", 2, TD, D); KW("txtmlp.1.bias", 1, D, 0); KW("txtmlp.3.weight", 2, D, D); KW("txtmlp.3.bias", 1, D, 0);
    KW("last.norm.scale", 1, D, 0); KW("last.modulation.lin", 1, 2 * D, 0); KW("last.linear.weight", 2, D, (uint64_t)K.inch); KW("last.linear.bias", 1, (uint64_t)K.inch, 0);
#undef KW
    int nl = 0, nr = 0;
    for (;; nl++) { snprintf(pre, sizeof pre, "txtfusion.layerwise_blocks.%d", nl); char nm[120]; snprintf(nm, sizeof nm, "%s.attn.wq.weight", pre); if (!sdg_find(&K.F.g, nm)) break; krd_want_block(&K, pre, K.tdim, K.theads, K.tkvh, K.tmlp, 0, &n, &bad); }
    for (;; nr++) { snprintf(pre, sizeof pre, "txtfusion.refiner_blocks.%d", nr); char nm[120]; snprintf(nm, sizeof nm, "%s.attn.wq.weight", pre); if (!sdg_find(&K.F.g, nm)) break; krd_want_block(&K, pre, K.tdim, K.theads, K.tkvh, K.tmlp, 0, &n, &bad); }
    for (int b = 0; b < K.nblk; b++) { snprintf(pre, sizeof pre, "blocks.%d", b); krd_want_block(&K, pre, K.dim, K.heads, K.kvh, K.mlp, 1, &n, &bad); }
    int cnt[40] = {0}; for (int i = 0; i < K.F.g.n; i++) if (K.F.g.t[i].type < 40) cnt[K.F.g.t[i].type]++;
    printf("  blocos de fusao do texto: %d por camada, %d por token; tipos dos tensores:", nl, nr);
    for (int i = 0; i < 40; i++) if (cnt[i]) printf(" tipo %d: %d", i, cnt[i]);
    printf("\n  %d tensores conferidos, %d com problema; %d no arquivo fora da lista\n", n, bad, K.F.g.n - (n - bad));
    printf("RESULTADO: %s\n", bad ? "FALHOU" : "o GGUF tem tudo o que a ida do transformador usa");
    return bad ? 1 : 0;
}

/* ---------- selftest: modelo minusculo contra a referencia (tools/krea/tiny_ref.py) ---------- */
static float *krd_ref(const char *dir, const char *name, size_t want) {
    char p[1300]; snprintf(p, sizeof p, "%s/%s", dir, name);
    int64_t sz = 0; const uint8_t *b = map_file(p, &sz);
    if (!b) { fprintf(stderr, "krea-dit: nao achei %s\n", p); return NULL; }
    if (want && (size_t)sz != want * 4) { fprintf(stderr, "krea-dit: %s tem %lld bytes, esperado %zu\n", p, (long long)sz, want * 4); return NULL; }
    float *o = xalloc((size_t)sz, 1); memcpy(o, b, (size_t)sz);
    return o;
}
static int krd_cmp(const char *dir, const char *what, const char *file, const float *a, size_t n) {
    float *b = krd_ref(dir, file, n);
    if (!b) { printf("  %-44s FALHOU (sem referencia)\n", what); return 1; }
    double mx = 0, rm = 0;
    for (size_t i = 0; i < n; i++) { const double d = fabs((double)a[i] - b[i]); if (d > mx) mx = d; if (fabs((double)b[i]) > rm) rm = fabs((double)b[i]); }
    const double rel = rm > 0 ? mx / rm : mx; const int ok = rel < 2e-4 && rm > 0;
    printf("  %-44s %s  erro max/|ref|max %.2e\n", what, ok ? "OK    " : "FALHOU", rel);
    free(b);
    return ok ? 0 : 1;
}
static int krd_selftest(const char *dir) {
    char p[1300]; snprintf(p, sizeof p, "%s/tiny.gguf", dir);
    KrDit K; if (!krd_open(&K, p)) return 1;
    float *meta = krd_ref(dir, "meta.bin", 4);      /* th, tw, Nt, t */
    if (!meta) return 1;
    const int th = (int)meta[0], tw = (int)meta[1], Nt = (int)meta[2], Ni = th * tw, N = Nt + Ni, D = K.dim; const float t = meta[3];
    printf("krea-dit selftest: dim %d, %d/%d cabecas de %d, %d blocos, texto %d x %d camadas, %d fichas de imagem (%dx%d) + %d de texto, t %.3f\n", D, K.heads, K.kvh, K.hd, K.nblk, K.tdim, K.tlayers, Ni, th, tw, Nt, t);
    float *img = krd_ref(dir, "img.bin", (size_t)Ni * K.inch), *txt = krd_ref(dir, "txt.bin", (size_t)Nt * K.tlayers * K.tdim);
    if (!img || !txt) return 1;
    KrdProbe pr = { xalloc((size_t)D, 4), xalloc((size_t)6 * D, 4), xalloc((size_t)Nt * K.tdim, 4), xalloc((size_t)Nt * D, 4), xalloc((size_t)Ni * D, 4), xalloc((size_t)N * D, 4), xalloc((size_t)N * D, 4) };
    float *out = xalloc((size_t)Ni * K.inch, 4);
    if (!krd_forward(&K, img, Ni, th, tw, txt, Nt, t, out, &pr)) { printf("RESULTADO: FALHOU (a ida nao rodou)\n"); return 1; }
    int bad = 0;
    bad += krd_cmp(dir, "embedding do passo", "ref_temb.bin", pr.temb, (size_t)D);
    bad += krd_cmp(dir, "modulacoes do passo [6 x dim]", "ref_tvec.bin", pr.tvec, (size_t)6 * D);
    bad += krd_cmp(dir, "texto fundido [Nt][tdim]", "ref_txt_fused.bin", pr.txt_fused, (size_t)Nt * K.tdim);
    bad += krd_cmp(dir, "texto na largura do fluxo [Nt][dim]", "ref_txt_emb.bin", pr.txt_emb, (size_t)Nt * D);
    bad += krd_cmp(dir, "imagem na largura do fluxo [Ni][dim]", "ref_x_emb.bin", pr.x_emb, (size_t)Ni * D);
    bad += krd_cmp(dir, "depois do bloco 0 [N][dim]", "ref_blk0.bin", pr.blk0, (size_t)N * D);
    bad += krd_cmp(dir, "depois do ultimo bloco [N][dim]", "ref_blk_last.bin", pr.blk_last, (size_t)N * D);
    bad += krd_cmp(dir, "saida (velocidade) [Ni][entrada]", "ref_out.bin", out, (size_t)Ni * K.inch);
    printf("RESULTADO: %s\n", bad ? "FALHOU" : "todos passaram");
    return bad ? 1 : 0;
}

static int krd_main(int argc, char **argv) {
    if (argc >= 2 && !strcmp(argv[0], "check")) return krd_check(argv[1]);
    if (argc >= 2 && !strcmp(argv[0], "selftest")) return krd_selftest(argv[1]);
    fprintf(stderr, "uso: katana render krea-dit check <krea.gguf>\n     katana render krea-dit selftest <pasta com tiny.gguf e a referencia de tools/krea/tiny_ref.py>\n");
    return 1;
}
