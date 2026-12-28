/* ---------- qwen4exp em Vulkan: geracao (um token) e prompt em lote ----------
   Na placa ficam os mixers do residual, as projecoes e a recorrencia do DeltaNet, as projecoes da atencao e o roteador (pesos no
   formato do GGUF; a tabela de tamanhos esta em docs/new-models.md), o especialista compartilhado e, com VRAM para as vagas, os
   especialistas roteados quentes (vk_moe_ffn_x, o cache do qwen35moe; os frios rodam na CPU). Na CPU: frios, nucleo da
   atencao esparsa, n-gramas e a projecao final. Por camada ha uma ida (saida dos especialistas) e uma volta (entrada do
   feed-forward e notas do roteador); a atencao acrescenta outra. O estado do DeltaNet mora na CPU (m->ssm, usado pelo prompt em
   lote e pelo prefixo em disco) ou na placa; q4g.loc diz onde, e q4g_home o traz de volta.
   KATANA_Q4_GPU=0 desliga. Sem memoria para tudo, o que nao couber de atencao e roteador fica na CPU; sem os mixers e o DeltaNet
   inteiros, nada vai para a placa. Entra pelo gpu_setup/vk_setup comum (dispositivo, orcamento, gpu.vxb/vob).
   Prompt em lote (q4_batch com card), partes pelos bits do KATANA_Q4_OPT: produtos densos que ja subiram num formato do
   produto em lote (qd_gpu_ok: F32, BF16 dentro da faixa do fp16, Q8_0, Q4_K, Q5_K, Q6_K; multiplos de 64) pelo vk_mm_p;
   matrizes no formato do q4mv (roteador, down/inject dos mixers, alpha/beta) pelo q4mv em lote (QO_BMV); DeltaNet inteiro
   com o estado na placa (QO_BDN); atencao: q/k/v, norma, RoPE, escrita no espelho do cache KV, nucleo e saida (QO_BATT,
   enquanto o espelho cobre a posicao; depois so o nucleo); residual X com os mixers (QO_BRES); especialistas pelo vk_moe_n
   (quentes nas vagas, frios com varios tokens em vagas temporarias, o resto na CPU, em paralelo). Ficam na CPU: chaves e
   top-k do indexador, top-k do roteador, n-gramas e a copia das linhas novas do cache KV para o cache da CPU. */
/* Uma matriz da placa (ou ate duas, com as saidas uma depois da outra: down+inject dos mixers, alpha+beta do DeltaNet).
   F32, BF16, Q8_0, Q4_K, Q5_K e Q6_K sobem pelo caminho comum (gpu_upload: layout entrelacado de 32 linhas, Mat.gbuf/gs/go,
   produto pelos kernels mv_* em vk_gmv_raw); os tipos de poucos bits (IQ3_S, IQ4_XS, IQ4_NL, Q2_0) vao para o q4mv, no
   formato do GGUF, empilhados num buffer proprio (b, p). */
typedef struct { Mat *w[2]; int rows[2], n, cols, ok; KvkBuf b; KvkPipe p; int rw, groups, tot, wide; } Q4Gm;
typedef struct { Q4Gm dA, uA, dF, uF, qkv, z, ab, out, q, k, v, o, rt, sd, sw; int sh; Mat swm; KvkBuf nA, nF, kc, vc, qn, kn, iqn; int att; Q4Gm iq, ik; KvkBuf ikn, ky; } Q4Gl;
#define Q4_SCK 64        /* pedacos maximos da atencao esparsa de um token (q4g_sel_core) */
static struct {
    int on, loc, R, rank, d, C, inner, NV, exp, defer, head, lgok;      /* head: projecao final na placa; lgok: m->logits ja veio dela */
    /* prompt em lote: nb = maior lote com os produtos na placa (0 = lote na CPU); bexp = especialistas do lote pelo vk_moe_n,
       com a soma em mo [d][B]; contadores para o q4check e o perfil */
    int nb, bexp; KvkBuf mo; long nb_tok, nb_pass, nb_sh;
    /* DeltaNet do lote na placa (bdn): qkv/z/ab/saida transpostos [linha][B], recorrencia exata dn_seq (portao sigmoide) e
       anel da convolucao pelo dn_cstate, sobre o mesmo estado da geracao (q4g.dn.st/ring) */
    /* residual do lote na placa (bres): X [B][R*d] fica em bX entre as camadas; misturadores pelo q4hc com um token por grupo
       y; down+inject pelo q4mv em lote; up pelo vk_mm_p (transpostas tr32) ou pelo q4mv; a entrada do bloco (bXb) desce
       so quando a CPU precisa dela (atencao, feed-forward) e a saida do bloco vai ao misturador pelo q4g_tr quando ja esta na
       placa (senao sobe em bY) */
    int bres; size_t rbytes, win, wout, bwsz; long nb_xk; long nb_res; KvkBuf bX, bN, bDN, bDNc, bU, bXb, bY; KvkPipe tr;
    /* cadeia densa sem idas e voltas: xbon = bXb tem a entrada do bloco corrente; yon = a saida do bloco ja esta em bU [B][d]
       (o q4g_hcw_n nao sobe Y); contadores: blocos DeltaNet sem a entrada descer, saidas que ficaram na placa, roteadores
       junto da leitura do feed-forward */
    int xbon, yon; long nb_dnx, nb_yon, nb_rtx;
    long nb_dn, nb_mv; int bx, xcols, xrows; KvkBuf bxn, bxo; int bdn; KvkBuf bqkv, bz, bab, bo, bw; KvkPipe bseq, bcst; float *abT;
    /* atencao de um token na placa enquanto o indice esparso ve todas as posicoes (pos + 1 < (top + 1) * ratio): cache KV das
       primeiras actx posicoes na VRAM (kc/vc), copia do cache da CPU; kvn = posicoes ja copiadas */
    int att1, actx, kvn, kv16, chunk, nchunk;
    /* espelho do cache KV: kcap posicoes (actx mais o que couber depois das vagas minimas, da projecao e das vagas
       temporarias, ate o contexto inteiro); nucleo da
       atencao esparsa do lote na placa (batt: att_flash na variante SEL, um grupo por token e cabeca kv, mais o portao no
       qn_gate32) com as posicoes escolhidas pelo indexador */
    int kcap, batt, alast; long nb_att; KvkPipe asel, agate; KvkBuf bqq, bqg, bsel, bns, bao;
    /* atencao do lote toda na placa (bafull): q/k/v pelo produto em lote, norma/RoPE/cache pelo qkv_post */
    int bafull; long nb_afull; KvkPipe bpost; KvkBuf bK, bV, bqt;
    KvkPipe isel, isc, irk, iou; KvkBuf iscg; long nb_isel, isel_tok, isel_diff, isel_tie, n_isplit;      /* isc/irk/iou/iscg: indexador de um token em partes (notas, posto, saida) */      /* indexador do lote na placa; conferencia contra a CPU (q4bdiff/q4check) */
    KvkBuf freq, att, part, xa;
    /* atencao esparsa de um token toda na placa (tsp: posicoes alem do regime denso, dentro do espelho): qkv_post, q e k do
       indexador pelo q4mv (iq/ik), chave do bloco que fecha no q4ikey, att_isel e att_flash (variante SEL) com B = 1; as chaves prontas sobem
       da CPU (ky por camada, ikup linhas validas); tpos/tmode: posicao e regime (1 denso, 2 esparso) do token em curso */
    int tsp, ikup, tpos, tmode; long n_tsp, n_tkey, n_tdef; KvkPipe ikey; KvkBuf iq1, ik1, iac, q1;
    /* n-gramas de um token na placa (q4ple): a CPU junta as linhas da tabela em pe (q4_ple_emb) enquanto a placa faz a
       camada anterior; pK/pV (pkey, pval) gravam K e V em pkv; o shader faz o portao, a convolucao e soma no residual X.
       pw: normas e pesos da convolucao; pr: janela da convolucao em anel (vaga = posicao mod S), mora na placa quando
       ploc (pmv: pkey/pval na placa, so se couberem sem tirar as vagas minimas; senao K e V saem na CPU junto com as
       linhas e sobem prontos para pkv) (o lote e o prefixo em disco usam q->conv: q4g_ple_home a traz de volta); ppos = proxima posicao do anel */
    int ploc, ppos, pmv; float peps; long n_ple, n_pled, n_pmv; Q4 *pq;      /* contadores: tokens, adiados, idas e voltas da janela */
    Q4Gm pK, pV; KvkBuf pe, pkv, pw, pr; KvkPipe ple;
    KvkPipe a1f, a1r;     /* defer: adiamento dos frios (vk_moe_ffn_x) */     /* exp: especialistas roteados nas vagas (vk_moe_init) */
    Q4Gl *l; Q4Gm dO, uO; KvkBuf nO;
    KvkBuf shh, shs, X, N, DN, iA, iF, U, xn, y, yc, meta, grid, qg, kb, vb, one, lg;      /* yc: frios adiados */
    VkDn dn;                    /* DeltaNet de um token (qwen35.c): buffers, estado por camada linear, passo com portao sigmoide */
    KvkPipe hc[6];
    KvkPipe fin; int fon, fwoff, fk; long n_fin;        /* q4fin: frios adiados ja na fila por ele (fon), tabela deles no meta do vk_moe (fwoff, fk) */
    struct { uint32_t t, wide; KvkPipe p; } pc[32]; int npc;
    size_t lim; int nmv, nq4;
    double t_gpu, t_cpu; long n;
} q4g;

/* buffer de trabalho, contado em gpu.used contra o limite (orcamento da placa ou KATANA_Q4_VRAM_MB) */
static KvkBuf q4g_buf(size_t bytes, int *fail) {
    KvkBuf b = { 0 };
    if (*fail) return b;
    if (gpu.used + bytes > q4g.lim) { gpu.vk_need = gpu.used + bytes; *fail = 1; return b; }
    b = kvk_buf_create(bytes < 16 ? 16 : bytes, KVK_USAGE_RW);
    if (!b.b) *fail = 1; else gpu.used += (bytes + 255) & ~(size_t)255;
    return b;
}
/* residual do lote: bX (ramos) e bDNc (inject, vive entre a leitura e a escrita do bloco) sao proprios; bDN e pequeno;
   bN vai no bw do lote quando cabe, bU na entrada dos produtos (vkqd.xin) quando cabe, a saida do bloco Xb na saida deles
   (vkqd.y) e Y no bN (a escrita do bloco nao usa mais o bN). Devolve os bytes que precisam de buffer proprio para P tokens */
static size_t q4g_res_own(const Model *m, size_t P, size_t bwsz, size_t win, size_t wout) {
    const size_t d = (size_t)m->cfg.dim, D = (size_t)m->q4->R * d, rk = (size_t)m->q4->rank, al = 256;
    size_t b = (D * P * 4 + al) + 2 * ((rk + m->q4->R) * P * 4 + al);      /* bX; bDN e bDNc */
    if (bwsz < D) b += D * P * 4 + al;
    if (win < D) b += D * P * 4 + al;
    if (wout < d) b += d * P * 4 + al;
    return b;
}
/* desfaz um q4g_buf (buffers do lote quando um dos irmaos falhou) */
static void q4g_unbuf(KvkBuf *b, size_t bytes) {
    if (b->b) { kvk_buf_destroy(b); gpu.used -= (bytes + 255) & ~(size_t)255; }
    *b = (KvkBuf){ 0 };
}
static KvkBuf q4g_vec(const float *v, size_t n, int *fail) {
    KvkBuf b = q4g_buf(n * 4, fail);
    if (!*fail && !kvk_buf_write(b, 0, v, n * 4)) *fail = 1;
    return b;
}
/* tipos do q4mv: os de poucos bits e, para as matrizes de poucas linhas, BF16, Q8_0 e F32 */
static int q4g_type(uint32_t t) { return t == T_IQ3_S || t == T_IQ4_XS || t == T_BF16 || t == T_IQ4_NL || t == T_Q2_0 || t == T_Q8_0 || t == T_F32; }
static int q4g_common(uint32_t t) { return t == T_F32 || t == T_BF16 || t == T_Q8_0 || t == T_Q4_K || t == T_Q5_K || t == T_Q6_K; }
static uint32_t q4g_t(const Mat *W) { return W->q ? W->type : T_F32; }
static Mat **q4g_upl; static int q4g_nupl, q4g_cupl;      /* matrizes que subiram pelo caminho comum (para desfazer) */
/* linhas a partir das quais a matriz vai pelo caminho comum; KATANA_Q4_MVROWS so para o teste com o modelo minusculo, que
   nao tem matriz de 512 linhas (tools/tinymodel/qwen4exp_test.sh) */
static int q4g_mvrows(void) {
    static int v;
    if (!v) v = getenv("KATANA_Q4_MVROWS") && atoi(getenv("KATANA_Q4_MVROWS")) > 0 ? atoi(getenv("KATANA_Q4_MVROWS")) : 512;
    return v;
}
/* sobe k matrizes de mesmo tipo e largura; q4mv = 1 forca o q4mv, 2 o q4mv no modo largo (q4g_test) */
static Q4Gm q4g_mat(Mat *const *Ws, const size_t *rows, int k, size_t cols, int *fail, int q4mv) {
    Q4Gm g = { 0 };
    const uint32_t t = q4g_t(Ws[0]);
    for (int i = 0; i < k; i++) if (!(t == T_F32 ? (const void *)Ws[i]->f : (const void *)Ws[i]->q) || q4g_t(Ws[i]) != t || !(q4g_type(t) || q4g_common(t))) { *fail = 1; return g; }
    if (*fail) return g;
    g.cols = (int)cols; g.n = k;
    for (int i = 0; i < k; i++) { g.w[i] = Ws[i]; g.rows[i] = (int)rows[i]; g.tot += (int)rows[i]; }
    /* poucas linhas (roteador 256, down dos mixers 256+4, alpha/beta 2x32, portao 1): os mv_* tem uma faixa por linha
       e ficam com a placa ociosa (medido no q4gpu: down dos mixers 4.6 -> 16.1 ms/token, roteador 0.6 -> 6.7); o q4mv,
       com um subgrupo por linha, fica com elas */
    if (q4g_common(t) && gpu.vk && ((!q4mv && g.tot >= q4g_mvrows()) || !q4g_type(t))) {
        /* fundidas no arquivo, uma logo depois da outra (down+inject): sobe como uma matriz so, um despacho */
        if (k == 2 && Ws[1]->q && Ws[1]->q == Ws[0]->q + rows[0] * Ws[0]->stride) { g.n = 1; g.rows[0] = g.tot; }
        for (int i = 0; i < g.n; i++) {
            if (gpu.used + gpu_mat_bytes(Ws[i], g.rows[i], cols) > q4g.lim) { gpu.vk_need = gpu.used + gpu_mat_bytes(Ws[i], g.rows[i], cols); *fail = 1; return g; }
            gpu_upload(Ws[i], g.rows[i], cols, "q4");
            if (!Ws[i]->gbuf) { *fail = 1; return g; }
            if (q4g_nupl == q4g_cupl) { q4g_cupl = q4g_cupl ? 2 * q4g_cupl : 256; q4g_upl = realloc(q4g_upl, q4g_cupl * sizeof(Mat *)); if (!q4g_upl) die("sem memoria"); }
            q4g_upl[q4g_nupl++] = Ws[i];
        }
        q4g.nmv++;
        g.ok = 1;
        return g;
    }
    const int blk = t == T_IQ4_NL || t == T_Q8_0 || t == T_F32 ? 32 : t == T_Q2_0 ? 64 : t != T_BF16 || cols % 256 == 0 ? 256 : cols % 64 == 0 ? 64 : (int)cols;
    if (!q4g_type(t) || cols % blk || (t == T_BF16 && blk % 2)) { *fail = 1; return g; }
    const int nb = (int)(cols / blk);
    const size_t src = t == T_BF16 ? (size_t)blk * 2 : t == T_F32 ? (size_t)blk * 4 : qbytes(t, blk), dst = (src + 3) & ~(size_t)3;
    g.rw = (int)(nb * dst / 4);
    g.b = q4g_buf((size_t)g.tot * nb * dst, fail);
    if (*fail) return g;
    uint8_t *tmp = xalloc((size_t)1 << 20, 1);
    size_t off = 0, n = 0;
    for (int i = 0; i < k; i++)
        for (size_t r = 0; r < rows[i]; r++)
            for (int b = 0; b < nb; b++) {
                const uint8_t *s = t == T_F32 ? (const uint8_t *)(Ws[i]->f + r * cols) + (size_t)b * src : Ws[i]->q + r * Ws[i]->stride + (size_t)b * src;     /* F32 (ssm_beta_alpha do Qwen4) mora em f */
                if (n + dst > ((size_t)1 << 20)) { if (!kvk_buf_write_q(g.b, off, tmp, n)) *fail = 1; off += n; n = 0; }
                if (t == T_IQ3_S || t == T_IQ4_NL || t == T_Q2_0 || t == T_Q8_0) { memcpy(tmp + n, s, 2); tmp[n + 2] = tmp[n + 3] = 0; memcpy(tmp + n + 4, s + 2, src - 2); }     /* a escala ganha 2 bytes: o resto alinha em 32 bits */
                else { memset(tmp + n + dst - 4, 0, 4); memcpy(tmp + n, s, src); }
                n += dst;
            }
    if (n && !kvk_buf_write_q(g.b, off, tmp, n)) *fail = 1;
    if (!kvk_wait()) *fail = 1;
    free(tmp);
    /* largas de poucas linhas (down dos mixers 260 x 8192, roteador 256 x 2048): uma linha por grupo, as colunas
       repartidas entre os 8 subgrupos; com um subgrupo por linha so ~33 grupos ocupam a placa */
    g.wide = q4mv == 2 || (q4mv != 1 && g.tot < 512 && cols >= 2048);
    g.groups = g.wide ? g.tot : (g.tot + 7) / 8;        /* 8 subgrupos de 32 por grupo */
    q4g.nq4++;
    for (int i = 0; i < q4g.npc; i++) if (q4g.pc[i].t == t && q4g.pc[i].wide == (uint32_t)g.wide) { g.p = q4g.pc[i].p; g.ok = 1; return g; }
    if (q4g.npc == 32) { *fail = 1; return g; }
    const uint32_t id[2] = { 0, 1 }, val[2] = { t, (uint32_t)g.wide };
    g.p = kvk_pipe_create(q4mv_spv, sizeof q4mv_spv, 4, 24, id, val, 2);
    if (!g.p.p) { *fail = 1; return g; }
    q4g.pc[q4g.npc].t = t; q4g.pc[q4g.npc].wide = (uint32_t)g.wide; q4g.pc[q4g.npc++].p = g.p;
    g.ok = 1;
    return g;
}
/* matrizes do q4mv por Mat (produto em lote: ln_mul_alt e alpha/beta do DeltaNet do lote): matriz g, primeira linha r0 */
typedef struct { const Mat *w; const Q4Gm *g; int r0; } Q4Gx;
static Q4Gx *q4g_x; static int q4g_nx;
static void q4g_xreg(const Q4Gm *g) {
    if (!g->ok || !g->b.b || g->tot >= q4g_mvrows()) return;      /* grandes no q4mv (tipos de poucos bits): o lote por linha nao compensa */
    for (int i = 0, r0 = 0; i < g->n; r0 += g->rows[i], i++) {
        q4g_x = realloc(q4g_x, (size_t)(q4g_nx + 1) * sizeof *q4g_x);
        if (!q4g_x) die("sem memoria");
        q4g_x[q4g_nx++] = (Q4Gx){ g->w[i], g, r0 };
        if (g->cols > q4g.xcols) q4g.xcols = g->cols;
        if (g->rows[i] > q4g.xrows) q4g.xrows = g->rows[i];
    }
}
/* com adaptador de baixo posto a matriz sai deste caminho (o q4mv em lote nao o soma): vai pelo vk_mm_p ou pela CPU */
static const Q4Gx *q4g_xfind(const Mat *W) { if (W->lr) return NULL; for (int i = 0; i < q4g_nx; i++) if (q4g_x[i].w == W) return &q4g_x[i]; return NULL; }
/* q4mv de B tokens: entrada natural x [B][cols]; saida o [B][rows] (ost = rows) ou transposta [rows][B] (ost = -1) */
static int q4g_mv_n(const Q4Gx *e, int rows, KvkBuf x, KvkBuf o, int ost, int B) {
    const KvkBuf b[4] = { e->g->b, x, o, q4g.grid };
    const int pc[6] = { rows, e->g->rw, 0, e->g->cols, e->r0, ost };
    return kvk_dispatch(e->g->p, b, 4, pc, sizeof pc, (uint32_t)(e->g->wide ? rows : (rows + 7) / 8), (uint32_t)B, 1);
}
static int q4g_tr(KvkBuf a, KvkBuf o, int C, int B, int ld) {
    const KvkBuf b[2] = { a, o };
    const int pc[3] = { C, B, ld };
    return kvk_dispatch(q4g.tr, b, 2, pc, sizeof pc, (uint32_t)((C + 15) / 16), (uint32_t)((B + 15) / 16), 1);
}
static int q4g_hc_n(int mode, KvkBuf a, KvkBuf b, KvkBuf o, float eps, uint32_t groups, int B) {
    const KvkBuf bb[3] = { a, b, o };
    return kvk_dispatch(q4g.hc[mode], bb, 3, &eps, 4, groups, (uint32_t)B, 1);
}
static int q4g_ln_alt(float *out, const Mat *W, const float *X, int B, int rows, int cols) {
    const Q4Gx *e = q4g.bx && (q4_opt & QO_BMV) && B <= q4g.nb ? q4g_xfind(W) : NULL;
    if (!e || cols != e->g->cols || cols > q4g.xcols || rows > q4g.xrows) return 0;
    if (!kvk_buf_write_q(q4g.bxn, 0, X, (size_t)B * cols * 4) || !q4g_mv_n(e, rows, q4g.bxn, q4g.bxo, rows, B)
        || !kvk_buf_read(q4g.bxo, 0, out, (size_t)B * rows * 4)) die("falha na execucao em Vulkan (q4mv do lote)");
    q4g.nb_mv++;
    return 1;
}
/* qual misturador da camada e h (att ou ffn): norma na placa e as matrizes */
static const Q4Gx *q4g_hcx(const Mat *down) { return q4g.bx ? q4g_xfind(down) : NULL; }     /* o residual exige QO_BMV (q4_res_card) */
/* bloco DeltaNet de B tokens todo na placa a partir da entrada que o misturador deixou em bXb (q4g_dn_n): qkv e z pelo
   produto em lote, [alpha|beta] juntos no q4mv, saida pelo produto em lote; ai a entrada do bloco nao precisa descer */
static int q4g_dn_card(const Model *m, const Layer *L, int B) {
    const Config *c = &m->cfg;
    const int d = c->dim, NV = q4g.NV;
    if (!L->lin || !q4g.bdn || !(q4_opt & QO_BDN) || B > q4g.nb || B > vkqd.P || !q4g.bx || !(q4_opt & QO_BMV)) return 0;
    const Q4Gx *ea = q4g_xfind(&L->walpha), *eb = q4g_xfind(&L->wbeta);
    return ea && eb && ea->g == eb->g && eb->r0 == ea->r0 + NV && d <= q4g.xcols
        && qd_gpu_ok(&L->wqkv, q4g.C, d) && qd_gpu_ok(&L->wz, c->ssm_inner, d) && qd_gpu_ok(&L->wssm_out, d, c->ssm_inner);
}
/* roteador da camada pelo q4mv em lote, como o ln_mul do q4_moe o faria (mesma matriz, mesmo kernel): devolve a entrada
   do registro ou NULL se o ln_mul iria por outro caminho */
