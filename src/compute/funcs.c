/* ---------- compute: funcoes chamadas com valores ja prontos ----------
 * A tabela kc_tab e a unica lista: nome, aridade, funcao, grupo e assinatura (a mesma do help e das mensagens de erro). */
static double kc_deg(void) { return M_PI / 180; }
/* x = k pi/12 a menos do arredondamento? devolve k mod 24, ou -1 */
static int kf_grid(double x) { const double k = floor(x * 12 / M_PI + 0.5); if (fabs(k) > 1e9 || fabs(x - k * (M_PI / 12)) > 5e-16 * fabs(x)) return -1; return (int)(((int64_t)k % 24 + 24) % 24); }
static KcV *kf_trig(const char *f, KcV *a) {      /* seno e cosseno exatos nos angulos notaveis com valor racional */
    if (a->t == KT_BIG || kc.digits) {
        const Kf x = kv_kf(a); Kf s, c; kf_sincos(x, &s, &c); const long tol = -kc.prec + 20 + (kf_mag(x) > 0 ? kf_mag(x) : 0); const int s0 = kf_mag(s) < tol, c0 = kf_mag(c) < tol;      /* residuo do pi truncado: zero */
        if (*f == 's') return s0 ? kv_i(0) : kv_f(s);
        if (*f == 'c') return c0 ? kv_i(0) : kv_f(c);
        if (c0) kc_fail("the tangent is not defined at this angle (cos = 0). Next: check the angle"); return s0 ? kv_i(0) : kv_f(kf_div(s, c));
    }
    const double x = kv_x(a); int k = kf_grid(x);
    if (*f == 't') { if (k >= 0) { k %= 12; if (k == 6) kc_fail("the tangent is not defined at this angle (cos = 0). Next: check the angle"); if (!k) return kv_i(0); if (k == 3 || k == 9) return kv_i(k == 3 ? 1 : -1); } return kv_d(tan(x)); }
    if (k >= 0) { if (*f == 'c') k = (k + 6) % 24; const int sg = k >= 12 ? -1 : 1; k %= 12; if (!k) return kv_i(0); if (k == 6) return kv_i(sg); if (k == 2 || k == 10) return kv_ii(sg, 2); }
    return kv_d(*f == 's' ? sin(x) : cos(x));
}
static KcV *kf_fn1(const char *f, KcV *a);
static KcV *kf_cplx(const char *f, KcV *a) {
    double re, im; kv_cx(a, &re, &im); const KcC z = kc_cx(re, im); KcC r;
    if (!strcmp(f, "exp")) r = cexp(z); else if (!strcmp(f, "ln")) { if (re == 0 && im == 0) kc_fail("the logarithm of 0 is not defined. Next: check the argument"); r = clog(z); }
    else if (!strcmp(f, "sin")) r = csin(z); else if (!strcmp(f, "cos")) r = ccos(z); else if (!strcmp(f, "tan")) r = ctan(z);
    else if (!strcmp(f, "asin")) r = casin(z); else if (!strcmp(f, "acos")) r = cacos(z); else if (!strcmp(f, "atan")) r = catan(z);
    else if (!strcmp(f, "sinh")) r = csinh(z); else if (!strcmp(f, "cosh")) r = ccosh(z); else if (!strcmp(f, "tanh")) r = ctanh(z);
    else if (!strcmp(f, "asinh")) r = casinh(z); else if (!strcmp(f, "acosh")) r = cacosh(z); else if (!strcmp(f, "atanh")) r = catanh(z);
    else kc_fail("%s is not available for complex numbers. Next: use abs(z), re(z) or im(z) first", f);
    return kv_c(creal(r), cimag(r));
}
static KcV *kf_exactlog(const KcV *a, uint32_t b) {      /* log_b exato de uma potencia inteira de b */
    if (!kv_exact(a) || a->q.n->neg || !a->q.n->n) return NULL;
    const int inv = kb_is1(a->q.n) && !kb_is1(a->q.d); if (!inv && !kb_is1(a->q.d)) return NULL;
    Kb *t = kb_copy(inv ? a->q.d : a->q.n); if (kb_bits(t) > 100000) return NULL;
    int64_t k = 0; while (!kb_is1(t)) { if (kb_divs(t, b)) return NULL; k++; kc_tick(); } return kv_i(inv ? -k : k);
}
static KcV *kf_fn1(const char *f, KcV *a) {
    if (a->t == KT_LIST) { KcV *r = kv_list(a->l.n); for (int i = 0; i < r->l.n; i++) r->l.v[i] = kf_fn1(f, a->l.v[i]); return r; }
    if (a->t == KT_BOOL) a = kv_i(a->b);
    if (a->t == KT_SYM) return ky_num(kn_fn(f, a->y));
    if (!strcmp(f, "sqrt")) return a->t == KT_QTY ? kv_pow(a, kv_ii(1, 2)) : kv_sqrt(a);
    if (!strcmp(f, "abs")) { if (a->t == KT_CPX) return kv_d(hypot(a->c.re, a->c.im)); if (a->t == KT_QTY) return kv_x(a->u.v) < 0 ? kv_neg(a) : a; return kv_real(a) && kv_cmp(a, kv_i(0)) < 0 ? kv_neg(a) : (kv_x(a), a); }
    if (a->t == KT_CPX) return kf_cplx(f, a);
    if (!kv_real(a)) { if (a->t == KT_QTY) kc_fail("%s needs a plain number and this value has a unit. Next: divide by a unit first, or use num(x, \"unit\")", f); kv_x(a); }
    if (!strcmp(f, "cbrt")) { if (kv_exact(a)) { Kb *n = kb_abs(a->q.n), *p = kb_iroot(n, 3), *q = kb_iroot(a->q.d, 3); if (!kb_cmp(kb_pow(p, 3), n) && !kb_cmp(kb_pow(q, 3), a->q.d)) return kv_q(a->q.n->neg ? kb_neg(p) : p, q); } if (kc.digits || a->t == KT_BIG) { const Kf x = kv_kf(a), r = kf_pow(kf_abs(x), kf_rat(kb_u64(1), kb_u64(3))); return kv_f(kf_sgn(x) < 0 ? kf_neg(r) : r); } return kv_d(cbrt(kv_x(a))); }
    if (!strcmp(f, "sin") || !strcmp(f, "cos") || !strcmp(f, "tan")) return kv_is0(a) ? kv_i(*f == 'c') : kf_trig(f, a);
    if (!strcmp(f, "sec")) return kv_div(kv_i(1), kf_fn1("cos", a)); if (!strcmp(f, "csc")) return kv_div(kv_i(1), kf_fn1("sin", a)); if (!strcmp(f, "cot")) return kv_div(kf_fn1("cos", a), kf_fn1("sin", a));
    const double x = kv_x(a); const int z = kv_is0(a), sgn = kv_exact(a) || a->t == KT_BIG ? kv_cmp(a, kv_i(0)) : x < 0 ? -1 : x > 0; const int big = (kc.digits || a->t == KT_BIG) && a->t != KT_DBL;
    if (!strcmp(f, "log10") || !strcmp(f, "log2")) { KcV *e = kf_exactlog(a, f[4] ? 10 : 2); if (e) return e; if (sgn <= 0) return kv_div(kf_fn1("ln", a), kf_fn1("ln", kv_i(f[4] ? 10 : 2))); if (big) return kv_f(kf_div(kf_ln(kv_kf(a)), kf_ln(kf_i(f[4] ? 10 : 2)))); if (kv_exact(a) && !kc_fin(x)) { const Kf b = kv_kf(a); const long m = kf_mag(b); return kv_d(((double)m + log2(kf_dbl(kf_scale(b, -m)))) * (f[4] ? 0.30102999566398120 : 1)); } return kv_d(f[4] ? log10(x) : log2(x)); }
    if (!strcmp(f, "ln")) { if (z) kc_fail("the logarithm of 0 is not defined. Next: check the argument"); if (sgn < 0) { kc_note("logarithm of a negative number: principal complex value"); return kf_cplx(f, a); } if (kv_isint(a, 1)) return kv_i(0); if (big) return kv_f(kf_ln(kv_kf(a))); if (!kc_fin(x) || (x == 0)) { const Kf b = kv_kf(a); const long m = kf_mag(b); return kv_d((double)m * M_LN2 + log(kf_dbl(kf_scale(b, -m)))); } return kv_d(log(x)); }
    if (!strcmp(f, "exp")) { if (z) return kv_i(1); if (big) return kv_f(kf_exp(kv_kf(a))); return kv_d(exp(x)); }
    if (z && kc_in("|asin|atan|sinh|tanh|asinh|atanh|erf|expm1|log1p|", f)) return kv_i(0);
    if (z && !strcmp(f, "cosh")) return kv_i(1);
    if ((!strcmp(f, "asin") || !strcmp(f, "acos")) && fabs(x) > 1) { kc_note("argument outside [-1, 1]: complex value"); return kf_cplx(f, a); }
    if (!strcmp(f, "acosh") && x < 1) return kf_cplx(f, a);
    if (!strcmp(f, "atanh")) { if (fabs(x) == 1) kc_fail("atanh is infinite at 1 and -1. Next: check the argument"); if (fabs(x) > 1) return kf_cplx(f, a); }
    if (!strcmp(f, "acos") && kv_isint(a, 1)) return kv_i(0);
    if (!strcmp(f, "gamma") || !strcmp(f, "lgamma")) {
        if (sgn <= 0 && (a->t == KT_INT || x == floor(x))) kc_fail("gamma is not defined at 0 and the negative integers. Next: check the argument");
        if (*f == 'g' && a->t == KT_INT && kb_fits64(a->q.n) && x <= 200000 && (x < 171 || !big)) return kv_b(kz_fact(kb_i(a->q.n) - 1));
        if (big) { if (x > 1e6) kc_fail("gamma with this precision is limited to 1e6. Next: use fewer digits"); const Kf g = kf_gamma(kv_kf(a)); return kv_f(*f == 'g' ? g : kf_ln(kf_abs(g))); }
        return kv_d(*f == 'g' ? tgamma(x) : ks_lgam(x));
    }
    if (!strcmp(f, "zeta")) {
        if (kv_isint(a, 1)) kc_fail("zeta is infinite at 1. Next: check the argument"); if (z) return kv_ii(-1, 2);
        if (a->t == KT_INT && sgn < 0) { const int k = (int)kv_int(kv_neg(a), "the argument", 1, 2000); return kv_neg(kv_div(kz_bernoulli(k + 1), kv_i(k + 1))); }
        if (sgn < 0) kc_fail("zeta of a negative non-integer is not supported. Next: use the reflection formula"); if (x > 10000) return kv_d(1);
        const long pr = kc.prec; if (!big) kc.prec = 80; const Kf r = kf_zeta(kv_kf(a)); kc.prec = pr; return big ? kv_f(r) : kv_d(kf_dbl(r));
    }
    if (big) {
        const Kf X = kv_kf(a), one = kf_i(1); KF_GUARD(40 + (kf_mag(X) < 0 ? -kf_mag(X) : 0) * 2); Kf r; const Kf x2 = kf_mul(X, X);
        if (!strcmp(f, "atan")) r = kf_atan(X); else if (!strcmp(f, "asin") || !strcmp(f, "acos")) { const Kf w = kf_sqrt(kf_sub(one, x2)); r = kf_is0(w) ? kf_scale(kf_sgn(X) < 0 ? kf_neg(kf_pi()) : kf_pi(), -1) : kf_atan(kf_div(X, w)); if (f[1] == 'c') r = kf_sub(kf_scale(kf_pi(), -1), r); }
        else if (!strcmp(f, "sinh") || !strcmp(f, "cosh") || !strcmp(f, "tanh")) { const Kf e = kf_exp(X), i = kf_div(one, e), s = kf_sub(e, i), c = kf_add(e, i); r = *f == 's' ? kf_scale(s, -1) : *f == 'c' ? kf_scale(c, -1) : kf_div(s, c); }
        else if (!strcmp(f, "asinh")) { r = kf_ln(kf_add(kf_abs(X), kf_sqrt(kf_add(x2, one)))); if (kf_sgn(X) < 0) r = kf_neg(r); } else if (!strcmp(f, "acosh")) r = kf_ln(kf_add(X, kf_sqrt(kf_sub(x2, one)))); else if (!strcmp(f, "atanh")) r = kf_scale(kf_ln(kf_div(kf_add(one, X), kf_sub(one, X))), -1);
        else if (!strcmp(f, "erf")) r = kf_erf(X); else if (!strcmp(f, "erfc")) { if (x > 0) { kc.prec += (long)(x * x * 1.45); if (kc.prec > 200000) kc_fail("erfc is too small there. Next: use a smaller argument"); } r = kf_sub(kf_i(1), kf_erf(X)); } else if (!strcmp(f, "expm1")) r = kf_sub(kf_exp(X), one); else if (!strcmp(f, "log1p")) r = kf_ln(kf_add(one, X)); else { kc.prec = sp_; goto dbl; }
        kc.prec = sp_; return kv_f(kf_mk(r.m, r.e));
    }
dbl:
    for (size_t i = 0; i < sizeof kf_t1 / sizeof *kf_t1; i++) if (!strcmp(kf_t1[i].n, f)) return kv_d(kf_t1[i].f(x));
    kc_fail("internal: function %s", f);
}
/* arredondamento exato: modo f piso, c teto, t trunca, r meio para longe do zero; d casas decimais */
static KcV *kf_round_(KcV *a, char m, int64_t d) {
    if (a->t == KT_LIST) { KcV *r = kv_list(a->l.n); for (int i = 0; i < r->l.n; i++) r->l.v[i] = kf_round_(a->l.v[i], m, d); return r; }
    if (a->t == KT_QTY) { if (!a->u.disp) { KcV *r = kv_new(KT_QTY); *r = *a; r->u.v = kf_round_(a->u.v, m, d); return r; } KcV *r = kv_new(KT_QTY); *r = *a; r->u.dv = kf_round_(a->u.dv, m, d); r->u.v = kv_mul(r->u.dv, kv_div(a->u.v, kv_is0(a->u.dv) ? kv_i(1) : a->u.dv)); return r; }
    if (a->t == KT_BOOL) a = kv_i(a->b);
    if (a->t == KT_INT && d >= 0) return a;
    if (!kv_real(a)) kv_x(a);
    KcV *x = a->t == KT_DBL ? ({ int e; const double f = frexp(a->x, &e); kv_mul(kv_i((int64_t)ldexp(f, 53)), kv_pow(kv_i(2), kv_i(e - 53))); }) : a->t == KT_BIG ? kv_mul(kv_b(a->f.m), kv_pow(kv_i(2), kv_i(a->f.e))) : a; KcV *p = kv_pow(kv_i(10), kv_i(d)); const int dbl = a->t == KT_DBL;
    x = kv_mul(x, p); const int ng = x->q.n->neg; if (m == 'r') { x = kv_add(ng ? kv_neg(x) : x, kv_ii(1, 2)); } else if (m == 't' && ng) x = kv_neg(x);
    Kb *q; kb_divf(x->q.n, x->q.d, &q, NULL); if (m == 'c' && x->t == KT_RAT) q = kb_add(q, kb_u64(1)); if ((m == 'r' || m == 't') && ng) q = kb_neg(q); (void)dbl;
    return kv_div(kv_b(q), p);
}
#define KF_FN(name) static KcV *name(KcV **a, int n)
#define U_ (void)n; (void)a
KF_FN(fz_floor) { return kf_round_(a[0], 'f', n > 1 ? kv_int(a[1], "the number of places", -1000, 10000) : 0); }
KF_FN(fz_ceil) { return kf_round_(a[0], 'c', n > 1 ? kv_int(a[1], "the number of places", -1000, 10000) : 0); }
KF_FN(fz_trunc) { return kf_round_(a[0], 't', n > 1 ? kv_int(a[1], "the number of places", -1000, 10000) : 0); }
KF_FN(fz_round) { return kf_round_(a[0], 'r', n > 1 ? kv_int(a[1], "the number of places", -1000, 10000) : 0); }
KF_FN(fz_sign) { U_; return kv_i(kv_cmp(a[0], kv_i(0))); }
KF_FN(fz_log) { if (n == 1) return kf_fn1("ln", a[0]); if (a[1]->t == KT_INT && a[1]->q.n->n == 1 && !a[1]->q.n->neg && a[1]->q.n->d[0] > 1) { KcV *e = kf_exactlog(a[0], a[1]->q.n->d[0]); if (e) return e; if (kv_isint(a[1], 10)) return kf_fn1("log10", a[0]); if (kv_isint(a[1], 2)) return kf_fn1("log2", a[0]); } return kv_div(kf_fn1("ln", a[0]), kf_fn1("ln", a[1])); }
KF_FN(fz_root) { U_; if (kv_real(a[0]) && a[1]->t == KT_INT && kv_x(a[0]) < 0) { if (!kb_odd(a[1]->q.n)) return kv_pow(a[0], kv_div(kv_i(1), a[1])); return kv_neg(kv_pow(kv_neg(a[0]), kv_div(kv_i(1), a[1]))); } return kv_pow(a[0], kv_div(kv_i(1), a[1])); }
KF_FN(fz_atan2) { U_; if (kc.digits) { Kf y = kv_kf(a[0]), x = kv_kf(a[1]); if (kf_is0(x) && kf_is0(y)) kc_fail("atan2(0, 0) is not defined. Next: check the arguments"); if (kf_is0(x)) return kv_f(kf_scale(kf_sgn(y) < 0 ? kf_neg(kf_pi()) : kf_pi(), -1)); Kf r = kf_atan(kf_div(y, x)); if (kf_sgn(x) < 0) r = kf_sgn(y) < 0 ? kf_sub(r, kf_pi()) : kf_add(r, kf_pi()); return kv_f(r); } return kv_d(atan2(kv_x(a[0]), kv_x(a[1]))); }
KF_FN(fz_hypot) { KcV *s = kv_i(0); for (int i = 0; i < n; i++) s = kv_add(s, kv_mul(a[i], a[i])); return a[0]->t == KT_QTY ? kv_pow(s, kv_ii(1, 2)) : kv_sqrt(s); }
KF_FN(fz_re) { U_; double x, y; if (kv_real(a[0])) return a[0]; kv_cx(a[0], &x, &y); return kv_d(x); }
KF_FN(fz_im) { U_; double x, y; if (kv_real(a[0])) return kv_i(0); kv_cx(a[0], &x, &y); return kv_d(y); }
KF_FN(fz_arg) { U_; double x, y; kv_cx(a[0], &x, &y); return kv_d(atan2(y, x)); }
KF_FN(fz_conj) { U_; double x, y; if (kv_real(a[0])) return a[0]; kv_cx(a[0], &x, &y); return kv_c(x, -y); }
KF_FN(fz_polar) { U_; const double r = kv_x(a[0]), t = kv_x(a[1]); return kv_c(r * cos(t), r * sin(t)); }
KF_FN(fz_min) { const int mx = 0; if (n == 1 && a[0]->t == KT_LIST) { n = a[0]->l.n; a = a[0]->l.v; } if (!n) kc_fail("min of an empty list. Next: pass at least one value"); KcV *m = a[0]; for (int i = 1; i < n; i++) { const int c = kv_cmp(a[i], m); if (mx ? c > 0 : c < 0) m = a[i]; } kv_cmp(m, m); return m; }
KF_FN(fz_max) { if (n == 1 && a[0]->t == KT_LIST) { n = a[0]->l.n; a = a[0]->l.v; } if (!n) kc_fail("max of an empty list. Next: pass at least one value"); KcV *m = a[0]; for (int i = 1; i < n; i++) if (kv_cmp(a[i], m) > 0) m = a[i]; kv_cmp(m, m); return m; }
KF_FN(fz_mod) { U_; return kv_op('%', a[0], a[1]); }
KF_FN(fz_divmod) { U_; KcV *r = kv_list(2); r->l.v[0] = kv_op('\\', a[0], a[1]); r->l.v[1] = kv_op('%', a[0], a[1]); return r; }
KF_FN(fz_frac) { U_; KcV *x = a[0]; if (x->t == KT_DBL) { int e; const double f = frexp(x->x, &e); x = kv_mul(kv_i((int64_t)ldexp(f, 53)), kv_pow(kv_i(2), kv_i(e - 53))); } if (!kv_exact(x)) kc_fail("frac needs an exact value. Next: use rationalize(x, 1000) for the nearest simple fraction"); KcS s = {0}; ks_fmt(&s, "%s/%s", kb_repr(x->q.n, 1), kb_repr(x->q.d, 1)); return kv_s(s.p); }
static KcV *kf_exactof(KcV *x) { if (kv_exact(x)) return x; if (x->t == KT_BIG) return kv_mul(kv_b(x->f.m), kv_pow(kv_i(2), kv_i(x->f.e))); int e; const double f = frexp(kv_x(x), &e); return kv_mul(kv_i((int64_t)ldexp(f, 53)), kv_pow(kv_i(2), kv_i(e - 53))); }
KF_FN(fz_rationalize) {      /* melhor aproximacao com denominador ate M */
    KcV *x = kf_exactof(a[0]); Kb *M = n > 1 ? kz_pos(a[1], "the largest denominator") : kb_u64(1000000); if (kb_cmp(x->q.d, M) <= 0) return x;
    Kb *p = x->q.n, *q = x->q.d, *p0 = kb_u64(0), *q0 = kb_u64(1), *p1 = kb_u64(1), *q1 = kb_u64(0);
    for (;;) { Kb *f, *r; kb_divf(p, q, &f, &r); Kb *q2 = kb_add(q0, kb_mul(f, q1)); if (kb_cmp(q2, M) > 0) break; Kb *p2 = kb_add(p0, kb_mul(f, p1)); p0 = p1; q0 = q1; p1 = p2; q1 = q2; p = q; q = r; }
    Kb *k = kb_div(kb_sub(M, q0), q1); KcV *u = kv_q(kb_add(p0, kb_mul(k, p1)), kb_add(q0, kb_mul(k, q1))), *v = kv_q(p1, q1), *du = kv_sub(u, x), *dv = kv_sub(v, x); if (kv_x(du) < 0 || kv_cmp(du, kv_i(0)) < 0) du = kv_neg(du); if (kv_cmp(dv, kv_i(0)) < 0) dv = kv_neg(dv); return kv_cmp(dv, du) <= 0 ? v : u;
}
KF_FN(fz_contfrac) { KcV *x = kf_exactof(a[0]); const int m = n > 1 ? (int)kv_int(a[1], "the number of terms", 1, 10000) : a[0]->t == KT_DBL ? 12 : 1000; KcV *r = kv_list(m); int k = 0; Kb *p = x->q.n, *q = x->q.d; while (q->n && k < m) { Kb *f, *t; kb_divf(p, q, &f, &t); r->l.v[k++] = kv_b(f); p = q; q = t; } r->l.n = k; return r; }
KF_FN(fz_full) { U_; KcV *r = kv_new(a[0]->t); *r = *a[0]; r->dg = -1; return r; }
KF_FN(fz_base) { U_; Kb *b = kv_big(a[0], "the number"); const int k = (int)kv_int(a[1], "the base", 2, 36); if (kb_bits(b) > 400000) kc_fail("the number is too long to write in another base. Next: use a smaller one"); return kv_s(kb_text(b, k)); }
KF_FN(fz_frombase) { U_; const int k = (int)kv_int(a[1], "the base", 2, 36); if (a[0]->t != KT_STR) kc_fail("the digits must be a text. Next: frombase(\"ff\", 16)"); const char *s = a[0]->s; const int ng = *s == '-'; s += ng; if (k == 16 && s[0] == '0' && (s[1] | 32) == 'x') s += 2; if (!*s) kc_fail("the text has no digits. Next: frombase(\"ff\", 16)"); Kb *b = kb_parse(s, strlen(s), k); return kv_b(ng ? kb_neg(b) : b); }
KF_FN(fz_numdigits) { U_; return kv_i(kb_ndig(kv_big(a[0], "the number"))); }
KF_FN(fz_digitsum) { U_; Kb *t = kb_copy(kb_abs(kv_big(a[0], "the number"))); int64_t s = 0; while (t->n) { uint32_t r = kb_divs(t, 1000000000u); while (r) { s += r % 10; r /= 10; } kc_tickn((unsigned)t->n); } return kv_i(s); }
static KcV *kf_bits(KcV *x, KcV *y, int op) {      /* complemento de dois com largura suficiente */
    const Kb *a = kv_big(x, "the operand"), *b = kv_big(y, "the operand"); const long w = (kb_bits(a) > kb_bits(b) ? kb_bits(a) : kb_bits(b)) + 1; Kb *m = kb_shl(kb_u64(1), w); if (a->neg) a = kb_add(a, m); if (b->neg) b = kb_add(b, m);
    const int n = (int)(w / 32) + 1; Kb *r = kb_new(n); for (int i = 0; i < n; i++) { const uint32_t p = i < a->n ? a->d[i] : 0, q = i < b->n ? b->d[i] : 0; r->d[i] = op == '&' ? p & q : op == '|' ? p | q : p ^ q; } kb_trim(r); return kv_b(kb_bit(r, w - 1) ? kb_sub(r, m) : r);
}
KF_FN(fz_bitand) { U_; return kf_bits(a[0], a[1], '&'); }
KF_FN(fz_bitor) { U_; return kf_bits(a[0], a[1], '|'); }
KF_FN(fz_bitxor) { U_; return kf_bits(a[0], a[1], '^'); }
KF_FN(fz_shl) { U_; return kv_b(kb_shl(kv_big(a[0], "the number"), kv_int(a[1], "the shift", 0, KC_MAXBITS))); }
KF_FN(fz_shr) { U_; Kb *q; kb_divf(kv_big(a[0], "the number"), kb_shl(kb_u64(1), kv_int(a[1], "the shift", 0, KC_MAXBITS)), &q, NULL); return kv_b(q); }
KF_FN(fz_popcount) { U_; const Kb *b = kv_big(a[0], "the number"); int64_t c = 0; for (int i = 0; i < b->n; i++) c += __builtin_popcount(b->d[i]); return kv_i(c); }
KF_FN(fz_beta) { U_; return kv_div(kv_mul(kf_fn1("gamma", a[0]), kf_fn1("gamma", a[1])), kf_fn1("gamma", kv_add(a[0], a[1]))); }
KF_FN(fz_gammap) { U_; return kv_d(ks_gammap(kv_x(a[0]), kv_x(a[1]), 0)); }
KF_FN(fz_betai) { U_; return kv_d(ks_betai(kv_x(a[1]), kv_x(a[2]), kv_x(a[0]))); }
KF_FN(fz_besselj) { U_; return kv_d(jn((int)kv_int(a[0], "the order", 0, 1000), kv_x(a[1]))); }
KF_FN(fz_bessely) { U_; const double x = kv_x(a[1]); if (!(x > 0)) kc_fail("bessely needs x > 0. Next: check the argument"); return kv_d(yn((int)kv_int(a[0], "the order", 0, 1000), x)); }
KF_FN(fz_lambertw) { U_; const double x = kv_x(a[0]); if (x < -1 / M_E) kc_fail("lambertw needs x >= -1/e. Next: check the argument"); double w = x < 1 ? x < -0.3 ? -1 + sqrt(2 * (M_E * x + 1)) : x / (1 + x) : log(x) - log(log(x) + 1); for (int i = 0; i < 60; i++) { const double e = exp(w), f = w * e - x, d = f / (e * (w + 1) - (w + 2) * f / (2 * w + 2)); if (!kc_fin(d)) break; w -= d; if (fabs(d) <= 1e-16 * fabs(w)) break; } return kv_d(w); }
/* teoria dos numeros */
KF_FN(fz_gcd) { if (n == 1 && a[0]->t == KT_LIST) { n = a[0]->l.n; a = a[0]->l.v; } Kb *g = kb_u64(0); for (int i = 0; i < n; i++) g = kb_gcd(g, kv_big(a[i], "an argument of gcd")); return kv_b(g); }
KF_FN(fz_lcm) { if (n == 1 && a[0]->t == KT_LIST) { n = a[0]->l.n; a = a[0]->l.v; } Kb *l = kb_u64(1); for (int i = 0; i < n; i++) { Kb *b = kb_abs(kv_big(a[i], "an argument of lcm")); if (!b->n) return kv_i(0); l = kb_mul(l, kb_div(b, kb_gcd(l, b))); } return kv_b(l); }
KF_FN(fz_egcd) { U_; Kb *x, *y, *g = kb_egcd(kv_big(a[0], "a"), kv_big(a[1], "b"), &x, &y); static const char *const nm[] = {"gcd", "x", "y"}; return KV_REC(nm, kv_b(g), kv_b(x), kv_b(y)); }
static Kb *kf_inv(const Kb *b, const Kb *m) { Kb *r = kb_modinv(b, m); if (!r) kc_fail("no inverse exists: the number and the modulus share the factor %s. Next: check gcd(a, m)", kb_repr(kb_gcd(b, m), 0)); return r; }
KF_FN(fz_modinv) { U_; return kv_b(kf_inv(kv_big(a[0], "a"), kz_modulus(a[1]))); }
KF_FN(fz_modpow) { U_; Kb *b = kv_big(a[0], "the base"), *e = kv_big(a[1], "the exponent"), *m = kz_modulus(a[2]); if (e->neg) { b = kf_inv(b, m); e = kb_neg(e); } return kv_b(kb_modpow(b, e, m)); }
KF_FN(fz_isprime) { U_; const Kb *b = kv_big(a[0], "the number"); if (kb_bits(b) > 64 && kz_prime(b)) kc_note("above 64 bits the test is Baillie-PSW plus 8 Miller-Rabin bases: no known composite passes it, but it is not a proof"); return kv_bool(kz_prime(b)); }
KF_FN(fz_nextprime) { U_; return kv_b(kz_next(kv_big(a[0], "the number"), 1)); }
KF_FN(fz_prevprime) { U_; return kv_b(kz_next(kv_big(a[0], "the number"), -1)); }
KF_FN(fz_primepi) { U_; return kv_i(kz_primepi(kv_int(a[0], "the limit", INT64_MIN + 1, 1000000000))); }
KF_FN(fz_primes) { const int64_t lo = n > 1 ? kv_int(a[0], "the start", INT64_MIN + 1, 1000000000) : 2, hi = kv_int(a[n - 1], "the end", INT64_MIN + 1, 1000000000); if (hi < 2 || hi < lo) return kv_list(0); const unsigned char *s = kz_sieve(hi); int64_t c = 0; for (int64_t i = lo < 2 ? 2 : lo; i <= hi; i++) c += KZ_ISP(s, i); if (c > 100000) kc_fail("there are %lld primes in this range, too many to list. Next: use primepi(n) to count, or a smaller range", (long long)c); KcV *r = kv_list((int)c); int k = 0; for (int64_t i = lo < 2 ? 2 : lo; i <= hi; i++) if (KZ_ISP(s, i)) r->l.v[k++] = kv_i(i); return r; }
KF_FN(fz_nthprime) { U_; const int64_t k = kv_int(a[0], "n", 1, 50000000); const int64_t hi = k < 6 ? 13 : (int64_t)((double)k * (log((double)k) + log(log((double)k)))) + 10; const unsigned char *s = kz_sieve(hi > 1000000000 ? 1000000000 : hi); if (k == 1) return kv_i(2); int64_t c = 1; for (int64_t i = 3; i <= hi; i += 2) if (KZ_ISP(s, i) && ++c == k) return kv_i(i); kc_fail("this prime is above 1e9. Next: use a smaller n"); }
KF_FN(fz_divisors) { U_; return kz_divisors(kz_pos(a[0], "the number")); }
KF_FN(fz_numdivisors) { U_; return kv_b(kz_sigma(kz_pos(a[0], "the number"), 0)); }
KF_FN(fz_sigma) { return kv_b(kz_sigma(kz_pos(a[0], "the number"), n > 1 ? (uint64_t)kv_int(a[1], "k", 0, 1000) : 1)); }
KF_FN(fz_totient) { U_; return kv_b(kz_totient(kz_pos(a[0], "the number"))); }
KF_FN(fz_carmichael) { U_; return kv_b(kz_carmichael(kz_pos(a[0], "the number"))); }
KF_FN(fz_moebius) { U_; int k; KzF *f = kz_factor(kz_pos(a[0], "the number"), &k); for (int i = 0; i < k; i++) if (f[i].e > 1) return kv_i(0); return kv_i(k & 1 ? -1 : 1); }
KF_FN(fz_jacobi) { U_; const Kb *m = kz_pos(a[1], "n"); if (!kb_odd(m)) kc_fail("the Jacobi symbol needs an odd n. Next: check n"); return kv_i(kz_jacobi(kv_big(a[0], "a"), m)); }
KF_FN(fz_order) { U_; return kv_b(kz_order(kv_big(a[0], "a"), kz_modulus(a[1]))); }
KF_FN(fz_primroot) { U_; return kv_b(kz_primroot(kz_modulus(a[0]))); }
KF_FN(fz_sqrtmod) { U_; const Kb *p = kz_modulus(a[1]); if (!kz_prime(p)) kc_fail("sqrtmod needs a prime modulus. Next: factor the modulus, solve for each prime and join with crt"); Kb *r = kz_sqrtmod(kv_big(a[0], "a"), p); if (!r) kc_fail("the number has no square root modulo this prime (jacobi = -1). Next: nothing to compute; check the number"); return kv_b(r); }
KF_FN(fz_dlog) { U_; KcV *r = kz_dlog(kv_big(a[0], "g"), kv_big(a[1], "h"), kz_modulus(a[2])); if (!r) kc_fail("h is not a power of g modulo n. Next: check the numbers"); return r; }
KF_FN(fz_crt) { U_; if (a[0]->t != KT_LIST || a[1]->t != KT_LIST || a[0]->l.n != a[1]->l.n || !a[0]->l.n) kc_fail("crt takes the remainders and the moduli in two lists of the same size. Next: crt([2, 3], [3, 5])"); Kb *x = kb_u64(0), *m = kb_u64(1); for (int i = 0; i < a[0]->l.n; i++) { Kb *r = kv_big(a[0]->l.v[i], "a remainder"), *k = kz_modulus(a[1]->l.v[i]), *g = kb_gcd(m, k), *d = kb_sub(r, x); if (kb_mod(d, g)->n) kc_fail("the congruences contradict each other. Next: check the remainders"); Kb *kg = kb_div(k, g), *iv = kb_is1(kg) ? kb_u64(0) : kb_modinv(kb_div(m, g), kg); x = kb_add(x, kb_mul(m, kb_mod(kb_mul(kb_div(d, g), iv), kg))); m = kb_mul(m, kg); x = kb_mod(x, m); } static const char *const nm[] = {"x", "modulus"}; return KV_REC(nm, kv_b(x), kv_b(m)); }
KF_FN(fz_isqrt) { U_; const Kb *b = kv_big(a[0], "the number"); if (b->neg) kc_fail("isqrt needs a number that is not negative. Next: use sqrt for a complex root"); return kv_b(kb_isqrt(b)); }
KF_FN(fz_iroot) { U_; const Kb *b = kv_big(a[0], "the number"); if (b->neg) kc_fail("iroot needs a number that is not negative. Next: check it"); return kv_b(kb_iroot(b, (int)kv_int(a[1], "the order of the root", 1, 1000000))); }
/* combinatoria */
KF_FN(fz_fact) { U_; if (a[0]->t != KT_INT) return kf_fn1("gamma", kv_add(a[0], kv_i(1))); return kv_b(kz_fact(kv_int(a[0], "the argument of the factorial", 0, 1LL << 40))); }
KF_FN(fz_binom) { U_; return kv_b(kz_binom(kv_big(a[0], "n"), kv_int(a[1], "k", INT64_MIN + 1, INT64_MAX - 1))); }
KF_FN(fz_perm) { const int64_t m = kv_int(a[0], "n", 0, 1LL << 60), k = n > 1 ? kv_int(a[1], "k", 0, 1LL << 60) : m; if (k > m) return kv_i(0); if (k > 200000) kc_fail("this number is too long to write. Next: use lgamma for its logarithm"); return kv_b(k ? kz_prodr((uint64_t)(m - k + 1), (uint64_t)m) : kb_u64(1)); }
KF_FN(fz_multinomial) { if (n == 1 && a[0]->t == KT_LIST) { n = a[0]->l.n; a = a[0]->l.v; } int64_t s = 0; Kb *r = kb_u64(1); for (int i = 0; i < n; i++) { const int64_t k = kv_int(a[i], "each count", 0, 200000); s += k; r = kb_mul(r, kz_binom(kb_i64(s), k)); } return kv_b(r); }
KF_FN(fz_fib) { U_; Kb *x, *y; kz_fib((uint64_t)kv_int(a[0], "n", 0, 5000000), &x, &y); return kv_b(x); }
KF_FN(fz_lucas) { U_; Kb *x, *y; kz_fib((uint64_t)kv_int(a[0], "n", 0, 5000000), &x, &y); return kv_b(kb_sub(kb_shl(y, 1), x)); }
KF_FN(fz_catalan) { U_; const int64_t k = kv_int(a[0], "n", 0, 100000); return kv_b(kb_div(kz_binom(kb_i64(2 * k), k), kb_i64(k + 1))); }
KF_FN(fz_bell) { U_; const int k = (int)kv_int(a[0], "n", 0, 1500); Kb **s = kz_stirling2(k), *r = kb_u64(0); for (int i = 0; i <= k; i++) r = kb_add(r, s[i]); return kv_b(r); }
KF_FN(fz_stirling2) { U_; const int m = (int)kv_int(a[0], "n", 0, 1500), k = (int)kv_int(a[1], "k", 0, 1000000); return kv_b(k > m ? kb_u64(0) : kz_stirling2(m)[k]); }
KF_FN(fz_stirling1) { U_; const int m = (int)kv_int(a[0], "n", 0, 1500), k = (int)kv_int(a[1], "k", 0, 1000000); if (k > m) return kv_i(0); Kb **s = (Kb **)kc_alloc((size_t)(m + 2) * sizeof *s); for (int i = 0; i <= m; i++) s[i] = kb_u64(!i); for (int i = 1; i <= m; i++) { for (int j = i; j; j--) s[j] = kb_add(kb_muls(s[j], i - 1), s[j - 1]); s[0] = kb_u64(0); kc_tick(); } return kv_b(s[k]); }
KF_FN(fz_derange) { U_; const int64_t k = kv_int(a[0], "n", 0, 20000); Kb *d = kb_u64(1); const KcMark m = kc_mark(); const size_t t = kc.ar.total; for (int64_t i = 1; i <= k; i++) { d = kb_add(kb_muls(d, i), kb_i64(i & 1 ? -1 : 1)); kc_tick(); KB_KEEP(m, t, &d); } return kv_b(d); }
KF_FN(fz_partitions) { U_; return kv_b(kz_partitions((int)kv_int(a[0], "n", 0, 20000))); }
KF_FN(fz_bernoulli) { U_; return kz_bernoulli((int)kv_int(a[0], "n", 0, 2000)); }
KF_FN(fz_harmonic) { U_; const int64_t m = kv_int(a[0], "n", 0, 1LL << 52); if (m > 20000) return kv_d(log((double)m) + 0.57721566490153286061 + 0.5 / (double)m - 1.0 / 12 / (double)m / (double)m); KcV *s = kv_i(0); const KcMark k = kc_mark(); const size_t t = kc.ar.total; for (int64_t i = 1; i <= m; i++) { s = kv_add(s, kv_ii(1, i)); s = kv_keep(k, t, s); } return s; }
/* corpos finitos e modular */
KF_FN(fz_pmul) { U_; const Kb *p = kz_modulus(a[2]); return kzp_to(kzp_mul(kzp_from(a[0], p), kzp_from(a[1], p), p)); }
KF_FN(fz_pdiv) { U_; const Kb *p = kz_modulus(a[2]); KzP q, r; kzp_div(kzp_from(a[0], p), kzp_from(a[1], p), p, &q, &r); static const char *const nm[] = {"quotient", "remainder"}; return KV_REC(nm, kzp_to(q), kzp_to(r)); }
KF_FN(fz_pgcd) { U_; const Kb *p = kz_modulus(a[2]); return kzp_to(kzp_gcd(kzp_from(a[0], p), kzp_from(a[1], p), p)); }
KF_FN(fz_gfmul) { U_; const Kb *p = kz_modulus(a[3]); KzP r; kzp_div(kzp_mul(kzp_from(a[0], p), kzp_from(a[1], p), p), kzp_from(a[2], p), p, NULL, &r); return kzp_to(r); }
KF_FN(fz_gfinv) { U_; const Kb *p = kz_modulus(a[2]); return kzp_to(kzp_inv(kzp_from(a[0], p), kzp_from(a[1], p), p)); }
KF_FN(fz_gfpow) { U_; const Kb *p = kz_modulus(a[3]); KzP m = kzp_from(a[2], p), b = kzp_from(a[0], p); Kb *e = kv_big(a[1], "the exponent"); if (e->neg) { b = kzp_inv(b, m, p); e = kb_neg(e); } return kzp_to(kzp_powmod(b, e, m, p)); }
KF_FN(fz_gfirred) { U_; const Kb *p = kz_modulus(a[1]); if (!kz_prime(p)) kc_fail("p must be prime. Next: check p"); return kv_bool(kzp_irred(kzp_from(a[0], p), p)); }
static Kb *kf_clmod(Kb *r, const Kb *m) { const long d = kb_bits(m); r = kb_copy(r); while (kb_bits(r) >= d) { const Kb *s = kb_shl(m, kb_bits(r) - d); for (int i = 0; i < s->n; i++) r->d[i] ^= s->d[i]; kb_trim(r); kc_tick(); } return r; }
KF_FN(fz_gf2mul) { U_; const Kb *x = kz_pos(kv_add(a[0], kv_i(1)), "a + 1"), *m = kz_pos(a[2], "the polynomial"); x = kb_abs(kv_big(a[0], "a")); const Kb *y = kb_abs(kv_big(a[1], "b")); Kb *r = kb_new(x->n + y->n + 1); memset(r->d, 0, (size_t)r->n * 4); for (long i = 0; i < kb_bits(y); i++) if (kb_bit(y, i)) { const Kb *s = kb_shl(x, i); for (int j = 0; j < s->n; j++) r->d[j] ^= s->d[j]; kc_tick(); } return kv_b(kf_clmod(kb_trim(r), m)); }
KF_FN(fz_detmod) { U_; Kb *d; kl_modelim(a[0], NULL, kz_modulus(a[1]), &d); return kv_b(d); }
KF_FN(fz_invmod) { U_; return kl_modelim(a[0], NULL, kz_modulus(a[1]), NULL); }
KF_FN(fz_solvemod) { U_; return kl_modelim(a[0], a[1], kz_modulus(a[2]), NULL); }
/* algebra linear */
KF_FN(fz_det) { U_; return kl_det(a[0]); }
KF_FN(fz_inv) { U_; return kl_inv(a[0]); }
KF_FN(fz_transpose) { U_; if (a[0]->t == KT_SPARSE) { int k; KsT *t = ks_trip(a[0]->sp, &k, 0); for (int i = 0; i < k; i++) { const int r = t[i].r; t[i].r = t[i].c; t[i].c = r; } return ks_make(a[0]->sp->cols, a[0]->sp->rows, t, k); } return kl_t(a[0]); }
KF_FN(fz_rank) { U_; int m, k; kl_dim(a[0], &m, &k); if (!kl_all(a[0], kv_exact)) { double *u, *s, *v; const int t = kl_svd(a[0], &m, &k, &u, &s, &v); int r = 0; for (int i = 0; i < t; i++) r += s[i] > s[0] * 2.3e-16 * (m > k ? m : k); return kv_i(r); } return kv_i(kl_elim(kl_copy(a[0]), m, k, k, 0, NULL, NULL)); }
KF_FN(fz_rref) { U_; int m, k; kl_dim(a[0], &m, &k); KcV *r = kl_copy(a[0]); kl_elim(r, m, k, k, 1, NULL, NULL); return r; }
KF_FN(fz_nullspace) { U_; return kl_nullspace(a[0]); }
KF_FN(fz_trace) { U_; const int k = kl_sq(a[0]); KcV *s = kv_i(0); for (int i = 0; i < k; i++) s = kv_add(s, KM(a[0], i, i)); return s; }
KF_FN(fz_eye) { U_; return kl_eye((int)kv_int(a[0], "the size", 1, 1000)); }
KF_FN(fz_zeros) { const int m = (int)kv_int(a[0], "the size", 1, 100000); return n > 1 ? kl_new(m, (int)kv_int(a[1], "the size", 1, 2000000 / m)) : kv_mul(kv_i(0), ({ KcV *r = kv_list(m); for (int i = 0; i < m; i++) r->l.v[i] = kv_i(0); r; })); }
KF_FN(fz_diag) { U_; if (a[0]->t != KT_LIST) kc_fail("diag needs a list. Next: diag([1, 2, 3])"); if (kl_ismat(a[0])) { const int k = kl_sq(a[0]); KcV *r = kv_list(k); for (int i = 0; i < k; i++) r->l.v[i] = KM(a[0], i, i); return r; } if (a[0]->l.n > 1000) kc_fail("the matrix would be too large. Next: use a sparse matrix"); KcV *r = kl_new(a[0]->l.n, a[0]->l.n); for (int i = 0; i < a[0]->l.n; i++) KM(r, i, i) = a[0]->l.v[i]; return r; }
KF_FN(fz_dot) { U_; return kl_dot(a[0], a[1]); }
KF_FN(fz_cross) { U_; if (a[0]->t != KT_LIST || a[1]->t != KT_LIST || a[0]->l.n != 3 || a[1]->l.n != 3) kc_fail("cross needs two vectors of 3 values. Next: check them"); KcV **x = a[0]->l.v, **y = a[1]->l.v, *r = kv_list(3); for (int i = 0; i < 3; i++) { const int j = (i + 1) % 3, k = (i + 2) % 3; r->l.v[i] = kv_sub(kv_mul(x[j], y[k]), kv_mul(x[k], y[j])); } return r; }
KF_FN(fz_hadamard) { U_; if (a[0]->t != KT_LIST || a[1]->t != KT_LIST || a[0]->l.n != a[1]->l.n) kc_fail("hadamard needs two lists of the same size. Next: check them"); KcV *r = kv_list(a[0]->l.n); for (int i = 0; i < r->l.n; i++) r->l.v[i] = a[0]->l.v[i]->t == KT_LIST ? fz_hadamard((KcV *[]){a[0]->l.v[i], a[1]->l.v[i]}, 2) : kv_mul(a[0]->l.v[i], a[1]->l.v[i]); return r; }
KF_FN(fz_kron) { U_; int m, k, p, q; kl_dim(a[0], &m, &k); kl_dim(a[1], &p, &q); if ((double)m * p * k * q > 1e6) kc_fail("the product is too large. Next: use smaller matrices"); KcV *r = kl_new(m * p, k * q); for (int i = 0; i < m * p; i++) for (int j = 0; j < k * q; j++) KM(r, i, j) = kv_mul(KM(a[0], i / p, j / q), KM(a[1], i % p, j % q)); return r; }
KF_FN(fz_norm) {      /* vetor: 2 (padrao), p ou inf; matriz: Frobenius, ou 2 = maior valor singular */
    if (a[0]->t == KT_CPX || kv_real(a[0])) return kf_fn1("abs", a[0]); if (a[0]->t != KT_LIST) kc_fail("norm needs a vector or a matrix. Next: check the argument");
    if (kl_ismat(a[0])) { if (n > 1) { if (kv_x(a[1]) != 2) kc_fail("for a matrix use norm(A) (Frobenius) or norm(A, 2). Next: fix the second argument"); int m, k; double *u, *s, *v; kl_svd(a[0], &m, &k, &u, &s, &v); return kv_d(s[0]); } KcV *t = kv_i(0); for (int i = 0; i < a[0]->l.n; i++) { KcV *r = fz_norm(&a[0]->l.v[i], 1); t = kv_add(t, kv_mul(r, r)); } if (kl_all(a[0], kv_exact)) { t = kv_i(0); for (int i = 0; i < a[0]->l.n; i++) t = kv_add(t, kl_dot(a[0]->l.v[i], a[0]->l.v[i])); } return kv_sqrt(t); }
    KcV *s = kv_i(0), *p = n > 1 ? a[1] : kv_i(2); if (n > 1 && p->t == KT_STR) { for (int i = 0; i < a[0]->l.n; i++) { KcV *x = kf_fn1("abs", a[0]->l.v[i]); if (kv_cmp(x, s) > 0) s = x; } return s; }
    for (int i = 0; i < a[0]->l.n; i++) s = kv_add(s, kv_pow(kf_fn1("abs", a[0]->l.v[i]), p)); return kv_isint(p, 1) ? s : kv_isint(p, 2) ? kv_sqrt(s) : kv_pow(s, kv_div(kv_i(1), p));
}
KF_FN(fz_lu) { U_; return kl_lu(a[0]); }
KF_FN(fz_qr) { U_; int m, k; double *r = kl_get(a[0], &m, &k), *q = kc_dbl((size_t)m * (size_t)m); kd_qr(r, m, k, q); static const char *const nm[] = {"Q", "R"}; return KV_REC(nm, kl_put(q, m, m), kl_put(r, m, k)); }
KF_FN(fz_svd) { U_; int m, k; double *u, *s, *v; const int t = kl_svd(a[0], &m, &k, &u, &s, &v); static const char *const nm[] = {"U", "S", "V"}; return KV_REC(nm, kl_put(u, m, t), kv_fromv(s, t), kl_put(v, k, t)); }
KF_FN(fz_eig) { U_; return kl_eig(a[0], 1); }
KF_FN(fz_eigvals) { U_; return kl_eig(a[0], 0); }
KF_FN(fz_cholesky) { U_; return kl_cholesky(a[0]); }
KF_FN(fz_charpoly) { U_; return kv_sym(kp_node(kl_charpoly(a[0]), "x")); }
KF_FN(fz_lstsq) { U_; return kl_lstsq(a[0], a[1]); }
KF_FN(fz_pinv) { U_; return kl_pinv(a[0]); }
KF_FN(fz_cond) { U_; int m, k; double *u, *s, *v; const int t = kl_svd(a[0], &m, &k, &u, &s, &v); if (s[t - 1] <= 0) kc_fail("the matrix is singular: its condition number is infinite. Next: check the rows"); return kv_d(s[0] / s[t - 1]); }
KF_FN(fz_expm) { U_; return kl_expm(a[0]); }
KF_FN(fz_sparse) {      /* sparse(A) ou sparse(m, n, [[i, j, v], ...]) */
    if (n == 1) return ks_from(a[0]); if (n != 3) kc_fail("sparse takes a matrix, or (rows, cols, [[i, j, value], ...]). Next: check the arguments");
    const int m = (int)kv_int(a[0], "the number of rows", 1, 5000000), k = (int)kv_int(a[1], "the number of columns", 1, 5000000), c = a[2]->t == KT_LIST ? a[2]->l.n : 0; KsT *t = (KsT *)kc_alloc((size_t)(c + 1) * sizeof *t); for (int i = 0; i < c; i++) { const KcV *e = a[2]->l.v[i]; if (e->t != KT_LIST || e->l.n != 3) kc_fail("entry %d must be [row, column, value]. Next: fix it", i); t[i].r = (int)kv_int(e->l.v[0], "a row index (from 0)", 0, m - 1); t[i].c = (int)kv_int(e->l.v[1], "a column index (from 0)", 0, k - 1); t[i].v = kv_x(e->l.v[2]); } return ks_make(m, k, t, c);
}
KF_FN(fz_spband) { U_; const int m = (int)kv_int(a[0], "the size", 1, 2000000); if (a[1]->t != KT_LIST || a[2]->t != KT_LIST || a[1]->l.n != a[2]->l.n) kc_fail("spband takes the size, the offsets and the values. Next: spband(1000, [-1, 0, 1], [-1, 2, -1])"); const int b = a[1]->l.n; if ((double)m * b > 5e6) kc_fail("the matrix is too large. Next: use a smaller size"); KsT *t = (KsT *)kc_alloc((size_t)m * (size_t)b * sizeof *t + 16); int k = 0; for (int d = 0; d < b; d++) { const int64_t o = kv_int(a[1]->l.v[d], "an offset", -m, m); const double v = kv_x(a[2]->l.v[d]); for (int i = 0; i < m; i++) if (i + o >= 0 && i + o < m) t[k++] = (KsT){i, (int)(i + o), v}; } return ks_make(m, m, t, k); }
KF_FN(fz_spsolve) { U_; return ks_solve(a[0]->t == KT_SPARSE ? a[0]->sp : ks_from(a[0])->sp, a[1]); }
KF_FN(fz_todense) { U_; if (a[0]->t != KT_SPARSE) return a[0]; return ks_dense(a[0]->sp); }
/* listas */
KF_FN(fz_range) { KcV *lo = n > 1 ? a[0] : kv_i(0), *hi = n > 1 ? a[1] : a[0], *st = n > 2 ? a[2] : kv_i(1); if (kv_is0(st)) kc_fail("the step cannot be 0. Next: pass another step"); const double k = floor(kv_x(kv_div(kv_sub(hi, lo), st)) + 1e-9) + 1; if (k > 1000000) kc_fail("the list would have %.0f values, too many. Next: use a larger step", k); KcV *r = kv_list(k > 0 ? (int)k : 0); for (int i = 0; i < r->l.n; i++) r->l.v[i] = kv_add(lo, kv_mul(kv_i(i), st)); return r; }
KF_FN(fz_linspace) { U_; const int k = (int)kv_int(a[2], "the number of points", 2, 1000000); KcV *r = kv_list(k), *d = kv_div(kv_sub(a[1], a[0]), kv_i(k - 1)); for (int i = 0; i < k; i++) r->l.v[i] = kv_add(a[0], kv_mul(kv_i(i), d)); return r; }
static int kf_len(const KcV *a) { if (a->t != KT_LIST) kc_fail("a list is needed, not %s. Next: write it in brackets", kv_tn[a->t]); return a->l.n; }
KF_FN(fz_len) { U_; return a[0]->t == KT_STR ? kv_i((int64_t)strlen(a[0]->s)) : kv_i(kf_len(a[0])); }
KF_FN(fz_sort) { U_; kf_len(a[0]); return kt_sorted(a[0]); }
KF_FN(fz_reverse) { U_; const int k = kf_len(a[0]); KcV *r = kv_list(k); for (int i = 0; i < k; i++) r->l.v[i] = a[0]->l.v[k - 1 - i]; return r; }
KF_FN(fz_concat) { int t = 0; for (int i = 0; i < n; i++) t += a[i]->t == KT_LIST ? a[i]->l.n : 1; KcV *r = kv_list(t); t = 0; for (int i = 0; i < n; i++) if (a[i]->t == KT_LIST) for (int j = 0; j < a[i]->l.n; j++) r->l.v[t++] = a[i]->l.v[j]; else r->l.v[t++] = a[i]; return r; }
KF_FN(fz_cumsum) { U_; const int k = kf_len(a[0]); KcV *r = kv_list(k), *s = kv_i(0); for (int i = 0; i < k; i++) r->l.v[i] = s = kv_add(s, a[0]->l.v[i]); return r; }
KF_FN(fz_diffs) { U_; const int k = kf_len(a[0]); KcV *r = kv_list(k > 1 ? k - 1 : 0); for (int i = 0; i + 1 < k; i++) r->l.v[i] = kv_sub(a[0]->l.v[i + 1], a[0]->l.v[i]); return r; }
KF_FN(fz_suml) { U_; kf_len(a[0]); return kv_sumv(a[0]); }
KF_FN(fz_prodl) { U_; const int k = kf_len(a[0]); KcV *s = kv_i(1); for (int i = 0; i < k; i++) s = kv_mul(s, a[0]->l.v[i]); return s; }
/* estatistica */
static KcV *kf_data(KcV **a, int n, int min, const char *f) { if (n > 1 || a[0]->t != KT_LIST) { KcV *l = kv_list(n); memcpy(l->l.v, a, (size_t)n * sizeof *a); return kt_need(l, min, f); } return kt_need(a[0], min, f); }
KF_FN(fz_mean) { return kt_mean(kf_data(a, n, 1, "mean")); }
KF_FN(fz_median) { return kt_quant(kf_data(a, n, 1, "median"), kv_ii(1, 2)); }
KF_FN(fz_mode) { return kt_mode(kf_data(a, n, 1, "mode")); }
KF_FN(fz_var) { KcV *d = kf_data(a, n, 2, "var"); return kt_cov(d, d, 1); }
KF_FN(fz_pvar) { KcV *d = kf_data(a, n, 1, "pvar"); return kt_cov(d, d, 0); }
KF_FN(fz_stdev) { return fz_hypot((KcV *[]){kf_fn1("sqrt", fz_var(a, n))}, 1); }
KF_FN(fz_pstdev) { return kf_fn1("sqrt", fz_pvar(a, n)); }
KF_FN(fz_quantile) { U_; return kt_quant(kt_need(a[0], 1, "quantile"), a[1]); }
KF_FN(fz_percentile) { U_; return kt_quant(kt_need(a[0], 1, "percentile"), kv_div(a[1], kv_i(100))); }
KF_FN(fz_cov) { U_; return kt_cov(kt_need(a[0], 2, "cov"), kt_need(a[1], 2, "cov"), 1); }
KF_FN(fz_corr) { U_; kt_need(a[0], 2, "corr"); kt_need(a[1], 2, "corr"); KcV *v = kv_mul(kt_cov(a[0], a[0], 0), kt_cov(a[1], a[1], 0)); if (kv_is0(v)) kc_fail("one of the lists is constant, so the correlation is not defined. Next: check the data"); return kv_div(kt_cov(a[0], a[1], 0), kv_sqrt(v)); }
KF_FN(fz_geomean) { KcV *d = kf_data(a, n, 1, "geomean"); double s = 0; for (int i = 0; i < d->l.n; i++) { const double x = kv_x(d->l.v[i]); if (!(x > 0)) kc_fail("geomean needs positive values. Next: check the data"); s += log(x); } return kv_d(exp(s / d->l.n)); }
KF_FN(fz_harmean) { KcV *d = kf_data(a, n, 1, "harmean"), *s = kv_i(0); for (int i = 0; i < d->l.n; i++) s = kv_add(s, kv_div(kv_i(1), d->l.v[i])); return kv_div(kv_i(d->l.n), s); }
static double kf_moment(const KcV *d, int k) { const double m = kv_x(kt_mean(d)); double s = 0; for (int i = 0; i < d->l.n; i++) s += pow(kv_x(d->l.v[i]) - m, k); return s / d->l.n; }
KF_FN(fz_skew) { KcV *d = kf_data(a, n, 2, "skew"); return kv_d(kf_moment(d, 3) / pow(kf_moment(d, 2), 1.5)); }
KF_FN(fz_kurtosis) { KcV *d = kf_data(a, n, 2, "kurtosis"); return kv_d(kf_moment(d, 4) / pow(kf_moment(d, 2), 2) - 3); }
KF_FN(fz_describe) { KcV *d = kf_data(a, n, 1, "describe"), *s = kt_sorted(d); static const char *const nm[] = {"n", "mean", "stdev", "min", "q1", "median", "q3", "max", "sum"}; const int k = d->l.n; return KV_REC(nm, kv_i(k), kt_mean(d), k > 1 ? fz_stdev(&d, 1) : kv_i(0), s->l.v[0], kt_quant(d, kv_ii(1, 4)), kt_quant(d, kv_ii(1, 2)), kt_quant(d, kv_ii(3, 4)), s->l.v[k - 1], kv_sumv(d)); }
KF_FN(fz_linreg) { U_; return kt_linreg(a[0], a[1]); }
KF_FN(fz_polyfit) { U_; return kt_polyfit(a[0], a[1], (int)kv_int(a[2], "the degree", 0, 50)); }
KF_FN(fz_ttest) { U_; return kt_ttest(kt_need(a[0], 2, "ttest"), a[1]->t == KT_LIST ? kt_need(a[1], 2, "ttest") : a[1]); }
KF_FN(fz_chi2test) { U_; return kt_chi2(a[0], a[1]); }
static KcV *kf_dist(KcV **a, int n, char k, char w, double d1, double d2) { const double p = n > 1 ? kv_x(a[1]) : d1, q = n > 2 ? kv_x(a[2]) : d2, x = kv_x(a[0]); if ((k != 'n' && k != 'u' && !(p > 0)) || (kc_in("|n|f|g|b|", (char[]){k, 0}) && !(q > 0)) || (k == 'u' && !(q > p))) kc_fail("the parameters of the distribution must be positive (and a < b for uniform). Next: check them"); return kv_d(w == 'p' ? ks_pdf(k, x, p, q) : w == 'c' ? ks_cdf(k, x, p, q) : ks_inv(k, x, p, q)); }
#define KF_DIST(nm, k, d1, d2) KF_FN(fz_##nm##pdf) { return kf_dist(a, n, k, 'p', d1, d2); } KF_FN(fz_##nm##cdf) { return kf_dist(a, n, k, 'c', d1, d2); } KF_FN(fz_##nm##inv) { return kf_dist(a, n, k, 'i', d1, d2); }
KF_DIST(norm, 'n', 0, 1) KF_DIST(t, 't', 1, 1) KF_DIST(chi2, 'c', 1, 1) KF_DIST(f, 'f', 1, 1) KF_DIST(exp, 'e', 1, 1) KF_DIST(gamma, 'g', 1, 1) KF_DIST(beta, 'b', 1, 1) KF_DIST(unif, 'u', 0, 1)
KF_FN(fz_binompmf) { U_; if (kv_cmp(a[2], kv_i(0)) < 0 || kv_cmp(a[2], kv_i(1)) > 0) kc_fail("p must be from 0 to 1. Next: check it"); return kt_binompmf(kv_int(a[1], "n", 0, 1LL << 50), kv_int(a[0], "k", INT64_MIN + 1, INT64_MAX - 1), a[2]); }
KF_FN(fz_binomcdf) { U_; if (kv_cmp(a[2], kv_i(0)) < 0 || kv_cmp(a[2], kv_i(1)) > 0) kc_fail("p must be from 0 to 1. Next: check it"); const int64_t k = kv_int(a[0], "k", INT64_MIN + 1, INT64_MAX - 1), N = kv_int(a[1], "n", 0, 1LL << 50); if (k < 0) return kv_i(0); if (k >= N) return kv_i(1); if (kv_exact(a[2]) && N <= 200) { KcV *s = kv_i(0); for (int64_t i = 0; i <= k; i++) s = kv_add(s, kt_binompmf(N, i, a[2])); return s; } return kv_d(ks_betai((double)(N - k), (double)k + 1, 1 - kv_x(a[2]))); }
KF_FN(fz_poissonpmf) { U_; const double k = (double)kv_int(a[0], "k", INT64_MIN + 1, INT64_MAX - 1), l = kv_x(a[1]); if (!(l > 0)) kc_fail("the rate must be positive. Next: check it"); return kv_d(k < 0 ? 0 : exp(k * log(l) - l - ks_lgam(k + 1))); }
KF_FN(fz_poissoncdf) { U_; const double k = (double)kv_int(a[0], "k", INT64_MIN + 1, INT64_MAX - 1), l = kv_x(a[1]); if (!(l > 0)) kc_fail("the rate must be positive. Next: check it"); return kv_d(k < 0 ? 0 : ks_gammap(k + 1, l, 1)); }
KF_FN(fz_geompmf) { U_; const int64_t k = kv_int(a[0], "k", 1, 1000000); return kv_mul(kv_pow(kv_sub(kv_i(1), a[1]), kv_i(k - 1)), a[1]); }
KF_FN(fz_hypergeom) { U_; const int64_t k = kv_int(a[0], "k", 0, 100000), N = kv_int(a[1], "N", 0, 100000), K = kv_int(a[2], "K", 0, N), m = kv_int(a[3], "n", 0, N); return kv_q(kb_mul(kz_binom(kb_i64(K), k), kz_binom(kb_i64(N - K), m - k)), kz_binom(kb_i64(N), m)); }
KF_FN(fz_rand) { U_; if (n) kc_fail("rand takes no arguments. Next: use randint(a, b) or seed(n)"); return kv_d(kc_rand01()); }
KF_FN(fz_randn) { return kv_d((n > 0 ? kv_x(a[0]) : 0) + (n > 1 ? kv_x(a[1]) : 1) * kc_randn()); }
KF_FN(fz_randint) { U_; const int64_t lo = kv_int(a[0], "a", -(1LL << 52), 1LL << 52), hi = kv_int(a[1], "b", lo, 1LL << 52); return kv_i(lo + (int64_t)(kc_rand01() * (double)(hi - lo + 1))); }
KF_FN(fz_seed) { U_; kc_seed((uint64_t)kv_int(a[0], "the seed", 0, INT64_MAX - 1)); return a[0]; }
/* sinais e interpolacao */
static KcC *kf_cvec(const KcV *a, int *n) { *n = kf_len(a); if (!*n) kc_fail("the list is empty. Next: pass at least one value"); KcC *z = (KcC *)kc_alloc((size_t)(*n + 1) * sizeof *z); for (int i = 0; i < *n; i++) { double r, m; kv_cx(a->l.v[i], &r, &m); z[i] = kc_cx(r, m); } return z; }
static KcV *kf_cput(const KcC *z, int n) { double mx = 0; for (int i = 0; i < n; i++) mx = fmax(mx, cabs(z[i])); KcV *r = kv_list(n); for (int i = 0; i < n; i++) { const double x = creal(z[i]), y = cimag(z[i]), e = mx * 2e-16; r->l.v[i] = kv_c(fabs(x) < e ? 0 : x, fabs(y) < e ? 0 : y); } return r; }
KF_FN(fz_fft) { U_; int k; KcC *z = kf_cvec(a[0], &k); kt_fft(z, k, 0); return kf_cput(z, k); }
KF_FN(fz_ifft) { U_; int k; KcC *z = kf_cvec(a[0], &k); kt_fft(z, k, 1); return kf_cput(z, k); }
KF_FN(fz_convolve) { U_; const int p = kf_len(a[0]), q = kf_len(a[1]); if (!p || !q) kc_fail("the list is empty. Next: pass at least one value"); if ((double)p * q < 4e6 && kl_all(a[0], kv_exact) && kl_all(a[1], kv_exact)) { KcV *r = kv_list(p + q - 1); for (int i = 0; i < p + q - 1; i++) { KcV *s = kv_i(0); for (int j = i >= q ? i - q + 1 : 0; j <= i && j < p; j++) s = kv_add(s, kv_mul(a[0]->l.v[j], a[1]->l.v[i - j])); r->l.v[i] = s; } return r; } int m = 1, k; while (m < p + q - 1) m *= 2; KcC *x = (KcC *)kc_zero((size_t)m * sizeof *x), *y = (KcC *)kc_zero((size_t)m * sizeof *y); memcpy(x, kf_cvec(a[0], &k), (size_t)p * sizeof *x); memcpy(y, kf_cvec(a[1], &k), (size_t)q * sizeof *y); kt_fft(x, m, 0); kt_fft(y, m, 0); for (int i = 0; i < m; i++) x[i] *= y[i]; kt_fft(x, m, 1); return kf_cput(x, p + q - 1); }
static void kf_xy(KcV **a, int n, int min, KcV **xs, KcV **ys) { (void)n; const int k = kf_len(a[0]); if (kf_len(a[1]) != k || k < min) kc_fail("x and y need the same size and at least %d points. Next: check the lists", min); KcV *ix = kv_list(k); for (int i = 0; i < k; i++) { KcV *p = kv_list(2); p->l.v[0] = a[0]->l.v[i]; p->l.v[1] = a[1]->l.v[i]; int j = i; for (; j && kv_cmp(ix->l.v[j - 1]->l.v[0], p->l.v[0]) > 0; j--) ix->l.v[j] = ix->l.v[j - 1]; ix->l.v[j] = p; } *xs = kv_list(k); *ys = kv_list(k); for (int i = 0; i < k; i++) { (*xs)->l.v[i] = ix->l.v[i]->l.v[0]; (*ys)->l.v[i] = ix->l.v[i]->l.v[1]; if (i && kv_cmp((*xs)->l.v[i], (*xs)->l.v[i - 1]) == 0) kc_fail("two points have the same x. Next: remove the repeated one"); } }
KF_FN(fz_interp) { U_; KcV *x, *y, *t = a[2]; kf_xy(a, n, 2, &x, &y); const int k = x->l.n; if (kv_cmp(t, x->l.v[0]) < 0 || kv_cmp(t, x->l.v[k - 1]) > 0) kc_fail("the point is outside the data (extrapolation). Next: use a point inside, or polyfit/linreg to extrapolate knowingly"); int i = 0; while (i < k - 2 && kv_cmp(t, x->l.v[i + 1]) > 0) i++; return kv_add(y->l.v[i], kv_div(kv_mul(kv_sub(t, x->l.v[i]), kv_sub(y->l.v[i + 1], y->l.v[i])), kv_sub(x->l.v[i + 1], x->l.v[i]))); }
KF_FN(fz_spline) { U_; KcV *x, *y; kf_xy(a, n, 3, &x, &y); int k; const double *X = kv_vec(x, &k), *Y = kv_vec(y, &k), t = kv_x(a[2]); if (t < X[0] || t > X[k - 1]) kc_fail("the point is outside the data (extrapolation). Next: use a point inside"); return kv_d(ki_spline(X, Y, k, t)); }
KF_FN(fz_interpoly) {      /* polinomio interpolador (Newton); com t, o valor nele */
    KcV *x, *y; kf_xy(a, n, 1, &x, &y); const int k = x->l.n; if (!kl_all(x, kv_exact) || !kl_all(y, kv_exact)) kc_fail("interpoly needs exact values (integers, decimals, fractions). Next: use spline for computed data"); if (k > 200) kc_fail("too many points for one polynomial. Next: use spline"); KcV **d = y->l.v; for (int j = 1; j < k; j++) for (int i = k - 1; i >= j; i--) d[i] = kv_div(kv_sub(d[i], d[i - 1]), kv_sub(x->l.v[i], x->l.v[i - j]));
    KcP p = kp_new(0); for (int i = k - 1; i >= 0; i--) { KcP f = kp_new(2); f.c[0] = kv_neg(x->l.v[i]); f.c[1] = kv_i(1); p = kp_addp(kp_mulp(p, f), kp_c(d[i]), 1); } return n > 2 ? kp_eval(p, a[2]) : ky_num(kp_node(p, "x"));
}
KF_FN(fz_roots) { U_; const int k = kf_len(a[0]); if (k < 2) kc_fail("roots takes the coefficients, highest degree first: x^2 - 1 is [1, 0, -1]. Next: pass at least two"); for (int i = 0; i < k; i++) if (!kv_num(a[0]->l.v[i])) kc_fail("coefficient %d of roots is not a number. Next: pass one list of numbers", i + 1); if (kl_all(a[0], kv_exact)) { KcP p = kp_new(k); for (int i = 0; i < k; i++) p.c[i] = a[0]->l.v[k - 1 - i]; p = kp_trim(p); if (p.n < 2) kc_fail("a constant has no roots. Next: check the coefficients"); return kr_poly(p, NULL); } double c[256], re[256], im[256]; if (k > 256) kc_fail("the degree is too high. Next: use 255 or less"); for (int i = 0; i < k; i++) c[i] = kv_x(a[0]->l.v[k - 1 - i]); if (!kp_roots(c, k - 1, re, im)) kc_fail("the root finder needs a nonzero first coefficient. Next: remove leading zeros"); KcV *r = kv_list(k - 1); for (int i = 0; i < k - 1; i++) r->l.v[i] = kv_c(re[i], im[i]); return r; }
KF_FN(fz_polyval) { U_; const int k = kf_len(a[0]); KcV *r = kv_i(0); for (int i = 0; i < k; i++) r = kv_add(kv_mul(r, a[1]), a[0]->l.v[i]); return r; }
KF_FN(fz_trapz) { const KcV *y = a[n - 1]; const int k = kf_len(y); if (n > 1 && kf_len(a[0]) != k) kc_fail("x and y have different sizes. Next: check the lists"); KcV *s = kv_i(0); for (int i = 0; i + 1 < k; i++) s = kv_add(s, kv_mul(kv_add(y->l.v[i], y->l.v[i + 1]), n > 1 ? kv_sub(a[0]->l.v[i + 1], a[0]->l.v[i]) : kv_i(1))); return kv_div(s, kv_i(2)); }
KF_FN(fz_linprog) { return ko_linprog(a[0], a[1], a[2], n > 4 ? a[3] : NULL, n > 4 ? a[4] : NULL, 0); }
KF_FN(fz_linprogmax) { return ko_linprog(a[0], a[1], a[2], n > 4 ? a[3] : NULL, n > 4 ? a[4] : NULL, 1); }
/* unidades e datas */
static KcV *kf_unit(const char *s) { KcL L = {kc_str(s), NULL, 0, 0}; L.beg = L.p; KcN *u = kp_expr(&L); kp_ws(&L); if (*L.p) kc_fail("the unit \"%s\" was not understood. Next: write it like km/h or kg*m/s^2", s); return kc_eval(u, NULL); }
static KcV *kf_num(KcV *x, const char *u) { const int t = ku_temp(u); if (t && t != 'K' && x->t == KT_QTY) { static const signed char k[8] = {0, 0, 0, 0, 1}; if (!memcmp(x->u.u, k, 8)) return ku_tempconv(x->u.v, 'K', t); } return ku_show(x, kf_unit(u), u)->u.dv; }
KF_FN(fz_convert) { U_; if (a[1]->t != KT_STR || a[2]->t != KT_STR) kc_fail("the units go in quotes. Next: convert(5, \"km\", \"mile\")"); const int p = ku_temp(a[1]->s), q = ku_temp(a[2]->s); if (p && q) { KcV *r = ku_tempconv(a[0], p, q), *o = kv_new(KT_QTY); o->u.u[KU_K] = 1; o->u.v = ku_tempconv(r, q, 'K'); o->u.dv = r; o->u.disp = a[2]->s; return o; } return ku_show(kv_mul(a[0], kf_unit(a[1]->s)), kf_unit(a[2]->s), a[2]->s); }
KF_FN(fz_num) { if (n == 1) { if (a[0]->t != KT_QTY) return a[0]; return a[0]->u.disp ? a[0]->u.dv : a[0]->u.v; } if (a[1]->t != KT_STR) kc_fail("the unit goes in quotes. Next: num(x, \"km\")"); return kf_num(a[0], a[1]->s); }
KF_FN(fz_constant) { U_; KcS s = {0}; for (size_t i = 0; i < sizeof ku_const / sizeof *ku_const; i++) { if (a[0]->t == KT_STR && !strcmp(a[0]->s, ku_const[i].n)) { KcV *r = kv_new(KT_QTY); memcpy(r->u.u, ku_const[i].u, 8); r->u.v = kv_dec(ku_const[i].v); return r; } ks_fmt(&s, "%s%s", i ? ", " : "", ku_const[i].n); } kc_fail("unknown physical constant. Next: use one of these in quotes: %s", s.p); }
KF_FN(fz_date) { if (n == 3) { const int64_t y = kv_int(a[0], "the year", 1, 9999), m = kv_int(a[1], "the month", 1, 12); return kd_new(kd_days(y, (int)m, (int)kv_int(a[2], "the day", 1, kd_mdays(y, (int)m))) * 86400, 0); } if (n != 1) kc_fail("date takes \"YYYY-MM-DD\" or (year, month, day). Next: fix the call"); return kd_get(a[0]); }
KF_FN(fz_today) { U_; const time_t t = time(NULL); struct tm m; localtime_r(&t, &m); return kd_new(kd_days(m.tm_year + 1900, m.tm_mon + 1, m.tm_mday) * 86400, 0); }
KF_FN(fz_now) { U_; const time_t t = time(NULL); struct tm m; localtime_r(&t, &m); return kd_new(kd_days(m.tm_year + 1900, m.tm_mon + 1, m.tm_mday) * 86400 + m.tm_hour * 3600 + m.tm_min * 60 + (m.tm_sec > 59 ? 59 : m.tm_sec), 1); }
static int64_t kf_day(KcV *v) { return kd_fl(kd_get(v)->d.t, 86400); }
KF_FN(fz_days) { U_; return kv_i(kf_day(a[1]) - kf_day(a[0])); }
KF_FN(fz_adddays) { U_; KcV *d = kd_get(a[0]); return kd_new(d->d.t + kv_int(a[1], "the number of days", -4000000, 4000000) * 86400, d->d.hms); }
KF_FN(fz_addmonths) { U_; return kd_addmonths(kd_get(a[0]), kv_int(a[1], "the number of months", -120000, 120000)); }
KF_FN(fz_addyears) { U_; return kd_addmonths(kd_get(a[0]), 12 * kv_int(a[1], "the number of years", -10000, 10000)); }
KF_FN(fz_weekday) { U_; static const char *const w[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"}; return kv_s(w[kd_wd(kf_day(a[0]))]); }
KF_FN(fz_workdays) { U_; return kv_i(kd_workdays(kf_day(a[0]), kf_day(a[1]))); }
KF_FN(fz_addworkdays) { U_; int64_t z = kf_day(a[0]), k = kv_int(a[1], "the number of days", -1000000, 1000000); const int s = k < 0 ? -1 : 1; k *= s; while (k) { z += s; if (kd_wd(z) < 5) k--; } return kd_new(z * 86400, 0); }
KF_FN(fz_week) { U_; int y, w; kd_iso(kf_day(a[0]), &y, &w); char b[24]; snprintf(b, sizeof b, "%04d-W%02d", y, w); return kv_s(b); }
KF_FN(fz_yearday) { U_; int64_t y; int m, d; const int64_t z = kf_day(a[0]); kd_civil(z, &y, &m, &d); return kv_i(z - kd_days(y, 1, 1) + 1); }
KF_FN(fz_isleap) { U_; return kv_bool(kd_leap(kv_int(a[0], "the year", -100000, 100000))); }
KF_FN(fz_age) { KcV *b = kd_get(a[0]), *t = n > 1 ? kd_get(a[1]) : fz_today(NULL, 0); int64_t y0, y1; int m0, d0, m1, d1; kd_civil(kd_fl(b->d.t, 86400), &y0, &m0, &d0); const int64_t z = kd_fl(t->d.t, 86400); kd_civil(z, &y1, &m1, &d1); if (z < kd_fl(b->d.t, 86400)) kc_fail("the second date is before the first. Next: swap them"); int64_t mo = (y1 - y0) * 12 + m1 - m0; KcV *b0 = kd_new(kd_fl(b->d.t, 86400) * 86400, 0); if (kd_addmonths(b0, mo)->d.t > z * 86400) mo--; static const char *const nm[] = {"years", "months", "days"}; return KV_REC(nm, kv_i(mo / 12), kv_i(mo % 12), kv_i(z - kd_addmonths(b0, mo)->d.t / 86400)); }
KF_FN(fz_unixtime) { U_; return kv_i(kd_get(a[0])->d.t); }
KF_FN(fz_fromunix) { U_; return kd_new(kv_int(a[0], "the timestamp", -62135596800LL, 253402300799LL), 1); }
/* financas: taxa por periodo em fracao (0.01 = 1%) */
KF_FN(fz_fv) { const KcV *pv = n > 3 ? a[3] : kv_i(0); KcV *g = kv_pow(kv_add(kv_i(1), a[0]), a[1]); return kv_neg(kv_add(kv_mul((KcV *)pv, g), kv_is0(a[0]) ? kv_mul(a[2], a[1]) : kv_mul(a[2], kv_div(kv_sub(g, kv_i(1)), a[0])))); }
KF_FN(fz_pv) { KcV *g = kv_pow(kv_add(kv_i(1), a[0]), a[1]), *f = n > 3 ? a[3] : kv_i(0); return kv_neg(kv_div(kv_add(f, kv_is0(a[0]) ? kv_mul(a[2], a[1]) : kv_mul(a[2], kv_div(kv_sub(g, kv_i(1)), a[0]))), g)); }
KF_FN(fz_pmt) { KcV *g = kv_pow(kv_add(kv_i(1), a[0]), a[1]), *f = n > 3 ? a[3] : kv_i(0); return kv_neg(kv_is0(a[0]) ? kv_div(kv_add(a[2], f), a[1]) : kv_div(kv_mul(kv_add(kv_mul(a[2], g), f), a[0]), kv_sub(g, kv_i(1)))); }
KF_FN(fz_npv) { U_; const int k = kf_len(a[1]); KcV *s = kv_i(0), *v = kv_div(kv_i(1), kv_add(kv_i(1), a[0])); for (int i = k - 1; i >= 0; i--) s = kv_add(kv_mul(s, v), a[1]->l.v[i]); return s; }
KF_FN(fz_irr) { U_; int k; const double *c = kv_vec(a[0], &k); double r0 = 0, f0 = 0; int has = 0; for (int i = -99; i <= 2000; i++) { const double r = i / 100.0; double s = 0; for (int j = k - 1; j >= 0; j--) s = s / (1 + r) + c[j]; if (s == 0) return kv_d(r); if (has && (s > 0) != (f0 > 0)) { double lo = r0, hi = r; for (int q = 0; q < 200; q++) { const double m = (lo + hi) / 2; double t = 0; for (int j = k - 1; j >= 0; j--) t = t / (1 + m) + c[j]; if ((t > 0) == (f0 > 0)) lo = m; else hi = m; } return kv_d((lo + hi) / 2); } r0 = r; f0 = s; has = 1; } kc_fail("no internal rate of return between -99%% and 2000%%. Next: the cash flows need at least one negative and one positive value"); }
KF_FN(fz_pctchange) { U_; return kv_mul(kv_i(100), kv_div(kv_sub(a[1], a[0]), a[0])); }

typedef struct { const char *n; int lo, hi; KcV *(*f)(KcV **, int); const char *g, *sig; } KcFn;
static const KcFn kc_tab[] = {
    {"floor", 1, 2, fz_floor, "basic", "floor(x[, places])"}, {"ceil", 1, 2, fz_ceil, "basic", "ceil(x[, places])"}, {"trunc", 1, 2, fz_trunc, "basic", "trunc(x[, places])"}, {"round", 1, 2, fz_round, "basic", "round(x[, places]) half away from zero"}, {"sign", 1, 1, fz_sign, "basic", "sign(x)"},
    {"log", 1, 2, fz_log, "basic", "log(x) natural; log(x, base)"}, {"root", 2, 2, fz_root, "basic", "root(x, n)"}, {"atan2", 2, 2, fz_atan2, "basic", "atan2(y, x)"}, {"hypot", 1, 99, fz_hypot, "basic", "hypot(a, b, ...)"}, {"min", 1, 9999, fz_min, "basic", "min(a, b, ...) or min(list)"}, {"max", 1, 9999, fz_max, "basic", "max(a, b, ...) or max(list)"}, {"mod", 2, 2, fz_mod, "basic", "mod(a, b)"}, {"divmod", 2, 2, fz_divmod, "basic", "divmod(a, b)"},
    {"frac", 1, 1, fz_frac, "basic", "frac(x) as n/d"}, {"rationalize", 1, 2, fz_rationalize, "basic", "rationalize(x[, max_denominator])"}, {"contfrac", 1, 2, fz_contfrac, "basic", "contfrac(x[, terms])"}, {"full", 1, 1, fz_full, "basic", "full(n) every digit of a long integer"}, {"base", 2, 2, fz_base, "basic", "base(n, b) digits in base b"}, {"frombase", 2, 2, fz_frombase, "basic", "frombase(\"ff\", 16)"}, {"numdigits", 1, 1, fz_numdigits, "basic", "numdigits(n)"}, {"digitsum", 1, 1, fz_digitsum, "basic", "digitsum(n)"},
    {"bitand", 2, 2, fz_bitand, "basic", "bitand(a, b)"}, {"bitor", 2, 2, fz_bitor, "basic", "bitor(a, b)"}, {"bitxor", 2, 2, fz_bitxor, "basic", "bitxor(a, b)"}, {"shl", 2, 2, fz_shl, "basic", "shl(n, k)"}, {"shr", 2, 2, fz_shr, "basic", "shr(n, k)"}, {"popcount", 1, 1, fz_popcount, "basic", "popcount(n)"},
    {"re", 1, 1, fz_re, "complex", "re(z)"}, {"im", 1, 1, fz_im, "complex", "im(z)"}, {"arg", 1, 1, fz_arg, "complex", "arg(z)"}, {"conj", 1, 1, fz_conj, "complex", "conj(z)"}, {"polar", 2, 2, fz_polar, "complex", "polar(r, angle)"},
    {"beta", 2, 2, fz_beta, "special", "beta(a, b)"}, {"gammainc", 2, 2, fz_gammap, "special", "gammainc(a, x) regularized"}, {"betainc", 3, 3, fz_betai, "special", "betainc(x, a, b) regularized"}, {"besselj", 2, 2, fz_besselj, "special", "besselj(n, x)"}, {"bessely", 2, 2, fz_bessely, "special", "bessely(n, x)"}, {"lambertw", 1, 1, fz_lambertw, "special", "lambertw(x)"},
    {"gcd", 1, 9999, fz_gcd, "number theory", "gcd(a, b, ...)"}, {"lcm", 1, 9999, fz_lcm, "number theory", "lcm(a, b, ...)"}, {"egcd", 2, 2, fz_egcd, "number theory", "egcd(a, b)"}, {"modinv", 2, 2, fz_modinv, "number theory", "modinv(a, m)"}, {"modpow", 3, 3, fz_modpow, "number theory", "modpow(a, e, m)"}, {"isprime", 1, 1, fz_isprime, "number theory", "isprime(n)"}, {"nextprime", 1, 1, fz_nextprime, "number theory", "nextprime(n)"}, {"prevprime", 1, 1, fz_prevprime, "number theory", "prevprime(n)"}, {"primepi", 1, 1, fz_primepi, "number theory", "primepi(n)"}, {"primes", 1, 2, fz_primes, "number theory", "primes(a, b)"}, {"nthprime", 1, 1, fz_nthprime, "number theory", "nthprime(n)"},
    {"divisors", 1, 1, fz_divisors, "number theory", "divisors(n)"}, {"numdivisors", 1, 1, fz_numdivisors, "number theory", "numdivisors(n)"}, {"sigma", 1, 2, fz_sigma, "number theory", "sigma(n[, k])"}, {"totient", 1, 1, fz_totient, "number theory", "totient(n)"}, {"carmichael", 1, 1, fz_carmichael, "number theory", "carmichael(n)"}, {"moebius", 1, 1, fz_moebius, "number theory", "moebius(n)"}, {"jacobi", 2, 2, fz_jacobi, "number theory", "jacobi(a, n)"}, {"order", 2, 2, fz_order, "number theory", "order(a, m)"}, {"primroot", 1, 1, fz_primroot, "number theory", "primroot(m)"}, {"sqrtmod", 2, 2, fz_sqrtmod, "number theory", "sqrtmod(a, p)"}, {"dlog", 3, 3, fz_dlog, "number theory", "dlog(g, h, m) finds x with g^x = h"}, {"crt", 2, 2, fz_crt, "number theory", "crt([remainders], [moduli])"}, {"isqrt", 1, 1, fz_isqrt, "number theory", "isqrt(n)"}, {"iroot", 2, 2, fz_iroot, "number theory", "iroot(n, k)"},
    {"pmul", 3, 3, fz_pmul, "finite fields", "pmul(a, b, p) polynomials over GF(p), highest degree first"}, {"pdivmod", 3, 3, fz_pdiv, "finite fields", "pdivmod(a, b, p)"}, {"pgcd", 3, 3, fz_pgcd, "finite fields", "pgcd(a, b, p)"}, {"gfmul", 4, 4, fz_gfmul, "finite fields", "gfmul(a, b, modulus, p)"}, {"gfinv", 3, 3, fz_gfinv, "finite fields", "gfinv(a, modulus, p)"}, {"gfpow", 4, 4, fz_gfpow, "finite fields", "gfpow(a, e, modulus, p)"}, {"gfirreducible", 2, 2, fz_gfirred, "finite fields", "gfirreducible(poly, p)"}, {"gf2mul", 3, 3, fz_gf2mul, "finite fields", "gf2mul(a, b, poly) with bits as coefficients: gf2mul(0x57, 0x83, 0x11b)"}, {"detmod", 2, 2, fz_detmod, "finite fields", "detmod(A, p)"}, {"invmod", 2, 2, fz_invmod, "finite fields", "invmod(A, p)"}, {"solvemod", 3, 3, fz_solvemod, "finite fields", "solvemod(A, b, p)"},
    {"factorial", 1, 1, fz_fact, "combinatorics", "factorial(n) or n!"}, {"binomial", 2, 2, fz_binom, "combinatorics", "binomial(n, k)"}, {"perm", 1, 2, fz_perm, "combinatorics", "perm(n, k)"}, {"multinomial", 1, 9999, fz_multinomial, "combinatorics", "multinomial(a, b, ...)"}, {"fib", 1, 1, fz_fib, "combinatorics", "fib(n)"}, {"lucas", 1, 1, fz_lucas, "combinatorics", "lucas(n)"}, {"catalan", 1, 1, fz_catalan, "combinatorics", "catalan(n)"}, {"bell", 1, 1, fz_bell, "combinatorics", "bell(n)"}, {"stirling1", 2, 2, fz_stirling1, "combinatorics", "stirling1(n, k) unsigned"}, {"stirling2", 2, 2, fz_stirling2, "combinatorics", "stirling2(n, k)"}, {"derangements", 1, 1, fz_derange, "combinatorics", "derangements(n)"}, {"partitions", 1, 1, fz_partitions, "combinatorics", "partitions(n)"}, {"bernoulli", 1, 1, fz_bernoulli, "combinatorics", "bernoulli(n)"}, {"harmonic", 1, 1, fz_harmonic, "combinatorics", "harmonic(n)"},
    {"det", 1, 1, fz_det, "matrices", "det(A)"}, {"inv", 1, 1, fz_inv, "matrices", "inv(A)"}, {"transpose", 1, 1, fz_transpose, "matrices", "transpose(A)"}, {"rank", 1, 1, fz_rank, "matrices", "rank(A)"}, {"rref", 1, 1, fz_rref, "matrices", "rref(A)"}, {"nullspace", 1, 1, fz_nullspace, "matrices", "nullspace(A)"}, {"trace", 1, 1, fz_trace, "matrices", "trace(A)"}, {"eye", 1, 1, fz_eye, "matrices", "eye(n)"}, {"zeros", 1, 2, fz_zeros, "matrices", "zeros(m, n)"}, {"diag", 1, 1, fz_diag, "matrices", "diag(list)"}, {"dot", 2, 2, fz_dot, "matrices", "dot(a, b)"}, {"cross", 2, 2, fz_cross, "matrices", "cross(a, b)"}, {"hadamard", 2, 2, fz_hadamard, "matrices", "hadamard(A, B)"}, {"kron", 2, 2, fz_kron, "matrices", "kron(A, B)"}, {"norm", 1, 2, fz_norm, "matrices", "norm(v[, p | \"inf\"])"},
    {"lu", 1, 1, fz_lu, "matrices", "lu(A)"}, {"qr", 1, 1, fz_qr, "matrices", "qr(A)"}, {"svd", 1, 1, fz_svd, "matrices", "svd(A) = U diag(S) V^T"}, {"eig", 1, 1, fz_eig, "matrices", "eig(A) values and vectors"}, {"eigvals", 1, 1, fz_eigvals, "matrices", "eigvals(A)"}, {"cholesky", 1, 1, fz_cholesky, "matrices", "cholesky(A)"}, {"charpoly", 1, 1, fz_charpoly, "matrices", "charpoly(A)"}, {"lstsq", 2, 2, fz_lstsq, "matrices", "lstsq(A, b)"}, {"pinv", 1, 1, fz_pinv, "matrices", "pinv(A)"}, {"cond", 1, 1, fz_cond, "matrices", "cond(A)"}, {"expm", 1, 1, fz_expm, "matrices", "expm(A)"},
    {"sparse", 1, 3, fz_sparse, "sparse", "sparse(m, n, [[i, j, v], ...]) indexes from 0"}, {"spband", 3, 3, fz_spband, "sparse", "spband(n, [offsets], [values])"}, {"spsolve", 2, 2, fz_spsolve, "sparse", "spsolve(S, b)"}, {"todense", 1, 1, fz_todense, "sparse", "todense(S)"},
    {"range", 1, 3, fz_range, "lists", "range(a, b[, step]) both ends included"}, {"linspace", 3, 3, fz_linspace, "lists", "linspace(a, b, n)"}, {"len", 1, 1, fz_len, "lists", "len(list)"}, {"sort", 1, 1, fz_sort, "lists", "sort(list)"}, {"reverse", 1, 1, fz_reverse, "lists", "reverse(list)"}, {"concat", 1, 99, fz_concat, "lists", "concat(a, b, ...)"}, {"cumsum", 1, 1, fz_cumsum, "lists", "cumsum(list)"}, {"diffs", 1, 1, fz_diffs, "lists", "diffs(list)"},
    {"mean", 1, 9999, fz_mean, "statistics", "mean(list)"}, {"median", 1, 9999, fz_median, "statistics", "median(list)"}, {"mode", 1, 9999, fz_mode, "statistics", "mode(list)"}, {"var", 1, 9999, fz_var, "statistics", "var(list) sample"}, {"pvar", 1, 9999, fz_pvar, "statistics", "pvar(list) population"}, {"stdev", 1, 9999, fz_stdev, "statistics", "stdev(list) sample"}, {"pstdev", 1, 9999, fz_pstdev, "statistics", "pstdev(list) population"}, {"quantile", 2, 2, fz_quantile, "statistics", "quantile(list, q)"}, {"percentile", 2, 2, fz_percentile, "statistics", "percentile(list, p)"}, {"cov", 2, 2, fz_cov, "statistics", "cov(x, y)"}, {"corr", 2, 2, fz_corr, "statistics", "corr(x, y)"}, {"geomean", 1, 9999, fz_geomean, "statistics", "geomean(list)"}, {"harmean", 1, 9999, fz_harmean, "statistics", "harmean(list)"}, {"skew", 1, 9999, fz_skew, "statistics", "skew(list)"}, {"kurtosis", 1, 9999, fz_kurtosis, "statistics", "kurtosis(list) excess"}, {"describe", 1, 9999, fz_describe, "statistics", "describe(list)"}, {"linreg", 2, 2, fz_linreg, "statistics", "linreg(x, y)"}, {"polyfit", 3, 3, fz_polyfit, "statistics", "polyfit(x, y, degree)"}, {"ttest", 2, 2, fz_ttest, "statistics", "ttest(a, b | mean)"}, {"chi2test", 2, 2, fz_chi2test, "statistics", "chi2test(observed, expected)"},
    {"normpdf", 1, 3, fz_normpdf, "probability", "normpdf(x[, mean, sd])"}, {"normcdf", 1, 3, fz_normcdf, "probability", "normcdf(x[, mean, sd])"}, {"norminv", 1, 3, fz_norminv, "probability", "norminv(p[, mean, sd])"}, {"tpdf", 2, 2, fz_tpdf, "probability", "tpdf(x, df)"}, {"tcdf", 2, 2, fz_tcdf, "probability", "tcdf(x, df)"}, {"tinv", 2, 2, fz_tinv, "probability", "tinv(p, df)"}, {"chi2pdf", 2, 2, fz_chi2pdf, "probability", "chi2pdf(x, df)"}, {"chi2cdf", 2, 2, fz_chi2cdf, "probability", "chi2cdf(x, df)"}, {"chi2inv", 2, 2, fz_chi2inv, "probability", "chi2inv(p, df)"}, {"fpdf", 3, 3, fz_fpdf, "probability", "fpdf(x, d1, d2)"}, {"fcdf", 3, 3, fz_fcdf, "probability", "fcdf(x, d1, d2)"}, {"finv", 3, 3, fz_finv, "probability", "finv(p, d1, d2)"},
    {"exppdf", 2, 2, fz_exppdf, "probability", "exppdf(x, rate)"}, {"expcdf", 2, 2, fz_expcdf, "probability", "expcdf(x, rate)"}, {"expinv", 2, 2, fz_expinv, "probability", "expinv(p, rate)"}, {"gammapdf", 3, 3, fz_gammapdf, "probability", "gammapdf(x, shape, scale)"}, {"gammacdf", 3, 3, fz_gammacdf, "probability", "gammacdf(x, shape, scale)"}, {"gammainv", 3, 3, fz_gammainv, "probability", "gammainv(p, shape, scale)"}, {"betapdf", 3, 3, fz_betapdf, "probability", "betapdf(x, a, b)"}, {"betacdf", 3, 3, fz_betacdf, "probability", "betacdf(x, a, b)"}, {"betainv", 3, 3, fz_betainv, "probability", "betainv(p, a, b)"}, {"unifpdf", 3, 3, fz_unifpdf, "probability", "unifpdf(x, a, b)"}, {"unifcdf", 3, 3, fz_unifcdf, "probability", "unifcdf(x, a, b)"}, {"unifinv", 3, 3, fz_unifinv, "probability", "unifinv(p, a, b)"},
    {"binompmf", 3, 3, fz_binompmf, "probability", "binompmf(k, n, p)"}, {"binomcdf", 3, 3, fz_binomcdf, "probability", "binomcdf(k, n, p)"}, {"poissonpmf", 2, 2, fz_poissonpmf, "probability", "poissonpmf(k, rate)"}, {"poissoncdf", 2, 2, fz_poissoncdf, "probability", "poissoncdf(k, rate)"}, {"geompmf", 2, 2, fz_geompmf, "probability", "geompmf(k, p)"}, {"hypergeompmf", 4, 4, fz_hypergeom, "probability", "hypergeompmf(k, N, K, n)"}, {"rand", 0, 0, fz_rand, "probability", "rand()"}, {"randn", 0, 2, fz_randn, "probability", "randn([mean, sd])"}, {"randint", 2, 2, fz_randint, "probability", "randint(a, b)"}, {"seed", 1, 1, fz_seed, "probability", "seed(n)"},
    {"fft", 1, 1, fz_fft, "signals", "fft(list)"}, {"ifft", 1, 1, fz_ifft, "signals", "ifft(list)"}, {"convolve", 2, 2, fz_convolve, "signals", "convolve(a, b)"}, {"trapz", 1, 2, fz_trapz, "signals", "trapz([x, ]y)"}, {"interp", 3, 3, fz_interp, "signals", "interp(xs, ys, x) linear"}, {"spline", 3, 3, fz_spline, "signals", "spline(xs, ys, x) natural cubic"}, {"interpoly", 2, 3, fz_interpoly, "signals", "interpoly(xs, ys[, x])"},
    {"roots", 1, 1, fz_roots, "equations", "roots([coefficients, highest first])"}, {"polyval", 2, 2, fz_polyval, "equations", "polyval([coefficients], x)"}, {"linprog", 3, 5, fz_linprog, "optimization", "linprog(c, A, b[, Aeq, beq]) min c*x with A x <= b, x >= 0"}, {"linprogmax", 3, 5, fz_linprogmax, "optimization", "linprogmax(c, A, b[, Aeq, beq])"},
    {"convert", 3, 3, fz_convert, "units", "convert(5, \"km\", \"mile\")"}, {"num", 1, 2, fz_num, "units", "num(x[, \"unit\"]) plain number"}, {"constant", 1, 1, fz_constant, "units", "constant(\"speed_of_light\")"},
    {"date", 1, 3, fz_date, "dates", "date(\"2026-01-31\")"}, {"today", 0, 0, fz_today, "dates", "today()"}, {"now", 0, 0, fz_now, "dates", "now()"}, {"days", 2, 2, fz_days, "dates", "days(from, to)"}, {"adddays", 2, 2, fz_adddays, "dates", "adddays(d, n)"}, {"addmonths", 2, 2, fz_addmonths, "dates", "addmonths(d, n)"}, {"addyears", 2, 2, fz_addyears, "dates", "addyears(d, n)"}, {"weekday", 1, 1, fz_weekday, "dates", "weekday(d)"}, {"workdays", 2, 2, fz_workdays, "dates", "workdays(from, to) Mon-Fri, end not counted"}, {"addworkdays", 2, 2, fz_addworkdays, "dates", "addworkdays(d, n)"}, {"week", 1, 1, fz_week, "dates", "week(d) ISO"}, {"yearday", 1, 1, fz_yearday, "dates", "yearday(d)"}, {"isleap", 1, 1, fz_isleap, "dates", "isleap(year)"}, {"age", 1, 2, fz_age, "dates", "age(from[, to])"}, {"unixtime", 1, 1, fz_unixtime, "dates", "unixtime(d) UTC"}, {"fromunix", 1, 1, fz_fromunix, "dates", "fromunix(n) UTC"},
    {"fv", 3, 4, fz_fv, "finance", "fv(rate, n, pmt[, pv]) paid out is negative"}, {"pv", 3, 4, fz_pv, "finance", "pv(rate, n, pmt[, fv])"}, {"pmt", 3, 4, fz_pmt, "finance", "pmt(rate, n, pv[, fv])"}, {"npv", 2, 2, fz_npv, "finance", "npv(rate, [flows]) first flow at time 0"}, {"irr", 1, 1, fz_irr, "finance", "irr([flows])"}, {"pctchange", 2, 2, fz_pctchange, "finance", "pctchange(from, to)"},
};
/* funcoes de um argumento (kf_fn1) */
static const char kc_fn1s[] = "|sqrt|cbrt|abs|exp|ln|log10|log2|sin|cos|tan|sec|csc|cot|asin|acos|atan|sinh|cosh|tanh|asinh|acosh|atanh|erf|erfc|gamma|lgamma|zeta|expm1|log1p|";
/* formas que recebem a expressao (calculus.c) */
typedef struct { const char *n; int lo, hi; KcV *(*f)(const KcN *, KcB *); const char *g, *sig; } KcLz;
static const KcLz kc_lz[] = {
    {"diff", 2, 9, kq_diff, "calculus", "diff(f, x[, order])"}, {"derivative", 3, 4, kq_deriv, "calculus", "derivative(f, x, a[, order]) value at a"}, {"integral", 2, 4, kq_integ, "calculus", "integral(f, x) or integral(f, x, a, b), limits may be inf"}, {"limit", 3, 4, kq_limit, "calculus", "limit(f, x, a[, \"+\" | \"-\"])"}, {"taylor", 4, 4, kq_alg, "calculus", "taylor(f, x, a, order)"}, {"sum", 4, 4, kq_sum, "calculus", "sum(list) or sum(f, k, from, to), to may be inf"}, {"prod", 4, 4, kq_sum, "calculus", "prod(list) or prod(f, k, from, to)"}, {"table", 3, 5, kq_table, "calculus", "table(f, k, from, to[, step]) or table(f, k, list)"},
    {"grad", 2, 2, kq_alg, "calculus", "grad(f, [x, y])"}, {"jacobian", 2, 2, kq_alg, "calculus", "jacobian([f, g], [x, y])"}, {"hessian", 2, 2, kq_alg, "calculus", "hessian(f, [x, y])"},
    {"simplify", 1, 1, kq_alg, "algebra", "simplify(f)"}, {"expand", 1, 1, kq_alg, "algebra", "expand(f)"}, {"factor", 1, 1, kq_alg, "algebra", "factor(n) = [[prime, power], ...] or factor(polynomial)"}, {"subst", 3, 3, kq_alg, "algebra", "subst(f, x, value)"}, {"coeffs", 2, 2, kq_alg, "algebra", "coeffs(p, x) highest first"}, {"degree", 2, 2, kq_alg, "algebra", "degree(p, x)"}, {"polydiv", 3, 3, kq_alg, "algebra", "polydiv(p, q, x)"}, {"polygcd", 3, 3, kq_alg, "algebra", "polygcd(p, q, x)"},
    {"solve", 2, 4, kq_solve, "equations", "solve(eq, x[, start | a, b]), solve([eqs], [x, y][, start]) or solve(A, b)"},
    {"minimize", 2, 4, kq_opt, "optimization", "minimize(f, x, a, b) or minimize(f, [x, y], [start])"}, {"maximize", 2, 4, kq_opt, "optimization", "maximize(f, x, a, b) or maximize(f, [x, y], [start])"}, {"fit", 5, 6, kq_fit, "optimization", "fit(model, x, [params], xs, ys[, start])"},
    {"ode", 6, 7, kq_ode, "differential equations", "ode(dy/dt, t, y, t0, y0, t1[, points]); systems use lists"}, {"odestiff", 6, 7, kq_ode, "differential equations", "odestiff(...) same arguments, for stiff equations"}, {"heat", 7, 8, kq_pde, "differential equations", "heat(alpha, u0, x, L, T, left, right[, n]) u_t = alpha u_xx"}, {"wave", 6, 7, kq_pde, "differential equations", "wave(c, u0, x, v0, L, T[, n]) u_tt = c^2 u_xx"}, {"poisson", 5, 6, kq_pde, "differential equations", "poisson(f, border, [x, y], Lx, Ly[, n]) u_xx + u_yy = f"},
    {"montecarlo", 1, 3, kq_mc, "probability", "montecarlo(expression with rand(), randn(), randint(a, b)[, n, seed])"}, {"mcintegral", 3, 5, kq_mc, "probability", "mcintegral(f, [x, y], [[a, b], ...][, n, seed])"},
};
static int kc_lazy(const char *f) { for (size_t i = 0; i < sizeof kc_lz / sizeof *kc_lz; i++) if (!strcmp(kc_lz[i].n, f)) return 1; return !strcmp(f, "N"); }
static const char *const kc_alias[][2] = {{"arcsin", "asin"}, {"arccos", "acos"}, {"arctan", "atan"}, {"arcsinh", "asinh"}, {"arccosh", "acosh"}, {"arctanh", "atanh"}, {"arctan2", "atan2"}, {"tg", "tan"}, {"sen", "sin"}, {"ceiling", "ceil"}, {"int", "trunc"}, {"fact", "factorial"}, {"comb", "binomial"}, {"binom", "binomial"}, {"nCr", "binomial"}, {"ncr", "binomial"}, {"choose", "binomial"}, {"C", "binomial"}, {"nPr", "perm"}, {"npr", "perm"}, {"permutations", "perm"}, {"combinations", "binomial"}, {"avg", "mean"}, {"average", "mean"}, {"std", "stdev"}, {"sd", "stdev"}, {"stddev", "stdev"}, {"pstd", "pstdev"}, {"variance", "var"}, {"pvariance", "pvar"}, {"correlation", "corr"}, {"covariance", "cov"}, {"determinant", "det"}, {"inverse", "inv"}, {"eigenvalues", "eigvals"}, {"eigenvectors", "eig"}, {"powmod", "modpow"}, {"mod_pow", "modpow"}, {"invert", "inv"}, {"is_prime", "isprime"}, {"prime_factors", "factor"}, {"factorint", "factor"}, {"factorize", "factor"}, {"phi", "totient"}, {"eulerphi", "totient"}, {"integrate", "integral"}, {"nintegrate", "integral"}, {"quad", "integral"}, {"nsolve", "solve"}, {"fsolve", "solve"}, {"findroot", "solve"}, {"product", "prod"}, {"series", "taylor"}, {"gradient", "grad"}, {"magnitude", "norm"}, {"identity", "eye"}, {"fibonacci", "fib"}, {"bin", "base2"}, {"length", "len"}, {"real", "re"}, {"imag", "im"}, {"erfinv", "norminv"}, {"daysbetween", "days"}, {"datediff", "days"}, {"gammaln", "lgamma"}, {"substitute", "subst"}, {"subs", "subst"}, {"derivate", "diff"}, {"nderiv", "derivative"}, {"exact", "frac"}, {"least_squares", "lstsq"}, {"xor", "bitxor"}};
