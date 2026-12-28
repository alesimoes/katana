/* ---------- compute/qsim.c: simulador de circuitos quanticos ----------
 * SIMULACAO classica: o estado de n qubits ocupa 2^n amplitudes (vetor de estado) ou 4^n (matriz densidade), entao o custo
 * cresce exponencialmente; nada aqui e um computador quantico. Dois modos:
 *   vetor de estado  - estado puro; medida sorteia e colapsa; ruido por trajetorias (sorteia um operador de Kraus);
 *   matriz densidade - estado misto exato; guardada como vetor de 2n "qubits" (indice = linha | coluna << n), de modo que
 *                      rho -> U rho U^dag e U nos qubits da linha e conj(U) nos da coluna, com o mesmo nucleo de portas.
 * Convencao: qubit 0 e o bit menos significativo do indice; os kets sao escritos |q(n-1) ... q1 q0>.
 * Tem tambem: canais de ruido, medidas de emaranhamento, a linguagem de circuitos em texto e os algoritmos classicos da area
 * (Deutsch-Jozsa, Bernstein-Vazirani, Simon, Grover, QFT, estimacao de fase, Shor, teleporte, codificacao densa) e os codigos
 * de correcao de erros por estabilizadores. Depende de compute/qmath.c. */

#define QS_MAX_SV 22          /* 2^22 amplitudes = 64 MB */
#define QS_MAX_DM 11          /* 4^11 elementos = 64 MB */
typedef struct { int n, dm; size_t dim; qcx *a; } QState;       /* dim = 2^n (vetor) ou 4^n (densidade) */

static int qs_init(QState *s, int n, int dm) {
    if (n < 1 || n > (dm ? QS_MAX_DM : QS_MAX_SV)) return 0;
    s->n = n; s->dm = dm; s->dim = (size_t)1 << (dm ? 2 * n : n);
    s->a = calloc(s->dim, sizeof(qcx));
    if (!s->a) return 0;
    s->a[0] = 1;
    return 1;
}
static void qs_free(QState *s) { free(s->a); s->a = NULL; }
static void qs_copy(QState *d, const QState *s) { *d = *s; d->a = malloc(sizeof(qcx) * s->dim); memcpy(d->a, s->a, sizeof(qcx) * s->dim); }

/* nucleo: aplica a matriz u (2^k x 2^k, k <= 4) aos bits tg[0..k-1] (tg[0] = bit mais significativo do indice da matriz)
 * de um vetor de nb bits, so onde todos os bits de cmask valem 1. u nao precisa ser unitaria (serve aos operadores de Kraus). */
