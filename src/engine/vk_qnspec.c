/* ---------- qwen35moe (Qwen3.6) em Vulkan: passada de K posicoes (geracao especulativa) ----------
   O que vk_qn_forward_1 faz para um token, para K posicoes camada a camada: misturador (vkq_mix_1) e norma do feed-forward por
   posicao, uma leitura para as K, especialistas pelo spv_moe (vk_spec.c, o mesmo do qwen4exp: roteamento, calor, vagas e
   adiamento por posicao), cabeca por posicao. Buffers por posicao: apelidos nas vagas temporarias, trocados nos campos do
   vkg/vkq/vkm enquanto a passada roda. Desfazer: foto do DeltaNet, do calor e dos carimbos das vagas (vk_spec.c); o cache KV nao precisa (as linhas
   alem da posicao valida sao regravadas antes de lidas). */
enum { NF_X, NF_XN, NF_META, NF_QG, NF_K, NF_V, NF_DO, NF_HB, NF_BT, NF_VMETA, NF_HS, NF_LG, NF_N };
static struct {
    int ok, tried, kmax, nl; VkBuffer tgb, tdb;
    unsigned long long gen;                 /* kvk_mem_gen() no fim da montagem: memoria solta depois disso refaz os apelidos */
    KvkBuf al[NF_N][SPV_KMAX], base[NF_N], orig[NF_N];
    KvkBuf *dbase[3], (*dal[3])[SPV_KMAX], odn[4];
    KvkBuf *sst, *sring;
    float *xb[SPV_KMAX], *lg;
    int K, pos, toks[SPV_KMAX];
    Model *m;
    KvkBuf own; size_t own_sz;              /* foto do DeltaNet fora das vagas temporarias, quando elas nao comportam */
} qns;
/* o dispositivo Vulkan foi destruido (gpu_suspend): apelidos, buffer proprio e pipelines xK sumiram com ele */
static void spec_gpu_forget(void) {
    specd.pend = 0;
    qns.ok = qns.tried = qns.kmax = 0; qns.tgb = 0; qns.tdb = 0;
    memset(qns.al, 0, sizeof qns.al); memset(qns.base, 0, sizeof qns.base); memset(&qns.own, 0, sizeof qns.own); qns.own_sz = 0;
    for (int li = 0; li < qns.nl; li++) {
        memset(&qns.sst[li], 0, sizeof(KvkBuf)); memset(&qns.sring[li], 0, sizeof(KvkBuf));
        for (int d = 0; d < 3; d++) { memset(&qns.dbase[d][li], 0, sizeof(KvkBuf)); memset(qns.dal[d][li], 0, sizeof qns.dal[d][li]); }
    }
    spvh.open = 0;
    memset(vk_pipex, 0, sizeof vk_pipex);
}
static KvkBuf *qns_field(int f) {
    switch (f) {
    case NF_X: return &vkg.x; case NF_XN: return &vkg.xn; case NF_META: return &vkg.meta; case NF_QG: return &vkq.qg; case NF_K: return &vkg.k;
    case NF_V: return &vkg.v; case NF_DO: return &vkq.dn.o; case NF_HB: return &vkm.hb; case NF_BT: return &vkm.bt; case NF_VMETA: return &vkm.meta;
    case NF_HS: return &vkm.hs; default: return &vkg.lg;
    }
}
static void qns_use(int k, int li) {
    for (int f = 0; f < NF_N; f++) if (qns.al[f][k].b) *qns_field(f) = qns.al[f][k];
    vkq.dn.meta = vkg.meta;
    if (li >= 0) { vkq.dn.qkv = qns.dal[0][li][k]; vkq.dn.z = qns.dal[1][li][k]; vkq.dn.ab = qns.dal[2][li][k]; }
}
static void qns_enter(void) {
    for (int f = 0; f < NF_N; f++) qns.orig[f] = *qns_field(f);
    qns.odn[0] = vkq.dn.qkv; qns.odn[1] = vkq.dn.z; qns.odn[2] = vkq.dn.ab; qns.odn[3] = vkq.dn.meta;
}
static void qns_leave(void) {
    for (int f = 0; f < NF_N; f++) *qns_field(f) = qns.orig[f];
    vkq.dn.qkv = qns.odn[0]; vkq.dn.z = qns.odn[1]; vkq.dn.ab = qns.odn[2]; vkq.dn.meta = qns.odn[3];
}
/* destroi os apelidos (de uma montagem anterior ou de uma tentativa sem lugar); a memoria de base nao e deles */
static void qns_free(void) {
    for (int f = 0; f < NF_N; f++) { kvk_buf_destroy(&qns.base[f]); for (int k = 0; k < SPV_KMAX; k++) kvk_buf_destroy(&qns.al[f][k]); }
    for (int li = 0; li < qns.nl; li++) {
        kvk_buf_destroy(&qns.sst[li]); kvk_buf_destroy(&qns.sring[li]);
        for (int d = 0; d < 3; d++) { kvk_buf_destroy(&qns.dbase[d][li]); for (int k = 0; k < SPV_KMAX; k++) kvk_buf_destroy(&qns.dal[d][li][k]); }
    }
    qns.ok = 0;
}
static void qns_drop_own(void) {
    if (!qns.own.b) return;
    kvk_buf_destroy(&qns.own); gpu.used -= qns.own_sz; qns.own_sz = 0;
}
static int qns_layout(int kmax) {
    const int nl = qns.nl;
    const size_t dsz[3] = { vkq.dn.qkv.size, vkq.dn.z.size, vkq.dn.ab.size };
    SpvAr A = { qns.own.b ? qns.own : vkbm.tg, 0 }, B = { vkbm.td, 0 };
    int fail = 0;
    for (int li = 0; li < nl; li++) { qns.sst[li] = spv_one(&A, &B, vkq.dn.st[li].size, &fail); qns.sring[li] = spv_one(&A, &B, vkq.dn.ring[li].size, &fail); }
    for (int f = 0; f < NF_N; f++) { const KvkBuf o = *qns_field(f); if (o.b) qns.base[f] = spv_wide(&B, &A, spv_r256(o.size), kmax, qns.al[f], &fail); }
    for (int d = 0; d < 3; d++) for (int li = 0; li < nl; li++) qns.dbase[d][li] = spv_wide(&B, &A, spv_r256(dsz[d]), kmax, qns.dal[d][li], &fail);
    if (fail) { qns_free(); return 0; }
    qns.ok = 1; qns.kmax = kmax;
    fprintf(stderr, "[especulacao: passada de ate %d posicoes, buffers %s (%.1f + %.1f MB de %.1f + %.1f)]\n", kmax,
            qns.own.b ? "num buffer proprio e nas vagas temporarias" : "dentro das vagas temporarias",
            A.off / 1048576.0, B.off / 1048576.0, A.mem.size / 1048576.0, vkbm.td.size / 1048576.0);
    return 1;
}
static int qns_build(Model *m) {
    const Config *c = &m->cfg;
    /* os apelidos valem enquanto as vagas temporarias forem as mesmas: mesmos handles e nenhuma memoria de buffer solta
       desde a montagem (um driver pode dar o mesmo handle a um buffer novo; o contador do kvk nao se repete) */
    if (qns.tried && qns.gen == kvk_mem_gen() && qns.tgb == vkbm.tg.b && qns.tdb == vkbm.td.b) return qns.ok;
    if (qns.tried) qns_free();
    qns.tried = 1; qns.ok = 0; qns.tgb = vkbm.tg.b; qns.tdb = vkbm.td.b;
    if (!vkbm.tg.b || !vkbm.td.b || !vkbm.tg.m || !vkbm.td.m) {
        qns_drop_own(); qns.gen = kvk_mem_gen();
        fprintf(stderr, "[especulacao: sem vagas temporarias para a passada; desligada]\n");
        return 0;
    }
    const int nl = m->n_lin;
    if (!qns.sst) {
        qns.sst = xalloc(nl + 1, sizeof(KvkBuf)); qns.sring = xalloc(nl + 1, sizeof(KvkBuf));
        for (int d = 0; d < 3; d++) { qns.dbase[d] = xalloc(nl + 1, sizeof(KvkBuf)); qns.dal[d] = xalloc(nl + 1, sizeof *qns.dal[d]); }
        qns.nl = nl;
    }
    for (int kmax = SPV_KMAX; kmax >= 2 && !qns.ok; kmax /= 2) qns_layout(kmax);
    /* as vagas temporarias do qwen35moe podem ser poucas (16 com contexto 4096): sem lugar nelas, um buffer proprio para a foto */
    if (!qns.ok && !qns.own.b) {
        size_t need = (size_t)24 << 20;
        for (int li = 0; li < nl; li++) need += spv_r256(vkq.dn.st[li].size) + spv_r256(vkq.dn.ring[li].size);
        qns.own = kvk_buf_create(need, KVK_USAGE_RW);
        if (qns.own.b) {
            qns.own_sz = need; gpu.used += need;
            fprintf(stderr, "[especulacao: foto do DeltaNet num buffer proprio de %.0f MB]\n", need / 1048576.0);
            for (int kmax = SPV_KMAX; kmax >= 2 && !qns.ok; kmax /= 2) qns_layout(kmax);
        }
    }
    if (!qns.ok) qns_drop_own();       /* especulacao desligada nao fica com VRAM */
    qns.gen = kvk_mem_gen();
    if (!qns.ok) { fprintf(stderr, "[especulacao: as vagas temporarias nao comportam a passada; desligada]\n"); return 0; }
    for (int k = 0; k < SPV_KMAX; k++) if (!qns.xb[k]) qns.xb[k] = xalloc((size_t)c->dim + c->n_expert, 4);
    if (!qns.lg) qns.lg = xalloc((size_t)SPV_KMAX * c->vocab, 4);
    return 1;
}
static int qns_can(Model *m, int pos, int K) {
    const Config *c = &m->cfg;
    if (!vkq.on || vkq.cpuatt || vkq.defer_at || vis_rp || vk_dstats || !gx.on || pos + K > c->ctx) return 0;
    if (vkg.nl != c->n_layers || !qns_build(m)) return 0;
    while (K > qns.kmax) K--;
    return K >= 2 ? K : 0;
}
static int qns_emit(Model *m, int l, void *cx) {
    const int K = *(const int *)cx;
    if (l >= m->cfg.n_layers) return 1;
    const int li = m->layers[l].lin ? m->layers[l].lin_i : -1;
    int ok = 1;
    for (int k = 0; k < K && ok; k++) { qns_use(k, li); ok = vkq_mix_1(m, l); }
    return ok;
}
static void qns_pass(Model *m, const int *toks, int K, int pos) {
    const Config *c = &m->cfg;
    const int d = c->dim, V = c->vocab;
    const struct { int n; float eps; int B; } rp = { d, c->eps, 1 };
    qns.m = m;
    int ok = spv_dn_snap(m, &vkq.dn, qns.sst, qns.sring);
    spv_heat_snap(m);
    qns_enter();
    for (int k = 0; k < K && ok; k++) {
        embed_row(m, m->x, toks[k]);
        const int meta[4] = { pos + k, 0, 0, 0 };
        ok = kvk_buf_write_q(qns.al[NF_X][k], 0, m->x, (size_t)d * 4) && kvk_buf_write_q(qns.al[NF_META][k], 0, meta, sizeof meta);
    }
    gprof.tok += K;
    int Kc = K;
    ok = ok && qns_emit(m, 0, &Kc);
    for (int l = 0; l < c->n_layers && ok; l++) {
        const Layer *L = &m->layers[l];
        for (int k = 0; k < K && ok; k++) {
            const KvkBuf rb2[3] = { qns.al[NF_X][k], vkg.fn[l], qns.al[NF_XN][k] };
            ok = kvk_dispatch(vkg.rms, rb2, 3, &rp, sizeof rp, 1, 1, 1);
            if (vkq.rt1) {
                const KvkBuf rr[3] = { vkm.rw[l], qns.al[NF_XN][k], qns.al[NF_XN][k] };
                const int pr[2] = { d, d };
                ok = ok && kvk_dispatch(vkm.rpipe, rr, 3, pr, sizeof pr, (uint32_t)(c->n_expert / 32), 1, 1);
            }
        }
        void *rd[SPV_KMAX]; size_t rn[SPV_KMAX];
        for (int k = 0; k < K; k++) { rd[k] = qns.xb[k]; rn[k] = (size_t)(d + (vkq.rt1 ? c->n_expert : 0)) * 4; }
        ok = ok && kvk_buf_readv(qns.al[NF_XN], rd, rn, K);
        if (!ok) break;
        if (layer_tap) for (int k = 0; k < K; k++) layer_tap(l, pos + k, qns.xb[k]);
        static SpvMoe a;
        a.K = K; a.lgx = vkq.rt1; a.acc = 1; a.defer = vkq.defer && l + 1 < c->n_layers; a.emit = qns_emit; a.post = NULL; a.cx = &Kc; a.fin = 0;
        for (int k = 0; k < K; k++) {
            a.in[k] = qns.al[NF_XN][k]; a.out[k] = qns.al[NF_X][k]; a.hb[k] = qns.al[NF_HB][k]; a.bt[k] = qns.al[NF_BT][k];
            a.meta[k] = qns.al[NF_VMETA][k]; a.hs[k] = qns.al[NF_HS][k].b ? qns.al[NF_HS][k] : vkg.dummy; a.xb[k] = qns.xb[k];
        }
        ok = spv_moe(m, L, l, &a);
    }
    for (int k = 0; k < K && ok; k++) { qns_use(k, -1); ok = vk_emit_head(m); }
    void *rd[SPV_KMAX]; size_t rn[SPV_KMAX];
    for (int k = 0; k < K; k++) { rd[k] = qns.lg + (size_t)k * V; rn[k] = (size_t)V * 4; }
    ok = ok && kvk_buf_readv(qns.al[NF_LG], rd, rn, K);
    qns_leave();
    if (!ok) die("falha na execucao em Vulkan (passada de K posicoes do qwen35moe)");
    qns.K = K; qns.pos = pos;
    memcpy(qns.toks, toks, (size_t)K * sizeof(int));
}
static void qns_keep(Model *m, int n) {
    spv_cache_commit(m, qns.K, n < qns.K ? n : qns.K);      /* calor, carimbos, relogio, contadores e pedidos a carregadora como depois de n tokens sozinhos */
    if (n >= qns.K) return;
    KvkBuf (*const in[3])[SPV_KMAX] = { qns.dal[0], qns.dal[1], qns.dal[2] };
    if (!spv_dn_back(m, &vkq.dn, qns.sst, qns.sring, n, in, qns.al[NF_DO], qns.al[NF_META]) || !kvk_flush()) die("falha ao desfazer a passada (qwen35moe)");
}
static const float *qns_row(int k) { return qns.lg + (size_t)k * qns.m->cfg.vocab; }
static const SpecOps qns_ops = { qns_can, qns_pass, qns_keep, qns_row };
