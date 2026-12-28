/* ---------- qwen4exp, prompt em lote na placa: camada de atencao sem idas e voltas no meio (bit QO_ACH) ----------
   Item 5 da cadeia densa de docs/qwen4-prompt-plan.md (P3, depois P4). Antes, uma camada de atencao do lote com tudo na
   placa tinha tres esperas alem da leitura do feed-forward: a entrada do bloco descia (Xb, [B][d]); as matrizes fora do
   produto em lote subiam essa mesma entrada de novo, liam a saida, transpunham na CPU e subiam o resultado (ou saiam na
   CPU, caso do ik do Qwen4); e as linhas novas do cache KV desciam no fim. Agora:
   - a entrada do bloco nao desce (q4g_ach_ok decide no q4g_hcr_n). As matrizes do produto em lote (q/portao, k, v, q
     do indexador no Qwen4) ja leem a copia transposta que o misturador deixa na entrada dos produtos; as do q4mv leem
     bXb, que o misturador deixou na placa, e a saida e transposta la mesmo (q4g_ach_mv);
   - sobra uma leitura pequena no meio, a saida do ik [B][ihd]: as chaves dos blocos continuam na CPU (soma, media, norma
     e RoPE do q4_ik_acc), a mesma conta de antes sobre essa saida;
   - as linhas novas do espelho do cache KV sao copiadas na placa para bK/bV (livres depois do qkv_post) e descem junto
     com a leitura do feed-forward da mesma camada (q4g_ach_rd/q4g_ach_put no q4g_hcr_n), sem espera propria. Ate la
     ninguem le o cache da CPU dessas posicoes. Esta parte nao depende da primeira: vale sempre que a saida da atencao
     vai ao misturador na placa.
   O que muda nas contas: nada nas matrizes que o lote ja fazia na placa (mesmo kernel, mesma entrada). O ik e a q do
   indexador que o lote fazia na CPU (matriz de poucas linhas fora do registro do q4mv em lote: no Qwen4, o ik) passam
   para o q4mv da placa, com a matriz que a atencao esparsa de um token ja usa (q4g.l[l].iq/ik): os ultimos bits dessas
   saidas mudam (outra ordem de soma) e com eles os das chaves; as posicoes escolhidas so mudam num quase empate do top-k
   dos blocos. Sem essa matriz na VRAM, ou com q/k/v na CPU, a entrada desce como antes.
   Sem o bit (KATANA_Q4_OPT) o caminho e o de antes. A conferencia do q4bdiff/q4check (que precisa de Xb) tambem fica no
   de antes. */
static struct {
    int pos0;                       /* posicao do primeiro token do lote em curso (q4_batch) */
    int on, used;                   /* on: a entrada do bloco desta camada ficou na placa (q4g_hcr_n), o Xb da CPU nao vale; used: as chaves ja sairam por ela */
    int pend, pl, ppos, pB;         /* linhas novas do cache KV (camada, posicao, tokens) esperando a leitura do feed-forward */
    uint8_t *kb, *vb; float *row; size_t cap;
    long n_x, n_cpu, n_kv, n_late;  /* camadas-passada: sem a entrada descer, das quais com o ik vindo da CPU para a placa; linhas na leitura do feed-forward, lidas a parte */
} q4a;

/* por onde sai o produto W [rows][d] com a entrada do bloco na placa: 1 = produto em lote (vk_mm_p) e 2 = q4mv em lote
   do registro (*ex), os dois como o ln_mul ja fazia; 3 = q4mv com a matriz alt da atencao de um token (o ln_mul iria
   para a CPU); 0 = so na CPU. Com adaptador (W->lr) so o 1: o q4mv em lote nao o soma, como no q4g_xfind */
static int q4g_ach_mode(const Mat *W, int rows, int d, int B, const Q4Gm *alt, Q4Gx *ex) {
    if (B <= vkqd.P && qd_gpu_ok(W, rows, d)) return 1;
    const int mv = q4g.bx && (q4_opt & QO_BMV) && B <= q4g.nb && rows <= q4g.xrows;       /* a saida cabe em bxo */
    const Q4Gx *e = mv && ln_mul_alt == q4g_ln_alt ? q4g_xfind(W) : NULL;
    if (e && d == e->g->cols && d <= q4g.xcols) { if (ex) *ex = *e; return 2; }
    if (mv && !W->lr && alt && alt->ok && alt->b.b && alt->n == 1 && alt->w[0] == W && alt->cols == d && alt->tot == rows) {
        if (ex) *ex = (Q4Gx){ W, alt, 0 };
        return 3;
    }
    return 0;
}
/* a camada de atencao l roda inteira sem o Xb da CPU? As mesmas condicoes do q4g_att_full (entrada, indexador na placa) e
   todas as matrizes da entrada com produto na placa. Chamado pelo q4g_hcr_n antes de decidir se a entrada desce */
