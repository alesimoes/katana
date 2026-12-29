/* ============================ trellis: produtos e atencao na placa (CUDA) ===============================
 * O transformador de fluxo (tlflow.c) gasta quase tudo em duas contas: os produtos com os pesos (~87% com 4096 fichas) e a atencao.
 * As duas vao para a placa pelos kernels que o FLUX ja usa (render/fxdit_cu.c), sem kernel novo:
 *   - produto: gemm_bf16 (pesos BF16 como estao no GGUF, residentes na VRAM enquanto couberem, senao por passagem), entrada em duas
 *     metades F16 (alto + residuo, feitas na placa por cast_f32_f16), saida F32. Linhas em blocos, para a ativacao caber;
 *   - atencao: attn/attnx (softmax online, sem matriz n x n). O kernel foi escrito para o FLUX: cabecas de 128 e linhas de passo 3072.
 *     As cabecas do fluxo tambem sao de 128; as 12 cabecas ocupam as primeiras 1536 colunas de linhas de passo 3072 e a grade de
 *     lancamento pede 12 cabecas. O kernel so sabe n consultas contra n chaves: a atencao cruzada (n fichas contra m da imagem) e
 *     feita em grupos de m consultas, cada grupo contra as mesmas m chaves.
 * O resto do bloco (normas, rms, RoPE, GELU, somas) fica na CPU: e linear no numero de fichas. A ida e a volta das ativacoes pelo
 * hospedeiro custam alguns GB por chamada da rede; o proximo passo e deixar o fluxo residual na placa, como o FLUX faz.
 *
 * Fica de fora (volta 0 e quem chamou usa a CPU): peso que nao e BF16, largura que nao e multipla de 64 ou saida que nao e multipla de
 * 128, menos de 64 linhas, cabeca que nao e de 128, mais de 24 cabecas. KATANA_TRELLIS_GPU=0 desliga; sem placa NVIDIA tudo roda na CPU.
 *
 * Estado: ver docs/trellis.md (o que foi comparado com a CPU e em que tamanho). */

static struct {
    int tried, on, off;                         /* off: desligado por quem chama (comparacao com a CPU) */
    CUdptr_ x32, xh, xl, y; size_t cx32, cxh, cxl, cy;
    CUdptr_ a32, ah[3], al[3], oh, ol; size_t ca32, cah[3], cal[3], coh, col;
    float *ha; size_t cha; uint16_t *ho; size_t cho;
    double t_lin, t_att, t_io; double flop;
    size_t want;                                /* VRAM que as ativacoes da ida corrente vao pedir (tlc_plan) */
} g_tlc;

static int tlc_on(void) {
    if (g_tlc.off) return 0;
    if (!g_tlc.tried) {
        g_tlc.tried = 1;
        const char *e = getenv("KATANA_TRELLIS_GPU");
        g_tlc.on = !(e && !atoi(e)) && fxc_init();
        if (g_tlc.on) fprintf(stderr, "trellis: placa %s (CUDA), VRAM livre %.2f GB, produtos %s\n", cu_dev.name, (double)cu_dev.vram_free / 1e9, g_fc.prec ? "de 3 termos" : "F16 simples");
    }
    return g_tlc.on;
}
static int tlc_grow(CUdptr_ *b, size_t *cap, size_t need) {
    if (*cap >= need) return 1;
    cu_sync(); cu_free(*b); *b = 0; *cap = 0;
    need = (need + ((size_t)1 << 20) - 1) >> 20 << 20;
    *b = cu_alloc(need); if (!*b) return 0;
    cu_zero(*b, need); *cap = need;
    return 1;
}
static void tlc_fail(const char *what) {
    fprintf(stderr, "trellis: a placa falhou em %s (VRAM?); o resto segue na CPU\n", what);
    g_tlc.on = 0; fxc_release();
}
/* solta tudo o que e do modelo aberto (pesos na VRAM) e as ativacoes: chamar ao trocar de modelo */
static void tlc_release(void) {
    if (!g_tlc.tried || !g_fc.ok) return;
    fxc_release();
    cu_free(g_tlc.x32); cu_free(g_tlc.xh); cu_free(g_tlc.xl); cu_free(g_tlc.y); cu_free(g_tlc.a32); cu_free(g_tlc.oh); cu_free(g_tlc.ol);
    for (int i = 0; i < 3; i++) { cu_free(g_tlc.ah[i]); cu_free(g_tlc.al[i]); g_tlc.ah[i] = g_tlc.al[i] = 0; g_tlc.cah[i] = g_tlc.cal[i] = 0; }
    g_tlc.x32 = g_tlc.xh = g_tlc.xl = g_tlc.y = g_tlc.a32 = g_tlc.oh = g_tlc.ol = 0;
    g_tlc.cx32 = g_tlc.cxh = g_tlc.cxl = g_tlc.cy = g_tlc.ca32 = g_tlc.coh = g_tlc.col = 0;
}
/* quanto as ativacoes de uma ida com n fichas, m fichas de condicao, largura w e o maior lado de peso kmax vao ocupar na placa:
 * quem chama a rede avisa antes, para os pesos residentes nao tomarem esse espaco */
