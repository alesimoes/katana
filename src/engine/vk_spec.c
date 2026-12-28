/* ---------- pecas da passada de K posicoes comuns aos modelos (qwen4exp e qwen35moe; docs/qwen4-generation-speedup-plan.md) ----------
   - apelidos: os buffers por posicao da passada moram na memoria das vagas temporarias do lote (vkbm.tg/td), ociosa na geracao;
   - foto e volta do DeltaNet (VkDn): estado e anel copiados antes da passada; ao desfazer, voltam e o passo das posicoes
     mantidas roda de novo com as entradas guardadas (mesmo shader, mesmas entradas, mesmos bytes);
   - calor e cache dos especialistas: foto antes; ao fechar, o estado de n tokens sozinhos (spv_cache_commit);
   - especialistas de K posicoes (spv_moe): o vk_moe_ffn_x de cada posicao, em ordem (roteamento, calor, vagas, tabela,
     quentes, soma), com o adiamento dos frios: o misturador seguinte de todas as posicoes entra na fila antes dos frios;
     os frios das K posicoes vao numa chamada da CPU por camada, agrupados por especialista. */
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

/* ---- calor e cache dos especialistas ----
   Antes da passada: foto do calor, dos carimbos das vagas, do relogio e dos contadores. A passada anota, por posicao e
   camada, as escolhas, a vaga de cada uma (ou a falta) e os pedidos a carregadora. Ao fechar (spv_cache_commit) o estado
   fica o de n tokens sozinhos: calor refeito com as escolhas das n primeiras, carimbos e relogio na ordem token a token,
   contadores so das posicoes mantidas, e os pedidos a carregadora das posicoes 1..n-1 feitos so entao (os da posicao 0,
   que sempre fica, saem na hora): uma posicao recusada nao deixa carga pedida. */
static struct {
    float *heat0; int *sel;
    uint64_t *stamp0, clock0, hits0, miss0, runs0;
    int *hv;                                /* [posicao][camada][n_used]: vaga (>= 0), frio (-1) ou camada nao visitada (-2) */
    uint8_t *rq;                            /* [posicao][camada][n_used]: pedido a carregadora adiado para o fecho */
    float *xs, *co;                         /* entradas das K posicoes em sequencia e saidas dos frios da CPU (moe_cpu_multi) */
    int open, S;                            /* passada com foto ainda nao fechada; vagas por camada da foto dos carimbos */
} spvh;
static void spv_heat_snap(const Model *m) {
    const Config *c = &m->cfg;
    const size_t nk = (size_t)SPV_KMAX * c->n_layers * c->n_used;
    if (!spvh.heat0) {
        spvh.heat0 = xalloc((size_t)c->n_layers * c->n_expert, 4); spvh.sel = xalloc(nk, sizeof(int));
        spvh.hv = xalloc(nk, sizeof(int)); spvh.rq = xalloc(nk, 1);
        spvh.xs = xalloc((size_t)SPV_KMAX * c->dim, 4); spvh.co = xalloc((size_t)SPV_KMAX * c->n_used * c->dim, 4);
    }
    if (spvh.S < gx.S || !spvh.stamp0) { free(spvh.stamp0); spvh.stamp0 = xalloc((size_t)c->n_layers * gx.S + 1, sizeof(uint64_t)); spvh.S = gx.S; }
    spvh.open = 1;
    memcpy(spvh.heat0, gx.heat, (size_t)c->n_layers * c->n_expert * sizeof(float));
    memcpy(spvh.stamp0, gx.stamp, (size_t)c->n_layers * gx.S * sizeof(uint64_t));
    spvh.clock0 = gx.clock; spvh.hits0 = gx.hits; spvh.miss0 = gx.miss; spvh.runs0 = gx.cpu_runs;
    for (size_t i = 0; i < nk; i++) spvh.hv[i] = -2;
    memset(spvh.rq, 0, nk);
}
static void spv_heat_back(const Model *m, int n) {
    const Config *c = &m->cfg;
    const int E = c->n_expert, NU = c->n_used;
    memcpy(gx.heat, spvh.heat0, (size_t)c->n_layers * E * sizeof(float));
    for (int k = 0; k < n; k++)
        for (int l = 0; l < c->n_layers; l++) {
            float *h = gx.heat + (size_t)l * E;
            const int *s = spvh.sel + ((size_t)k * c->n_layers + l) * NU;
            if (spvh.hv[((size_t)k * c->n_layers + l) * NU] == -2) continue;
            for (int e = 0; e < E; e++) h[e] *= gx.decay;
            for (int j = 0; j < NU; j++) h[s[j]] += 1.0f;
        }
}
/* fecha a passada de K posicoes ficando com as n primeiras: cache dos especialistas como depois de n tokens sozinhos */
static void spv_cache_commit(const Model *m, int K, int n) {
    const Config *c = &m->cfg;
    const int E = c->n_expert, NU = c->n_used, NL = c->n_layers;
    if (!spvh.open) return;
    spvh.open = 0;
    if (n < K) spv_heat_back(m, n);
    memcpy(gx.stamp, spvh.stamp0, (size_t)NL * gx.S * sizeof(uint64_t));
    gx.clock = spvh.clock0; gx.hits = spvh.hits0; gx.miss = spvh.miss0; gx.cpu_runs = spvh.runs0;
    for (int k = 0; k < n; k++)
        for (int l = 0; l < NL; l++) {
            const size_t o = ((size_t)k * NL + l) * NU;
            if (spvh.hv[o] == -2) continue;
            const uint64_t tick = ++gx.clock;
            uint64_t *stp = gx.stamp + (size_t)l * gx.S;
            for (int j = 0; j < NU; j++) {
                const int v = spvh.hv[o + j];
                if (v >= 0) { gx.hits++; if (v < gx.S) stp[v] = tick; }
                else { gx.miss++; gx.cpu_runs++; }
                /* pedido adiado: so se o especialista continua fora das vagas (uma carga instalada no meio da passada ja o trouxe) */
                if (spvh.rq[o + j] && gx.loader && gx.slot[(size_t)l * E + spvh.sel[o + j]].slot < 0) loader_request(l, spvh.sel[o + j], E);
            }
        }
}