static const Q4Gx *q4g_rt_x(const Model *m, const Layer *L, int B) {
    const int d = m->cfg.dim, E = m->cfg.n_expert;
    if (B <= vkqd.P && qd_gpu_ok(&L->router, E, d)) return NULL;
    if (ln_mul_alt != q4g_ln_alt || !q4g.bx || !(q4_opt & QO_BMV) || B > q4g.nb) return NULL;
    const Q4Gx *e = q4g_xfind(&L->router);
    return e && d == e->g->cols && d <= q4g.xcols && E <= q4g.xrows ? e : NULL;
}
/* camada de atencao do lote sem leituras no meio (src/engine/vk_q4att.c, bit QO_ACH) */
static int q4g_ach_ok(const Model *m, int l, int B);
static int q4g_ach_keys(Model *m, int l, int pos0, int B);
static int q4g_ach_mv(const Mat *W, int rows, KvkBuf o, int B, const Q4Gm *alt);
static int q4g_ach_kvq(const Model *m, int l, int pos0, int B);
static int q4g_ach_rd(const Model *m, KvkBuf *rb, void **dst, size_t *nn, int k);
static void q4g_ach_put(Model *m);
static void q4g_ach_stats(FILE *f);
static void q4g_kv_rows(Model *m, const Layer *L, int pos0, int B, const uint8_t *kb, const uint8_t *vb, float *row);
/* le os ramos de B tokens na placa: Xb [B][d] (desce) = entrada do bloco; o inject (saida do modo 1, fora do lugar) fica em bDNc para o q4g_hcw_n.
   part 0 (camada l): se o bloco DeltaNet roda todo na placa, a entrada nao desce. part 1: o roteador (notas em q4_scr(15),
   q4_lgr) e a entrada transposta dos especialistas (vkbm.xf, mo zerado) vao na mesma fila e descem na mesma leitura */
static int q4g_hcr_n(Model *m, const Q4Hc *h, KvkBuf norm, int B, float *Xb, int l, int part) {
    const Q4 *q = m->q4;
    const int d = m->cfg.dim, R = q->R, D = R * d, rk = q->rank;
    const float eps = m->cfg.eps;
    const Q4Gx *e = q4g_hcx(&h->down);
    int ok = e && e->r0 == 0 && e->g->tot == rk + R;
    ok = ok && q4g_hc_n(0, q4g.bX, norm, q4g.bN, eps, (uint32_t)R, B)
         && q4g_mv_n(e, rk + R, q4g.bN, q4g.bDN, rk + R, B)
         && q4g_hc_n(1, q4g.bDN, q4g.bDN, q4g.bDNc, eps, (uint32_t)((rk + R + 255) / 256), B);
    if (ok && B <= vkqd.P && qd_gpu_ok(&h->up, D, rk))       /* up pelo produto em lote: entrada [rk][B], saida [D][B] */
        { ok = q4g_tr(q4g.bDNc, vkqd.xin, rk, B, rk + R) && vk_mm_p(&h->up, vkqd.xin, vkqd.y, D, rk, B, 0, 1) && q4g_tr(vkqd.y, q4g.bU, B, D, B); vkqd.prods++; }
    else if (ok) {      /* up no q4mv: entrada compacta [B][rk] */
        const Q4Gx *eu = q4g_xfind(&h->up);
        ok = eu && eu->g->cols == rk && (size_t)rk <= q4g.win && q4g_tr(q4g.bDNc, vkqd.xin, rk, B, rk + R) && q4g_tr(vkqd.xin, q4g.bDN, B, rk, B)
             && q4g_mv_n(eu, D, q4g.bDN, q4g.bU, D, B);
    }
    vkqd.in_up = 0;
    ok = ok && q4g_hc_n(2, q4g.bN, q4g.bU, q4g.bXb, eps, (uint32_t)((d + 255) / 256), B);
    /* a entrada do bloco ja fica transposta na entrada dos produtos: o primeiro qd_in(Xb) do bloco nao a sobe de novo */
    const int keep = ok && B <= vkqd.P && q4g.bXb.b != vkqd.xin.b && q4g.tr.p && q4g_tr(q4g.bXb, vkqd.xin, d, B, d);
    const Layer *L = &m->layers[l];
    q4g.xbon = ok; q4g.yon = 0; q4_lgr = 0;
    if (!part && keep && q4g_dn_card(m, L, B)) {        /* a entrada fica na placa (bXb e a copia transposta) */
        if (!ok) die("falha na execucao em Vulkan (residual do lote)");
        vkqd.pre = Xb; vkqd.pre_cols = d; q4g.nb_xk++; q4g.nb_dnx++;
        q4g.nb_res++;
        return 1;
    }
    if (!part && keep && q4g_ach_ok(m, l, B)) {     /* atencao: a entrada tambem fica; so a saida do ik desce (q4g_ach_keys) */
        vkqd.pre = Xb; vkqd.pre_cols = d; q4g.nb_xk++;
        q4g.nb_res++;
        return 1;
    }
    KvkBuf rb[4] = { q4g.bXb, q4g.bXb }; void *dst[4] = { Xb, NULL }; size_t nn[4] = { (size_t)B * d * 4, 0 };
    int k = 1;
    const Q4Gx *er = part ? q4g_rt_x(m, L, B) : NULL;
    float *LG = NULL;
    if (er && ok) {
        const int E = m->cfg.n_expert;
        LG = q4_scr(15, (size_t)B * E);
        ok = q4g_mv_n(er, E, q4g.bXb, q4g.bxo, E, B);
        rb[1] = q4g.bxo; dst[1] = LG; nn[1] = (size_t)B * E * 4; k = 2;
    }
    if (part && ok && q4g.bexp && B <= q4g.nb && q4g.tr.p) {      /* especialistas: entrada transposta e soma zerada antes da leitura */
        ok = vk_zero(q4g.mo, d * B) && q4g_tr(q4g.bXb, vkbm.xf, d, B, d);
        vk_moe_xon = 1;
    }
    const int kr = k;
    if (part) k = q4g_ach_rd(m, rb, dst, nn, k);       /* linhas novas do cache KV da atencao desta camada na mesma leitura */
    ok = ok && kvk_buf_readv(rb, dst, nn, k);
    if (!ok) die("falha na execucao em Vulkan (residual do lote)");
    if (k > kr) q4g_ach_put(m);
    if (kr == 2) { q4_lgr = 1; q4g.nb_mv++; q4g.nb_rtx++; }
    if (keep) { vkqd.pre = Xb; vkqd.pre_cols = d; q4g.nb_xk++; }
    q4g.nb_res++;
    return 1;
}
/* escreve a saida do bloco Y [B][d] nos ramos de X (na placa) com o inject que o q4g_hcr_n deixou */
static void q4g_hcw_n(Model *m, const float *Y, int B) {
    const int d = m->cfg.dim, R = m->q4->R;
    const int yon = q4g.yon;        /* saida ja transposta na placa (q4g_dn_n, q4g_att_full, q4g_moe_n): Y nao vale */
    q4g.yon = 0; q4g.xbon = 0;
    if ((!yon && !kvk_buf_write_q(q4g.bY, 0, Y, (size_t)B * d * 4)) || !q4g_hc_n(3, yon ? q4g.bU : q4g.bY, q4g.bDNc, q4g.bX, 0, (uint32_t)(((size_t)R * d + 255) / 256), B))
        die("falha na execucao em Vulkan (residual do lote)");
}
/* saida do bloco y [d][B] (placa) -> bU [B][d] para o q4g_hcw_n; bU pode ser a entrada dos produtos */
static int q4g_yout(KvkBuf y, int B) {
    if (!q4_res_card() || !q4g.tr.p || !q4g_tr(y, q4g.bU, B, q4g.d, B)) return 0;
    vkqd.in_up = 0; vkqd.pre = NULL;
    q4g.yon = 1; q4g.nb_yon++;
    return 1;
}
/* X da placa <-> CPU (inicio/fim do lote, n-gramas, conferencia camada a camada) */
static void q4g_res_io(float *X, int B, int up) {
    const size_t n = (size_t)B * q4g.R * q4g.d * 4;
    if (!(up ? kvk_buf_write_q(q4g.bX, 0, X, n) : kvk_buf_read(q4g.bX, 0, X, n))) die("falha na execucao em Vulkan (residual do lote)");
}
static int q4_res_card(void) { return q4_card && q4g.bres && (q4_opt & QO_BRES) && (q4_opt & QO_BMV); }
static int q4_hcr_card(Model *m, const Q4Hc *h, int B, float *out) {
    const Q4 *q = m->q4;
    for (int l = 0; l < m->cfg.n_layers; l++) {
        if (h == &q->l[l].att) return q4g_hcr_n(m, h, q4g.l[l].nA, B, out, l, 0);
        if (h == &q->l[l].ffn) return q4g_hcr_n(m, h, q4g.l[l].nF, B, out, l, 1);
    }
    return 0;
}
static void q4_hcw_card(Model *m, const float *y, int B) { q4g_hcw_n(m, y, B); }
static Q4Gm q4g_mat1(Mat *W, size_t rows, size_t cols, int *fail) { Mat *a[1] = { W }; return q4g_mat(a, &rows, 1, cols, fail, 0); }
/* sonda xK (vk_nx > 1): o q4mv com NX entradas, pipeline por (formato, largo, NX) */
static struct { uint32_t t, wide, nx; KvkPipe p; } q4g_px[24]; static int q4g_npx;      /* pipelines da sonda xK; fora da funcao para o gpu_suspend os esquecer */
static int q4g_mv_x(const Q4Gm *g, KvkBuf x, KvkBuf o) {
    const uint32_t t = q4g_t(g->w[0]);
    if (t != T_Q8_0 && t != T_BF16 && t != T_F32) { fprintf(stderr, "q4gpu: sonda xK sem o formato %u no q4mv\n", t); return 0; }
    KvkPipe *pp = NULL;
    for (int i = 0; i < q4g_npx; i++) if (q4g_px[i].t == t && q4g_px[i].wide == (uint32_t)g->wide && q4g_px[i].nx == (uint32_t)vk_nx) pp = &q4g_px[i].p;
    if (!pp) {
        if (q4g_npx == 24) return 0;
        const uint32_t id[2] = { 0, 1 }, val[2] = { t, (uint32_t)g->wide };
        q4g_px[q4g_npx].p = vk_nx == 2 ? kvk_pipe_create(q4mv_x2_spv, sizeof q4mv_x2_spv, 4, 24, id, val, 2)
                  : vk_nx == 4 ? kvk_pipe_create(q4mv_x4_spv, sizeof q4mv_x4_spv, 4, 24, id, val, 2)
                  : kvk_pipe_create(q4mv_x8_spv, sizeof q4mv_x8_spv, 4, 24, id, val, 2);
        if (!q4g_px[q4g_npx].p.p) return 0;
        q4g_px[q4g_npx].t = t; q4g_px[q4g_npx].wide = (uint32_t)g->wide; q4g_px[q4g_npx].nx = (uint32_t)vk_nx;
        pp = &q4g_px[q4g_npx++].p;
    }
    const KvkBuf b[4] = { g->b, x, o, q4g.grid };
    const int pc[6] = { g->tot, g->rw, 0, g->cols, g->cols, g->tot };      /* r0 = passo das entradas, ost = das saidas */
    return kvk_dispatch(*pp, b, 4, pc, sizeof pc, (uint32_t)g->groups, 1, 1);
}
/* adaptadores da especializacao (KATANA_SPEC) das matrizes de g, somados depois do produto: o q4mv e o vk_gmv_raw so leem o
   peso base. So existem em matrizes sozinhas no buffer com a saida na posicao 0 (spec_lr_ok) */
