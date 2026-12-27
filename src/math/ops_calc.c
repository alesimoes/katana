/* ---------- math/ops_calc.c: operacoes simbolicas, de polinomios e de calculo da ferramenta AdvancedMath ---------- */
static const char *const g_xm_expr_keys[] = {"expr", "expression", "f", "poly", "p", NULL};
static XE *xo_expr(void) { return xe_parse(xa_main(g_xm_expr_keys), "expr"); }
static const char *xo_var(const XE *e) { return xe_pick_var(e, xa_str("var", NULL)); }
static void xo_line(const char *label, const XE *e) { xm_p("%s", label); xm_put_e(e); xm_ps("\n"); }

static void xo_simplify(void) { XE *e = xo_expr(); xo_line("", xe_simplify(e)); }
static void xo_expand(void) { XE *e = xo_expr(); xo_line("", xe_expand(e)); }
static void xo_diff(void) {
    XE *e = xo_expr(); const char *x = xo_var(e);
    const long n = (long)xa_int("order", 1);
    if (n < 1 || n > 50) xm_fail("order must be 1..50.");
    for (long i = 0; i < n; i++) e = xe_diff(e, x);
    XE *s = xe_simplify(e);
    xm_p("d%s/d%s%s = ", n > 1 ? "^n" : "", x, n > 1 ? "^n" : ""); xm_put_e(s); xm_ps("\n");
    if (n > 1) xm_p("(order n = %ld)\n", n);
}
static void xo_evaluate(void) {
    XE *e = xo_expr();
    XJ *at = xa("at");
    if (at && at->t == XJ_OBJ) for (int i = 0; i < at->n; i++) {
        XE *v = xe_parse(xj_text(at->v[i]), "a value in at");
        e = xe_subst(e, at->k[i], v);
    }
    XE *s = xe_simplify(e);
    xo_line("exact: ", s);
    const double d = xe_eval(s, NULL, 0);
    if (xm_finite(d)) xm_p("decimal: %.15g\n", d);
    else { const char *v[8]; if (xe_syms(s, v, 0, 8)) xm_p("free symbols remain (%s...): give their values in at={\"%s\": ...}\n", v[0], v[0]); }
}
/* ---- polinomios ---- */
static XqP xo_qpoly(XE *e, const char *x, const char *what) {
    XqP p = {0, -1};
    if (!xe_to_qpoly(e, x, &p)) xm_fail("%s is not a polynomial in %s with rational coefficients. Pass var if the variable is another one.", what, x);
    return p;
}
/* ordem de impressao dos fatores: grau, depois coeficientes do lider para baixo */
static int xo_fac_cmp(const void *pa, const void *pb) {
    const XzFac *a = (const XzFac *)pa, *b = (const XzFac *)pb;
    if (a->f.d != b->f.d) return a->f.d < b->f.d ? -1 : 1;
    for (int i = a->f.d; i >= 0; i--) { const int c = xz_cmp(&a->f.c[i], &b->f.c[i]); if (c) return c; }
    return 0;
}
static void xo_factor_poly(void) {
    XE *e = xo_expr(); const char *x = xo_var(e);
    const char *mod = xa_str("modulus", NULL);
    XqP p = xo_qpoly(e, x, "expr");
    if (p.d < 1) { xo_line("constant: ", e); return; }
    if (mod) {
        Xz m = {0}; xz_arg(&m, mod, "modulus");
        if (xz_bits(&m) > 62 || !xz_isprime(&m)) xm_fail("modulus must be a prime below 2^62.");
        g_xp = xz_get_u64(&m);
        XzP pz = xzp_new(p.d); Xz t = {0};
        for (int i = 0; i <= p.d; i++) { Xz inv = {0}; if (!xz_invmod(&inv, &p.c[i].d, &m)) xm_fail("a denominator is divisible by the modulus."); xz_mulmod(&pz.c[i], &p.c[i].n, &inv, &m); }
        xzp_trim(&pz);
        XpP f = xpp_from_z(&pz); XpFac fac[256]; uint64_t lc; const int n = xpp_factor(&f, fac, 256, &lc);
        xm_p("over GF(%llu): ", (unsigned long long)g_xp);
        if (lc != 1) xm_p("%llu * ", (unsigned long long)lc);
        for (int i = 0; i < n; i++) { char *s = xpp_str(&fac[i].f, x); xm_p("%s(%s)", i ? " * " : "", s); if (fac[i].e > 1) xm_p("^%d", fac[i].e); }
        xm_ps("\n"); (void)t;
        xm_p("%d irreducible factor%s\n", n, n == 1 ? "" : "s");
        return;
    }
    Xq c = {{0}, {0}}; XzFac fac[256]; const int n = xqp_factor(&p, &c, fac, 256);
    qsort(fac, (size_t)n, sizeof fac[0], xo_fac_cmp);
    XmS s = {0};
    if (!xq_is1(&c)) { char *cs = xq_str(&c); xs_puts(&s, cs); if (n) xs_puts(&s, " * "); }
    for (int i = 0; i < n; i++) { char *fs = xzp_str(&fac[i].f, x); xs_printf(&s, "%s(%s)", i ? " * " : "", fs); if (fac[i].e > 1) xs_printf(&s, "^%d", fac[i].e); }
    xm_p("%s\n", xs_str(&s));
    if (n == 1 && fac[0].e == 1) xm_ps("irreducible over the rationals\n");
}
static void xo_roots(void) {
    XE *e = xo_expr(); const char *x = xo_var(e);
    { const char *eq = xa_str("expr", ""); const char *q = strchr(eq, '='); if (q) { char *l = xm_strndup(eq, (size_t)(q - eq)); e = xe_sub(xe_parse(l, "left side"), xe_parse(q + 1, "right side")); x = xo_var(e); } }
    XqP p = xo_qpoly(e, x, "expr");
    if (p.d < 1) xm_fail("the polynomial is constant: no roots to find.");
    Xq c = {{0}, {0}}; XzFac fac[256]; const int n = xqp_factor(&p, &c, fac, 256);
    qsort(fac, (size_t)n, sizeof fac[0], xo_fac_cmp);
    xm_p("roots of %s:\n", xqp_str(&p, x));
    for (int i = 0; i < n; i++) {
        XzP *f = &fac[i].f; char mult[40] = ""; if (fac[i].e > 1) snprintf(mult, sizeof mult, " (multiplicity %d)", fac[i].e);
        if (f->d == 1) { Xq r = {{0}, {0}}; xz_neg(&r.n, &f->c[0]); xz_copy(&r.d, &f->c[1]); xq_norm(&r); char *rs = xq_str(&r); xm_p("  %s = %s%s\n", x, rs, mult); continue; }
        if (f->d == 2) {
            XE *a, *b, *cc;
            Xq qa = {{0}, {0}}, qb = {{0}, {0}}, qc = {{0}, {0}}; xq_set_z(&qa, &f->c[2]); xq_set_z(&qb, &f->c[1]); xq_set_z(&qc, &f->c[0]);
            a = xe_numq(&qa); b = xe_numq(&qb); cc = xe_numq(&qc);
            XE *D = xe_sub(xe_powi(b, 2), xe_mul(( XE *[]){xe_int(4), a, cc}, 3));
            const int neg = D->k == XE_NUM && xq_sgn(&D->q) < 0;
            XE *re = xe_div(xe_neg(b), xe_mul2(xe_int(2), a));
            XE *im = xe_div(xe_sqrt(neg ? xe_neg(D) : D), xe_mul2(xe_int(2), a));
            if (neg) { xm_ps("  "); xm_p("%s = ", x); xm_put_e(re); xm_ps(" + "); xm_put_e(im); xm_p("*i%s\n  %s = ", mult, x); xm_put_e(re); xm_ps(" - "); xm_put_e(im); xm_p("*i%s\n", mult); }
            else { xm_p("  %s = ", x); xm_put_e(xe_add2(re, im)); xm_p("%s\n  %s = ", mult, x); xm_put_e(xe_sub(re, im)); xm_p("%s\n", mult); }
            continue;
        }
        double cf[260]; long double re[260], im[260];
        for (int k = 0; k <= f->d; k++) cf[k] = xz_get_d(&f->c[k]);
        xm_roots_numeric(cf, f->d, re, im);
        char *fs = xzp_str(f, x);
        xm_p("  roots of the irreducible factor %s (degree %d, no formula used; numeric, about 15 digits)%s:\n", fs, f->d, mult);
        for (int k = 0; k < f->d; k++) {
            if (fabsl(im[k]) < 1e-14L * (1 + fabsl(re[k]))) xm_p("    %s ~ %.15Lg\n", x, re[k]);
            else if (im[k] > 0) xm_p("    %s ~ %.15Lg +- %.15Lg*i\n", x, re[k], im[k]);
        }
    }
}
static void xo_polyop(int which) {
    const char *ta = xa_str("a", NULL), *tb = xa_str("b", NULL);
    if (!ta) ta = xa_main(g_xm_expr_keys);
    XE *ea = xe_parse(ta, "a"); const char *x = xo_var(ea);
    XqP a = xo_qpoly(ea, x, "a");
    if (which == 2) { Xq d = {{0}, {0}}; if (a.d < 1) xm_fail("the discriminant needs degree >= 1."); xqp_discriminant(&d, &a); char *s = xq_str(&d); xm_p("discriminant = %s\n", s); return; }
    if (!tb) xm_fail("missing b: pass the second polynomial in b.");
    XE *eb = xe_parse(tb, "b"); XqP b = xo_qpoly(eb, x, "b");
    if (which == 0) {
        XqP g = {0, -1}, s = {0, -1}, t = {0, -1}; xqp_egcd(&g, &s, &t, &a, &b);
        xm_p("gcd = %s\nBezout: gcd = (%s)*a + (%s)*b\n", xqp_str(&g, x), xqp_str(&s, x), xqp_str(&t, x));
        XqP aa = xqp_mul(&a, &b), l = {0, -1}; if (g.d >= 0) { xqp_divmod(&l, NULL, &aa, &g); XqP lm = xqp_monic(&l); xm_p("lcm (monic) = %s\n", xqp_str(&lm, x)); }
    } else if (which == 1) {
        Xq r = {{0}, {0}}; xqp_resultant(&r, &a, &b); char *s = xq_str(&r); xm_p("resultant = %s\n", s);
        xm_ps(xq_is0(&r) ? "(zero: a and b have a common root)\n" : "(nonzero: no common root)\n");
    } else {
        XqP q = {0, -1}, r = {0, -1}; xqp_divmod(&q, &r, &a, &b);
        xm_p("quotient = %s\nremainder = %s\n", xqp_str(&q, x), xqp_str(&r, x));
    }
}
static void xo_poly_gcd(void) { xo_polyop(0); }
static void xo_resultant(void) { xo_polyop(1); }
static void xo_discriminant(void) { xo_polyop(2); }
static void xo_poly_div(void) { xo_polyop(3); }
/* fracoes parciais: o mesmo sistema da integracao, mostrado */
static void xo_apart(void) {
    XE *e = xo_expr(); const char *x = xo_var(e);
    XqP N = {0, -1}, D = {0, -1};
    if (!xe_to_ratfun(e, x, &N, &D)) xm_fail("expr is not a rational function of %s with rational coefficients.", x);
    XqP q = {0, -1}, r = {0, -1}; xqp_divmod(&q, &r, &N, &D);
    XE *res = xe_from_qpoly(&q, x);
    if (r.d >= 0 && D.d >= 1) {
        Xq cont = {{0}, {0}}; XzFac fac[64]; const int nf = xqp_factor(&D, &cont, fac, 64);
        XqP Dp = xqp_const(1), *F = (XqP *)xm_alloc(sizeof(XqP) * (size_t)nf);
        for (int i = 0; i < nf; i++) { F[i] = xqp_from_z(&fac[i].f); for (int k = 0; k < fac[i].e; k++) { XqP m = xqp_mul(&Dp, &F[i]); xqp_set(&Dp, &m); } }
        const int n = Dp.d; Xq ic = {{0}, {0}}; xq_inv(&ic, &cont); XqP rr = xqp_scale(&r, &ic);
        Xq *A = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(n * n)), *bv = (Xq *)xm_alloc(sizeof(Xq) * (size_t)n);
        for (int i = 0; i < n * n; i++) xq_set_i(&A[i], 0);
        for (int i = 0; i < n; i++) { xq_set_i(&bv[i], 0); if (i <= rr.d) xq_copy(&bv[i], &rr.c[i]); }
        int col = 0;
        for (int i = 0; i < nf; i++) for (int j = 1; j <= fac[i].e; j++) {
            XqP fj = xqp_const(1); for (int k = 0; k < j; k++) { XqP m = xqp_mul(&fj, &F[i]); xqp_set(&fj, &m); }
            XqP cof = {0, -1}; xqp_divmod(&cof, NULL, &Dp, &fj);
            for (int d = 0; d < F[i].d; d++) { for (int k = 0; k <= cof.d; k++) xq_copy(&A[(k + d) * n + col], &cof.c[k]); col++; }
        }
        if (!xq_solve(A, bv, n)) xm_fail("internal: partial fraction system is singular.");
        col = 0;
        for (int i = 0; i < nf; i++) for (int j = 1; j <= fac[i].e; j++) {
            XqP num = xqp_new(F[i].d - 1); for (int d = 0; d < F[i].d; d++) xq_copy(&num.c[d], &bv[col++]); xqp_trim(&num);
            if (num.d >= 0) res = xe_add2(res, xe_div(xe_from_qpoly(&num, x), xe_powi(xe_from_qpoly(&F[i], x), j)));
        }
    }
    xo_line("", res);
}
/* limite de um lado pela serie: valor (NULL se nao deu ou se infinito; *inf = +-1 no infinito). Erros da serie viram NULL */
static XE *xo_lim_core(const XE *e, const char *x, XE *x0, int sgn, int *inf) {
    XE *t; XSer s; *inf = 0;
    jmp_buf save; memcpy(save, g_xm.jb, sizeof save);
    char errsave[sizeof g_xm.err]; memcpy(errsave, g_xm.err, sizeof errsave);
    if (setjmp(g_xm.jb)) { memcpy(g_xm.jb, save, sizeof save); if (strstr(g_xm.err, "time limit") || strstr(g_xm.err, "memory limit")) longjmp(g_xm.jb, 1); memcpy(g_xm.err, errsave, sizeof errsave); return NULL; }
    s = xr_expand_at(e, x, x0, sgn, 3, &t);
    memcpy(g_xm.jb, save, sizeof save);
    if (!s.n) return NULL;
    XE *c = xe_simplify(s.c[0]);
    if (s.v > 0) return xe_int(0);
    /* coeficiente com log(t): manda o maior grau em L (L -> -inf) */
    int dl = 0; XE *lead = c;
    if (xe_has(c, "__L")) { XqP p = {0, -1}; if (!xe_to_qpoly(c, "__L", &p)) return NULL; dl = p.d; lead = xe_numq(&p.c[p.d]); }
    if (s.v == 0 && !dl) return c;
    double sg = xe_eval(lead, NULL, 0);
    if (!xm_finite(sg) || sg == 0) return NULL;
    if (dl & 1) sg = -sg;
    *inf = sg > 0 ? 1 : -1;
    return NULL;
}
/* ---- integrais ---- */
static void xo_integrate(void) {
    XE *e = xo_expr(); const char *x = xo_var(e);
    const char *fa = xa_str("from", NULL), *fb = xa_str("to", NULL);
    g_xi_depth_cut = 0;
    xm_stage("symbolic integration", "Try a simpler form of the integrand, or ask for the definite integral (numeric).");
    XE *F = xi_int(e, x, 0);
    if (F) F = xe_simplify(F);
    if (!fa && !fb) {
        if (!F) { xm_p("no closed form found by this integrator for the integral of "); xm_put_e(e); xm_p(" d%s.\nIt handles polynomials, rational functions (partial fractions), table functions of linear arguments, polynomial*exp/sin/cos, trig products, substitution and parts. Many integrands have no elementary antiderivative (exp(-x^2), sin(x)/x); for a number, pass from and to.\n", x); return; }
        xm_p("integral d%s = ", x); xm_put_e(F); xm_ps(" + C\n");
        const int ck = xi_check(F, e, x);
        xm_ps(ck == 1 ? "checked: the derivative of the result equals the integrand at 5 points\n" : ck == 0 ? "WARNING: the derivative of the result does not match the integrand numerically; do not trust this result\n" : "not checked numerically (the expressions could not be evaluated)\n");
        return;
    }
    if (!fa || !fb) xm_fail("a definite integral needs both from and to (use inf or -inf for infinite limits).");
    const int ainf = !strcmp(fa, "-inf") || !strcmp(fa, "-oo") ? -1 : !strcmp(fa, "inf") || !strcmp(fa, "oo") ? 1 : 0;
    const int binf = !strcmp(fb, "inf") || !strcmp(fb, "oo") || !strcmp(fb, "+inf") ? 1 : !strcmp(fb, "-inf") ? -1 : 0;
    XE *A = ainf ? NULL : xe_parse(fa, "from"), *B = binf ? NULL : xe_parse(fb, "to");
    /* numerico */
    XiNum N; memset(&N, 0, sizeof N); N.f = e; N.x = x; N.env[0].name = x; N.nenv = 1;
    { const char *s[16]; const int ns = xe_syms(e, s, 0, 16); for (int i = 0; i < ns; i++) if (strcmp(s[i], x)) xm_fail("the integrand has the free symbol %s: give its value (in the expression) for a definite integral.", s[i]); }
    double a = ainf ? 0 : xe_eval(A, NULL, 0), b = binf ? 0 : xe_eval(B, NULL, 0), err = 0, num;
    int sgn = 1;
    if (!ainf && !binf && a > b) { double t = a; a = b; b = t; sgn = -1; }
    if (ainf == -1 && binf == 1) num = xm_quad(&N, 0, 0, 3, &err);
    else if (binf == 1) num = xm_quad(&N, a, 0, 1, &err);
    else if (ainf == -1) num = xm_quad(&N, 0, b, 2, &err);
    else if (ainf || binf) xm_fail("from must be below to.");
    else num = xm_quad(&N, a, b, 0, &err);
    num *= sgn;
    /* exato pela primitiva, quando ela existe e os limites dao valor finito */
    XE *exact = NULL;
    if (F) {
        XE *Fb, *Fa;
        int inf = 0;
        /* valor da primitiva nas pontas pelo limite de dentro do intervalo (pega x log x em 0, atan no infinito) */
        Fb = xo_lim_core(F, x, binf ? NULL : B, binf ? 1 : -1, &inf);
        if (!Fb && !inf && !binf) Fb = xe_subst(F, x, B);
        Fa = xo_lim_core(F, x, ainf ? NULL : A, ainf ? -1 : 1, &inf);
        if (!Fa && !inf && !ainf) Fa = xe_subst(F, x, A);
        if (Fa && Fb) {
            exact = xe_simplify(xe_sub(Fb, Fa));
            const double ev = xe_eval(exact, NULL, 0);
            if (!xm_finite(ev) || (xm_finite(num) && fabs(ev - num) > 1e-6 * (1 + fabs(num)))) exact = NULL;      /* primitiva descontinua no intervalo ou limite errado */
        }
    }
    if (exact) { xo_line("exact: ", exact); }
    if (xm_finite(num)) xm_p("numeric: %.15g (double-exponential quadrature, estimated error %.1e)\n", num, err);
    else xm_ps("numeric: the quadrature did not converge (the integral may diverge, or the integrand has a singularity inside the interval)\n");
    if (!exact && F) xm_ps("(an antiderivative exists, but it does not give a value that agrees with the quadrature: it is discontinuous in the interval or the integral is improper)\n");
}
static void xo_series(void) {
    XE *e = xo_expr(); const char *x = xo_var(e);
    const char *at = xa_str("at", "0");
    const int order = (int)xa_int("order", 6);
    if (order < 1 || order > 40) xm_fail("order must be 1..40.");
    const int inf = !strcmp(at, "inf") || !strcmp(at, "oo");
    XE *x0 = inf ? NULL : xe_parse(at, "at"), *tsub;
    xm_stage("series expansion", "Ask for a lower order.");
    XSer s = xr_expand_at(e, x, x0, 1, order, &tsub);
    XE *X = xe_sym(x), *dx = inf ? xe_powi(X, -1) : xe_sub(X, x0);
    int shown = 0;
    for (int i = 0; i < s.n && s.v + i <= order; i++) {      /* termos em potencia crescente */
        if (xr_iszero(s.c[i])) continue;
        XE *c = xe_replace(s.c[i], xe_sym("__L"), xe_fn(F_LOG, dx));
        XE *term = xe_mul2(xe_simplify(c), xe_powi(dx, s.v + i));
        const int neg = xe_negative_form(term);
        xm_ps(shown ? (neg ? " - " : " + ") : (neg ? "-" : ""));
        { XmS ts = {0}; xe_print(&ts, neg ? xe_neg(term) : term, 1); xm_ps(xs_str(&ts)); }
        shown++;
    }
    if (!shown) xm_ps("0");
    xm_p(" + O((%s)^%d)\n", inf ? xe_str(xe_powi(X, -1)) : xe_str(dx), order + 1);
    if (inf) xm_ps("(expansion at infinity in powers of 1/x)\n");
}
/* limite: resultado em texto (valor, +inf, -inf) ou NULL */
static char *xo_limit_side(const XE *e, const char *x, XE *x0, int sgn, int *ok) {
    int inf = 0; XE *v = xo_lim_core(e, x, x0, sgn, &inf);
    *ok = v || inf;
    if (inf) return xm_strdup(inf > 0 ? "+inf" : "-inf");
    return v ? xe_str(v) : NULL;
}
static void xo_limit(void) {
    XE *e = xo_expr(); const char *x = xo_var(e);
    const char *at = xa_need("at", "the point: a number, an expression, inf or -inf");
    const char *dir = xa_str("dir", "");
    const int pinf = !strcmp(at, "inf") || !strcmp(at, "oo") || !strcmp(at, "+inf"), minf = !strcmp(at, "-inf") || !strcmp(at, "-oo");
    xm_stage("limit", NULL);
    int ok1 = 0, ok2 = 0; char *r1 = NULL, *r2 = NULL;
    if (pinf || minf) r1 = xo_limit_side(e, x, NULL, pinf ? 1 : -1, &ok1);
    else {
        XE *x0 = xe_parse(at, "at");
        if (strcmp(dir, "-")) r1 = xo_limit_side(e, x, x0, 1, &ok1);
        if (strcmp(dir, "+")) r2 = xo_limit_side(e, x, x0, -1, &ok2);
        if (!strcmp(dir, "-")) { r1 = r2; ok1 = ok2; r2 = NULL; ok2 = 0; }
        if (ok1 && ok2 && strcmp(r1, r2)) { xm_p("the limit does not exist: from the right %s, from the left %s\n", r1, r2); return; }
    }
    if (ok1 && (!r2 || ok2 || dir[0])) { xm_p("limit = %s%s\n", r1, dir[0] ? (dir[0] == '+' ? " (from the right)" : " (from the left)") : ""); return; }
    /* numerico */
    double vals[8]; int n = 0;
    for (int k = 3; k <= 10; k++) {
        double xv;
        if (pinf || minf) xv = (pinf ? 1 : -1) * pow(10.0, k);
        else { const double x0 = xe_eval(xe_parse(at, "at"), NULL, 0); xv = x0 + (strcmp(dir, "-") ? 1 : -1) * pow(10.0, -k); }
        const double v = xe_eval1(e, x, xv); if (xm_finite(v)) vals[n++] = v;
    }
    if (n >= 3 && fabs(vals[n - 1] - vals[n - 2]) < 1e-6 * (1 + fabs(vals[n - 1]))) xm_p("no series expansion here; numerically the limit is about %.12g (from %d sample points; not a proof)\n", vals[n - 1], n);
    else if (n >= 3 && fabs(vals[n - 1]) > 1e6 && fabs(vals[n - 1]) > fabs(vals[n - 3])) xm_p("no series expansion here; numerically the values grow without bound (%s; not a proof)\n", vals[n - 1] > 0 ? "+inf" : "-inf");
    else xm_ps("could not determine the limit (no series expansion, and the sample values do not settle)\n");
}

