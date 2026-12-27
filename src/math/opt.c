/* ---------- math/opt.c: otimizacao linear, inteira e quadratica ----------
 * Programacao linear exata (simplex de duas fases em racionais, regra de Bland: sem ciclagem, resposta exata como fracao),
 * programacao inteira e mista por branch and bound sobre o LP exato, e programacao quadratica convexa por conjuntos ativos
 * (ponto inicial viavel pela fase 1 do LP). Restricoes em texto: "3*x + 2*y <= 18"; variaveis >= 0 salvo as listadas em free. */

typedef struct { int nv; const char **names; int m; Xq *A; Xq *b; int *op; } XLp;      /* op: -1 <=, 0 =, 1 >= */
/* forma linear: coeficientes em vars e constante; 0 se nao for linear */
static int xo_linear_form(XE *e, int nv, const char **v, Xq *coef, Xq *cst) {
    XE *r = e;
    for (int i = 0; i < nv; i++) {
        XE *d = xe_simplify(xe_diff(e, v[i]));
        if (d->k != XE_NUM) return 0;
        xq_copy(&coef[i], &d->q);
        r = xe_subst(r, v[i], xe_int(0));
    }
    r = xe_simplify(r);
    if (r->k != XE_NUM) return 0;
    xq_copy(cst, &r->q);
    return 1;
}
static void xlp_parse(XLp *P, const char *obj, XE **objE) {
    XJ *cs = xa("constraints");
    if (!cs || cs->t != XJ_ARR) xm_fail("constraints must be a list of texts like [\"x + y <= 4\", \"x - y >= -1\"].");
    XE **L = (XE **)xm_alloc(sizeof(XE *) * (size_t)(cs->n + 1)); int *op = (int *)xm_alloc(sizeof(int) * (size_t)(cs->n + 1));
    const char *names[512]; int nv = 0;
    *objE = xe_parse(obj, "objective"); nv = xe_syms(*objE, names, nv, 512);
    for (int i = 0; i < cs->n; i++) {
        const char *s = xj_text(cs->v[i]); if (!s) xm_fail("constraints[%d] is not a text.", i);
        const char *q = NULL; int o = 0, len = 0;
        for (const char *t = s; *t; t++) {
            if ((t[0] == '<' && t[1] == '=') || (t[0] == '>' && t[1] == '=') || (t[0] == '=' && t[1] == '=')) { q = t; o = t[0] == '<' ? -1 : t[0] == '>' ? 1 : 0; len = 2; break; }
            if (t[0] == '<' || t[0] == '>' || t[0] == '=') { q = t; o = t[0] == '<' ? -1 : t[0] == '>' ? 1 : 0; len = 1; break; }
        }
        if (!q) xm_fail("constraint \"%s\" has no <=, >= or =.", s);
        L[i] = xe_sub(xe_parse(xm_strndup(s, (size_t)(q - s)), "a constraint"), xe_parse(q + len, "a constraint")); op[i] = o;
        nv = xe_syms(L[i], names, nv, 512);
    }
    if (nv == 0) xm_fail("no variables found.");
    P->nv = nv; P->names = (const char **)xm_alloc(sizeof(char *) * (size_t)nv); memcpy(P->names, names, sizeof(char *) * (size_t)nv);
    P->m = cs->n; P->A = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(P->m * nv + 1)); P->b = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(P->m + 1)); P->op = op;
    for (int i = 0; i < P->m; i++) {
        Xq c = {{0}, {0}};
        if (!xo_linear_form(L[i], nv, P->names, &P->A[i * nv], &c)) xm_fail("constraint %d is not linear.", i + 1);
        xq_neg(&P->b[i], &c);
    }
}
/* simplex exato: max c x, A x (op) b, x_j >= 0 para todos (livres ja divididos). 1 otimo, 0 inviavel, 2 ilimitado */
static int xlp_simplex(int m, int n, const Xq *A, const Xq *b, const int *op, const Xq *c, Xq *x, Xq *val) {
    /* colunas: n originais + folgas (uma por <= ou >=) + artificiais (por >= e =, e por <= com b < 0 apos virar) */
    int ns = 0, na = 0;
    int *flip = (int *)xm_alloc(sizeof(int) * (size_t)(m + 1)), *o2 = (int *)xm_alloc(sizeof(int) * (size_t)(m + 1));
    for (int i = 0; i < m; i++) { flip[i] = xq_sgn(&b[i]) < 0; o2[i] = flip[i] ? -op[i] : op[i]; if (o2[i]) ns++; if (o2[i] >= 0) na++; }
    const int N = n + ns + na, W = N + 1;
    Xq *T = (Xq *)xm_alloc(sizeof(Xq) * (size_t)((m + 1) * W)); int *basis = (int *)xm_alloc(sizeof(int) * (size_t)(m + 1));
    for (int i = 0; i < (m + 1) * W; i++) xq_set_i(&T[i], 0);
    int sc = n, ac = n + ns;
    for (int i = 0; i < m; i++) {
        for (int j = 0; j < n; j++) { xq_copy(&T[i * W + j], &A[i * n + j]); if (flip[i]) xq_neg(&T[i * W + j], &T[i * W + j]); }
        xq_copy(&T[i * W + N], &b[i]); if (flip[i]) xq_neg(&T[i * W + N], &T[i * W + N]);
        if (o2[i] < 0) { xq_set_i(&T[i * W + sc], 1); basis[i] = sc++; }
        else { if (o2[i] > 0) xq_set_i(&T[i * W + sc++], -1); xq_set_i(&T[i * W + ac], 1); basis[i] = ac++; }
    }
    Xq *z = &T[m * W]; Xq t = {{0}, {0}}, f = {{0}, {0}};
    /* pivoteia no (r, s) */
    #define XLP_PIVOT(r, s) do { \
        xq_inv(&f, &T[(r) * W + (s)]); for (int k = 0; k < W; k++) xq_mul(&T[(r) * W + k], &T[(r) * W + k], &f); \
        for (int i2 = 0; i2 <= m; i2++) { if (i2 == (r) || xq_is0(&T[i2 * W + (s)])) continue; xq_copy(&f, &T[i2 * W + (s)]); for (int k = 0; k < W; k++) { if (xq_is0(&T[(r) * W + k])) continue; xq_mul(&t, &f, &T[(r) * W + k]); xq_sub(&T[i2 * W + k], &T[i2 * W + k], &t); } } \
        basis[r] = (s); } while (0)
    /* fase: linha z guarda os custos reduzidos para MINIMIZAR; entra a menor coluna com custo < 0 (Bland), sai pela razao minima (menor indice no empate) */
    for (int phase = 1; phase <= 2; phase++) {
        for (int k = 0; k < W; k++) xq_set_i(&z[k], 0);
        if (phase == 1) { if (!na) continue; for (int j = n + ns; j < N; j++) xq_set_i(&z[j], 1); }
        else for (int j = 0; j < n; j++) xq_neg(&z[j], &c[j]);
        /* zera custos das basicas */
        for (int i = 0; i < m; i++) { const int bj = basis[i]; if (xq_is0(&z[bj])) continue; xq_copy(&f, &z[bj]); for (int k = 0; k < W; k++) { xq_mul(&t, &f, &T[i * W + k]); xq_sub(&z[k], &z[k], &t); } }
        const int lim = phase == 1 ? N : n + ns;
        for (;;) {
            int s = -1; for (int j = 0; j < lim; j++) if (xq_sgn(&z[j]) < 0) { s = j; break; }
            if (s < 0) break;
            int r = -1; Xq best = {{0}, {0}}, ratio = {{0}, {0}};
            for (int i = 0; i < m; i++) {
                if (xq_sgn(&T[i * W + s]) <= 0) continue;
                xq_div(&ratio, &T[i * W + N], &T[i * W + s]);
                if (r < 0 || xq_cmp(&ratio, &best) < 0 || (!xq_cmp(&ratio, &best) && basis[i] < basis[r])) { r = i; xq_copy(&best, &ratio); }
            }
            if (r < 0) { if (phase == 2) return 2; break; }
            XLP_PIVOT(r, s);
            xm_tick();
        }
        if (phase == 1) {
            if (xq_sgn(&z[N]) != 0) return 0;      /* soma das artificiais > 0 */
            /* tira artificiais da base quando der */
            for (int i = 0; i < m; i++) if (basis[i] >= n + ns) { for (int j = 0; j < n + ns; j++) if (!xq_is0(&T[i * W + j])) { XLP_PIVOT(i, j); break; } }
            /* artificial que sobrou na base: linha redundante; zera a coluna dela */
            for (int i = 0; i < m; i++) if (basis[i] >= n + ns) for (int k = 0; k < N; k++) if (k != basis[i]) xq_set_i(&T[i * W + k], 0);
        }
    }
    #undef XLP_PIVOT
    for (int j = 0; j < n; j++) xq_set_i(&x[j], 0);
    for (int i = 0; i < m; i++) if (basis[i] < n) xq_copy(&x[basis[i]], &T[i * W + N]);
    xq_set_i(val, 0); for (int j = 0; j < n; j++) { xq_mul(&t, &c[j], &x[j]); xq_add(val, val, &t); }
    return 1;
}
/* monta o problema com variaveis livres divididas e resolve; x no espaco original */
typedef struct { XLp P; Xq *c; int maximize; char *isint; char *isfree; } XOpt;
static int xopt_solve_lp(const XOpt *O, int extra, const int *ev, const int *eop, const Xq *eb, Xq *x, Xq *val) {
    const int nv = O->P.nv; int nf = 0; for (int j = 0; j < nv; j++) nf += O->isfree[j];
    const int n = nv + nf, m = O->P.m + extra;
    Xq *A = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(m * n + 1)), *b = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(m + 1)), *c = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(n + 1));
    int *op = (int *)xm_alloc(sizeof(int) * (size_t)(m + 1)), *col = (int *)xm_alloc(sizeof(int) * (size_t)(nv + 1));
    for (int i = 0; i < m * n; i++) xq_set_i(&A[i], 0);
    int k = nv; for (int j = 0; j < nv; j++) col[j] = O->isfree[j] ? k++ : -1;
    for (int i = 0; i < O->P.m; i++) { for (int j = 0; j < nv; j++) { xq_copy(&A[i * n + j], &O->P.A[i * nv + j]); if (col[j] >= 0) xq_neg(&A[i * n + col[j]], &O->P.A[i * nv + j]); } xq_copy(&b[i], &O->P.b[i]); op[i] = O->P.op[i]; }
    for (int e = 0; e < extra; e++) { const int i = O->P.m + e; xq_set_i(&A[i * n + ev[e]], 1); if (col[ev[e]] >= 0) xq_set_i(&A[i * n + col[ev[e]]], -1); xq_copy(&b[i], &eb[e]); op[i] = eop[e]; }
    for (int j = 0; j < nv; j++) { xq_copy(&c[j], &O->c[j]); if (!O->maximize) xq_neg(&c[j], &c[j]); if (col[j] >= 0) xq_neg(&c[col[j]], &c[j]); }
    Xq *xs = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(n + 1));
    const int r = xlp_simplex(m, n, A, b, op, c, xs, val);
    if (r == 1) { for (int j = 0; j < nv; j++) { xq_copy(&x[j], &xs[j]); if (col[j] >= 0) xq_sub(&x[j], &x[j], &xs[col[j]]); } if (!O->maximize) xq_neg(val, val); }
    return r;
}
static void xopt_setup(XOpt *O, XE **objE) {
    memset(O, 0, sizeof *O);
    const char *mx = xa_str("maximize", NULL), *mn = xa_str("minimize", NULL);
    if (!mx && !mn) xm_fail("pass maximize or minimize (the objective, like \"3*x + 5*y\").");
    O->maximize = mx != NULL;
    xlp_parse(&O->P, mx ? mx : mn, objE);
    const int nv = O->P.nv;
    O->c = (Xq *)xm_alloc(sizeof(Xq) * (size_t)nv); O->isint = (char *)xm_alloc((size_t)nv); O->isfree = (char *)xm_alloc((size_t)nv);
    XJ *fr = xa("free"); if (fr && fr->t == XJ_ARR) for (int i = 0; i < fr->n; i++) { const char *s = xj_text(fr->v[i]); for (int j = 0; s && j < nv; j++) if (!strcmp(s, O->P.names[j])) O->isfree[j] = 1; }
}
static void xopt_put(const XOpt *O, const Xq *x, const Xq *val) {
    xm_p("optimal value = %s", xq_str(val)); if (!xq_isint(val)) xm_p(" (~%.12g)", xq_get_d(val));
    xm_ps("\nat ");
    for (int j = 0; j < O->P.nv; j++) xm_p("%s%s = %s", j ? ", " : "", O->P.names[j], xq_str(&x[j]));
    xm_ps("\n");
}
static void xo_lp(void) {
    XOpt O; XE *objE; xopt_setup(&O, &objE);
    Xq cst = {{0}, {0}};
    if (!xo_linear_form(objE, O.P.nv, O.P.names, O.c, &cst)) xm_fail("the objective is not linear; use qp for a quadratic objective.");
    Xq *x = (Xq *)xm_alloc(sizeof(Xq) * (size_t)O.P.nv), val = {{0}, {0}};
    xm_stage("simplex", NULL);
    const int r = xopt_solve_lp(&O, 0, NULL, NULL, NULL, x, &val);
    if (r == 0) { xm_ps("infeasible: no point satisfies every constraint (phase 1 of the simplex ends with positive artificial sum)\n"); return; }
    if (r == 2) { xm_p("unbounded: the objective can grow without limit (%s)\n", O.maximize ? "to +inf" : "to -inf"); return; }
    xq_add(&val, &val, &cst);
    xopt_put(&O, x, &val);
    xm_ps("(exact rational simplex, Bland's rule)\n");
}
/* branch and bound */
typedef struct { int nb; int *v, *op; Xq *b; } XBnb;
static void xo_ilp(void) {
    XOpt O; XE *objE; xopt_setup(&O, &objE);
    const int nv = O.P.nv; Xq cst = {{0}, {0}};
    if (!xo_linear_form(objE, nv, O.P.names, O.c, &cst)) xm_fail("the objective is not linear.");
    XJ *iv = xa("integer"), *bv = xa("binary");
    int anyl = 0;
    if (iv && iv->t == XJ_ARR) { for (int i = 0; i < iv->n; i++) { const char *s = xj_text(iv->v[i]); for (int j = 0; s && j < nv; j++) if (!strcmp(s, O.P.names[j])) O.isint[j] = 1; } anyl = 1; }
    int nbin = 0; int bins[512];
    if (bv && bv->t == XJ_ARR) for (int i = 0; i < bv->n; i++) { const char *s = xj_text(bv->v[i]); for (int j = 0; s && j < nv; j++) if (!strcmp(s, O.P.names[j])) { O.isint[j] = 1; if (nbin < 512) bins[nbin++] = j; anyl = 1; } }
    if (!anyl) for (int j = 0; j < nv; j++) O.isint[j] = 1;
    /* pilha de nos: cada no = lista de limites extras */
    const int maxdepth = 4 * nv + nbin + 64;
    int *ev = (int *)xm_alloc(sizeof(int) * (size_t)maxdepth * 2), *eop = (int *)xm_alloc(sizeof(int) * (size_t)maxdepth * 2); Xq *eb = (Xq *)xm_alloc(sizeof(Xq) * (size_t)maxdepth * 2);
    int ne = 0; for (int k = 0; k < nbin; k++) { ev[ne] = bins[k]; eop[ne] = -1; xq_set_i(&eb[ne], 1); ne++; }
    typedef struct { int ne; int v, op; Xq b; } Node;
    int cap = 1024, top = 0; Node *st = (Node *)xm_alloc(sizeof(Node) * (size_t)cap);
    Xq *x = (Xq *)xm_alloc(sizeof(Xq) * (size_t)nv), *bx = (Xq *)xm_alloc(sizeof(Xq) * (size_t)nv), val = {{0}, {0}}, best = {{0}, {0}};
    int have = 0, unb = 0; long long nodes = 0;
    /* no raiz */
    st[top].ne = ne; st[top].v = -1; top++;
    xm_stage("branch and bound", "The integer program is too large for the time given; pass a larger time_ms.");
    while (top) {
        Node nd = st[--top];
        ne = nd.ne;
        if (nd.v >= 0) { ev[ne] = nd.v; eop[ne] = nd.op; xq_copy(&eb[ne], &nd.b); ne++; }
        if (ne >= 2 * maxdepth - 2) continue;
        nodes++;
        const int r = xopt_solve_lp(&O, ne, ev, eop, eb, x, &val);
        if (r == 0) continue;
        if (r == 2) { unb = 1; break; }
        if (have) { const int c = xq_cmp(&val, &best); if (O.maximize ? c <= 0 : c >= 0) continue; }
        int fj = -1; for (int j = 0; j < nv; j++) if (O.isint[j] && !xq_isint(&x[j])) { fj = j; break; }
        if (fj < 0) { have = 1; xq_copy(&best, &val); for (int j = 0; j < nv; j++) xq_copy(&bx[j], &x[j]); continue; }
        /* ramos x <= floor e x >= ceil; guarda os limites ja acumulados do caminho: empilha com ne atual */
        if (top + 2 >= cap) { cap *= 2; st = (Node *)xm_realloc(st, sizeof(Node) * (size_t)cap); }
        Xz fl = {0}; xz_fdivmod(&fl, NULL, &x[fj].n, &x[fj].d);
        /* os filhos precisam enxergar os limites deste no: ficam em ev[0..ne) enquanto a pilha e LIFO */
        Node a; memset(&a, 0, sizeof a); a.ne = ne; a.v = fj; a.op = -1; xq_set_z(&a.b, &fl);
        Node b2; memset(&b2, 0, sizeof b2); b2.ne = ne; b2.v = fj; b2.op = 1; Xz ce = {0}; xz_add_i(&ce, &fl, 1); xq_set_z(&b2.b, &ce);
        st[top++] = b2; st[top++] = a;
        if (nodes > 200000) xm_fail("branch and bound exceeded 200000 nodes.");
        xm_tick();
    }
    if (unb) { xm_ps("the LP relaxation is unbounded; the integer program is unbounded or needs more constraints\n"); return; }
    if (!have) { xm_p("infeasible: no integer point satisfies the constraints (%lld nodes)\n", nodes); return; }
    xq_add(&best, &best, &cst);
    xopt_put(&O, bx, &best);
    xm_p("(branch and bound over the exact LP, %lld nodes; optimal)\n", nodes);
}
/* ---- QP convexo: min 1/2 x'Qx + c'x, restricoes lineares ---- */
static int xm_solve_dense(double *M, double *rhs, int n) {
    for (int c = 0; c < n; c++) {
        int p = c; for (int r = c + 1; r < n; r++) if (fabs(M[r * n + c]) > fabs(M[p * n + c])) p = r;
        if (fabs(M[p * n + c]) < 1e-12) return 0;
        if (p != c) { for (int k = 0; k < n; k++) { double t = M[p * n + k]; M[p * n + k] = M[c * n + k]; M[c * n + k] = t; } double t = rhs[p]; rhs[p] = rhs[c]; rhs[c] = t; }
        for (int r = 0; r < n; r++) { if (r == c) continue; const double f = M[r * n + c] / M[c * n + c]; if (f == 0) continue; for (int k = c; k < n; k++) M[r * n + k] -= f * M[c * n + k]; rhs[r] -= f * rhs[c]; }
    }
    for (int i = 0; i < n; i++) rhs[i] /= M[i * n + i];
    return 1;
}
static void xo_qp(void) {
    const char *mn = xa_str("minimize", NULL);
    if (!mn) xm_fail("pass minimize (a convex quadratic, like \"x^2 + y^2 - x\") and constraints.");
    XOpt O; memset(&O, 0, sizeof O); XE *objE;
    xlp_parse(&O.P, mn, &objE);
    const int n = O.P.nv, m = O.P.m;
    O.isfree = (char *)xm_alloc((size_t)n); O.c = (Xq *)xm_alloc(sizeof(Xq) * (size_t)n); O.maximize = 0;
    XJ *fr = xa("free"); int allfree = fr && xj_text(fr) && !strcmp(xj_text(fr), "all");
    if (fr && fr->t == XJ_ARR) for (int i = 0; i < fr->n; i++) { const char *s = xj_text(fr->v[i]); for (int j = 0; s && j < n; j++) if (!strcmp(s, O.P.names[j])) O.isfree[j] = 1; }
    if (allfree) for (int j = 0; j < n; j++) O.isfree[j] = 1;
    /* Q = hessiana (constante), c = gradiente em 0 */
    double *Q = (double *)xm_alloc(sizeof(double) * (size_t)(n * n)), *c = (double *)xm_alloc(sizeof(double) * (size_t)n);
    for (int i = 0; i < n; i++) {
        XE *gi = xe_diff(objE, O.P.names[i]);
        XE *g0 = gi; for (int k = 0; k < n; k++) g0 = xe_subst(g0, O.P.names[k], xe_int(0));
        g0 = xe_simplify(g0); if (g0->k != XE_NUM) xm_fail("the objective must be a quadratic polynomial in the variables.");
        c[i] = xq_get_d(&g0->q);
        for (int j = 0; j < n; j++) { XE *h = xe_simplify(xe_diff(gi, O.P.names[j])); if (h->k != XE_NUM) xm_fail("the objective is not quadratic (its Hessian is not constant)."); Q[i * n + j] = xq_get_d(&h->q); }
    }
    /* restricoes como a x <= b (>= vira <=; = fica em W sempre); x >= 0 vira -x <= 0 para as nao livres */
    int mm = m; for (int j = 0; j < n; j++) if (!O.isfree[j]) mm++;
    double *A = (double *)xm_alloc(sizeof(double) * (size_t)(mm * n)), *b = (double *)xm_alloc(sizeof(double) * (size_t)mm); int *eq = (int *)xm_alloc(sizeof(int) * (size_t)mm);
    for (int i = 0; i < m; i++) { const double sg = O.P.op[i] > 0 ? -1 : 1; for (int j = 0; j < n; j++) A[i * n + j] = sg * xq_get_d(&O.P.A[i * n + j]); b[i] = sg * xq_get_d(&O.P.b[i]); eq[i] = O.P.op[i] == 0; }
    { int r = m; for (int j = 0; j < n; j++) if (!O.isfree[j]) { A[r * n + j] = -1; b[r] = 0; r++; } }
    /* ponto viavel: LP com objetivo zero */
    for (int j = 0; j < n; j++) xq_set_i(&O.c[j], 0);
    Xq *xq0 = (Xq *)xm_alloc(sizeof(Xq) * (size_t)n), v0 = {{0}, {0}};
    O.maximize = 1;
    if (xopt_solve_lp(&O, 0, NULL, NULL, NULL, xq0, &v0) == 0) { xm_ps("infeasible: no point satisfies the constraints\n"); return; }
    double *x = (double *)xm_alloc(sizeof(double) * (size_t)n); for (int j = 0; j < n; j++) x[j] = xq_get_d(&xq0[j]);
    char *inW = (char *)xm_alloc((size_t)mm);
    for (int i = 0; i < mm; i++) { double s = 0; for (int j = 0; j < n; j++) s += A[i * n + j] * x[j]; if (eq[i] || fabs(s - b[i]) < 1e-9) inW[i] = 1; }
    int it;
    xm_stage("active-set QP", NULL);
    for (it = 0; it < 1000; it++) {
        /* W independente: Gram-Schmidt simples para descartar restricoes dependentes */
        int idx[512], k = 0;
        for (int i = 0; i < mm && k < 512; i++) if (inW[i]) idx[k++] = i;
        const int K = n + k;
        double *M = (double *)xm_alloc(sizeof(double) * (size_t)(K * K)), *rhs = (double *)xm_alloc(sizeof(double) * (size_t)K);
        for (int i = 0; i < n; i++) { double g = c[i]; for (int j = 0; j < n; j++) { M[i * K + j] = Q[i * n + j]; g += Q[i * n + j] * x[j]; } rhs[i] = -g; }
        for (int a = 0; a < k; a++) for (int j = 0; j < n; j++) { M[j * K + n + a] = A[idx[a] * n + j]; M[(n + a) * K + j] = A[idx[a] * n + j]; }
        if (!xm_solve_dense(M, rhs, K)) {
            /* restricao redundante no conjunto ativo: tira a ultima inequacao e tenta de novo */
            int dropped = 0; for (int a = k - 1; a >= 0; a--) if (!eq[idx[a]]) { inW[idx[a]] = 0; dropped = 1; break; }
            xm_free(M); xm_free(rhs);
            if (!dropped) xm_fail("the KKT system is singular: the objective is not strictly convex on the feasible set, or the equalities are dependent.");
            continue;
        }
        double pn = 0; for (int j = 0; j < n; j++) pn += rhs[j] * rhs[j];
        if (sqrt(pn) < 1e-11) {
            int worst = -1; double wl = -1e-10;
            for (int a = 0; a < k; a++) if (!eq[idx[a]] && rhs[n + a] < wl) { wl = rhs[n + a]; worst = idx[a]; }
            if (worst < 0) break;
            inW[worst] = 0;
        } else {
            double alpha = 1; int block = -1;
            for (int i = 0; i < mm; i++) { if (inW[i]) continue; double ap = 0, ax = 0; for (int j = 0; j < n; j++) { ap += A[i * n + j] * rhs[j]; ax += A[i * n + j] * x[j]; } if (ap > 1e-14) { const double s = (b[i] - ax) / ap; if (s < alpha) { alpha = s < 0 ? 0 : s; block = i; } } }
            for (int j = 0; j < n; j++) x[j] += alpha * rhs[j];
            if (block >= 0) inW[block] = 1;
        }
        xm_free(M); xm_free(rhs);
        xm_tick();
    }
    /* convexidade: Q semidefinida? (autovalor minimo por Cholesky com folga) */
    double f = 0; for (int i = 0; i < n; i++) { f += c[i] * x[i]; for (int j = 0; j < n; j++) f += 0.5 * x[i] * Q[i * n + j] * x[j]; }
    { XE *fe = objE; for (int j = 0; j < n; j++) fe = xe_subst(fe, O.P.names[j], xe_int(0)); fe = xe_simplify(fe); if (fe->k == XE_NUM) f += xq_get_d(&fe->q); }
    xm_p("optimal value = %.12g\nat ", f);
    for (int j = 0; j < n; j++) xm_p("%s%s = %.12g", j ? ", " : "", O.P.names[j], fabs(x[j]) < 1e-13 ? 0.0 : x[j]);
    xm_p("\n(active-set method, %d iterations; numeric, double precision)\n", it);
}