static int q4g_mv_lr(const Q4Gm *g, KvkBuf x, KvkBuf o, int oofs) {
    for (int i = 0; i < g->n; oofs += g->rows[i], i++) {
        if (!g->w[i]->lr) continue;
        if (oofs) { fprintf(stderr, "qwen4exp: adaptador fora da posicao 0 da saida\n"); return 0; }
        if (!vk_lr(g->w[i]->lr, x, o, g->rows[i], g->cols, 1, 0)) return 0;
    }
    return 1;
}
static int q4g_mv(const Q4Gm *g, KvkBuf x, KvkBuf o, int oofs) {
    if (vk_nx > 1 && g->b.b) return q4g_mv_x(g, x, o);
    if (vk_nx > 1 && q4g_t(g->w[0]) != T_Q8_0) {     /* sonda xK sem variante deste formato (BF16 largo): K lancamentos, limite de cima */
        const int nx = vk_nx;
        int ok = 1;
        vk_nx = 1;
        for (int k = 0; k < nx && ok; k++) ok = q4g_mv(g, x, o, oofs);
        vk_nx = nx;
        return ok;
    }
    if (g->b.b) {
        const KvkBuf b[4] = { g->b, x, o, q4g.grid };
        const int pc[6] = { g->tot, g->rw, oofs, g->cols, 0, 0 };
        return kvk_dispatch(g->p, b, 4, pc, sizeof pc, (uint32_t)g->groups, 1, 1) && q4g_mv_lr(g, x, o, oofs);
    }
    int ok = 1;
    const int o0 = oofs;
    for (int i = 0; i < g->n && ok; oofs += g->rows[i], i++) {
        const Mat *W = g->w[i];
        ok = vk_gmv_raw(gpu_kind(W), *(const KvkBuf *)W->gbuf, x, o, x, g->rows[i], g->cols, 0, 0, W->gs, W->go, 0, oofs);
    }
    return ok && q4g_mv_lr(g, x, o, o0);
}
/* produtos do DeltaNet de um token (vk_dn_1): parte 0 qkv, 1 z, 2 [alpha|beta], 3 saida (so grava) */
static int q4g_dn_mv(Model *m, const Layer *L, int part, KvkBuf x, KvkBuf o, int mode) {
    const Q4Gl *G = &q4g.l[L - m->layers];
    (void)mode;
    /* z e [alpha|beta] leem a mesma entrada do qkv, que o vk_dn_1 despacha logo antes, e gravam em buffers proprios: a
       barreira do qkv ja deixa a entrada visivel e os tres produtos podem rodar juntos na placa (o [alpha|beta], de 64
       linhas, sozinho deixava a placa quase toda parada). Mesmos kernels e mesmos dados: so muda quando cada um roda */
    if (part == 1 || part == 2) kvk_set_auto_barrier(0);
    const int ok = q4g_mv(part == 0 ? &G->qkv : part == 1 ? &G->z : part == 2 ? &G->ab : &G->out, x, o, 0);
    kvk_set_auto_barrier(1);
    return ok;
}
/* chamado pelo vk_setup (dispositivo, orcamento e gpu.vxb/vob prontos); devolve 0 se nada foi para a placa */
static int q4g_setup(Model *m, const KvkInfo *I) {
    const Config *c = &m->cfg;
    Q4 *q = m->q4;
    const size_t d = c->dim, D = q->R * d, C = dn_channels(c), nv = c->ssm_rank, qd = (size_t)c->n_heads * c->hd, kvd = (size_t)c->n_kv * c->hd;
    int fail = 0;
    memset(&q4g, 0, sizeof q4g);
    free(q4g_x); q4g_x = NULL; q4g_nx = 0; ln_mul_alt = NULL;      /* registro do q4mv em lote: junto do q4g */
    gpu.mv_host = 0;        /* os produtos da CPU nao vao para a placa: so o caminho do q4g_token usa os pesos que subiram */
    if (getenv("KATANA_Q4_GPU") && atoi(getenv("KATANA_Q4_GPU")) == 0) return 0;
    if (c->ssm_state != 128 || c->ssm_inner != (int)nv * 128 || c->ssm_conv != 4) return 0;
    if (I->subgroup_size != 32 || I->max_wg_invocations < 512) return 0;      /* q4hc, passo do DeltaNet e q4mv */
    q4g.lim = getenv("KATANA_Q4_VRAM_MB") ? (size_t)atol(getenv("KATANA_Q4_VRAM_MB")) << 20 : (size_t)gpu_budget();
    const size_t used0 = gpu.used;
    q4g.R = q->R; q4g.rank = q->rank; q4g.d = (int)d; q4g.C = (int)C; q4g.inner = c->ssm_inner; q4g.NV = (int)nv;
    q4g.l = xalloc(c->n_layers, sizeof(Q4Gl));
    const double t0 = now_sec();
    q4g.grid = q4g_buf(sizeof q_iq3s_grid, &fail);
    if (!fail && !kvk_buf_write(q4g.grid, 0, q_iq3s_grid, sizeof q_iq3s_grid)) fail = 1;
    q4g.X = q4g_buf(D * 4, &fail); q4g.N = q4g_buf(D * 4, &fail); q4g.U = q4g_buf(D * 4, &fail);
    q4g.DN = q4g_buf((q->rank + q->R) * 4, &fail); q4g.iA = q4g_buf((q->rank + q->R) * 4, &fail); q4g.iF = q4g_buf((q->rank + q->R) * 4, &fail);
    q4g.xn = q4g_buf((d + c->n_expert) * 4, &fail); q4g.y = q4g_buf(d * 4, &fail); q4g.yc = q4g_buf(d * 4, &fail);
    q4g.meta = q4g_buf(16, &fail);
    q4g.qg = q4g_buf(2 * qd * 4, &fail); q4g.kb = q4g_buf(kvd * 4, &fail); q4g.vb = q4g_buf(kvd * 4, &fail);
    const uint32_t hid[4] = { 0, 1, 2, 3 };
    q4g.shh = q4g_buf((size_t)c->hidden * 4, &fail); q4g.shs = q4g_buf((d + 1) * 4, &fail);
    for (int k = 0; k < 6; k++) {
        if (k == 4) continue;       /* livre (era o SiLU do compartilhado, hoje no par gate/up) */
        const uint32_t hv[4] = { (uint32_t)k, (uint32_t)q->R, (uint32_t)d, (uint32_t)q->rank };
        q4g.hc[k] = kvk_pipe_create(q4hc_spv, sizeof q4hc_spv, 3, 4, hid, hv, 4);
        if (!q4g.hc[k].p) fail = 1;
    }
    {   const uint32_t fv[3] = { (uint32_t)q->R, (uint32_t)d, (uint32_t)q->rank };
        q4g.fin = kvk_pipe_create(q4fin_spv, sizeof q4fin_spv, 8, 12, hid, fv, 3);
        if (!q4g.fin.p) fail = 1; }
    const size_t hr[2] = { (size_t)q->rank, (size_t)q->R };
    q4g.dO = q4g_mat1(&q->out.down, q->rank, D, &fail); q4g.uO = q4g_mat1(&q->out.up, D, q->rank, &fail); q4g.nO = q4g_vec(q->out.norm, D, &fail);
    if (q->n_ple && !fail) {        /* n-gramas: projecoes, normas, convolucao e janela (q4ple) */
        const size_t pe = (size_t)(q->ng - 1) * q->hpn * q->pd, S = (size_t)(q->pk - 1) * q->ng;
        q4g.pq = q; q4g.peps = c->eps;
        q4g.pe = q4g_buf(pe * 4, &fail); q4g.pkv = q4g_buf((D + d) * 4, &fail); q4g.pr = q4g_buf((S ? S * D : 1) * 4, &fail);
        float *w = xalloc((3 + (size_t)q->pk) * D, 4);
        memcpy(w, q->pn_key, D * 4); memcpy(w + D, q->pn_q, D * 4); memcpy(w + 2 * D, q->pn_conv, D * 4); memcpy(w + 3 * D, q->pconv, (size_t)q->pk * D * 4);
        q4g.pw = q4g_vec(w, (3 + (size_t)q->pk) * D, &fail);
        free(w);
        const uint32_t pv[4] = { (uint32_t)q->R, (uint32_t)d, (uint32_t)q->pk, (uint32_t)q->ng };
        q4g.ple = kvk_pipe_create(q4ple_spv, sizeof q4ple_spv, 5, 4, hid, pv, 4);
        if (!q4g.ple.p) fail = 1;
    }
    for (int l = 0; l < c->n_layers && !fail; l++) {
        Layer *L = &m->layers[l];
        Q4Gl *G = &q4g.l[l];
        Mat *da[2] = { &q->l[l].att.down, &q->l[l].att.inj }, *df[2] = { &q->l[l].ffn.down, &q->l[l].ffn.inj };
        G->dA = q4g_mat(da, hr, 2, D, &fail, 0); G->uA = q4g_mat1(&q->l[l].att.up, D, q->rank, &fail); G->nA = q4g_vec(q->l[l].att.norm, D, &fail);
        G->dF = q4g_mat(df, hr, 2, D, &fail, 0); G->uF = q4g_mat1(&q->l[l].ffn.up, D, q->rank, &fail); G->nF = q4g_vec(q->l[l].ffn.norm, D, &fail);
        if (!L->lin) continue;
        Mat *ab[2] = { &L->walpha, &L->wbeta };       /* a placa espera [alpha|beta]; o arquivo guarda beta e depois alpha */
        const size_t ar[2] = { nv, nv };
        G->qkv = q4g_mat1(&L->wqkv, C, d, &fail); G->z = q4g_mat1(&L->wz, c->ssm_inner, d, &fail);
        G->ab = q4g_mat(ab, ar, 2, d, &fail, 0); G->out = q4g_mat1(&L->wssm_out, d, c->ssm_inner, &fail);
    }
    q4g.dn.lim = q4g.lim; q4g.dn.kmap = 1; q4g.dn.meta = q4g.meta; q4g.dn.mv = q4g_dn_mv;
    if (!fail) { vk_dn_build(m, &q4g.dn, 1, &fail); if (fail && q4g.dn.step.p && !gpu.vk_need) gpu.vk_need = gpu.used + 1; }     /* pipeline criado e mesmo assim falhou: foram os buffers */
    if (fail) {
        /* falta de VRAM de verdade (teto do orcamento ou alocacao recusada pela placa), sem teto de teste: o agente pode
           voltar para a placa quando ela liberar (gpu_regrow_mb). Formato, pipeline ou tipo de peso: recarregar nao muda nada */
        const int oom = strstr(kvk_error(), ": -2") || strstr(kvk_error(), ": -3");
        if (!getenv("KATANA_Q4_VRAM_MB") && (gpu.vk_need || oom)) { gpu.vk_fell = 1; if (!gpu.vk_need) gpu.vk_need = gpu.used; }
        fprintf(stderr, "qwen4exp: mixers e DeltaNet nao foram para a placa (%.0f de %.0f MB; %s): geracao na CPU\n", (gpu.used - used0) / 1048576.0, q4g.lim / 1048576.0, kvk_error());
        for (int i = 0; i < q4g_nupl; i++) { q4g_upl[i]->gbuf = NULL; q4g_upl[i]->gs = q4g_upl[i]->go = 0; }
        q4g_nupl = 0;
        memset(&q4g, 0, sizeof q4g);
        free(q4g_x); q4g_x = NULL; q4g_nx = 0; ln_mul_alt = NULL;
        return 0;
    }
    /* Orcamento automatico pela VRAM livre (nenhuma prioridade fixa por placa). Depois dos obrigatorios (mixers e
       DeltaNet, ja na placa) ficam reservados os opcionais de custo fixo (atencao, roteador, compartilhado; estimados pelo
       layout comum). Com o que sobra (A = lim - usado - opcionais - 16 MB de folga do vk_moe_init):
         custo de uma vaga  P = soma por camada de 2 * bytes(gate H x d) + bytes(down d x H)   (gate/up intercalados + down)
         custo da projecao  Hh = bytes(lm_head V x d) + V * 4                                   (pesos + logits float)
       1) A < K * P (K = especialistas por token): sem as vagas minimas; especialistas na CPU, a projecao fica com tudo.
       2) A >= K * P + Hh: a projecao entra; as vagas ficam com A - Hh (S = (A - Hh) / P, ate E), ou seja o excedente
          depois do minimo e da projecao vira cache maior de especialistas.
       3) K * P <= A < K * P + Hh: a projecao nao cabe junto do minimo; as vagas ficam com A inteiro, projecao na CPU.
       Ex. Qwen4-35B-A3B Q4_K_M: P ~ 40 camadas * ~1.7 MB ~ 68 MB por vaga; Hh ~ 0.66 GB em Q8_0 (o log mostra os valores). */
    enum { Q4G_TMPS = 16, Q4G_KMIN = 4096 };     /* vagas temporarias do lote na VRAM (as subidas por camada vao ate VK_TMAX sobre elas) */
    const size_t resv = (size_t)16 << 20;
    size_t opt = 2 * resv, per = 0, tsg = 0, tsd = 0;
    for (int l = 0; l < c->n_layers; l++) {
        Layer *L = &m->layers[l];
        if (!L->lin) opt += gpu_mat_bytes(&L->wq, 2 * qd, d) + gpu_mat_bytes(&L->wk, kvd, d) + gpu_mat_bytes(&L->wv, kvd, d) + gpu_mat_bytes(&L->wo, d, qd);
        if (!L->lin && q->ratio && q->ratios[l])      /* indexador de um token na placa (iq, ik, norma; as chaves vao no kvpos) */
            opt += gpu_mat_bytes(&q->l[l].iq, q->in * q->ihd, d) + gpu_mat_bytes(&q->l[l].ik, q->ihd, d) + 2 * (size_t)q->ihd * 4;
        opt += gpu_mat_bytes(&L->router, c->n_expert, d) + 2 * gpu_mat_bytes(&L->sg, c->hidden, d) + gpu_mat_bytes(&L->sd, d, c->hidden) + (d + 64) * 4;
        const size_t bg = 2 * gpu_mat_bytes(&L->w_gate, c->hidden, d), bd = gpu_mat_bytes(&L->w_down, d, c->hidden);
        per += bg + bd;
        if (bg > tsg) tsg = bg;
        if (bd > tsd) tsd = bd;
    }
    const int actx = q->ratio && q->ibudget + q->ratio < c->ctx ? q->ibudget + q->ratio : c->ctx;
    /* espelho do cache KV no formato do cache da CPU quando ele e fp32 (fp16 nele tira o lote do criterio exato do
       q4bdiff: as linhas novas voltam arredondadas para o cache da CPU); senao fp16 */
    const int kv16 = !m->kcache;
    /* bytes do espelho por posicao (mais as chaves do indice de um token na placa, uma linha a cada ratio posicoes) */
    const size_t kvpos = (size_t)(c->n_layers - m->n_lin) * (2 * kvd * (kv16 ? 2 : 4) + (q->ratio ? ((size_t)q->ihd * 4 + q->ratio - 1) / q->ratio : 0));
    if (q->ratio && (m->kcache || m->kh || m->kq8)) opt += (size_t)actx * kvpos + (size_t)c->n_heads * actx * 8;
    const size_t V = c->vocab, hbytes = gpu_mat_bytes(&m->lm_head, V, d), hcost = hbytes + V * 4;
    const int hok = q4g_common(q4g_t(&m->lm_head));
    const size_t kmin = (size_t)c->n_used * per;
    size_t A = q4g.lim > gpu.used + opt + resv ? q4g.lim - gpu.used - opt - resv : 0;
    const char *rwhy = "na CPU (sem o lote na placa)";      /* onde o residual do lote fica, para a mensagem do orcamento */
    int kcap = actx;
    q4_opts();
    const int batt_ok = vkg.coop && d % 64 == 0 && c->hd <= 256 && !(c->hd & (c->hd - 1)) && c->attn_gated && (size_t)(q->ibudget + q->ratio) <= 4096;
    /* prompt em lote: buffers de trabalho (poucos MB) tirados da sobra, sem levar a geracao abaixo do que ela teria (as
       vagas minimas ou, sem elas, a projecao). Produtos: entrada e saida de P tokens (vk_qd_bufs); especialistas: o vkbm do
       vk_moe_n, sem roteador na placa (as notas vem do lote da CPU) e, por ora, sem vagas temporarias (abaixo).
       P e o lote da CPU (q4_bsize); se com ele os buffers dos especialistas nao cabem e com a metade cabem, a metade: medido
       no Qwen4 (RTX 3050 4 GB), lote de 128 com os especialistas nas vagas 29-31 tok/s, lote de 256 so com os produtos
       densos 27 tok/s (o mesmo que o lote de 256 da CPU) */
    {   const size_t H = c->hidden, E = c->n_expert, K = c->n_used;
        const size_t keep = A >= kmin ? kmin : hok && A >= hcost ? hcost : 0, u0 = gpu.used;
        size_t win = d, wout = d, P = (size_t)q4_bsize;
        const size_t ins[3] = { (size_t)c->ssm_inner, qd, H }, outs[4] = { C, (size_t)c->ssm_inner, 2 * qd, kvd };
        for (int i = 0; i < 3; i++) if (ins[i] > win) win = ins[i];
        for (int l = 0; l < c->n_layers; l++)      /* down dos mixers no caminho comum, em qualquer camada (os tipos podem variar por camada) */
            if (qd_gpu_ok(&q->l[l].att.down, q->rank, (int)D) || qd_gpu_ok(&q->l[l].ffn.down, q->rank, (int)D)) win = win > D ? win : D;
        for (int l = 0; l < c->n_layers; l++)      /* up dos mixers: entrada rank, saida D */
            if (qd_gpu_ok(&q->l[l].att.up, (int)D, q->rank) || qd_gpu_ok(&q->l[l].ffn.up, (int)D, q->rank)) { wout = wout > D ? wout : D; win = win > (size_t)q->rank ? win : (size_t)q->rank; }
        for (int i = 0; i < 4; i++) if (outs[i] > wout) wout = outs[i];
#define Q4G_MW(P) ((((H + 5 * d) * (P) + E * (P) + 128 + 2 * (P) * (K + 2)) * 4))
        const int moe_ok = K <= 16 && H % 64 == 0;
        /* residual do lote na placa: decidido aqui, antes de qualquer buffer do lote, junto com P. Bits ligados e misturadores
           no formato certo (down no q4mv; up no produto em lote ou no q4mv). Com ele, P e o maior lote (ate 32) em que
           produtos + especialistas + a parte propria do residual cabem sem tirar as vagas minimas; se nem com 32 cabe,
           o residual fica na CPU e P volta a regra de antes */
        const size_t bwsz = (size_t)c->ssm_inner > 2 * qd ? (size_t)c->ssm_inner : 2 * qd;
        int res = (q4_opt & QO_BRES) && (q4_opt & QO_BMV) && vkg.coop && d % 64 == 0;
        for (int l = 0; l < c->n_layers && res; l++)
            for (int k = 0; k < 2 && res; k++) {
                const Q4Hc *h = k ? &q->l[l].ffn : &q->l[l].att;
                res = q4g_type(q4g_t(&h->down)) && !qd_gpu_ok(&h->down, q->rank, (int)D)
                      && (qd_gpu_ok(&h->up, (int)D, q->rank) || (q4g_type(q4g_t(&h->up)) && (size_t)q->rank <= win));
            }
        /* os outros buffers do lote (DeltaNet, atencao, q4mv em lote) entram por cima, pelo tamanho maximo: o P escolhido
           nao pode tirar o vkbm dos especialistas */
        const size_t xtra = bwsz + 2 * nv + (size_t)(q->ibudget + q->ratio) + 3 * kvd + qd + 2 * d + D;
#define Q4G_TOT(P) ((win + wout) * (P) * 4 + (moe_ok ? Q4G_MW(P) : 0) + xtra * (P) * 4 + q4g_res_own(m, (P), bwsz, win, wout))
        if (res) {
            while (P > 32 && A < kmin + Q4G_TOT(P)) P /= 2;
            if (A < kmin + Q4G_TOT(P)) {
                fprintf(stderr, "qwen4exp: residual do lote na CPU: com lote de %zu precisa de %.1f MB alem das vagas minimas, ha %.1f MB\n",
                        P, Q4G_TOT(P) / 1048576.0, A > kmin ? (A - kmin) / 1048576.0 : 0.0);
                res = 0; P = (size_t)q4_bsize; rwhy = "na CPU (nao cabe sem tirar as vagas minimas)";
            }
        } else rwhy = "na CPU (bits do KATANA_Q4_OPT ou formato dos misturadores)";
        if (res) {      /* a parte propria do residual sai da conta ja, antes dos outros buffers do lote */
            const size_t rb = q4g_res_own(m, P, bwsz, win, wout);
            q4g.rbytes = rb; A -= rb; opt += rb;
        }
#undef Q4G_TOT
        if (!res) while (P > 32 && A < kmin + (win + wout) * P * 4 + (moe_ok ? Q4G_MW(P) : 0)) P /= 2;      /* sem o residual: o lote desce ate 32 antes de ir para a CPU */
        if (vkg.coop && d % 64 == 0 && A >= keep + (win + wout) * P * 4 && vk_qd_bufs(win, wout, P, 0)) { q4g.nb = (int)P; q4g.win = win; q4g.wout = wout; }
        else fprintf(stderr, "qwen4exp: prompt em lote na CPU (sem o produto em lote na placa ou sem VRAM para os buffers)\n");
        if (q4g.nb) {      /* DeltaNet do lote na placa (bit QO_BDN do KATANA_Q4_OPT) */
            int f3 = 0;
            const uint32_t sid[2] = { 0, 1 }, sv[2] = { (uint32_t)c->ssm_groups, (uint32_t)nv };
            /* buffers emprestados para nao tirar VRAM das vagas temporarias: qkv na saida dos produtos (vkqd.y, wout >= C;
               o produto de saida so a reescreve depois do dn_seq e do dn_cstate), z no bw (que a atencao do lote
               usa para o portao), a saida do dn_seq na entrada dos produtos (vkqd.xin), livre depois do qkv e do z */
            const size_t bw = (size_t)c->ssm_inner > 2 * qd ? (size_t)c->ssm_inner : 2 * qd;
            q4g.bqkv = vkqd.y; q4g.bz = q4g.bw = q4g_buf(bw * P * 4, &f3); q4g.bwsz = bw; q4g.bo = vkqd.xin;      /* win >= inner */
            q4g.bab = q4g_buf(2 * nv * P * 4, &f3);
            if (!f3) {
                q4g.bseq = kvk_pipe_create(dn_seq_sig_spv, sizeof dn_seq_sig_spv, 8, 20, sid, sv, 2);
                q4g.bcst = kvk_pipe_create(dn_cstate_spv, sizeof dn_cstate_spv, 2, 12, NULL, NULL, 0);
                q4g.abT = xalloc(2 * nv * P, sizeof(float));
                q4g.bdn = q4g.bseq.p && q4g.bcst.p;
            }
            if (!q4g.bdn) fprintf(stderr, "qwen4exp: DeltaNet do lote na CPU (%s)\n", kvk_error());
        }
        const size_t mwork = Q4G_MW(P);
#undef Q4G_MW
        if (q4g.nb && moe_ok && A >= kmin + (gpu.used - u0) + mwork) {
            int f2 = 0;
            vkq_moen_build(m, P, 0, 0, 0);
            if (vkbm.on) q4g.mo = q4g_buf(d * P * 4, &f2);
            if (vkbm.on && !f2) vkb.xT = xalloc(d * P, sizeof(float)); else vkbm.on = 0;
        }
        A = A > gpu.used - u0 ? A - (gpu.used - u0) : 0;
        /* residual do lote na placa (decidido com P acima, alocado mais abaixo depois do registro do q4mv): a parte propria
           entra na conta agora */
        if (!q4g.nb && q4g.rbytes) { A += q4g.rbytes; opt -= q4g.rbytes; q4g.rbytes = 0; }      /* sem lote na placa: devolve */
    }
    if (q->n_ple) {     /* projecoes dos n-gramas (pkey/pval): so se couberem sem tirar as vagas minimas; senao na CPU */
        const size_t pe = (size_t)(q->ng - 1) * q->hpn * q->pd, u1 = gpu.used;
        const size_t pb = gpu_mat_bytes(&q->pkey, D, pe) + gpu_mat_bytes(&q->pval, d, pe);
        int f6 = 0;
        if (A >= kmin + pb) {
            q4g.pK = q4g_mat1(&q->pkey, D, pe, &f6); q4g.pV = q4g_mat1(&q->pval, d, pe, &f6);
            q4g.pmv = !f6;
            A = A > gpu.used - u1 ? A - (gpu.used - u1) : 0;
        }
        fprintf(stderr, "qwen4exp: projecoes dos n-gramas (%.1f MB) %s\n", pb / 1048576.0, q4g.pmv ? "na placa" : A < kmin ? "na CPU (sem VRAM nem para as vagas minimas)" : "na CPU (nao cabem alem das vagas minimas)");
    }
    size_t hresv = 0;
    if (hok && A >= kmin + hcost) hresv = hcost;
    fprintf(stderr, "qwen4exp: orcamento: %.0f MB livres depois dos opcionais, vaga %.1f MB (minimo %d = %.0f MB), projecao %.0f MB: %s; residual do lote %s (%.1f MB proprios, lote de %d)\n",
            A / 1048576.0, per / 1048576.0, c->n_used, kmin / 1048576.0, hcost / 1048576.0,
            A < kmin ? "especialistas na CPU" : hresv ? "vagas minimas, projecao e o resto em vagas" : "so vagas (projecao nao cabe)",
            q4g.rbytes ? "reservado na placa" : rwhy, q4g.rbytes / 1048576.0, q4g.nb);
    if (A >= kmin) {
        /* ordem do que sobra depois das vagas minimas e da projecao (GPU primeiro): (1) o espelho do cache KV cobrindo o
           contexto inteiro, se couber junto com as Q4G_TMPS temporarias (nucleo da atencao de um token e do lote na placa em
           todas as posicoes); (2) Q4G_TMPS vagas temporarias do lote: as subidas de uma camada (ate VK_TMAX) reusam essas
           vagas (j % T), entao poucas vagas bastam; (3) sem o espelho inteiro, metade do resto em espelho parcial;
           (4) o resto em vagas residentes alem do minimo. KATANA_VK_COLDT fixa o numero de temporarias (ja alocadas no
           vkq_moen_build, o A acima ja as desconta), KATANA_VK_COLDU o de subidas */
        size_t As = A - kmin - hresv, T = 0, kfull = 0;
        const size_t ts = tsg + tsd;
        const int kmir = batt_ok && q->ratio && (m->kcache || m->kh || m->kq8) && actx < c->ctx;
        if (kmir) {
            const size_t kneed = (size_t)(c->ctx - actx) * kvpos, tneed = vkbm.on && ts && !getenv("KATANA_VK_COLDT") ? (size_t)Q4G_TMPS * ts : 0;
            /* teto do espelho inteiro: metade da sobra depois das temporarias, nunca menos que Q4G_KMIN posicoes; com
               contexto grande (32k = ~1.3 GB) o espelho inteiro tiraria as vagas residentes da geracao */
            const size_t kfloor = Q4G_KMIN > actx ? (size_t)(Q4G_KMIN - actx) * kvpos : 0;
            const size_t khalf = As > tneed ? (As - tneed) / 2 : 0, kcapb = khalf > kfloor ? khalf : kfloor;
            if (As >= kneed + tneed && kneed <= kcapb) { kfull = kneed; As -= kfull; }
            fprintf(stderr, "qwen4exp: espelho do KV: contexto inteiro pede %.0f MB, teto %.0f MB (metade da sobra %.0f MB, piso de %d posicoes, %.0f MB alem das %d do regime denso): %s\n",
                    kneed / 1048576.0, kcapb / 1048576.0, khalf / 1048576.0, Q4G_KMIN, kfloor / 1048576.0, actx,
                    kfull ? "inteiro" : As < kneed + tneed ? "parcial (nao cabe)" : "parcial (passa do teto)");
        }
        if (vkbm.on && ts) {
            if (getenv("KATANA_VK_COLDT")) T = vkbm.T > 0 ? (size_t)vkbm.T : 0;      /* ja fixado (e limitado) no vkq_moen_build */
            else {
                T = Q4G_TMPS;
                if (T > VK_TMAX) T = VK_TMAX;
                if (T * ts > As) T = As / ts;
                if (T) { int f2 = 0; vkbm.T = (int)T; vkq_tmps(m, &f2); if (f2) vkbm.T = 0; }
                T = vkbm.T > 0 ? (size_t)vkbm.T : 0;
                As = As > T * ts ? As - T * ts : 0;      /* alocadas agora: o A acima ainda as contava como livres */
            }
            if (!getenv("KATANA_VK_COLDU")) vkbm.U = VK_TMAX;
        }
        if (kfull) { kcap = c->ctx; opt += kfull; As += kfull; }      /* As volta a contar o espelho: a linha abaixo o desconta */
        else if (kmir) {      /* so serve ao nucleo da atencao do lote */
            /* metade da sobra no maximo, para o contexto longo nao deixar as residentes no minimo; a sobra menor que uma
               vaga inteira vai toda (nao vira vaga de qualquer jeito) */
            size_t np = (As < per ? As : As / 2) / kvpos;
            if (actx + (int)np < Q4G_KMIN && As >= (size_t)(Q4G_KMIN - actx) * kvpos) np = (size_t)(Q4G_KMIN - actx);      /* piso */
            if (np > (size_t)(c->ctx - actx)) np = (size_t)(c->ctx - actx);
            kcap = actx + (int)np; opt += np * kvpos;
        }
        fprintf(stderr, "qwen4exp: depois das vagas minimas e da projecao: %zu vagas temporarias (%.0f MB, ate %d subidas por camada), espelho do cache KV de %d posicoes (%.0f MB%s), %.0f MB para vagas alem do minimo\n",
                T, T * ts / 1048576.0, vk_tmp_u(), kcap, (double)kcap * kvpos / 1048576.0, kfull ? ", contexto inteiro" : "", (As - (size_t)(kcap - actx) * kvpos) / 1048576.0);
        vk_moe_lim = q4g.lim - opt - hresv;
        q4g.exp = vk_moe_init(m);
        vk_moe_lim = 0;
    }
    q4g.bexp = q4g.exp && vkbm.on;
    if (!q4g.exp) fprintf(stderr, "qwen4exp: especialistas roteados na CPU (sem VRAM para as vagas minimas)\n");
    /* adiamento dos frios: ligado por padrao, como no qwen35moe; KATANA_MOE_DEFER=0 e o modo exato (o A/B do codebench confirma) */
    q4g.defer = q4g.exp && !(getenv("KATANA_MOE_DEFER") && atoi(getenv("KATANA_MOE_DEFER")) == 0);
    int natt = 0, nrt = 0;
    for (int l = 0; l < c->n_layers; l++) {        /* opcionais, enquanto couber */
        Layer *L = &m->layers[l];
        Q4Gl *G = &q4g.l[l];
        if (L->lin) continue;
        int f2 = gpu.used + resv + qd * 2 * L->wq.stride + d * L->wo.stride > q4g.lim;
        if (!f2) { G->q = q4g_mat1(&L->wq, 2 * qd, d, &f2); G->k = q4g_mat1(&L->wk, kvd, d, &f2); G->v = q4g_mat1(&L->wv, kvd, d, &f2); G->o = q4g_mat1(&L->wo, d, qd, &f2); }
        G->att = !f2; natt += !f2;
    }
    /* atencao de um token na placa no regime em que o indice ve tudo (q4_sel_job: (pos + 1) / ratio <= top seleciona todas as
       posicoes): o nucleo do qwen35moe (att1f: norma de q/k, RoPE parcial, cache, portao sigmoide), com o cache KV das primeiras
       actx posicoes. So com todas as camadas de atencao na placa */
    if (q->ratio && natt == c->n_layers - m->n_lin && (m->kcache || m->kh || m->kq8) && c->hd <= 256 && c->hd % 32 == 0 && c->attn_gated) {
        int f2 = 0;
        const size_t hf = (size_t)c->hd / 2;
        size_t kvb = (size_t)kcap * kvd * (kv16 ? 2 : 4);
        q4g.actx = actx; q4g.kcap = kcap; q4g.kv16 = kv16;
        q4g.chunk = 128 * ((actx + 128 * 32 - 1) / (128 * 32));
        q4g.nchunk = (actx + q4g.chunk - 1) / q4g.chunk;
        {   /* depois das frequencias, os angulos prontos de quando ha imagem na conversa (q4g_angles) */
            const size_t na = hf + (size_t)((q4g.nb > 1 ? q4g.nb : 1) + 1) * (hf > (size_t)c->rope_dim / 2 ? hf : (size_t)c->rope_dim / 2);
            q4g.freq = q4g_buf(na * 4, &f2);
            if (!f2 && !kvk_buf_write(q4g.freq, 0, m->rope_freq, hf * 4)) f2 = 1;
        }
        q4g.att = q4g_buf((size_t)c->n_heads * actx * 4, &f2);
        q4g.part = q4g_buf((size_t)c->n_heads * (q4g.nchunk > Q4_SCK ? q4g.nchunk : Q4_SCK) * (c->hd + 2) * 4, &f2);      /* pedacos da atencao esparsa de um token */
        q4g.xa = q4g_buf(d * 4, &f2);
        for (int l = 0; l < c->n_layers && !f2; l++) {
            Layer *L = &m->layers[l];
            Q4Gl *G = &q4g.l[l];
            if (L->lin) continue;
            G->kc = q4g_buf(kvb, &f2); G->vc = q4g_buf(kvb, &f2);
            if (f2 && q4g.kcap > actx) {      /* o espelho maior nao coube: desfaz e fica com actx posicoes */
                const size_t kv0 = (size_t)actx * kvd * (kv16 ? 2 : 4);
                for (int j = 0; j <= l; j++) {
                    Q4Gl *J = &q4g.l[j];
                    if (J->kc.b) { kvk_buf_destroy(&J->kc); gpu.used -= (kvb + 255) & ~(size_t)255; }
                    if (J->vc.b) { kvk_buf_destroy(&J->vc); gpu.used -= (kvb + 255) & ~(size_t)255; }
                }
                q4g.kcap = kcap = actx; kvb = kv0; f2 = 0; l = -1; continue;
            }
            if (!G->qn.b) { G->qn = q4g_vec(L->q_norm, c->hd, &f2); G->kn = q4g_vec(L->k_norm, c->hd, &f2); }      /* ja feitas numa volta anterior */
        }
        const uint32_t id0 = 0, hdv = (uint32_t)c->hd;
        if (!f2) {
            q4g.a1f = kv16 ? kvk_pipe_create(att1f_kv16_spv, sizeof att1f_kv16_spv, 15, 64, &id0, &hdv, 1)
                           : kvk_pipe_create(att1f_kv32_spv, sizeof att1f_kv32_spv, 15, 64, &id0, &hdv, 1);
            q4g.a1r = kvk_pipe_create(att1r_spv, sizeof att1r_spv, 2, 8, &id0, &hdv, 1);
            if (c->hd <= 256 && c->hd % 32 == 0 && c->n_kv > 0 && c->n_heads % c->n_kv == 0) {
                const uint32_t ids[2] = { 0, 1 }, vals[2] = { (uint32_t)c->hd, (uint32_t)(c->n_heads / c->n_kv) };
                q4g.asel = kv16 ? kvk_pipe_create(att_flashsel_kv16_spv, sizeof att_flashsel_kv16_spv, 6, 32, ids, vals, 2)
                                : kvk_pipe_create(att_flashsel_kv32_spv, sizeof att_flashsel_kv32_spv, 6, 32, ids, vals, 2);
                q4g.agate = kvk_pipe_create(qn_gate32_spv, sizeof qn_gate32_spv, 2, 12, NULL, NULL, 0);
                if (!q4g.agate.p) q4g.asel.p = 0;
            }
        }
        q4g.att1 = !f2 && q4g.a1f.p && q4g.a1r.p;
    }
    {   const size_t P = (size_t)q4g.nb;
        if (q4g.nb && q4g.att1 && q4g.asel.p) {     /* nucleo da atencao do lote (bit QO_BATT) */
            int f4 = 0;
            const size_t scap = (size_t)(q->ibudget + q->ratio) < (size_t)c->ctx ? (size_t)(q->ibudget + q->ratio) : (size_t)c->ctx;
            /* q na entrada dos produtos (vkqd.xin, win >= qd; o produto de saida sobe a sua entrada depois), saida na saida
               deles (vkqd.y), portao no bw do DeltaNet do lote quando ele existe */
            q4g.bqq = vkqd.xin; q4g.bao = vkqd.y; q4g.bqg = q4g.bw.b ? q4g.bw : q4g_buf(2 * qd * P * 4, &f4);
            q4g.bsel = q4g_buf(scap * P * 4, &f4); q4g.bns = q4g_buf(P * 4, &f4);
            q4g.batt = !f4 && scap <= 4096;
            if (q4g.batt && q4g.bw.b && q4g.bwsz >= (size_t)d) {      /* atencao toda na placa: k, v e q pronto [linha][B] */
                int f7 = 0;
                q4g.bK = q4g_buf(kvd * P * 4, &f7); q4g.bV = q4g_buf(kvd * P * 4, &f7); q4g.bqt = q4g_buf(qd * P * 4, &f7);
                if (!f7) q4g.bpost = q4g.kv16 ? kvk_pipe_create(qkv_post_kv16_spv, sizeof qkv_post_kv16_spv, 12, 48, NULL, NULL, 0)
                                              : kvk_pipe_create(qkv_post_kv32_spv, sizeof qkv_post_kv32_spv, 12, 48, NULL, NULL, 0);
                q4g.bafull = !f7 && q4g.bpost.p;
                if (q4g.bafull && q->in <= 64 && q->in * q->ihd <= 4096 && c->rope_dim / 2 <= q->ihd / 2) {      /* indexador: norma da q por camada */
                    int f8 = 0;
                    for (int l = 0; l < c->n_layers && !f8; l++) if (!m->layers[l].lin) q4g.l[l].iqn = q4g_vec(q->l[l].iqn, q->ihd, &f8);
                    if (!f8) q4g.isel = kvk_pipe_create(att_isel_spv, sizeof att_isel_spv, 6, 40, NULL, NULL, 0);
                    if (q4g.isel.p) {       /* um token: notas dos blocos e escolha espalhadas pela placa (um grupo so deixava ela ociosa); iscg = notas + marcas */
                        int f10 = 0;
                        q4g.iscg = q4g_buf(2 * 2048 * 4, &f10);
                        if (!f10) { q4g.isc = kvk_pipe_create(att_isel_sc_spv, sizeof att_isel_sc_spv, 7, 40, NULL, NULL, 0);
                                    q4g.irk = kvk_pipe_create(att_isel_rk_spv, sizeof att_isel_rk_spv, 7, 40, NULL, NULL, 0);
                                    q4g.iou = kvk_pipe_create(att_isel_ou_spv, sizeof att_isel_ou_spv, 7, 40, NULL, NULL, 0); }
                    }
                }
                if (q4g.isel.p && q->ihd <= 1024) {       /* atencao esparsa de um token toda na placa: iq/ik e chaves por camada */
                    const int ni = q->in * q->ihd;
                    const size_t kyb = ((size_t)q4g.kcap / q->ratio + 1) * q->ihd * 4;
                    int f9 = 0, na = 0;
                    for (int l = 0; l < c->n_layers && !f9; l++) {
                        if (m->layers[l].lin) continue;
                        Q4Gl *G = &q4g.l[l];
                        const Q4L *Ql = &q->l[l];
                        if (!q->ratios[l]) { f9 = 1; break; }      /* toda camada de atencao com indice (as chaves e somas vem por q->l[l].ia) */
                        if (gpu.used + resv + (size_t)ni * Ql->iq.stride + (size_t)q->ihd * Ql->ik.stride + kyb > q4g.lim) { f9 = 1; break; }
                        G->iq = q4g_mat1(&q->l[l].iq, ni, d, &f9); G->ik = q4g_mat1(&q->l[l].ik, q->ihd, d, &f9);
                        G->ikn = q4g_vec(Ql->ikn, q->ihd, &f9); G->ky = q4g_buf(kyb, &f9);
                        na++;
                    }
                    q4g.iq1 = q4g_buf((size_t)ni * 4, &f9); q4g.ik1 = q4g_buf((size_t)q->ihd * 4, &f9);
                    q4g.iac = q4g_buf((size_t)(na ? na : 1) * q->ihd * 4, &f9); q4g.q1 = q4g_buf((size_t)qd * 4, &f9);
                    if (!f9) q4g.ikey = kvk_pipe_create(q4ikey_spv, sizeof q4ikey_spv, 5, 36, NULL, NULL, 0);
                    q4g.tsp = !f9 && q4g.ikey.p;
                    if (!q4g.tsp) {     /* devolve o que ja subiu (as matrizes dos kernels comuns ficam: sao poucas e raras) */
                        for (int l = 0; l < c->n_layers; l++) {
                            Q4Gl *G = &q4g.l[l];
                            if (G->iq.b.b) q4g_unbuf(&G->iq.b, (size_t)G->iq.tot * G->iq.rw * 4);
                            if (G->ik.b.b) q4g_unbuf(&G->ik.b, (size_t)G->ik.tot * G->ik.rw * 4);
                            G->iq.ok = G->ik.ok = 0;
                            q4g_unbuf(&G->ikn, (size_t)q->ihd * 4); q4g_unbuf(&G->ky, kyb);
                        }
                        q4g_unbuf(&q4g.iq1, (size_t)ni * 4); q4g_unbuf(&q4g.ik1, (size_t)q->ihd * 4);
                        q4g_unbuf(&q4g.iac, (size_t)(na ? na : 1) * q->ihd * 4); q4g_unbuf(&q4g.q1, (size_t)qd * 4);
                    }
                    if (!q4g.tsp) fprintf(stderr, "qwen4exp: atencao esparsa de um token fica na CPU (sem VRAM para o indexador)\n");
                }
            }
            for (int l = 0; l < c->n_layers; l++) if (!m->layers[l].lin) q4g.alast = l;
            if (!q4g.batt) fprintf(stderr, "qwen4exp: nucleo da atencao do lote na CPU (%s)\n", kvk_error());
        }
    }
    for (int l = 0; l < c->n_layers; l++) {
        int f2 = gpu.used + resv + (size_t)c->n_expert * d * 2 > q4g.lim;
        if (!f2) q4g.l[l].rt = q4g_mat1(&m->layers[l].router, c->n_expert, d, &f2);
        if (f2) q4g.l[l].rt.ok = 0;
        nrt += q4g.l[l].rt.ok;
    }
    int nsh = 0;
    for (int l = 0; l < c->n_layers; l++) {     /* especialista compartilhado: roda na placa enquanto a CPU faz os roteados */
        Layer *L = &m->layers[l];
        Q4Gl *G = &q4g.l[l];
        const size_t H = c->hidden;
        int f2 = gpu.used + resv + H * (L->sg.stride + L->su.stride) + d * L->sd.stride / 9 * 10 > q4g.lim;
        G->swm.f = L->shexp_gate;       /* o portao: uma linha float */
        /* gate e up num buffer so, intercalados (como no qwen35moe): um despacho grava SiLU(gate) * up */
        if (!f2 && (!glu_pair(&L->sg, &L->su) || !q4g_common(q4g_t(&L->sg)) || gpu.used + 2 * gpu_mat_bytes(&L->sg, H, d) > q4g.lim)) f2 = 1;
        if (!f2) {
            Mat *ms[2] = { &L->sg, &L->su };
            gpu_upload_n(ms, 2, H, d, "q4.sglu");
            if (!L->sg.gbuf) f2 = 1;
            else {
                L->sg.pair = 1;
                for (int i = 0; i < 2; i++) {
                    if (q4g_nupl == q4g_cupl) { q4g_cupl = q4g_cupl ? 2 * q4g_cupl : 256; q4g_upl = realloc(q4g_upl, q4g_cupl * sizeof(Mat *)); if (!q4g_upl) die("sem memoria"); }
                    q4g_upl[q4g_nupl++] = ms[i];
                }
            }
        }
        if (!f2) { G->sd = q4g_mat1(&L->sd, d, H, &f2); G->sw = q4g_mat1(&G->swm, 1, d, &f2); }
        G->sh = !f2 && G->sd.ok && G->sw.ok;
        nsh += G->sh;
    }
    /* projecao final (mv_*), por ultimo: no espaco reservado pelo orcamento acima (ou no que sobrar); sem espaco fica na CPU (cpu_head) */
    if (hok && gpu.used + resv + hcost <= q4g.lim) {
        int f2 = 0;
        q4g.lg = q4g_buf(V * 4, &f2);
        if (!f2) gpu_upload(&m->lm_head, V, d, "q4.head");
        if (!f2 && m->lm_head.gbuf) {
            q4g.head = 1;
            if (q4g_nupl == q4g_cupl) { q4g_cupl = q4g_cupl ? 2 * q4g_cupl : 256; q4g_upl = realloc(q4g_upl, q4g_cupl * sizeof(Mat *)); if (!q4g_upl) die("sem memoria"); }
            q4g_upl[q4g_nupl++] = &m->lm_head;
        }
    }
    if (hresv && !q4g.head) fprintf(stderr, "qwen4exp: projecao reservada mas nao subiu (usado %.0f + %.0f MB, teto %.0f MB; %s)\n",
                                     gpu.used / 1048576.0, hcost / 1048576.0, q4g.lim / 1048576.0, kvk_error());
    kvk_wait();
    if (q4g.nb) {      /* q4mv em lote (bit QO_BMV) */
        Q4Gm *all[2] = { &q4g.dO, &q4g.uO };
        for (int i = 0; i < 2; i++) q4g_xreg(all[i]);
        for (int l = 0; l < c->n_layers; l++) {
            Q4Gl *G = &q4g.l[l];
            Q4Gm *gs[15] = { &G->dA, &G->uA, &G->dF, &G->uF, &G->qkv, &G->z, &G->ab, &G->out, &G->q, &G->k, &G->v, &G->o, &G->rt, &G->sd, &G->sw };
            for (int i = 0; i < 15; i++) q4g_xreg(gs[i]);
        }
        int f5 = 0;
        if (q4g_nx) { q4g.bxn = q4g_buf((size_t)q4g.xcols * q4g.nb * 4, &f5); q4g.bxo = q4g_buf((size_t)q4g.xrows * q4g.nb * 4, &f5); }
        q4g.bx = q4g_nx && !f5;
        ln_mul_alt = q4g.bx ? q4g_ln_alt : NULL;
    }
    if (q4g.bx) {       /* residual do lote na placa (bit QO_BRES) */
        const size_t P = (size_t)q4g.nb, D = (size_t)q->R * d, rk = (size_t)q->rank;
        int okr = q4g.rbytes && rk <= (size_t)q4g.xrows;
        for (int l = 0; l < c->n_layers && okr; l++)
            for (int k = 0; k < 2 && okr; k++) {
                const Q4Hc *h = k ? &q->l[l].ffn : &q->l[l].att;
                const Q4Gx *e = q4g_xfind(&h->down), *eu = q4g_xfind(&h->up);
                okr = e && e->r0 == 0 && e->g->tot == (int)rk + q->R && (qd_gpu_ok(&h->up, (int)D, (int)rk) || (eu && eu->g->cols == (int)rk && rk <= q4g.win));     /* up no q4mv: a entrada transposta passa pelo vkqd.xin */
            }
        int f6 = !okr;
        q4g.tr = okr ? kvk_pipe_create(tr32_spv, sizeof tr32_spv, 2, 12, NULL, NULL, 0) : (KvkPipe){ 0 };
        if (!q4g.tr.p) f6 = 1;
        const int oN = q4g.bwsz < D || !q4g.bw.b, oU = q4g.win < D, oXb = q4g.wout < (size_t)d;     /* buffer proprio ou emprestado */
        q4g.bX = q4g_buf(D * P * 4, &f6);
        q4g.bN = oN ? q4g_buf(D * P * 4, &f6) : q4g.bw;
        q4g.bDN = q4g_buf((rk + q->R) * P * 4, &f6); q4g.bDNc = q4g_buf((rk + q->R) * P * 4, &f6);
        q4g.bXb = oXb ? q4g_buf((size_t)d * P * 4, &f6) : vkqd.y;
        q4g.bU = oU ? q4g_buf(D * P * 4, &f6) : vkqd.xin;
        q4g.bY = q4g.bN;
        q4g.bres = !f6;
        if (f6) {       /* um falhou: devolve os proprios */
            q4g_unbuf(&q4g.bX, D * P * 4); q4g_unbuf(&q4g.bDN, (rk + q->R) * P * 4); q4g_unbuf(&q4g.bDNc, (rk + q->R) * P * 4);
            if (oN) q4g_unbuf(&q4g.bN, D * P * 4); else q4g.bN = (KvkBuf){ 0 };
            if (oXb) q4g_unbuf(&q4g.bXb, (size_t)d * P * 4); else q4g.bXb = (KvkBuf){ 0 };
            if (oU) q4g_unbuf(&q4g.bU, D * P * 4); else q4g.bU = (KvkBuf){ 0 };
            q4g.bY = (KvkBuf){ 0 };
        }
        if (!q4g.bres) fprintf(stderr, "qwen4exp: residual do lote na CPU (%s; tipos dos misturadores da camada 0: down %u, up %u, inject %u)\n",
                               okr ? kvk_error() : "misturador fora do q4mv/produto em lote", q4g_t(&q->l[0].att.down), q4g_t(&q->l[0].att.up), q4g_t(&q->l[0].att.inj));
    }
    q4g.on = 1;
    fprintf(stderr, "GPU: Vulkan %s - qwen4exp, geracao: mixers e DeltaNet, atencao de %d camadas, roteador de %d, compartilhado de %d%s%s%s, %.0f MB, %d produtos nos kernels comuns e %d no q4mv (%.1f s)\n",
            I->name, natt, nrt, nsh, q4g.exp ? ", especialistas nas vagas" : "", q4g.head ? ", projecao final" : "", q4g.att1 ? ", nucleo da atencao no regime denso" : "", (gpu.used - used0) / 1048576.0, q4g.nmv, q4g.nq4, now_sec() - t0);
    if (q4g.nb) {
        int nmm = 0, ntot = 0, nsb = 0;         /* matrizes densas cujo produto do lote sai na placa */
        for (int l = 0; l < c->n_layers; l++) {
            const Layer *L = &m->layers[l];
            const Q4L *Q = &q->l[l];
            nmm += qd_gpu_ok(&Q->att.down, q->rank, (int)D) + qd_gpu_ok(&Q->ffn.down, q->rank, (int)D)
                 + qd_gpu_ok(&Q->att.up, (int)D, q->rank) + qd_gpu_ok(&Q->ffn.up, (int)D, q->rank);
            ntot += 4;
            if (L->lin) { nmm += qd_gpu_ok(&L->wqkv, (int)C, (int)d) + qd_gpu_ok(&L->wz, c->ssm_inner, (int)d) + qd_gpu_ok(&L->wssm_out, (int)d, c->ssm_inner); ntot += 3; }
            else { nmm += qd_gpu_ok(&L->wq, 2 * (int)qd, (int)d) + qd_gpu_ok(&L->wk, (int)kvd, (int)d) + qd_gpu_ok(&L->wv, (int)kvd, (int)d) + qd_gpu_ok(&L->wo, (int)d, (int)qd); ntot += 4; }
            vk_moe_xin = m->x; nsb += vk_moe_sh_n(m, L); vk_moe_xin = NULL;
        }
        fprintf(stderr, "qwen4exp: prompt em lote na placa (ate %d tokens por passada): %d de %d produtos densos; especialistas %s",
                q4g.nb, nmm, ntot, q4g.bexp ? "nas vagas" : "na CPU");
        if (q4g.bexp) fprintf(stderr, " (%d por camada, %d temporarias com ate %d subidas por camada, frios na CPU), compartilhado de %d camadas", gx.S, vkbm.T, vk_tmp_u(), nsb);
        fprintf(stderr, "\n");
    }
    return 1;
}

