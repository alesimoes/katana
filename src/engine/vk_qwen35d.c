/* ---------- modo hibrido: prompt em lote com os produtos na GPU (qwen35 denso e qwen4exp) ----------
 * As camadas ficam na CPU (estado do DeltaNet e cache KV na RAM) e os produtos das matrizes que subiram para a
 * VRAM saem em lote na GPU (vk_mm_p), B tokens por passada: cada matriz e percorrida uma vez para o lote todo, em
 * vez de uma vez por token. Convolucao e recorrencia do DeltaNet e a atencao seguem na CPU, como no qn_layers_n.
 * Matriz que nao subiu (VRAM curta) ou de formato fora do kernel (linhas ou colunas nao multiplas de 64) vai pelo
 * mm_n da CPU (ln_mul, em mm_n.c, escolhe). qwen35 denso: KATANA_VK_PASS muda o lote; qwen4exp: o lote e o da CPU
 * (KATANA_Q4_BATCH) e os buffers sao pedidos pelo q4g_setup. */
static struct {
    int ok, P;
    KvkBuf xin, y;
    float *T, *X;      /* o resto do rascunho do lote e do qn_layers_n */
    const float *in; int in_cols, in_up;       /* entrada corrente dos produtos e se ja subiu */
    const float *pre; int pre_cols;            /* entrada que ja esta transposta em xin (montada na placa); vale so para o proximo qd_in */
    double t_gpu, t_tr; long passes, prods;      /* t_tr: a parte de t_gpu gasta nas transpostas da CPU */
} vkqd;

/* BF16 no mm.comp: o peso entra so como fp16 (a mantissa do BF16 cabe nos 10 bits; nao ha resto). As duas pontas:
   acima de 65504 vira infinito, e abaixo de 6.1e-5 o fp16 e subnormal (erro absoluto ate ~3e-8 por peso, abaixo de 6e-8
   vira zero). Matriz com algum peso acima da faixa ou com mais de 1% dos pesos nao nulos abaixo dela fica na CPU.
   Vale para todo lote hibrido (qwen4exp e qwen35 denso). Conferido uma vez por matriz */
static struct { const Mat *w; int ok; } bf16_tab[4096];
static int bf16_n, bf16_bad; static double bf16_max, bf16_min = 1e30; static long bf16_sub, bf16_tot;
static int bf16_fits(const Mat *W, int rows, int cols) {
    for (int i = 0; i < bf16_n; i++) if (bf16_tab[i].w == W) return bf16_tab[i].ok;
    double mx = 0.0, mn = 1e30; long sub = 0; int naninf = 0;
    for (int r = 0; r < rows; r++) {
        const uint16_t *p = (const uint16_t *)(W->q + (size_t)r * W->stride);
        for (int k = 0; k < cols; k++) {
            if ((p[k] & 0x7f80) == 0x7f80) { naninf = 1; continue; }      /* NaN/Inf pelos bits (o build usa -ffast-math) */
            uint32_t u = (uint32_t)p[k] << 16; float v; memcpy(&v, &u, 4); v = fabsf(v);
            if (v > mx) mx = v;
            if (v > 0.0f && v < mn) mn = v;
            sub += v > 0.0f && v < 6.1035e-5f;
        }
    }
    long nz = 0;
    for (int r = 0; r < rows; r++) { const uint16_t *p = (const uint16_t *)(W->q + (size_t)r * W->stride); for (int k = 0; k < cols; k++) nz += (p[k] & 0x7fff) != 0; }
    const int ok = !naninf && mx <= 65504.0 && sub * 100 <= nz;
    if (bf16_n < 4096) { bf16_tab[bf16_n].w = W; bf16_tab[bf16_n++].ok = ok; }
    bf16_bad += !ok; bf16_sub += sub; bf16_tot += (long)rows * cols;
    if (mx > bf16_max) bf16_max = mx;
    if (mn < bf16_min) bf16_min = mn;
    return ok;
}
static void bf16_report(FILE *f) {
    if (bf16_n) fprintf(f, "BF16 no produto em lote: %d matrizes, |w| maximo %.4g, menor nao nulo %.3g, %ld de %ld pesos subnormais em fp16, %d fora da faixa (na CPU)\n",
                        bf16_n, bf16_max, bf16_min, bf16_sub, bf16_tot, bf16_bad);
}
static int qd_gpu_ok(const Mat *W, int rows, int cols) {
    if (!(W->gbuf && gpu_has(W) && W->gs == 1 && rows % 64 == 0 && cols % 64 == 0)) return 0;
    if (gpu_mm_kind(W)) return 1;
    return gpu_kind(W) == T_BF16 && W->q && bf16_fits(W, rows, cols);     /* BF16: so pelo vk_mm_p */
}

