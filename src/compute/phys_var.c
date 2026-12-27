/* ---------- compute/phys_var.c: algoritmos variacionais (VQE, QAOA) ----------
 * Circuito = lista de rotacoes exp(-i k x_j/2 P), CNOTs e fases diagonais; gradiente exato pelo metodo adjunto (uma passada
 * para a frente e uma para tras, para todos os parametros), minimizado por BFGS com varios pontos de partida. */
typedef struct { int kind, par, a, b; double k; PhPauli P; const double *diag; } PhVg;      /* kind 0 rotacao, 1 CNOT, 2 exp(-i x diag) */
typedef struct { Ph *p; int nq, ng, np; size_t N; PhVg *g; const PhSum *h; const double *cost; uint64_t init; int plus; PhC *a, *l, *t; } PhVar;
static void pv_gate(const PhVar *v, const PhVg *g, const double *x, PhC *a, int inv) {
    if (g->kind == 0) ph_prot(g->P, (inv ? -1 : 1) * g->k * x[g->par], v->N, a);
    else if (g->kind == 1) { const size_t A = (size_t)1 << g->a, B = (size_t)1 << g->b; for (size_t i = 0; i < v->N; i++) if ((i & A) && !(i & B)) { const PhC t = a[i]; a[i] = a[i | B]; a[i | B] = t; } }
    else { const double s = inv ? x[g->par] : -x[g->par]; for (size_t i = 0; i < v->N; i++) { const double t = s * g->diag[i]; a[i] *= PH_C(cos(t), sin(t)); } }
}
static void pv_state(const PhVar *v, const double *x, PhC *a) {
    if (v->plus) { const double r = 1 / sqrt((double)v->N); for (size_t i = 0; i < v->N; i++) a[i] = r; } else { memset(a, 0, v->N * sizeof *a); a[v->init] = 1; }
    for (int i = 0; i < v->ng; i++) pv_gate(v, &v->g[i], x, a, 0);
}
static double pv_fg(void *ctx, const double *x, double *g) {
    PhVar *v = (PhVar *)ctx; double e = 0;
    pv_state(v, x, v->a);
    if (v->h) e = ph_energy(v->h, v->N, v->a, v->l);
    else for (size_t i = 0; i < v->N; i++) { v->l[i] = v->cost[i] * v->a[i]; e += v->cost[i] * ph_abs2(v->a[i]); }
    memset(g, 0, (size_t)v->np * sizeof *g);
    for (int i = v->ng - 1; i >= 0; i--) {
        const PhVg *q = &v->g[i];
        if (q->kind == 0) g[q->par] += q->k * __imag__ ph_pexp(q->P, v->N, v->l, v->a);
        else if (q->kind == 2) { double s = 0; for (size_t b = 0; b < v->N; b++) s += q->diag[b] * __imag__ (ph_conj(v->l[b]) * v->a[b]); g[q->par] += 2 * s; }
        pv_gate(v, q, x, v->a, 1); pv_gate(v, q, x, v->l, 1);
    }
    return e;
}
static void pv_alloc(Ph *p, PhVar *v) { v->p = p; v->N = (size_t)1 << v->nq; v->a = PH_NEW(p, PhC, v->N); v->l = PH_NEW(p, PhC, v->N); }