static void tlc_plan(int n, int m, int w, int kmax) {
    size_t ch = ((size_t)192 << 20) / ((size_t)kmax * 4) / 128 * 128; if (ch < 128) ch = 128;
    if (ch > (size_t)FXC_PAD(n)) ch = (size_t)FXC_PAD(n);
    const size_t lin = ch * (size_t)kmax * 4 * 3, mm = (size_t)(m > n ? m : n), nq = ((size_t)n + mm - 1) / mm * mm + (size_t)m;
    const size_t att = nq * 3072 * 8 + 2 * mm * 3072 * 4 + mm * 3072 * 4 + nq * (size_t)w * 4;
    g_tlc.want = lin + att + ((size_t)32 << 20);
}
/* o orcamento dos pesos residentes: o que esta livre agora menos a folga do driver, os dois buffers de passagem e o que as ativacoes
 * ainda vao crescer. Recalculado a cada produto: barato, e acompanha o crescimento das ativacoes */
static void tlc_budget(void) {
    size_t fr = 0, tot = 0; cuapi.MemGetInfo(&fr, &tot);
    size_t have = g_tlc.cx32 + g_tlc.cxh + g_tlc.cxl + g_tlc.cy + g_tlc.ca32 + g_tlc.coh + g_tlc.col;
    for (int i = 0; i < 3; i++) have += g_tlc.cah[i] + g_tlc.cal[i];
    const size_t act = g_tlc.want > have ? g_tlc.want - have : 0, keep = ((size_t)96 << 20) + ((size_t)128 << 20) + act;
    g_fc.wbudget = g_fc.wbytes + (fr > keep ? fr - keep : 0);
}

