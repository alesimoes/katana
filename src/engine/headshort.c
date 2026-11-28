/* ================= P4: cabeca de saida com lista certificada (docs/research-hardware-algorithms.md, P4) ================
 *
 * A cabeca de saida (W: vocab x dim) e o maior produto denso de um token na CPU (secao 1.3 do documento).
 * Fatoracao offline (uma vez, "katana svdhead"): W = U S V^T. So precisamos de V (autovetores da matriz de
 * Gram V^T V, dim x dim) e B = W V = U S (mesma forma de W). Isso fica em <modelo>.ktn.head.
 *
 * Em tempo de execucao: h' = V^T h (produto dim x dim, pequeno). Previa com as r primeiras coordenadas:
 * z~_i = B_i[0:r] . h'[0:r] para cada linha i. Cota de Cauchy-Schwarz:
 *   |z_i - z~_i| <= ||B_i[r:]|| * ||h'[r:]|| = e_i
 * onde ||B_i[r:]|| (norma da cauda de cada linha) foi precomputada e ||h'[r:]|| e um numero por token.
 * L = k-esimo maior de (z~_i - e_i) (cota inferior). Toda linha com z~_i + e_i < L (cota superior) esta
 * PROVADA fora do top-k: existem pelo menos k linhas cujo valor exato e >= L (as que tem a cota inferior
 * entre as k maiores), e a linha excluida nao pode superar nenhuma delas. O logit exato (da matriz
 * quantizada original, pela mesma dot_row do produto denso de sempre) e calculado so para as sobreviventes;
 * para as demais fica o valor da previa (abaixo do corte, nunca escolhido por quem so olha os maiores).
 *
 * k certificado = TOP_K (base.c): o teto global de candidatos que a amostragem (greedy/top-k/top-p/min-p,
 * forward.c `sample`) chega a olhar. Por isso o resultado e exato para essas amostragens (nao muda a saida).
 * NAO e seguro para quem precisa do vetor de logits inteiro fora do top-k certificado: softmax/KL sobre o
 * vocabulario inteiro (selftest --deep, calculo de log-prob) e a varredura de reserva da gramatica
 * estruturada (JSON de chamada de ferramenta, forward.c) quando nenhum dos melhores candidatos serve. Essas
 * linhas usam o valor da previa, que NAO e o logit exato. Por isso o switch e so para a decodificacao comum.
 *
 * So vale na CPU: na GPU a cabeca roda dentro do grafo inteiro (vk_emit_head, qwen35.c/vk_dense.c) e nunca
 * passa por aqui. KATANA_HEAD_SHORTLIST=1 liga; desligado por padrao ate confirmar que nao muda a saida.
 */

#define HS_MAGIC 0x314B5448u     /* "HTK1", so para conferir o arquivo */
#define HS_FALLBACK_FRAC 4       /* sobreviventes > vocab/HS_FALLBACK_FRAC: cai no produto completo */
#define HS_MAXDIM 8192           /* largura maxima aceita para os buffers de rotacao (dim real vem do arquivo) */

typedef struct {
    uint32_t magic, vocab, dim, r;
} HeadFileHdr;

typedef struct {
    int ok;                  /* 1 = carregado e compativel com o modelo atual */
    int tried;                /* 1 = ja tentou carregar (nao tenta de novo) */
    uint32_t vocab, dim, r;
    float *vt;                /* [dim][dim]: linha j = autovetor j de W^T W, ordem decrescente de autovalor (= V^T) */
    float *bp;                 /* [vocab][r]: previa de cada linha de B = W V (as r primeiras coordenadas) */
    float *tail;                /* [vocab]: ||B_i[r:]|| (norma da cauda de cada linha, fora da previa) */
} HeadShort;

static HeadShort g_hs;

static void hs_file_path(const char *model_path, char *out, size_t cap) {
    snprintf(out, cap, "%s.ktn.head", model_path);
}

/* carrega <modelo>.ktn.head uma vez; 0 se nao existe, nao bate com o modelo atual ou esta truncado
   (nesses casos o chamador cai no produto completo de sempre, sem erro). */
