/* ---------- math/calculus.c: integracao simbolica, series, limites, integral numerica, EDOs ----------
 * Integracao: linearidade, tabela com argumento linear, raizes de quadraticas, funcoes racionais por fracoes parciais
 * (fatoracao em Q, sistema exato, log/atan e reducao para potencias), polinomio vezes exp/sin/cos (partes em tabela),
 * exp*sin, linearizacao de produtos trigonometricos, substituicao (a derivada divide) e partes para log/atan/asin.
 * Toda primitiva e conferida derivando e comparando nos pontos (quem chama diz se conferiu).
 * Series: aritmetica de series truncadas com coeficientes simbolicos; log(t) vira o simbolo __L, o que da conta de
 * limites como x log x e x^x. Limites: serie de Laurent em t (x = a +- t, ou 1/t no infinito); sem serie, estimativa numerica
 * marcada como tal. Integral numerica: dupla exponencial (tanh-sinh, exp-sinh, sinh-sinh). EDOs: lineares de coeficientes
 * constantes (raizes exatas do polinomio caracteristico, coeficientes a determinar), de primeira ordem linear, separaveis,
 * Cauchy-Euler; condicoes iniciais por sistema exato. */

static XE *xi_int(const XE *e, const char *x, int depth);

/* grau de e como polinomio em x com coeficientes livres de x (-1 se nao e polinomio) */
static int xe_poly_deg(const XE *e, const char *x) {
    if (!xe_has(e, x)) return 0;
    switch (e->k) {
    case XE_SYM: return 1;
    case XE_ADD: { int d = 0; for (int i = 0; i < e->n; i++) { int k = xe_poly_deg(e->a[i], x); if (k < 0) return -1; if (k > d) d = k; } return d; }
    case XE_MUL: { int d = 0; for (int i = 0; i < e->n; i++) { int k = xe_poly_deg(e->a[i], x); if (k < 0) return -1; d += k; } return d; }
    case XE_POW: { if (!xe_isint(e->a[1]) || xq_sgn(&e->a[1]->q) < 0 || xz_cmp_i(&e->a[1]->q.n, 10000) > 0) return -1; int k = xe_poly_deg(e->a[0], x); return k < 0 ? -1 : k * (int)xz_get_i64(&e->a[1]->q.n); }
    default: return -1;
    }
}
/* u = a*x + b com a, b livres de x? */
static int xe_linear(const XE *u, const char *x, XE **a, XE **b) {
    if (xe_poly_deg(u, x) != 1) return 0;
    XE *d = xe_diff(u, x);
    if (xe_has(d, x)) return 0;
    *a = d; *b = xe_expand(xe_sub((XE *)u, xe_mul2(d, xe_sym(x))));
    if (xe_has(*b, x)) return 0;
    return 1;
}
/* separa e = c * resto, com c livre de x */
static void xe_split_const(const XE *e, const char *x, XE **c, XE **r) {
    if (!xe_has(e, x)) { *c = (XE *)e; *r = xe_int(1); return; }
    if (e->k != XE_MUL) { *c = xe_int(1); *r = (XE *)e; return; }
    XE **cs = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n), **rs = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n); int nc = 0, nr = 0;
    for (int i = 0; i < e->n; i++) { if (xe_has(e->a[i], x)) rs[nr++] = e->a[i]; else cs[nc++] = e->a[i]; }
    *c = xe_mul(cs, nc); *r = xe_mul(rs, nr);
}
/* tabela com argumento linear u = a x + b: f(u) -> F(u)/a */
static XE *xi_table(const XE *e, const char *x) {
    XE *a, *b;
    if (e->k == XE_FN && xe_linear(e->a[0], x, &a, &b)) {
        XE *u = e->a[0], *F = NULL;
        switch (e->f) {
        case F_SIN: F = xe_neg(xe_fn(F_COS, u)); break;
        case F_COS: F = xe_fn(F_SIN, u); break;
        case F_TAN: F = xe_neg(xe_fn(F_LOG, xe_fn(F_COS, u))); break;
        case F_EXP: F = (XE *)e; break;
        case F_LOG: F = xe_sub(xe_mul2(u, xe_fn(F_LOG, u)), u); break;
        case F_SINH: F = xe_fn(F_COSH, u); break;
        case F_COSH: F = xe_fn(F_SINH, u); break;
        case F_TANH: F = xe_fn(F_LOG, xe_fn(F_COSH, u)); break;
        case F_ASIN: F = xe_add2(xe_mul2(u, xe_fn(F_ASIN, u)), xe_sqrt(xe_sub(xe_int(1), xe_powi(u, 2)))); break;
        case F_ACOS: F = xe_sub(xe_mul2(u, xe_fn(F_ACOS, u)), xe_sqrt(xe_sub(xe_int(1), xe_powi(u, 2)))); break;
        case F_ATAN: F = xe_sub(xe_mul2(u, xe_fn(F_ATAN, u)), xe_mul2(xe_frac(1, 2), xe_fn(F_LOG, xe_add2(xe_int(1), xe_powi(u, 2))))); break;
        case F_ASINH: F = xe_sub(xe_mul2(u, xe_fn(F_ASINH, u)), xe_sqrt(xe_add2(xe_powi(u, 2), xe_int(1)))); break;
        case F_ACOSH: F = xe_sub(xe_mul2(u, xe_fn(F_ACOSH, u)), xe_sqrt(xe_sub(xe_powi(u, 2), xe_int(1)))); break;
        case F_ATANH: F = xe_add2(xe_mul2(u, xe_fn(F_ATANH, u)), xe_mul2(xe_frac(1, 2), xe_fn(F_LOG, xe_sub(xe_int(1), xe_powi(u, 2))))); break;
        default: return NULL;
        }
        return xe_div(F, a);
    }
    if (e->k == XE_SYM) return xe_mul2(xe_frac(1, 2), xe_powi((XE *)e, 2));
    if (e->k == XE_POW) {
        XE *B = e->a[0], *n = e->a[1];
        if (!xe_has(n, x) && xe_linear(B, x, &a, &b)) {
            if (xe_is0(xe_add2(n, xe_int(1)))) return xe_div(xe_fn(F_LOG, B), a);
            XE *n1 = xe_add2(n, xe_int(1));
            return xe_div(xe_pow(B, n1), xe_mul2(n1, a));
        }
        if (!xe_has(B, x) && xe_linear(n, x, &a, &b)) return xe_div((XE *)e, xe_mul2(a, xe_fn(F_LOG, B)));
        /* (c0 + c2 x^2)^(+-1/2) e potencias trigonometricas simples */
        if (n->k == XE_NUM && !xq_isint(&n->q) && xz_cmp_i(&n->q.d, 2) == 0 && (xz_cmp_i(&n->q.n, 1) == 0 || xz_cmp_i(&n->q.n, -1) == 0)) {
            XqP p = {0, -1};
            if (xe_to_qpoly(B, x, &p) && p.d == 2 && xq_is0(&p.c[1])) {
                const int c0s = xq_sgn(&p.c[0]), c2s = xq_sgn(&p.c[2]);
                XE *c0 = xe_numq(&p.c[0]), *c2 = xe_numq(&p.c[2]), *X = xe_sym(x), *I = NULL;
                /* I = integral de (c0 + c2 x^2)^(-1/2) */
                if (c2s < 0 && c0s > 0) I = xe_div(xe_fn(F_ASIN, xe_mul2(X, xe_sqrt(xe_div(xe_neg(c2), c0)))), xe_sqrt(xe_neg(c2)));
                else if (c2s > 0 && c0s > 0) I = xe_div(xe_fn(F_ASINH, xe_mul2(X, xe_sqrt(xe_div(c2, c0)))), xe_sqrt(c2));
                else if (c2s > 0 && c0s < 0) I = xe_div(xe_fn(F_ACOSH, xe_mul2(X, xe_sqrt(xe_div(c2, xe_neg(c0))))), xe_sqrt(c2));
                if (I) {
                    if (xq_sgn(&n->q) < 0) return I;
                    return xe_add2(xe_mul2(xe_mul2(xe_frac(1, 2), X), (XE *)e), xe_mul2(xe_mul2(xe_frac(1, 2), c0), I));
                }
            }
        }
        if (B->k == XE_FN && xe_linear(B->a[0], x, &a, &b) && xe_isint(n)) {
            const long long k = xz_get_i64(&n->q.n); XE *u = B->a[0];
            if (B->f == F_COS && k == -2) return xe_div(xe_fn(F_TAN, u), a);
            if (B->f == F_SIN && k == -2) return xe_neg(xe_div(xe_div(xe_fn(F_COS, u), xe_fn(F_SIN, u)), a));
            if (B->f == F_TAN && k == 2) return xe_div(xe_sub(xe_fn(F_TAN, u), u), a);
            if (B->f == F_COS && k == -1) return xe_div(xe_fn(F_LOG, xe_add2(xe_powi(xe_fn(F_COS, u), -1), xe_fn(F_TAN, u))), a);
            if (B->f == F_SIN && k == -1) return xe_neg(xe_div(xe_fn(F_LOG, xe_add2(xe_powi(xe_fn(F_SIN, u), -1), xe_div(xe_fn(F_COS, u), xe_fn(F_SIN, u)))), a));
            if (B->f == F_COSH && k == -2) return xe_div(xe_fn(F_TANH, u), a);
        }
    }
    return NULL;
}
/* sistema linear exato em Q: A (n x n, por linhas) x = b; 0 se singular */
static int xq_solve(Xq *A, Xq *b, int n) {
    Xq t = {{0}, {0}}, f = {{0}, {0}};
    for (int c = 0; c < n; c++) {
        int p = -1; for (int r = c; r < n; r++) if (!xq_is0(&A[r * n + c])) { p = r; break; }
        if (p < 0) return 0;
        if (p != c) { for (int k = 0; k < n; k++) { Xq s = A[p * n + k]; A[p * n + k] = A[c * n + k]; A[c * n + k] = s; } Xq s = b[p]; b[p] = b[c]; b[c] = s; }
        for (int r = 0; r < n; r++) {
            if (r == c || xq_is0(&A[r * n + c])) continue;
            xq_div(&f, &A[r * n + c], &A[c * n + c]);
            for (int k = c; k < n; k++) { xq_mul(&t, &f, &A[c * n + k]); xq_sub(&A[r * n + k], &A[r * n + k], &t); }
            xq_mul(&t, &f, &b[c]); xq_sub(&b[r], &b[r], &t);
        }
        xm_tick();
    }
    for (int i = 0; i < n; i++) xq_div(&b[i], &b[i], &A[i * n + i]);
    return 1;
}
/* integral de delta / f^j, f = a x^2 + b x + c (Delta = 4ac - b^2 != 0) */
static XE *xi_quad_power(const Xq *a, const Xq *b, const Xq *c, int j, const char *x) {
    XE *X = xe_sym(x), *A = xe_numq(a), *B = xe_numq(b), *C = xe_numq(c);
    XE *f = xe_add(( XE *[]){xe_mul2(A, xe_powi(X, 2)), xe_mul2(B, X), C}, 3);
    Xq D = {{0}, {0}}, t = {{0}, {0}}, four = xq_of(4); xq_mul(&D, a, c); xq_mul(&D, &D, &four); xq_mul(&t, b, b); xq_sub(&D, &D, &t);
    XE *De = xe_numq(&D), *lin = xe_add2(xe_mul2(xe_int(2), xe_mul2(A, X)), B);
    if (j == 1) {
        if (xq_sgn(&D) > 0) { XE *s = xe_sqrt(De); return xe_mul2(xe_div(xe_int(2), s), xe_fn(F_ATAN, xe_div(lin, s))); }
        XE *s = xe_sqrt(xe_neg(De));
        return xe_mul2(xe_powi(s, -1), xe_fn(F_LOG, xe_div(xe_sub(lin, s), xe_add2(lin, s))));
    }
    /* I_j = lin / ((j-1) D f^(j-1)) + 2(2j-3) a / ((j-1) D) I_(j-1) */
    XE *t1 = xe_div(lin, xe_mul2(xe_mul2(xe_int(j - 1), De), xe_powi(f, j - 1)));
    XE *k2 = xe_div(xe_mul2(xe_int(2 * (2 * j - 3)), A), xe_mul2(xe_int(j - 1), De));
    return xe_add2(t1, xe_mul2(k2, xi_quad_power(a, b, c, j - 1, x)));
}
/* funcao racional por fracoes parciais */
static XE *xi_ratint(const XE *e, const char *x) {
    XqP N = {0, -1}, D = {0, -1};
    if (!xe_to_ratfun(e, x, &N, &D) || D.d < 1) return NULL;
    XqP q = {0, -1}, r = {0, -1}; xqp_divmod(&q, &r, &N, &D);
    XE *res = xi_int(xe_from_qpoly(&q, x), x, 1);
    if (!res) return NULL;
    if (r.d < 0) return res;
    Xq cont = {{0}, {0}}; XzFac fac[64]; const int nf = xqp_factor(&D, &cont, fac, 64);
    for (int i = 0; i < nf; i++) if (fac[i].f.d > 2) return NULL;      /* fator irredutivel de grau >= 3: soma sobre raizes, fora daqui */
    /* r/cont = sum A_ij / f_i^j; D' = prod f_i^e_i */
    XqP Dp = xqp_const(1), *F = (XqP *)xm_alloc(sizeof(XqP) * (size_t)nf);
    for (int i = 0; i < nf; i++) { F[i] = xqp_from_z(&fac[i].f); for (int k = 0; k < fac[i].e; k++) { XqP m = xqp_mul(&Dp, &F[i]); xqp_set(&Dp, &m); } }
    const int n = Dp.d;
    Xq ic = {{0}, {0}}; xq_inv(&ic, &cont); XqP rr = xqp_scale(&r, &ic);
    Xq *A = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(n * n)), *bv = (Xq *)xm_alloc(sizeof(Xq) * (size_t)n);
    for (int i = 0; i < n * n; i++) xq_set_i(&A[i], 0);
    for (int i = 0; i < n; i++) { xq_set_i(&bv[i], 0); if (i <= rr.d) xq_copy(&bv[i], &rr.c[i]); }
    int col = 0;
    for (int i = 0; i < nf; i++) for (int j = 1; j <= fac[i].e; j++) {
        /* cofator D'/f_i^j */
        XqP fj = xqp_const(1); for (int k = 0; k < j; k++) { XqP m = xqp_mul(&fj, &F[i]); xqp_set(&fj, &m); }
        XqP cof = {0, -1}; xqp_divmod(&cof, NULL, &Dp, &fj);
        for (int d = 0; d < F[i].d; d++) {      /* incognita: coeficiente de x^d em A_ij */
            for (int k = 0; k <= cof.d; k++) xq_copy(&A[(k + d) * n + col], &cof.c[k]);
            col++;
        }
        xqp_free(&fj); xqp_free(&cof);
    }
    if (!xq_solve(A, bv, n)) return NULL;
    col = 0;
    for (int i = 0; i < nf; i++) for (int j = 1; j <= fac[i].e; j++) {
        if (F[i].d == 1) {
            Xq al = {{0}, {0}}; xq_copy(&al, &bv[col++]);
            if (xq_is0(&al)) continue;
            XE *f = xe_from_qpoly(&F[i], x), *a = xe_numq(&F[i].c[1]), *t;
            if (j == 1) t = xe_mul2(xe_div(xe_numq(&al), a), xe_fn(F_LOG, f));
            else t = xe_mul2(xe_div(xe_numq(&al), xe_mul2(a, xe_int(1 - j))), xe_powi(f, 1 - j));
            res = xe_add2(res, t);
        } else {
            Xq gam = {{0}, {0}}, bet = {{0}, {0}}; xq_copy(&gam, &bv[col]); xq_copy(&bet, &bv[col + 1]); col += 2;
            const Xq *c0 = &F[i].c[0], *b0 = &F[i].c[1], *a0 = &F[i].c[2];
            /* A = beta x + gamma = (beta/2a) f' + (gamma - beta b/(2a)) */
            Xq k1 = {{0}, {0}}, two = xq_of(2), t = {{0}, {0}}, dl = {{0}, {0}};
            xq_mul(&t, &two, a0); xq_div(&k1, &bet, &t);
            xq_mul(&t, &k1, b0); xq_sub(&dl, &gam, &t);
            XE *f = xe_from_qpoly(&F[i], x);
            if (!xq_is0(&k1)) res = xe_add2(res, j == 1 ? xe_mul2(xe_numq(&k1), xe_fn(F_LOG, f)) : xe_mul2(xe_div(xe_numq(&k1), xe_int(1 - j)), xe_powi(f, 1 - j)));
            if (!xq_is0(&dl)) res = xe_add2(res, xe_mul2(xe_numq(&dl), xi_quad_power(a0, b0, c0, j, x)));
        }
    }
    return res;
}
/* produto de sin/cos de argumentos lineares (com potencias inteiras positivas) -> soma de sin/cos */
static XE *xi_trig_linearize(const XE *e, const char *x) {
    const int n = e->k == XE_MUL ? e->n : 1;
    XE *const *f = e->k == XE_MUL ? e->a : (XE *const *)&e;
    XE *c = xe_int(1); XE *list[64]; int nl = 0;
    for (int i = 0; i < n; i++) {
        XE *b, *p; xe_split_pow(f[i], &b, &p);
        if (!xe_has(f[i], x)) { c = xe_mul2(c, f[i]); continue; }
        long long k = 1;
        if (p) { if (!xe_isint(p) || xq_sgn(&p->q) <= 0 || xz_cmp_i(&p->q.n, 12) > 0) return NULL; k = xz_get_i64(&p->q.n); }
        XE *aa, *bb;
        if (b->k != XE_FN || (b->f != F_SIN && b->f != F_COS) || !xe_linear(b->a[0], x, &aa, &bb)) return NULL;
        for (long long j = 0; j < k; j++) { if (nl >= 64) return NULL; list[nl++] = b; }
    }
    if (nl < 2) return NULL;
    /* soma de termos (coeficiente, sin|cos, argumento): dobra a lista da esquerda para a direita */
    XE *acc = list[0];
    for (int i = 1; i < nl; i++) {
        XE *B = list[i]; XE *sum = xe_int(0);
        const int ta = acc->k == XE_ADD ? acc->n : 1;
        for (int k = 0; k < ta; k++) {
            XE *term = acc->k == XE_ADD ? acc->a[k] : acc, *cc, *A;
            xe_split_const(term, x, &cc, &A);
            if (A->k != XE_FN) { sum = xe_add2(sum, xe_mul2(term, B)); continue; }
            XE *u = A->a[0], *v = B->a[0], *dm = xe_expand(xe_sub(u, v)), *dp = xe_expand(xe_add2(u, v)), *r;
            if (A->f == F_SIN && B->f == F_SIN) r = xe_mul2(xe_frac(1, 2), xe_sub(xe_fn(F_COS, dm), xe_fn(F_COS, dp)));
            else if (A->f == F_COS && B->f == F_COS) r = xe_mul2(xe_frac(1, 2), xe_add2(xe_fn(F_COS, dm), xe_fn(F_COS, dp)));
            else if (A->f == F_SIN) r = xe_mul2(xe_frac(1, 2), xe_add2(xe_fn(F_SIN, dp), xe_fn(F_SIN, dm)));
            else r = xe_mul2(xe_frac(1, 2), xe_sub(xe_fn(F_SIN, dp), xe_fn(F_SIN, dm)));
            sum = xe_add2(sum, xe_expand(xe_mul2(cc, r)));
        }
        acc = sum;
    }
    return xe_expand(xe_mul2(c, acc));
}
static XE *xi_byparts_poly(const XE *P, const XE *g, const char *x) {
    /* integral de P(x) g(x) com g de primitivas repetidas conhecidas: sum (-1)^k P^(k) G_(k+1) */
    XE *res = xe_int(0), *D = (XE *)P, *G = (XE *)g;
    for (int k = 0; k < 60 && !xe_is0(D); k++) {
        XE *gc, *gr; xe_split_const(G, x, &gc, &gr);
        G = xi_table(gr, x);
        if (!G) return NULL;
        G = xe_mul2(gc, G);
        res = xe_add2(res, xe_mul2(xe_int(k & 1 ? -1 : 1), xe_mul2(D, G)));
        D = xe_expand(xe_diff(D, x));
    }
    return xe_is0(D) ? res : NULL;
}
static int g_xi_depth_cut;
static XE *xi_int(const XE *e, const char *x, int depth) {
    if (depth > 8) { g_xi_depth_cut = 1; return NULL; }
    xm_tick();
    if (!xe_has(e, x)) return xe_mul2((XE *)e, xe_sym(x));
    if (e->k == XE_ADD) {
        XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n);
        for (int i = 0; i < e->n; i++) { t[i] = xi_int(e->a[i], x, depth + 1); if (!t[i]) return NULL; }
        return xe_add(t, e->n);
    }
    XE *c, *r; xe_split_const(e, x, &c, &r);
    if (!xe_is1(c)) { XE *F = xi_int(r, x, depth); return F ? xe_mul2(c, F) : NULL; }
    XE *F = xi_table(e, x);
    if (F) return F;
    /* funcao racional */
    { XqP N = {0, -1}, D = {0, -1}; if (xe_to_ratfun(e, x, &N, &D) && D.d >= 1) { F = xi_ratint(e, x); if (F) return F; } }
    /* produto: polinomio vezes uma funcao de primitivas conhecidas; exp*sin; trig */
    if (e->k == XE_MUL) {
        XE *poly = xe_int(1), *rest = xe_int(1); int nrest = 0;
        for (int i = 0; i < e->n; i++) { if (xe_poly_deg(e->a[i], x) >= 0) poly = xe_mul2(poly, e->a[i]); else { rest = xe_mul2(rest, e->a[i]); nrest++; } }
        if (nrest == 1 && !xe_is1(poly)) {
            XE *a, *b;
            if (rest->k == XE_FN && (rest->f == F_EXP || rest->f == F_SIN || rest->f == F_COS || rest->f == F_SINH || rest->f == F_COSH) && xe_linear(rest->a[0], x, &a, &b)) { F = xi_byparts_poly(xe_expand(poly), rest, x); if (F) return F; }
            if (rest->k == XE_POW && !xe_has(rest->a[0], x) && xe_linear(rest->a[1], x, &a, &b)) { F = xi_byparts_poly(xe_expand(poly), rest, x); if (F) return F; }
        }
        /* exp(u) * sin|cos(v) */
        if (e->n == 2 && e->a[0]->k == XE_FN && e->a[1]->k == XE_FN) {
            XE *E = e->a[0]->f == F_EXP ? e->a[0] : e->a[1]->f == F_EXP ? e->a[1] : NULL, *T = E == e->a[0] ? e->a[1] : e->a[0];
            XE *a, *b, *cc, *d;
            if (E && (T->f == F_SIN || T->f == F_COS) && xe_linear(E->a[0], x, &a, &b) && xe_linear(T->a[0], x, &cc, &d)) {
                XE *den = xe_add2(xe_powi(a, 2), xe_powi(cc, 2)), *s = xe_fn(F_SIN, T->a[0]), *co = xe_fn(F_COS, T->a[0]);
                XE *num = T->f == F_SIN ? xe_sub(xe_mul2(a, s), xe_mul2(cc, co)) : xe_add2(xe_mul2(a, co), xe_mul2(cc, s));
                return xe_div(xe_mul2(E, num), den);
            }
        }
    }
    {   /* produtos e potencias de sin/cos */
        XE *L = xi_trig_linearize(e, x);
        if (L && !xe_eq(L, e)) { F = xi_int(L, x, depth + 1); if (F) return F; }
        if (e->k == XE_POW && e->a[0]->k == XE_FN && (e->a[0]->f == F_SIN || e->a[0]->f == F_COS)) { XE *M = xe_node(XE_MUL, 1); M->a[0] = (XE *)e; M->n = 1; L = xi_trig_linearize(M, x); if (L) { F = xi_int(L, x, depth + 1); if (F) return F; } }
    }
    /* substituicao: e = g(u) u' */
    {
        XE *cand[64]; int nc = 0;
        /* candidatos: argumentos de funcoes e bases de potencias (de dentro para fora) */
        XE *stack[256]; int ns = 0; stack[ns++] = (XE *)e;
        while (ns && nc < 64) {
            XE *t = stack[--ns];
            if (t->k == XE_FN && xe_has(t->a[0], x) && !xe_issym(t->a[0], x)) cand[nc++] = t->a[0];
            if (t->k == XE_FN && xe_has(t, x) && nc < 64) cand[nc++] = t;
            if (t->k == XE_POW && xe_has(t->a[0], x) && !xe_issym(t->a[0], x) && nc < 64) cand[nc++] = t->a[0];
            for (int i = 0; i < t->n && ns < 256; i++) stack[ns++] = t->a[i];
        }
        XE *g_xc_T = xe_sym("__u");      /* simbolo da substituicao (a arvore vive so no pedido) */
        for (int i = 0; i < nc; i++) {
            XE *u = cand[i], *du = xe_diff(u, x);
            if (xe_is0(du)) continue;
            XE *q = xe_div((XE *)e, du);
            XE *qs = xe_replace(q, u, g_xc_T);
            if (xe_has(qs, x)) { qs = xe_replace(xe_expand(q), u, g_xc_T); }
            if (xe_has(qs, x)) { XE *qq = xe_simplify(q); qs = xe_replace(qq, u, g_xc_T); }
            if (xe_has(qs, x)) continue;
            XE *G = xi_int(qs, "__u", depth + 1);
            if (G) return xe_replace(G, g_xc_T, u);
        }
    }
    /* partes: P(x) * (log|atan|asin|acos)(...) */
    {
        XE *poly = xe_int(1), *L = NULL; int ok = 1;
        const int n = e->k == XE_MUL ? e->n : 1;
        for (int i = 0; i < n; i++) {
            XE *f = e->k == XE_MUL ? e->a[i] : (XE *)e;
            if (xe_poly_deg(f, x) >= 0) poly = xe_mul2(poly, f);
            else if (!L && f->k == XE_FN && (f->f == F_LOG || f->f == F_ATAN || f->f == F_ASIN || f->f == F_ACOS || f->f == F_ASINH || f->f == F_ATANH)) L = f;
            else if (!L && f->k == XE_POW && f->a[0]->k == XE_FN && f->a[0]->f == F_LOG && xe_isint(f->a[1]) && xq_sgn(&f->a[1]->q) > 0) L = f;
            else ok = 0;
        }
        if (ok && L) {
            XE *Q = xi_int(xe_expand(poly), x, depth + 1);
            if (Q) { XE *rest = xi_int(xe_expand(xe_mul2(Q, xe_diff(L, x))), x, depth + 1); if (rest) return xe_sub(xe_mul2(Q, L), rest); }
        }
    }
    /* ultima tentativa: expandir */
    XE *ex = xe_expand(e);
    if (!xe_eq(ex, e)) return xi_int(ex, x, depth + 1);
    return NULL;
}
/* confere F' = f em pontos; 1 conferido, 0 diferente, -1 nao deu para avaliar */
static int xi_check(const XE *F, const XE *f, const char *x) {
    XE *d = xe_diff(F, x);
    const char *s[32]; const int ns = xe_syms(f, s, 0, 32);
    int seen = 0;
    for (int trial = 0; trial < 12 && seen < 5; trial++) {
        XeVal env[33]; int n = 0;
        for (int i = 0; i < ns; i++) { env[n].name = s[i]; env[n].v = !strcmp(s[i], x) ? 0.31 + 0.137 * trial : 1.3 + 0.21 * i; n++; }
        const double a = xe_eval(d, env, n), b = xe_eval(f, env, n);
        if (!xm_finite(a) || !xm_finite(b)) continue;
        seen++;
        if (fabs(a - b) > 1e-7 * (1 + fabs(b))) return 0;
    }
    return seen ? 1 : -1;
}