static void qs_raw(qcx *a, int nb, const qcx *u, const int *tg, int k, size_t cmask) {
    const size_t dim = (size_t)1 << nb; const int m = 1 << k; size_t tmask = 0, off[16]; qcx in[16];
    for (int i = 0; i < k; i++) tmask |= (size_t)1 << tg[i];
    for (int s = 0; s < m; s++) { off[s] = 0; for (int i = 0; i < k; i++) if ((s >> (k - 1 - i)) & 1) off[s] |= (size_t)1 << tg[i]; }
    if (k == 1) {                                                /* caminho rapido de um qubit */
        const size_t bit = tmask; const qcx u0 = u[0], u1 = u[1], u2 = u[2], u3 = u[3];
        for (size_t b = 0; b < dim; b++) {
            if ((b & bit) || (b & cmask) != cmask) continue;
            const qcx x = a[b], y = a[b | bit];
            a[b] = u0 * x + u1 * y; a[b | bit] = u2 * x + u3 * y;
        }
        return;
    }
    for (size_t b = 0; b < dim; b++) {
        if ((b & tmask) || (b & cmask) != cmask) continue;
        for (int s = 0; s < m; s++) in[s] = a[b | off[s]];
        for (int r = 0; r < m; r++) { qcx acc = 0; for (int s = 0; s < m; s++) acc += u[r * m + s] * in[s]; a[b | off[r]] = acc; }
    }
}
/* porta (unitaria ou nao) com controles, nos dois modos */
static void qs_gate(QState *s, const qcx *u, const int *tg, int k, const int *ct, int nc) {
    size_t cm = 0; for (int i = 0; i < nc; i++) cm |= (size_t)1 << ct[i];
    if (!s->dm) { qs_raw(s->a, s->n, u, tg, k, cm); return; }
    qcx uc[256]; int tg2[4];
    for (int i = 0; i < (1 << k) * (1 << k); i++) uc[i] = q_conj(u[i]);
    for (int i = 0; i < k; i++) tg2[i] = tg[i] + s->n;
    qs_raw(s->a, 2 * s->n, u, tg, k, cm);
    qs_raw(s->a, 2 * s->n, uc, tg2, k, cm << s->n);
}
/* matrizes de um qubit pelo nome; par = parametros (angulos). 1 se o nome existe; *np = quantos parametros a porta usa */
static int qs_gate1(const char *nm, const double *par, qcx u[4], int *np) {
    static const double h = 0.70710678118654752440;
    *np = 0; u[0] = u[3] = 1; u[1] = u[2] = 0;
    if (!strcmp(nm, "i") || !strcmp(nm, "id")) return 1;
    if (!strcmp(nm, "x")) { u[0] = u[3] = 0; u[1] = u[2] = 1; return 1; }
    if (!strcmp(nm, "y")) { u[0] = u[3] = 0; u[1] = QCX(0, -1); u[2] = QCX(0, 1); return 1; }
    if (!strcmp(nm, "z")) { u[3] = -1; return 1; }
    if (!strcmp(nm, "h")) { u[0] = u[1] = u[2] = h; u[3] = -h; return 1; }
    if (!strcmp(nm, "s")) { u[3] = QCX(0, 1); return 1; }
    if (!strcmp(nm, "sdg")) { u[3] = QCX(0, -1); return 1; }
    if (!strcmp(nm, "t")) { u[3] = q_expi(Q_PI / 4); return 1; }
    if (!strcmp(nm, "tdg")) { u[3] = q_expi(-Q_PI / 4); return 1; }
    if (!strcmp(nm, "sx")) { u[0] = u[3] = QCX(0.5, 0.5); u[1] = u[2] = QCX(0.5, -0.5); return 1; }
    if (!strcmp(nm, "rx")) { *np = 1; u[0] = u[3] = cos(par[0] / 2); u[1] = u[2] = QCX(0, -sin(par[0] / 2)); return 1; }
    if (!strcmp(nm, "ry")) { *np = 1; u[0] = u[3] = cos(par[0] / 2); u[1] = -sin(par[0] / 2); u[2] = sin(par[0] / 2); return 1; }
    if (!strcmp(nm, "rz")) { *np = 1; u[0] = q_expi(-par[0] / 2); u[3] = q_expi(par[0] / 2); return 1; }
    if (!strcmp(nm, "p") || !strcmp(nm, "phase") || !strcmp(nm, "u1")) { *np = 1; u[3] = q_expi(par[0]); return 1; }
    if (!strcmp(nm, "u") || !strcmp(nm, "u3")) {
        *np = 3; const double c = cos(par[0] / 2), sn = sin(par[0] / 2);
        u[0] = c; u[1] = -q_expi(par[2]) * sn; u[2] = q_expi(par[1]) * sn; u[3] = q_expi(par[1] + par[2]) * c;
        return 1;
    }
    if (!strcmp(nm, "u2")) { *np = 2; u[0] = h; u[1] = -q_expi(par[1]) * h; u[2] = q_expi(par[0]) * h; u[3] = q_expi(par[0] + par[1]) * h; return 1; }
    return 0;
}
static void qs_g1(QState *s, const char *nm, int q) { qcx u[4]; int np; double par[3] = {0, 0, 0}; qs_gate1(nm, par, u, &np); qs_gate(s, u, &q, 1, NULL, 0); }
static void qs_cg1(QState *s, const char *nm, double angle, int c, int t) { qcx u[4]; int np; double par[3] = {angle, 0, 0}; qs_gate1(nm, par, u, &np); qs_gate(s, u, &t, 1, &c, 1); }
static void qs_swap(QState *s, int a, int b) { if (a == b) return; qs_cg1(s, "x", 0, a, b); qs_cg1(s, "x", 0, b, a); qs_cg1(s, "x", 0, a, b); }

