/* ---- grafo de treino do qwen4exp (Qwen4) ----
   Mesma conta do motor (engine/qwen4exp.c), para a sequencia inteira. O residual tem R ramos: o estado de um token e
   X [R][d]. Cada bloco (DeltaNet ou atencao; MoE) le uma mistura dos ramos e escreve em todos com um peso por ramo:
     N = norma por ramo(X); dn = silu(down N / R); U = up dn; entrada = media dos ramos de N * sigmoide(U)
     X_r += w_r * saida, w = 2 sigmoide(inject N / R)
   A saida do modelo e mais uma mistura (output_hc), sem norma final. Numa camada os n-gramas (ple) entram antes do bloco.
   DeltaNet e MoE sao os do treinador (t_dn_*, t_moe_*); a atencao densa tambem (t_att_*), enquanto o indexador ve tudo.
   Nao treinam: a tabela de n-gramas (enorme, no arquivo) e o indexador (a escolha dos blocos e um degrau, sem derivada).
   N, dn e U sao refeitos na volta em vez de guardados: a memoria por camada fica em dois estados (R d) por token. */
static const Q4 *t_q4;          /* formas do modelo do tt_build (tact_alloc so recebe a Config) */

/* tabela dos tensores treinaveis; nos pares fundidos cada metade tem o nome separado (o merge sabe achar as linhas) */
static void tt_q4(Model *m, TTab *t) {
    const Config *c = &m->cfg;
    Q4 *q = m->q4;
    const int d = c->dim, D = q->R * d, E = c->n_expert, H = c->hidden, qd = c->n_heads * c->hd, kvd = c->n_kv * c->hd, rk = q->rank;
    char nm[96];
    t_q4 = q;
    t->moe = 1;
    t->onorm = t->n; tt_add(t, "output_hc_norm.weight", NULL, NULL, q->out.norm, &q->out.norm, 1, D);
    t->ohd = t->n; tt_add(t, "output_hc_down.weight", &q->out.down, &q->out.down, NULL, NULL, rk, D);
    t->ohu = t->n; tt_add(t, "output_hc_up.weight", &q->out.up, &q->out.up, NULL, NULL, D, rk);
    t->ixp = xalloc((size_t)2 * c->n_layers, sizeof(TPar));
    for (int l = 0; l < c->n_layers; l++) {
        Layer *L = &m->layers[l];
        Q4L *Q = &q->l[l];
#define Q_M(idx, suf, mat, r, cc) snprintf(nm, sizeof nm, "blk.%d." suf, l); t->idx[l] = t->n; tt_add(t, nm, &(mat), &(mat), NULL, NULL, r, cc)
#define Q_V(idx, suf, vec, nn) snprintf(nm, sizeof nm, "blk.%d." suf, l); t->idx[l] = t->n; tt_add(t, nm, NULL, NULL, vec, &(vec), 1, nn)
        Q_V(ahn, "hc_attn_norm.weight", Q->att.norm, D);
        Q_M(ahd, "hc_attn_down.weight", Q->att.down, rk, D);
        Q_M(ahu, "hc_attn_up.weight", Q->att.up, D, rk);
        Q_M(ahi, "hc_attn_inject.weight", Q->att.inj, q->R, D);
        Q_V(fhn, "hc_ffn_norm.weight", Q->ffn.norm, D);
        Q_M(fhd, "hc_ffn_down.weight", Q->ffn.down, rk, D);
        Q_M(fhu, "hc_ffn_up.weight", Q->ffn.up, D, rk);
        Q_M(fhi, "hc_ffn_inject.weight", Q->ffn.inj, q->R, D);
        if (L->lin) {
            const int C = (int)dn_channels(c), nv = c->ssm_rank;
            Q_M(dqkv, "attn_qkv.weight", L->wqkv, C, d);
            Q_M(dz, "attn_gate.weight", L->wz, c->ssm_inner, d);
            Q_M(dal, "ssm_alpha.weight", L->walpha, nv, d);
            Q_M(dbe, "ssm_beta.weight", L->wbeta, nv, d);
            Q_V(dcv, "ssm_conv1d.weight", L->conv_w, C * c->ssm_conv);
            Q_V(dsa, "ssm_a", L->ssm_a, nv);
            Q_V(ddt, "ssm_dt.bias", L->dt_bias, nv);
            Q_V(dsn, "ssm_norm.weight", L->ssm_norm, c->ssm_inner / nv);
            Q_M(dout, "ssm_out.weight", L->wssm_out, d, c->ssm_inner);
        } else {
            Q_M(q, "attn_q.weight", L->wq, 2 * qd, d);
            Q_M(k, "attn_k.weight", L->wk, kvd, d);
            Q_M(v, "attn_v.weight", L->wv, kvd, d);
            Q_M(o, "attn_output.weight", L->wo, d, qd);
            Q_V(qn, "attn_q_norm.weight", L->q_norm, c->hd);
            Q_V(kn, "attn_k_norm.weight", L->k_norm, c->hd);
            TPar *ix = &t->ixp[2 * l];              /* indexador: congelado, fora da tabela */
            snprintf(ix[0].name, sizeof ix[0].name, "blk.%d.indexer.q_proj.weight", l); ix[0].mat = &Q->iq; ix[0].rows = (size_t)q->in * q->ihd; ix[0].cols = d;
            snprintf(ix[1].name, sizeof ix[1].name, "blk.%d.indexer.k_proj.weight", l); ix[1].mat = &Q->ik; ix[1].rows = q->ihd; ix[1].cols = d;
        }
        Q_M(rt, "ffn_gate_inp.weight", L->router, E, d);
        t->ex0[l] = t->n;
        for (int e = 0; e < E; e++) {
            snprintf(nm, sizeof nm, "blk.%d.ffn_gate_exps.weight.e%d", l, e); tt_add(t, nm, &L->eg[e], &L->eg[e], NULL, NULL, H, d);
            snprintf(nm, sizeof nm, "blk.%d.ffn_up_exps.weight.e%d", l, e);   tt_add(t, nm, &L->eu[e], &L->eu[e], NULL, NULL, H, d);
            snprintf(nm, sizeof nm, "blk.%d.ffn_down_exps.weight.e%d", l, e); tt_add(t, nm, &L->ed[e], &L->ed[e], NULL, NULL, d, H);
        }
        Q_M(sg, "ffn_gate_shexp.weight", L->sg, H, d);
        Q_M(su, "ffn_up_shexp.weight", L->su, H, d);
        Q_M(sd, "ffn_down_shexp.weight", L->sd, d, H);
        Q_V(sgv, "ffn_gate_inp_shexp.weight", L->shexp_gate, d);
        if (l == q->ple_l) {
            const int pe = (q->ng - 1) * q->hpn * q->pd;
            Q_M(pky, "ple_key.weight", q->pkey, D, pe);
            Q_M(pvl, "ple_value.weight", q->pval, d, pe);
            Q_V(pcv, "ple_conv1d.weight", q->pconv, D * q->pk);
            Q_V(pnk, "ple_norm_key.weight", q->pn_key, D);
            Q_V(pnq, "ple_norm_query.weight", q->pn_q, D);
            Q_V(pnc, "ple_norm_conv.weight", q->pn_conv, D);
        }
#undef Q_M
#undef Q_V
    }
}

