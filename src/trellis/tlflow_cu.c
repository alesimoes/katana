/* ============================ trellis: codificador de imagem e transformador de fluxo na placa (CUDA) ===============================
 * As duas redes (tldino.c e tlflow.c) inteiras na placa: o fluxo residual nasce, atravessa os blocos e so a saida volta ao hospedeiro.
 * De ida vao so a entrada, os vetores do passo e, se nao couberem todos, os pesos.
 *   - produtos: gemm_bf16 (fluxo) e gemm_f16 (codificador), engine/cu_ptx.c: pesos como estao no GGUF, residentes na VRAM enquanto
 *     couberem, senao por passagem (fxc_weight, render/fxdit_cu.c); entrada em duas metades F16 (alto + residuo), saida F32;
 *   - o resto do bloco: tools/cuda/tlkern.cu (engine/cu_tlkern.inc): norma, vies, rms e RoPE das cabecas, GELU, atencao de N consultas
 *     contra M chaves com cabecas de 64 ou de 128 (softmax online, sem matriz N x M), gravada por cima das proprias consultas.
 * Os produtos largos (qkv, MLP) andam em blocos de CH linhas; inteiros [n][dim] ficam so o fluxo residual (F32) e Q K V (F16, duas
 * metades): 28 KB por ficha no fluxo de 1536. Ganhos, vieses e gammas vao uma vez, num so buffer por modelo.
 *
 * tlc_flow e tlc_dino devolvem 1 se fizeram a conta; 0 = sem placa NVIDIA, forma que os kernels nao cobrem (os modelos minusculos do
 * selftest) ou falta de VRAM: quem chamou faz tudo na CPU, a reserva. KATANA_TRELLIS_GPU=0 desliga; KATANA_CUDA_PREC=fast usa o F16
 * simples (metade do tempo ou menos, erro ~100x maior: 1e-2 na rede de fluxo, fora da tolerancia).
 *
 * Estado: ver docs/trellis.md (o que foi comparado com a CPU e em que tamanho). */

enum { TB_Z, TB_XH, TB_XL, TB_H, TB_SH, TB_SL, TB_QH, TB_QL, TB_KH, TB_KL, TB_VH, TB_VL, TB_CH, TB_CL, TB_CS, TB_SN, TB_MOD, TB_IN, TB_OUT, TB_N };
static struct {
    int tried, on, off, fails;                  /* off: desligado por quem chama (comparacao com a CPU) */
    void *f_ln, *f_addv, *f_head, *f_gelu, *f_mat, *f_att[2][2];      /* f_att[cabeca de 128][precisa] */
    CUdptr_ b[TB_N]; size_t cap[TB_N];
    const uint8_t *model; CUdptr_ small;        /* de quem sao os vetores pequenos e os pesos que estao na placa */
    int *co, nco;                               /* coordenadas das tabelas de RoPE que estao na placa */
    double t_net; int calls; double flop;
} g_tlc;