/* buffers do lote: entrada [win][P] e saida [wout][P] na VRAM e o rascunho transposto na CPU; devolve 0 sem memoria
   (lim: teto de gpu.used, 0 = sem teto proprio) */
static int vk_qd_bufs(size_t win, size_t wout, size_t P, size_t lim) {
    int fail = 0;
    const size_t used0 = gpu.used;
    if (lim && gpu.used + (win + wout) * P * 4 > lim) return 0;
    vkqd.xin = vk_wk(win * P * 4, &fail); vkqd.y = vk_wk(wout * P * 4, &fail);
    if (fail || !kvk_wait()) {
        if (vkqd.xin.b) kvk_buf_destroy(&vkqd.xin);
        if (vkqd.y.b) kvk_buf_destroy(&vkqd.y);
        gpu.used = used0;
        return 0;
    }
    vkqd.T = xalloc((win > wout ? win : wout) * P, 4);
    vkqd.P = (int)P;
    return 1;
}

static int vk_qd_build(Model *m) {
    const Config *c = &m->cfg;
    memset(&vkqd, 0, sizeof vkqd);
    if (!c->ssm_inner || c->n_expert || !gpu.vk || !vkg.coop) return 0;
    const size_t d = c->dim, qd = (size_t)c->n_heads * c->hd, H = c->hidden;
    const size_t C = dn_channels(c), inner = c->ssm_inner;
    size_t P = getenv("KATANA_VK_PASS") ? (size_t)atoi(getenv("KATANA_VK_PASS")) : 64;
    if (P < 2) return 0;
    if (P > 256) P = 256;
    size_t win = d, wout = d;
    if (inner > win) win = inner;
    if (qd > win) win = qd;
    if (H > win) win = H;
    if (C > wout) wout = C;
    if (inner > wout) wout = inner;
    if (2 * qd > wout) wout = 2 * qd;
    if (H > wout) wout = H;
    const size_t used0 = gpu.used;
    if (!vk_qd_bufs(win, wout, P, 0)) {
        fprintf(stderr, "Vulkan: sem memoria para o prompt em lote do qwen35 denso (%s): prompt token a token\n", kvk_error());
        return 0;
    }
    vkqd.X = xalloc(d * P, 4);
    vkqd.ok = 1;
    fprintf(stderr, "Vulkan: prompt do qwen35 denso em lote (ate %zu tokens por passada, %.0f MB)\n", P, (gpu.used - used0) / 1048576.0);
    return 1;
}

/* define a entrada [B][cols] dos proximos produtos */
static void qd_in(const float *A, int cols) {
    vkqd.in = A; vkqd.in_cols = cols; vkqd.in_up = A == vkqd.pre && cols == vkqd.pre_cols;
    vkqd.pre = NULL;
}

/* W x entrada corrente para os B tokens (B <= vkqd.P), so para matriz com qd_gpu_ok, em duas partes: qd_mul_send despacha
   e manda a fila para a placa; qd_mul_recv espera e devolve out [B][rows]. Entre as duas a CPU pode fazer outra conta
   (nenhum outro produto pela placa: a saida e uma so) */