static void tact_q4(TAct *A, const Config *c, int T) {
    const Q4 *q = t_q4;
    const size_t L = c->n_layers, d = c->dim, R = q->R, D = R * d, TT = T;
    A->x = ta_alloc(TT * d, 4);                                     /* embedding, antes de ir para os ramos */
    A->qx = ta_alloc(L * TT * D, 4); A->qxm = ta_alloc(L * TT * D, 4);
    A->qya = ta_alloc(L * TT * d, 4); A->qyf = ta_alloc(L * TT * d, 4);
    A->qia = ta_alloc(L * TT * R, 4); A->qif = ta_alloc(L * TT * R, 4);
    A->xf = ta_alloc(TT * D, 4); A->xnf = ta_alloc(TT * d, 4);
    if (q->ratio && T / q->ratio > q->ibudget / q->ratio) A->qmk = ta_alloc(L / (size_t)c->attn_every * TT * (TT / q->ratio), 1);
    if (q->n_ple) {
        const size_t pe = (size_t)(q->ng - 1) * q->hpn * q->pd;
        A->pe = ta_alloc(TT * pe, 4); A->pK = ta_alloc(TT * D, 4); A->pV = ta_alloc(TT * d, 4); A->pX = ta_alloc(TT * D, 4);
        A->pik = ta_alloc(TT * R, 4); A->piq = ta_alloc(TT * R, 4); A->pic = ta_alloc(TT * R, 4);
        A->pg = ta_alloc(TT * R, 4); A->pG = ta_alloc(TT * D, 4); A->pN = ta_alloc(TT * D, 4); A->pY = ta_alloc(TT * D, 4);
    }
}

/* ---- norma por ramo: B tokens, R ramos, peso g [R][d], fator inv [B][R] ---- */
typedef struct { const float *g, *x, *dy; float *y, *inv, *dx; int R, d; float eps; } TQrms;
static void tq_rms_job(void *cx, int b0, int b1) {
    const TQrms *j = (const TQrms *)cx;
    const int d = j->d, R = j->R;
    for (int b = b0; b < b1; b++) for (int r = 0; r < R; r++) {
        const float *x = j->x + ((size_t)b * R + r) * d, *g = j->g + (size_t)r * d; float *y = j->y + ((size_t)b * R + r) * d;
        double ss = 0; for (int i = 0; i < d; i++) ss += (double)x[i] * x[i];
        const float iv = 1.0f / sqrtf((float)(ss / d) + j->eps);
        if (j->inv) j->inv[(size_t)b * R + r] = iv;
        for (int i = 0; i < d; i++) y[i] = g[i] * (x[i] * iv);
    }
}
static void tq_rms(const TPar *gp, const float *x, float *y, float *inv, int B, int R, int d, float eps) {
    TQrms j = { .g = tp_vec(gp), .x = x, .y = y, .inv = inv, .R = R, .d = d, .eps = eps };
    t_pfor(tq_rms_job, &j, B, (size_t)B * R * d);
}
static void tq_rmsb_job(void *cx, int b0, int b1) {
    const TQrms *j = (const TQrms *)cx;
    const int d = j->d, R = j->R;
    for (int b = b0; b < b1; b++) for (int r = 0; r < R; r++) {
        const size_t o = ((size_t)b * R + r) * d;
        const float *x = j->x + o, *dy = j->dy + o, *g = j->g + (size_t)r * d; float *dx = j->dx + o;
        const float iv = j->inv[(size_t)b * R + r];
        double s = 0; for (int i = 0; i < d; i++) s += (double)g[i] * dy[i] * x[i];
        const float k = (float)(s / d) * iv * iv * iv;
        for (int i = 0; i < d; i++) dx[i] += iv * g[i] * dy[i] - x[i] * k;
    }
}
static void tq_rms_back(TPar *gp, const float *x, const float *inv, const float *dy, float *dx, int B, int R, int d) {
    TQrms j = { .g = tp_vec(gp), .x = x, .dy = dy, .inv = (float *)inv, .dx = dx, .R = R, .d = d };
    t_pfor(tq_rmsb_job, &j, B, (size_t)B * R * d);
    if (gp->g) for (size_t br = 0; br < (size_t)B * R; br++) {
        const float *xi = x + br * d, *dyi = dy + br * d; const float iv = inv[br]; float *g = gp->g + (br % R) * d;
        for (int i = 0; i < d; i++) g[i] += dyi[i] * xi[i] * iv;
    }
}