/* ---- canais de ruido de um qubit (operadores de Kraus) ---- */
/* monta os operadores do canal; devolve quantos (0 = nome desconhecido). p fora de [0, 1] e cortado */
static int qs_kraus(const char *kind, double p, qcx k[4][4]) {
    if (p < 0) p = 0;
    if (p > 1) p = 1;
    memset(k, 0, sizeof(qcx) * 16);
    const double a = sqrt(1 - p), b = sqrt(p);
    if (!strcmp(kind, "bitflip") || !strcmp(kind, "phaseflip") || !strcmp(kind, "bitphaseflip")) {
        k[0][0] = k[0][3] = a;
        if (kind[0] == 'p') { k[1][0] = b; k[1][3] = -b; }
        else if (kind[3] == 'f') { k[1][1] = k[1][2] = b; }
        else { k[1][1] = QCX(0, -b); k[1][2] = QCX(0, b); }
        return 2;
    }
    if (!strcmp(kind, "depolarize") || !strcmp(kind, "depolarizing")) {      /* rho -> (1 - p) rho + p I/2 */
        const double c = sqrt(1 - 0.75 * p), d = sqrt(p / 4);
        k[0][0] = k[0][3] = c; k[1][1] = k[1][2] = d; k[2][1] = QCX(0, -d); k[2][2] = QCX(0, d); k[3][0] = d; k[3][3] = -d;
        return 4;
    }
    if (!strcmp(kind, "ampdamp") || !strcmp(kind, "amplitude_damping")) { k[0][0] = 1; k[0][3] = a; k[1][1] = b; return 2; }
    if (!strcmp(kind, "phasedamp") || !strcmp(kind, "phase_damping")) { k[0][0] = 1; k[0][3] = a; k[1][3] = b; return 2; }
    return 0;
}
/* aplica o canal: exato na matriz densidade; no vetor de estado sorteia um operador com a probabilidade certa (trajetoria) */
static void qs_channel(QState *s, qcx k[4][4], int nk, int q, QRng *rng) {
    if (s->dm) {
        qcx *orig = malloc(sizeof(qcx) * s->dim), *acc = calloc(s->dim, sizeof(qcx)), *cur = s->a;
        memcpy(orig, cur, sizeof(qcx) * s->dim);
        for (int j = 0; j < nk; j++) {
            memcpy(cur, orig, sizeof(qcx) * s->dim);
            qs_gate(s, k[j], &q, 1, NULL, 0);
            for (size_t i = 0; i < s->dim; i++) acc[i] += cur[i];
        }
        memcpy(cur, acc, sizeof(qcx) * s->dim);
        free(orig); free(acc);
        return;
    }
    qcx *tmp = malloc(sizeof(qcx) * s->dim); double r = q_rng_unit(rng), cum = 0;
    for (int j = 0; j < nk; j++) {
        memcpy(tmp, s->a, sizeof(qcx) * s->dim);
        qs_raw(tmp, s->n, k[j], &q, 1, 0);
        double pj = 0; for (size_t i = 0; i < s->dim; i++) pj += q_abs2(tmp[i]);
        cum += pj;
        if (r < cum || j == nk - 1) { const double f = pj > 0 ? 1 / sqrt(pj) : 0; for (size_t i = 0; i < s->dim; i++) s->a[i] = tmp[i] * f; break; }
    }
    free(tmp);
}

/* ---- probabilidades e medida ---- */
static double qs_prob_of(const QState *s, size_t basis) { return s->dm ? q_re(s->a[basis | (basis << s->n)]) : q_abs2(s->a[basis]); }
static double qs_prob1(const QState *s, int q) {
    const size_t n = (size_t)1 << s->n, bit = (size_t)1 << q; double p = 0;
    for (size_t i = 0; i < n; i++) if (i & bit) p += qs_prob_of(s, i);
    return p;
}
/* medida na base computacional. Vetor de estado: sorteia, colapsa e devolve o bit. Densidade: medida nao seletiva
 * (apaga as coerencias entre 0 e 1 do qubit) e devolve -1; *p1 recebe a probabilidade de 1 */
static int qs_measure(QState *s, int q, QRng *rng, double *p1) {
    const double p = qs_prob1(s, q); const size_t bit = (size_t)1 << q;
    if (p1) *p1 = p;
    if (s->dm) {
        const size_t n = (size_t)1 << s->n;
        for (size_t r = 0; r < n; r++) for (size_t c = 0; c < n; c++) if (((r ^ c) & bit)) s->a[r | (c << s->n)] = 0;
        return -1;
    }
    const int out = q_rng_unit(rng) < p; const double f = 1 / sqrt(out ? p : 1 - p);
    for (size_t i = 0; i < s->dim; i++) { if (((i & bit) != 0) == out) s->a[i] *= f; else s->a[i] = 0; }
    return out;
}
static void qs_reset(QState *s, int q, QRng *rng) {
    if (s->dm) { qcx k[4][4]; memset(k, 0, sizeof k); k[0][0] = 1; k[1][1] = 1; qs_channel(s, k, 2, q, rng); return; }
    if (qs_measure(s, q, rng, NULL)) qs_g1(s, "x", q);
}
/* sorteia um estado da base pela distribuicao atual (sem colapsar) */
static size_t qs_sample(const QState *s, QRng *rng) {
    const size_t n = (size_t)1 << s->n; double r = q_rng_unit(rng), cum = 0; size_t last = 0;
    for (size_t i = 0; i < n; i++) { const double p = qs_prob_of(s, i); if (p > 0) last = i; cum += p; if (r < cum) return i; }
    return last;
}
static void qs_bits(char *b, size_t v, int n) { for (int i = 0; i < n; i++) b[i] = (v >> (n - 1 - i)) & 1 ? '1' : '0'; b[n] = 0; }