/* ---- prompt em lote: especialistas da camada l para os B tokens de Xb [B][d] (notas do roteador em LG [B][E]) ----
   Pelo vk_moe_n: roteia na CPU, quentes nas vagas, frios com varios tokens em vagas temporarias, os outros na CPU; a soma
   pesada (e o compartilhado, quando a camada o tem na placa) fica em q4g.mo e desce para out [B][d]. Devolve 0 se o lote
   nao usa as vagas (ai o q4_moe faz tudo na CPU). */
static struct { const float *Xb; XQ *xqs; int *prep; } q4g_cx;
static void q4g_cold_n(Model *m, const Layer *L, int l, int B, const int *ce, const int *cb, const float *cw, int nc, float *xc,
                       void (*yield)(void)) {
    const int d = m->cfg.dim;
    float *Y = q4_scr(34, (size_t)B * d);
    memset(Y, 0, (size_t)B * d * sizeof(float));
    q4_exp_pairs(m, L, l, q4g_cx.Xb, B, q4g_cx.xqs, q4g_cx.prep, ce, cb, cw, nc, 0, Y, yield);
    tr_n(xc, Y, d, B);
}
static int q4g_moe_n(Model *m, const Layer *L, int l, const float *Xb, const float *LG, int B, float *out, XQ *xqs, int *prep) {
    const int d = m->cfg.dim;
    if (!q4g.bexp || B > q4g.nb) return 0;
    float *T = q4_scr(35, (size_t)B * d);
    q4g_cx.Xb = Xb; q4g_cx.xqs = xqs; q4g_cx.prep = prep;
    if (!vk_moe_xon && !vk_zero(q4g.mo, d * B)) die("qwen4exp: falha na execucao em Vulkan (lote)");       /* xon: zerado antes da leitura */
    vk_moe_out = q4g.mo; vk_moe_lgh = LG; vk_moe_xin = Xb; vk_moe_cold_fn = q4g_cold_n;
    const int sh = vk_moe_sh_n(m, L);
    vk_moe_n(m, L, l, B);
    const KvkBuf z = { 0 };
    vk_moe_out = z; vk_moe_lgh = NULL; vk_moe_xin = NULL; vk_moe_cold_fn = NULL;
    if (sh && q4g_yout(q4g.mo, B)) { q4g.nb_sh++; return 1; }      /* a soma vai ao residual na placa, sem leitura */
    const double t0 = now_sec();
    if (!kvk_buf_read(q4g.mo, 0, T, (size_t)d * B * 4)) die("qwen4exp: falha na execucao em Vulkan (leitura do lote)");
    vkbm.t_fin += now_sec() - t0;
    tr_n(out, T, B, d);
    if (sh) q4g.nb_sh++;
    else moe_shared_n(m, L, Xb, B, out, xqs);       /* compartilhado desta camada fora da placa */
    return 1;
}
static KvkStats q4g_kst(void) { KvkStats s; kvk_stats(&s); return s; }
/* o que o prompt em lote fez na placa desde o inicio do processo */
static void q4g_batch_stats(FILE *f) {
    fprintf(f, "lote na placa: produtos densos %.2f s (%.2f s nas transpostas da CPU)\n", vkqd.t_gpu, vkqd.t_tr);
    fprintf(f, "lote na placa: %ld tokens em %ld passadas, %ld produtos densos; especialistas: %ld pares na placa (%ld em vagas temporarias), %ld na CPU; compartilhado na placa em %ld camadas-passada; DeltaNet na placa em %ld camadas-passada\n",
            q4g.nb_tok, q4g.nb_pass, vkqd.prods, q4g.bexp ? vkbm.n_hot : 0L, q4g.bexp ? vkbm.n_tmp : 0L, q4g.bexp ? vkbm.n_cold : 0L, q4g.nb_sh, q4g.nb_dn);
    fprintf(f, "lote na placa: nucleo da atencao na placa em %ld camadas-passada (espelho do cache KV de %d posicoes); %ld produtos q4mv em lote; atencao toda na placa em %ld camadas-passada; indexador na placa em %ld\n", q4g.nb_att, q4g.kcap, q4g.nb_mv, q4g.nb_afull, q4g.nb_isel);
    if (q4g.bexp)      /* os mesmos contadores do vkbm que o KATANA_QN_PROF mostra no qwen35moe, somados no processo */
        fprintf(f, "lote na placa, especialistas: leitura/espera %.2f s, roteamento %.2f s, frios na CPU %.2f s, espera da leitura das temporarias %.2f s (arquivo %.2f s); "
                "pares: residentes %ld, temporarios %ld (%ld subidas, %ld em vaga reusada), CPU %ld; vagas %d + %d temporarias (ate %d subidas por camada)\n",
                vkbm.t_rd, vkbm.t_route, vkbm.t_cpu, vkbm.t_tmp, vkbm.t_frd, vkbm.n_hot - vkbm.n_tmp, vkbm.n_tmp, vkbm.n_tmpe, vkbm.n_reuse, vkbm.n_cold, gx.S, vkbm.T, vk_tmp_u());
    if (q4g.bexp)
        fprintf(f, "lote na placa, fim dos especialistas: temporarias depois da CPU %.2f s, soma dos frios %.2f s, leitura final %.2f s; "
                "frios da CPU: %ld especialistas distintos (pares por especialista: 1 %ld, 2 %ld, 3-4 %ld, 5-6 %ld, 7+ %ld), %ld faltas de pagina graves do processo durante eles; "
                "gancho entre as fatias: %ld chamadas, %ld vagas subidas em %.2f s, %ld envios, %ld saidas por anel cheio; "
                "esperas reais de fence (processo): %llu em %.2f s\n",
                vkbm.t_pump, vkbm.t_csum, vkbm.t_fin, vkbm.n_cexp, vkbm.n_chist[0], vkbm.n_chist[1], vkbm.n_chist[2], vkbm.n_chist[3], vkbm.n_chist[4], vkbm.n_majf,
                vkbm.n_ycall, vkbm.n_yup, vkbm.t_yield, vkbm.n_ysub, vkbm.n_yfull, (unsigned long long)q4g_kst().fence_waits, q4g_kst().fence_ns * 1e-9);
    if (q4g.bexp) vk_ls_print(f);
    if (q4g.isel_tok) fprintf(f, "lote na placa: indexador conferido com a CPU em %ld tokens-camada, %ld com posicoes diferentes (%ld quase empates do top-k)\n", q4g.isel_tok, q4g.isel_diff, q4g.isel_tie);
    fprintf(f, "lote na placa: residual na placa em %ld leituras-passada (entrada do bloco ja na placa para os produtos em %ld)\n", q4g.nb_res, q4g.nb_xk);
    fprintf(f, "lote na placa, cadeia densa: %ld blocos DeltaNet sem a entrada descer, %ld saidas de bloco direto ao misturador, %ld roteadores na leitura do feed-forward\n", q4g.nb_dnx, q4g.nb_yon, q4g.nb_rtx);
    q4g_ach_stats(f);
    if (q4g.n_tsp || q4g.n_tdef) fprintf(f, "geracao na placa: atencao esparsa toda na placa em %ld camadas-token (%ld chaves de bloco na placa); %ld camadas de atencao com o adiamento da anterior\n", q4g.n_tsp, q4g.n_tkey, q4g.n_tdef);
    fprintf(f, "geracao na placa: n-gramas na placa em %ld tokens (%ld com o adiamento da camada anterior); janela movida %ld vezes\n", q4g.n_ple, q4g.n_pled, q4g.n_pmv);
    fprintf(f, "geracao na placa: indexador em partes (notas, posto e saida espalhados) em %ld camadas-token\n", q4g.n_isplit);
    fprintf(f, "geracao na placa: fim da camada pelo q4fin (frios adiados, escrita e norma num lancamento) em %ld camadas-token\n", q4g.n_fin);
    if (vk_pre.on > 0) fprintf(f, "geracao na placa: quentes enviados antes do roteamento em %ld camadas-token (portao %d; %ld refeitos pelo caminho de sempre)\n", vk_pre.n, vk_pre.kind, vk_pre.redo);
    else if (getenv("KATANA_PREHOT")) fprintf(f, "geracao na placa: quentes antes do roteamento desligados (%s)\n", vk_pre.why ? vk_pre.why : "geracao sem especialistas nas vagas");
    bf16_report(f);
}
static int vk_batch_min(void);      /* src/engine/forward.c */