/* ---- mistura dos ramos ---- */
static float tq_sig(float x) { return 1.0f / (1.0f + expf(t_nclamp(x))); }
typedef struct { TPar *n, *dn, *up, *in; } TQhc;                 /* in NULL: mistura de saida */
static TQhc tq_hc(TTab *tt, int l, int ffn) {
    TQhc h = { &tt->p[ffn ? tt->fhn[l] : tt->ahn[l]], &tt->p[ffn ? tt->fhd[l] : tt->ahd[l]], &tt->p[ffn ? tt->fhu[l] : tt->ahu[l]], &tt->p[ffn ? tt->fhi[l] : tt->ahi[l]] };
    return h;
}
static TQhc tq_hco(TTab *tt) { TQhc h = { &tt->p[tt->onorm], &tt->p[tt->ohd], &tt->p[tt->ohu], NULL }; return h; }
typedef struct { const float *N, *dout; float *U, *out, *dN; int R, d; } TQmix;
static void tq_mix_job(void *cx, int t0, int t1) {               /* ida: out = media de N sig(U) */
    const TQmix *j = (const TQmix *)cx;
    const int R = j->R, d = j->d;
    for (int t = t0; t < t1; t++) {
        float *o = j->out + (size_t)t * d;
        memset(o, 0, (size_t)d * 4);
        for (int r = 0; r < R; r++) {
            const float *N = j->N + ((size_t)t * R + r) * d, *U = j->U + ((size_t)t * R + r) * d;
            for (int i = 0; i < d; i++) o[i] += N[i] * tq_sig(U[i]);
        }
        for (int i = 0; i < d; i++) o[i] /= R;
    }
}
static void tq_mixb_job(void *cx, int t0, int t1) {              /* volta: dN += dout sig(U)/R; U vira dU */
    const TQmix *j = (const TQmix *)cx;
    const int R = j->R, d = j->d;
    for (int t = t0; t < t1; t++) for (int r = 0; r < R; r++) {
        const size_t o = ((size_t)t * R + r) * d;
        const float *N = j->N + o, *dy = j->dout + (size_t)t * d; float *U = j->U + o, *dN = j->dN + o;
        for (int i = 0; i < d; i++) { const float s = tq_sig(U[i]), g = dy[i] / R; dN[i] += g * s; U[i] = g * N[i] * s * (1.0f - s); }
    }
}
/* N, dn cru / R, dn e U da mistura (ida, e refeitos na volta) */
static void tq_hc_parts(const TQhc *h, const float *X, float *N, float *inv, float *raw, float *dn, float *U, int T, int R, int d, float eps) {
    const size_t rk = h->dn->rows;
    tq_rms(h->n, X, N, inv, T, R, d, eps);
    tp_mv(h->dn, raw, N, T);
    for (size_t i = 0; i < (size_t)T * rk; i++) { raw[i] /= R; dn[i] = t_silu(raw[i]); }
    tp_mv(h->up, U, dn, T);
}
static void tq_read(const TQhc *h, const float *X, float *out, float *inj, int T, int R, int d, float eps) {
    const size_t D = (size_t)R * d, rk = h->dn->rows;
    float *N = t_tmp((size_t)T * D, 4), *U = t_tmp((size_t)T * D, 4), *raw = t_tmp((size_t)T * rk, 4), *dn = t_tmp((size_t)T * rk, 4);
    tq_hc_parts(h, X, N, NULL, raw, dn, U, T, R, d, eps);
    if (inj) { tp_mv(h->in, inj, N, T); for (int i = 0; i < T * R; i++) inj[i] = 2.0f * tq_sig(inj[i] / R); }
    TQmix j = { .N = N, .U = U, .out = out, .R = R, .d = d };
    t_pfor(tq_mix_job, &j, T, (size_t)T * D * 20);
    free(N); free(U); free(raw); free(dn);
}
/* dout [T][d]: gradiente da entrada do bloco; dinj [T][R]: dos pesos por ramo; soma em dX [T][R d] */
static void tq_read_back(const TQhc *h, const float *X, const float *inj, const float *dout, const float *dinj, float *dX, int T, int R, int d, float eps) {
    const size_t D = (size_t)R * d, rk = h->dn->rows;
    float *N = t_tmp((size_t)T * D, 4), *U = t_tmp((size_t)T * D, 4), *raw = t_tmp((size_t)T * rk, 4), *dn = t_tmp((size_t)T * rk, 4);
    float *inv = t_tmp((size_t)T * R, 4), *dN = xalloc((size_t)T * D, 4), *ddn = xalloc((size_t)T * rk, 4);
    tq_hc_parts(h, X, N, inv, raw, dn, U, T, R, d, eps);
    TQmix j = { .N = N, .U = U, .dout = dout, .dN = dN, .R = R, .d = d };
    t_pfor(tq_mixb_job, &j, T, (size_t)T * D * 20);
    tp_grad(h->up, U, dn, T);
    tp_mvT(h->up, ddn, U, T);
    for (size_t i = 0; i < (size_t)T * rk; i++) { const float s = tq_sig(raw[i]); ddn[i] *= s * (1.0f + raw[i] * (1.0f - s)) / R; }
    tp_grad(h->dn, ddn, N, T);
    tp_mvT(h->dn, dN, ddn, T);
    if (inj) {
        float *di = t_tmp((size_t)T * R, 4);
        for (int i = 0; i < T * R; i++) di[i] = dinj[i] * inj[i] * (1.0f - 0.5f * inj[i]) / R;
        tp_grad(h->in, di, N, T);
        tp_mvT(h->in, dN, di, T);
        free(di);
    }
    tq_rms_back(h->n, X, inv, dN, dX, T, R, d);
    free(N); free(U); free(raw); free(dn); free(inv); free(dN); free(ddn);
}
/* escrita: Xo = X + w_r y; volta: dy e dw (o gradiente de X e o proprio dXo) */
typedef struct { const float *X, *y, *w; float *Xo, *dy, *dw; int R, d; } TQwr;
static void tq_wr_job(void *cx, int t0, int t1) {
    const TQwr *j = (const TQwr *)cx;
    for (int t = t0; t < t1; t++) for (int r = 0; r < j->R; r++) {
        const size_t o = ((size_t)t * j->R + r) * j->d; const float w = j->w[(size_t)t * j->R + r], *y = j->y + (size_t)t * j->d;
        for (int i = 0; i < j->d; i++) j->Xo[o + i] = j->X[o + i] + w * y[i];
    }
}
static void tq_wrb_job(void *cx, int t0, int t1) {
    const TQwr *j = (const TQwr *)cx;
    for (int t = t0; t < t1; t++) {
        float *dy = j->dy + (size_t)t * j->d;
        memset(dy, 0, (size_t)j->d * 4);
        for (int r = 0; r < j->R; r++) {
            const float *dx = j->X + ((size_t)t * j->R + r) * j->d, w = j->w[(size_t)t * j->R + r];
            for (int i = 0; i < j->d; i++) dy[i] += w * dx[i];
            j->dw[(size_t)t * j->R + r] = dot(j->y + (size_t)t * j->d, dx, j->d);
        }
    }
}