static int tlc_on(void) {
    if (g_tlc.off) return 0;
    if (!g_tlc.tried) {
        g_tlc.tried = 1;
        const char *e = getenv("KATANA_TRELLIS_GPU");
        void *k = !(e && !atoi(e)) && fxc_init() ? cu_tlmod() : NULL;
        if (k) {
            g_tlc.f_ln = cu_fn(k, "tl_ln"); g_tlc.f_addv = cu_fn(k, "tl_addv"); g_tlc.f_head = cu_fn(k, "tl_head"); g_tlc.f_gelu = cu_fn(k, "tl_gelu"); g_tlc.f_mat = cu_fn(k, "tl_mat");
            g_tlc.f_att[0][0] = cu_fn(k, "tl_attn64"); g_tlc.f_att[0][1] = cu_fn(k, "tl_attnx64"); g_tlc.f_att[1][0] = cu_fn(k, "tl_attn128"); g_tlc.f_att[1][1] = cu_fn(k, "tl_attnx128");
            g_tlc.on = g_tlc.f_ln && g_tlc.f_addv && g_tlc.f_head && g_tlc.f_gelu && g_tlc.f_mat;
            for (int i = 0; i < 4; i++) { void *f = g_tlc.f_att[i >> 1][i & 1]; if (f) cuapi.FuncSetAttribute(f, 8, 65536); else g_tlc.on = 0; }
        }
        if (g_tlc.on) fprintf(stderr, "trellis: placa %s (CUDA), VRAM livre %.2f GB, produtos %s\n", cu_dev.name, (double)cu_dev.vram_free / 1e9, g_fc.prec ? "de 3 termos" : "F16 simples");
    }
    return g_tlc.on;
}
/* solta tudo o que e do modelo aberto (pesos e vetores na VRAM) e as ativacoes: chamar ao trocar de modelo */
static void tlc_release(void) {
    if (!g_tlc.tried || !g_fc.ok) return;
    fxc_release();
    for (int i = 0; i < TB_N; i++) { cu_free(g_tlc.b[i]); g_tlc.b[i] = 0; g_tlc.cap[i] = 0; }
    cu_free(g_tlc.small); g_tlc.small = 0; g_tlc.model = NULL; free(g_tlc.co); g_tlc.co = NULL; g_tlc.nco = 0;
}
static void tlc_fail(const char *what) {
    tlc_release();
    if (++g_tlc.fails >= 3) g_tlc.on = 0;       /* falta de VRAM pode ser de passagem: a proxima ida tenta de novo, ate 3 vezes */
    fprintf(stderr, "trellis: a placa falhou em %s (VRAM?); esta conta vai para a CPU, muito mais lenta%s\n", what, g_tlc.on ? "" : ", e as proximas tambem");
}
/* garante need[i] bytes em cada buffer e recalcula o orcamento dos pesos residentes: o que sobra menos a folga do driver e os dois
 * buffers de passagem. dry = 1: so diz se cabe (soltando os pesos, que voltam depois) */
static int tlc_reserve(const size_t *need, int dry) {
    const size_t keep = (size_t)(96 + 128) << 20; size_t fr = 0, tot = 0, add = 0;
    for (int i = 0; i < TB_N; i++) if (need[i] > g_tlc.cap[i]) add += need[i] - g_tlc.cap[i];
    cuapi.MemGetInfo(&fr, &tot);
    if (dry) return add + keep <= fr + g_fc.wbytes + g_fc.stgcap[0] + g_fc.stgcap[1];
    if (add) {
        if (!cu_sync()) return 0;
        if (add + keep > fr) fxc_release();
        for (int i = 0; i < TB_N; i++) if (need[i] > g_tlc.cap[i]) { cu_free(g_tlc.b[i]); g_tlc.b[i] = 0; g_tlc.cap[i] = 0; }
        for (int i = 0; i < TB_N; i++) if (need[i] > g_tlc.cap[i]) { g_tlc.b[i] = cu_alloc(need[i]); if (!g_tlc.b[i]) return 0; cu_zero(g_tlc.b[i], need[i]); g_tlc.cap[i] = need[i]; }
        cuapi.MemGetInfo(&fr, &tot);
    }
    g_fc.wbudget = g_fc.wbytes + (fr > keep ? fr - keep : 0);
    return 1;
}
/* os tamanhos de uma ida: n fichas, m fichas de condicao, largura D, MLP M, linha larga W (a maior saida F32 em blocos), com o maior bloco de linhas que couber; devolve o bloco ou 0 */
static int tlc_plan(int n, int m, int D, int M, int W, int cond, size_t in, size_t out, int half, size_t mods) {
    const size_t mm = (size_t)FXC_PAD(m > n ? m : n), lo = g_fc.prec ? 1 : 0;
    for (int ch = FXC_PAD(mm < 1024 ? (int)mm : 1024); ch >= 128; ch = ch / 2 / 128 * 128) {
        size_t s[TB_N] = {0}; const size_t c = (size_t)ch;
        s[TB_Z] = (size_t)n * D * 4;
        s[TB_XH] = c * D * 2; s[TB_XL] = lo * s[TB_XH]; s[TB_H] = c * W * 4; s[TB_SH] = c * M * 2; s[TB_SL] = lo * s[TB_SH];
        s[TB_QH] = (size_t)FXC_PAD(n) * D * 2; s[TB_QL] = lo * s[TB_QH]; s[TB_KH] = s[TB_VH] = mm * D * 2; s[TB_KL] = s[TB_VL] = lo * s[TB_KH];
        s[TB_CH] = (size_t)FXC_PAD(m) * cond * 2; s[TB_CL] = lo * s[TB_CH];
        s[TB_CS] = s[TB_SN] = (size_t)n * half * 4; s[TB_MOD] = mods * 4; s[TB_IN] = in * 4; s[TB_OUT] = out * 4;
        if (tlc_reserve(s, 1)) return tlc_reserve(s, 0) ? ch : 0;
    }
    return 0;
}