/* estado do DeltaNet: CPU -> placa (pos: posicao do proximo token; o anel da convolucao e indexado pela posicao) e volta */
static void q4g_sync(Model *m, int pos, int up) {
    const Config *c = &m->cfg;
    const size_t C = q4g.C, ns = (size_t)c->ssm_state * c->ssm_inner * 4;
    float *ring = xalloc(4 * C, 4);
    int ok = 1;
    for (int l = 0; l < c->n_layers && ok; l++) {
        const Layer *L = &m->layers[l];
        if (!L->lin) continue;
        float *cv = dn_CV(m, L);
        if (up) {
            memset(ring, 0, 4 * C * 4);
            for (int k = 0; k < 3; k++) if (pos - 3 + k >= 0) memcpy(ring + (size_t)((pos - 3 + k) & 3) * C, cv + (size_t)k * C, C * 4);
            ok = kvk_buf_write_q(q4g.dn.ring[L->lin_i], 0, ring, 4 * C * 4) && kvk_buf_write_q(q4g.dn.st[L->lin_i], 0, dn_S(m, L), ns);
        } else {
            ok = kvk_buf_read(q4g.dn.ring[L->lin_i], 0, ring, 4 * C * 4) && kvk_buf_read(q4g.dn.st[L->lin_i], 0, dn_S(m, L), ns);
            for (int k = 0; k < 3; k++) { if (pos - 3 + k >= 0) memcpy(cv + (size_t)k * C, ring + (size_t)((pos - 3 + k) & 3) * C, C * 4); else memset(cv + (size_t)k * C, 0, C * 4); }
        }
    }
    free(ring);
    if (!ok) die("qwen4exp: falha ao mover o estado da placa");
}
static int q4g_pos;         /* proxima posicao do estado que esta na placa */
/* bloco DeltaNet de B tokens na placa: Xb [B][d] (entrada ja normalizada), saida X2 [B][d]. O estado passa a morar na
   placa (q4g.loc); alpha e beta (poucas linhas, sem produto em lote) saem na CPU enquanto a placa faz qkv e z */
static int q4g_dn_n(Model *m, const Layer *L, const float *Xb, int B, int pos0, float *X2, XQ *xqs) {
    const Config *c = &m->cfg;
    if (!q4g.bdn || !(q4_opt & QO_BDN) || B > q4g.nb || B > vkqd.P) return 0;
    const int d = c->dim, C = q4g.C, inner = c->ssm_inner, NV = q4g.NV;
    if (!q4g.loc) { q4g_sync(m, pos0, 1); q4g.loc = 1; }
    static float *AL, *BE, *O; static int cap;
    if (cap < B) { free(AL); free(BE); free(O); cap = q4g.nb; AL = xalloc((size_t)cap * NV, 4); BE = xalloc((size_t)cap * NV, 4); O = xalloc((size_t)cap * inner, 4); }
    int prep = 0, ok = 1;
    const int mv = q4g.bx && (q4_opt & QO_BMV);
    const Q4Gx *ea = mv ? q4g_xfind(&L->walpha) : NULL, *eb = mv ? q4g_xfind(&L->wbeta) : NULL;
    const int abq = ea && eb && ea->g == eb->g && eb->r0 == ea->r0 + NV && d <= q4g.xcols;
    /* com a entrada do bloco ainda em bXb (q4g_hcr_n), [alpha|beta] leem dela antes do qkv (bXb pode ser a saida dos produtos) */
    const int xb = abq && q4g.xbon && q4_res_card();
    if (xb) { ok &= q4g_mv_n(ea, 2 * NV, q4g.bXb, q4g.bab, -1, B); q4g.nb_mv++; }
    q4g.xbon = 0;
    qd_in(Xb, d);
    ok &= qd_mul_dev(&L->wqkv, B, C, q4g.bqkv, xqs, &prep);
    ok &= qd_mul_dev(&L->wz, B, inner, q4g.bz, xqs, &prep);
    if (!ok || !kvk_flush()) die("falha na execucao em Vulkan (DeltaNet do lote)");
    if (xb) {
    } else if (abq) {        /* [alpha|beta] juntos no q4mv */
        ok &= kvk_buf_write_q(q4g.bxn, 0, Xb, (size_t)B * d * 4) && q4g_mv_n(ea, 2 * NV, q4g.bxn, q4g.bab, -1, B);
        q4g.nb_mv++;
    } else {        /* na CPU, enquanto a placa faz qkv e z */
        int p2 = prep & 1;
        mm_n(AL, &L->walpha, Xb, xqs, &p2, B, NV, d);
        mm_n(BE, &L->wbeta, Xb, xqs, &p2, B, NV, d);
        tr_n(q4g.abT, AL, NV, B); tr_n(q4g.abT + (size_t)NV * B, BE, NV, B);
        ok &= kvk_buf_write_q(q4g.bab, 0, q4g.abT, (size_t)2 * NV * B * 4);
    }
    const int li = L->lin_i;
    vkqd.in_up = 0;        /* a saida do dn_seq ocupa a entrada dos produtos */
    {   const KvkBuf io[8] = { q4g.bqkv, q4g.bz, q4g.bab, q4g.dn.cw[li], q4g.dn.pr[li], q4g.dn.ring[li], q4g.dn.st[li], q4g.bo };
        const struct { int pos0, B, kmap; float e1, e2; } pc = { pos0, B, q4g.dn.kmap, c->eps, c->eps };
        ok &= kvk_dispatch(q4g.bseq, io, 8, &pc, sizeof pc, (uint32_t)NV, 1, 1); }
    {   const KvkBuf io[2] = { q4g.bqkv, q4g.dn.ring[li] };
        const struct { int pos0, B, ch; } pc = { pos0, B, C };
        ok &= kvk_dispatch(q4g.bcst, io, 2, &pc, sizeof pc, (uint32_t)((C + 255) / 256), 1, 1); }
    if (B <= vkqd.P && qd_gpu_ok(&L->wssm_out, d, inner)) {
        ok &= vk_mm_p(&L->wssm_out, q4g.bo, vkqd.y, d, inner, B, 0, 1);
        vkqd.prods++;
        if (ok && q4g_yout(vkqd.y, B)) {      /* a saida vai ao misturador na placa, sem leitura */
            if (!kvk_flush()) die("falha na execucao em Vulkan (DeltaNet do lote)");
        } else {
            if (!ok || !kvk_buf_read(vkqd.y, 0, vkqd.T, (size_t)d * B * 4)) die("falha na execucao em Vulkan (DeltaNet do lote)");
            tr_n(X2, vkqd.T, B, d);
        }
    } else {
        if (!ok || !kvk_buf_read(q4g.bo, 0, vkqd.T, (size_t)inner * B * 4)) die("falha na execucao em Vulkan (DeltaNet do lote)");
        tr_n(O, vkqd.T, B, inner);
        int p3 = 0;
        mm_n(X2, &L->wssm_out, O, xqs, &p3, B, d, inner);
    }
    q4g_pos = pos0 + B; q4g.nb_dn++;
    return 1;
}
/* janela da convolucao dos n-gramas: q->conv [S][R*d] (a entrada j e a do token pos - S + j) <-> anel da placa (vaga
   (pos + j) mod S); pos = proxima posicao */
static void q4g_ple_sync(int pos, int up) {
    const Q4 *q = q4g.pq;
    const size_t D = (size_t)q->R * q4g.d, S = (size_t)(q->pk - 1) * q->ng;
    int ok = 1;
    q4g.n_pmv++;
    for (size_t j = 0; j < S && ok; j++) {
        const size_t o = (size_t)(((size_t)pos + j) % S) * D * 4;
        ok = up ? kvk_buf_write_q(q4g.pr, o, q->conv + j * D, D * 4) : kvk_buf_read(q4g.pr, o, q->conv + j * D, D * 4);
    }
    if (!ok) die("qwen4exp: falha ao mover a janela dos n-gramas");
}
static void q4g_ple_home(void) {
    if (!q4g.on || !q4g.ploc) return;
    q4g_ple_sync(q4g.ppos, 0);
    q4g.ploc = 0;
}
/* uma espera: liga a parte da placa ja enfileirada, junta as linhas da tabela do token (CPU, pode ler o disco) e as sobe */
static int q4g_ple_rows(int tok) {
    const Q4 *q = q4g.pq;
    float *e = q4_scr(3, (size_t)(q->ng - 1) * q->hpn * q->pd);
    const double tk = q4_tick(-1, 0);
    if (!kvk_flush()) return 0;
    q4_ple_emb(q, &tok, 1, e);
    if (!q4g.pmv) {     /* projecoes na CPU */
        const size_t D = (size_t)q->R * q4g.d;
        float *kv = q4_scr(4, D + q4g.d);
        q4_ple_kv(q, e, kv, kv + D, 1, q4g.d);
        q4_tick(QP_PLE, tk);
        return kvk_buf_write_q(q4g.pkv, 0, kv, (D + q4g.d) * 4);
    }
    q4_tick(QP_PLE, tk);
    return kvk_buf_write_q(q4g.pe, 0, e, (size_t)(q->ng - 1) * q->hpn * q->pd * 4);
}
/* K, V e a parte do residual dos n-gramas (antes da leitura do misturador da camada q->ple_l) */
static int q4g_ple_emit(void) {
    const size_t D = (size_t)q4g.R * q4g.d;
    const KvkBuf b[5] = { q4g.X, q4g.pkv, q4g.pw, q4g.pr, q4g.meta };
    const float eps = q4g.peps;
    q4g.n_ple++;
    return (!q4g.pmv || (q4g_mv(&q4g.pK, q4g.pe, q4g.pkv, 0) && q4g_mv(&q4g.pV, q4g.pe, q4g.pkv, (int)D)))
        && kvk_dispatch(q4g.ple, b, 5, &eps, 4, (uint32_t)q4g.R, 1, 1);
}
static void q4g_home(Model *m) {        /* o estado volta para a CPU */
    q4g_ple_home();
    if (!q4g.on || !q4g.loc) return;
    q4g_sync(m, q4g_pos, 0);
    q4g.loc = 0;
}
/* cache KV: posicoes [p0, p1) da CPU para a placa (todas as camadas de atencao), no formato do kc/vc */
static int q4g_kv_up_l(Model *m, int p0, int p1, int only) {
    const Config *c = &m->cfg;
    const int kvd = c->n_kv * c->hd;
    if (p1 > q4g.kcap) p1 = q4g.kcap;
    if (p0 >= p1) return 1;
    const size_t n = (size_t)(p1 - p0) * kvd, es = q4g.kv16 ? 2 : 4;
    uint8_t *bk = xalloc(n, es), *bv = xalloc(n, es);
    float *row = xalloc(kvd, sizeof(float));
    int ok = 1;
    for (int l = 0; l < c->n_layers && ok; l++) {
        const Layer *L = &m->layers[l];
        if (L->lin || (only >= 0 && l != only)) continue;
        for (int kv = 0; kv < 2; kv++) {
            uint8_t *dst = kv ? bv : bk;
            for (int p = p0; p < p1; p++) {
                const size_t off = L->kv_off + (size_t)p * kvd, o = (size_t)(p - p0) * kvd;
                const uint16_t *h = kv ? m->vh : m->kh;
                if (h && q4g.kv16) { memcpy(dst + o * 2, h + off, (size_t)kvd * 2); continue; }
                if (h) for (int i = 0; i < kvd; i++) row[i] = f16_to_f32(h[off + i]);
                else if (m->kq8) q8_get(row, (kv ? m->vq8 : m->kq8) + off / 32 * 34, kvd);
                else memcpy(row, (kv ? m->vcache : m->kcache) + off, (size_t)kvd * 4);
                if (q4g.kv16) for (int i = 0; i < kvd; i++) ((uint16_t *)dst)[o + i] = f32_to_f16(row[i]);
                else memcpy(dst + o * 4, row, (size_t)kvd * 4);
            }
            ok = ok && kvk_buf_write_q(kv ? q4g.l[l].vc : q4g.l[l].kc, (size_t)p0 * kvd * es, dst, n * es);
        }
        ok = ok && kvk_wait();      /* bk/bv sao reusados pela camada seguinte */
    }
    free(bk); free(bv); free(row);
    return ok;
}
static int q4g_kv_up(Model *m, int p0, int p1) { return q4g_kv_up_l(m, p0, p1, -1); }
/* atencao de B tokens toda na placa (camada l): q/portao, k e v pelo produto em lote, norma, RoPE e cache espelhado pelo
   qkv_post, nucleo pelo att_flash (variante SEL) e portao pelo qn_gate32, saida pelo produto em lote. Na CPU so o indexador (posicoes escolhidas) e a
   copia das linhas novas do cache para o cache da CPU. out [B][d]. Devolve 0 se nao da */
static int *q4_att_index(Model *m, int l, const float *Xb, int pos0, int B, XQ *xqs, int *prep, int *scap_out, int **nsel_out);
static void q4_att_keys_kv(Model *m, int l, const float *Xb, const float *QG, float *K, const float *V, float *qq, int pos0, int B, XQ *xqs, int *prep, int kv);
static void q4_sel_cpu(Model *m, int l, const float *Xb, int pos0, int B, XQ *xqs, int *sel, int *nsel, int scap);
/* nucleo da atencao esparsa na placa (att_flash, variante SEL): q pronto e portao (projecao q intercalada por cabeca)
   transpostos [linha][B], posicoes escolhidas em bsel/bns. Um grupo por (token, cabeca kv) le cada linha de K/V uma vez
   para as cabecas do grupo, em ladrilhos de 32 posicoes. nck > 1 (so B = 1): as posicoes em nck pedacos no part e o att1r
   junta. Depois o portao sigmoide (qn_gate32). Saida o [qd][B] em fp32 */
static int q4g_sel_core(KvkBuf qt, KvkBuf qg, const Q4Gl *G, int scap, int B, int nck, KvkBuf o, float scale, int nh, int hd, int kvd, int nkv) {
    const KvkBuf io[6] = { qt, G->kc, G->vc, nck > 1 ? q4g.part : o, q4g.bsel, q4g.bns };
    const struct { int base, pos0, kvd, nkv, B; float scale; int scap, nck; } pc = { 0, 0, kvd, nkv, B, scale, scap, nck > 1 ? nck : 0 };
    int ok = kvk_dispatch(q4g.asel, io, 6, &pc, sizeof pc, (uint32_t)(B * nkv), (uint32_t)(nck > 1 ? nck : 1), 1);
    if (nck > 1) {
        const KvkBuf pb[2] = { q4g.part, o };
        const struct { int hd, nchunk; } rp = { hd, nck };
        ok = ok && kvk_dispatch(q4g.a1r, pb, 2, &rp, sizeof rp, (uint32_t)nh, 1, 1);
    }
    const KvkBuf gb[2] = { o, qg };
    const int gp[3] = { hd, nh, B };
    return ok && kvk_dispatch(q4g.agate, gb, 2, gp, sizeof gp, (uint32_t)(((size_t)nh * hd * B + 255) / 256), 1, 1);
}
/* KATANA_Q4_PROF=2: partes do q4g_att_full com espera da placa (kvk_wait) entre elas */
static const char *const q4_afname[6] = { "proj+qkv_post", "keys (CPU)", "iq+att_isel", "core", "wo", "KV rows read" };
static double q4_afp[6]; static long q4_afn;
static int q4_afon(void) {        /* le a variavel direto: o q4bench troca o q4_prof por rodada */
    static int on = -1;
    if (on < 0) on = getenv("KATANA_Q4_PROF") && atoi(getenv("KATANA_Q4_PROF")) >= 2;
    return on;
}
static void q4_af_print(void) {
    if (!q4_afn) return;
    double tot = 0.0;
    for (int i = 0; i < 6; i++) tot += q4_afp[i];
    printf("batch attention (q4g_att_full, %ld calls, %.3f s):\n", q4_afn, tot);
    for (int i = 0; i < 6; i++) printf("  %-16s %8.3f s %5.1f%%\n", q4_afname[i], q4_afp[i], tot > 0 ? 100 * q4_afp[i] / tot : 0.0);
}
static double q4_af(int i, double t0) {
    if (!q4_afon()) return 0.0;
    kvk_flush(); kvk_wait();
    const double t = now_sec();
    if (i >= 0) q4_afp[i] += t - t0;
    return t;
}
/* houve imagem na conversa: grava depois das hd/2 frequencias uma linha de angulos prontos por posicao pos0..pos0+B-1 e, se
   blk >= 0, mais uma (a de indice B) com a posicao blk (primeira do bloco do indice que fecha). Sem imagem nao faz nada.
   Devolve onde a linha 0 comeca (em floats), 0 = os kernels usam posicao x frequencia */