typedef struct { double e, exact; int np, its; double *x; } PhVqe;
static PhVqe pv_vqe(Ph *p, PhVar *v, const PhSum *h, const char *ansatz, int layers, int restarts, uint64_t init) {
    const int n = v->nq; v->h = h; v->init = init;
    const int hva = !strcmp(ansatz, "hva"), ry = !strcmp(ansatz, "ry");
    if (!hva && !ry && strcmp(ansatz, "ryrz")) ph_fail(p, "ansatz must be ryrz, ry or hva");
    v->g = PH_NEW(p, PhVg, (size_t)(layers + 1) * (size_t)(3 * n + h->n + 4)); v->ng = v->np = 0;
    if (hva) {      /* rotacoes pelos proprios termos de H, um parametro por termo e camada, partindo de |+> ou do estado dado */
        v->plus = !init;
        for (int l = 0; l < layers; l++) for (int i = 0; i < h->n; i++) if (h->t[i].x | h->t[i].z) v->g[v->ng++] = (PhVg){0, v->np++, 0, 0, 1, h->t[i], NULL};
        for (int q = 0; q < n; q++) { v->g[v->ng++] = (PhVg){0, v->np++, 0, 0, 1, {1ull << q, 1ull << q, 0}, NULL}; }
    } else for (int l = 0; l <= layers; l++) {
        for (int q = 0; q < n; q++) { v->g[v->ng++] = (PhVg){0, v->np++, 0, 0, 1, {1ull << q, 1ull << q, 0}, NULL}; if (!ry) v->g[v->ng++] = (PhVg){0, v->np++, 0, 0, 1, {0, 1ull << q, 0}, NULL}; }
        if (l < layers) for (int q = 0; q + 1 < n; q++) v->g[v->ng++] = (PhVg){1, 0, q, q + 1, 0, {0, 0, 0}, NULL};
    }
    if (v->np > 400) ph_fail(p, "%d parameters: use fewer layers", v->np);
    pv_alloc(p, v);
    PhVqe r = {1e300, 0, v->np, 0, PH_NEW(p, double, v->np)}; double *x = PH_NEW(p, double, v->np);
    r.exact = ph_sum_ground(p, h, n);
    for (int s = 0; s < restarts; s++) {
        for (int i = 0; i < v->np; i++) x[i] = s ? 2 * PH_PI * (ph_u(p) - 0.5) : 0.2 * (ph_u(p) - 0.5);
        int it; const double e = ph_bfgs(p, v->np, x, pv_fg, v, 600, &it); r.its += it;
        if (e < r.e) { r.e = e; memcpy(r.x, x, (size_t)v->np * sizeof *x); }
        if (r.e - r.exact < 1e-9 * (1 + fabs(r.exact)) || ph_late(p)) break;
    }
    return r;
}
static void ph_do_vqe(Ph *p) {
    PhV hv; if (!ph_get(p->in, "hamiltonian", &hv)) ph_fail(p, "missing \"hamiltonian\"");
    const PhSum h = ph_sum(p, hv, 14, "hamiltonian"); PhVar v = {0}; v.nq = h.nq;
    const char *an = ph_str(p, "ansatz", "ryrz"); const int L = ph_int(p, "layers", h.nq > 1 ? 2 : 1, 0, 40), rs = ph_int(p, "restarts", 6, 1, 200);
    uint64_t init = 0; const char *is = ph_str(p, "initial", ""); for (int i = 0; is[i]; i++) { if (i >= h.nq || (is[i] != '0' && is[i] != '1')) ph_fail(p, "\"initial\" is a bit string of %d qubits", h.nq); init |= (uint64_t)(is[i] == '1') << i; }
    const PhVqe r = pv_vqe(p, &v, &h, an, L, rs, init);
    ph_p(p, "VQE on %d qubits, %d Pauli terms, ansatz %s with %d layers (%d parameters)\nenergy: %.10g\nexact ground energy: %.10g\nerror: %.3g\nBFGS iterations: %d (exact adjoint gradient, noiseless state vector)\n", h.nq, h.n, an, L, r.np, r.e, r.exact, r.e - r.exact, r.its);
    if (r.e - r.exact > 1e-6 * (1 + fabs(r.exact))) ph_p(p, "the ansatz did not reach the ground state: try more layers, restarts or another ansatz\n");
    pv_state(&v, r.x, v.a); ph_p(p, "main components of the state (qubit 0 first): "); ph_top(p, v.a, v.N, v.nq, 6);
    ph_p(p, "parameters:"); for (int i = 0; i < r.np && i < 60; i++) ph_p(p, " %.6g", r.x[i]);
    if (r.np > 60) ph_p(p, " ... (%d more)", r.np - 60);
}