/* ---------- os kernels ---------- */
#define TB(i) g_tlc.b[TB_##i]
static int tlc_ln(CUdptr_ X, CUdptr_ Y, CUdptr_ Yl, CUdptr_ Yf, CUdptr_ scale, CUdptr_ shift, float eps, float one, int n, int D) {
    void *a[] = { &X, &Y, &Yl, &Yf, &scale, &shift, &eps, &one, &D }; return cu_launch(g_tlc.f_ln, n, 1, 1, 256, 0, a);
}
static int tlc_addv(CUdptr_ Y, CUdptr_ v, CUdptr_ g, int n, int D) { void *a[] = { &Y, &v, &g, &D }; return cu_launch(g_tlc.f_addv, n, 1, 1, 256, 0, a); }
static int tlc_head(CUdptr_ src, int lds, CUdptr_ bias, CUdptr_ gamma, CUdptr_ cs, CUdptr_ sn, int row0, int npre, int half, CUdptr_ Y, CUdptr_ Yl, int n, int nh, int hd) {
    const CUdptr_ o = (CUdptr_)row0 * nh * hd * 2; CUdptr_ y = Y + o, yl = Yl ? Yl + o : 0;
    void *a[] = { &src, &lds, &bias, &gamma, &cs, &sn, &row0, &npre, &half, &y, &yl, &nh, &hd }; return cu_launch(g_tlc.f_head, n, 1, 1, nh * 32, 0, a);
}
static int tlc_gelu(CUdptr_ H, CUdptr_ bias, int n, int M, int exact) { void *a[] = { &H, &bias, &TB(SH), &TB(SL), &M, &exact }; return cu_launch(g_tlc.f_gelu, n, 1, 1, 256, 0, a); }
static int tlc_mat(CUdptr_ X, CUdptr_ W, CUdptr_ b, CUdptr_ Y, int K, int R, long n) {
    const long g = (n * R + 255) / 256; void *a[] = { &X, &W, &b, &Y, &K, &R, &n }; return cu_launch(g_tlc.f_mat, (int)(g > 4096 ? 4096 : g), 1, 1, 256, 0, a);
}
/* atencao de Q [n] contra K V [m]; a saida fica em Q (F16, pronta para o produto de saida) */
static int tlc_attn(int n, int m, int nh, int hd) {
    int ld = nh * hd; float sl = 1.4426950408889634f / sqrtf((float)hd);
    void *a[] = { &TB(QH), &TB(KH), &TB(VH), &TB(QL), &TB(KL), &TB(VL), &TB(QH), &TB(QL), &n, &m, &ld, &sl };
    g_tlc.flop += 4.0 * ld * (double)n * m;
    return cu_launch(g_tlc.f_att[hd == 128][g_fc.prec != 0], (n + 63) / 64, nh, 1, 128, 65536, a);
}
/* produto com o peso t (ja na placa em W): mode 0 grava F32 em Y, 1 soma g * saida em Y */
static int tlc_lin(CUdptr_ W, const SdgInfo *t, CUdptr_ X, CUdptr_ XL, int n, CUdptr_ Y, int mode, CUdptr_ g) {
    g_tlc.flop += 2.0 * n * (double)t->dim[0] * (double)t->dim[1];
    return fxc_linw(W, X, XL, n, t, Y, mode, g);
}
/* o peso <base>.weight serve aos kernels? (16 bits, entrada multipla de 64, saida de 128) NULL = nao */
static const SdgInfo *tlc_w(const SdgFile *g, int in, int out, const char *fmt, int b) {
    char nm[200]; snprintf(nm, sizeof nm, fmt, b);
    const SdgInfo *t = sdg_find(g, nm);
    return t && t->nd == 2 && (t->type == T_BF16 || t->type == T_F16) && (int)t->dim[0] == in && (int)t->dim[1] == out && in % 64 == 0 && out % 128 == 0 ? t : NULL;
}
/* junta um tensor pequeno (F32, F16 ou BF16) de n valores em *p e avanca; 0 se falta ou nao tem n valores */
static int tlc_put(const SdgFile *g, float **p, size_t n, const char *fmt, int b) {
    char nm[200]; snprintf(nm, sizeof nm, fmt, b);
    const SdgInfo *t = sdg_find(g, nm);
    if (!t || sdg_elems(t) != n || (t->type != T_F32 && t->type != T_F16 && t->type != T_BF16)) { fprintf(stderr, "trellis: tensor %s ausente ou com forma inesperada\n", nm); return 0; }
    const uint8_t *d = sdg_data(g, t); float *o = *p;
    if (t->type == T_F32) memcpy(o, d, n * 4);
    else for (size_t i = 0; i < n; i++) { uint16_t h; memcpy(&h, d + 2 * i, 2); if (t->type == T_F16) o[i] = f16_to_f32(h); else { const uint32_t u = (uint32_t)h << 16; memcpy(o + i, &u, 4); } }
    *p = o + n;
    return 1;
}
/* troca de modelo: solta o anterior e envia os vetores pequenos do novo (v [n], liberado aqui) */
static int tlc_small(const SdgFile *g, float *v, size_t n) {
    tlc_release();
    g_tlc.small = cu_alloc(n * 4);
    const int ok = g_tlc.small && cu_up(g_tlc.small, v, n * 4);
    free(v); if (ok) g_tlc.model = g->base;
    return ok;
}
static void tlc_done(double t0) { g_tlc.t_net += sdt_now() - t0; g_tlc.calls++; }