static int q4g_angles(const Model *m, int pos0, int B, int blk, int *ok) {
    if (!vis_rp) return 0;
    const Config *c = &m->cfg;
    const int hf = c->hd / 2, half = (c->rope_dim > 0 && c->rope_dim < c->hd ? c->rope_dim : c->hd) / 2, n = B + (blk >= 0);
    float *a = q4_scr(36, (size_t)n * half);
    for (int b = 0; b < n; b++) for (int i = 0; i < half; i++) a[b * half + i] = q4_ang(m, b < B ? pos0 + b : blk, i);
    *ok = *ok && kvk_buf_write_q(q4g.freq, (size_t)hf * 4, a, (size_t)n * half * 4);
    return hf;
}
static int q4g_att_full(Model *m, int l, const float *Xb, float *out, int pos0, int B, XQ *xqs) {
    const Config *c = &m->cfg;
    const Layer *L = &m->layers[l];
    const Q4Gl *G = &q4g.l[l];
    const int d = c->dim, nh = c->n_heads, hd = c->hd, qd = nh * hd, kvd = c->n_kv * hd;
    if (!q4g.bafull || !(q4_opt & QO_BATT) || !q4g.att1 || B > q4g.nb || B > vkqd.P || pos0 + B > q4g.kcap) return 0;
    int ok = 1, prep = 0;
    static int afreg;
    if (q4_afon() && !afreg) { afreg = 1; atexit(q4_af_print); }
    double ta = q4_af(-1, 0.0);
    if (q4_afon()) q4_afn++;
    if (q4g.kvn < pos0) { ok &= q4g_kv_up(m, q4g.kvn, pos0); q4g.kvn = pos0; }
    qd_in(Xb, d); prep |= 2;      /* o ln_mul do indexador nao refaz o qd_in */
    {   /* q/portao, k e v: pelo produto em lote; a matriz que nao esta nele (q4mv, CPU) sai pelo caminho comum e sobe transposta */
        const Mat *W3[3] = { &L->wq, &L->wk, &L->wv };
        const int r3[3] = { 2 * qd, kvd, kvd };
        const KvkBuf o3[3] = { q4g.bw, q4g.bK, q4g.bV };
        for (int i = 0; i < 3; i++) {
            if (qd_gpu_ok(W3[i], r3[i], d)) { ok &= qd_mul_dev(W3[i], B, r3[i], o3[i], xqs, &prep); continue; }
            if (q4g_ach_mv(W3[i], r3[i], o3[i], B, NULL)) continue;      /* a entrada ficou na placa: q4mv direto dela */
            float *T3 = q4_scr(34, (size_t)B * r3[i]), *TT = q4_scr(35, (size_t)B * r3[i]);
            ln_mul(q4_card, T3, W3[i], Xb, xqs, &prep, B, r3[i], d);
            tr_n(TT, T3, r3[i], B);
            ok &= kvk_buf_write_q(o3[i], 0, TT, (size_t)r3[i] * B * 4);
        }
    }
    const int ang = q4g_angles(m, pos0, B, -1, &ok);
    {   const KvkBuf io[12] = { q4g.bqt, q4g.bK, q4g.bV, q4g.grid, q4g.grid, q4g.grid, G->kc, G->vc, q4g.freq, q4g.bw, G->qn, G->kn };
        const struct { int base, pos0, hd, neox, has_bias, d, kvd, norm, B; float eps; int nrot, qst; } pc =
            { 0, pos0, hd, ang ? 2 : 1, 0, qd, kvd, 2, B, c->eps, c->rope_dim > 0 && c->rope_dim < hd ? c->rope_dim : hd, 2 * hd };
        ok &= kvk_dispatch(q4g.bpost, io, 12, &pc, sizeof pc, (uint32_t)(((size_t)B * (qd / 2 + kvd / 2 + kvd) + 127) / 128), 1, 1); }
    if (!ok || !kvk_flush()) die("falha na execucao em Vulkan (atencao do lote)");
    ta = q4_af(0, ta);
    const Q4 *q = m->q4;
    const int nbk = (pos0 + B) / q->ratio, ni = q->in * q->ihd;
    int scap = q->ibudget + q->ratio, p2 = prep;
    if (pos0 + B < scap) scap = pos0 + B;
    if (scap > 4096) die("qwen4exp: posicoes demais para o nucleo da atencao na placa");
    const int gsel = q4g.isel.p && nbk <= 2048 && (size_t)ni <= q4g.wout && (size_t)(nbk + 1) * q->ihd <= q4g.win * (size_t)vkqd.P
;
    if (gsel) {      /* indexador na placa: chaves dos blocos na CPU (poucas linhas), q do indexador, notas e top-k na placa */
        if (!q4g_ach_keys(m, l, pos0, B)) q4_att_keys_kv(m, l, Xb, NULL, NULL, NULL, NULL, pos0, B, xqs, &p2, 0);
        ta = q4_af(1, ta);
        if (qd_gpu_ok(&q->l[l].iq, ni, d)) ok &= qd_mul_dev(&q->l[l].iq, B, ni, vkqd.y, xqs, &p2);
        else if (q4g_ach_mv(&q->l[l].iq, ni, vkqd.y, B, &G->iq)) {
        } else {       /* q do indexador fora do produto em lote: sai pelo caminho comum e sobe transposta */
            float *IQ = q4_scr(13, (size_t)B * ni);
            ln_mul(q4_card, IQ, &q->l[l].iq, Xb, xqs, &p2, B, ni, d);
            tr_n(vkqd.T, IQ, ni, B);
            ok &= kvk_buf_write_q(vkqd.y, 0, vkqd.T, (size_t)ni * B * 4);
        }
        const float *keys = q->ikey + (size_t)q->l[l].ia * (c->ctx / q->ratio + 1) * q->ihd;
        if (nbk) ok &= kvk_buf_write_q(vkqd.xin, 0, keys, (size_t)nbk * q->ihd * 4);      /* a entrada dos produtos ja foi lida */
        vkqd.in_up = 0;
        const KvkBuf io[6] = { vkqd.y, nbk ? vkqd.xin : q4g.grid, G->iqn, q4g.freq, q4g.bsel, q4g.bns };
        const struct { int B, pos0, nh, hd, ratio, top, scap, rhalf; float eps; int ang; } pi = { B, pos0, q->in, q->ihd, q->ratio, q->ibudget / q->ratio, scap, c->rope_dim / 2, c->eps, ang };
        ok &= kvk_dispatch(q4g.isel, io, 6, &pi, sizeof pi, (uint32_t)B, 1, 1);
        ta = q4_af(2, ta);
        q4g.nb_isel++;
        if (q4_dbg.x) {      /* conferencia (q4bdiff/q4check): as mesmas posicoes que a CPU escolheria */
            if (!ok || !kvk_flush()) die("falha na execucao em Vulkan (indexador do lote)");
            int *gs = xalloc((size_t)B * scap, 4), *gn = xalloc(B, 4), *cs = xalloc((size_t)B * scap, 4), *cn = xalloc(B, 4);
            ok = kvk_buf_read(q4g.bsel, 0, gs, (size_t)B * scap * 4) && kvk_buf_read(q4g.bns, 0, gn, (size_t)B * 4);
            q4_sel_cpu(m, l, Xb, pos0, B, xqs, cs, cn, scap);
            for (int t = 0; t < B; t++) {
                q4g.isel_tok++;
                if (gn[t] == cn[t] && !memcmp(gs + (size_t)t * scap, cs + (size_t)t * scap, (size_t)cn[t] * 4)) continue;
                if (q4_isel_tie(m, l, Xb + (size_t)t * d, pos0 + t, gs + (size_t)t * scap, gn[t], cs + (size_t)t * scap, cn[t])) q4g.isel_tie++;
                else q4g.isel_diff++;
            }
            free(gs); free(gn); free(cs); free(cn);
        }
    } else {         /* CPU: indexador (iq/ik pelo produto da placa, que ja leu a sua saida) */
        int sc2, *nsel;
        const int *sel = q4_att_index(m, l, Xb, pos0, B, xqs, &p2, &sc2, &nsel);
        ok &= kvk_buf_write_q(q4g.bsel, 0, sel, (size_t)B * scap * 4) && kvk_buf_write_q(q4g.bns, 0, nsel, (size_t)B * 4);
        ta = q4_af(1, ta);
    }
    if (q4_dbg.x) ta = q4_af(-1, 0.0);
    ok &= q4g_sel_core(q4g.bqt, q4g.bw, G, scap, B, 0, vkqd.y, c->kq_mul / sqrtf((float)hd), nh, hd, kvd, c->n_kv);
    ta = q4_af(3, ta);
    const int wo = qd_gpu_ok(&L->wo, d, qd);
    if (wo) { ok &= vk_mm_p(&L->wo, vkqd.y, q4g.bw, d, qd, B, 0, 1); vkqd.prods++; }
    ta = q4_af(4, ta);
    /* linhas novas do cache espelhado para o cache da CPU (a referencia da geracao e do caminho da CPU) */
    const size_t es = q4g.kv16 ? 2 : 4, nkv = (size_t)B * kvd;
    static uint8_t *kb, *vb; static float *row; static size_t cap;
    if (cap < nkv) { free(kb); free(vb); free(row); cap = nkv; kb = xalloc(cap, 4); vb = xalloc(cap, 4); row = xalloc(2 * (size_t)kvd, 4); }
    const KvkBuf rb[3] = { G->kc, G->vc, wo ? q4g.bw : vkqd.y };
    const int yo = wo && ok && q4g_yout(q4g.bw, B);      /* a saida vai ao misturador na placa, sem leitura */
    const int kq = yo && q4g_ach_kvq(m, l, pos0, B);      /* as linhas novas descem com a leitura do feed-forward */
    ok = ok && (kq ? kvk_flush() : kvk_buf_read(G->kc, (size_t)pos0 * kvd * es, kb, nkv * es) && kvk_buf_read(G->vc, (size_t)pos0 * kvd * es, vb, nkv * es))
         && (yo || kvk_buf_read(rb[2], 0, vkqd.T, (size_t)(wo ? d : qd) * B * 4));
    if (!ok) die("falha na execucao em Vulkan (atencao do lote)");
    if (!kq) q4g_kv_rows(m, L, pos0, B, kb, vb, row);
    ta = q4_af(5, ta);
    if (yo) {
    } else if (wo) tr_n(out, vkqd.T, B, d);
    else {
        static float *O; static size_t oc;
        if (oc < (size_t)B * qd) { free(O); oc = (size_t)B * qd; O = xalloc(oc, 4); }
        tr_n(O, vkqd.T, B, qd);
        int p3 = 0;
        mm_n(out, &L->wo, O, xqs, &p3, B, d, qd);
    }
    vkqd.in_up = 0;
    if (l == q4g.alast) q4g.kvn = pos0 + B;
    q4g.nb_att++; q4g.nb_afull++;
    return 1;
}
/* nucleo da atencao esparsa de B tokens na placa (camada l): qq [B][qd] pronto, QG [B][2qd] (portao), posicoes escolhidas
   sel [B][scap] / nsel; saida O [B][qd]. As linhas novas do cache (ja gravadas na CPU) sobem para o espelho; na ultima
   camada de atencao do lote, kvn avanca. Devolve 0 se nao da (fica na CPU) */
static int q4g_att_n(Model *m, int l, const float *qq, const float *QG, const int *sel, const int *nsel, int scap, int pos0, int B, float *O, int card) {
    if (!card && !(B == 1 && q4g.on && (q4_opt & QO_GPU) && !gpu.force_cpu && !cpu_exact && !q4_dbg.x)) return 0;      /* geracao com a placa: um token (a passada da CPU do q4bdiff/q4check fica na CPU) */
    const Config *c = &m->cfg;
    const int nh = c->n_heads, hd = c->hd, qd = nh * hd, kvd = c->n_kv * hd;
    if (!q4g.batt || !(q4_opt & QO_BATT) || !q4g.att1 || B > q4g.nb || scap > 4096 || pos0 + B > q4g.kcap) return 0;
    const Q4Gl *G = &q4g.l[l];
    int ok = 1;
    if (q4g.kvn < pos0) { ok &= q4g_kv_up(m, q4g.kvn, pos0); q4g.kvn = pos0; }
    ok &= q4g_kv_up_l(m, pos0, pos0 + B, l);
    vkqd.in_up = 0;        /* bqq ocupa a entrada dos produtos */
    static float *T; static size_t tc;      /* o nucleo usa q, portao e saida transpostos [linha][B] */
    if (tc < (size_t)B * 2 * qd) { free(T); tc = (size_t)B * 2 * qd; T = xalloc(tc, 4); }
    if (B == 1) ok &= kvk_buf_write_q(q4g.bqq, 0, qq, (size_t)qd * 4) && kvk_buf_write_q(q4g.bqg, 0, QG, (size_t)2 * qd * 4);
    else {
        tr_n(T, qq, qd, B); ok &= kvk_buf_write_q(q4g.bqq, 0, T, (size_t)B * qd * 4);
        tr_n(T, QG, 2 * qd, B); ok &= kvk_buf_write_q(q4g.bqg, 0, T, (size_t)B * 2 * qd * 4);
    }
    ok &= kvk_buf_write_q(q4g.bsel, 0, sel, (size_t)B * scap * 4) && kvk_buf_write_q(q4g.bns, 0, nsel, (size_t)B * 4);
    ok &= q4g_sel_core(q4g.bqq, q4g.bqg, G, scap, B, 0, q4g.bao, c->kq_mul / sqrtf((float)hd), nh, hd, kvd, c->n_kv);
    if (!ok || !kvk_buf_read(q4g.bao, 0, B == 1 ? O : T, (size_t)B * qd * 4)) die("falha na execucao em Vulkan (atencao do lote)");
    if (B > 1) tr_n(O, T, B, qd);
    if (l == q4g.alast) q4g.kvn = pos0 + B;
    q4g.nb_att++;
    return 1;
}
static int q4g_hc(int mode, KvkBuf a, KvkBuf b, KvkBuf o, float eps, uint32_t groups) {
    const KvkBuf bb[3] = { a, b, o };
    return kvk_dispatch(q4g.hc[mode], bb, 3, &eps, 4, groups, 1, 1);
}
/* le os ramos: xn = entrada do bloco; inj (rank + R): pesos da escrita nos R ultimos */
static int q4g_read_rest(const Q4Gm *dn, const Q4Gm *up, KvkBuf inj, float eps) {
    const uint32_t gd = (uint32_t)((q4g.d + 255) / 256);
    return q4g_mv(dn, q4g.N, q4g.DN, 0)
        && q4g_hc(1, q4g.DN, q4g.DN, inj, eps, (uint32_t)((q4g.rank + q4g.R + 255) / 256)) && q4g_mv(up, inj, q4g.U, 0)
        && q4g_hc(2, q4g.N, q4g.U, q4g.xn, eps, gd);
}
static int q4g_read(const Q4Gm *dn, const Q4Gm *up, KvkBuf norm, KvkBuf inj, float eps) {
    return q4g_hc(0, q4g.X, norm, q4g.N, eps, (uint32_t)q4g.R) && q4g_read_rest(dn, up, inj, eps);
}
/* frios adiados da camada anterior (vk_defer_fin): em vez de zerar yc, somar os frios nele e escrever nos ramos, a tabela
   fica guardada e o q4fin faz isso junto com a escrita da saida do misturador (inject iA) e a norma da leitura do feed-forward */
static int q4g_defer_fin(Model *m, int l, int woff, int k) { (void)m; (void)l; q4g.fon = 1; q4g.fwoff = woff; q4g.fk = k; return 1; }
static int q4g_write(KvkBuf inj);
static int q4g_write_read_f(const Q4Gl *G, float eps) {
    if (!q4g.fon) return q4g_write(q4g.iA) && q4g_read(&G->dF, &G->uF, G->nF, q4g.iF, eps);
    const KvkBuf b[8] = { q4g.X, vkm.bt, vkm.meta, q4g.iF, q4g.y, q4g.iA, G->nF, q4g.N };
    const struct { float eps; int woff, k; } pc = { eps, q4g.fwoff, q4g.fk };
    q4g.fon = 0; q4g.n_fin++;
    return kvk_dispatch(q4g.fin, b, 8, &pc, sizeof pc, (uint32_t)q4g.R, 1, 1) && q4g_read_rest(&G->dF, &G->uF, q4g.iF, eps);
}
static void q4_att(Model *m, int l, const float *Xb, float *out, int pos0, int B, XQ *xqs);
static int q4g_write_from(KvkBuf y, KvkBuf inj) { return q4g_hc(3, y, inj, q4g.X, 0, (uint32_t)(((size_t)q4g.R * q4g.d + 255) / 256)); }
static int q4g_write(KvkBuf inj) { return q4g_write_from(q4g.y, inj); }
/* adiamento dos frios (vk_moe_ffn_x): com a soma dos quentes em q4g.y, escreve o feed-forward da camada l - 1 nos ramos,
   na camada dos n-gramas a parte deles (q4ple, sobre o residual ainda sem os frios, como a leitura do misturador) e
   enfileira o misturador DeltaNet da camada l; os frios chegam depois em q4g.yc e entram nos ramos com os mesmos pesos (iF) */
/* KATANA_Q4_PROF=3: marcas de tempo da placa (kvk_ts) por parte, ordenadas pelo tempo; cada diferenca vai para a tag da marca */
enum { QG_GAP, QG_COPY, QG_EMB, QG_RDA, QG_DN, QG_ATT, QG_RDF, QG_RT, QG_SH, QG_HOT, QG_SUM, QG_CUP, QG_CSUM, QG_RDO, QG_HEAD, QG_AQKV, QG_AIDX, QG_ACORE, QG_AIQ, QG_AISC, QG_GATE, QG_N };
static const char *const q4g_tsname[QG_N] = { "card idle (buffer start)", "copy to CPU", "embedding upload", "write iF + read A (+n-grams)", "DeltaNet", "attention",
    "write iA + read F (q4fin)", "router", "shared expert", "hot experts", "hot sum", "cold upload", "cold sum (no q4fin)", "read out", "output head",
    "attention q/k/v + indexer q (+norm, RoPE)", "attention top-k pick", "attention core",
    "attention block key", "attention block scores", "gate (card waits for the CPU)" };
static double q4g_tst[QG_N], q4g_tsg[QG_N]; static long q4g_tsc[QG_N];      /* tsg: parada da placa antes da parte */
static void q4g_ts_acc(void) {
    static uint64_t ns[4096]; static int tg[4096], ix[4096];
    const int n = kvk_ts_read(ns, tg, 4096);
    for (int i = 0; i < n; i++) ix[i] = i;
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && ns[ix[j]] < ns[ix[j - 1]]; j--) { const int t = ix[j]; ix[j] = ix[j - 1]; ix[j - 1] = t; }
    for (int i = 1; i < n; i++) {
        const int t = tg[ix[i]];
        if (t < 0 || t >= QG_N) continue;
        const double dt = 1e-9 * (double)(ns[ix[i]] - ns[ix[i - 1]]);
        q4g_tst[t] += dt; q4g_tsc[t]++;
        if (t == QG_GAP) { int j = i + 1; while (j < n && tg[ix[j]] == QG_GAP) j++; if (j < n && tg[ix[j]] < QG_N) q4g_tsg[tg[ix[j]]] += dt; }
    }
}
/* escolha do indexador de um token espalhada pela placa: posto de cada bloco (marca) e depois o lugar de cada marcado; as
   mesmas comparacoes e a mesma ordem de saida da escolha num grupo so (ISEL_PICK), conferidas no q4g_isel_test */
static int q4g_isel_pick(const KvkBuf *io7, const void *pi, size_t pib, int nbk) {
    const uint32_t g = (uint32_t)((nbk + 255) / 256);
    return kvk_dispatch(q4g.irk, io7, 7, pi, pib, g, 1, 1) && kvk_dispatch(q4g.iou, io7, 7, pi, pib, g, 1, 1);
}
#define QGT(t) do { if (q4_prof >= 3) kvk_ts(t); } while (0)
/* atencao de um token toda na placa (camada l, posicao q4g.tpos), da entrada q4g.xn ate a saida em q4g.y, sem esperar pela CPU.
   Regime denso (tmode 1): att1f sobre as actx posicoes. Esparso (tmode 2): qkv_post (norma, RoPE, k/v no espelho), q do
   indexador, chave do bloco que fecha neste token (q4ikey), top-k (att_isel) e nucleo (att_flash, variante SEL, em pedacos) com B = 1. Entrada, q/k/v
   crus descem depois com a leitura do feed-forward (cache KV e chaves da CPU) */
static int q4g_att_tok(Model *m, int l) {
    const Config *c = &m->cfg;
    Q4Gl *G = &q4g.l[l];
    const int d = c->dim, hd = c->hd, nh = c->n_heads, qd = nh * hd, kvd = c->n_kv * hd, pos = q4g.tpos;
    const int nrot = c->rope_dim > 0 && c->rope_dim < hd ? c->rope_dim : hd;
    const float scale = c->kq_mul / sqrtf((float)hd);
    const Q4 *q = m->q4;
    /* Tudo o que le a entrada da camada (q4g.xn) vai num grupo so, com uma barreira antes do primeiro: q, k, v, a copia da
       entrada e, no regime esparso, a q do indexador e a k do bloco que fecha. Cada um grava no seu buffer e nenhum le o
       que o outro grava, entao a placa pode rodar todos juntos. A q do indexador (512 linhas) e k/v (512 cada) ocupam
       so uma fracao da placa quando rodam sozinhos, um depois do outro; juntos com a q (8192 linhas) enchem as faixas
       paradas. Mesmos kernels, mesmas entradas e mesmas saidas: a conta de cada linha nao muda. */
    const int sp_ = q4g.tmode != 1, key_ = sp_ && q4g.tpos % q->ratio == q->ratio - 1;
    int ok = q4g_mv(&G->q, q4g.xn, q4g.qg, 0);
    kvk_set_auto_barrier(0);
    ok = ok && q4g_mv(&G->k, q4g.xn, q4g.kb, 0) && q4g_mv(&G->v, q4g.xn, q4g.vb, 0);
    if (sp_) ok = ok && q4g_mv(&G->iq, q4g.xn, q4g.iq1, 0);
    if (key_) ok = ok && q4g_mv(&G->ik, q4g.xn, q4g.ik1, 0);
    ok = ok && kvk_buf_copy(q4g.xa, 0, q4g.xn, 0, (size_t)d * 4);
    kvk_set_auto_barrier(1);
    if (q4g.tmode == 1) {
        QGT(QG_AQKV);
        const KvkBuf ab[15] = { q4g.qg, q4g.kb, q4g.vb, q4g.grid, q4g.grid, q4g.grid, G->kc, G->vc, q4g.att, q4g.dn.o,
                                q4g.freq, G->qn, G->kn, q4g.meta, q4g.part };
        const struct { int base, ctx, hd, kvd, group, neox, has_bias, norm, d; float scale, eps; int chunk, nchunk, nrot, qst, gate; } ap =
            { 0, q4g.actx, hd, kvd, nh / c->n_kv, 1, 0, 2, qd, scale, c->eps, q4g.chunk, q4g.nchunk, nrot, 2 * hd, 1 };
        ok = ok && kvk_dispatch(q4g.a1f, ab, 15, &ap, sizeof ap, (uint32_t)nh, (uint32_t)q4g.nchunk, 1);
        if (q4g.nchunk > 1) {
            const KvkBuf pb[2] = { q4g.part, q4g.dn.o };
            const struct { int hd, nchunk; } rp2 = { hd, q4g.nchunk };
            ok = ok && kvk_dispatch(q4g.a1r, pb, 2, &rp2, sizeof rp2, (uint32_t)nh, 1, 1);
        }
        QGT(QG_ACORE);
        return ok && q4g_mv(&G->o, q4g.dn.o, q4g.y, 0);
    }
    {   const KvkBuf io[12] = { q4g.q1, q4g.kb, q4g.vb, q4g.grid, q4g.grid, q4g.grid, G->kc, G->vc, q4g.freq, q4g.qg, G->qn, G->kn };
        const struct { int base, pos0, hd, neox, has_bias, d, kvd, norm, B; float eps; int nrot, qst; } pc =
            { 0, pos, hd, vis_rp ? 2 : 1, 0, qd, kvd, 2, 1, c->eps, nrot, 2 * hd };
        ok = ok && kvk_dispatch(q4g.bpost, io, 12, &pc, sizeof pc, (uint32_t)((qd / 2 + kvd / 2 + kvd + 127) / 128), 1, 1); }
    QGT(QG_AQKV);
    const Q4L *Ql = &q->l[l];
    const int ih = q->ihd, rh = c->rope_dim / 2;
    int scap = q->ibudget + q->ratio;
    if (pos + 1 < scap) scap = pos + 1;
    if (key_) {      /* o bloco fecha neste token: a chave dele sai na placa (a da CPU sobe no proximo); a k crua ja saiu com q/k/v */
        const struct { int hd, ratio, blk, pos, rhalf, useacc, aofs; float eps; int ang; } pk =
            { ih, q->ratio, pos / q->ratio, pos - (q->ratio - 1), rh, q->ratio > 1, Ql->ia * ih, c->eps, vis_rp ? hd / 2 + nrot / 2 : 0 };
        const KvkBuf kb[5] = { q4g.ik1, q4g.iac, G->ikn, q4g.freq, G->ky };
        ok = ok && kvk_dispatch(q4g.ikey, kb, 5, &pk, sizeof pk, 1, 1, 1);
        q4g.n_tkey++;
    }
    QGT(QG_AIQ);
    {   const KvkBuf io[6] = { q4g.iq1, G->ky, G->iqn, q4g.freq, q4g.bsel, q4g.bns };
        const struct { int B, pos0, nh, hd, ratio, top, scap, rhalf; float eps; int ang; } pi = { 1, pos, q->in, ih, q->ratio, q->ibudget / q->ratio, scap, rh, c->eps, vis_rp ? hd / 2 : 0 };
        const int nbk = (pos + 1) / q->ratio;
        if (q4g.isc.p && q4g.irk.p && q4g.iou.p && nbk > pi.top && nbk <= 2048 && 256 % q->in == 0) {      /* as mesmas contas, em duas partes */
            const KvkBuf io7[7] = { q4g.iq1, G->ky, G->iqn, q4g.freq, q4g.bsel, q4g.bns, q4g.iscg };
            const int bb = 256 / q->in;     /* blocos por grupo: uma thread por bloco e cabeca */
            ok = ok && kvk_dispatch(q4g.isc, io7, 7, &pi, sizeof pi, (uint32_t)((nbk + bb - 1) / bb), 1, 1);
            QGT(QG_AISC);
            ok = ok && q4g_isel_pick(io7, &pi, sizeof pi, nbk);
            q4g.n_isplit++;
        } else ok = ok && kvk_dispatch(q4g.isel, io, 6, &pi, sizeof pi, 1, 1, 1); }
    QGT(QG_AIDX);
    {   /* um token: so n_kv grupos deixariam a placa ociosa; as posicoes vao em pedacos de ~64 (o part do att1f) e o att1r junta */
        const int nck = (scap + 63) / 64 < Q4_SCK ? (scap + 63) / 64 : Q4_SCK;
        ok = ok && q4g_sel_core(q4g.q1, q4g.qg, G, scap, 1, nck, q4g.dn.o, scale, nh, hd, kvd, c->n_kv); }
    QGT(QG_ACORE);
    q4g.n_tsp++;
    return ok && q4g_mv(&G->o, q4g.dn.o, q4g.y, 0);
}
/* camada l toda na placa no token em curso (misturador DeltaNet, ou atencao no regime do token): o adiamento pode chegar nela */
static int q4g_tok_card(const Model *m, int l) {
    return m->layers[l].lin || (q4g.l[l].att && q4g.tmode);
}
/* escrita do feed-forward da camada l - 1 nos ramos e o misturador da camada l (a mesma sequencia do caminho sem adiamento) */
static int q4g_emit_rec(Model *m, int l) {
    const Q4Gl *G = &q4g.l[l];
    const int lin = m->layers[l].lin;
    const int ok = q4g_write(q4g.iF) && (l != m->q4->ple_l || q4g_ple_emit()) && q4g_read(&G->dA, &G->uA, G->nA, q4g.iA, m->cfg.eps);
    QGT(QG_RDA);
    const int ok2 = ok && (lin ? vk_dn_1(m, &m->layers[l], &q4g.dn, q4g.xn, q4g.y, 0) : q4g_att_tok(m, l));
    QGT(lin ? QG_DN : QG_ATT);
    return ok2;
}
static void q4g_defer_count(const Model *m, int l) { if (!m->layers[l].lin) q4g.n_tdef++; if (l == m->q4->ple_l) q4g.n_pled++; }
static int q4g_defer_emit(Model *m, int l) { q4g_defer_count(m, l); return q4g_emit_rec(m, l); }
/* o mesmo, ja gravado e guardado durante a espera da leitura da camada (kvk_hold): envia os quentes e depois ele */
static int q4g_defer_rel(Model *m, int l) { q4g_defer_count(m, l); return kvk_release(); }
static int q4g_defer_post(Model *m, int l) { (void)m; (void)l; return q4g_write_from(q4g.yc, q4g.iF); }
/* KATANA_Q4_PROF: o token inteiro do q4g_token em fases (relogio corrido: cada marca soma o tempo desde a anterior),
   as fases do vk_moe_ffn_x (vk_tp), o envio e a espera do kvk, e o que fica fora do q4g_token (cabeca, amostragem) */
