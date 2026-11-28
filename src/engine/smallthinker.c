/* ---------- smallthinker: MoE com roteador ANTES da atencao, ReGLU, janela deslizante 3:1 com NoPE nas globais ----------
   Camada l (x = residuo que entra na camada):
     lg  = router(x)                         roteador sobre o residuo CRU (sem norma), calculado antes da atencao
     a   = attn(rmsnorm(x) * attn_norm)      GQA comum (28 q / 4 kv, cabeca 128), sem norma em q/k, sem vies
     x   = x + a
     h   = rmsnorm(x) * ffn_norm
     x   = x + sum_k w_k * down_e(relu(gate_e(h)) * up_e(h))      top-6 de 64, softmax renormalizado
   Camadas l % 4 == 0: atencao global SEM RoPE (NoPE). As outras: janela deslizante de swa_win posicoes
   (contando a atual) com RoPE NEOX. Nao ha especialista compartilhado nem camada densa.

   Por que um arquivo proprio e nao o caminho MoE generico: o roteador le o residuo antes da norma da
   atencao (o generico roteia m->xb depois da norma do feed-forward) e a ativacao e ReLU (o caminho
   compartilhado de especialistas, moe_cpu_multi e o nivel de SSD, so tem SiLU/GELU). O roteador em si
   reusa moe_route (softmax sobre todos + renormalizar os escolhidos == softmax so sobre os top-k).
   Os especialistas rodam aqui, agrupados por especialista (cada matriz lida uma vez por lote). Sem GPU
   ainda: gpu_setup e pulado para esta arquitetura (model.c). Formula conferida contra o modelo publico
   (modular_smallthinker.py do fabricante) e o grafo do reference engine; ver docs/new-models.md. */

static int st_nope(int l) { return l % 4 == 0; }

/* atencao com janela: posicoes s em (pos - win, pos], cache cheio (kv_off generico, ctx posicoes por camada) */
typedef struct { const float *Q; float *O; const float *kb, *vb; int pos0, nh, hd, kvd, group, qd, win; float scale; } StAtt;
static void st_att_job(void *cx, int i0, int i1) {
    const StAtt *j = cx;
    static __thread float *att; static __thread int cap;
    for (int u = i0; u < i1; u++) {
        const int t = u / j->nh, h = u % j->nh, pos = j->pos0 + t;
        const int s0 = j->win > 0 && pos - j->win + 1 > 0 ? pos - j->win + 1 : 0, n = pos - s0 + 1;
        if (cap < n) { free(att); att = xalloc((size_t)n, sizeof(float)); cap = n; }
        const float *qh = j->Q + (size_t)t * j->qd + h * j->hd;
        const int kvh = (h / j->group) * j->hd;
        for (int s = 0; s < n; s++) att[s] = dot(qh, j->kb + (size_t)(s0 + s) * j->kvd + kvh, j->hd) * j->scale;
        softmax(att, n);
        float *out = j->O + (size_t)t * j->qd + h * j->hd;
        memset(out, 0, j->hd * sizeof(float));
        for (int s = 0; s < n; s++) {
            const float *vh = j->vb + (size_t)(s0 + s) * j->kvd + kvh, a = att[s];
            for (int i = 0; i < j->hd; i++) out[i] += a * vh[i];
        }
    }
}