/* Y[n][saida] = X[n][entrada] W^T (sem vies). 1 = feito na placa */
static int tlc_lin(const FxDit *F, float *Y, const float *X, int n, const SdgInfo *t) {
    const int K = (int)t->dim[0], rows = (int)t->dim[1];
    if (t->type != T_BF16 || t->nd != 2 || K % 64 || rows % 128 || n < 64 || !tlc_on()) return 0;
    const double t0 = sdt_now();
    /* blocos de linhas: ate ~192 MB por buffer da placa */
    int CH = (int)(((size_t)192 << 20) / ((size_t)(K > rows ? K : rows) * 4)) / 128 * 128;
    if (CH < 128) CH = 128;
    if (CH > FXC_PAD(n)) CH = FXC_PAD(n);
    const size_t bx = (size_t)CH * K, by = (size_t)CH * rows;
    if (!tlc_grow(&g_tlc.x32, &g_tlc.cx32, bx * 4) || !tlc_grow(&g_tlc.xh, &g_tlc.cxh, bx * 2) || (g_fc.prec && !tlc_grow(&g_tlc.xl, &g_tlc.cxl, bx * 2)) || !tlc_grow(&g_tlc.y, &g_tlc.cy, by * 4)) { tlc_fail("guardar as ativacoes"); return 0; }
    tlc_budget();
    const CUdptr_ W = fxc_weight(F, t, 0);
    if (!W) { tlc_fail("enviar um peso"); return 0; }
    for (int r0 = 0; r0 < n; r0 += CH) {
        const int m = n - r0 < CH ? n - r0 : CH;
        const double ta = sdt_now();
        if (!cu_up(g_tlc.x32, X + (size_t)r0 * K, (size_t)m * K * 4)) { tlc_fail("enviar a entrada"); return 0; }
        g_tlc.t_io += sdt_now() - ta;
        if (!fxc_cast(g_tlc.x32, g_tlc.xh, g_fc.prec ? g_tlc.xl : 0, (long)m * K) || !fxc_linw(W, g_tlc.xh, g_tlc.xl, m, t, g_tlc.y, 0, 0) || !cu_sync()) { tlc_fail("um produto"); return 0; }
        const double tb = sdt_now();
        if (!cu_down(Y + (size_t)r0 * rows, g_tlc.y, (size_t)m * rows * 4)) { tlc_fail("trazer a saida"); return 0; }
        g_tlc.t_io += sdt_now() - tb;
    }
    g_tlc.t_lin += sdt_now() - t0; g_tlc.flop += 2.0 * n * rows * (double)K;
    return 1;
}