enum { QT_PRE, QT_EMB, QT_MIX, QT_RDREC, QT_WAIT, QT_KEYS, QT_SH, QT_MOE, QT_WRF, QT_FALL, QT_FREC, QT_FWAIT, QT_END, QT_N };
static const char *const q4t_name[QT_N] = { "setup (KV/keys up)", "embedding+upload", "mixer record (no defer)", "ffn read+router record",
    "layer read (submit+wait)", "attention keys (CPU)", "shared record+flush", "moe (vk_moe_ffn_x)", "write F record", "CPU fallback paths",
    "final read+head record", "final read (submit+wait)", "history" };
static const char *const vk_tp_name[VT_N] = { "route (CPU)", "hot+shared record", "early cold", "sum+next mixer record", "submit before cold",
    "cold experts (CPU)", "cold upload record", "cold sum record" };
static double q4t_wb[3]; static long q4t_nb[3];
static double q4t[QT_N], q4t_tok, q4t_fwd, q4t_head, q4t_loop; static long q4t_n; static KvkStats q4t_k0, q4t_kd;
#define QT(i) do { if (q4_prof > 0) { const double t_ = now_sec(); q4t[i] += t_ - qt0; qt0 = t_; } } while (0)
static void q4t_print(void) {
    if (!q4t_n) return;
    const double k = 1e3 / q4t_n;
    double s = 0.0, sv = 0.0;
    for (int i = 0; i < QT_N; i++) s += q4t[i];
    for (int i = 0; i < VT_N; i++) sv += vk_tp[i];
    printf("token breakdown (%ld tokens): loop %.2f ms/token = q4_forward %.2f + outside (sampling, compare) %.2f\n", q4t_n, k * q4t_loop, k * q4t_fwd, k * (q4t_loop - q4t_fwd));
    printf("  q4_forward %.2f = q4g_token %.2f + head on CPU/softcap %.2f + rest %.2f\n", k * q4t_fwd, k * q4t_tok, k * q4t_head, k * (q4t_fwd - q4t_tok - q4t_head));
    for (int i = 0; i < QT_N; i++) printf("  %-28s %7.3f ms/token\n", q4t_name[i], k * q4t[i]);
    printf("  %-28s %7.3f ms/token (q4g_token minus phases)\n", "untimed", k * (q4t_tok - s));
    for (int i = 0; i < VT_N; i++) printf("    moe: %-24s %7.3f ms/token\n", vk_tp_name[i], k * vk_tp[i]);
    printf("    moe: %-24s %7.3f ms/token\n", "rest", k * (q4t[QT_MOE] - sv));
    double gs = 0.0;
    for (int i = 0; i < QG_N; i++) gs += q4g_tst[i];
    if (gs > 0) {
        printf("  card timeline (KATANA_Q4_PROF=3, from first to last mark): %.3f ms/token\n", k * gs);
        for (int i = 0; i < QG_N; i++) printf("    card: %-30s %7.3f ms/token (%5.1f marks/token), idle before it %6.3f\n", q4g_tsname[i], k * q4g_tst[i], (double)q4g_tsc[i] / q4t_n, k * q4g_tsg[i]);
    }
    printf("  layer read: card busy at end of colds %ld layers %.1f us avg, idle %ld layers %.1f us avg, layer 0 %ld %.1f us avg\n",
           q4t_nb[1], q4t_nb[1] ? 1e6 * q4t_wb[1] / q4t_nb[1] : 0.0, q4t_nb[0], q4t_nb[0] ? 1e6 * q4t_wb[0] / q4t_nb[0] : 0.0, q4t_nb[2], q4t_nb[2] ? 1e6 * q4t_wb[2] / q4t_nb[2] : 0.0);
    printf("  kvk per token: %.1f submits %.3f ms, %.1f waits %.3f ms, %.1f dispatches, %.2f real ring waits %.3f ms\n",
           (double)q4t_kd.submits / q4t_n, 1e-9 * k * q4t_kd.submit_ns, (double)q4t_kd.waits / q4t_n, 1e-9 * k * q4t_kd.wait_ns,
           (double)q4t_kd.dispatches / q4t_n, (double)q4t_kd.fence_waits / q4t_n, 1e-9 * k * q4t_kd.fence_ns);
}
static void q4t_reset(void) { memset(q4t, 0, sizeof q4t); memset(vk_tp, 0, sizeof vk_tp); memset(&q4t_kd, 0, sizeof q4t_kd); memset(q4t_wb, 0, sizeof q4t_wb); memset(q4g_tst, 0, sizeof q4g_tst); memset(q4g_tsg, 0, sizeof q4g_tsg); memset(q4g_tsc, 0, sizeof q4g_tsc); memset(q4t_nb, 0, sizeof q4t_nb); q4t_tok = q4t_fwd = q4t_head = q4t_loop = 0.0; q4t_n = 0; }
/* um token; deixa em m->x a entrada da projecao final e, com want e a projecao na placa, os logits em m->logits (q4g.lgok) */
static void q4g_token(Model *m, int tok, int pos, int want) {
    const Config *c = &m->cfg;
    Q4 *q = m->q4;
    const int d = c->dim, D = q->R * d, qd = c->n_heads * c->hd, kvd = c->n_kv * c->hd;
    static XQ xqs[1];
    double qt0 = q4_prof > 0 ? now_sec() : 0.0;
    const double qts = qt0;
    vk_tp_on = q4_prof > 0;
    if (vk_tp_on) kvk_stats(&q4t_k0);
    if (q4_prof >= 3) kvk_ts_begin(4096);
    float *X = q4_scr(20, D), *xb = q4_scr(21, d + c->n_expert), *Y = q4_scr(22, d), *QG = q4_scr(29, 2 * (size_t)qd), *K = q4_scr(30, kvd), *V = q4_scr(31, kvd);
    if (!q4g.loc) { q4g_sync(m, pos, 1); q4g.loc = 1; }
    if (q->n_ple && !q4g.ploc) { q4g_ple_sync(pos, 1); q4g.ploc = 1; q4g.ppos = pos; }
    /* nucleo da atencao na placa: so enquanto o indice ve todas as posicoes (como no q4_sel_job) */
    const int a1 = q4g.att1 && pos < q4g.actx && (pos + 1) / q->ratio <= q->ibudget / q->ratio;
    /* alem dele, a atencao esparsa toda na placa enquanto o espelho cobre a posicao (q4g_att_tok) */
    const int sp = !a1 && q4g.att1 && q4g.tsp && pos < q4g.kcap && (pos + 1) / q->ratio <= 2048 && q->ibudget + q->ratio <= 4096;
    q4g.tpos = pos; q4g.tmode = a1 ? 1 : sp ? 2 : 0;
    if (q4g.kvn > pos) q4g.kvn = pos;
    if ((a1 || sp) && q4g.kvn < pos && !q4g_kv_up(m, q4g.kvn, pos)) die("qwen4exp: falha ao copiar o cache KV para a placa");
    if (a1 || sp) q4g.kvn = pos + 1;
    if (sp) {       /* chaves prontas do indice que a placa ainda nao tem; com o bloco fechando agora, as somas abertas */
        const int nb0 = pos / q->ratio, ih = q->ihd, kst = c->ctx / q->ratio + 1;
        int lo = q4g.ikup < q4_ikdirty ? q4g.ikup : q4_ikdirty, ok0 = 1;
        if (lo > nb0) lo = nb0;
        for (int l = 0; l < c->n_layers && ok0; l++)
            if (!m->layers[l].lin && nb0 > lo)
                ok0 = kvk_buf_write_q(q4g.l[l].ky, (size_t)lo * ih * 4, q->ikey + ((size_t)q->l[l].ia * kst + lo) * ih, (size_t)(nb0 - lo) * ih * 4);
        if (ok0 && pos % q->ratio == q->ratio - 1) {
            int na = 0;
            for (int l = 0; l < c->n_layers; l++) na += q->ratios[l] != 0;
            ok0 = kvk_buf_write_q(q4g.iac, 0, q->iacc, (size_t)na * ih * 4);
        }
        if (!ok0) die("qwen4exp: falha ao copiar as chaves do indice para a placa");
        q4g.ikup = nb0; q4_ikdirty = 1 << 30;
    }
    float *XA = q4_scr(32, d), *QQ = q4_scr(33, qd);
    q4_pw = 1; q4_ptok[1]++;
    QT(QT_PRE);
    double tk = q4_tick(-1, 0);
    embed_row(m, X, tok);
    for (int r = 1; r < q->R; r++) memcpy(X + (size_t)r * d, X, d * sizeof(float));
    const int mt[4] = { pos, vis_rp != NULL, 0, 0 };      /* houve imagem: angulos prontos (q4g_angles) no lugar de pos * freq */
    int ok = 1;
    if (q4g.freq.b) q4g_angles(m, pos, 1, q->ratio && pos % q->ratio == q->ratio - 1 ? pos - (q->ratio - 1) : -1, &ok);
    ok = ok && kvk_buf_write_q(q4g.X, 0, X, (size_t)D * 4) && kvk_buf_write_q(q4g.meta, 0, mt, 16);
    QGT(QG_EMB);
    q4_tick(QP_EMB, tk);
    if (q->n_ple && q->ple_l == 0) ok = ok && q4g_ple_rows(tok);
    QT(QT_EMB);
    int pre = 0;        /* o misturador desta camada ja foi para a fila (adiamento dos frios da anterior) */
    for (int l = 0; l < c->n_layers && ok; l++) {
        const Layer *L = &m->layers[l];
        Q4Gl *G = &q4g.l[l];
        if (l == q->ple_l && q->n_ple && !pre) ok = ok && q4g_ple_emit();      /* com pre, ja foi no q4g_defer_emit */
        if (!pre) { ok = ok && q4g_read(&G->dA, &G->uA, G->nA, q4g.iA, c->eps); QGT(QG_RDA); }
        if (L->lin) {
            if (!pre) { ok = ok && vk_dn_1(m, L, &q4g.dn, q4g.xn, q4g.y, 0); QGT(QG_DN); }
        } else {
            tk = q4_tick(-1, 0);
            if (G->att && q4g.tmode) {     /* tudo na placa; entrada, q/k/v descem junto com a leitura do feed-forward (chaves e cache da CPU) */
                if (!pre) { ok = ok && q4g_att_tok(m, l); QGT(QG_ATT); }
                q4_tick(QP_ATP, tk);
            } else if (G->att) {
                QT(QT_MIX);
                ok = ok && q4g_mv(&G->q, q4g.xn, q4g.qg, 0);
                kvk_set_auto_barrier(0);        /* k e v leem a mesma entrada da q e gravam em buffers proprios (como no q4g_att_tok) */
                ok = ok && q4g_mv(&G->k, q4g.xn, q4g.kb, 0) && q4g_mv(&G->v, q4g.xn, q4g.vb, 0);
                kvk_set_auto_barrier(1);
                const KvkBuf rb[4] = { q4g.xn, q4g.qg, q4g.kb, q4g.vb };
                void *const rd[4] = { xb, QG, K, V };
                const size_t rn[4] = { (size_t)d * 4, (size_t)2 * qd * 4, (size_t)kvd * 4, (size_t)kvd * 4 };
                ok = ok && kvk_buf_readv(rb, rd, rn, 4);
                q4_tick(QP_ATP, tk);
                float *O = q4_scr(11, qd);
                if (!ok) break;
                q4_att_core(m, l, xb, QG, K, V, O, pos, 1, xqs, NULL);
                ok = kvk_buf_write_q(q4g.dn.o, 0, O, (size_t)qd * 4) && q4g_mv(&G->o, q4g.dn.o, q4g.y, 0);
            } else {
                QT(QT_MIX);
                ok = ok && kvk_buf_read(q4g.xn, 0, xb, (size_t)d * 4);
                q4_tick(QP_ATP, tk);
                if (!ok) break;
                q4_att(m, l, xb, Y, pos, 1, xqs);
                ok = kvk_buf_write_q(q4g.y, 0, Y, (size_t)d * 4);
            }
        }
        QT(G->att && !q4g.tmode && !L->lin ? QT_FALL : QT_MIX);
        ok = ok && q4g_write_read_f(G, c->eps);
        QGT(QG_RDF);
        if (l + 1 == q->ple_l && q->n_ple) ok = ok && q4g_ple_rows(tok);       /* a CPU junta as linhas enquanto a placa faz esta camada */
        if (G->rt.ok) ok = ok && q4g_mv(&G->rt, q4g.xn, q4g.xn, d);
        QGT(QG_RT);
        QT(QT_RDREC);
        tk = q4_tick(-1, 0);
        const int ka = !L->lin && G->att && q4g.tmode;
        const KvkBuf rb[5] = { q4g.xn, q4g.xa, q4g.qg, q4g.kb, q4g.vb };
        void *const rd[5] = { xb, XA, QG, K, V };
        const size_t rn[5] = { (size_t)(d + (G->rt.ok ? c->n_expert : 0)) * 4, (size_t)d * 4, (size_t)2 * qd * 4, (size_t)kvd * 4, (size_t)kvd * 4 };
        /* camada com especialistas nas vagas: a leitura marca um evento e o compartilhado (so depende da entrada, ja na placa)
           vai no mesmo buffer, depois dela; durante a espera do evento a CPU grava e guarda o misturador da camada seguinte
           (q4g_emit_rec), que entra na fila depois dos quentes. A ordem na fila e a mesma de sempre */
        const int pip = q4g.exp && G->sh, nx = l + 1 < c->n_layers && q4g_tok_card(m, l + 1);
        double tw = 0.0;
        if (pip) {
            ok = ok && kvk_readv_mark(rb, rn, ka ? 5 : 1);
            QT(QT_WAIT);
        } else ok = ok && kvk_buf_readv(rb, rd, rn, ka ? 5 : 1);
        if (G->sh && ok) {     /* compartilhado: despachado agora, roda junto com os especialistas da CPU */
            /* o portao do compartilhado (uma linha) le a mesma entrada do gate/up e grava em outro buffer: sem barreira
               entre os dois, roda junto em vez de segurar a placa sozinho */
            ok = vk_gmv_ex(&L->sg, q4g.xn, q4g.shh, q4g.xn, c->hidden, d, 0, 1);
            kvk_set_auto_barrier(0);
            ok = ok && q4g_mv(&G->sw, q4g.xn, q4g.shs, d);
            kvk_set_auto_barrier(1);
            ok = ok && q4g_mv(&G->sd, q4g.shh, q4g.shs, 0)
                 && q4g_hc(5, q4g.shs, q4g.iF, q4g.X, 0, (uint32_t)(((size_t)q4g.R * d + 255) / 256));
            QGT(QG_SH);
            /* quentes desta camada ja na fila, atras de um portao que o vk_moe_ffn_x abre depois de rotear */
            if (pip && ok && (q4_opt & QO_PREHOT)) ok = vk_moe_pre(m, L, l, q4g.xn);
            ok = ok && kvk_flush();
            QT(QT_SH);
        }
        if (pip && nx && ok) { ok = q4g_emit_rec(m, l + 1) && kvk_hold(); QT(QT_MIX); }
        if (pip) { tw = q4_prof > 0 ? now_sec() : 0.0; ok = ok && kvk_readv_end(rd, rn, ka ? 5 : 1); }
        q4_tick(QP_HCR, tk);        /* tempo da placa (mixers, DeltaNet, roteador) visto da CPU */
        if (q4_prof > 0) { const int b = l == 0 ? 2 : vk_tp_busy; q4t_nb[b]++; q4t_wb[b] += now_sec() - (pip ? tw : qt0); QT(QT_WAIT); }
        vk_tp_busy = 0;
        if (!ok) break;
        /* chaves da atencao na CPU (cache KV e indice, usados so a partir do proximo token). Com os especialistas nas vagas
           elas ficam para depois do vk_moe_ffn_x: feitas aqui, a placa esperava parada por elas antes de receber os quentes
           desta camada; la, a placa ja tem os quentes, a soma e o misturador seguinte na fila. Nada do que o roteamento e
           os especialistas usam vem delas (so XA, QG, K e V, que ja desceram), entao a ordem nao muda nenhuma conta. */
        if (ka && !pip) { int pz = 0; tk = q4_tick(-1, 0); q4_att_keys(m, l, XA, QG, K, V, QQ, pos, 1, xqs, &pz); q4_tick(QP_ATI, tk); }
        if (layer_tap) layer_tap(l, pos, xb);
        QT(QT_KEYS);
        if (pip) {     /* especialistas: quentes nas vagas, frios na CPU (vk_moe_ffn_x), soma gravada em q4g.y */
            const KvkBuf z = { 0 };
            tk = q4_tick(-1, 0);
            memcpy(gx.xn, xb, (size_t)d * sizeof(float));
            moe_lg_ext = G->rt.ok ? xb + d : NULL;
            /* adiamento: so com o misturador seguinte todo na placa (DeltaNet ou atencao no regime do token; na camada dos n-gramas eles tambem vao, q4g_defer_emit) */
            vk_defer_emit = q4g.defer && nx ? kvk_held() ? q4g_defer_rel : q4g_defer_emit : NULL;
            vk_defer_out = q4g.yc; vk_defer_post = q4g_defer_post; vk_defer_done = 0; vk_defer_fin = q4g_defer_fin;
            vk_moe_ffn_x(m, L, l, q4g.xn, q4g.y, 0, z);
            vk_defer_emit = NULL; vk_defer_out = z; vk_defer_post = NULL; vk_defer_fin = NULL;
            moe_lg_ext = NULL;
            q4_tick(QP_EG, tk);
            QT(QT_MOE);
            pre = vk_defer_done;
            if (kvk_held()) { ok = kvk_release(); pre = 1; }     /* sem frios adiados: a escrita e o misturador seguinte vao como estavam guardados */
            ok = ok && (pre || q4g_write(q4g.iF));
            QT(QT_WRF);
            if (ka && ok) {     /* o que ja esta gravado vai para a placa e as chaves saem enquanto ela trabalha */
                int pz = 0;
                ok = kvk_flush();
                tk = q4_tick(-1, 0); q4_att_keys(m, l, XA, QG, K, V, QQ, pos, 1, xqs, &pz); q4_tick(QP_ATI, tk);
                QT(QT_KEYS);
            }
        } else {
            pre = 0;
            q4_lg = G->rt.ok ? xb + d : NULL;
            q4_moe(m, l, xb, Y, 1, xqs, G->sh);
            q4_lg = NULL;
            ok = kvk_buf_write_q(q4g.y, 0, Y, (size_t)d * 4) && q4g_write(q4g.iF);
            QT(QT_FALL);
        }
    }
    vk_moe_pre_abort();     /* saida por erro com o portao da camada ainda fechado: abre, senao nada mais da fila termina */
    ok = ok && q4g_read(&q4g.dO, &q4g.uO, q4g.nO, q4g.iA, c->eps);
    QGT(QG_RDO);
    q4g.lgok = 0;
    if (ok && want && q4g.head) {      /* projecao final na placa, depois do mixer final; uma espera traz a entrada e os logits */
        const Mat *W = &m->lm_head;
        const KvkBuf rb[2] = { q4g.xn, q4g.lg };
        void *const rd[2] = { m->x, m->logits };
        const size_t rn[2] = { (size_t)d * 4, (size_t)c->vocab * 4 };
        ok = vk_gmv_raw(gpu_kind(W), *(const KvkBuf *)W->gbuf, q4g.xn, q4g.lg, q4g.xn, c->vocab, d, 0, 0, W->gs, W->go, 0, 0);
        QGT(QG_HEAD);
        QT(QT_FREC);
        ok = ok && kvk_buf_readv(rb, rd, rn, 2);
        q4g.lgok = ok;
    } else { QT(QT_FREC); ok = ok && kvk_buf_read(q4g.xn, 0, m->x, (size_t)d * 4); }
    QT(QT_FWAIT);
    if (q4_prof >= 3) { kvk_ts_end(); q4g_ts_acc(); qt0 = now_sec(); }
    if (!ok) die("qwen4exp: falha na execucao em Vulkan");
    q4g_pos = pos + 1; q4g.ppos = pos + 1; q4g.tmode = 0;
    q4_hist_push(q, tok);
    QT(QT_END);
    if (vk_tp_on) {
        KvkStats k1; kvk_stats(&k1);
        q4t_kd.submits += k1.submits - q4t_k0.submits; q4t_kd.submit_ns += k1.submit_ns - q4t_k0.submit_ns;
        q4t_kd.waits += k1.waits - q4t_k0.waits; q4t_kd.wait_ns += k1.wait_ns - q4t_k0.wait_ns;
        q4t_kd.dispatches += k1.dispatches - q4t_k0.dispatches;
        q4t_kd.fence_waits += k1.fence_waits - q4t_k0.fence_waits; q4t_kd.fence_ns += k1.fence_ns - q4t_k0.fence_ns;
        q4t_tok += now_sec() - qts; q4t_n++;
        vk_tp_on = 0;
    }
}