/* ================= integral numerica (dupla exponencial) ================= */
typedef struct { const XE *f; const char *x; XeVal env[16]; int nenv; int evals; } XiNum;
static double xn_f(XiNum *N, double t) { N->env[0].v = t; N->evals++; return xe_eval(N->f, N->env, N->nenv); }
/* kind: 0 [a,b], 1 [a, inf), 2 (-inf, b], 3 (-inf, inf). err estimado em *err */
/* um no da regra: abscissa e peso no parametro t; 0 se cai fora (borda ou estouro) */
static int xm_quad_node(int kind, double a, double b, double t, double *x, double *w) {
    const double sh = sinh(t), ch = cosh(t), u = M_PI / 2 * sh;
    if (fabs(u) > 700) return 0;
    if (kind == 0) {
        /* distancia ate a borda calculada direto: nao avalia a funcao exatamente na borda singular */
        const double e2 = exp(2 * fabs(u)), d = (b - a) / (e2 + 1), c = cosh(u);
        *x = u > 0 ? b - d : a + d;
        if (d <= 0 || *x <= a || *x >= b) return 0;
        *w = (b - a) / 2 * M_PI / 2 * ch / (c * c);
        return 1;
    }
    if (kind == 1 || kind == 2) { const double ex = exp(u); *x = kind == 1 ? a + ex : b - ex; *w = ex * M_PI / 2 * ch; if (kind == 1 ? *x <= a : *x >= b) return 0; return 1; }
    *x = sinh(u); *w = cosh(u) * M_PI / 2 * ch; return 1;
}
static double xm_quad(XiNum *N, double a, double b, int kind, double *err) {
    double prev = 0, h = 1.0, res = 0;
    *err = INFINITY;
    for (int level = 0; level < 11; level++) {
        double s = 0; int bad = 0;
        for (int k = level ? 1 : 0; ; k += level ? 2 : 1) {
            const double t = k * h;
            if (t > 6.6) break;
            double part = 0; int any = 0;
            for (int sg = 1; sg >= -1; sg -= 2) {
                if (k == 0 && sg < 0) break;
                double x, w;
                if (!xm_quad_node(kind, a, b, sg * t, &x, &w)) continue;
                any = 1;
                const double fx = xn_f(N, x);
                if (!xm_finite(fx)) { if (w > 1e-250) bad = 1; continue; }
                part += fx * w;
            }
            s += part;
            if (!any && t > 1) break;
            if (t > 2 && fabs(part) < 1e-300) break;
        }
        if (bad && level > 5) { *err = INFINITY; return NAN; }
        res = level == 0 ? s * h : prev / 2 + s * h;
        if (level > 3) { *err = fabs(res - prev); if (*err < 1e-12 * (1 + fabs(res))) return res; }
        prev = res; h /= 2;
        xm_tick();
    }
    return res;
}