/* ---- estado reduzido e medidas de emaranhamento ---- */
/* matriz densidade reduzida dos qubits keep[0..k-1] (keep[0] = bit menos significativo do indice reduzido) */
static QMat qs_reduced(const QState *s, const int *keep, int k) {
    const size_t n = (size_t)1 << s->n; const int m = 1 << k; QMat r = qm_new(m, m); size_t km = 0;
    for (int i = 0; i < k; i++) km |= (size_t)1 << keep[i];
    for (size_t x = 0; x < n; x++) {
        int sx = 0; for (int i = 0; i < k; i++) if ((x >> keep[i]) & 1) sx |= 1 << i;
        for (int j = 0; j < m; j++) {
            size_t y = x & ~km; for (int i = 0; i < k; i++) if ((j >> i) & 1) y |= (size_t)1 << keep[i];
            QM(r, sx, j) += s->dm ? s->a[x | (y << s->n)] : s->a[x] * q_conj(s->a[y]);
        }
    }
    return r;
}
/* entropia de von Neumann em bits */
static double qm_entropy(const QMat *rho) {
    double *w = malloc(sizeof(double) * (size_t)rho->r), h = 0; QMat v;
    qm_eigh(rho, w, &v);
    for (int i = 0; i < rho->r; i++) if (w[i] > 1e-14) h -= w[i] * log2(w[i]);
    free(w); qm_free(&v);
    return h;
}
static double qm_purity(const QMat *rho) { double p = 0; for (int i = 0; i < rho->r * rho->c; i++) p += q_abs2(rho->a[i]); return p; }
/* concorrencia de Wootters de um estado de dois qubits (0 = separavel, 1 = maximamente emaranhado) */
static double qm_concurrence(const QMat *rho) {
    double w[4], l[4]; QMat v, sq = qm_new(4, 4), til = qm_new(4, 4);
    qm_eigh(rho, w, &v);
    for (int k = 0; k < 4; k++) { const double r = w[k] > 0 ? sqrt(w[k]) : 0; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) QM(sq, i, j) += r * QM(v, i, k) * q_conj(QM(v, j, k)); }
    /* rho~ = (Y x Y) rho* (Y x Y); (Y x Y) e antidiagonal com sinais (-1, 1, 1, -1) */
    static const double sg[4] = {-1, 1, 1, -1};
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) QM(til, i, j) = sg[i] * sg[j] * q_conj(QM(*rho, 3 - i, 3 - j));
    QMat t1 = qm_mul(&sq, &til), R = qm_mul(&t1, &sq), v2;
    qm_eigh(&R, l, &v2);
    for (int i = 0; i < 4; i++) l[i] = l[i] > 0 ? sqrt(l[i]) : 0;
    const double c = l[3] - l[2] - l[1] - l[0];
    qm_free(&v); qm_free(&sq); qm_free(&til); qm_free(&t1); qm_free(&R); qm_free(&v2);
    return c > 0 ? c : 0;
}
/* valor esperado de um produto de Paulis, texto com n letras I X Y Z (a primeira letra e o qubit n-1) */
static double qs_expect_pauli(const QState *s, const char *ps) {
    QState t; qs_copy(&t, s); t.dm = 0;                          /* nos dois modos a porta entra so do lado da linha */
    const int nb = s->dm ? 2 * s->n : s->n;
    for (int i = 0; i < s->n; i++) {
        const char c = (char)tolower((unsigned char)ps[s->n - 1 - i]); char nm[2] = {c, 0}; qcx u[4]; int np; double par[3] = {0};
        if (c == 'i') continue;
        qs_gate1(nm, par, u, &np); qs_raw(t.a, nb, u, &i, 1, 0);
    }
    qcx e = 0; const size_t n = (size_t)1 << s->n;
    if (s->dm) for (size_t i = 0; i < n; i++) e += t.a[i | (i << s->n)];
    else for (size_t i = 0; i < n; i++) e += q_conj(s->a[i]) * t.a[i];
    qs_free(&t);
    return q_re(e);
}

/* ---- transformada de Fourier quantica nos qubits lo .. lo+m-1 (lo = menos significativo) ----
 * QFT|x> = 2^(-m/2) soma_y exp(2 pi i x y / 2^m) |y>; inverse = 1 aplica a adjunta */