/* ---- EDOs ---- */
typedef struct { XE *ysym[12]; int n; const char *y, *x; } XoOde;
static char *xo_ode_prep(const char *s, const char *y, const char *x) {
    /* y(x) -> y ; dy/dx -> y' ; d2y/dx2 -> y'' */
    XmS o = {0}; const size_t ly = strlen(y), lx = strlen(x);
    for (const char *p = s; *p;) {
        char pat[80];
        snprintf(pat, sizeof pat, "%s(%s)", y, x);
        if (!strncmp(p, pat, strlen(pat))) { xs_puts(&o, y); p += strlen(pat); continue; }
        snprintf(pat, sizeof pat, "d%s/d%s", y, x);
        if (!strncmp(p, pat, strlen(pat))) { xs_puts(&o, y); xs_puts(&o, "'"); p += strlen(pat); continue; }
        if (p[0] == 'd' && isdigit((unsigned char)p[1]) && !strncmp(p + 2, y, ly) && p[2 + ly] == '/' && p[3 + ly] == 'd' && !strncmp(p + 4 + ly, x, lx) && p[4 + ly + lx] == p[1]) {
            xs_puts(&o, y); for (int k = 0; k < p[1] - '0'; k++) xs_puts(&o, "'"); p += 5 + ly + lx; continue;
        }
        xs_add(&o, p, 1); p++;
    }
    return o.p ? o.p : xm_strdup("");
}
static XE *xo_ode_dn(XoOde *O, int k) { char nm[80]; snprintf(nm, sizeof nm, "%s", O->y); for (int i = 0; i < k; i++) strcat(nm, "'"); return xe_sym(nm); }
/* coordenadas de E (ja multiplicado por exp(-a x)) na base x^i [cos|sin](b x): out[2i] cos/puro, out[2i+1] sin */
static int xo_ode_coords(XE *E, const char *x, XE *bx, int maxi, XE **out) {
    for (int i = 0; i < 2 * (maxi + 1); i++) out[i] = xe_int(0);
    E = xe_expand(E);
    const int n = E->k == XE_ADD ? E->n : 1;
    for (int k = 0; k < n; k++) {
        XE *t = E->k == XE_ADD ? E->a[k] : E, *c, *r; xe_split_const(t, x, &c, &r);
        int deg = 0, typ = bx ? -1 : 0;
        const int nf = r->k == XE_MUL ? r->n : 1;
        for (int j = 0; j < nf; j++) {
            XE *f = r->k == XE_MUL ? r->a[j] : r;
            if (xe_is1(f)) continue;
            if (xe_issym(f, x)) { deg += 1; continue; }
            if (f->k == XE_POW && xe_issym(f->a[0], x) && xe_isint(f->a[1]) && xq_sgn(&f->a[1]->q) > 0) { deg += (int)xz_get_i64(&f->a[1]->q.n); continue; }
            if (bx && f->k == XE_FN && (f->f == F_COS || f->f == F_SIN) && xe_eq(f->a[0], bx) && typ < 0) { typ = f->f == F_COS ? 0 : 1; continue; }
            return 0;
        }
        if (typ < 0 || deg > maxi) return 0;
        out[2 * deg + typ] = xe_add2(out[2 * deg + typ], c);
    }
    return 1;
}
static void xo_ode(void) {
    const char *eqs = xa_main((const char *const[]){"eq", "equation", "expr", NULL});
    if (!eqs) xm_fail("missing eq: pass the equation, like \"y'' + y = sin(x)\".");
    XoOde O; memset(&O, 0, sizeof O);
    O.y = xa_str("func", xa_str("y", "y")); O.x = xa_str("var", "x");
    char *pre = xo_ode_prep(eqs, O.y, O.x);
    char *eqp = strchr(pre, '=');
    XE *E;
    if (eqp) { *eqp = 0; E = xe_sub(xe_parse(pre, "the left side of eq"), xe_parse(eqp + 1, "the right side of eq")); }
    else E = xe_parse(pre, "eq");
    int n = 0; for (int k = 1; k < 12; k++) if (xe_has(E, xe_str(xo_ode_dn(&O, k)))) n = k;
    if (!n) xm_fail("no derivative of %s found in eq. Write derivatives as %s', %s'' (or d%s/d%s).", O.y, O.y, O.y, O.y, O.x);
    for (int k = 0; k <= n; k++) O.ysym[k] = xo_ode_dn(&O, k);
    O.n = n;
    const char *X = O.x;
    /* coeficientes da parte linear */
    XE *ck[12]; int linear = 1, constc = 1;
    XE *g = E;
    for (int k = 0; k <= n; k++) { ck[k] = xe_simplify(xe_diff(E, O.ysym[k]->s)); g = xe_subst(g, O.ysym[k]->s, xe_int(0)); }
    g = xe_simplify(xe_neg(g));
    for (int k = 0; k <= n; k++) { for (int j = 0; j <= n; j++) if (xe_has(ck[k], O.ysym[j]->s)) linear = 0; if (xe_has(ck[k], X)) constc = 0; }
    XE *sol = NULL; int ncs = n; const char *method = "";
    XE *C[12]; for (int i = 0; i < 12; i++) { char nm[8]; snprintf(nm, sizeof nm, "C%d", i + 1); C[i] = xe_sym(nm); }
    if (linear && constc) {
        int allnum = 1; for (int k = 0; k <= n; k++) if (ck[k]->k != XE_NUM) allnum = 0;
        if (!allnum) xm_fail("the coefficients must be numbers for the characteristic-polynomial method (got symbolic coefficients).");
        XqP P = xqp_new(n); for (int k = 0; k <= n; k++) xq_copy(&P.c[k], &ck[k]->q); xqp_trim(&P);
        Xq cont = {{0}, {0}}; XzFac fac[32]; const int nf = xqp_factor(&P, &cont, fac, 32);
        /* raizes: (re, im) exatas ou numericas, multiplicidade */
        typedef struct { XE *re, *im; double dre, dim; int m; } Root; Root R[24]; int nr = 0;
        for (int i = 0; i < nf; i++) {
            XzP *f = &fac[i].f;
            if (f->d == 1) { Xq r = {{0}, {0}}; xz_neg(&r.n, &f->c[0]); xz_copy(&r.d, &f->c[1]); xq_norm(&r); R[nr].re = xe_numq(&r); R[nr].im = NULL; R[nr].m = fac[i].e; nr++; }
            else if (f->d == 2) {
                Xq a = {{0}, {0}}, b = {{0}, {0}}, c = {{0}, {0}}; xq_set_z(&a, &f->c[2]); xq_set_z(&b, &f->c[1]); xq_set_z(&c, &f->c[0]);
                XE *A = xe_numq(&a), *B = xe_numq(&b), *Cc = xe_numq(&c);
                XE *D = xe_sub(xe_powi(B, 2), xe_mul(( XE *[]){xe_int(4), A, Cc}, 3));
                XE *re = xe_div(xe_neg(B), xe_mul2(xe_int(2), A));
                if (xq_sgn(&D->q) < 0) { R[nr].re = re; R[nr].im = xe_div(xe_sqrt(xe_neg(D)), xe_mul2(xe_int(2), A)); R[nr].m = fac[i].e; nr++; }
                else { XE *s = xe_div(xe_sqrt(D), xe_mul2(xe_int(2), A)); R[nr].re = xe_add2(re, s); R[nr].im = NULL; R[nr].m = fac[i].e; nr++; R[nr].re = xe_sub(re, s); R[nr].im = NULL; R[nr].m = fac[i].e; nr++; }
            } else {
                double cf[40]; long double rr[40], ii[40]; for (int k = 0; k <= f->d; k++) cf[k] = xz_get_d(&f->c[k]);
                xm_roots_numeric(cf, f->d, rr, ii);
                for (int k = 0; k < f->d; k++) {
                    if (ii[k] < -1e-12L) continue;
                    Xq q = {{0}, {0}}; char buf[64]; snprintf(buf, sizeof buf, "%.14Lf", rr[k]); xq_parse(&q, buf); R[nr].re = xe_numq(&q);
                    if (ii[k] > 1e-12L) { snprintf(buf, sizeof buf, "%.14Lf", ii[k]); xq_parse(&q, buf); R[nr].im = xe_numq(&q); } else R[nr].im = NULL;
                    R[nr].m = fac[i].e; nr++; method = " (characteristic roots of degree >= 3 factors are numeric, 14 decimals)";
                }
            }
        }
        for (int i = 0; i < nr; i++) { R[i].dre = xe_eval(R[i].re, NULL, 0); R[i].dim = R[i].im ? xe_eval(R[i].im, NULL, 0) : 0; }
        XE *Xs = xe_sym(X), *yh = xe_int(0); int ci = 0;
        for (int i = 0; i < nr; i++) for (int j = 0; j < R[i].m; j++) {
            XE *base = xe_mul2(xe_powi(Xs, j), xe_fn(F_EXP, xe_mul2(R[i].re, Xs)));
            if (R[i].im) {
                yh = xe_add2(yh, xe_mul2(C[ci++], xe_mul2(base, xe_fn(F_COS, xe_mul2(R[i].im, Xs)))));
                yh = xe_add2(yh, xe_mul2(C[ci++], xe_mul2(base, xe_fn(F_SIN, xe_mul2(R[i].im, Xs)))));
            } else yh = xe_add2(yh, xe_mul2(C[ci++], base));
        }
        XE *yp = xe_int(0);
        if (!xe_is0(g)) {
            /* grupos (a, b) do termo forcante */
            XE *ge = xe_expand(g);
            const int nt = ge->k == XE_ADD ? ge->n : 1;
            XE *ga[16], *gb[16], *gsum[16]; int gm[16], ng = 0;
            for (int k = 0; k < nt; k++) {
                XE *t = ge->k == XE_ADD ? ge->a[k] : ge, *a = xe_int(0), *b = xe_int(0); int deg = 0, okt = 1;
                const int nf2 = t->k == XE_MUL ? t->n : 1;
                for (int j = 0; j < nf2; j++) {
                    XE *f = t->k == XE_MUL ? t->a[j] : t, *aa, *bb;
                    if (!xe_has(f, X)) continue;
                    if (xe_issym(f, X)) { deg++; continue; }
                    if (f->k == XE_POW && xe_issym(f->a[0], X) && xe_isint(f->a[1]) && xq_sgn(&f->a[1]->q) > 0) { deg += (int)xz_get_i64(&f->a[1]->q.n); continue; }
                    if (f->k == XE_FN && f->f == F_EXP && xe_linear(f->a[0], X, &aa, &bb) && xe_is0(bb) && aa->k == XE_NUM) { a = aa; continue; }
                    if (f->k == XE_FN && (f->f == F_SIN || f->f == F_COS) && xe_linear(f->a[0], X, &aa, &bb) && xe_is0(bb) && aa->k == XE_NUM && xe_is0(b)) { b = aa; if (xq_sgn(&b->q) < 0) okt = 0; continue; }
                    okt = 0;
                }
                if (!okt) xm_fail("the forcing term %s is not a sum of polynomial*exp(a x)*sin|cos(b x) with numeric a, b; this solver uses undetermined coefficients only.", xe_str(t));
                int gi = -1; for (int q = 0; q < ng; q++) if (xe_eq(ga[q], a) && xe_eq(gb[q], b)) gi = q;
                if (gi < 0) { if (ng == 16) xm_fail("too many different terms in the forcing function."); gi = ng++; ga[gi] = a; gb[gi] = b; gm[gi] = 0; gsum[gi] = xe_int(0); }
                if (deg > gm[gi]) gm[gi] = deg;
                gsum[gi] = xe_add2(gsum[gi], t);
            }
            for (int q = 0; q < ng; q++) {
                const double da = xe_eval(ga[q], NULL, 0), db = xe_eval(gb[q], NULL, 0);
                int s = 0; for (int i = 0; i < nr; i++) if (fabs(R[i].dre - da) < 1e-9 && fabs(fabs(R[i].dim) - db) < 1e-9) s += R[i].m;
                const int m = gm[q], trig = !xe_is0(gb[q]), U = (m + 1) * (trig ? 2 : 1);
                XE *bx = trig ? xe_mul2(gb[q], Xs) : NULL, *ex = xe_fn(F_EXP, xe_mul2(ga[q], Xs)), *unex = xe_fn(F_EXP, xe_mul2(xe_neg(ga[q]), Xs));
                XE **psi = (XE **)xm_alloc(sizeof(XE *) * (size_t)U), **M = (XE **)xm_alloc(sizeof(XE *) * (size_t)(U * U)), **rhs = (XE **)xm_alloc(sizeof(XE *) * (size_t)U);
                XE *co[64];
                for (int i = 0; i <= m; i++) for (int tt = 0; tt < (trig ? 2 : 1); tt++) {
                    const int col = i * (trig ? 2 : 1) + tt;
                    psi[col] = xe_mul2(xe_mul2(xe_powi(Xs, s + i), ex), trig ? xe_fn(tt ? F_SIN : F_COS, bx) : xe_int(1));
                    XE *L = xe_int(0), *d = psi[col];
                    for (int k = 0; k <= n; k++) { L = xe_add2(L, xe_mul2(ck[k], d)); d = xe_diff(d, X); }
                    if (!xo_ode_coords(xe_mul2(L, unex), X, bx, m + s, co)) xm_fail("internal: undetermined coefficients basis.");
                    for (int r = 0; r <= m; r++) for (int t2 = 0; t2 < (trig ? 2 : 1); t2++) M[(r * (trig ? 2 : 1) + t2) * U + col] = co[2 * r + t2];
                }
                if (!xo_ode_coords(xe_mul2(gsum[q], unex), X, bx, m, co)) xm_fail("internal: forcing term coordinates.");
                for (int r = 0; r <= m; r++) for (int t2 = 0; t2 < (trig ? 2 : 1); t2++) rhs[r * (trig ? 2 : 1) + t2] = co[2 * r + t2];
                if (!xe_solve_lin(M, rhs, U)) xm_fail("internal: the undetermined coefficients system is singular.");
                for (int c2 = 0; c2 < U; c2++) yp = xe_add2(yp, xe_mul2(rhs[c2], psi[c2]));
            }
            method = "characteristic polynomial + undetermined coefficients";
        } else if (!method[0]) method = "characteristic polynomial";
        sol = xe_add2(xe_simplify(yh), xe_simplify(yp));
        if (!method[0] || method[0] == ' ') method = method[0] ? "characteristic polynomial (numeric roots for the factors of degree >= 3)" : "characteristic polynomial";
    } else if (linear && n == 1) {
        XE *p = xe_simplify(xe_div(ck[0], ck[1])), *q = xe_simplify(xe_div(g, ck[1]));
        XE *P = xi_int(p, X, 0);
        if (!P) xm_fail("first-order linear: the integral of p(x) = %s has no closed form here.", xe_str(p));
        XE *mu = xe_simplify(xe_fn(F_EXP, P));
        XE *I = xe_is0(q) ? xe_int(0) : xi_int(xe_simplify(xe_mul2(mu, q)), X, 0);
        if (!I) xm_fail("first-order linear: the integral of mu*q = %s has no closed form here (mu = %s).", xe_str(xe_simplify(xe_mul2(mu, q))), xe_str(mu));
        sol = xe_simplify(xe_div(xe_add2(I, C[0]), mu));
        method = "integrating factor";
    } else if (linear && n == 2 && xe_is0(g)) {
        XE *Xs = xe_sym(X), *A = xe_simplify(xe_div(ck[2], xe_powi(Xs, 2))), *B = xe_simplify(xe_div(ck[1], Xs)), *Cc = ck[0];
        if (A->k != XE_NUM || B->k != XE_NUM || Cc->k != XE_NUM) xm_fail("second-order linear with variable coefficients: only the Cauchy-Euler form a x^2 y'' + b x y' + c y = 0 is solved here.");
        /* a r^2 + (b - a) r + c = 0 */
        XE *bb = xe_sub(B, A), *D = xe_simplify(xe_sub(xe_powi(bb, 2), xe_mul(( XE *[]){xe_int(4), A, Cc}, 3)));
        XE *re = xe_div(xe_neg(bb), xe_mul2(xe_int(2), A)), *lx = xe_fn(F_LOG, Xs);
        if (xe_is0(D)) sol = xe_mul2(xe_pow(Xs, re), xe_add2(C[0], xe_mul2(C[1], lx)));
        else if (xq_sgn(&D->q) > 0) { XE *s = xe_div(xe_sqrt(D), xe_mul2(xe_int(2), A)); sol = xe_add2(xe_mul2(C[0], xe_pow(Xs, xe_add2(re, s))), xe_mul2(C[1], xe_pow(Xs, xe_sub(re, s)))); }
        else { XE *im = xe_div(xe_sqrt(xe_neg(D)), xe_mul2(xe_int(2), A)); sol = xe_mul2(xe_pow(Xs, re), xe_add2(xe_mul2(C[0], xe_fn(F_COS, xe_mul2(im, lx))), xe_mul2(C[1], xe_fn(F_SIN, xe_mul2(im, lx))))); }
        method = "Cauchy-Euler (indicial equation)";
    } else if (n == 1) {
        /* y' = F(x, y) */
        XE *c1 = ck[1];
        if (xe_has(c1, O.ysym[1]->s)) xm_fail("first-order equation not solvable for y' (nonlinear in y'); not handled.");
        XE *F = xe_simplify(xe_div(xe_neg(xe_subst(E, O.ysym[1]->s, xe_int(0))), c1));
        const char *Y = O.y;
        XE *Fx = xe_diff(F, X), *Fy = xe_diff(F, Y), *Fxy = xe_diff(Fx, Y);
        XE *test = xe_sub(xe_mul2(F, Fxy), xe_mul2(Fx, Fy));
        if (!xe_numzero(test)) xm_fail("first-order nonlinear equation that is not separable; this solver handles linear, separable and constant-coefficient equations.");
        XE *gy = NULL; static const char *x0s[] = {"1", "2", "1/2", "3", NULL};
        for (int i = 0; x0s[i]; i++) { XE *c = xe_simplify(xe_subst(F, X, xe_parse(x0s[i], "x0"))); XeVal env = {Y, 0.7}; double v = xe_eval(c, &env, 1); if (xm_finite(v) && fabs(v) > 1e-9) { gy = c; break; } }
        if (!gy) xm_fail("separable equation, but F(x, y) vanishes at the test points.");
        XE *fx = xe_simplify(xe_div(F, gy));
        if (xe_has(fx, Y)) fx = xe_simplify(xe_together(fx, X));
        if (xe_has(fx, Y)) xm_fail("separable in principle, but the x and y parts could not be split symbolically.");
        XE *G = xi_int(xe_powi(gy, -1), Y, 0), *H = xi_int(fx, X, 0);
        if (!G || !H) xm_fail("separable: the integral of %s has no closed form here.", !G ? xe_str(xe_powi(gy, -1)) : xe_str(fx));
        G = xe_simplify(G); H = xe_simplify(H);
        XE *Ys = xe_sym(Y);
        /* inverte formas simples de G */
        XE *cG, *rG; xe_split_const(G, Y, &cG, &rG);
        if (rG->k == XE_FN && rG->f == F_LOG && xe_issym(rG->a[0], Y)) sol = xe_mul2(C[0], xe_fn(F_EXP, xe_div(H, cG)));
        else if (rG->k == XE_FN && rG->f == F_ATAN && xe_issym(rG->a[0], Y)) sol = xe_fn(F_TAN, xe_add2(xe_div(H, cG), C[0]));
        else if (rG->k == XE_POW && xe_issym(rG->a[0], Y) && !xe_has(rG->a[1], Y)) sol = xe_pow(xe_div(xe_add2(H, C[0]), cG), xe_powi(rG->a[1], -1));
        else if (xe_issym(rG, Y)) sol = xe_div(xe_add2(H, C[0]), cG);
        if (!sol) { xm_p("implicit solution (separable): "); xm_put_e(G); xm_ps(" = "); xm_put_e(xe_add2(H, C[0])); xm_ps("\n"); return; }
        method = "separation of variables";
        (void)Ys;
    } else xm_fail("this equation is outside what the solver handles: linear with constant coefficients (any order, with polynomial*exp*sin/cos forcing), first-order linear, separable, and Cauchy-Euler.");
    /* condicoes iniciais */
    XJ *ics = xa("ics");
    if (ics && ics->t == XJ_OBJ && ics->n) {
        const int m = ics->n;
        if (m > ncs) xm_fail("more initial conditions (%d) than constants (%d).", m, ncs);
        XE **A = (XE **)xm_alloc(sizeof(XE *) * (size_t)(m * m)), **b = (XE **)xm_alloc(sizeof(XE *) * (size_t)m);
        for (int i = 0; i < m; i++) {
            const char *k = ics->k[i]; int d = 0; const char *p = k + strlen(O.y);
            if (strncmp(k, O.y, strlen(O.y))) xm_fail("initial condition key \"%s\" must look like %s(0) or %s'(0).", k, O.y, O.y);
            while (*p == '\'') { d++; p++; }
            if (*p != '(') xm_fail("initial condition key \"%s\" must look like %s(0) or %s'(0).", k, O.y, O.y);
            char *in = xm_strdup(p + 1); char *cp = strrchr(in, ')'); if (cp) *cp = 0;
            XE *x0 = xe_parse(in, "the point of an initial condition"), *val = xe_parse(xj_text(ics->v[i]), "an initial value");
            XE *ds = sol; for (int j = 0; j < d; j++) ds = xe_diff(ds, X);
            ds = xe_subst(ds, X, x0);
            XE *rest = ds; for (int j = 0; j < m; j++) rest = xe_subst(rest, C[j]->s, xe_int(0));
            for (int j = 0; j < m; j++) A[i * m + j] = xe_simplify(xe_sub(xe_subst(ds, C[j]->s, xe_int(1)), rest));
            for (int j = 0; j < m; j++) for (int l = 0; l < m; l++) if (l != j) A[i * m + j] = xe_simplify(xe_subst(A[i * m + j], C[l]->s, xe_int(0)));
            b[i] = xe_simplify(xe_sub(val, xe_simplify(rest)));
        }
        if (!xe_solve_lin(A, b, m)) xm_fail("the initial conditions do not determine the constants (singular system).");
        for (int j = 0; j < m; j++) sol = xe_subst(sol, C[j]->s, b[j]);
        sol = xe_simplify(sol);
    }
    xm_p("%s(%s) = ", O.y, X); xm_put_e(sol); xm_p("\nmethod: %s\n", method);
    /* conferencia: substitui na equacao */
    XE *res = E, *ds = sol;
    for (int k = 0; k <= n; k++) { res = xe_subst(res, O.ysym[k]->s, ds); ds = xe_diff(ds, X); }
    for (int j = 0; j < 12; j++) res = xe_subst(res, C[j]->s, xe_frac(3 + 2 * j, 7));
    xm_ps(xe_numzero(res) ? "checked: substituting the solution makes the equation hold at test points\n" : "WARNING: the solution did not check numerically\n");
}