static int q4g_ach_ok(const Model *m, int l, int B) {
    const Config *c = &m->cfg;
    const Layer *L = &m->layers[l];
    const Q4 *q = m->q4;
    const Q4Gl *G = &q4g.l[l];
    const int d = c->dim, qd = c->n_heads * c->hd, kvd = c->n_kv * c->hd, pos0 = q4a.pos0;
    if (L->lin || !(q4_opt & QO_ACH) || !q4_card || q4_dbg.x) return 0;
    if (!q4g.bafull || !(q4_opt & QO_BATT) || !q4g.att1 || B > q4g.nb || B > vkqd.P || pos0 + B > q4g.kcap) return 0;
    if (!q4g_ach_mode(&L->wq, 2 * qd, d, B, NULL, NULL) || !q4g_ach_mode(&L->wk, kvd, d, B, NULL, NULL) || !q4g_ach_mode(&L->wv, kvd, d, B, NULL, NULL)) return 0;
    const int nbk = (pos0 + B) / q->ratio, ni = q->in * q->ihd;
    if (q->ibudget + q->ratio > 4096 && pos0 + B > 4096) return 0;
    if (!(q4g.isel.p && nbk <= 2048 && (size_t)ni <= q4g.wout && (size_t)(nbk + 1) * q->ihd <= q4g.win * (size_t)vkqd.P)) return 0;
    const int mq = q4g_ach_mode(&q->l[l].iq, ni, d, B, &G->iq, NULL), mk = q4g_ach_mode(&q->l[l].ik, q->ihd, d, B, &G->ik, NULL);
    if (!mq || !mk) return 0;
    /* ik pelo produto em lote escreve em vkqd.y antes de a q do indexador ler bXb: nao da se bXb mora la */
    if (mk == 1 && mq != 1 && q4g.bXb.b == vkqd.y.b) return 0;
    q4a.on = 1; q4a.used = 0;
    return 1;
}
/* produto de uma matriz do q4mv com a entrada do bloco que ficou em bXb [B][d]: saida transposta o [rows][B], como o
   ln_mul + tr_n + subida (mesmos valores quando a matriz ja era do q4mv em lote). Devolve 0 se a entrada desceu (segue
   o caminho de antes) */
static int q4g_ach_mv(const Mat *W, int rows, KvkBuf o, int B, const Q4Gm *alt) {
    if (!q4a.on) return 0;
    Q4Gx e;
    if (q4g_ach_mode(W, rows, q4g.d, B, alt, &e) < 2) die("qwen4exp: cadeia da atencao com matriz fora da placa");
    if (!q4g_mv_n(&e, rows, q4g.bXb, q4g.bxo, rows, B) || !q4g_tr(q4g.bxo, o, rows, B, rows)) die("falha na execucao em Vulkan (q4mv da atencao do lote)");
    q4g.nb_mv++;
    return 1;
}
/* chaves do indexador sem o Xb da CPU: o produto ik le a entrada que ja esta na placa, so a saida [B][ihd] desce, e a CPU
   fecha os blocos como sempre. Devolve 0 se a entrada desceu (ai o q4g_att_full segue pelo q4_att_keys_kv) */
static int q4g_ach_keys(Model *m, int l, int pos0, int B) {
    if (!q4a.on) return 0;
    q4a.used = 1;
    const int d = m->cfg.dim, ih = m->q4->ihd;
    float *IK = q4_scr(14, (size_t)B * ih);
    Q4Gx e;
    const int mode = q4g_ach_mode(&m->q4->l[l].ik, ih, d, B, &q4g.l[l].ik, &e);
    if (mode == 1) {        /* como o qd_mul: entrada transposta ja em vkqd.xin, saida [ihd][B] */
        const double t0 = now_sec();
        if (!vkqd.in_up || !vk_mm_p(&m->q4->l[l].ik, vkqd.xin, vkqd.y, ih, d, B, 0, 1) || !kvk_buf_read(vkqd.y, 0, vkqd.T, (size_t)ih * B * 4))
            die("falha na execucao em Vulkan (chaves do indexador do lote)");
        tr_n(IK, vkqd.T, B, ih);
        vkqd.t_gpu += now_sec() - t0; vkqd.prods++;
    } else if (mode) {      /* q4mv com a entrada [B][d] que o misturador deixou em bXb (2: como o q4g_ln_alt) */
        if (!q4g_mv_n(&e, ih, q4g.bXb, q4g.bxo, ih, B) || !kvk_buf_read(q4g.bxo, 0, IK, (size_t)B * ih * 4))
            die("falha na execucao em Vulkan (chaves do indexador do lote)");
        q4g.nb_mv++;
        q4a.n_cpu += mode == 3;
    } else die("qwen4exp: cadeia da atencao sem o produto ik na placa");
    q4_ik_acc(m, l, IK, pos0, B);
    q4a.n_x++;
    return 1;
}
/* depois da camada de atencao: se a entrada ficou na placa, alguem tem que ter passado pelo q4g_ach_keys */
static void q4g_ach_done(void) {
    if (q4a.on && !q4a.used) die("qwen4exp: a entrada do bloco de atencao ficou na placa e a camada nao rodou nela");
    q4a.on = q4a.used = 0;
}
/* linhas [pos0, pos0 + B) do espelho (bytes como estao na placa: fp16 ou fp32) para o cache KV da CPU */
static void q4g_kv_rows(Model *m, const Layer *L, int pos0, int B, const uint8_t *kb, const uint8_t *vb, float *row) {
    const int kvd = m->cfg.n_kv * m->cfg.hd;
    for (int t = 0; t < B; t++) {
        float *k = row, *v = row + kvd;
        for (int i = 0; i < kvd; i++) {
            const size_t o = (size_t)t * kvd + i;
            if (q4g.kv16) { k[i] = f16_to_f32(((const uint16_t *)kb)[o]); v[i] = f16_to_f32(((const uint16_t *)vb)[o]); }
            else { k[i] = ((const float *)kb)[o]; v[i] = ((const float *)vb)[o]; }
        }
        qn_kv_put(m, L, pos0 + t, k, v);
    }
}
static size_t q4g_ach_kvn(const Model *m, int B) { return (size_t)B * m->cfg.n_kv * m->cfg.hd * (q4g.kv16 ? 2 : 4); }
/* poe na fila a copia das linhas novas da camada l para bK/bV; elas descem na leitura do feed-forward. Devolve 0 se nao
   da (ai o q4g_att_full le na hora, como antes) */
