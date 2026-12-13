/* ---------- geracao especulativa: rascunhador e politica, comuns aos modelos (docs/qwen4-generation-speedup-plan.md 4) ----------
   O modelo chama spec_note com os tokens que entram em cada posicao (prompt e gerados) e, num token de geracao, spec_plan
   para saber quantas posicoes conferir de uma vez (K) e quais tokens apostar. O rascunho vem do proprio contexto: entre as
   ocorrencias anteriores dos 3 ultimos tokens, a de maior casamento para tras (ate 64), empate para a mais recente; depois
   de uma passada toda aceita o cursor segue a mesma fonte. A politica pesa a taxa de acerto de cada faixa de casamento
   (3, 4-7, 8-15, 16+) contra o custo medido de cada K (spec_cost) e so aposta se o ganho esperado passar de 5%; uma guarda
   desliga por 16 tokens (dobrando ate 1024) quando o tempo por token servido fica pior que o de um token sozinho.
   O que o modelo implementa: a passada de K posicoes (a conta de cada posicao igual a de um token) e desfazer as posicoes
   recusadas. Aceite: o token escolhido pelo amostrador igual ao apostado; a distribuicao nao muda.
   Desligada por padrao; KATANA_DRAFT=1 liga. KATANA_SPEC_TEST=K: aposta sempre K - 1 tokens (sem politica; sem fonte, repete
   o token atual), para os testes de identidade. */
