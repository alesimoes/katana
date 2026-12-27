/* ---------- compute/phys_pauli.c: somas de Pauli, vetor de estado e leitura de circuitos ----------
 * Convencao em toda a ferramenta: o qubit 0 e o primeiro caractere de um texto ("XZI" = X no qubit 0) e o bit 0 do indice. */
typedef struct { uint64_t x, z; double c; } PhPauli;   /* Y tem os dois bits; o operador e i^{nY} X^x Z^z */
typedef struct { PhPauli *t; int n, nq; } PhSum;
static inline int ph_pop(uint64_t x) { return __builtin_popcountll(x); }
static PhPauli ph_pauli(Ph *p, const char *s, double c, int *nq, int max) {      /* "XZIY" ou "X0 Z3" */
    PhPauli r = {0, 0, c}; int sparse = 0; for (const char *q = s; *q; q++) if (isdigit((unsigned char)*q)) sparse = 1;
    int i = 0;
    for (const char *q = s; *q;) {
        if (isspace((unsigned char)*q) || *q == '*' || *q == '_') { q++; continue; }
        const char ch = (char)toupper((unsigned char)*q++); int k = i;
        if (!strchr("IXYZ", ch)) ph_fail(p, "'%.60s' is not a Pauli string (use I, X, Y, Z: \"XZI\", or \"X0 Z2\")", s);
        if (sparse) { if (!isdigit((unsigned char)*q)) { if (ch == 'I') continue; ph_fail(p, "'%.60s': each letter needs its qubit number", s); } char *e; const long v = strtol(q, &e, 10); q = e; k = v < 0 || v > 100000 ? max : (int)v; }
        if (k >= max) ph_fail(p, "'%.60s' uses more than %d qubits", s, max);
        if (sparse && ((r.x | r.z) >> k & 1)) ph_fail(p, "'%.60s' repeats qubit %d", s, k);
        if (ch == 'X' || ch == 'Y') r.x |= 1ull << k;
        if (ch == 'Z' || ch == 'Y') r.z |= 1ull << k;
        i++; if (k + 1 > *nq) *nq = k + 1;
    }
    return r;
}
static void ph_ptext(char *o, PhPauli a, int n) { for (int i = 0; i < n; i++) o[i] = "IXZY"[(a.x >> i & 1) | (a.z >> i & 1) << 1]; o[n] = 0; }
/* {"ZZ": -1, "XI": 0.5} ou [["ZZ", -1], ...] ou [{"pauli": , "coef": }] */
static PhSum ph_sum(Ph *p, PhV v, int max, const char *what) {
    PhSum s = {0}; s.nq = 0;
    if (v.a < v.z && *v.a == '{') {
        char **k; PhV *w; s.n = ph_pairs(p, v, &k, &w); s.t = PH_NEW(p, PhPauli, s.n + 1);
        for (int i = 0; i < s.n; i++) s.t[i] = ph_pauli(p, k[i], ph_dbl(p, w[i], k[i]), &s.nq, max);
    } else {
        PhV *it = ph_items(p, v, &s.n, what); s.t = PH_NEW(p, PhPauli, s.n + 1);
        for (int i = 0; i < s.n; i++) {
            PhV a, b;
            if (*it[i].a == '[') { int m; PhV *q = ph_items(p, it[i], &m, what); if (m != 2) ph_fail(p, "%s items are [\"ZZ\", coefficient]", what); a = q[0]; b = q[1]; if (*a.a != '"') { const PhV t = a; a = b; b = t; } }
            else if (!ph_get(it[i], "pauli", &a) || !ph_get(it[i], "coef", &b)) ph_fail(p, "%s items are [\"ZZ\", coefficient] or {pauli, coef}", what);
            s.t[i] = ph_pauli(p, ph_text(p, a), ph_dbl(p, b, what), &s.nq, max);
        }
    }
    if (!s.n) ph_fail(p, "%s is empty", what);
    if (!s.nq) s.nq = 1;
    return s;
}
static inline PhC ph_ipow(int k) { k &= 3; return k == 0 ? PH_C(1, 0) : k == 1 ? PH_C(0, 1) : k == 2 ? PH_C(-1, 0) : PH_C(0, -1); }
static void ph_padd(PhPauli P, PhC c, size_t N, const PhC *a, PhC *o) {      /* o += c P a */
    c *= ph_ipow(ph_pop(P.x & P.z));
    for (size_t b = 0; b < N; b++) { const PhC t = c * a[b]; if (ph_pop(b & P.z) & 1) o[b ^ P.x] -= t; else o[b ^ P.x] += t; }
}
static PhC ph_pexp(PhPauli P, size_t N, const PhC *l, const PhC *a) {      /* <l|P|a> */
    PhC s = 0; for (size_t b = 0; b < N; b++) { const PhC t = ph_conj(l[b ^ P.x]) * a[b]; if (ph_pop(b & P.z) & 1) s -= t; else s += t; }
    return s * ph_ipow(ph_pop(P.x & P.z));
}
static void ph_prot(PhPauli P, double th, size_t N, PhC *a) {      /* a = exp(-i th/2 P) a */
    const double c = cos(th / 2), s = sin(th / 2);
    if (!P.x) { const PhC m = PH_C(c, -s), q = PH_C(c, s); for (size_t b = 0; b < N; b++) a[b] *= ph_pop(b & P.z) & 1 ? q : m; return; }
    const PhC f = PH_C(0, -s) * ph_ipow(ph_pop(P.x & P.z)); const uint64_t lo = P.x & -P.x;
    for (size_t b = 0; b < N; b++) if (!(b & lo)) {
        const size_t d = b ^ P.x; const PhC u = a[b], v = a[d], fu = ph_pop(b & P.z) & 1 ? -f : f, fv = ph_pop(d & P.z) & 1 ? -f : f;
        a[b] = c * u + fv * v; a[d] = c * v + fu * u;
    }
}
/* menor autovalor exato de uma soma de Paulis (forma real 2N da matriz hermitiana) */
typedef struct { const PhSum *h; size_t N; const PhC *tmpl; } PhSumCtx;
static void ph_sum_apply(void *c, const double *x, double *y) {      /* vetor intercalado re, im */
    const PhSumCtx *s = (const PhSumCtx *)c; for (int i = 0; i < s->h->n; i++) ph_padd(s->h->t[i], s->h->t[i].c, s->N, (const PhC *)x, (PhC *)y);
}
static double ph_sum_ground(Ph *p, const PhSum *h, int nq) {
    PhBlk *mk = ph_mark(p); const size_t N = (size_t)1 << nq; PhSumCtx c = {h, N, NULL}; double w[1], *v = PH_NEW(p, double, 2 * N);
    ph_lanczos(p, 2 * N, ph_sum_apply, &c, 1, w, v, NULL, 50, 1e-11, 60);
    ph_release(p, mk); return w[0];
}
static double ph_energy(const PhSum *h, size_t N, const PhC *a, PhC *ha) {      /* <H>, e H a em ha */
    memset(ha, 0, N * sizeof *ha); for (int i = 0; i < h->n; i++) ph_padd(h->t[i], h->t[i].c, N, a, ha);
    double e = 0; for (size_t b = 0; b < N; b++) e += __real__ a[b] * __real__ ha[b] + __imag__ a[b] * __imag__ ha[b];
    return e;
}
static void ph_bits(char *o, uint64_t b, int n) { for (int i = 0; i < n; i++) o[i] = (char)('0' + (b >> i & 1)); o[n] = 0; }
/* os estados mais provaveis */
static void ph_top(Ph *p, const PhC *a, size_t N, int nq, int k) {
    double last = 2; size_t li = 0; char s[70];
    for (int r = 0; r < k; r++) {
        double best = -1; size_t bi = 0;
        for (size_t b = 0; b < N; b++) { const double q = ph_abs2(a[b]); if ((q < last || (q == last && b > li)) && q > best) { best = q; bi = b; } }
        if (best < 1e-6) break;
        ph_bits(s, bi, nq); ph_p(p, "%s|%s> %.6f", r ? ", " : "", s, best); last = best; li = bi;
    }
    ph_p(p, "\n");
}