/* escolha do indexador de um token: a conta espalhada (ISEL_RANK + ISEL_OUT) contra a de um grupo (ISEL_PICK) e contra o
   q4_top da CPU, em notas aleatorias, com muitos empates, todas iguais, quase todas zero, +0/-0 e com inf/NaN (so placa x
   placa). O sel inteiro e comparado (as entradas nao gravadas ficam com -1 nos dois) e a metade das marcas do scg comeca suja */
static int q4g_isel_test(void) {
    if (!q4g.on) return 1;
    enum { NBM = 2048, SC = NBM * 8 + 8 };
    static const int cs[][4] = {     /* blocos, top, ratio, sobra */
        { 2048, 256, 4, 3 }, { 2048, 1, 1, 0 }, { 2047, 2046, 2, 1 }, { 833, 128, 4, 2 }, { 300, 64, 8, 7 }, { 257, 256, 1, 0 },
        { 256, 255, 4, 0 }, { 17, 4, 4, 1 }, { 2, 1, 4, 3 }, { 1000, 999, 1, 0 }, { 1500, 512, 2, 1 }, { 1025, 512, 4, 0 } };
    KvkPipe pk = kvk_pipe_create(att_isel_pk_spv, sizeof att_isel_pk_spv, 7, 40, NULL, NULL, 0);
    KvkPipe rk = kvk_pipe_create(att_isel_rk_spv, sizeof att_isel_rk_spv, 7, 40, NULL, NULL, 0);
    KvkPipe ou = kvk_pipe_create(att_isel_ou_spv, sizeof att_isel_ou_spv, 7, 40, NULL, NULL, 0);
    KvkBuf dm = kvk_buf_create(16, KVK_USAGE_RW), sg = kvk_buf_create(2 * NBM * 4, KVK_USAGE_RW);
    KvkBuf sa = kvk_buf_create(SC * 4, KVK_USAGE_RW), sb = kvk_buf_create(SC * 4, KVK_USAGE_RW);
    KvkBuf na = kvk_buf_create(16, KVK_USAGE_RW), nb_ = kvk_buf_create(16, KVK_USAGE_RW);
    float *s = xalloc(2 * NBM, 4);
    int *ia = xalloc(SC, 4), *ib = xalloc(SC, 4), *ie = xalloc(SC, 4), *neg = xalloc(SC, 4);
    uint8_t *mk = xalloc(NBM, 1);
    int ok = pk.p && rk.p && ou.p && dm.b && sg.b && sa.b && sb.b && na.b && nb_.b, bad = 0, runs = 0;
    for (int i = 0; i < SC; i++) neg[i] = -1;
    srand(23);
    for (int k = 0; ok && k < (int)(sizeof cs / sizeof cs[0]); k++) for (int pt = 0; ok && pt < 6; pt++) for (int rp = 0; ok && rp < 3; rp++) {
        const int nb = cs[k][0], top = cs[k][1], ratio = cs[k][2], n = nb * ratio + cs[k][3];
        for (int i = 0; i < nb; i++) {
            const float u = rand() / (float)RAND_MAX;
            s[i] = pt == 0 ? u * 40.0f : pt == 1 ? (float)(rand() % 4) : pt == 2 ? 1.5f : pt == 3 ? (rand() % 10 ? 0.0f : u)
                 : pt == 4 ? (float[]){ 0.0f, -0.0f, 1.0f, -1.0f, 0.0f, -0.0f, 2.0f, 1e-30f }[rand() % 8]
                 : (rand() % 16 == 0 ? NAN : rand() % 16 == 0 ? INFINITY : (float)(rand() % 3));
        }
        for (int i = nb; i < NBM; i++) s[i] = 99.0f;
        for (int i = 0; i < NBM; i++) s[NBM + i] = 1.0f;      /* marcas sujas: a parte espalhada tem que regravar as que le */
        const struct { int B, pos0, nh, hd, ratio, top, scap, rhalf; float eps; int ang; } pi = { 1, n - 1, 1, 1, ratio, top, top * ratio + ratio, 0, 0.0f, 0 };
        const KvkBuf io_a[7] = { dm, dm, dm, dm, sa, na, sg }, io_b[7] = { dm, dm, dm, dm, sb, nb_, sg };
        const uint32_t g = (uint32_t)((nb + 255) / 256);
        int ga = -2, gb = -3;
        ok = kvk_buf_write(sg, 0, s, 2 * NBM * 4) && kvk_buf_write(sa, 0, neg, SC * 4) && kvk_buf_write(sb, 0, neg, SC * 4)
             && kvk_buf_write(na, 0, neg, 4) && kvk_buf_write(nb_, 0, neg, 4)
             && kvk_dispatch(pk, io_a, 7, &pi, sizeof pi, 1, 1, 1)
             && kvk_dispatch(rk, io_b, 7, &pi, sizeof pi, g, 1, 1) && kvk_dispatch(ou, io_b, 7, &pi, sizeof pi, g, 1, 1)
             && kvk_buf_read(sa, 0, ia, SC * 4) && kvk_buf_read(sb, 0, ib, SC * 4) && kvk_buf_read(na, 0, &ga, 4) && kvk_buf_read(nb_, 0, &gb, 4);
        if (!ok) break;
        runs++;
        int e = ga != gb || memcmp(ia, ib, SC * 4) != 0;
        if (pt != 5) {      /* sem NaN: tambem a escolha da CPU */
            int o = 0;
            q4_top(s, nb, top, mk);
            memcpy(ie, neg, SC * 4);
            for (int b = 0; b < nb; b++) if (mk[b]) { for (int p = 0; p < ratio; p++) ie[o * ratio + p] = b * ratio + p; o++; }
            for (int p = nb * ratio; p < n; p++) ie[top * ratio + p - nb * ratio] = p;
            if (o != top || gb != top * ratio + n - nb * ratio || memcmp(ie, ib, SC * 4) != 0) e = 1;
        }
        if (e) { bad++; printf("escolha do indexador na placa: %d blocos, top %d, ratio %d, notas do tipo %d: DIFERENTE (nsel %d x %d)\n", nb, top, ratio, pt, ga, gb); }
    }
    if (!ok) printf("escolha do indexador na placa: FALHOU (%s)\n", kvk_error());
    else printf("escolha do indexador na placa (posto espalhado x um grupo x CPU): %d casos, %d diferentes: %s\n", runs, bad, bad ? "FALHOU" : "OK");
    kvk_buf_destroy(&dm); kvk_buf_destroy(&sg); kvk_buf_destroy(&sa); kvk_buf_destroy(&sb); kvk_buf_destroy(&na); kvk_buf_destroy(&nb_);
    kvk_pipe_destroy(&pk); kvk_pipe_destroy(&rk); kvk_pipe_destroy(&ou);
    free(s); free(ia); free(ib); free(ie); free(neg); free(mk);
    return ok && !bad;
}

/* produtos da placa em pesos aleatorios contra a linha dequantizada (q4check) */
static int q4g_test(void) {
    if (!q4g.on) return 1;
    enum { ROWS = 40 };
    const uint32_t ty[10] = { T_Q4_K, T_Q5_K, T_Q6_K, T_IQ3_S, T_IQ4_XS, T_BF16, T_IQ4_NL, T_Q2_0, T_Q8_0, T_F32 };
    const int cols[10] = { 2560, 6144, 6144, 2560, 2560, 10240, 640, 640, 640, 640 };
    int ok = q4g_isel_test();
    srand(11);
    for (int k = 0; k < 10; k++) {
        const int C = cols[k];
        const size_t sb = qbytes(ty[k], C), ub = ty[k] == T_BF16 ? 512 : qbytes(ty[k], qunit(ty[k]));
        uint8_t *q = xalloc(ROWS * sb, 1);
        float *x = xalloc(C, 4), *w = xalloc(C, 4), *o = xalloc(ROWS, 4);
        for (size_t i = 0; i < ROWS * sb; i++) q[i] = (uint8_t)(rand() >> 7);
        if (ty[k] == T_BF16) for (int i = 0; i < ROWS * C; i++) { const float v = rand() / (float)RAND_MAX - 0.5f; memcpy(q + 2 * (size_t)i, (const uint8_t *)&v + 2, 2); }
        else if (ty[k] == T_F32) for (int i = 0; i < ROWS * C; i++) ((float *)q)[i] = rand() / (float)RAND_MAX - 0.5f;
        else for (size_t b = 0; b < ROWS * sb / ub; b++) {
            const uint16_t h = (uint16_t)(0x1800 + (rand() & 0x3ff)), h2 = (uint16_t)(0x1400 + (rand() & 0x3ff));
            uint8_t *p = q + b * ub;
            if (ty[k] == T_Q6_K) memcpy(p + 208, &h, 2); else { memcpy(p, &h, 2); if (ty[k] == T_Q4_K || ty[k] == T_Q5_K) memcpy(p + 2, &h2, 2); }
        }
        for (int i = 0; i < C; i++) x[i] = rand() / (float)RAND_MAX - 0.5f;
        Mat W = { 0 };
        if (ty[k] == T_F32) W.f = (float *)q; else W.q = q;
        W.type = ty[k]; W.stride = sb;
        int fail = 0;
        Mat *pw0 = &W; const size_t nr = ROWS;
        const int viaq4 = q4g_type(ty[k]);      /* Q4_K/Q5_K/Q6_K: so pelos mv_* (abaixo) */
        Q4Gm g = { 0 };
        KvkBuf bx = q4g_vec(x, C, &fail), bo = q4g_buf(ROWS * 4, &fail);
        double worst = 0.0;
      for (int wide = 0; wide < 2; wide++) {      /* q4mv: uma linha por subgrupo, depois uma por grupo (modo largo) */
        if (viaq4) { kvk_buf_destroy(&g.b); g = q4g_mat(&pw0, &nr, 1, C, &fail, 1 + wide); }
        worst = 0.0;
        if (!viaq4) ;
        else if (fail || !q4g_mv(&g, bx, bo, 0) || !kvk_buf_read(bo, 0, o, ROWS * 4)) { printf("placa, tipo %u: FALHOU (%s)\n", ty[k], kvk_error()); ok = 0; }
        else for (int r = 0; r < ROWS; r++) {
            double e = 0.0, mag = 0.0;
            dequant(ty[k], q + r * sb, w, C);
            for (int i = 0; i < C; i++) { e += (double)w[i] * x[i]; mag += fabs((double)w[i] * x[i]); }
            const double er = fabs(o[r] - e) / mag;
            if (!(er <= worst)) worst = er;
        }
        if (viaq4) printf("produto na placa (q4mv%s), tipo %u: erro relativo %.1e: %s\n", wide ? ", largo" : "", ty[k], worst, worst < 2e-6 ? "OK" : "FALHOU");
        if (!(worst < 2e-6)) ok = 0;
        if (!viaq4) break;
      }
        /* o mesmo produto pelo caminho comum (layout entrelacado de 32 linhas, kernels mv_*, vk_gmv_raw) */
        if (ty[k] == T_BF16 || ty[k] == T_Q8_0 || ty[k] == T_F32 || ty[k] == T_Q4_K || ty[k] == T_Q5_K || ty[k] == T_Q6_K) {
            Mat *pw = &W;
            size_t bytes = 0;
            uint32_t *hb = gpu_build_buf(&pw, 1, ROWS, C, &bytes);
            KvkBuf bw = kvk_buf_create(bytes, KVK_USAGE_RW), bo2 = q4g_buf(ROWS * 4, &fail);
            double w2 = 0.0;
            if (!hb || !bw.b || fail || !kvk_buf_write(bw, 0, hb, bytes) || !vk_gmv_raw(gpu_kind(&W), bw, bx, bo2, bx, ROWS, C, 0, 0, 1, 0, 0, 0)
                || !kvk_buf_read(bo2, 0, o, ROWS * 4)) { printf("placa (mv_*), tipo %u: FALHOU (%s)\n", ty[k], kvk_error()); ok = 0; }
            else {
                for (int r = 0; r < ROWS; r++) {
                    double e = 0.0, mag = 0.0;
                    dequant(ty[k], q + r * sb, w, C);
                    for (int i = 0; i < C; i++) { e += (double)w[i] * x[i]; mag += fabs((double)w[i] * x[i]); }
                    const double er = fabs(o[r] - e) / mag;
                    if (!(er <= w2)) w2 = er;
                }
                printf("produto na placa (mv_*), tipo %u: erro relativo %.1e: %s\n", ty[k], w2, w2 < 2e-6 ? "OK" : "FALHOU");
                if (!(w2 < 2e-6)) ok = 0;
            }
            free(hb); kvk_buf_destroy(&bw); kvk_buf_destroy(&bo2);
        }
        kvk_buf_destroy(&g.b); kvk_buf_destroy(&bx); kvk_buf_destroy(&bo);
        free(q); free(x); free(w); free(o);
    }
    return ok;
}

/* katana q4gpu <gguf>: tempo das partes da placa por token (48 camadas), sem o trabalho da CPU */
/* sonda xK (etapa 0 do plano de geracao, docs/qwen4-generation-speedup-plan.md): a cadeia densa de um token com cada
   produto (q4mv e mv_q8) lancado para K entradas lendo os pesos uma vez, e as partes por posicao (mixers, passo do
   DeltaNet, escrita) lancadas K vezes; mais a cabeca xK. Da card(K) sem atencao, especialistas nem roteamento na CPU.
   Os valores das entradas nao importam (so o tempo); as saidas vao para buffers proprios de K vezes o tamanho */
static int q4g_bench_xk(Model *m) {
    const Config *c = &m->cfg;
    int fail = 0;
    size_t mc = 0, mr = 0;
    for (int l = 0; l < c->n_layers; l++) {
        const Q4Gl *G = &q4g.l[l];
        const Q4Gm *g[] = { &G->dA, &G->dF, &G->uA, &G->uF, &G->qkv, &G->z, &G->ab, &G->out, &G->q, &G->k, &G->v, &G->o, &G->rt };
        for (int i = 0; i < 13; i++) if (g[i]->ok) { if ((size_t)g[i]->cols > mc) mc = g[i]->cols; if ((size_t)g[i]->tot > mr) mr = g[i]->tot; }
    }
    if ((size_t)c->dim > mc) mc = c->dim;
    const size_t V = (size_t)c->vocab;
    KvkBuf X = kvk_buf_create(8 * mc * 4, KVK_USAGE_RW), O = kvk_buf_create(8 * (mr > V ? mr : V) * 4 + 4096, KVK_USAGE_RW);
    if (!X.b || !O.b) { fprintf(stderr, "q4gpu: sem VRAM para a sonda xK (%s)\n", kvk_error()); return 0; }
    {
        float *z = xalloc(8 * mc, 4);
        for (size_t i = 0; i < 8 * mc; i++) z[i] = 0.001f * (float)(i % 97);
        if (!kvk_buf_write(X, 0, z, 8 * mc * 4)) fail = 1;
        free(z);
    }
    (void)fail;
    static const int Ks[] = { 1, 2, 4, 8 };
    double base[3] = { 0 };
    printf("sonda xK (cadeia densa sem atencao nem especialistas; cabeca a parte):\n");
    for (int ki = 0; ki < 4; ki++) {
        const int K = Ks[ki];
        double best[3] = { 1e9, 1e9, 1e9 };       /* produtos, por posicao (mixers/DeltaNet/escrita), cabeca */
        for (int part = 0; part < 3; part++)
            for (int rep = 0; rep < 8; rep++) {
                kvk_wait();
                const double t0 = now_sec();
                int ok = 1;
                vk_nx = K;
                if (part == 2) {
                    const Mat *W = &m->lm_head;
                    if (q4g.head && W->gbuf) ok &= vk_gmv_raw(gpu_kind(W), *(const KvkBuf *)W->gbuf, X, O, X, c->vocab, c->dim, 0, 0, W->gs, W->go, 0, 0);
                } else
                    for (int l = 0; l < c->n_layers; l++) {
                        const Layer *L = &m->layers[l];
                        Q4Gl *G = &q4g.l[l];
                        const int li = L->lin ? L->lin_i : 0;
                        const KvkBuf sb[9] = { q4g.dn.qkv, q4g.dn.z, q4g.dn.ab, q4g.dn.cw[li], q4g.dn.pr[li], q4g.dn.ring[li], q4g.dn.st[li], q4g.dn.o, q4g.meta };
                        const struct { int pos, kmap; float e1, e2; } sp = { 0, 1, c->eps, c->eps };
                        if (part == 0) {
                            for (int h = 0; h < 2; h++) {
                                ok &= q4g_mv(h ? &G->dF : &G->dA, X, O, 0);
                                ok &= q4g_mv(h ? &G->uF : &G->uA, X, O, 0);
                            }
                            if (L->lin) { ok &= q4g_mv(&G->qkv, X, O, 0) && q4g_mv(&G->z, X, O, 0) && q4g_mv(&G->ab, X, O, 0) && q4g_mv(&G->out, X, O, 0); }
                            else if (G->att) { ok &= q4g_mv(&G->q, X, O, 0) && q4g_mv(&G->k, X, O, 0) && q4g_mv(&G->v, X, O, 0) && q4g_mv(&G->o, X, O, 0); }
                            if (G->rt.ok) ok &= q4g_mv(&G->rt, X, O, 0);
                        } else {
                            vk_nx = 1;
                            for (int k = 0; k < K; k++)
                                for (int h = 0; h < 2; h++) {
                                    ok &= q4g_hc(0, q4g.X, h ? G->nF : G->nA, q4g.N, c->eps, (uint32_t)q4g.R);
                                    ok &= q4g_hc(1, q4g.DN, q4g.DN, h ? q4g.iF : q4g.iA, c->eps, 2);
                                    ok &= q4g_hc(2, q4g.N, q4g.U, q4g.xn, c->eps, 10);
                                    if (!h && L->lin) ok &= kvk_dispatch(q4g.dn.step, sb, 9, &sp, sizeof sp, (uint32_t)q4g.NV, 1, 1);
                                    ok &= q4g_write(h ? q4g.iF : q4g.iA);
                                }
                        }
                    }
                vk_nx = 1;
                if (!kvk_wait() || !ok) die("q4gpu: falha na sonda xK");
                const double t = now_sec() - t0;
                if (t < best[part]) best[part] = t;
            }
        if (K == 1) memcpy(base, best, sizeof base);
        printf("  K=%d: produtos %6.2f ms (%.2fx de K=1)  por posicao %6.2f ms  cabeca %6.2f ms (%.2fx)  soma %6.2f ms (%.2fx)\n", K,
               1e3 * best[0], best[0] / base[0], 1e3 * best[1], 1e3 * best[2], best[2] / base[2], 1e3 * (best[0] + best[1] + best[2]),
               (best[0] + best[1] + best[2]) / (base[0] + base[1] + base[2]));
    }
    kvk_buf_destroy(&X); kvk_buf_destroy(&O);
    return 0;
}
static int q4g_bench(Model *m) {
    const Config *c = &m->cfg;
    if (!q4g.on) die("q4gpu: placa inativa");
    float *xb = xalloc(2 * (size_t)c->n_heads * c->hd + c->dim + c->n_expert, 4);
    static const char *const nm[] = { "tudo, um envio so", "tudo, leitura por camada", "mixers: rms", "mixers: down", "mixers: silu/sig", "mixers: up", "mixers: mix", "escrita", "deltanet qkv", "deltanet z",
        "deltanet ab", "deltanet passo", "deltanet out", "atencao q", "atencao k v", "atencao out", "roteador", "so leitura (60)" };
    for (int k = 0; k < 18; k++) {
        double best = 1e9;
        for (int rep = 0; rep < 8; rep++) {
            kvk_wait();
            const double t0 = now_sec();
            int ok = 1, nd = 0;
            for (int l = 0; l < c->n_layers; l++) {
                const Layer *L = &m->layers[l];
                Q4Gl *G = &q4g.l[l];
                const int li = L->lin ? L->lin_i : 0;
                const KvkBuf sb[9] = { q4g.dn.qkv, q4g.dn.z, q4g.dn.ab, q4g.dn.cw[li], q4g.dn.pr[li], q4g.dn.ring[li], q4g.dn.st[li], q4g.dn.o, q4g.meta };
                const struct { int pos, kmap; float e1, e2; } sp = { 0, 1, c->eps, c->eps };
                const int all = k < 2;
                for (int h = 0; h < 2; h++) {
                    if (all || k == 2) ok &= q4g_hc(0, q4g.X, h ? G->nF : G->nA, q4g.N, c->eps, (uint32_t)q4g.R), nd++;
                    if (all || k == 3) ok &= q4g_mv(h ? &G->dF : &G->dA, q4g.N, q4g.DN, 0), nd++;
                    if (all || k == 4) ok &= q4g_hc(1, q4g.DN, q4g.DN, h ? q4g.iF : q4g.iA, c->eps, 2), nd++;
                    if (all || k == 5) ok &= q4g_mv(h ? &G->uF : &G->uA, h ? q4g.iF : q4g.iA, q4g.U, 0), nd++;
                    if (all || k == 6) ok &= q4g_hc(2, q4g.N, q4g.U, q4g.xn, c->eps, 10), nd++;
                    if (!h && L->lin) {
                        if (all || k == 8) ok &= q4g_mv(&G->qkv, q4g.xn, q4g.dn.qkv, 0);
                        if (all || k == 9) ok &= q4g_mv(&G->z, q4g.xn, q4g.dn.z, 0);
                        if (all || k == 10) ok &= q4g_mv(&G->ab, q4g.xn, q4g.dn.ab, 0);
                        if (all || k == 11) ok &= kvk_dispatch(q4g.dn.step, sb, 9, &sp, sizeof sp, (uint32_t)q4g.NV, 1, 1);
                        if (all || k == 12) ok &= q4g_mv(&G->out, q4g.dn.o, q4g.y, 0);
                    } else if (!h && G->att) {
                        if (all || k == 13) ok &= q4g_mv(&G->q, q4g.xn, q4g.qg, 0);
                        if (all || k == 14) ok &= q4g_mv(&G->k, q4g.xn, q4g.kb, 0) && q4g_mv(&G->v, q4g.xn, q4g.vb, 0);
                        if (k == 1) ok &= kvk_buf_read(q4g.qg, 0, xb, 4096);
                        if (all || k == 15) ok &= q4g_mv(&G->o, q4g.dn.o, q4g.y, 0);
                    }
                    if (all || k == 7) ok &= q4g_write(h ? q4g.iF : q4g.iA), nd++;
                }
                if ((all || k == 16) && G->rt.ok) ok &= q4g_mv(&G->rt, q4g.xn, q4g.xn, c->dim);
                if (k == 1 || k == 17) ok &= kvk_buf_read(q4g.xn, 0, xb, (size_t)(c->dim + c->n_expert) * 4);
            }
            if (k == 17) for (int i = 0; i < 12; i++) ok &= kvk_buf_read(q4g.xn, 0, xb, 4096);
            if (!kvk_wait() || !ok) die("q4gpu: falha");
            const double t = now_sec() - t0;
            if (t < best) best = t;
        }
        printf("%-28s %7.2f ms/token\n", nm[k], best * 1e3);
    }
    return q4g_bench_xk(m);
}