#define SPEC_KMAX 8
static struct {
    int *h; int cap, n;                     /* tokens por posicao */
    int *head, *nxt; int hsz, ni;           /* indice de trigramas: posicao final mais recente por hash e encadeamento */
    int cur;                                /* cursor: fonte da proxima aposta (posicao do token seguinte), -1 sem */
    int on, test;
    double p[4];                            /* acerto por faixa */
    double ct[SPEC_KMAX + 1], t1;           /* custo medido de cada K em tokens sozinhos; ms de um token sozinho */
    int off, offlen; long win_tok; double win_t, plain_ms;    /* guarda */
    long drafted[4], accepted[4], served, plain, passes;
    int lastb;
} spec;
static void spec_init(void) {
    if (spec.on) return;
    /* desligada por padrao (2026-12-13: saida igual com as vagas congeladas, mas sem ganho medido; docs/handoff.md) */
    const char *e = getenv("KATANA_DRAFT");
    spec.test = getenv("KATANA_SPEC_TEST") ? atoi(getenv("KATANA_SPEC_TEST")) : 0;
    spec.on = (e && atoi(e) > 0) || spec.test > 0 ? 1 : -1;
    if (spec.test > SPEC_KMAX) spec.test = SPEC_KMAX;
    if (spec.on < 0) return;        /* desligada: nada alocado */
    spec.hsz = 1 << 16;
    spec.head = xalloc(spec.hsz, sizeof(int));
    for (int i = 0; i < spec.hsz; i++) spec.head[i] = -1;
    spec.cur = -1;
    spec.p[0] = 0.5; spec.p[1] = 0.6; spec.p[2] = 0.8; spec.p[3] = 0.9;
    /* custo medido na etapa 0 (Qwen4, plano 11.5); a media movel troca pelos do proprio motor */
    static const double c0[SPEC_KMAX + 1] = { 0, 1.0, 1.38, 1.94, 2.21, 2.75, 3.3, 3.7, 4.15 };
    memcpy(spec.ct, c0, sizeof c0);
}
static int spec_enabled(void) { spec_init(); return spec.on > 0; }
static uint32_t spec_hash(const int *t) { return ((uint32_t)t[0] * 2654435761u ^ (uint32_t)t[1] * 40503u ^ (uint32_t)t[2] * 2246822519u) & (uint32_t)(spec.hsz - 1); }
static void spec_reindex(int from) {
    for (int i = 0; i < spec.hsz; i++) spec.head[i] = -1;
    for (int p = 2; p < from; p++) { const uint32_t hh = spec_hash(spec.h + p - 2); spec.nxt[p] = spec.head[hh]; spec.head[hh] = p; }
    spec.ni = from;
}
/* tokens toks nas posicoes pos.. (prompt ou gerado); uma posicao ja vista e regravada (conversa que voltou atras) */
static void spec_note(const int *toks, int n, int pos) {
    if (!spec_enabled() || n <= 0) return;
    if (pos + n > spec.cap) {
        int cap = spec.cap ? spec.cap : 4096;
        while (cap < pos + n) cap *= 2;
        spec.h = realloc(spec.h, (size_t)cap * sizeof(int)); spec.nxt = realloc(spec.nxt, (size_t)cap * sizeof(int));
        if (!spec.h || !spec.nxt) die("sem memoria");
        spec.cap = cap;
    }
    for (int i = spec.n; i < pos; i++) spec.h[i] = -1;      /* posicoes que nao passaram por aqui (prefixo lido do disco) */
    int back = pos < spec.n;
    for (int i = 0; i < n && back; i++) back = spec.h[pos + i] == toks[i];
    memcpy(spec.h + pos, toks, (size_t)n * sizeof(int));
    if (pos < spec.n && !back) { spec.cur = -1; spec_reindex(pos); }
    if (pos + n > spec.n || !back) spec.n = pos + n;
    if (spec.ni > spec.n) spec_reindex(spec.n);
    for (int p = spec.ni; p < spec.n; p++) if (p >= 2) { const uint32_t hh = spec_hash(spec.h + p - 2); spec.nxt[p] = spec.head[hh]; spec.head[hh] = p; }
    if (spec.ni < spec.n) spec.ni = spec.n;
}
static int spec_bucket(int len) { return len >= 16 ? 3 : len >= 8 ? 2 : len >= 4 ? 1 : 0; }
/* fonte da aposta depois da posicao last (inclusive, o token atual ja anotado): devolve a posicao do proximo token da fonte */
static int spec_find(int last, int *mlen) {
    *mlen = 0;
    if (last < 3) return -1;
    if (spec.cur > 0 && spec.cur <= last && spec.h[spec.cur - 1] == spec.h[last]) {
        int L = 0;
        while (L < 64 && spec.cur - 1 - L >= 0 && spec.h[spec.cur - 1 - L] == spec.h[last - L]) L++;
        if (L >= 3) { *mlen = L; return spec.cur; }
    }
    const uint32_t hh = spec_hash(spec.h + last - 2);
    int best = -1, bl = 0, seen = 0;
    for (int p = spec.head[hh]; p >= 0 && seen < 64; p = spec.nxt[p], seen++) {
        if (p >= last) continue;
        int L = 0;
        while (L < 64 && p - L >= 0 && spec.h[p - L] == spec.h[last - L]) L++;
        if (L >= 3 && L > bl) { bl = L; best = p; }
    }
    *mlen = bl;
    return best >= 0 ? best + 1 : -1;
}
/* posicao pos com o token atual ja anotado: K (2..kmax) e os K - 1 tokens apostados; 0 = sem passada */
static int spec_plan(int pos, int kmax, int *draft) {
    if (!spec_enabled() || kmax < 2) return 0;
    if (kmax > SPEC_KMAX) kmax = SPEC_KMAX;
    int mlen = 0;
    const int src = spec_find(pos, &mlen);
    if (spec.test >= 2) {
        const int K = spec.test < kmax ? spec.test : kmax;
        for (int j = 0; j < K - 1; j++) draft[j] = src >= 0 && src + j <= pos && spec.h[src + j] >= 0 ? spec.h[src + j] : spec.h[pos];
        spec.lastb = spec_bucket(mlen); spec.cur = src >= 0 ? src : -1;
        return K;
    }
    if (src < 0) return 0;
    if (spec.off > 0) { spec.off--; return 0; }
    const int b = spec_bucket(mlen);
    const double p = spec.p[b];
    double best = 1.05; int bk = 0;
    for (int K = 2; K <= kmax; K++) {
        if (src + K - 2 > pos || spec.h[src + K - 2] < 0) break;       /* a fonte acaba no token atual, ou numa posicao nao anotada */
        double served = 0.0, pk = 1.0;
        for (int j = 0; j < K; j++) { served += pk; pk *= p; }
        const double r = served / (spec.ct[K] + 0.1 * (1.0 - pk / p));
        if (r > best) { best = r; bk = K; }
    }
    if (!bk) return 0;
    for (int j = 0; j < bk - 1; j++) draft[j] = spec.h[src + j];
    spec.lastb = b; spec.cur = src;
    return bk;
}
/* resultado de uma passada de K posicoes com a acertos (0..K-1), em t segundos */
static void spec_result(int K, int a, double t) {
    const int b = spec.lastb;
    spec.drafted[b] += a < K - 1 ? a + 1 : a; spec.accepted[b] += a;
    for (int j = 0; j < (a < K - 1 ? a + 1 : a); j++) spec.p[b] = 0.9 * spec.p[b] + 0.1 * (j < a);
    spec.served += a + 1; spec.passes++;
    if (spec.t1 > 0.0) spec.ct[K] = 0.9 * spec.ct[K] + 0.1 * (t / spec.t1);
    spec.cur = a == K - 1 && spec.cur >= 0 ? spec.cur + K - 1 : -1;
    spec.win_tok += a + 1; spec.win_t += t;
    if (spec.win_tok >= 32) {
        if (spec.t1 > 0.0 && spec.win_t / spec.win_tok > spec.t1 * 1.02 && !spec.test) {
            spec.offlen = spec.offlen ? (spec.offlen * 2 > 1024 ? 1024 : spec.offlen * 2) : 16;
            spec.off = spec.offlen;
        } else if (spec.offlen) spec.offlen /= 2;
        spec.win_tok = 0; spec.win_t = 0.0;
    }
}
static void spec_plain(double t) { spec.plain++; spec.t1 = spec.t1 > 0.0 ? 0.95 * spec.t1 + 0.05 * t : t; }
static void spec_report(void) {
    if (!spec.passes) return;
    long d = 0, a = 0;
    for (int b = 0; b < 4; b++) { d += spec.drafted[b]; a += spec.accepted[b]; }
    fprintf(stderr, "[especulacao: %ld passadas, %ld tokens servidos por elas, %ld tokens sozinhos | aceite %ld de %ld (%.0f%%) | por faixa 3/4-7/8-15/16+: %ld/%ld %ld/%ld %ld/%ld %ld/%ld | custo medido K=2 %.2f K=4 %.2f K=8 %.2f tokens]\n",
            spec.passes, spec.served, spec.plain, a, d, d ? 100.0 * a / d : 0.0, spec.accepted[0], spec.drafted[0], spec.accepted[1], spec.drafted[1],
            spec.accepted[2], spec.drafted[2], spec.accepted[3], spec.drafted[3], spec.ct[2], spec.ct[4], spec.ct[8]);
}