#define XM_OPS_CALC \
    {"simplify", "symbolic", "expr", "simplest of: expanded, one fraction, trig-reduced (sin^2+cos^2=1)", xo_simplify}, \
    {"expand", "symbolic", "expr", "expand products and integer powers", xo_expand}, \
    {"evaluate", "symbolic", "expr, at? {x: value}", "exact value and decimal (substitutes the values in at)", xo_evaluate}, \
    {"diff", "calculus", "expr, var?, order?", "derivative (any order)", xo_diff}, \
    {"integrate", "calculus", "expr, var?, from?, to? (inf allowed)", "antiderivative (checked by differentiating) or definite integral (exact and numeric)", xo_integrate}, \
    {"series", "calculus", "expr, var?, at? (default 0, or inf), order?", "Taylor/Laurent series (log terms allowed)", xo_series}, \
    {"limit", "calculus", "expr, at (number, inf, -inf), var?, dir? (+ or -)", "limit by series expansion; numeric estimate (marked) otherwise", xo_limit}, \
    {"ode", "calculus", "eq (y'' + y = sin(x)), func?, var?, ics? {\"y(0)\": 1}", "ODE: constant coefficients (any order), first-order linear, separable, Cauchy-Euler; checked by substitution", xo_ode}, \
    {"factor_poly", "polynomials", "expr, var?, modulus? (prime)", "factor over the rationals (Hensel + Zassenhaus) or over GF(p) (Cantor-Zassenhaus)", xo_factor_poly}, \
    {"roots", "polynomials", "expr (or equation), var?", "exact rational and quadratic roots, numeric roots of higher irreducible factors", xo_roots}, \
    {"poly_gcd", "polynomials", "a, b, var?", "gcd, Bezout cofactors and lcm in Q[x]", xo_poly_gcd}, \
    {"poly_div", "polynomials", "a, b, var?", "quotient and remainder", xo_poly_div}, \
    {"resultant", "polynomials", "a, b, var?", "resultant (zero iff a common root)", xo_resultant}, \
    {"discriminant", "polynomials", "expr, var?", "discriminant", xo_discriminant}, \
    {"partial_fractions", "polynomials", "expr, var?", "partial fraction decomposition over the rationals", xo_apart},