/* ---- n-gramas ---- */
typedef struct { const Q4 *q; const float *w; float *G, *N, *Y, *dN, *dY, *dw; int T, d; } TQcv;
static void tq_cv_job(void *cx, int t0, int t1) {
    const TQcv *j = (const TQcv *)cx;
    const int pk = j->q->pk, ng = j->q->ng; const size_t D = (size_t)j->q->R * j->d;
    for (int t = t0; t < t1; t++) {
        float *y = j->Y + (size_t)t * D;
        memset(y, 0, D * 4);
        for (int k = 0; k < pk; k++) {
            const int s = t - (pk - 1 - k) * ng;
            if (s >= 0) for (size_t i = 0; i < D; i++) y[i] += j->w[i * pk + k] * j->N[(size_t)s * D + i];
        }
    }
}
static void tq_cvb_job(void *cx, int c0, int c1) {               /* por canal: nenhum acumulador dividido entre threads */
    const TQcv *j = (const TQcv *)cx;
    const int pk = j->q->pk, ng = j->q->ng; const size_t D = (size_t)j->q->R * j->d;
    for (int t = 0; t < j->T; t++) for (int k = 0; k < pk; k++) {
        const int s = t - (pk - 1 - k) * ng;
        if (s < 0) continue;
        for (int i = c0; i < c1; i++) {
            const float g = j->dY[(size_t)t * D + i];
            j->dN[(size_t)s * D + i] += j->w[(size_t)i * pk + k] * g;
            if (j->dw) j->dw[(size_t)i * pk + k] += g * j->N[(size_t)s * D + i];
        }
    }
}
static void tq_ple_fwd(Model *m, TTab *tt, TAct *A, int l, const int *toks, float *X) {
    const Config *c = &m->cfg;
    const Q4 *q = m->q4;
    const int T = A->T, d = c->dim, R = q->R, nh = (q->ng - 1) * q->hpn;
    const size_t D = (size_t)R * d;
    memcpy(A->pX, X, (size_t)T * D * 4);
    /* linhas da tabela: a sequencia comeca com o historico vazio (eos); o do motor, se houver conversa, fica como estava */
    Q4 h0 = *q;
    for (int i = 0; i < 8; i++) h0.hist[i] = (int)q->eos;
    uint64_t *ids = xalloc((size_t)T * nh, 8);
    q4_ngram_ids(&h0, toks, T, ids);
    Q4Ej ej = { q, ids, A->pe };
    t_pfor(q4_emb_job, &ej, T * nh, (size_t)T * nh * q->pd * 4);
    free(ids);
    tp_mv(&tt->p[tt->pky[l]], A->pK, A->pe, T);
    tp_mv(&tt->p[tt->pvl[l]], A->pV, A->pe, T);
    float *kn = t_tmp((size_t)T * D, 4), *qn = t_tmp((size_t)T * D, 4);
    tq_rms(&tt->p[tt->pnk[l]], A->pK, kn, A->pik, T, R, d, c->eps);
    tq_rms(&tt->p[tt->pnq[l]], X, qn, A->piq, T, R, d, c->eps);
    for (size_t j = 0; j < (size_t)T * R; j++) {
        float g = dot(kn + j * d, qn + j * d, d) / sqrtf((float)d), a = fabsf(g);
        A->pg[j] = g;
        g = g == 0.0f ? 0.0f : sqrtf(a < 1e-6f ? 1e-6f : a) * (g < 0.0f ? -1.0f : 1.0f);
        const float s = tq_sig(g), *V = A->pV + j / R * d; float *G = A->pG + j * d;
        for (int i = 0; i < d; i++) G[i] = s * V[i];
    }
    free(kn); free(qn);
    tq_rms(&tt->p[tt->pnc[l]], A->pG, A->pN, A->pic, T, R, d, c->eps);
    TQcv cv = { .q = q, .w = tp_vec(&tt->p[tt->pcv[l]]), .N = A->pN, .Y = A->pY, .T = T, .d = d };
    t_pfor(tq_cv_job, &cv, T, (size_t)T * D * q->pk);
    for (size_t i = 0; i < (size_t)T * D; i++) X[i] += A->pG[i] + t_silu(A->pY[i]);
}
/* dX: entra com o gradiente do estado depois dos n-gramas e sai com o de antes */
static void tq_ple_back(Model *m, TTab *tt, TAct *A, int l, float *dX) {
    const Config *c = &m->cfg;
    const Q4 *q = m->q4;
    const int T = A->T, d = c->dim, R = q->R;
    const size_t D = (size_t)R * d, n = (size_t)T * D;
    TPar *pc = &tt->p[tt->pcv[l]];
    float *dY = t_tmp(n, 4), *dN = xalloc(n, 4), *dG = t_tmp(n, 4), *dV = xalloc((size_t)T * d, 4), *dK = xalloc(n, 4);
    float *kn = t_tmp(n, 4), *qn = t_tmp(n, 4), *dkn = t_tmp(n, 4), *dqn = t_tmp(n, 4);
    memcpy(dG, dX, n * 4);
    for (size_t i = 0; i < n; i++) { const float y = A->pY[i], s = tq_sig(y); dY[i] = dX[i] * s * (1.0f + y * (1.0f - s)); }
    TQcv cv = { .q = q, .w = tp_vec(pc), .N = A->pN, .dN = dN, .dY = dY, .dw = pc->g, .T = T, .d = d };
    t_pfor(tq_cvb_job, &cv, (int)D, n * q->pk * 2);
    tq_rms_back(&tt->p[tt->pnc[l]], A->pG, A->pic, dN, dG, T, R, d);
    tq_rms(&tt->p[tt->pnk[l]], A->pK, kn, A->pik, T, R, d, c->eps);
    tq_rms(&tt->p[tt->pnq[l]], A->pX, qn, A->piq, T, R, d, c->eps);
    for (size_t j = 0; j < (size_t)T * R; j++) {
        const float g0 = A->pg[j], a = fabsf(g0), rt = sqrtf(a < 1e-6f ? 1e-6f : a), s = tq_sig(g0 == 0.0f ? 0.0f : g0 < 0.0f ? -rt : rt);
        const float *V = A->pV + j / R * d, *dg = dG + j * d; float *dv = dV + j / R * d;
        const float ds = dot(dg, V, d) * s * (1.0f - s) * (a > 1e-6f ? 0.5f / rt : 0.0f) / sqrtf((float)d);
        for (int i = 0; i < d; i++) { dv[i] += s * dg[i]; dkn[j * d + i] = ds * qn[j * d + i]; dqn[j * d + i] = ds * kn[j * d + i]; }
    }
    tq_rms_back(&tt->p[tt->pnk[l]], A->pK, A->pik, dkn, dK, T, R, d);
    tq_rms_back(&tt->p[tt->pnq[l]], A->pX, A->piq, dqn, dX, T, R, d);
    tp_grad(&tt->p[tt->pky[l]], dK, A->pe, T);
    tp_grad(&tt->p[tt->pvl[l]], dV, A->pe, T);
    free(dY); free(dN); free(dG); free(dV); free(dK); free(kn); free(qn); free(dkn); free(dqn);
}