static int hs_load(Model *m) {
    if (g_hs.tried) return g_hs.ok;
    g_hs.tried = 1;
    if (!m->path) return 0;
    char path[4096];
    hs_file_path(m->path, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    HeadFileHdr h;
    if (fread(&h, sizeof h, 1, f) != 1 || h.magic != HS_MAGIC) { fclose(f); return 0; }
    if ((int)h.vocab != m->cfg.vocab || (int)h.dim != m->cfg.dim || h.r < 1 || h.dim > HS_MAXDIM) {
        fprintf(stderr, "cabeca certificada (%s): vocab/dim nao bate com o modelo carregado, ignorando\n", path);
        fclose(f); return 0;
    }
    size_t nvt = (size_t)h.dim * h.dim, nbp = (size_t)h.vocab * h.r;
    float *vt = xalloc(nvt, sizeof(float));
    float *bp = xalloc(nbp, sizeof(float));
    float *tail = xalloc(h.vocab, sizeof(float));
    int bad = fread(vt, sizeof(float), nvt, f) != nvt
            || fread(bp, sizeof(float), nbp, f) != nbp
            || fread(tail, sizeof(float), h.vocab, f) != h.vocab;
    fclose(f);
    if (bad) {
        fprintf(stderr, "cabeca certificada (%s): arquivo truncado, ignorando\n", path);
        free(vt); free(bp); free(tail);
        return 0;
    }
    g_hs.vocab = h.vocab; g_hs.dim = h.dim; g_hs.r = h.r;
    g_hs.vt = vt; g_hs.bp = bp; g_hs.tail = tail;
    g_hs.ok = 1;
    return 1;
}

/* h' = Vt * h (Vt ja e V^T, armazenado linha a linha: cada linha e uma coluna de V, i.e. um autovetor) */
static void hs_rotate(const HeadShort *hs, const float *h, float *hp) {
    const uint32_t D = hs->dim;
    for (uint32_t j = 0; j < D; j++) hp[j] = dot(hs->vt + (size_t)j * D, h, (int)D);
}

/* logits do vocabulario inteiro usando a lista certificada; out ja do tamanho do vocabulario.
   *survivors = quantas linhas tiveram o logit exato calculado (sem contar queda pro produto completo);
   *fallback = 1 quando a lista veio grande demais e caiu pro produto completo (sempre correto, so nao
   economiza nada). */
static void hs_compute(const HeadShort *hs, const Mat *W, const float *h, float *out, int *survivors, int *fallback) {
    const int V = (int)hs->vocab, D = (int)hs->dim, R = (int)hs->r, K = TOP_K;
    float hp[HS_MAXDIM];
    hs_rotate(hs, h, hp);
    double tailsq = 0.0;
    for (int j = R; j < D; j++) tailsq += (double)hp[j] * (double)hp[j];
    const float hp_tail = (float)sqrt(tailsq);

    /* previa de toda linha + os K maiores de (z~_i - e_i), para achar L */
    float *zs = xalloc(V, sizeof(float));
    float lb[TOP_K];
    int nlb = 0;
    for (int i = 0; i < V; i++) {
        const float z = dot(hs->bp + (size_t)i * R, hp, R);
        zs[i] = z;
        const float l = z - hs->tail[i] * hp_tail;
        if (nlb < K) {
            int j = nlb++;
            while (j > 0 && lb[j - 1] < l) { lb[j] = lb[j - 1]; j--; }
            lb[j] = l;
        } else if (l > lb[K - 1]) {
            int j = K - 1;
            while (j > 0 && lb[j - 1] < l) { lb[j] = lb[j - 1]; j--; }
            lb[j] = l;
        }
    }
    const float L = nlb < K ? -3.4e38f : lb[K - 1];     /* vocabulario menor que K: ninguem fica de fora */

    /* sobreviventes: toda linha cuja cota superior nao fica provadamente abaixo de L */
    int *surv = xalloc(V, sizeof(int));
    int ns = 0;
    for (int i = 0; i < V; i++) {
        const float e = hs->tail[i] * hp_tail;
        if (zs[i] + e >= L) surv[ns++] = i; else out[i] = zs[i];
    }

    if (ns > V / HS_FALLBACK_FRAC) {       /* cota nao apertou: produto completo (sempre certo, so nao economiza) */
        float sx[MAX_SX];
        if (mat_int(W)) xq_prepare(h, D);
        else if (W->q && W->type == T_Q4_K) block_sums(sx, h, D);
        for (int i = 0; i < V; i++) out[i] = dot_row(W, (size_t)i, h, sx, D);
        *fallback = 1;
    } else {
        float sx[MAX_SX];
        if (mat_int(W)) xq_prepare(h, D);
        else if (W->q && W->type == T_Q4_K) block_sums(sx, h, D);
        for (int s = 0; s < ns; s++) { const int i = surv[s]; out[i] = dot_row(W, (size_t)i, h, sx, D); }
        *fallback = 0;
    }
    *survivors = ns;    /* tamanho real da lista certificada ANTES da decisao de queda, mesmo quando cai */
    free(zs); free(surv);
}

/* ---- ligacao com cpu_head (forward.c): 0 = desligado/indisponivel, cpu_head cai no produto completo ---- */
static int g_hs_switch = -1;
static int hs_enabled(void) {
    if (g_hs_switch < 0) g_hs_switch = getenv("KATANA_HEAD_SHORTLIST") && atoi(getenv("KATANA_HEAD_SHORTLIST")) != 0;
    return g_hs_switch;
}
static int hs_maybe(Model *m, const float *h, float *out) {
    if (!hs_enabled() || !hs_load(m)) return 0;
    int survivors, fallback;
    hs_compute(&g_hs, &m->lm_head, h, out, &survivors, &fallback);
    return 1;
}

/* ================= fatoracao offline (katana svdhead, src/app/svdhead.c) ================= */

/* G = W^T W (dim x dim), em dobro para nao perder precisao somando 248320 linhas. Paralelo por faixas de
   linhas do vocabulario; cada faixa acumula no seu proprio bloco e no fim soma tudo. */
typedef struct { const Mat *W; int dim; double *partial; int chunk; } HsGramJob;
static void hs_gram_job(void *ctx, int i0, int i1) {
    const HsGramJob *j = ctx;
    const int D = j->dim;
    double *acc = j->partial + (size_t)(i0 / j->chunk) * D * D;
    float row[HS_MAXDIM];
    for (int i = i0; i < i1; i++) {
        mat_row(row, j->W, i, D);
        for (int a = 0; a < D; a++) {
            const double ra = row[a];
            if (ra == 0.0) continue;
            double *accrow = acc + (size_t)a * D;
            for (int b = 0; b < D; b++) accrow[b] += ra * (double)row[b];
        }
    }
}
static void hs_build_gram(const Mat *W, int vocab, int dim, double *G) {
    int nchunks = pool.n > 1 ? pool.n : 1;
    int chunk = (vocab + nchunks - 1) / nchunks;
    if (chunk < 1) chunk = 1;
    nchunks = (vocab + chunk - 1) / chunk;
    double *partial = xalloc((size_t)nchunks * dim * dim, sizeof(double));
    HsGramJob job = { W, dim, partial, chunk };
    pool_for(hs_gram_job, &job, vocab, chunk);
    memset(G, 0, (size_t)dim * dim * sizeof(double));
    for (int c = 0; c < nchunks; c++) {
        const double *p = partial + (size_t)c * dim * dim;
        for (size_t k = 0; k < (size_t)dim * dim; k++) G[k] += p[k];
    }
    free(partial);
}

/* autovalores/autovetores de uma matriz simetrica por Jacobi ciclico (sem dependencia externa; robusto e
   simples de conferir - a alternativa, QR tridiagonal com shifts, exige deflacao e e mais facil de errar).
   A: dim x dim, simetrica, destruida (fica quase diagonal). V: dim x dim, comeca identidade, acumula as
   rotacoes (colunas = autovetores). eigval: dim autovalores, na mesma ordem das colunas de V. */
static int hs_jacobi(double *A, int n, double *V, double *eigval) {
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) V[(size_t)i * n + j] = i == j ? 1.0 : 0.0;
    double off0 = 0.0;
    for (int p = 0; p < n; p++) for (int q = p + 1; q < n; q++) off0 += A[(size_t)p * n + q] * A[(size_t)p * n + q];
    const double tol = off0 * 1e-18 + 1e-300;
    int sweep;
    for (sweep = 0; sweep < 100; sweep++) {
        double off = 0.0;
        for (int p = 0; p < n; p++) for (int q = p + 1; q < n; q++) off += A[(size_t)p * n + q] * A[(size_t)p * n + q];
        fprintf(stderr, "  jacobi sweep %d: fora da diagonal^2 = %.6e\n", sweep, off);
        if (off <= tol) break;
        for (int p = 0; p < n - 1; p++) {
            for (int q = p + 1; q < n; q++) {
                const double apq = A[(size_t)p * n + q];
                if (apq == 0.0) continue;
                const double app = A[(size_t)p * n + p], aqq = A[(size_t)q * n + q];
                const double phi = 0.5 * atan2(2.0 * apq, aqq - app);
                const double c = cos(phi), s = sin(phi);
                for (int k = 0; k < n; k++) {
                    const double akp = A[(size_t)k * n + p], akq = A[(size_t)k * n + q];
                    A[(size_t)k * n + p] = c * akp - s * akq;
                    A[(size_t)k * n + q] = s * akp + c * akq;
                }
                for (int k = 0; k < n; k++) {
                    const double apk = A[(size_t)p * n + k], aqk = A[(size_t)q * n + k];
                    A[(size_t)p * n + k] = c * apk - s * aqk;
                    A[(size_t)q * n + k] = s * apk + c * aqk;
                }
                for (int k = 0; k < n; k++) {
                    const double vkp = V[(size_t)k * n + p], vkq = V[(size_t)k * n + q];
                    V[(size_t)k * n + p] = c * vkp - s * vkq;
                    V[(size_t)k * n + q] = s * vkp + c * vkq;
                }
            }
        }
    }
    for (int i = 0; i < n; i++) eigval[i] = A[(size_t)i * n + i];
    return sweep;
}