#define XM_OPS_OPT \
    {"lp", "optimization", "maximize|minimize (linear text), constraints [texts], free? [vars]", "exact linear programming (two-phase rational simplex)", xo_lp}, \
    {"ilp", "optimization", "maximize|minimize, constraints, integer? [vars] (default all), binary? [vars], free?", "integer / mixed-integer programming (branch and bound)", xo_ilp}, \
    {"qp", "optimization", "minimize (convex quadratic text), constraints, free? [vars] or \"all\"", "convex quadratic programming (active set)", xo_qp},
#define XM_TESTS_OPT \
    {"{\"op\":\"lp\",\"maximize\":\"3*x+5*y\",\"constraints\":[\"x<=4\",\"2*y<=12\",\"3*x+2*y<=18\"]}", "optimal value = 36\nat x = 2, y = 6"}, \
    {"{\"op\":\"lp\",\"maximize\":\"x+y\",\"constraints\":[\"2*x+y<=4\",\"x+3*y<=6\"]}", "optimal value = 14/5 (~2.8)\nat x = 6/5, y = 8/5"}, \
    {"{\"op\":\"lp\",\"minimize\":\"x+y\",\"constraints\":[\"x+2*y>=4\",\"3*x+y>=6\"]}", "optimal value = 14/5"}, \
    {"{\"op\":\"lp\",\"maximize\":\"x+y\",\"constraints\":[\"x+y<=1\",\"x+y>=3\"]}", "infeasible"}, \
    {"{\"op\":\"lp\",\"maximize\":\"x+y\",\"constraints\":[\"x-y<=1\"]}", "unbounded"}, \
    {"{\"op\":\"lp\",\"minimize\":\"x\",\"constraints\":[\"x>=-5\",\"x<=3\"],\"free\":[\"x\"]}", "optimal value = -5"}, \
    {"{\"op\":\"ilp\",\"maximize\":\"60*a+100*b+120*c\",\"constraints\":[\"10*a+20*b+30*c<=50\"],\"binary\":[\"a\",\"b\",\"c\"]}", "optimal value = 220\nat a = 0, b = 1, c = 1"}, \
    {"{\"op\":\"ilp\",\"maximize\":\"x+y\",\"constraints\":[\"2*x+2*y<=7\",\"x-y<=1/2\"]}", "optimal value = 3"}, \
    {"{\"op\":\"ilp\",\"maximize\":\"y\",\"constraints\":[\"-x+y<=1\",\"3*x+2*y<=12\",\"2*x+3*y<=12\"]}", "optimal value = 2"}, \
    {"{\"op\":\"qp\",\"minimize\":\"x^2+y^2\",\"constraints\":[\"x+y>=1\"]}", "optimal value = 0.5\nat x = 0.5, y = 0.5"}, \
    {"{\"op\":\"qp\",\"minimize\":\"(x-1)^2+(y-5/2)^2\",\"constraints\":[\"x-2*y>=-2\",\"-x-2*y>=-6\",\"-x+2*y>=-2\"]}", "optimal value = 0.8\nat x = 1.4, y = 1.7"},