/* ---------- o transformador de fluxo: mesmas contas de tlf_forward ---------- */
/* vetores pequenos de um bloco, em multiplos de D (o vies de mlp.0, de M valores, vem por ultimo) */
enum { TFS_GQ = 0, TFS_GK = 1, TFS_BQKV = 2, TFS_BO = 5, TFS_CGQ = 6, TFS_CGK = 7, TFS_NW = 8, TFS_NB = 9, TFS_CBQ = 10, TFS_CBKV = 11, TFS_CBO = 13, TFS_BM2 = 14, TFS_ONE = 15, TFS_BM0 = 16 };
/* os vetores pequenos do modelo num so bloco (memoria nova, *n valores); NULL se falta algum. Tambem serve ao caminho Vulkan (tlflow_vk.c) */
static float *tlc_flow_vec(const TlFlow *M, size_t *n) {
    const SdgFile *g = &M->F.g; const size_t D = (size_t)M->dim, S = TFS_BM0 * D + (size_t)M->mlp, tail = (size_t)M->inc * D + D + (size_t)M->outc * D + (size_t)M->outc;
    float *v = xalloc(S * (size_t)M->nblk + tail, 4), *p = v; int ok = 1;
    for (int b = 0; b < M->nblk && ok; b++) {
        ok = tlc_put(g, &p, D, "blocks.%d.self_attn.q_rms_norm.gamma", b) && tlc_put(g, &p, D, "blocks.%d.self_attn.k_rms_norm.gamma", b) && tlc_put(g, &p, 3 * D, "blocks.%d.self_attn.to_qkv.bias", b)
             && tlc_put(g, &p, D, "blocks.%d.self_attn.to_out.bias", b) && tlc_put(g, &p, D, "blocks.%d.cross_attn.q_rms_norm.gamma", b) && tlc_put(g, &p, D, "blocks.%d.cross_attn.k_rms_norm.gamma", b)
             && tlc_put(g, &p, D, "blocks.%d.norm2.weight", b) && tlc_put(g, &p, D, "blocks.%d.norm2.bias", b) && tlc_put(g, &p, D, "blocks.%d.cross_attn.to_q.bias", b)
             && tlc_put(g, &p, 2 * D, "blocks.%d.cross_attn.to_kv.bias", b) && tlc_put(g, &p, D, "blocks.%d.cross_attn.to_out.bias", b) && tlc_put(g, &p, D, "blocks.%d.mlp.mlp.2.bias", b);
        if (ok) { for (size_t i = 0; i < D; i++) *p++ = 1.0f; ok = tlc_put(g, &p, (size_t)M->mlp, "blocks.%d.mlp.mlp.0.bias", b); }
    }
    ok = ok && tlc_put(g, &p, (size_t)M->inc * D, "input_layer.weight", 0) && tlc_put(g, &p, D, "input_layer.bias", 0) && tlc_put(g, &p, (size_t)M->outc * D, "out_layer.weight", 0) && tlc_put(g, &p, (size_t)M->outc, "out_layer.bias", 0);
    if (!ok) { free(v); return NULL; }
    *n = S * (size_t)M->nblk + tail;
    return v;
}
static int tlc_flow_small(const TlFlow *M) { size_t n = 0; float *v = tlc_flow_vec(M, &n); return v ? tlc_small(&M->F.g, v, n) : 0; }
static int tlc_flow(const TlFlow *M, const float *x, const int *coords, int n, float t, const float *cond, int m, float *out, const TlfProbe *pr) {
    const FxDit *F = &M->F; const SdgFile *g = &F->g;
    const int D = M->dim, H = M->heads, hd = M->hd, U = M->mlp; const size_t D4 = (size_t)D * 4;
    if ((hd != 64 && hd != 128) || H > 32 || !tlc_w(g, D, 3 * D, "blocks.%d.self_attn.to_qkv.weight", 0) || !tlc_on()) return 0;
    const double t0 = sdt_now();
    const size_t S4 = (TFS_BM0 * (size_t)D + (size_t)U) * 4;
    const char *what = "guardar as ativacoes"; int ok = 0;
    float *mods = xalloc(6 * (size_t)D * (size_t)(M->nblk + 1), 4), *cs = NULL, *sn = NULL;
    if (!tlf_mod(M, t, mods)) { free(mods); return 0; }
    for (int b = 0; b < M->nblk; b++) {
        float *p = mods + 6 * (size_t)D * (size_t)(b + 1);
        if (!tlc_put(g, &p, 6 * (size_t)D, "blocks.%d.modulation", b)) { free(mods); return 0; }
        p -= 6 * (size_t)D; for (size_t i = 0; i < 6 * (size_t)D; i++) p[i] += mods[i];
    }
    if (g_tlc.model != g->base && !tlc_flow_small(M)) { what = "enviar os vetores do modelo"; goto done; }
    const size_t nin = (size_t)n * M->inc, nc = (size_t)m * M->cond;
    const int CH = tlc_plan(n, m, D, U, U > 3 * D ? U : 3 * D, M->cond, nin > nc ? nin : nc, (size_t)n * M->outc, hd / 2, 6 * (size_t)D * (size_t)M->nblk);
    if (!CH) goto done;
    const CUdptr_ z = TB(Z), xh = TB(XH), xl = TB(XL), h = TB(H), tail = g_tlc.small + S4 * (size_t)M->nblk;
    what = "enviar a entrada";
    if (g_tlc.nco != n || memcmp(g_tlc.co, coords, (size_t)n * 12)) {
        cs = xalloc((size_t)n * (hd / 2), 4); sn = xalloc((size_t)n * (hd / 2), 4); tlf_rope_table(cs, sn, coords, n, hd);
        if (!cu_up(TB(CS), cs, (size_t)n * (hd / 2) * 4) || !cu_up(TB(SN), sn, (size_t)n * (hd / 2) * 4)) goto done;
        free(g_tlc.co); g_tlc.co = xalloc((size_t)n * 3, sizeof(int)); memcpy(g_tlc.co, coords, (size_t)n * 12); g_tlc.nco = n;
    }
    if (!cu_up(TB(MOD), mods + 6 * (size_t)D, 6 * D4 * (size_t)M->nblk) || !cu_up(TB(IN), cond, nc * 4) || !fxc_cast(TB(IN), TB(CH), TB(CL), (long)nc) || !cu_sync()) goto done;
    if (!cu_up(TB(IN), x, nin * 4) || !tlc_mat(TB(IN), tail, tail + (size_t)M->inc * D4, z, M->inc, D, n)) goto done;
    if (pr && pr->mod) memcpy(pr->mod, mods, 6 * D4);
    if (pr && pr->emb && (!cu_sync() || !cu_down(pr->emb, z, (size_t)n * D4))) goto done;
    what = "um bloco";
    for (int b = 0; b < M->nblk; b++) {
        const CUdptr_ s = g_tlc.small + S4 * (size_t)b, mb = TB(MOD) + 6 * D4 * (size_t)b;
#define SV(k) (s + (CUdptr_)(k) * D4)
        const SdgInfo *wqkv = tlc_w(g, D, 3 * D, "blocks.%d.self_attn.to_qkv.weight", b), *wo = tlc_w(g, D, D, "blocks.%d.self_attn.to_out.weight", b), *wq = tlc_w(g, D, D, "blocks.%d.cross_attn.to_q.weight", b);
        const SdgInfo *wkv = tlc_w(g, M->cond, 2 * D, "blocks.%d.cross_attn.to_kv.weight", b), *wco = tlc_w(g, D, D, "blocks.%d.cross_attn.to_out.weight", b);
        const SdgInfo *w0 = tlc_w(g, D, U, "blocks.%d.mlp.mlp.0.weight", b), *w2 = tlc_w(g, U, D, "blocks.%d.mlp.mlp.2.weight", b);
        if (!wqkv || !wo || !wq || !wkv || !wco || !w0 || !w2) { what = "um peso de forma inesperada"; goto done; }
        CUdptr_ W, W2;
        /* atencao propria */
        if (!(W = fxc_weight(F, wqkv, 0))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH;
            if (!tlc_ln(z + (CUdptr_)r * D4, xh, xl, 0, mb + D4, mb, 1e-6f, 1.0f, k, D) || !tlc_lin(W, wqkv, xh, xl, k, h, 0, 0)) goto done;
            if (!tlc_head(h, 3 * D, SV(TFS_BQKV), SV(TFS_GQ), TB(CS), TB(SN), r, 0, 0, TB(QH), TB(QL), k, H, hd) || !tlc_head(h + D4, 3 * D, SV(TFS_BQKV + 1), SV(TFS_GK), TB(CS), TB(SN), r, 0, 0, TB(KH), TB(KL), k, H, hd)
                || !tlc_head(h + 2 * D4, 3 * D, SV(TFS_BQKV + 2), 0, 0, 0, r, 0, 0, TB(VH), TB(VL), k, H, hd)) goto done;
        }
        if (!tlc_attn(n, n, H, hd) || !(W = fxc_weight(F, wo, 0)) || !tlc_lin(W, wo, TB(QH), TB(QL), n, z, 1, mb + 2 * D4) || !tlc_addv(z, SV(TFS_BO), mb + 2 * D4, n, D)) goto done;
        /* atencao cruzada com as fichas da imagem */
        if (!(W = fxc_weight(F, wq, 0))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH;
            if (!tlc_ln(z + (CUdptr_)r * D4, xh, xl, 0, SV(TFS_NW), SV(TFS_NB), 1e-6f, 0.0f, k, D) || !tlc_lin(W, wq, xh, xl, k, h, 0, 0) || !tlc_head(h, D, SV(TFS_CBQ), SV(TFS_CGQ), 0, 0, r, 0, 0, TB(QH), TB(QL), k, H, hd)) goto done;
        }
        if (!(W = fxc_weight(F, wkv, 0))) goto done;
        for (int r = 0; r < m; r += CH) {
            const int k = m - r < CH ? m - r : CH; const CUdptr_ o = (CUdptr_)r * M->cond * 2;
            if (!tlc_lin(W, wkv, TB(CH) + o, OFF(TB(CL), o), k, h, 0, 0) || !tlc_head(h, 2 * D, SV(TFS_CBKV), SV(TFS_CGK), 0, 0, r, 0, 0, TB(KH), TB(KL), k, H, hd) || !tlc_head(h + D4, 2 * D, SV(TFS_CBKV + 1), 0, 0, 0, r, 0, 0, TB(VH), TB(VL), k, H, hd)) goto done;
        }
        if (!tlc_attn(n, m, H, hd) || !(W = fxc_weight(F, wco, 0)) || !tlc_lin(W, wco, TB(QH), TB(QL), n, z, 1, SV(TFS_ONE)) || !tlc_addv(z, SV(TFS_CBO), 0, n, D)) goto done;
        /* MLP */
        if (!(W = fxc_weight(F, w0, 0)) || !(W2 = fxc_weight(F, w2, 1))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH; const CUdptr_ zr = z + (CUdptr_)r * D4;
            if (!tlc_ln(zr, xh, xl, 0, mb + 4 * D4, mb + 3 * D4, 1e-6f, 1.0f, k, D) || !tlc_lin(W, w0, xh, xl, k, h, 0, 0) || !tlc_gelu(h, SV(TFS_BM0), k, U, 0) || !tlc_lin(W2, w2, TB(SH), TB(SL), k, zr, 1, mb + 5 * D4)) goto done;
        }
        if (!tlc_addv(z, SV(TFS_BM2), mb + 5 * D4, n, D)) goto done;
#undef SV
        if (b == 0 && pr && pr->blk0 && (!cu_sync() || !cu_down(pr->blk0, z, (size_t)n * D4))) goto done;
    }
    what = "a saida";
    { const CUdptr_ wl = tail + (size_t)M->inc * D4 + D4;
      if (!tlc_ln(z, 0, 0, z, 0, 0, 1e-5f, 0.0f, n, D) || !tlc_mat(z, wl, wl + (size_t)M->outc * D4, TB(OUT), D, M->outc, n) || !cu_sync() || !cu_down(out, TB(OUT), (size_t)n * M->outc * 4)) goto done; }
    ok = 1; tlc_done(t0);
done:
    free(mods); free(cs); free(sn);
    if (!ok) tlc_fail(what);
    return ok;
}