static int q4g_ach_kvq(const Model *m, int l, int pos0, int B) {
    if (!(q4_opt & QO_ACH) || !q4_res_card() || q4a.pend) return 0;
    const int kvd = m->cfg.n_kv * m->cfg.hd;
    const size_t es = q4g.kv16 ? 2 : 4, n = q4g_ach_kvn(m, B);
    const Q4Gl *G = &q4g.l[l];
    if (!q4g.bK.b || !q4g.bV.b || n > q4g.bK.size || n > q4g.bV.size) return 0;
    if (q4a.cap < n) {
        free(q4a.kb); free(q4a.vb); free(q4a.row);
        q4a.cap = n; q4a.kb = xalloc(n, 1); q4a.vb = xalloc(n, 1); q4a.row = xalloc(2 * (size_t)kvd, 4);
    }
    if (!kvk_buf_copy(q4g.bK, 0, G->kc, (size_t)pos0 * kvd * es, n) || !kvk_buf_copy(q4g.bV, 0, G->vc, (size_t)pos0 * kvd * es, n)) return 0;
    q4a.pend = 1; q4a.pl = l; q4a.ppos = pos0; q4a.pB = B;
    return 1;
}
/* leitura do feed-forward (q4g_hcr_n): acrescenta as linhas pendentes a lista do kvk_buf_readv; devolve o novo total */
static int q4g_ach_rd(const Model *m, KvkBuf *rb, void **dst, size_t *nn, int k) {
    if (!q4a.pend) return k;
    const size_t n = q4g_ach_kvn(m, q4a.pB);
    rb[k] = q4g.bK; dst[k] = q4a.kb; nn[k] = n;
    rb[k + 1] = q4g.bV; dst[k + 1] = q4a.vb; nn[k + 1] = n;
    return k + 2;
}
/* depois dessa leitura: as linhas vao para o cache da CPU */
static void q4g_ach_put(Model *m) {
    if (!q4a.pend) return;
    q4a.pend = 0; q4a.n_kv++;
    q4g_kv_rows(m, &m->layers[q4a.pl], q4a.ppos, q4a.pB, q4a.kb, q4a.vb, q4a.row);
}
/* linhas pendentes que nenhuma leitura do feed-forward levou (nao deve acontecer: fim do lote, por seguranca) */
static void q4g_ach_flush(Model *m) {
    if (!q4a.pend) return;
    const size_t n = q4g_ach_kvn(m, q4a.pB);
    if (!kvk_buf_read(q4g.bK, 0, q4a.kb, n) || !kvk_buf_read(q4g.bV, 0, q4a.vb, n)) die("falha na execucao em Vulkan (linhas do cache KV do lote)");
    q4a.n_late++; q4a.n_kv--;
    q4g_ach_put(m);
}
static void q4g_ach_stats(FILE *f) {
    fprintf(f, "lote na placa, cadeia da atencao: %ld camadas-passada sem a entrada descer (so a saida do ik; em %ld o ik saiu da CPU para a placa), %ld com as linhas novas do cache KV na leitura do feed-forward (%ld lidas a parte)\n",
            q4a.n_x, q4a.n_cpu, q4a.n_kv, q4a.n_late);
}