/* ---- atencao com posicoes escolhidas pelo indexador ---- */
typedef struct {
    Model *m; const Q4 *q; const Q4L *Q; const float *IQ, *key; uint8_t *mk; int T, nbt;      /* escolha */
    const float *qv, *k, *v, *dao; float *ao, *dq, *dk, *dv; float scale;                     /* nucleo */
} TQat;
static void tq_sel_job(void *cx, int t0, int t1) {
    const TQat *j = (const TQat *)cx;
    const Q4 *q = j->q; const int hd = q->ihd, top = q->ibudget / q->ratio;
    float *qq = xalloc((size_t)q->in * hd, 4), *s = xalloc((size_t)j->nbt, 4);
    for (int t = t0; t < t1; t++) {
        const int nb = (t + 1) / q->ratio;
        uint8_t *mk = j->mk + (size_t)t * j->nbt;
        if (nb <= top) { memset(mk, 1, (size_t)nb); continue; }
        for (int h = 0; h < q->in; h++) {
            rmsnorm(qq + h * hd, j->IQ + ((size_t)t * q->in + h) * hd, j->Q->iqn, hd, j->m->cfg.eps);
            q4_rope(j->m, qq + h * hd, t);
        }
        for (int b = 0; b < nb; b++) { s[b] = 0; for (int h = 0; h < q->in; h++) { const float v = dot(qq + h * hd, j->key + (size_t)b * hd, hd); if (v > 0.0f) s[b] += v; } }
        q4_top(s, nb, top, mk);
    }
    free(qq); free(s);
}
/* posicoes que a consulta t ve: blocos marcados e a sobra incompleta */
static int tq_vis(const TQat *j, int t, int *sel) {
    const int ra = j->q->ratio, nb = (t + 1) / ra; const uint8_t *mk = j->mk + (size_t)t * j->nbt;
    int n = 0;
    for (int b = 0; b < nb; b++) if (mk[b]) for (int p = 0; p < ra; p++) sel[n++] = b * ra + p;
    for (int p = nb * ra; p <= t; p++) sel[n++] = p;
    return n;
}
static void tq_att_f_job(void *cx, int i0, int i1) {            /* item = (token, cabeca kv) */
    const TQat *j = (const TQat *)cx;
    const Config *c = &j->m->cfg;
    const int hd = c->hd, nkv = c->n_kv, gr = c->n_heads / nkv, qd = c->n_heads * hd, kvd = nkv * hd, cap = j->q->ibudget + j->q->ratio;
    int *sel = xalloc(cap, sizeof(int)); float *P = xalloc(cap, 4);
    for (int it = i0; it < i1; it++) {
        const int t = it / nkv, g = it % nkv, n = tq_vis(j, t, sel);
        for (int h = g * gr; h < (g + 1) * gr; h++) {
            const float *qh = j->qv + (size_t)t * qd + (size_t)h * hd; float *o = j->ao + (size_t)t * qd + (size_t)h * hd;
            for (int a = 0; a < n; a++) P[a] = dot(qh, j->k + (size_t)sel[a] * kvd + (size_t)g * hd, hd) * j->scale;
            softmax(P, n);
            memset(o, 0, (size_t)hd * 4);
            for (int a = 0; a < n; a++) { const float *v = j->v + (size_t)sel[a] * kvd + (size_t)g * hd, w = P[a]; for (int i = 0; i < hd; i++) o[i] += w * v[i]; }
        }
    }
    free(sel); free(P);
}
static void tq_att_b_job(void *cx, int g0, int g1) {            /* item = cabeca kv: cada uma so escreve no seu pedaco de dk e dv */
    const TQat *j = (const TQat *)cx;
    const Config *c = &j->m->cfg;
    const int hd = c->hd, nkv = c->n_kv, gr = c->n_heads / nkv, qd = c->n_heads * hd, kvd = nkv * hd, cap = j->q->ibudget + j->q->ratio;
    int *sel = xalloc(cap, sizeof(int)); float *P = xalloc(cap, 4), *dP = xalloc(cap, 4);
    for (int g = g0; g < g1; g++) for (int t = 0; t < j->T; t++) {
        const int n = tq_vis(j, t, sel);
        for (int h = g * gr; h < (g + 1) * gr; h++) {
            const size_t qo = (size_t)t * qd + (size_t)h * hd;
            const float *qh = j->qv + qo, *dO = j->dao + qo; float *dq = j->dq + qo;
            for (int a = 0; a < n; a++) P[a] = dot(qh, j->k + (size_t)sel[a] * kvd + (size_t)g * hd, hd) * j->scale;
            softmax(P, n);
            double s = 0;
            for (int a = 0; a < n; a++) {
                const size_t r = (size_t)sel[a] * kvd + (size_t)g * hd; float *dv = j->dv + r;
                dP[a] = dot(dO, j->v + r, hd); s += (double)dP[a] * P[a];
                for (int i = 0; i < hd; i++) dv[i] += P[a] * dO[i];
            }
            for (int a = 0; a < n; a++) {
                const size_t r = (size_t)sel[a] * kvd + (size_t)g * hd; const float *k = j->k + r, z = P[a] * (dP[a] - (float)s) * j->scale; float *dk = j->dk + r;
                for (int i = 0; i < hd; i++) { dq[i] += z * k[i]; dk[i] += z * qh[i]; }
            }
        }
    }
    free(sel); free(P); free(dP);
}
/* prepara o contexto; .mk NULL = a sequencia cabe inteira no orcamento do indexador (atencao densa comum) */
static TQat tq_at(Model *m, TAct *A, int l) {
    const Config *c = &m->cfg; const Q4 *q = m->q4;
    const int T = A->T, nbt = T / q->ratio;
    TQat j = { .m = m, .q = q, .Q = &q->l[l], .T = T, .nbt = nbt, .scale = c->kq_mul / sqrtf((float)c->hd) };
    if (nbt > q->ibudget / q->ratio) j.mk = A->qmk + (size_t)q->l[l].ia * T * nbt;
    return j;
}
static void tq_att_fwd(Model *m, TTab *tt, TAct *A, int l, const float *x, float *out) {
    const Config *c = &m->cfg; const Q4 *q = m->q4;
    const int T = A->T, d = c->dim, hd = c->hd, nh = c->n_heads, nkv = c->n_kv, qd = nh * hd, kvd = nkv * hd;
    float *qv = A->q + (size_t)l * T * qd, *k = A->k + (size_t)l * T * kvd, *v = A->v + (size_t)l * T * kvd, *qr = A->qr + (size_t)l * T * qd, *kr = A->kr + (size_t)l * T * kvd;
    float *ao = A->ao + (size_t)l * T * qd, *ap = A->apre + (size_t)l * T * qd, *qg = A->qg + (size_t)l * T * 2 * qd;
    tp_mv(&tt->p[tt->q[l]], qg, x, T);
    tp_mv(&tt->p[tt->k[l]], kr, x, T);
    tp_mv(&tt->p[tt->v[l]], v, x, T);
    for (size_t i = 0; i < (size_t)T * nh; i++) memcpy(qr + i * hd, qg + i * 2 * hd, (size_t)hd * 4);
    t_rms(&tt->p[tt->qn[l]], qr, qv, A->invq + (size_t)l * T * nh, T * nh, hd, c->eps);
    t_rms(&tt->p[tt->kn[l]], kr, k, A->invk + (size_t)l * T * nkv, T * nkv, hd, c->eps);
    for (int t = 0; t < T; t++) { t_rope(m, qv + (size_t)t * qd, nh, t, 0); t_rope(m, k + (size_t)t * kvd, nkv, t, 0); }
    TQat j = tq_at(m, A, l);
    if (!j.mk) t_att_fwd(qv, k, v, ap, T, nh, nkv, hd, T, j.scale);
    else {
        if (!A->fixsel) {                                /* gradcheck: a escolha fica fixa, como a dos especialistas */
            const int ih = q->ihd, ra = q->ratio;
            float *IQ = t_tmp((size_t)T * q->in * ih, 4), *IK = t_tmp((size_t)T * ih, 4), *key = xalloc((size_t)j.nbt * ih, 4);
            tp_mv(&tt->ixp[2 * l], IQ, x, T);
            tp_mv(&tt->ixp[2 * l + 1], IK, x, T);
            for (int b = 0; b < j.nbt; b++) {
                float *kb = key + (size_t)b * ih;
                for (int p = 0; p < ra; p++) for (int i = 0; i < ih; i++) kb[i] += IK[((size_t)b * ra + p) * ih + i];
                for (int i = 0; i < ih; i++) kb[i] /= ra;
                rmsnorm(kb, kb, j.Q->ikn, ih, c->eps);
                q4_rope(m, kb, b * ra);
            }
            j.IQ = IQ; j.key = key;
            t_pfor(tq_sel_job, &j, T, (size_t)T * j.nbt * q->in * ih);
            free(IQ); free(IK); free(key);
        }
        j.qv = qv; j.k = k; j.v = v; j.ao = ap;
        t_pfor(tq_att_f_job, &j, T * nkv, (size_t)T * nh * (q->ibudget + q->ratio) * hd * 2);
    }
    for (size_t h = 0; h < (size_t)T * nh; h++) for (int i = 0; i < hd; i++) ao[h * hd + i] = ap[h * hd + i] * tq_sig(qg[h * 2 * hd + hd + i]);
    tp_mv(&tt->p[tt->o[l]], out, ao, T);
    (void)d;
}
static void tq_att_back(Model *m, TTab *tt, TAct *A, int l, const float *x, const float *dy, float *dx, int need_in) {
    const Config *c = &m->cfg; const Q4 *q = m->q4;
    const int T = A->T, hd = c->hd, nh = c->n_heads, nkv = c->n_kv, qd = nh * hd, kvd = nkv * hd;
    const float *qv = A->q + (size_t)l * T * qd, *k = A->k + (size_t)l * T * kvd, *v = A->v + (size_t)l * T * kvd, *qr = A->qr + (size_t)l * T * qd, *kr = A->kr + (size_t)l * T * kvd;
    const float *ao = A->ao + (size_t)l * T * qd, *ap = A->apre + (size_t)l * T * qd, *qg = A->qg + (size_t)l * T * 2 * qd;
    const size_t nq = (size_t)T * qd, nk = (size_t)T * kvd;
    float *dao = xalloc(nq, 4), *dq = xalloc(nq, 4), *dk = xalloc(nk, 4), *dv = xalloc(nk, 4), *dqr = xalloc(nq, 4), *dkr = xalloc(nk, 4), *dqg = xalloc(2 * nq, 4);
    tp_grad(&tt->p[tt->o[l]], dy, ao, T);
    tp_mvT(&tt->p[tt->o[l]], dao, dy, T);
    for (size_t h = 0; h < (size_t)T * nh; h++) for (int i = 0; i < hd; i++) {
        const float s = tq_sig(qg[h * 2 * hd + hd + i]);
        dqg[h * 2 * hd + hd + i] = dao[h * hd + i] * ap[h * hd + i] * s * (1.0f - s);
        dao[h * hd + i] *= s;
    }
    TQat j = tq_at(m, A, l);
    if (!j.mk) t_att_back(qv, k, v, dao, dq, dk, dv, T, nh, nkv, hd, T, j.scale);
    else {
        j.qv = qv; j.k = k; j.v = v; j.dao = dao; j.dq = dq; j.dk = dk; j.dv = dv;
        t_pfor(tq_att_b_job, &j, nkv, (size_t)T * nh * (q->ibudget + q->ratio) * hd * 4);
    }
    for (int t = 0; t < T; t++) { t_rope(m, dq + (size_t)t * qd, nh, t, 1); t_rope(m, dk + (size_t)t * kvd, nkv, t, 1); }
    t_rms_back(&tt->p[tt->qn[l]], qr, A->invq + (size_t)l * T * nh, dq, dqr, T * nh, hd);
    t_rms_back(&tt->p[tt->kn[l]], kr, A->invk + (size_t)l * T * nkv, dk, dkr, T * nkv, hd);
    for (size_t h = 0; h < (size_t)T * nh; h++) memcpy(dqg + h * 2 * hd, dqr + h * hd, (size_t)hd * 4);
    tp_grad(&tt->p[tt->q[l]], dqg, x, T); if (need_in) tp_mvT(&tt->p[tt->q[l]], dx, dqg, T);
    tp_grad(&tt->p[tt->k[l]], dkr, x, T); if (need_in) tp_mvT(&tt->p[tt->k[l]], dx, dkr, T);
    tp_grad(&tt->p[tt->v[l]], dv, x, T);  if (need_in) tp_mvT(&tt->p[tt->v[l]], dx, dv, T);
    free(dao); free(dq); free(dk); free(dv); free(dqr); free(dkr); free(dqg);
}