static void qs_qft(QState *s, int lo, int m, int inverse) {
    if (!inverse) {
        for (int j = m - 1; j >= 0; j--) { qs_g1(s, "h", lo + j); for (int k = j - 1; k >= 0; k--) qs_cg1(s, "p", Q_PI / (double)((size_t)1 << (j - k)), lo + k, lo + j); }
        for (int j = 0; j < m / 2; j++) qs_swap(s, lo + j, lo + m - 1 - j);
    } else {
        for (int j = 0; j < m / 2; j++) qs_swap(s, lo + j, lo + m - 1 - j);
        for (int j = 0; j < m; j++) { for (int k = 0; k < j; k++) qs_cg1(s, "p", -Q_PI / (double)((size_t)1 << (j - k)), lo + k, lo + j); qs_g1(s, "h", lo + j); }
    }
}
/* Z com varios controles: troca o sinal da amplitude onde todos os bits da mascara valem 1 */
static void qs_mcz(QState *s, const int *q, int k) { qcx z[4] = {1, 0, 0, -1}; qs_gate(s, z, &q[k - 1], 1, q, k - 1); }

/* ---- linguagem de circuitos ----
 * Instrucoes separadas por ; ou quebra de linha: "h 0; cx 0 1; rz(pi/4) 2; measure 0 1; if c0 x 2".
 * Portas: i x y z h s sdg t tdg sx rx(a) ry(a) rz(a) p(a) u(t,f,l) u2(f,l); prefixo c = um controle (cx cy cz ch cs ct cp(a)
 * crx(a) cry(a) crz(a) cu(t,f,l)); ccx/toffoli ccz; mcx mcz mcp(a) (todos menos o ultimo sao controles); swap iswap cswap/fredkin;
 * rxx(a) ryy(a) rzz(a); qft/iqft q...; measure [q...] [-> cK]; reset q; barrier. Ruido: bitflip(p) phaseflip(p)
 * bitphaseflip(p) depolarize(p) ampdamp(g) phasedamp(g) q. "if cK <porta>" usa o bit classico K (na matriz densidade vira
 * controle pelo qubit K, valido enquanto o qubit nao muda depois da medida). */