static void qd_mul_send(const Mat *W, int B, int rows) {
    const int cols = vkqd.in_cols;
    const double t0 = now_sec();
    int ok = 1;
    if (!vkqd.in_up) {         /* sobe a entrada transposta [cols][B] uma vez para todos os produtos dela */
        tr_n(vkqd.T, vkqd.in, cols, B);
        vkqd.t_tr += now_sec() - t0;
        ok &= kvk_buf_write_q(vkqd.xin, 0, vkqd.T, (size_t)cols * B * 4);
        vkqd.in_up = 1;
    }
    ok &= vk_mm_p(W, vkqd.xin, vkqd.y, rows, cols, B, 0, 1);
    if (!ok || !kvk_flush()) die("falha na execucao em Vulkan (produto do lote hibrido)");
    vkqd.t_gpu += now_sec() - t0;
}
/* W x entrada corrente para B tokens com a saida num buffer da placa y [rows][B], sem leitura de volta (a proxima conta
   e na placa); a matriz fora da VRAM sai pelo mm_n da CPU e sobe transposta. Fica na fila: quem chama da o kvk_flush */
static void mm_n(float *out, const Mat *W, const float *X, XQ *xqs, int *prep, int B, int rows, int cols);     /* src/engine/mm_n.c */
static int qd_mul_dev(const Mat *W, int B, int rows, KvkBuf y, XQ *xqs, int *prep) {
    const int cols = vkqd.in_cols;
    if (B <= vkqd.P && qd_gpu_ok(W, rows, cols)) {
        int ok = 1;
        if (!vkqd.in_up) {
            const double t0 = now_sec();
            tr_n(vkqd.T, vkqd.in, cols, B);
            vkqd.t_tr += now_sec() - t0;
            ok &= kvk_buf_write_q(vkqd.xin, 0, vkqd.T, (size_t)cols * B * 4);
            vkqd.in_up = 1;
        }
        vkqd.prods++;
        return ok && vk_mm_p(W, vkqd.xin, y, rows, cols, B, 0, 1);
    }
    static float *tmp; static size_t cap;
    if (cap < (size_t)rows * B) { free(tmp); cap = (size_t)rows * B; tmp = xalloc(cap, 4); }
    int p = *prep & 1;
    mm_n(tmp, W, vkqd.in, xqs, &p, B, rows, cols);
    *prep = (*prep & 2) | (p != 0);
    tr_n(vkqd.T, tmp, rows, B);
    return kvk_buf_write_q(y, 0, vkqd.T, (size_t)rows * B * 4);
}
static void qd_mul_recv(float *out, int B, int rows) {
    const double t0 = now_sec();
    if (!kvk_buf_read(vkqd.y, 0, vkqd.T, (size_t)rows * B * 4)) die("falha na execucao em Vulkan (produto do lote hibrido)");
    const double t1 = now_sec();
    tr_n(out, vkqd.T, B, rows);
    vkqd.t_tr += now_sec() - t1;
    vkqd.t_gpu += now_sec() - t0; vkqd.prods++;
}
static void qd_mul(float *out, const Mat *W, int B, int rows) { qd_mul_send(W, B, rows); qd_mul_recv(out, B, rows); }

static void qn_layers_n(Model *m, int l0, int l1, int pos0, int B, float *X, const int *toks, int qd);     /* src/engine/forward.c */
static float *vk_qd_n(Model *m, const int *toks, int B, int pos0, int want_logits) {
    const Config *c = &m->cfg;
    const int d = c->dim;
    if (B < 1 || B > vkqd.P || pos0 < 0 || pos0 + B > c->ctx) die("lote fora do limite (Vulkan, qwen35 denso)");
    float *X = vkqd.X;
    for (int t = 0; t < B; t++) embed_row(m, X + (size_t)t * d, toks[t]);
    qn_layers_n(m, 0, c->n_layers, pos0, B, X, NULL, 1);
    vkqd.passes++;
    memcpy(m->x, X + (size_t)(B - 1) * d, d * sizeof(float));
    return want_logits ? cpu_head(m) : NULL;
}