/* camadas [l0, l1) para B tokens (B <= GPU_BMAX) a partir de pos0; X: B x dim, atualizado no lugar */
static void st_layers_n(Model *m, int l0, int l1, int pos0, int B, float *X) {
    const Config *c = &m->cfg;
    const int d = c->dim, nh = c->n_heads, hd = c->hd, qd = nh * hd, kvd = c->n_kv * hd, K = c->n_used, H = c->hidden;
    const int E = c->n_expert, half = hd / 2, ctx = c->ctx;
    static float *Xb, *X2, *QQ, *KK, *VV, *O, *XG, *HG, *HU, *YO, *ew;
    static int *ex, *cnt, *lst;
    static XQ xqs[GPU_BMAX];
    if (B > GPU_BMAX) die("smallthinker: lote grande demais");
    if (!Xb) {
        Xb = xalloc((size_t)GPU_BMAX * d, 4); X2 = xalloc((size_t)GPU_BMAX * d, 4);
        QQ = xalloc((size_t)GPU_BMAX * qd, 4); O = xalloc((size_t)GPU_BMAX * qd, 4);
        KK = xalloc((size_t)GPU_BMAX * kvd, 4); VV = xalloc((size_t)GPU_BMAX * kvd, 4);
        XG = xalloc((size_t)GPU_BMAX * d, 4); YO = xalloc((size_t)GPU_BMAX * d, 4);
        HG = xalloc((size_t)GPU_BMAX * H, 4); HU = xalloc((size_t)GPU_BMAX * H, 4);
        ew = xalloc((size_t)GPU_BMAX * MOE_KMAX, 4);
        ex = xalloc((size_t)GPU_BMAX * MOE_KMAX, sizeof(int));
        cnt = xalloc((size_t)E, sizeof(int)); lst = xalloc((size_t)E * GPU_BMAX, sizeof(int));
    }
    for (int l = l0; l < l1; l++) {
        const Layer *L = &m->layers[l];
        int prep = 0;
        if (l + 1 < l1) layer_prefetch(m, l + 1);
        /* roteador antes da atencao, sobre o residuo cru da entrada da camada */
        for (int t = 0; t < B; t++) {
            memcpy(m->xb, X + (size_t)t * d, d * sizeof(float));
            moe_route(m, L, l);
            for (int j = 0; j < K; j++) { ex[t * K + j] = moe.sel[j]; ew[t * K + j] = moe.w[j]; }
        }
        /* atencao */
        for (int t = 0; t < B; t++) rmsnorm(Xb + (size_t)t * d, X + (size_t)t * d, L->attn_norm, d, c->eps);
        matmat(QQ, &L->wq, Xb, xqs, &prep, B, qd, d);
        matmat(KK, &L->wk, Xb, xqs, &prep, B, kvd, d);
        matmat(VV, &L->wv, Xb, xqs, &prep, B, kvd, d);
        float *kbase = m->kcache + L->kv_off, *vbase = m->vcache + L->kv_off;
        for (int t = 0; t < B; t++) {
            float *q = QQ + (size_t)t * qd, *k = KK + (size_t)t * kvd;
            const int pos = pos0 + t;
            if (!st_nope(l)) for (int i = 0; i < half; i++) {     /* RoPE NEOX (metades) */
                const float ang = pos * m->rope_freq[i], cs = cosf(ang), sn = sinf(ang);
                for (int h = 0; h < nh; h++) { float *p = q + h * hd + i, a = p[0], b = p[half]; p[0] = a * cs - b * sn; p[half] = a * sn + b * cs; }
                for (int h = 0; h < c->n_kv; h++) { float *p = k + h * hd + i, a = p[0], b = p[half]; p[0] = a * cs - b * sn; p[half] = a * sn + b * cs; }
            }
            if (pos >= ctx) die("smallthinker: contexto cheio");
            memcpy(kbase + (size_t)pos * kvd, k, kvd * sizeof(float));
            memcpy(vbase + (size_t)pos * kvd, VV + (size_t)t * kvd, kvd * sizeof(float));
        }
        StAtt aj = { QQ, O, kbase, vbase, pos0, nh, hd, kvd, nh / c->n_kv, qd, L->swa ? c->swa_win : 0, 1.0f / sqrtf((float)hd) };
        pool_for(st_att_job, &aj, B * nh, 1);
        prep = 0;
        matmat(X2, &L->wo, O, xqs, &prep, B, d, qd);
        for (size_t i = 0; i < (size_t)B * d; i++) X[i] += X2[i];
        /* feed-forward: especialistas ReGLU, agrupados por especialista (uma leitura da matriz por lote) */
        for (int t = 0; t < B; t++) rmsnorm(Xb + (size_t)t * d, X + (size_t)t * d, L->ffn_norm, d, c->eps);
        memset(cnt, 0, (size_t)E * sizeof(int));
        for (int u = 0; u < B * K; u++) { const int e = ex[u]; lst[(size_t)e * GPU_BMAX + cnt[e]++] = u; }
        for (int e = 0; e < E; e++) {
            const int n = cnt[e];
            if (!n) continue;
            const int *ls = lst + (size_t)e * GPU_BMAX;
            for (int r = 0; r < n; r++) memcpy(XG + (size_t)r * d, Xb + (size_t)(ls[r] / K) * d, d * sizeof(float));
            prep = 0;
            matmat(HG, &L->eg[e], XG, xqs, &prep, n, H, d);
            matmat(HU, &L->eu[e], XG, xqs, &prep, n, H, d);
            for (size_t i = 0; i < (size_t)n * H; i++) HG[i] = (HG[i] > 0.0f ? HG[i] : 0.0f) * HU[i];
            prep = 0;
            matmat(YO, &L->ed[e], HG, xqs, &prep, n, d, H);
            for (int r = 0; r < n; r++) {
                const int u = ls[r]; const float w = ew[u];
                float *x = X + (size_t)(u / K) * d; const float *y = YO + (size_t)r * d;
                for (int i = 0; i < d; i++) x[i] += w * y[i];
            }
        }
    }
}