/* ---------- o codificador de imagem: as camadas de tld_forward, a partir das fichas ja montadas ---------- */
enum { TDS_W1 = 0, TDS_B1 = 1, TDS_L1 = 2, TDS_BQ = 3, TDS_BK = 4, TDS_BV = 5, TDS_BO = 6, TDS_W2 = 7, TDS_B2 = 8, TDS_L2 = 9, TDS_BD = 10, TDS_BU = 11 };
static float *tlc_dino_vec(const TlDino *M, size_t *n) {
    const SdgFile *g = &M->F.g; const size_t D = (size_t)M->dim, S = (TDS_BU * D + (size_t)M->mlp) * (size_t)M->layers;
    float *v = xalloc(S, 4), *p = v; int ok = 1;
    for (int l = 0; l < M->layers && ok; l++) {
        char kn[100]; snprintf(kn, sizeof kn, "layer.%d.attention.k_proj.bias", l);
        ok = tlc_put(g, &p, D, "layer.%d.norm1.weight", l) && tlc_put(g, &p, D, "layer.%d.norm1.bias", l) && tlc_put(g, &p, D, "layer.%d.layer_scale1.lambda1", l) && tlc_put(g, &p, D, "layer.%d.attention.q_proj.bias", l);
        if (ok && sdg_find(g, kn)) ok = tlc_put(g, &p, D, "layer.%d.attention.k_proj.bias", l); else p += D;      /* sem vies: zeros de xalloc */
        ok = ok && tlc_put(g, &p, D, "layer.%d.attention.v_proj.bias", l) && tlc_put(g, &p, D, "layer.%d.attention.o_proj.bias", l) && tlc_put(g, &p, D, "layer.%d.norm2.weight", l) && tlc_put(g, &p, D, "layer.%d.norm2.bias", l)
             && tlc_put(g, &p, D, "layer.%d.layer_scale2.lambda1", l) && tlc_put(g, &p, D, "layer.%d.mlp.down_proj.bias", l) && tlc_put(g, &p, (size_t)M->mlp, "layer.%d.mlp.up_proj.bias", l);
    }
    if (!ok) { free(v); return NULL; }
    *n = S;
    return v;
}
static int tlc_dino_small(const TlDino *M) { size_t n = 0; float *v = tlc_dino_vec(M, &n); return v ? tlc_small(&M->F.g, v, n) : 0; }
/* x [n][dim] entra com as fichas (classe, registros, patches) e sai normalizado; cs/sn [n - npre][hd/2]. Se falhar, x fica como entrou */
static int tlc_dino(const TlDino *M, float *x, int n, int npre, const float *cs, const float *sn) {
    const FxDit *F = &M->F; const SdgFile *g = &F->g;
    const int D = M->dim, H = M->heads, hd = M->hd, U = M->mlp; const size_t D4 = (size_t)D * 4, rot = (size_t)(n - npre) * (hd / 2) * 4;
    if ((hd != 64 && hd != 128) || H > 32 || !tlc_w(g, D, D, "layer.%d.attention.q_proj.weight", 0) || !tlc_on()) return 0;
    const double t0 = sdt_now();
    const char *what = "guardar as ativacoes"; int ok = 0;
    if (g_tlc.model != g->base && !tlc_dino_small(M)) { what = "enviar os vetores do modelo"; goto done; }
    const int CH = tlc_plan(n, n, D, U, U, 0, 0, 0, hd / 2, 0);
    if (!CH) goto done;
    const CUdptr_ z = TB(Z), xh = TB(XH), xl = TB(XL), h = TB(H);
    what = "enviar a entrada"; g_tlc.nco = 0;
    if (!cu_up(z, x, (size_t)n * D4) || !cu_up(TB(CS), cs, rot) || !cu_up(TB(SN), sn, rot)) goto done;
    what = "uma camada";
    for (int l = 0; l < M->layers; l++) {
        const CUdptr_ s = g_tlc.small + (TDS_BU * D4 + (size_t)U * 4) * (size_t)l;
#define SV(k) (s + (CUdptr_)(k) * D4)
        const SdgInfo *w[3] = { tlc_w(g, D, D, "layer.%d.attention.q_proj.weight", l), tlc_w(g, D, D, "layer.%d.attention.k_proj.weight", l), tlc_w(g, D, D, "layer.%d.attention.v_proj.weight", l) };
        const SdgInfo *wo = tlc_w(g, D, D, "layer.%d.attention.o_proj.weight", l), *w0 = tlc_w(g, D, U, "layer.%d.mlp.up_proj.weight", l), *w2 = tlc_w(g, U, D, "layer.%d.mlp.down_proj.weight", l);
        if (!w[0] || !w[1] || !w[2] || !wo || !w0 || !w2) { what = "um peso de forma inesperada"; goto done; }
        const CUdptr_ dst[3] = { TB(QH), TB(KH), TB(VH) }, dstl[3] = { TB(QL), TB(KL), TB(VL) }; CUdptr_ W, W2;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH;
            if (!tlc_ln(z + (CUdptr_)r * D4, xh, xl, 0, SV(TDS_W1), SV(TDS_B1), M->eps, 0.0f, k, D)) goto done;
            for (int i = 0; i < 3; i++)
                if (!(W = fxc_weight(F, w[i], 0)) || !tlc_lin(W, w[i], xh, xl, k, h, 0, 0) || !tlc_head(h, D, SV(TDS_BQ + i), 0, i < 2 ? TB(CS) : 0, TB(SN), r, npre, 1, dst[i], dstl[i], k, H, hd)) goto done;
        }
        if (!tlc_attn(n, n, H, hd) || !(W = fxc_weight(F, wo, 0)) || !tlc_lin(W, wo, TB(QH), TB(QL), n, z, 1, SV(TDS_L1)) || !tlc_addv(z, SV(TDS_BO), SV(TDS_L1), n, D)) goto done;
        if (!(W = fxc_weight(F, w0, 0)) || !(W2 = fxc_weight(F, w2, 1))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH; const CUdptr_ zr = z + (CUdptr_)r * D4;
            if (!tlc_ln(zr, xh, xl, 0, SV(TDS_W2), SV(TDS_B2), M->eps, 0.0f, k, D) || !tlc_lin(W, w0, xh, xl, k, h, 0, 0) || !tlc_gelu(h, SV(TDS_BU), k, U, 1) || !tlc_lin(W2, w2, TB(SH), TB(SL), k, zr, 1, SV(TDS_L2))) goto done;
        }
        if (!tlc_addv(z, SV(TDS_BD), SV(TDS_L2), n, D)) goto done;
#undef SV
    }
    what = "a saida";
    if (!tlc_ln(z, 0, 0, z, 0, 0, 1e-5f, 0.0f, n, D) || !cu_sync() || !cu_down(x, z, (size_t)n * D4)) goto done;
    ok = 1; tlc_done(t0);
done:
    if (!ok) tlc_fail(what);
    return ok;
}
static void tlc_report(void) {
    if (!g_tlc.tried || !g_tlc.on || !g_tlc.calls) return;
    fprintf(stderr, "trellis: na placa: %d idas em %.1f s (%.2f s cada, %.2f TFLOP/s); pesos residentes %.0f MB, por passagem %.0f MB\n",
            g_tlc.calls, g_tlc.t_net, g_tlc.t_net / g_tlc.calls, g_tlc.flop / (g_tlc.t_net > 0 ? g_tlc.t_net : 1) / 1e12, g_fc.wbytes / 1048576.0, g_fc.streamed / 1048576.0);
    g_tlc.calls = 0; g_tlc.t_net = 0; g_tlc.flop = 0; g_fc.streamed = 0;
}
#undef TB
