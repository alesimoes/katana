/* ---------- pecas da passada de K posicoes comuns aos modelos (qwen4exp e qwen35moe; docs/qwen4-generation-speedup-plan.md) ----------
   - apelidos: os buffers por posicao da passada moram na memoria das vagas temporarias do lote (vkbm.tg/td), ociosa na geracao;
   - foto e volta do DeltaNet (VkDn): estado e anel copiados antes da passada; ao desfazer, voltam e o passo das posicoes
     mantidas roda de novo com as entradas guardadas (mesmo shader, mesmas entradas, mesmos bytes);
   - calor dos especialistas: foto antes, e as escolhas das posicoes mantidas reaplicadas;
   - especialistas de K posicoes (spv_moe): o vk_moe_ffn_x de cada posicao, em ordem (roteamento, calor, vagas, tabela,
     quentes, soma), com o adiamento dos frios: o misturador seguinte de todas as posicoes entra na fila antes dos frios. */
#define SPV_KMAX 8
typedef struct { KvkBuf mem; size_t off; } SpvAr;
static size_t spv_r256(size_t n) { return (n + 255) & ~(size_t)255; }
static int spv_take(SpvAr *a, SpvAr *b, size_t n, SpvAr **ar, size_t *off) {
    n = spv_r256(n);
    SpvAr *r = a->off + n <= (a->mem.size & ~(size_t)255) ? a : b->off + n <= (b->mem.size & ~(size_t)255) ? b : NULL;
    if (!r) return 0;
    *ar = r; *off = r->off; r->off += n;
    return 1;
}
static KvkBuf spv_one(SpvAr *a, SpvAr *b, size_t n, int *fail) {
    KvkBuf z = { 0 };
    SpvAr *ar; size_t off;
    if (*fail || !spv_take(a, b, n, &ar, &off)) { *fail = 1; return z; }
    KvkBuf r = kvk_buf_alias(ar->mem, off, n);
    if (!r.b) *fail = 1;
    return r;
}
/* campo largo: base com kmax vagas de passo st e um apelido por vaga */
static KvkBuf spv_wide(SpvAr *a, SpvAr *b, size_t st, int kmax, KvkBuf *al, int *fail) {
    KvkBuf z = { 0 };
    SpvAr *ar; size_t off;
    if (*fail || !spv_take(a, b, st * kmax, &ar, &off)) { *fail = 1; return z; }
    KvkBuf r = kvk_buf_alias(ar->mem, off, st * kmax);
    for (int k = 0; k < kmax && r.b; k++) { al[k] = kvk_buf_alias(ar->mem, off + st * k, st); if (!al[k].b) *fail = 1; }
    if (!r.b) *fail = 1;
    return r;
}

/* ---- DeltaNet ---- */
static int spv_dn_snap(const Model *m, const VkDn *dn, const KvkBuf *sst, const KvkBuf *sring) {
    int ok = 1;
    for (int li = 0; li < m->n_lin && ok; li++)
        ok = kvk_buf_copy(sst[li], 0, dn->st[li], 0, dn->st[li].size) && kvk_buf_copy(sring[li], 0, dn->ring[li], 0, dn->ring[li].size);
    return ok;
}
/* volta da foto e passo das n primeiras posicoes; entradas qkv/z/ab da camada li na posicao k em in[0..2][li][k] */
static int spv_dn_back(const Model *m, const VkDn *dn, const KvkBuf *sst, const KvkBuf *sring, int n, KvkBuf (*const *in)[SPV_KMAX], const KvkBuf *o, const KvkBuf *meta) {
    const struct { int pos, kmap; float e1, e2; } stp = { 0, dn->kmap, m->cfg.eps, m->cfg.eps };
    int ok = 1;
    for (int li = 0; li < m->n_lin && ok; li++) {
        ok = kvk_buf_copy(dn->st[li], 0, sst[li], 0, dn->st[li].size) && kvk_buf_copy(dn->ring[li], 0, sring[li], 0, dn->ring[li].size);
        for (int k = 0; k < n && ok; k++) {
            const KvkBuf sb[9] = { in[0][li][k], in[1][li][k], in[2][li][k], dn->cw[li], dn->pr[li], dn->ring[li], dn->st[li], o[k], meta[k] };
            ok = kvk_dispatch(dn->step, sb, 9, &stp, sizeof stp, (uint32_t)dn->NV, 1, 1);
        }
    }
    return ok;
}