/* linhas [n] de passo ld (as primeiras w colunas) -> linhas de passo 3072 em dst (o resto fica como esta: zero) */
typedef struct { float *dst; const float *src; size_t ld; int w; } TlcPack;
static void tlc_pack_job(void *cx, int r0, int r1) { const TlcPack *j = cx; for (int r = r0; r < r1; r++) memcpy(j->dst + (size_t)r * 3072, j->src + (size_t)r * j->ld, (size_t)j->w * 4); }
typedef struct { float *O; const uint16_t *h, *l; int w; } TlcUnp;
static void tlc_unp_job(void *cx, int r0, int r1) {
    const TlcUnp *j = cx; const int w = j->w;
    for (int r = r0; r < r1; r++) {
        float *o = j->O + (size_t)r * w; const uint16_t *h = j->h + (size_t)r * w, *l = j->l ? j->l + (size_t)r * w : NULL;
        int i = 0;
#ifdef __F16C__
        for (; i + 8 <= w; i += 8) {
            __m256 v = _mm256_cvtph_ps(_mm_loadu_si128((const __m128i *)(h + i)));
            if (l) v = _mm256_add_ps(v, _mm256_cvtph_ps(_mm_loadu_si128((const __m128i *)(l + i))));
            _mm256_storeu_ps(o + i, v);
        }
#endif
        for (; i < w; i++) o[i] = f16_to_f32(h[i]) + (l ? f16_to_f32(l[i]) : 0.0f);
    }
}
/* envia src [rows] (passo ld, w colunas) como metades F16 de passo 3072 para o par de buffers `which`, com `alloc` linhas reservadas */
static int tlc_send(int which, const float *src, size_t ld, int rows, int alloc, int w) {
    const size_t el = (size_t)alloc * 3072;
    if (g_tlc.cha < el) { free(g_tlc.ha); g_tlc.ha = xalloc(el, 4); g_tlc.cha = el; }      /* xalloc zera: as colunas alem de w ficam em zero para sempre */
    if (!tlc_grow(&g_tlc.a32, &g_tlc.ca32, el * 4) || !tlc_grow(&g_tlc.ah[which], &g_tlc.cah[which], el * 2) || (g_fc.prec && !tlc_grow(&g_tlc.al[which], &g_tlc.cal[which], el * 2))) return 0;
    TlcPack pj = { g_tlc.ha, src, ld, w }; pool_for(tlc_pack_job, &pj, rows, 64);
    const double ta = sdt_now();
    if (!cu_up(g_tlc.a32, g_tlc.ha, (size_t)rows * 3072 * 4)) return 0;
    g_tlc.t_io += sdt_now() - ta;
    return fxc_cast(g_tlc.a32, g_tlc.ah[which], g_fc.prec ? g_tlc.al[which] : 0, (long)rows * 3072) && cu_sync();
}
/* a mesma interface de tl_attention (tlflow.c): Q [n], K e V [m], nh cabecas de hd lado a lado; O [n][nh*hd]. 1 = feito na placa */
static int tlc_attn(float *O, const float *Q, size_t ldq, const float *K, size_t ldk, const float *V, size_t ldv, int n, int m, int nh, int hd) {
    if (hd != 128 || nh > 24 || n < 64 || m < 64 || !tlc_on()) return 0;
    const double t0 = sdt_now();
    const int w = nh * hd, ng = (n + m - 1) / m, nq = ng * m;      /* consultas em grupos de m; a ultima sobra e lixo que ninguem le */
    const size_t no = (size_t)nq * w;
    if (!tlc_send(0, Q, ldq, n, nq, w) || !tlc_send(1, K, ldk, m, m, w) || !tlc_send(2, V, ldv, m, m, w) ||
        !tlc_grow(&g_tlc.oh, &g_tlc.coh, no * 2) || (g_fc.prec && !tlc_grow(&g_tlc.ol, &g_tlc.col, no * 2))) { tlc_fail("guardar a atencao"); return 0; }
    float sl = 1.4426950408889634f / sqrtf((float)hd);
    int N = m, ldo = w;
    for (int g = 0; g < ng; g++) {
        CUdptr_ q = g_tlc.ah[0] + (CUdptr_)g * m * 3072 * 2, ql = g_fc.prec ? g_tlc.al[0] + (CUdptr_)g * m * 3072 * 2 : 0;
        CUdptr_ o = g_tlc.oh + (CUdptr_)g * m * w * 2, ol = g_fc.prec ? g_tlc.ol + (CUdptr_)g * m * w * 2 : 0;
        void *a0[] = { &q, &g_tlc.ah[1], &g_tlc.ah[2], &o, &N, &ldo, &sl };
        void *a1[] = { &q, &g_tlc.ah[1], &g_tlc.ah[2], &ql, &g_tlc.al[1], &g_tlc.al[2], &o, &ol, &N, &ldo, &sl };
        if (!cu_launch(g_fc.prec ? g_fc.f_attx : g_fc.f_att, (N + 63) / 64, nh, 1, 128, 65536, g_fc.prec ? a1 : a0)) { tlc_fail("a atencao"); return 0; }
    }
    if (!cu_sync()) { tlc_fail("a atencao"); return 0; }
    const size_t nd = (size_t)n * w, per = g_fc.prec ? 2 : 1;
    if (g_tlc.cho < nd * per) { free(g_tlc.ho); g_tlc.ho = xalloc(nd * per, 2); g_tlc.cho = nd * per; }
    const double tb = sdt_now();
    if (!cu_down(g_tlc.ho, g_tlc.oh, nd * 2) || (g_fc.prec && !cu_down(g_tlc.ho + nd, g_tlc.ol, nd * 2))) { tlc_fail("trazer a atencao"); return 0; }
    g_tlc.t_io += sdt_now() - tb;
    TlcUnp uj = { O, g_tlc.ho, g_fc.prec ? g_tlc.ho + nd : NULL, w }; pool_for(tlc_unp_job, &uj, n, 64);
    g_tlc.t_att += sdt_now() - t0; g_tlc.flop += 4.0 * nh * hd * (double)n * m;
    return 1;
}
static void tlc_report(void) {
    if (!g_tlc.tried || !g_tlc.on) return;
    fprintf(stderr, "trellis: na placa: produtos %.1f s, atencao %.1f s (dentro disso, ida e volta das ativacoes %.1f s); pesos residentes %.0f MB, por passagem %.0f MB\n",
            g_tlc.t_lin, g_tlc.t_att, g_tlc.t_io, g_fc.wbytes / 1048576.0, g_fc.streamed / 1048576.0);
}