/* fatora a cabeca de saida e grava <model_path>.ktn.head. r = largura da previa (128-256 sugerido). */
static void hs_build_and_save(Model *m, const char *model_path, int r) {
    const int D = m->cfg.dim, V = m->cfg.vocab;
    if (D > HS_MAXDIM) die("dim maior que o suportado pela fatoracao da cabeca (HS_MAXDIM)");
    if (r < 1) r = 1;
    if (r > D) r = D;
    const Mat *W = &m->lm_head;

    fprintf(stderr, "svdhead: Gram W^T W (%d x %d, %d linhas do vocabulario)...\n", D, D, V);
    double *G = xalloc((size_t)D * D, sizeof(double));
    hs_build_gram(W, V, D, G);

    fprintf(stderr, "svdhead: autovalores/autovetores (Jacobi, %d x %d)...\n", D, D);
    double *Veig = xalloc((size_t)D * D, sizeof(double));
    double *eigval = xalloc(D, sizeof(double));
    int sweeps = hs_jacobi(G, D, Veig, eigval);
    fprintf(stderr, "svdhead: Jacobi convergiu em %d sweeps\n", sweeps);

    /* ordem decrescente de autovalor (valor singular^2 de W); troca de colunas (ordem[j] = coluna original) */
    int *order = xalloc(D, sizeof(int));
    for (int i = 0; i < D; i++) order[i] = i;
    for (int i = 0; i < D; i++) {
        int best = i;
        for (int j = i + 1; j < D; j++) if (eigval[order[j]] > eigval[order[best]]) best = j;
        int t = order[i]; order[i] = order[best]; order[best] = t;
    }

    /* Vt[j][:] = autovetor de posto j (coluna order[j] de Veig), ja em float: h' = Vt * h */
    float *vt = xalloc((size_t)D * D, sizeof(float));
    for (int j = 0; j < D; j++) {
        const int col = order[j];
        for (int i = 0; i < D; i++) vt[(size_t)j * D + i] = (float)Veig[(size_t)i * D + col];
    }
    fprintf(stderr, "svdhead: 5 maiores autovalores (de W^T W): ");
    for (int j = 0; j < 5 && j < D; j++) fprintf(stderr, "%.4g ", eigval[order[j]]);
    fprintf(stderr, "\n");
    free(G); free(Veig); free(order); free(eigval);

    fprintf(stderr, "svdhead: B = W V (%d produtos de %d x %d; so os %d primeiros ficam guardados)...\n", D, V, D, r);
    float *bp = xalloc((size_t)V * r, sizeof(float));
    double *tailsq = xalloc(V, sizeof(double));
    float *col = xalloc(V, sizeof(float));
    for (int j = 0; j < D; j++) {
        matvec(col, W, vt + (size_t)j * D, V, D);
        if (j < r) for (int i = 0; i < V; i++) bp[(size_t)i * r + j] = col[i];
        else for (int i = 0; i < V; i++) tailsq[i] += (double)col[i] * (double)col[i];
        if (j % 256 == 0) fprintf(stderr, "  coluna %d/%d\n", j, D);
    }
    float *tail = xalloc(V, sizeof(float));
    for (int i = 0; i < V; i++) tail[i] = (float)sqrt(tailsq[i]);
    free(col); free(tailsq);

    char path[4096];
    hs_file_path(model_path, path, sizeof path);
    FILE *f = fopen(path, "wb");
    if (!f) die("nao consegui gravar o arquivo da cabeca certificada");
    HeadFileHdr h = { HS_MAGIC, (uint32_t)V, (uint32_t)D, (uint32_t)r };
    fwrite(&h, sizeof h, 1, f);
    fwrite(vt, sizeof(float), (size_t)D * D, f);
    fwrite(bp, sizeof(float), (size_t)V * r, f);
    fwrite(tail, sizeof(float), V, f);
    fclose(f);
    free(vt); free(bp); free(tail);
    fprintf(stderr, "svdhead: gravado em %s\n", path);
}