#define XM_TESTS_CALC \
    {"{\"op\":\"poly_div\",\"a\":\"x^3-2*x^2-4\",\"b\":\"x-3\"}", "quotient = x^2 + x + 3\nremainder = 5"}, \
    {"{\"op\":\"expand\",\"expr\":\"(x+1)^3\"}", "x^3 + 3*x^2 + 3*x + 1"}, \
    {"{\"op\":\"expand\",\"expr\":\"(a+b)*(a-b)\"}", "a^2 - b^2"}, \
    {"{\"op\":\"simplify\",\"expr\":\"sin(x)^2+cos(x)^2\"}", "1"}, \
    {"{\"op\":\"simplify\",\"expr\":\"(x^2-1)/(x-1)\"}", "x + 1"}, \
    {"{\"op\":\"simplify\",\"expr\":\"x/(x+1)+1/(x+1)\"}", "1"}, \
    {"{\"op\":\"evaluate\",\"expr\":\"sin(pi/6)+cos(pi/4)^2+sqrt(8)\"}", "exact: 2*sqrt(2) + 1"}, \
    {"{\"op\":\"evaluate\",\"expr\":\"x^2+y\",\"at\":{\"x\":\"3\",\"y\":\"1/2\"}}", "exact: 19/2"}, \
    {"{\"op\":\"diff\",\"expr\":\"x^3*sin(x)\"}", "x^3*cos(x) + 3*x^2*sin(x)"}, \
    {"{\"op\":\"diff\",\"expr\":\"x^x\"}", "x^x"}, \
    {"{\"op\":\"diff\",\"expr\":\"exp(2*x)\",\"order\":5}", "32*exp(2*x)"}, \
    {"{\"op\":\"integrate\",\"expr\":\"x^2\"}", "x^3/3 + C\nchecked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"x*exp(x)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"x^2*sin(x)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"1/(x^2+1)\"}", "atan(x) + C\nchecked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"1/(x^2-1)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"(3*x+5)/((x-1)^2*(x^2+4))\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"1/(x^2+1)^2\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"sin(x)^2*cos(x)^3\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"x*exp(x^2)\"}", "exp(x^2)/2 + C\nchecked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"log(x)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"x*log(x)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"atan(x)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"exp(x)*sin(x)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"1/sqrt(1-x^2)\"}", "asin(x) + C\nchecked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"sqrt(4-x^2)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"tan(x)\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"cos(x)/(1+sin(x)^2)\"}", "atan(sin(x)) + C\nchecked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"log(x)/x\"}", "checked"}, \
    {"{\"op\":\"integrate\",\"expr\":\"exp(-x^2)\"}", "no closed form"}, \
    {"{\"op\":\"integrate\",\"expr\":\"x^2\",\"from\":\"0\",\"to\":\"3\"}", "exact: 9"}, \
    {"{\"op\":\"integrate\",\"expr\":\"1/(1+x^2)\",\"from\":\"-inf\",\"to\":\"inf\"}", "exact: pi"}, \
    {"{\"op\":\"integrate\",\"expr\":\"exp(-x^2)\",\"from\":\"-inf\",\"to\":\"inf\"}", "numeric: 1.77245385090552"}, \
    {"{\"op\":\"integrate\",\"expr\":\"log(x)\",\"from\":\"0\",\"to\":\"1\"}", "numeric: -1"}, \
    {"{\"op\":\"integrate\",\"expr\":\"sin(x)\",\"from\":\"0\",\"to\":\"pi\"}", "exact: 2"}, \
    {"{\"op\":\"series\",\"expr\":\"sin(x)\",\"order\":7}", "x - x^3/6 + x^5/120 - x^7/5040"}, \
    {"{\"op\":\"series\",\"expr\":\"exp(x)\",\"order\":4}", "1 + x + x^2/2 + x^3/6 + x^4/24 + O"}, \
    {"{\"op\":\"series\",\"expr\":\"tan(x)\",\"order\":7}", "17*x^7/315"}, \
    {"{\"op\":\"series\",\"expr\":\"1/(1-x)\",\"order\":3}", "1 + x + x^2 + x^3 + O"}, \
    {"{\"op\":\"series\",\"expr\":\"atan(x)\",\"order\":5}", "x - x^3/3 + x^5/5 + O"}, \
    {"{\"op\":\"series\",\"expr\":\"log(x)\",\"at\":\"1\",\"order\":3}", "(x - 1) - (x - 1)^2/2 + (x - 1)^3/3"}, \
    {"{\"op\":\"limit\",\"expr\":\"sin(x)/x\",\"at\":\"0\"}", "limit = 1"}, \
    {"{\"op\":\"limit\",\"expr\":\"(1-cos(x))/x^2\",\"at\":\"0\"}", "limit = 1/2"}, \
    {"{\"op\":\"limit\",\"expr\":\"(1+1/x)^x\",\"at\":\"inf\"}", "limit = e"}, \
    {"{\"op\":\"limit\",\"expr\":\"x*log(x)\",\"at\":\"0\",\"dir\":\"+\"}", "limit = 0"}, \
    {"{\"op\":\"limit\",\"expr\":\"x^x\",\"at\":\"0\",\"dir\":\"+\"}", "limit = 1"}, \
    {"{\"op\":\"limit\",\"expr\":\"1/x\",\"at\":\"0\"}", "does not exist"}, \
    {"{\"op\":\"limit\",\"expr\":\"(3*x^2+1)/(2*x^2-x)\",\"at\":\"inf\"}", "limit = 3/2"}, \
    {"{\"op\":\"limit\",\"expr\":\"x^5*exp(-x)\",\"at\":\"inf\"}", "about 0"}, \
    {"{\"op\":\"ode\",\"eq\":\"y'' + y = 0\"}", "C1*cos(x) + C2*sin(x)"}, \
    {"{\"op\":\"ode\",\"eq\":\"y'' - 3*y' + 2*y = 0\",\"ics\":{\"y(0)\":\"1\",\"y'(0)\":\"0\"}}", "checked"}, \
    {"{\"op\":\"ode\",\"eq\":\"y'' + y = sin(x)\"}", "checked"}, \
    {"{\"op\":\"ode\",\"eq\":\"y'' + 2*y' + y = x^2*exp(-x)\"}", "checked"}, \
    {"{\"op\":\"ode\",\"eq\":\"y''' - y = exp(2*x)\"}", "checked"}, \
    {"{\"op\":\"ode\",\"eq\":\"y' + y/x = x^2\"}", "checked"}, \
    {"{\"op\":\"ode\",\"eq\":\"y' = x*y\"}", "C1*exp(x^2/2)"}, \
    {"{\"op\":\"ode\",\"eq\":\"x^2*y'' - 2*x*y' + 2*y = 0\"}", "checked"}, \
    {"{\"op\":\"ode\",\"eq\":\"y'' + 4*y = 0\",\"ics\":{\"y(0)\":\"0\",\"y'(0)\":\"2\"}}", "y(x) = sin(2*x)"}, \
    {"{\"op\":\"factor_poly\",\"expr\":\"x^4-1\"}", "(x - 1) * (x + 1) * (x^2 + 1)"}, \
    {"{\"op\":\"factor_poly\",\"expr\":\"x^6-1\"}", "(x - 1) * (x + 1) * (x^2 - x + 1) * (x^2 + x + 1)"}, \
    {"{\"op\":\"factor_poly\",\"expr\":\"2*x^3+3*x^2-11*x-6\"}", "(x - 2) * (x + 3) * (2*x + 1)"}, \
    {"{\"op\":\"factor_poly\",\"expr\":\"x^4+1\"}", "irreducible over the rationals"}, \
    {"{\"op\":\"factor_poly\",\"expr\":\"x^4+1\",\"modulus\":\"2\"}", "(x + 1)^4"}, \
    {"{\"op\":\"factor_poly\",\"expr\":\"x^15-1\",\"modulus\":\"2\"}", "5 irreducible factors"}, \
    {"{\"op\":\"factor_poly\",\"expr\":\"(x^2+x+1)^3*(x-5)^2*(3*x^5-x+7)\"}", "(x - 5)^2 * (x^2 + x + 1)^3 * (3*x^5 - x + 7)"}, \
    {"{\"op\":\"factor_poly\",\"expr\":\"x^8-40*x^6+352*x^4-960*x^2+576\"}", "irreducible over the rationals"}, \
    {"{\"op\":\"roots\",\"expr\":\"x^2-2\"}", "x = sqrt(2)"}, \
    {"{\"op\":\"roots\",\"expr\":\"x^3-6*x^2+11*x-6\"}", "x = 3"}, \
    {"{\"op\":\"roots\",\"expr\":\"x^5-x-1\"}", "x ~ 1.16730397826142"}, \
    {"{\"op\":\"poly_gcd\",\"a\":\"x^4-1\",\"b\":\"x^6-1\"}", "gcd = x^2 - 1"}, \
    {"{\"op\":\"resultant\",\"a\":\"x^2-2\",\"b\":\"x^2-3\"}", "resultant = 1"}, \
    {"{\"op\":\"discriminant\",\"expr\":\"x^3-x+1\"}", "discriminant = -23"}, \
    {"{\"op\":\"partial_fractions\",\"expr\":\"1/(x^2-1)\"}", "1/(2*(x - 1))"},