/* ---- especialistas de K posicoes ----
   Tres tempos por camada. (1) Por posicao, em ordem: roteamento, calor, vagas, tabela, compartilhado e quentes na fila da
   placa. (2) Os frios que entram antes da soma (sem adiamento: todos; com KATANA_MOE_DEFER_MASS < 1: os de maior peso) de
   todas as posicoes num envio e numa chamada da CPU; somas. (3) Depois do misturador seguinte, os frios adiados de todas
   as posicoes num envio e numa chamada da CPU. Numa chamada so, o moe_cpu_multi agrupa os pares por especialista: cada
   especialista frio distinto tem os pesos lidos uma vez para as posicoes que o escolheram (o custo dos frios deixa de
   crescer com K nas escolhas repetidas) e o pool e acordado uma vez por camada em vez de uma por posicao. A conta de cada
   par e a mesma (mesmas linhas, mesma entrada quantizada); a ordem dos comandos de cada posicao na placa nao muda. */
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
/* frios cpu_e[k][c0[k] .. c1[k]) de todas as posicoes numa chamada; saida de cada posicao na linha (nh + c0) do bt dela */
static int spv_cold(Model *m, const Layer *L, SpvMoe *a, int (*cpu_e)[16], const int *c0, const int *c1, const int *nh) {
    const int d = m->cfg.dim, K = a->K;
    int ex[SPV_KMAX * 16], xi[SPV_KMAX * 16], n = 0, ok = 1;
    for (int k = 0; k < K; k++)
        for (int i = c0[k]; i < c1[k]; i++) { ex[n] = cpu_e[k][i]; xi[n++] = k; }
    if (!n) return 1;
    ok = kvk_flush();
    moe_cpu_multi(m, L, ex, xi, n, K, spvh.xs, spvh.co);
    n = 0;
    for (int k = 0; k < K && ok; k++) {
        const int nk = c1[k] - c0[k];
        if (nk <= 0) continue;
        ok = kvk_buf_write_q(a->bt[k], (size_t)(nh[k] + c0[k]) * d * 4, spvh.co + (size_t)n * d, (size_t)nk * d * 4);
        n += nk;
    }
    return ok;
}
static int spv_moe(Model *m, const Layer *L, int l, SpvMoe *a) {
    const Config *c = &m->cfg;
    const int d = c->dim, H = c->hidden, NU = c->n_used, E = c->n_expert, K = a->K;
    int cpu_e[SPV_KMAX][16], cpu_j[SPV_KMAX][16];
    int n_cpu[SPV_KMAX] = { 0 }, nh_[SPV_KMAX] = { 0 }, c0_[SPV_KMAX] = { 0 }, mo_[SPV_KMAX] = { 0 }, Kh_[SPV_KMAX] = { 0 }, dfr[SPV_KMAX] = { 0 };
    static const int zr[SPV_KMAX];
    float *heat = gx.heat + (size_t)l * E;
    int *own = gx.owner + (size_t)l * gx.S;
    uint64_t *stp = gx.stamp + (size_t)l * gx.S;
    int ok = 1;
    if (gx.loader && !spec_freeze()) loader_install(m);
    if (vk_defer_mass < 0.0f) { const char *s = getenv("KATANA_MOE_DEFER_MASS"); vk_defer_mass = s ? (float)atof(s) : 1.0f; }
    const int sh = vkm.sh && L->sg.gbuf, Kt = NU + sh;
    /* (1) roteamento e quentes, posicao a posicao */
    for (int k = 0; k < K && ok; k++) {
        int hit_j[16], hit_v[16], nh = 0, nc = 0;
        uint32_t meta[8 * (16 + 1)];
        const uint64_t tick = ++gx.clock;
        const size_t ro = ((size_t)k * c->n_layers + l) * NU;
        memcpy(gx.xn, a->xb[k], (size_t)d * sizeof(float));
        memcpy(m->xb, gx.xn, (size_t)d * sizeof(float));
        memcpy(spvh.xs + (size_t)k * d, a->xb[k], (size_t)d * sizeof(float));
        moe_lg_ext = a->lgx ? a->xb[k] + d : NULL;
        moe_route(m, L, l);
        moe_lg_ext = NULL;
        memcpy(spvh.sel + ro, moe.sel, NU * sizeof(int));
        for (int e = 0; e < E; e++) heat[e] *= gx.decay;
        for (int j = 0; j < NU; j++) heat[moe.sel[j]] += 1.0f;
        for (int j = 0; j < NU; j++) {
            const int e = moe.sel[j];
            int v = gx.slot[(size_t)l * E + e].slot;
            spvh.hv[ro + j] = v >= 0 ? v : -1;
            if (v >= 0) gx.hits++;
            else {
                gx.miss++;
                int cand = -1;
                for (int i = 0; i < gx.S; i++) {
                    if (own[i] < 0) { cand = i; break; }
                    if (stp[i] == tick) continue;
                    if (cand < 0 || heat[own[i]] < heat[own[cand]]) cand = i;
                }
                if (gx.loader && cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + gx.swap_margin)) {
                    if (k == 0) loader_request(l, e, E);        /* a posicao 0 sempre fica */
                    else spvh.rq[ro + j] = 1;                   /* as apostadas so pedem a carga se forem mantidas */
                }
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
        n_cpu[k] = nc; nh_[k] = nh; c0_[k] = defer ? n_early : nc; mo_[k] = mo; Kh_[k] = Kh; dfr[k] = defer;
    }
    /* (2) frios antes da soma (os grandes do adiamento, ou todos), de todas as posicoes de uma vez; somas */
    ok = ok && spv_cold(m, L, a, cpu_e, zr, c0_, nh_);
    for (int k = 0; k < K && ok; k++) {
        const KvkBuf sb[3] = { a->out[k], a->bt[k], a->meta[k] };
        const int pc[4] = { mo_[k], dfr[k] ? Kh_[k] : Kt, d, 1 };
        if (!dfr[k] || Kh_[k] > 0) ok = kvk_dispatch(vkm.sum, sb, 3, pc, sizeof pc, (uint32_t)((d + 127) / 128), 1, 1);
    }
    if (ok && a->post) ok = a->post(m, l, a->cx);
    if (ok && a->emit) ok = a->emit(m, l + 1, a->cx);
    /* (3) frios adiados de todas as posicoes, com a placa no misturador seguinte */
    ok = ok && spv_cold(m, L, a, cpu_e, c0_, n_cpu, nh_);
    for (int k = 0; k < K && ok; k++) {
        a->fon[k] = 0;
        const int n = n_cpu[k] - c0_[k];
        if (n <= 0) continue;
        if (a->fin) { a->fon[k] = 1; a->fwoff[k] = mo_[k] + 2 * Kh_[k]; a->fk[k] = n; continue; }
        const KvkBuf sb[3] = { a->out[k], a->bt[k], a->meta[k] };
        const int pc[4] = { mo_[k] + 2 * Kh_[k], n, d, 1 };
        ok = kvk_dispatch(vkm.sum, sb, 3, pc, sizeof pc, (uint32_t)((d + 127) / 128), 1, 1);
    }
    return ok;
}