/* ---- calor dos especialistas ---- */
static struct { float *heat0; int *sel; } spvh;
static void spv_heat_snap(const Model *m) {
    const Config *c = &m->cfg;
    if (!spvh.heat0) { spvh.heat0 = xalloc((size_t)c->n_layers * c->n_expert, 4); spvh.sel = xalloc((size_t)SPV_KMAX * c->n_layers * c->n_used, sizeof(int)); }
    memcpy(spvh.heat0, gx.heat, (size_t)c->n_layers * c->n_expert * sizeof(float));
}
static void spv_heat_back(const Model *m, int n) {
    const Config *c = &m->cfg;
    const int E = c->n_expert, NU = c->n_used;
    memcpy(gx.heat, spvh.heat0, (size_t)c->n_layers * E * sizeof(float));
    for (int k = 0; k < n; k++)
        for (int l = 0; l < c->n_layers; l++) {
            float *h = gx.heat + (size_t)l * E;
            const int *s = spvh.sel + ((size_t)k * c->n_layers + l) * NU;
            for (int e = 0; e < E; e++) h[e] *= gx.decay;
            for (int j = 0; j < NU; j++) h[s[j]] += 1.0f;
        }
}

/* ---- especialistas de K posicoes ---- */
typedef struct {
    int K;
    KvkBuf in[SPV_KMAX], out[SPV_KMAX], hb[SPV_KMAX], bt[SPV_KMAX], meta[SPV_KMAX], hs[SPV_KMAX];
    float *xb[SPV_KMAX];                    /* entrada de cada posicao na CPU; logits do roteador logo depois (lgx) */
    int lgx;                                /* 1: logits do roteador em xb + d */
    int acc;                                /* 1: soma em out (qwen35moe); 0: grava (qwen4exp) */
    int defer;                              /* adiamento permitido nesta camada */
    int (*emit)(Model *m, int l, void *cx); /* misturador seguinte de todas as posicoes (com adiamento ou sem) */
    int (*post)(Model *m, int l, void *cx); /* depois das somas sem adiamento, antes do emit (qwen4exp: escrita nos ramos) */
    void *cx;
    int fin;                                /* 1: frios adiados pelo q4fin (fon/fwoff/fk); 0: soma em out depois do misturador */
    int fon[SPV_KMAX], fwoff[SPV_KMAX], fk[SPV_KMAX];
} SpvMoe;
static int spv_moe(Model *m, const Layer *L, int l, SpvMoe *a) {
    const Config *c = &m->cfg;
    const int d = c->dim, H = c->hidden, NU = c->n_used, E = c->n_expert, K = a->K;
    static const int zero[16];
    int cpu_e[SPV_KMAX][16], cpu_j[SPV_KMAX][16], n_cpu[SPV_KMAX], nh_[SPV_KMAX], c0_[SPV_KMAX], mo_[SPV_KMAX], Kh_[SPV_KMAX], dfr[SPV_KMAX];
    float *heat = gx.heat + (size_t)l * E;
    int *own = gx.owner + (size_t)l * gx.S;
    uint64_t *stp = gx.stamp + (size_t)l * gx.S;
    int ok = 1;
    if (gx.loader && !spec_freeze()) loader_install(m);
    if (vk_defer_mass < 0.0f) { const char *s = getenv("KATANA_MOE_DEFER_MASS"); vk_defer_mass = s ? (float)atof(s) : 1.0f; }
    const int sh = vkm.sh && L->sg.gbuf, Kt = NU + sh;
    for (int k = 0; k < K && ok; k++) {
        int hit_j[16], hit_v[16], nh = 0, nc = 0;
        uint32_t meta[8 * (16 + 1)];
        const uint64_t tick = ++gx.clock;
        memcpy(gx.xn, a->xb[k], (size_t)d * sizeof(float));
        memcpy(m->xb, gx.xn, (size_t)d * sizeof(float));
        moe_lg_ext = a->lgx ? a->xb[k] + d : NULL;
        moe_route(m, L, l);
        moe_lg_ext = NULL;
        memcpy(spvh.sel + ((size_t)k * c->n_layers + l) * NU, moe.sel, NU * sizeof(int));
        for (int e = 0; e < E; e++) heat[e] *= gx.decay;
        for (int j = 0; j < NU; j++) heat[moe.sel[j]] += 1.0f;
        for (int j = 0; j < NU; j++) {
            const int e = moe.sel[j];
            int v = gx.slot[(size_t)l * E + e].slot;
            if (v >= 0) gx.hits++;
            else {
                gx.miss++;
                int cand = -1;
                for (int i = 0; i < gx.S; i++) {
                    if (own[i] < 0) { cand = i; break; }
                    if (stp[i] == tick) continue;
                    if (cand < 0 || heat[own[i]] < heat[own[cand]]) cand = i;
                }
                if (gx.loader && cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + gx.swap_margin)) loader_request(l, e, E);
            }
            if (v >= 0) { stp[v] = tick; hit_j[nh] = j; hit_v[nh++] = v; }
            else { cpu_e[k][nc] = e; cpu_j[k][nc++] = j; }
        }
        if (vk_sp_on) vk_sp_count(m, l, cpu_e[k], nc, nh);
        const uint32_t kg = gpu_kind(&L->eg[0]), kd = gpu_kind(&L->ed[0]);
        if (!a->acc) ok = vk_zero(a->out[k], d);
        const int mo = 6 * nh;
        for (int i = 0; i < nh; i++) {
            uint32_t *t = meta + 6 * i;
            t[0] = (uint32_t)((size_t)hit_v[i] * (gx.bg[l] / 4)); t[1] = 0; t[2] = (uint32_t)i;
            t[3] = (uint32_t)((size_t)hit_v[i] * (gx.bd[l] / 4)); t[4] = (uint32_t)i; t[5] = (uint32_t)i;
        }
        int n_early = nc;
        float wsum = 0.0f, wdef = 0.0f;
        if (nc > 0 && a->defer) {
            for (int j = 0; j < NU; j++) wsum += moe.w[j];
            for (int i = 1; i < nc; i++)
                for (int q = i; q > 0 && moe.w[cpu_j[k][q]] > moe.w[cpu_j[k][q - 1]]; q--) {
                    int t = cpu_j[k][q]; cpu_j[k][q] = cpu_j[k][q - 1]; cpu_j[k][q - 1] = t;
                    t = cpu_e[k][q]; cpu_e[k][q] = cpu_e[k][q - 1]; cpu_e[k][q - 1] = t;
                }
            while (n_early > 0 && wdef + moe.w[cpu_j[k][n_early - 1]] <= vk_defer_mass * wsum * 1.0001f) wdef += moe.w[cpu_j[k][--n_early]];
        }
        const int defer = nc > n_early, Kh = nh + (defer ? n_early : 0) + sh;
        float sw = 1.0f;
        if (sh) {
            const int Hs = c->n_shared * H;
            sw = shexp_gate_w(m, L);
            ok = ok && vk_gmv_ex(&L->sg, a->in[k], a->hs[k], vkg.dummy, Hs, d, 0, 1);
            ok = ok && vk_gmv_raw(gpu_kind(&L->sd), *(const KvkBuf *)L->sd.gbuf, a->hs[k], a->bt[k], vkg.dummy, d, Hs, 0, 0, L->sd.gs, L->sd.go, 0, NU * d);
        }
        if (defer) {
            uint32_t *t1 = meta + mo, *t2 = meta + mo + 2 * Kh;
            const int nd = nc - n_early;
            for (int i = 0; i < nh; i++) { memcpy(&t1[i], &moe.w[hit_j[i]], 4); t1[Kh + i] = (uint32_t)i; }
            for (int i = 0; i < n_early; i++) { memcpy(&t1[nh + i], &moe.w[cpu_j[k][i]], 4); t1[Kh + nh + i] = (uint32_t)(nh + i); }
            if (sh) { memcpy(&t1[nh + n_early], &sw, 4); t1[Kh + nh + n_early] = (uint32_t)NU; }
            for (int i = 0; i < nd; i++) { memcpy(&t2[i], &moe.w[cpu_j[k][n_early + i]], 4); t2[nd + i] = (uint32_t)(nh + n_early + i); }
        } else {
            for (int j = 0; j < NU; j++) memcpy(&meta[mo + j], &moe.w[j], 4);
            if (sh) memcpy(&meta[mo + NU], &sw, 4);
            for (int i = 0; i < nh; i++) meta[mo + Kt + hit_j[i]] = (uint32_t)i;
            for (int i = 0; i < nc; i++) meta[mo + Kt + cpu_j[k][i]] = (uint32_t)(nh + i);
            if (sh) meta[mo + Kt + NU] = (uint32_t)NU;
        }
        ok = ok && kvk_buf_write_q(a->meta[k], 0, meta, (size_t)(mo + 2 * Kt) * 4);
        if (nh > 0) {
            ok = ok && vk_gmv_multi(kg, vk_sg[l], a->in[k], a->hb[k], a->meta[k], H, d, 1, nh, 0, H, 0);
            ok = ok && vk_gmv_multi(kd, vk_sd[l], a->hb[k], a->bt[k], a->meta[k], d, H, 0, nh, H, d, 3);
        }
        const int c0 = defer ? n_early : 0;
        if ((defer && n_early > 0) || (!defer && nc > 0)) {     /* frios antes da soma: os grandes (adiamento) ou todos */
            const int n = defer ? n_early : nc;
            ok = ok && kvk_flush();
            moe_cpu_multi(m, L, cpu_e[k], zero, n, 1, a->xb[k], gx.cpu_out);
            ok = ok && kvk_buf_write_q(a->bt[k], (size_t)nh * d * 4, gx.cpu_out, (size_t)n * d * 4);
            gx.cpu_runs += n;
        }
        {   const KvkBuf sb[3] = { a->out[k], a->bt[k], a->meta[k] };
            const int pc[4] = { mo, defer ? Kh : Kt, d, 1 };
            if (!defer || Kh > 0) ok = ok && kvk_dispatch(vkm.sum, sb, 3, pc, sizeof pc, (uint32_t)((d + 127) / 128), 1, 1); }
        n_cpu[k] = nc; nh_[k] = nh; c0_[k] = c0; mo_[k] = mo; Kh_[k] = Kh; dfr[k] = defer;
    }
    if (ok && a->post) ok = a->post(m, l, a->cx);
    if (ok && a->emit) ok = a->emit(m, l + 1, a->cx);
    int any = 0;
    for (int k = 0; k < K; k++) any |= dfr[k] && n_cpu[k] > c0_[k];
    if (ok && any) ok = kvk_flush();
    for (int k = 0; k < K && ok; k++) {
        a->fon[k] = 0;
        if (!dfr[k] || n_cpu[k] <= c0_[k]) continue;
        const int c0 = c0_[k], n = n_cpu[k] - c0;
        moe_cpu_multi(m, L, cpu_e[k] + c0, zero, n, 1, a->xb[k], gx.cpu_out + (size_t)c0 * d);
        ok = kvk_buf_write_q(a->bt[k], (size_t)(nh_[k] + c0) * d * 4, gx.cpu_out + (size_t)c0 * d, (size_t)n * d * 4);
        gx.cpu_runs += n;
        if (a->fin) { a->fon[k] = 1; a->fwoff[k] = mo_[k] + 2 * Kh_[k]; a->fk[k] = n; continue; }
        const KvkBuf sb[3] = { a->out[k], a->bt[k], a->meta[k] };
        const int pc[4] = { mo_[k] + 2 * Kh_[k], n, d, 1 };
        ok = ok && kvk_dispatch(vkm.sum, sb, 3, pc, sizeof pc, (uint32_t)((d + 127) / 128), 1, 1);
    }
    return ok;
}