/* ---------- QAOA: custo diagonal; minimiza <C> (o corte maximo entra com sinal trocado) ---------- */
static double pv_qaoa(Ph *p, PhVar *v, const double *cost, int layers, int restarts, double *best) {
    v->cost = cost; v->plus = 1; v->np = 2 * layers; v->ng = 0; v->g = PH_NEW(p, PhVg, (size_t)layers * (size_t)(v->nq + 1));
    for (int l = 0; l < layers; l++) {
        v->g[v->ng++] = (PhVg){2, 2 * l, 0, 0, 0, {0, 0, 0}, cost};
        for (int q = 0; q < v->nq; q++) v->g[v->ng++] = (PhVg){0, 2 * l + 1, 0, 0, 2, {1ull << q, 0, 0}, NULL};      /* exp(-i beta X) */
    }
    pv_alloc(p, v);
    double mu = 0, sd = 0, e = 1e300, *x = PH_NEW(p, double, v->np);
    for (size_t i = 0; i < v->N; i++) mu += cost[i];
    mu /= (double)v->N; for (size_t i = 0; i < v->N; i++) sd += (cost[i] - mu) * (cost[i] - mu);
    sd = sqrt(sd / (double)v->N); if (sd < 1e-300) ph_fail(p, "the cost is constant: nothing to optimize");
    for (int s = 0; s < restarts; s++) {
        for (int l = 0; l < layers; l++) {      /* partida: rampa (gamma cresce, beta decresce, beta negativo minimiza), depois sorteio em torno dela */
            const double f = (l + 0.5) / layers, j = s ? 1 + 1.6 * (ph_u(p) - 0.5) : 1, k = s ? 1 + 1.6 * (ph_u(p) - 0.5) : 1;
            x[2 * l] = 0.8 * f * j / sd * (s % 4 == 3 ? -1 : 1); x[2 * l + 1] = -0.7 * (1 - f * 0.8) * k * (s % 4 == 3 ? -1 : 1) * -1;
        }
        const double c = ph_bfgs(p, v->np, x, pv_fg, v, 400, NULL);
        if (c < e) { e = c; memcpy(best, x, (size_t)v->np * sizeof *x); }
        if (ph_late(p)) break;
    }
    return e;
}
static void ph_do_qaoa(Ph *p) {
    int n = 0, ne = 0; const int L = ph_int(p, "layers", 2, 1, 20), rs = ph_int(p, "restarts", 12, 1, 400); PhVar v = {0}; double *c, sg = 1; const int cut = ph_has(p, "edges");
    if (cut) {
        const PhEdge *e = ph_edges(p, "edges", &ne, &n, 18); n = ph_int(p, "nodes", n, n > 1 ? n : 2, 18); c = PH_NEW(p, double, (size_t)1 << n); sg = -1;
        for (size_t b = 0; b < (size_t)1 << n; b++) for (int i = 0; i < ne; i++) if ((b >> e[i].u ^ b >> e[i].v) & 1) c[b] -= e[i].w;
    } else {      /* QUBO: soma de q_ij x_i x_j, x em {0,1} */
        PhV q; if (!ph_get(p->in, "qubo", &q)) ph_fail(p, "give \"edges\" (maximum cut) or \"qubo\" ([[i, j, q], ...], minimized over bits)");
        PhV *it = ph_items(p, q, &ne, "qubo"); double *t = PH_NEW(p, double, 3 * (ne + 1));
        for (int i = 0; i < ne; i++) { int m; double *x = ph_vecv(p, it[i], &m, "qubo"); if (m != 3 || x[0] < 0 || x[1] < 0 || x[0] > 17 || x[1] > 17 || x[0] != floor(x[0]) || x[1] != floor(x[1])) ph_fail(p, "\"qubo\" items are [i, j, q] with i, j from 0 to 17"); memcpy(t + 3 * i, x, 3 * sizeof *x); if (x[0] >= n) n = (int)x[0] + 1; if (x[1] >= n) n = (int)x[1] + 1; }
        if (!n) ph_fail(p, "\"qubo\" is empty");
        c = PH_NEW(p, double, (size_t)1 << n);
        for (size_t b = 0; b < (size_t)1 << n; b++) for (int i = 0; i < ne; i++) if ((b >> (int)t[3 * i] & 1) && (b >> (int)t[3 * i + 1] & 1)) c[b] += t[3 * i + 2];
    }
    v.nq = n; double *x = PH_NEW(p, double, 2 * L); const double e = pv_qaoa(p, &v, c, L, rs, x);
    size_t bi = 0; double hi = c[0]; for (size_t b = 0; b < v.N; b++) { if (c[b] < c[bi]) bi = b; if (c[b] > hi) hi = c[b]; }
    pv_state(&v, x, v.a); double po = 0; for (size_t b = 0; b < v.N; b++) if (c[b] <= c[bi] + 1e-9 * (1 + fabs(c[bi]))) po += ph_abs2(v.a[b]);
    char s[70]; ph_bits(s, bi, n);
    ph_p(p, "QAOA, %s, %d qubits, p = %d layers\nexpected %s: %.10g\nexact optimum (all %zu assignments): %.10g at %s\n", cut ? "maximum cut" : "QUBO minimum", n, L, cut ? "cut" : "cost", ph_zap(sg * e, hi), v.N, ph_zap(sg * c[bi], hi), s);
    if (cut && c[bi] < 0) ph_p(p, "approximation ratio: %.8f\n", e / c[bi]);
    ph_p(p, "probability of measuring an optimum: %.6f\n", po);
    ph_p(p, "most likely results (qubit 0 first): "); ph_top(p, v.a, v.N, n, 6);
    ph_p(p, "angles, with U = prod exp(-i beta sum X) exp(-i gamma C), C = %s:\n", cut ? "cut" : "cost");
    for (int l = 0; l < L; l++) ph_p(p, "  layer %d: gamma %.8g, beta %.8g\n", l + 1, sg * x[2 * l], x[2 * l + 1]);
}