/* ---- modelo inteiro ---- */
static void t_q4_fwd(Model *m, TTab *tt, const int *toks, TAct *A) {
    const Config *c = &m->cfg; const Q4 *q = m->q4;
    const int T = A->T, d = c->dim, R = q->R, L = c->n_layers;
    const size_t D = (size_t)R * d, n = (size_t)T * D;
    for (int t = 0; t < T; t++) for (int r = 0; r < R; r++) memcpy(A->qx + ((size_t)t * R + r) * d, A->x + (size_t)t * d, (size_t)d * 4);
    for (int l = 0; l < L; l++) {
        float *X = A->qx + (size_t)l * n, *Xm = A->qxm + (size_t)l * n, *Xn = l + 1 < L ? X + n : A->xf;
        float *xn1 = A->xn1 + (size_t)l * T * d, *xn2 = A->xn2 + (size_t)l * T * d, *ya = A->qya + (size_t)l * T * d, *yf = A->qyf + (size_t)l * T * d;
        float *ia = A->qia + (size_t)l * T * R, *jf = A->qif + (size_t)l * T * R;
        if (l == q->ple_l) tq_ple_fwd(m, tt, A, l, toks, X);
        const TQhc ha = tq_hc(tt, l, 0), hf = tq_hc(tt, l, 1);
        tq_read(&ha, X, xn1, ia, T, R, d, c->eps);
        if (m->layers[l].lin) t_dn_fwd(m, tt, A, l, xn1, ya); else tq_att_fwd(m, tt, A, l, xn1, ya);
        TQwr wa = { .X = X, .y = ya, .w = ia, .Xo = Xm, .R = R, .d = d };
        t_pfor(tq_wr_job, &wa, T, n);
        tq_read(&hf, Xm, xn2, jf, T, R, d, c->eps);
        t_moe_fwd(m, tt, A, l, xn2, xn2, yf);
        TQwr wf = { .X = Xm, .y = yf, .w = jf, .Xo = Xn, .R = R, .d = d };
        t_pfor(tq_wr_job, &wf, T, n);
    }
    const TQhc ho = tq_hco(tt);
    tq_read(&ho, A->xf, A->xnf, NULL, T, R, d, c->eps);
}
static int tq_trains(const TTab *tt, int i) { return i >= 0 && (tt->p[i].g || tt->p[i].r); }
/* dxn [T][d]: gradiente na entrada da matriz de saida */
static void t_q4_back(Model *m, TTab *tt, const int *toks, TAct *A, const float *dxn) {
    const Config *c = &m->cfg; const Q4 *q = m->q4;
    const int T = A->T, d = c->dim, R = q->R;
    const size_t D = (size_t)R * d, n = (size_t)T * D;
    float *dX = xalloc(n, 4), *dy = xalloc((size_t)T * d, 4), *di = xalloc((size_t)T * R, 4), *dx = xalloc((size_t)T * d, 4);
    const TQhc ho = tq_hco(tt);
    tq_read_back(&ho, A->xf, NULL, dxn, NULL, dX, T, R, d, c->eps);
    TPar *e = &tt->p[tt->tok];
    const int low = t_lowest_layer(c, tt);
    for (int l = c->n_layers - 1; l >= low; l--) {
        const float *X = A->qx + (size_t)l * n, *Xm = A->qxm + (size_t)l * n;
        const float *xn1 = A->xn1 + (size_t)l * T * d, *xn2 = A->xn2 + (size_t)l * T * d, *ya = A->qya + (size_t)l * T * d, *yf = A->qyf + (size_t)l * T * d;
        const float *ia = A->qia + (size_t)l * T * R, *jf = A->qif + (size_t)l * T * R;
        const int ple = l == q->ple_l && (tq_trains(tt, tt->pky[l]) || tq_trains(tt, tt->pvl[l]) || tq_trains(tt, tt->pcv[l]) || tq_trains(tt, tt->pnk[l])
                                          || tq_trains(tt, tt->pnq[l]) || tq_trains(tt, tt->pnc[l]));
        /* na camada mais baixa a entrada do bloco so interessa se algo antes dela treina */
        const int below = l > low || e->g || ple;
        const int need_in = below || tq_trains(tt, tt->ahn[l]) || tq_trains(tt, tt->ahd[l]) || tq_trains(tt, tt->ahu[l]) || tq_trains(tt, tt->ahi[l]);
        const TQhc ha = tq_hc(tt, l, 0), hf = tq_hc(tt, l, 1);
        TQwr wf = { .X = dX, .y = yf, .w = jf, .dy = dy, .dw = di, .R = R, .d = d };
        t_pfor(tq_wrb_job, &wf, T, n * 2);
        memset(dx, 0, (size_t)T * d * 4);
        t_moe_back(m, tt, A, l, xn2, xn2, dy, dx, dx);
        tq_read_back(&hf, Xm, jf, dx, di, dX, T, R, d, c->eps);
        if (!need_in && !t_attn_trains(tt, l)) continue;
        TQwr wa = { .X = dX, .y = ya, .w = ia, .dy = dy, .dw = di, .R = R, .d = d };
        t_pfor(tq_wrb_job, &wa, T, n * 2);
        memset(dx, 0, (size_t)T * d * 4);
        if (m->layers[l].lin) t_dn_back(m, tt, A, l, xn1, dy, dx, need_in); else tq_att_back(m, tt, A, l, xn1, dy, dx, need_in);
        if (!need_in) continue;
        tq_read_back(&ha, X, ia, dx, di, dX, T, R, d, c->eps);
        if (l == q->ple_l && below) tq_ple_back(m, tt, A, l, dX);
    }
    if (e->g) for (int t = 0; t < T; t++) for (int r = 0; r < R; r++) {
        float *g = e->g + (size_t)toks[t] * d; const float *s = dX + ((size_t)t * R + r) * d;
        for (int i = 0; i < d; i++) g[i] += s[i];
    }
    free(dX); free(dy); free(di); free(dx);
}