/* ---- driver comum: o modelo da a passada (pass), desfazer (keep) e onde ficam os logits de cada posicao (row) ---- */
typedef struct {
    int (*can)(Model *m, int pos, int K);           /* maior K suportado agora a partir de pos (0 = nada) */
    void (*pass)(Model *m, const int *toks, int K, int pos);
    void (*keep)(Model *m, int n);                  /* fica com as n primeiras posicoes */
    const float *(*row)(int k);
} SpecOps;
static struct { int pend, K, pos, used, toks[SPEC_KMAX]; const SpecOps *ops; double t; } specd;
/* fecha a passada pendente com as posicoes ja servidas (antes de qualquer outra conta no estado do modelo) */
static void spec_finish(Model *m) {
    if (!specd.pend) return;
    specd.pend = 0;
    spec_result(specd.K, specd.used - 1, specd.t);
    specd.ops->keep(m, specd.used);
}
/* chamado pelo forward do modelo: tokens toks em pos0..; devolve os logits ja prontos de uma posicao servida pela passada,
   ou NULL (o modelo faz a conta). *go: o modelo deve rodar a passada spec_go no lugar do token */
static const float *spec_take(Model *m, const int *toks, int n, int pos0, int want) {
    if (!specd.pend) return NULL;
    if (n == 1 && want && pos0 == specd.pos + specd.used && specd.used < specd.K && toks[0] == specd.toks[specd.used]) {
        const float *r = specd.ops->row(specd.used++);
        if (specd.used == specd.K) spec_finish(m);
        return r;
    }
    spec_finish(m);
    return NULL;
}
/* token de geracao em pos: roda a passada se a politica quiser; devolve os logits da posicao 0 ou NULL */
static const float *spec_go(Model *m, const SpecOps *ops, int tok, int pos) {
    int draft[SPEC_KMAX];
    const int km = ops->can(m, pos, SPEC_KMAX);
    const int K = km >= 2 ? spec_plan(pos, km, draft) : 0;
    if (K < 2 || ops->can(m, pos, K) < K) return NULL;
    int toks[SPEC_KMAX];
    toks[0] = tok;
    memcpy(toks + 1, draft, (size_t)(K - 1) * sizeof(int));
    const double t0 = now_sec();
    ops->pass(m, toks, K, pos);
    specd.t = now_sec() - t0;
    specd.pend = 1; specd.K = K; specd.pos = pos; specd.used = 1; specd.ops = ops;
    memcpy(specd.toks, toks, (size_t)K * sizeof(int));
    return ops->row(0);
}