typedef struct {
    QState st; QRng *rng; int cbit[64], cset[64]; double cp1[64];
    const char *noise; double noise_p;          /* ruido aplicado depois de cada porta, nos qubits dela */
    int stochastic, ngates;                     /* stochastic: o circuito tem medida, reset ou ruido */
    char err[400];
} QRun;
static int qr_qubit(QRun *r, const char *tok, int *q) {
    while (*tok == 'q' || *tok == '[') tok++;
    char *e; const long v = strtol(tok, &e, 10);
    if (e == tok || (*e && *e != ']') || v < 0 || v >= r->st.n) { if (!r->err[0]) snprintf(r->err, sizeof r->err, "bad qubit \"%.20s\" (the circuit has qubits 0 to %d)", tok, r->st.n - 1); return 0; }
    *q = (int)v;
    return 1;
}
static void qr_noise(QRun *r, const int *qs, int n) {
    if (!r->noise || r->noise_p <= 0) return;
    qcx k[4][4]; const int nk = qs_kraus(r->noise, r->noise_p, k);
    for (int i = 0; i < n && nk; i++) qs_channel(&r->st, k, nk, qs[i], r->rng);
}
/* executa uma instrucao ja separada; 0 se falhar (mensagem em r->err). dry = 1 so confere a sintaxe e conta */
static int qr_stmt(QRun *r, char *stmt, int dry) {
    char *tok[40]; int nt = 0; double par[3] = {0, 0, 0}; int npar = 0; char name[24];
    #define QR_FAIL(...) do { if (!r->err[0]) snprintf(r->err, sizeof r->err, __VA_ARGS__); return 0; } while (0)
    /* o nome pode trazer parametros entre parenteses, com espacos e virgulas dentro */
    while (*stmt && isspace((unsigned char)*stmt)) stmt++;
    if (!*stmt || *stmt == '#' || !strncmp(stmt, "//", 2)) return 1;
    int condbit = -1;
    if (!strncmp(stmt, "if", 2) && (isspace((unsigned char)stmt[2]) || stmt[2] == '(')) {
        stmt += 2; while (*stmt && (isspace((unsigned char)*stmt) || *stmt == '(' || *stmt == 'c' || *stmt == '[')) stmt++;
        char *e; condbit = (int)strtol(stmt, &e, 10);
        if (e == stmt || condbit < 0 || condbit >= 64) QR_FAIL("bad condition: write \"if c0 x 2\"");
        stmt = e; while (*stmt && (*stmt == ']' || *stmt == ')' || *stmt == '=' || *stmt == '1' || isspace((unsigned char)*stmt))) stmt++;
    }
    size_t nl = strcspn(stmt, " \t(,");
    if (nl >= sizeof name) QR_FAIL("unknown gate \"%.20s\"", stmt);
    for (size_t i = 0; i < nl; i++) name[i] = (char)tolower((unsigned char)stmt[i]);
    name[nl] = 0; stmt += nl;
    while (*stmt && isspace((unsigned char)*stmt)) stmt++;
    if (*stmt == '(') {
        char *close = strrchr(stmt, ')');
        if (!close) QR_FAIL("missing ) in the parameters of %s", name);
        *close = 0;
        char *p = stmt + 1;
        while (p && *p && npar < 3) {
            int depth = 0; char *c = p;
            for (; *c; c++) { if (*c == '(') depth++; else if (*c == ')') depth--; else if (*c == ',' && depth == 0) break; }
            const int more = *c == ','; *c = 0;
            int ok; par[npar++] = q_eval_real(p, &ok);
            if (!ok) QR_FAIL("bad parameter \"%.30s\" for %s", p, name);
            p = more ? c + 1 : NULL;
        }
        stmt = close + 1;
    }
    for (char *t = strtok(stmt, " \t,"); t && nt < 40; t = strtok(NULL, " \t,")) tok[nt++] = t;
    int q[40], nq = 0, arrow = -1;
    for (int i = 0; i < nt; i++) {
        if (!strcmp(tok[i], "->")) { if (i + 1 < nt) { const char *c = tok[i + 1]; while (*c == 'c' || *c == '[') c++; arrow = atoi(c); } break; }
        if (!strcmp(tok[i], "all")) { for (int k = 0; k < r->st.n; k++) q[nq++] = k; continue; }
        if (!qr_qubit(r, tok[i], &q[nq])) return 0;
        nq++;
    }
    for (int i = 0; i < nq; i++) for (int j = i + 1; j < nq; j++) if (q[i] == q[j] && strcmp(name, "measure")) QR_FAIL("%s uses qubit %d twice", name, q[i]);
    if (!strcmp(name, "barrier")) return 1;
    QState *s = &r->st;
    /* condicao classica: no vetor de estado olha o bit medido; na densidade vira controle quantico */
    int cc[40], ncc = 0;
    if (condbit >= 0) {
        if (!dry && !s->dm) { if (!r->cset[condbit]) QR_FAIL("if c%d: that bit was not measured yet", condbit); if (!r->cbit[condbit]) return 1; }
        if (s->dm) { if (condbit >= s->n) QR_FAIL("if c%d: in density mode the bit must be the index of a measured qubit", condbit); cc[ncc++] = condbit; }
    }
    if (!strcmp(name, "measure")) {
        r->stochastic = 1;
        if (!nq) for (int k = 0; k < s->n; k++) q[nq++] = k;
        if (dry) return 1;
        for (int i = 0; i < nq; i++) {
            const int cb = (arrow >= 0 && nq == 1) ? arrow : q[i]; double p1;
            const int b = qs_measure(s, q[i], r->rng, &p1);
            if (cb >= 0 && cb < 64) { r->cbit[cb] = b; r->cset[cb] = 1; r->cp1[cb] = p1; }
        }
        return 1;
    }
    if (!strcmp(name, "reset")) { r->stochastic = 1; if (nq < 1) QR_FAIL("reset needs a qubit"); if (!dry) for (int i = 0; i < nq; i++) qs_reset(s, q[i], r->rng); return 1; }
    {   qcx k[4][4]; const int nk = qs_kraus(name, par[0], k);
        if (nk) { r->stochastic = 1; if (nq < 1) QR_FAIL("%s(p) needs a qubit", name); if (npar < 1) QR_FAIL("%s needs the probability: %s(0.1) 0", name, name); if (!dry) for (int i = 0; i < nq; i++) qs_channel(s, k, nk, q[i], r->rng); return 1; }
    }
    if (!strcmp(name, "qft") || !strcmp(name, "iqft")) {
        if (!nq) for (int k = 0; k < s->n; k++) q[nq++] = k;
        for (int i = 1; i < nq; i++) if (q[i] != q[0] + i) QR_FAIL("%s needs consecutive qubits in increasing order (qft 0 1 2)", name);
        if (condbit >= 0) QR_FAIL("%s cannot be conditional", name);
        r->ngates += nq * nq;
        if (!dry) qs_qft(s, q[0], nq, name[0] == 'i');
        return 1;
    }
    /* portas: descobre a matriz base, quantos alvos e quantos controles */
    qcx u[16]; int ntg = 1, nct = 0, np = 0; const char *base = name;
    if (!strcmp(name, "cnot")) base = "cx";
    if (!strcmp(name, "toffoli")) base = "ccx";
    if (!strcmp(name, "fredkin")) base = "cswap";
    if (!strcmp(base, "swap") || !strcmp(base, "cswap") || !strcmp(base, "iswap") || !strcmp(base, "rxx") || !strcmp(base, "ryy") || !strcmp(base, "rzz")) {
        ntg = 2; nct = base[0] == 'c'; memset(u, 0, sizeof u);
        if (strstr(base, "swap")) { u[0] = u[15] = 1; if (base[0] == 'i') { u[6] = u[9] = QCX(0, 1); } else u[6] = u[9] = 1; }
        else {
            np = 1; const double c = cos(par[0] / 2), sn = sin(par[0] / 2);
            if (base[1] == 'z') { u[0] = u[15] = q_expi(-par[0] / 2); u[5] = u[10] = q_expi(par[0] / 2); }
            else { u[0] = u[5] = u[10] = u[15] = c; const qcx o = QCX(0, -sn); u[3] = u[12] = base[1] == 'x' ? o : -o; u[6] = u[9] = o; }
        }
    } else {
        const char *g = base;
        if (!strncmp(g, "mc", 2) && qs_gate1(g + 2, par, u, &np)) nct = nq - 1;
        else if (!strncmp(g, "cc", 2) && qs_gate1(g + 2, par, u, &np)) nct = 2;
        else if (qs_gate1(g, par, u, &np)) nct = 0;
        else if (g[0] == 'c' && qs_gate1(g + 1, par, u, &np)) nct = 1;
        else QR_FAIL("unknown gate \"%s\" (gates: x y z h s sdg t tdg sx rx ry rz p u u2, cx cy cz ch cp crx cry crz cu, ccx ccz, mcx mcz mcp, swap iswap cswap, rxx ryy rzz, qft iqft, measure, reset, bitflip phaseflip bitphaseflip depolarize ampdamp phasedamp)", name);
        if (nct < 0) nct = 0;
    }
    if (npar < np) QR_FAIL("%s needs %d parameter%s, for example %s(pi/2)", name, np, np == 1 ? "" : "s", name);
    if (nct == 0 && ntg == 1 && nq > 1) {                         /* porta de um qubit em varios: h 0 1 2 */
        r->ngates += nq;
        if (!dry) for (int i = 0; i < nq; i++) { qs_gate(s, u, &q[i], 1, cc, ncc); qr_noise(r, &q[i], 1); }
        return 1;
    }
    if (nq != nct + ntg) QR_FAIL("%s needs %d qubit%s, got %d", name, nct + ntg, nct + ntg == 1 ? "" : "s", nq);
    r->ngates++;
    if (dry) return 1;
    for (int i = 0; i < nct; i++) cc[ncc++] = q[i];
    qs_gate(s, u, q + nct, ntg, cc, ncc);
    qr_noise(r, q, nq);
    return 1;
    #undef QR_FAIL
}
/* executa o programa inteiro; 0 se falhar */
static int qr_run(QRun *r, const char *prog, int dry) {
    char *copy = strdup(prog), *p = copy; int ok = 1;
    while (ok && p && *p) {
        char *e = p + strcspn(p, ";\n"); const int more = *e != 0; *e = 0;
        ok = qr_stmt(r, p, dry);
        p = more ? e + 1 : NULL;
    }
    free(copy);
    return ok;
}