/* ================= series ================= */
typedef struct { XE **c; int v, n; } XSer;      /* sum c[i] t^(v+i) + O(t^(v+n)) */
static XE *xr_simp(XE *e) { return xe_expand(e); }
static int xr_iszero(XE *e) { if (xe_is0(e)) return 1; if (e->k == XE_NUM) return 0; return xe_numzero(e); }
static XSer xr_new(int v, int n) { XSer s; s.v = v; s.n = n < 0 ? 0 : n; s.c = (XE **)xm_alloc(sizeof(XE *) * (size_t)(s.n + 1)); for (int i = 0; i < s.n; i++) s.c[i] = xe_int(0); return s; }
static void xr_norm(XSer *s) {
    int k = 0; while (k < s->n && xr_iszero(s->c[k])) k++;
    if (k) { for (int i = k; i < s->n; i++) s->c[i - k] = s->c[i]; s->n -= k; s->v += k; }
}
static XSer xr_const(XE *c, int N) { XSer s = xr_new(0, N); s.c[0] = c; return s; }
static XSer xr_add(XSer a, XSer b) {
    const int v = a.v < b.v ? a.v : b.v, top = (a.v + a.n < b.v + b.n ? a.v + a.n : b.v + b.n);
    XSer r = xr_new(v, top - v);
    for (int i = 0; i < r.n; i++) { const int p = v + i; XE *x = (p >= a.v && p < a.v + a.n) ? a.c[p - a.v] : xe_int(0), *y = (p >= b.v && p < b.v + b.n) ? b.c[p - b.v] : xe_int(0); r.c[i] = xr_simp(xe_add2(x, y)); }
    return r;
}
static XSer xr_scale(XSer a, XE *k) { XSer r = xr_new(a.v, a.n); for (int i = 0; i < a.n; i++) r.c[i] = xr_simp(xe_mul2(a.c[i], k)); return r; }
static XSer xr_mul(XSer a, XSer b) {
    const int n = a.n < b.n ? a.n : b.n; XSer r = xr_new(a.v + b.v, n);
    for (int k = 0; k < n; k++) { XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)(k + 1)); for (int i = 0; i <= k; i++) t[i] = xe_mul2(a.c[i], b.c[k - i]); r.c[k] = xr_simp(xe_add(t, k + 1)); }
    xm_tick();
    return r;
}
static void xr_fail(const char *why) { xm_fail("series: %s", why); }
static XSer xr_inv(XSer a) {
    xr_norm(&a);
    if (!a.n) xr_fail("division by a quantity that is zero to the computed order. Ask for more terms (order) or rewrite the expression.");
    XSer r = xr_new(-a.v, a.n);
    XE *i0 = xe_powi(a.c[0], -1); r.c[0] = xr_simp(i0);
    for (int k = 1; k < a.n; k++) { XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)k); for (int j = 1; j <= k; j++) t[j - 1] = xe_mul2(a.c[j], r.c[k - j]); r.c[k] = xr_simp(xe_neg(xe_mul2(i0, xe_add(t, k)))); }
    return r;
}
/* parte de valuacao >= 0 com termo constante separado: a = c0 + u (u sem termo constante), em n termos a partir de t^0 */
static void xr_split0(XSer a, int N, XE **c0, XSer *u) {
    if (a.v < 0) { xr_norm(&a); if (a.v < 0) xr_fail("essential singularity (a function of something that goes to infinity, like exp(1/x)); no power series."); }
    const int n = a.v + a.n < N ? a.v + a.n : N;
    *u = xr_new(0, n); *c0 = xe_int(0);
    for (int i = 0; i < n; i++) { const int p = i - a.v; XE *c = (p >= 0 && p < a.n) ? a.c[p] : xe_int(0); if (i == 0) *c0 = c; else u->c[i] = c; }
}
static XSer xr_exp0(XSer u) {      /* exp(u), u sem termo constante */
    XSer b = xr_new(0, u.n); if (u.n) b.c[0] = xe_int(1);
    for (int k = 1; k < u.n; k++) { XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)k); for (int j = 1; j <= k; j++) t[j - 1] = xe_mul2(xe_int(j), xe_mul2(u.c[j], b.c[k - j])); b.c[k] = xr_simp(xe_mul2(xe_frac(1, k), xe_add(t, k))); }
    return b;
}
static XSer xr_exp(XSer a, int N) { XE *c0; XSer u; xr_split0(a, N, &c0, &u); XSer b = xr_exp0(u); return xe_is0(c0) ? b : xr_scale(b, xe_fn(F_EXP, c0)); }
static XSer xr_log1p0(XSer u) {      /* log(1+u), u sem termo constante */
    XSer b = xr_new(0, u.n);
    for (int k = 1; k < u.n; k++) { XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)k); int m = 0; t[m++] = xe_mul2(xe_int(k), u.c[k]); for (int j = 1; j < k; j++) t[m++] = xe_neg(xe_mul2(xe_int(j), xe_mul2(b.c[j], u.c[k - j]))); b.c[k] = xr_simp(xe_mul2(xe_frac(1, k), xe_add(t, m))); }
    return b;
}
static XSer xr_log(XSer a, int N) {
    xr_norm(&a);
    if (!a.n) xr_fail("log of a quantity that is zero to the computed order; ask for more terms.");
    /* a = c t^v (1 + w) */
    XE *c = a.c[0]; XSer w = xr_new(0, a.n);
    XE *ic = xe_powi(c, -1);
    for (int i = 1; i < a.n; i++) w.c[i] = xr_simp(xe_mul2(a.c[i], ic));
    XSer b = xr_log1p0(w);
    XE *k = xe_fn(F_LOG, c);
    if (a.v) k = xe_add2(k, xe_mul2(xe_int(a.v), xe_sym("__L")));
    b.c[0] = xr_simp(xe_add2(b.c[0], k));
    (void)N; return b;
}
static void xr_sincos0(XSer u, XSer *s, XSer *c) {
    *s = xr_new(0, u.n); *c = xr_new(0, u.n); if (u.n) c->c[0] = xe_int(1);
    for (int k = 1; k < u.n; k++) {
        XE **t1 = (XE **)xm_alloc(sizeof(XE *) * (size_t)k), **t2 = (XE **)xm_alloc(sizeof(XE *) * (size_t)k);
        for (int j = 1; j <= k; j++) { t1[j - 1] = xe_mul2(xe_int(j), xe_mul2(u.c[j], c->c[k - j])); t2[j - 1] = xe_mul2(xe_int(-j), xe_mul2(u.c[j], s->c[k - j])); }
        s->c[k] = xr_simp(xe_mul2(xe_frac(1, k), xe_add(t1, k))); c->c[k] = xr_simp(xe_mul2(xe_frac(1, k), xe_add(t2, k)));
    }
}
static XSer xr_deriv(XSer a) {      /* d/dt, para series de valuacao >= 0 em forma t^0 */
    XSer r = xr_new(0, a.n - 1 > 0 ? a.n - 1 : 0);
    for (int i = 1; i < a.n; i++) r.c[i - 1] = xr_simp(xe_mul2(xe_int(i), a.c[i]));
    return r;
}
static XSer xr_integ(XSer a, XE *c0) { XSer r = xr_new(0, a.n + 1); r.c[0] = c0; for (int i = 0; i < a.n; i++) r.c[i + 1] = xr_simp(xe_mul2(xe_frac(1, i + 1), a.c[i])); return r; }
static XSer xr_of(const XE *e, const char *t, int N);
static XSer xr_powser(XSer a, XE *ex, int N) {
    if (xe_isint(ex) && xz_cmp_i(&ex->q.n, 200) <= 0 && xz_cmp_i(&ex->q.n, -200) >= 0) {
        long long k = xz_get_i64(&ex->q.n);
        XSer b = k < 0 ? xr_inv(a) : a; if (k < 0) k = -k;
        XSer r = xr_const(xe_int(1), N);
        for (; k; k >>= 1) { if (k & 1) r = xr_mul(r, b); if (k > 1) b = xr_mul(b, b); }
        return r;
    }
    xr_norm(&a);
    if (!a.n) xr_fail("power of a quantity that is zero to the computed order.");
    /* a = c t^v (1+w): a^e = c^e t^(v e) (1+w)^e */
    XE *ve = xe_mul2(xe_int(a.v), ex);
    if (!xe_isint(ve)) xr_fail("fractional power of t (a Puiseux series); not supported. For a limit this often means a one-sided root: try the limit with dir=+ or a substitution.");
    XE *c = a.c[0]; XSer w = xr_new(0, a.n); XE *ic = xe_powi(c, -1);
    for (int i = 1; i < a.n; i++) w.c[i] = xr_simp(xe_mul2(a.c[i], ic));
    XSer l = xr_log1p0(w), m = xr_exp0(xr_scale(l, ex));
    XSer r = xr_scale(m, xe_pow(c, ex));
    r.v = (int)xz_get_i64(&ve->q.n);
    (void)N; return r;
}
static XSer xr_of(const XE *e, const char *t, int N) {
    xm_tick();
    if (!xe_has(e, t)) return xr_const((XE *)e, N);
    switch (e->k) {
    case XE_SYM: { XSer s = xr_new(1, N); s.c[0] = xe_int(1); return s; }
    case XE_ADD: { XSer s = xr_of(e->a[0], t, N); for (int i = 1; i < e->n; i++) s = xr_add(s, xr_of(e->a[i], t, N)); return s; }
    case XE_MUL: { XSer s = xr_of(e->a[0], t, N); for (int i = 1; i < e->n; i++) { XSer b = xr_of(e->a[i], t, N); xr_norm(&s); xr_norm(&b); s = xr_mul(s, b); } return s; }
    case XE_POW:
        if (!xe_has(e->a[1], t)) return xr_powser(xr_of(e->a[0], t, N), e->a[1], N);
        return xr_exp(xr_mul(xr_of(e->a[1], t, N), xr_log(xr_of(e->a[0], t, N), N)), N);
    case XE_FN: {
        XSer a = xr_of(e->a[0], t, N);
        switch (e->f) {
        case F_EXP: return xr_exp(a, N);
        case F_LOG: return xr_log(a, N);
        case F_SIN: case F_COS: case F_TAN: {
            XE *c0; XSer u, s, c; xr_split0(a, N, &c0, &u); xr_sincos0(u, &s, &c);
            XSer S = xe_is0(c0) ? s : xr_add(xr_scale(c, xe_fn(F_SIN, c0)), xr_scale(s, xe_fn(F_COS, c0)));
            XSer C = xe_is0(c0) ? c : xr_add(xr_scale(c, xe_fn(F_COS, c0)), xr_scale(s, xe_neg(xe_fn(F_SIN, c0))));
            if (e->f == F_SIN) return S;
            if (e->f == F_COS) return C;
            xr_norm(&S); return xr_mul(S, xr_inv(C));
        }
        case F_SINH: case F_COSH: case F_TANH: {
            XSer p = xr_exp(a, N), m = xr_exp(xr_scale(a, xe_int(-1)), N);
            XSer S = xr_scale(xr_add(p, xr_scale(m, xe_int(-1))), xe_frac(1, 2)), C = xr_scale(xr_add(p, m), xe_frac(1, 2));
            if (e->f == F_SINH) return S;
            if (e->f == F_COSH) return C;
            xr_norm(&S); return xr_mul(S, xr_inv(C));
        }
        case F_ATAN: case F_ASIN: case F_ACOS: case F_ASINH: case F_ATANH: case F_ACOSH: {
            if (e->f == F_ATAN) {
                xr_norm(&a);
                if (a.n && a.v < 0) {      /* atan(u) = sinal(u) pi/2 - atan(1/u) quando u vai ao infinito */
                    double sg = xe_eval(a.c[0], NULL, 0);
                    if (!xm_finite(sg) || sg == 0) xr_fail("atan of a quantity that goes to infinity with unknown sign.");
                    XSer ia = xr_inv(a);
                    XSer at = xr_of(xe_fn(F_ATAN, xe_sym("__s")), "__s", N);
                    /* composicao: atan(w) com w = ia (valuacao > 0): serie de atan em w */
                    XSer r = xr_const(xe_mul2(xe_frac(sg > 0 ? 1 : -1, 2), xe_pi()), N);
                    for (int i = 0; i < at.n && i < N; i++) {
                        const int p = at.v + i;
                        if (p <= 0 || xe_is0(at.c[i])) continue;
                        XSer pw = xr_const(xe_int(1), N); for (int q = 0; q < p; q++) pw = xr_mul(pw, ia);
                        r = xr_add(r, xr_scale(pw, xe_neg(at.c[i])));
                    }
                    return r;
                }
            }
            XE *c0; XSer u; xr_split0(a, N, &c0, &u);
            XSer full = u; full.c[0] = c0;
            XSer sq = xr_mul(full, full), d;
            switch (e->f) {
            case F_ATAN: d = xr_inv(xr_add(xr_const(xe_int(1), N), sq)); break;
            case F_ATANH: d = xr_inv(xr_add(xr_const(xe_int(1), N), xr_scale(sq, xe_int(-1)))); break;
            case F_ASIN: case F_ACOS: d = xr_powser(xr_add(xr_const(xe_int(1), N), xr_scale(sq, xe_int(-1))), xe_frac(-1, 2), N); break;
            case F_ASINH: d = xr_powser(xr_add(sq, xr_const(xe_int(1), N)), xe_frac(-1, 2), N); break;
            default: d = xr_powser(xr_add(sq, xr_const(xe_int(-1), N)), xe_frac(-1, 2), N); break;
            }
            if (e->f == F_ACOS) d = xr_scale(d, xe_int(-1));
            if (d.v < 0) xr_fail("the inverse function is singular at this point.");
            XSer dd = xr_new(0, N); for (int i = 0; i < N; i++) { const int p = i - d.v; dd.c[i] = (p >= 0 && p < d.n) ? d.c[p] : xe_int(0); } if (d.v + d.n < N) dd.n = d.v + d.n;
            XSer prod = xr_mul(dd, xr_deriv(full));
            return xr_integ(prod, xe_fn(e->f, c0));
        }
        case F_ABS: { xr_norm(&a); if (!a.n) return a; double sg = xe_eval(a.c[0], NULL, 0); if (xm_isnan(sg)) { XeVal env = {"__L", -50}; sg = xe_eval(a.c[0], &env, 1); } return sg < 0 ? xr_scale(a, xe_int(-1)) : a; }
        default: xr_fail("function without a series rule.");
        }
    }
    default: break;
    }
    xr_fail("unsupported expression.");
    return xr_new(0, 0);
}
/* serie de e em x em torno de x0 (x0 NULL: infinito, com t = 1/x), ate t^(order) */
static XSer xr_expand_at(const XE *e, const char *x, XE *x0, int sgn, int order, XE **tsub) {
    XE *T = xe_sym("__t"), *sub;
    if (x0) sub = xe_add2(x0, xe_mul2(xe_int(sgn), T));
    else sub = xe_mul2(xe_int(sgn), xe_powi(T, -1));
    *tsub = sub;
    XE *f = xe_subst(e, x, sub);
    XSer s = xr_new(0, 0);
    for (int extra = 4; extra <= 24; extra += 10) {
        s = xr_of(f, "__t", order + extra);
        xr_norm(&s);
        if (s.n && s.v + s.n > order) break;
    }
    return s;
}

/* ================= EDOs ================= */
/* resolve sistema linear com coeficientes simbolicos (pequeno): A x = b, eliminacao com simplificacao */
static int xe_solve_lin(XE **A, XE **b, int n) {
    for (int c = 0; c < n; c++) {
        int p = -1; for (int r = c; r < n; r++) if (!xr_iszero(A[r * n + c])) { p = r; break; }
        if (p < 0) return 0;
        if (p != c) { for (int k = 0; k < n; k++) { XE *s = A[p * n + k]; A[p * n + k] = A[c * n + k]; A[c * n + k] = s; } XE *s = b[p]; b[p] = b[c]; b[c] = s; }
        for (int r = 0; r < n; r++) {
            if (r == c || xr_iszero(A[r * n + c])) continue;
            XE *f = xe_div(A[r * n + c], A[c * n + c]);
            for (int k = c; k < n; k++) A[r * n + k] = xe_simplify(xe_sub(A[r * n + k], xe_mul2(f, A[c * n + k])));
            b[r] = xe_simplify(xe_sub(b[r], xe_mul2(f, b[c])));
        }
    }
    for (int i = 0; i < n; i++) b[i] = xe_simplify(xe_div(b[i], A[i * n + i]));
    return 1;
}