/* ---------- circuitos em texto: "H 0", "CX 0 1", "RZ(pi/4) 2", "M 0 1" ---------- */
enum { PG_H, PG_S, PG_SDG, PG_X, PG_Y, PG_Z, PG_CX, PG_CY, PG_CZ, PG_SWAP, PG_M, PG_R, PG_T, PG_TDG, PG_RX, PG_RY, PG_RZ, PG_RZZ, PG_P, PG_CP, PG_SX };
static const struct { const char *n; int op, nq, np; } PG_TAB[] = {
    {"H", PG_H, 1, 0}, {"S", PG_S, 1, 0}, {"SDG", PG_SDG, 1, 0}, {"X", PG_X, 1, 0}, {"Y", PG_Y, 1, 0}, {"Z", PG_Z, 1, 0}, {"CX", PG_CX, 2, 0}, {"CNOT", PG_CX, 2, 0}, {"CY", PG_CY, 2, 0},
    {"CZ", PG_CZ, 2, 0}, {"SWAP", PG_SWAP, 2, 0}, {"M", PG_M, 1, 0}, {"MEASURE", PG_M, 1, 0}, {"R", PG_R, 1, 0}, {"RESET", PG_R, 1, 0}, {"T", PG_T, 1, 0}, {"TDG", PG_TDG, 1, 0}, {"SX", PG_SX, 1, 0},
    {"RX", PG_RX, 1, 1}, {"RY", PG_RY, 1, 1}, {"RZ", PG_RZ, 1, 1}, {"P", PG_P, 1, 1}, {"RZZ", PG_RZZ, 2, 1}, {"CP", PG_CP, 2, 1},
};
typedef struct { int op, a, b; double th; } PhGate;
static PhGate *ph_circuit(Ph *p, int *ng, int *nq, int max) {
    PhV v; if (!ph_get(p->in, "circuit", &v)) ph_fail(p, "missing \"circuit\" ([\"H 0\", \"CX 0 1\", ...])");
    char *txt; 
    if (*v.a == '[') {
        int n; PhV *it = ph_items(p, v, &n, "circuit"); size_t l = 1; for (int i = 0; i < n; i++) l += (size_t)(it[i].z - it[i].a) + 1;
        txt = PH_NEW(p, char, l); size_t o = 0;
        for (int i = 0; i < n; i++) { const char *t = ph_text(p, it[i]); const size_t k = strlen(t); memcpy(txt + o, t, k); o += k; txt[o++] = ';'; }
    } else txt = ph_text(p, v);
    int cap = 1; for (const char *q = txt; *q; q++) cap += isspace((unsigned char)*q) || *q == ';' || *q == ',';
    PhGate *g = PH_NEW(p, PhGate, cap + 1); int n = 0; *nq = 0;
    for (char *q = txt; *q;) {
        while (isspace((unsigned char)*q) || *q == ';') q++;
        if (!*q) break;
        if (*q == '#') { while (*q && *q != '\n') q++; continue; }
        const char *b = q; char nm[16]; size_t l = 0; while (isalpha((unsigned char)*q)) { if (l < 15) nm[l++] = (char)toupper((unsigned char)*q); q++; }
        nm[l] = 0; int k = -1; for (size_t i = 0; i < sizeof PG_TAB / sizeof *PG_TAB; i++) if (!strcmp(PG_TAB[i].n, nm)) k = (int)i;
        if (k < 0) ph_fail(p, "unknown gate at '%.30s' (H S SDG T TDG SX X Y Z CX CY CZ SWAP RX RY RZ P RZZ CP M R)", b);
        double th = 0;
        while (*q == ' ') q++;
        if (*q == '(') {
            int d = 0; char *s = q; do { if (*q == '(') d++; else if (*q == ')') d--; q++; } while (*q && d);
            const char sv = *q; *q = 0; const PhExpr e = ph_compile(p, s, NULL, 0, NULL, NULL, 0); *q = sv; th = ph_check(p, ph_eval(&e, NULL), "the gate angle");
        } else if (PG_TAB[k].np) ph_fail(p, "gate %s needs its angle: \"%s(pi/4) 0\"", nm, nm);
        int qs[2], nqs = 0, any = 0;
        for (;;) {
            while (*q == ' ' || *q == ',' || *q == '\t') q++;
            if (!isdigit((unsigned char)*q)) break;
            char *e; const long x = strtol(q, &e, 10); q = e;
            if (x < 0 || x >= max) ph_fail(p, "qubit %ld: this simulation takes qubits 0 to %d", x, max - 1);
            if (x + 1 > *nq) *nq = (int)x + 1;
            qs[nqs++] = (int)x; any = 1;
            if (nqs == PG_TAB[k].nq) { if (nqs == 2 && qs[0] == qs[1]) ph_fail(p, "gate %s on the same qubit twice", nm); if (n >= cap) ph_fail(p, "circuit too long"); g[n++] = (PhGate){PG_TAB[k].op, qs[0], nqs == 2 ? qs[1] : -1, th}; nqs = 0; }
        }
        if (!any || nqs) ph_fail(p, "gate %s at '%.30s' needs %d qubit number(s)", nm, b, PG_TAB[k].nq);
        while (*q == '\r') q++;
        if (*q && *q != ';' && *q != '\n' && *q != '#') ph_fail(p, "cannot read the circuit near '%.30s'", q);
    }
    const int want = ph_int(p, "qubits", *nq ? *nq : 1, 1, max); if (want < *nq) ph_fail(p, "\"qubits\" is %d but the circuit uses qubit %d", want, *nq - 1);
    *nq = want; *ng = n; return g;
}
static int ph_gate_mat(int op, double th, PhC *m) {      /* matriz 2x2 (1 qubit) ou 4x4 em |b a> com a = bit baixo; devolve a dimensao */
    const double r = sqrt(0.5), c = cos(th / 2), s = sin(th / 2); const PhC i = PH_C(0, 1);
    memset(m, 0, 16 * sizeof *m);
#define PG_1(a, b, x, y) (m[0] = (a), m[1] = (b), m[2] = (x), m[3] = (y), 2)
    switch (op) {
        case PG_H: return PG_1(r, r, r, -r);
        case PG_S: return PG_1(1, 0, 0, i);
        case PG_SDG: return PG_1(1, 0, 0, -i);
        case PG_T: return PG_1(1, 0, 0, PH_C(r, r));
        case PG_TDG: return PG_1(1, 0, 0, PH_C(r, -r));
        case PG_X: return PG_1(0, 1, 1, 0);
        case PG_Y: return PG_1(0, -i, i, 0);
        case PG_Z: return PG_1(1, 0, 0, -1);
        case PG_SX: return PG_1(PH_C(.5, .5), PH_C(.5, -.5), PH_C(.5, -.5), PH_C(.5, .5));
        case PG_RX: return PG_1(c, -i * s, -i * s, c);
        case PG_RY: return PG_1(c, -s, s, c);
        case PG_RZ: return PG_1(PH_C(c, -s), 0, 0, PH_C(c, s));
        case PG_P: return PG_1(1, 0, 0, PH_C(cos(th), sin(th)));
        case PG_CX: m[0] = m[2 * 4 + 2] = m[1 * 4 + 3] = m[3 * 4 + 1] = 1; return 4;      /* a = controle */
        case PG_CY: m[0] = m[2 * 4 + 2] = 1; m[1 * 4 + 3] = -i; m[3 * 4 + 1] = i; return 4;
        case PG_CZ: m[0] = m[5] = m[10] = 1; m[15] = -1; return 4;
        case PG_CP: m[0] = m[5] = m[10] = 1; m[15] = PH_C(cos(th), sin(th)); return 4;
        case PG_SWAP: m[0] = m[1 * 4 + 2] = m[2 * 4 + 1] = m[15] = 1; return 4;
        case PG_RZZ: m[0] = m[15] = PH_C(c, -s); m[5] = m[10] = PH_C(c, s); return 4;
        default: return 0;
    }
#undef PG_1
}
static void ph_gate_sv(PhC *a, size_t N, const PhGate *g) {      /* aplica no vetor de estado */
    PhC m[16]; const int d = ph_gate_mat(g->op, g->th, m); const size_t A = (size_t)1 << g->a, B = g->b >= 0 ? (size_t)1 << g->b : 0;
    if (d == 2) { for (size_t i = 0; i < N; i++) if (!(i & A)) { const PhC x = a[i], y = a[i | A]; a[i] = m[0] * x + m[1] * y; a[i | A] = m[2] * x + m[3] * y; } }
    else if (d == 4) for (size_t i = 0; i < N; i++) if (!(i & (A | B))) {
        const size_t ix[4] = {i, i | A, i | B, i | A | B}; PhC v[4]; for (int k = 0; k < 4; k++) v[k] = a[ix[k]];
        for (int r = 0; r < 4; r++) { PhC s = 0; for (int k = 0; k < 4; k++) s += m[r * 4 + k] * v[k]; a[ix[r]] = s; }
    }
}