/* ---- codigos de correcao de erros por estabilizadores ----
 * Cada codigo e dado pelos geradores do estabilizador e por um operador logico L. Os dois estados da base do espaco do codigo
 * sao |0_L> = projecao de |0...0> e |1_L> = L |0_L> (L e escolhido para que sejam ortogonais; os rotulos 0 e 1 sao so os
 * desta base, nao necessariamente os da convencao de cada artigo). A sindrome de um erro e o padrao de geradores com que ele anticomuta; a tabela de correcao e
 * montada com os erros de um qubit que o codigo trata. */
typedef struct { const char *name, *desc; int n; const char *gen[8]; const char *logical; const char *errs; } QCode;
static const QCode Q_CODES[] = {
    {"bitflip3", "3-qubit repetition code, corrects one X error", 3, {"ZZI", "IZZ"}, "XXX", "X"},
    {"phaseflip3", "3-qubit repetition code in the X basis, corrects one Z error", 3, {"XXI", "IXX"}, "XII", "Z"},
    {"five", "[[5,1,3]] perfect code, corrects any single-qubit error", 5, {"XZZXI", "IXZZX", "XIXZZ", "ZXIXZ"}, "XXXXX", "XYZ"},
    {"steane7", "[[7,1,3]] Steane code (CSS), corrects any single-qubit error", 7, {"IIIXXXX", "IXXIIXX", "XIXIXIX", "IIIZZZZ", "IZZIIZZ", "ZIZIZIZ"}, "XXXXXXX", "XYZ"},
    {"shor9", "[[9,1,3]] Shor code, corrects any single-qubit error", 9, {"ZZIIIIIII", "IZZIIIIII", "IIIZZIIII", "IIIIZZIII", "IIIIIIZZI", "IIIIIIIZZ", "XXXXXXIII", "IIIXXXXXX"}, "XXXXXXXXX", "XYZ"},
};
#define Q_NCODES ((int)(sizeof Q_CODES / sizeof Q_CODES[0]))
/* aplica o produto de Paulis ps (letra i age no qubit i) a um vetor de n qubits */
static void qc_pauli(qcx *a, int n, const char *ps) {
    for (int i = 0; i < n; i++) {
        const char c = (char)tolower((unsigned char)ps[i]); char nm[2] = {c, 0}; qcx u[4]; int np; double par[3] = {0};
        if (c == 'i') continue;
        qs_gate1(nm, par, u, &np); qs_raw(a, n, u, &i, 1, 0);
    }
}
static int qc_anticommute(const char *a, const char *b, int n) { int k = 0; for (int i = 0; i < n; i++) if (a[i] != 'I' && b[i] != 'I' && a[i] != b[i]) k++; return k & 1; }
static int qc_ngen(const QCode *c) { int g = 0; while (g < 8 && c->gen[g]) g++; return g; }
/* estados logicos: l0 e l1 com 2^n amplitudes cada */
static void qc_logical(const QCode *c, qcx *l0, qcx *l1) {
    const size_t dim = (size_t)1 << c->n; qcx *t = malloc(sizeof(qcx) * dim);
    memset(l0, 0, sizeof(qcx) * dim); l0[0] = 1;
    for (int g = 0; g < qc_ngen(c); g++) { memcpy(t, l0, sizeof(qcx) * dim); qc_pauli(t, c->n, c->gen[g]); for (size_t i = 0; i < dim; i++) l0[i] = 0.5 * (l0[i] + t[i]); }
    double nrm = 0; for (size_t i = 0; i < dim; i++) nrm += q_abs2(l0[i]);
    nrm = 1 / sqrt(nrm); for (size_t i = 0; i < dim; i++) l0[i] *= nrm;
    memcpy(l1, l0, sizeof(qcx) * dim); qc_pauli(l1, c->n, c->logical);
    free(t);
}
/* sindrome do estado: bit g = 1 se o valor esperado do gerador g e negativo */
static int qc_syndrome(const QCode *c, const qcx *a) {
    const size_t dim = (size_t)1 << c->n; qcx *t = malloc(sizeof(qcx) * dim); int syn = 0;
    for (int g = 0; g < qc_ngen(c); g++) {
        memcpy(t, a, sizeof(qcx) * dim); qc_pauli(t, c->n, c->gen[g]);
        qcx e = 0; for (size_t i = 0; i < dim; i++) e += q_conj(a[i]) * t[i];
        if (q_re(e) < 0) syn |= 1 << g;
    }
    free(t);
    return syn;
}
/* correcao para a sindrome: o primeiro erro de um qubit (dos tipos que o codigo trata) com essa sindrome; 0 se nenhum */
static int qc_correction(const QCode *c, int syn, char *ps) {
    memset(ps, 'I', (size_t)c->n); ps[c->n] = 0;
    if (!syn) return 1;
    for (int q = 0; q < c->n; q++) for (const char *e = c->errs; *e; e++) {
        ps[q] = *e;
        int s2 = 0; for (int g = 0; g < qc_ngen(c); g++) if (qc_anticommute(ps, c->gen[g], c->n)) s2 |= 1 << g;
        if (s2 == syn) return 1;
        ps[q] = 'I';
    }
    return 0;
}
/* codifica alfa|0_L> + beta|1_L>, aplica o erro (produto de Paulis), mede a sindrome, corrige; devolve a fidelidade final */
static double qc_cycle(const QCode *c, const qcx *l0, const qcx *l1, qcx alpha, qcx beta, const char *err, int *syn_out, char *corr) {
    const size_t dim = (size_t)1 << c->n; qcx *a = malloc(sizeof(qcx) * dim);
    for (size_t i = 0; i < dim; i++) a[i] = alpha * l0[i] + beta * l1[i];
    qc_pauli(a, c->n, err);
    const int syn = qc_syndrome(c, a); char cp[16];
    qc_correction(c, syn, cp); qc_pauli(a, c->n, cp);
    qcx ov = 0; for (size_t i = 0; i < dim; i++) ov += q_conj(alpha * l0[i] + beta * l1[i]) * a[i];
    free(a);
    if (syn_out) *syn_out = syn;
    if (corr) strcpy(corr, cp);
    return q_abs2(ov);
}
/* |<0_L|1_L>|: tem de ser 0 para a base logica valer */
static double qc_overlap(const QCode *c, const qcx *l0, const qcx *l1) { qcx ov = 0; for (size_t i = 0; i < ((size_t)1 << c->n); i++) ov += q_conj(l0[i]) * l1[i]; return q_abs(ov); }
