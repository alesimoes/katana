/* ---------- compute: formas que recebem a expressao sem avaliar ----------
 * Calculo, equacoes, otimizacao, EDO/EDP, Monte Carlo. kn_resolve prepara o argumento: troca nomes com valor, abre funcoes
 * do usuario e deixa livre a variavel da conta (ainda que ela tenha valor fora). */
typedef struct { const char **v; int n; } KcVs;
static int kvs_has(const KcVs *s, const char *x) { for (int i = 0; i < s->n; i++) if (!strcmp(s->v[i], x)) return 1; return 0; }
static int kc_lazy(const char *f);
static KcN *kn_resolve(const KcN *n, KcB *env, const KcVs *keep, int d) {
    if (d > 60) kc_fail("a function that calls itself cannot be opened symbolically. Next: write the expression directly");
    if (n->t == NK_NUM) return n->v->t == KT_SYM ? kn_resolve(n->v->y, env, keep, d + 1) : (KcN *)n;
    if (n->t == NK_SYM) {
        if (kvs_has(keep, n->s)) return (KcN *)n;
        const KcB *b = kb_find(env, n->s); if (!b || b->body) return (KcN *)n;
        if (b->v->t == KT_SYM && b->v->y->t == NK_SYM && !strcmp(b->v->y->s, n->s)) return (KcN *)n;
        if (b->v->t == KT_SYM) return kn_resolve(b->v->y, env, keep, d + 1);
        if (b->v->t == KT_LIST) { KcN *l = kn_new(NK_LIST, b->v->l.n); for (int i = 0; i < l->n; i++) l->a[i] = kn_resolve(kn_num(b->v->l.v[i]), env, keep, d + 1); return l; }
        return kn_num(b->v);
    }
    if (n->t == NK_CALL) {
        const KcB *b = kb_find(env, n->s);
        if (b && b->body) {
            if (b->np != n->n) kc_fail("%s takes %d argument%s and got %d. Next: call it with the right number", b->s, b->np, b->np == 1 ? "" : "s", n->n);
            KcVs k2 = {b->par, b->np}; KcN *body = kn_resolve(b->body, b->up, &k2, d + 1); const char **tmp = (const char **)kc_alloc((size_t)(n->n + 1) * sizeof *tmp);
            for (int i = 0; i < n->n; i++) { char t[32]; snprintf(t, sizeof t, "\x01%d_%d", d, i); tmp[i] = kc_str(t); body = kn_subst(body, b->par[i], kn_symb(tmp[i])); }
            for (int i = 0; i < n->n; i++) body = kn_subst(body, tmp[i], kn_resolve(n->a[i], env, keep, d + 1));
            return body;
        }
        if (kc_lazy(n->s)) { KcB *e = env; for (int i = 0; i < keep->n; i++) e = kb_bind(e, keep->v[i], kv_sym(kn_symb(keep->v[i]))); KcV *v = kc_eval(n, e); return ky_node(v); }
    }
    if (!n->n) return (KcN *)n;
    KcN *r = kn_new(n->t, n->n); r->s = n->s; r->v = n->v; for (int i = 0; i < n->n; i++) r->a[i] = kn_resolve(n->a[i], env, keep, d);
    return r;
}
static const char *kc_var(const KcN *n, const char *f) { if (n->t != NK_SYM) kc_fail("%s expects the name of a variable there. Next: write %s", f, "it like diff(x^2, x)"); return n->s; }
static KcVs kc_vars(const KcN *n, const char *f) {      /* x ou [x, y] */
    KcVs s; if (n->t == NK_LIST) { s.n = n->n; s.v = (const char **)kc_alloc((size_t)(n->n + 1) * sizeof *s.v); for (int i = 0; i < n->n; i++) s.v[i] = kc_var(n->a[i], f); } else { s.n = 1; s.v = (const char **)kc_alloc(sizeof *s.v); s.v[0] = kc_var(n, f); }
    if (!s.n) kc_fail("%s needs at least one variable. Next: write [x, y]", f);
    return s;
}
static void kc_nqty(const KcN *n) {      /* unidade no meio de uma conta simbolica */
    if (n->t == NK_NUM && (n->v->t > KT_CPX) && n->v->t != KT_SYM) kc_fail("%s cannot be used in a symbolic calculation. Next: use plain numbers; if a variable name is also a unit (m, s, t, g), define the function with it as a parameter: f(t) = t^2", kv_tn[n->v->t]);
    for (int i = 0; i < n->n; i++) kc_nqty(n->a[i]);
}
static KcN *kc_symarg(const KcN *n, KcB *env, const KcVs *keep) {      /* expressao; equacao a = b vira a - b */
    KcN *r = kn_resolve(n, env, keep, 0); if (r->t == NK_CMP && !strcmp(r->s, "==")) r = kn_2(NK_SUB, r->a[0], r->a[1]); kc_nqty(r); return r;
}
static KcV *kc_ev(const KcN *n, KcB *env) { return kc_eval(n, env); }
static double kc_evx(const KcN *n, KcB *env) { if (n->t == NK_SYM && !strcmp(n->s, "inf") && !kb_find(env, "inf")) return HUGE_VAL; if (n->t == NK_NEG && kc_evx(n->a[0], env) == HUGE_VAL) return -HUGE_VAL; return kv_x(kc_eval(n, env)); }
static int kc_isinf(const KcN *n) { if (n->t == NK_NEG) return -kc_isinf(n->a[0]); return n->t == NK_SYM && !strcmp(n->s, "inf"); }
static KcV *kn_value(KcN *n, KcB *env) {      /* simbolico sem variavel livre -> numero */
    const char *v[2]; int k = 0; kn_syms(n, v, &k, 2); if (k && !kb_find(env, v[0])) return kv_sym(n);
    if (n->t == NK_NUM) return n->v;
    return kc_eval(n, env);
}
typedef struct { KcN *in, *out; const char *x; } KcDa;
static void kc_dtry(void *p) { KcDa *a = (KcDa *)p; a->out = kn_diff(kn_simp(a->in), a->x); }

static KcV *kq_diff(const KcN *c, KcB *env) {      /* diff(f, x[, n]) ou diff(f, x, y...) */
    KcVs ks = {0}; ks.v = (const char **)kc_alloc((size_t)(c->n + 1) * sizeof *ks.v); for (int i = 1; i < c->n; i++) if (c->a[i]->t == NK_SYM && !(i > 1 && kb_find(env, c->a[i]->s))) ks.v[ks.n++] = c->a[i]->s;
    if (!ks.n || c->a[1]->t != NK_SYM) kc_fail("diff needs the variable: diff(f, x). Next: write diff(x^2, x), or diff(f, x, 2) for the second derivative");
    KcN *f = kn_simp(kc_symarg(c->a[0], env, &ks)); const char *x = c->a[1]->s;
    f = kn_diff(f, x);
    for (int i = 2; i < c->n; i++) { if (c->a[i]->t == NK_SYM && kvs_has(&ks, c->a[i]->s)) { x = c->a[i]->s; f = kn_diff(f, x); continue; } const int64_t k = kv_int(kc_ev(c->a[i], env), "the order of the derivative", 0, 50); if (!k) { f = kn_simp(kc_symarg(c->a[0], env, &ks)); continue; } for (int64_t j = 1; j < k; j++) f = kn_diff(f, x); }
    return ky_num(kn_simplify(f));
}
static double kq_nderiv(const KcFx *f, double a, int n) {      /* Ridders, diferenca central */
    double T[12][12], best = kc_nan(), err = HUGE_VAL, h = 0.2 * (1 + fabs(a)) * (n > 1 ? 1.5 : 1); if (a != 0 && h > fabs(a) / 2) h = fabs(a) / 2; double bin[20]; bin[0] = 1; for (int j = 1; j <= n; j++) bin[j] = bin[j - 1] * (n - j + 1) / j;
    for (int i = 0; i < 12; i++, h /= 1.6) {
        double s = 0; for (int j = 0; j <= n; j++) s += (j & 1 ? -1 : 1) * bin[j] * kf_at(f, a + (n / 2.0 - j) * h);
        T[i][0] = s / pow(h, n); double k = 1.6 * 1.6;
        for (int j = 1; j <= i; j++, k *= 1.6 * 1.6) { T[i][j] = (T[i][j - 1] * k - T[i - 1][j - 1]) / (k - 1); const double e = fmax(fabs(T[i][j] - T[i][j - 1]), fabs(T[i][j] - T[i - 1][j - 1])); if (kc_fin(e) && e <= err) { err = e; best = T[i][j]; } }
    }
    if (!kc_fin(best) || err > 1e-3 * (1 + fabs(best))) kc_fail("the derivative does not settle at this point (the function may not be smooth there). Next: check the point");
    if (err > 1e-8 * (1 + fabs(best))) kc_note("estimated error of the derivative: %.1g", err);
    return best;
}
static KcV *kq_deriv(const KcN *c, KcB *env) {      /* derivative(f, x, a[, n]) */
    const KcVs ks = kc_vars(c->a[1], "derivative"); KcV *a = kc_ev(c->a[2], env); const int64_t n = c->n > 3 ? kv_int(kc_ev(c->a[3], env), "the order", 1, 8) : 1; KcN *f = kc_symarg(c->a[0], env, &ks); KcDa d = {f, NULL, ks.v[0]}; int ok = 1;
    for (int64_t i = 0; i < n && ok; i++) { ok = kc_try(kc_dtry, &d); d.in = d.out; }
    if (ok) return kc_eval(d.out, kb_bind(env, ks.v[0], a));
    return kv_d(kq_nderiv(kf_make(f, ks.v, 1, env), kv_x(a), (int)n));
}
static KcV *kq_integ(const KcN *c, KcB *env) {      /* integral(f, x[, a, b]) */
    const KcVs ks = kc_vars(c->a[1], "integral"); const char *x = ks.v[0];
    if (c->n == 3) kc_fail("integral takes (f, x) for the antiderivative or (f, x, a, b) with both limits. Next: add the upper limit");
    if (c->n == 2) {
        KcN *f = kn_simp(kc_symarg(c->a[0], env, &ks)), *F = kn_integ(f, x, 0);
        if (!F) kc_fail("no closed form was found for this antiderivative. Next: give the limits for a numeric value: integral(f, %s, a, b)", x);
        return ky_num(kn_simplify(F));
    }
    KcN *f = kc_symarg(c->a[0], env, &ks);
    KcV *la = kc_isinf(c->a[2]) ? NULL : kc_ev(c->a[2], env), *lb = kc_isinf(c->a[3]) ? NULL : kc_ev(c->a[3], env);
    if ((la && la->t == KT_SYM) || (lb && lb->t == KT_SYM)) {      /* limite com letra: primitiva nos dois lados */
        KcN *F = la && lb ? kn_integ(kn_simp(f), x, 0) : NULL; if (!F) kc_fail("a limit of the integral has a free variable and no closed form was found. Next: give numbers as limits");
        kc_note("closed form from the antiderivative: valid when the function has no singularity between the limits");
        return ky_num(kn_simplify(kn_2(NK_SUB, kn_subst(F, x, ky_node(lb)), kn_subst(F, x, ky_node(la)))));
    }
    KcP p; if (!kc_isinf(c->a[2]) && !kc_isinf(c->a[3]) && kp_from(f, x, &p, NULL)) {      /* polinomio com limites exatos: exato */
        KcV *a = kc_ev(c->a[2], env), *b = kc_ev(c->a[3], env);
        if (kv_num(a) && kv_num(b)) { KcP q = kp_new(p.n + 1); for (int i = 0; i < p.n; i++) q.c[i + 1] = kv_div(p.c[i], kv_i(i + 1)); return kv_sub(kp_eval(q, b), kp_eval(q, a)); }
    }
    return kv_d(kq_checked(kf_make(f, ks.v, 1, env), kc_evx(c->a[2], env), kc_evx(c->a[3], env)));
}
static KcV *kq_limit(const KcN *c, KcB *env) {      /* limit(f, x, a[, "+"|"-"]): Richardson em 80 digitos */
    const KcVs ks = kc_vars(c->a[1], "limit"); KcN *f = kc_symarg(c->a[0], env, &ks); const int inf = kc_isinf(c->a[2]); KcV *a = inf ? NULL : kc_ev(c->a[2], env); int side = 0;
    if (c->n > 3) { KcV *s = kc_ev(c->a[3], env); if (s->t != KT_STR || (strcmp(s->s, "+") && strcmp(s->s, "-"))) kc_fail("the side of the limit is \"+\" or \"-\". Next: limit(f, x, 0, \"+\")"); side = *s->s == '+' ? 1 : -1; }
    const int dg = kc.digits; const long pr = kc.prec; double r[2] = {0}; int got = 0; enum { M = 24 };
    for (int s = inf ? inf : side ? side : 1, k = 0; k < (inf || side ? 1 : 2); k++, s = -1) {
        kc.digits = 80; kc.prec = 330; Kf T[M]; double prev = 0, cur = 0; double e1 = HUGE_VAL, g0 = 0, g1 = 0;
        for (int i = 0; i < M; i++) {
            KcV *h = inf ? kv_b(kb_shl(kb_i64(s), i + 3)) : kv_add(a, kv_q(kb_i64(s), kb_shl(kb_u64(1), i + 3))), *y = kc_eval(f, kb_bind(env, ks.v[0], h)); if (!kv_real(y)) kc_fail("the function is not real near this point. Next: take the limit from the other side: limit(f, x, a, \"+\") or \"-\"");
            Kf t = kv_kf(y); g0 = g1; g1 = kf_dbl(t); for (int j = 0; j < i; j++) { const Kf o = T[j]; T[j] = t; const Kf m = kf_b(kb_shl(kb_u64(1), j + 1)); t = kf_div(kf_sub(kf_mul(t, m), o), kf_sub(m, kf_i(1))); } T[i] = t; prev = cur; cur = kf_dbl(t); if (i > 4) { const double e = fabs(cur - prev); if (e < e1) { e1 = e; r[k] = cur; } }
        }
        kc.digits = dg; kc.prec = pr;
        if (fabs(g1) > 1e5 && fabs(g1) > 1.5 * fabs(g0)) kc_fail("the function grows without bound there: the limit is %sinfinity%s. Next: nothing to compute; use that answer", g1 < 0 ? "-" : "", inf || side ? "" : " from the right side; check the left side with limit(f, x, a, \"-\")");
        if (!(e1 < 1e-9 * (1 + fabs(r[k])))) kc_fail("the limit could not be determined numerically (the function may oscillate or converge too slowly). Next: evaluate the function at points closer and closer to the limit"); got++;
    }
    if (got == 2 && fabs(r[0] - r[1]) > 1e-9 * (1 + fabs(r[0]))) kc_fail("the two sides differ: %.12g from the right and %.12g from the left, so the limit does not exist. Next: ask for one side with limit(f, x, a, \"+\")", r[0], r[1]);
    const double z = floor(r[0] * 5040 + 0.5) / 5040; return kv_d(fabs(z - r[0]) < 1e-14 * (1 + fabs(z)) ? z : r[0]);
}
static double kq_levin(const KcFx *f, double a, double *err) {      /* soma infinita: transformacao u de Levin */
    enum { M = 40 }; double N[M], D[M], s = 0, best = kc_nan(), last = 0; *err = HUGE_VAL;
    for (int n = 0; n < M; n++) {
        const double t = kf_at(f, a + n); if (!kc_fin(t)) kc_fail("term %.0f of the sum is not defined. Next: start the sum later", a + n);
        if (t == 0) { if (n > 3) { *err = 0; return s; } continue; }
        s += t; const double w = (n + 1) * t; N[n] = s / w; D[n] = 1 / w;
        for (int j = n - 1; j >= 0; j--) { const double k = (j + 1.0) / (n + 1.0) * pow((double)n / (n + 1.0), n - j - 1); N[j] = N[j + 1] - k * N[j]; D[j] = D[j + 1] - k * D[j]; }
        const double v = N[0] / D[0]; if (n > 3) { const double e = fabs(v - last); if (e < *err) { *err = e; best = v; } } last = v;
    }
    return best;
}
static double kq_eulmac(const KcFx *f, double a, double *err) {      /* termos monotonos que caem devagar (1/k^2): soma direta mais a integral da cauda, com correcoes de Euler-Maclaurin */
    double r[2]; *err = HUGE_VAL;
    for (int q = 0; q < 2; q++) {
        const double n = a + (q ? 400 : 200), y = kf_at(f, n); double s = 0, d[5]; for (double k = a; k < n; k++) s += kf_at(f, k);
        for (int i = 0; i < 5; i++) d[i] = kf_at(f, n + i - 2); const double h = kf_at(f, n + 0.5); if (!kc_fin(s) || !kc_fin(h) || !((d[2] >= h && h >= d[3]) || (d[2] <= h && h <= d[3]))) return kc_nan();
        double e; const double t = kq_integral(f, n, HUGE_VAL, &e); if (!kc_fin(t) || e > 1e-9 * (fabs(t) + 1e-12)) return kc_nan();
        r[q] = s + t + y / 2 - (d[0] - 8 * d[1] + 8 * d[3] - d[4]) / 144 + (d[4] - 2 * d[3] + 2 * d[1] - d[0]) / 1440;
    }
    *err = fabs(r[1] - r[0]) + 2e-16 * fabs(r[1]); return r[1];
}
static KcV *kq_sum(const KcN *c, KcB *env) {      /* sum(f, k, a, b) e prod */
    const int pr = *c->s == 'p'; const KcVs ks = kc_vars(c->a[1], c->s); if (c->n != 4) kc_fail("%s takes a list, or (f, k, from, to). Next: write %s(k^2, k, 1, 10)", c->s, c->s);
    KcV *lo = kc_ev(c->a[2], env);
    if (kc_isinf(c->a[3]) == 1) {
        if (pr) kc_fail("infinite products are not supported. Next: use exp(sum(ln(f), k, a, inf))"); const KcFx *f = kf_make(kc_symarg(c->a[0], env, &ks), ks.v, 1, env); double e, e2, v = kq_levin(f, kv_x(lo), &e);
        if (!(e < 1e-11 * (1 + fabs(v)))) { const double w = kq_eulmac(f, kv_x(lo), &e2); if (kc_fin(w) && (e2 < e || !kc_fin(e))) { v = w; e = e2; } }
        if (!(e < 1e-6 * (1 + fabs(v)))) kc_fail("the infinite sum does not converge (or too slowly to tell). Next: check that the terms go to zero fast enough, or give a finite upper limit");
        if (e > 1e-12 * (1 + fabs(v))) kc_note("infinite sum by extrapolation, estimated error %.1g", e); else kc_note("infinite sum by numeric extrapolation");
        return kv_d(v);
    }
    KcV *hi = kc_ev(c->a[3], env); if (lo->t != KT_INT || hi->t != KT_INT) kc_fail("the limits of %s must be integers. Next: pass whole numbers", c->s);
    Kb *n = kb_add(kb_sub(hi->q.n, lo->q.n), kb_u64(1)); if (kb_sgn(n) <= 0) return kv_i(pr);
    KcP p; if (!pr && kb_cmp(n, kb_u64(60)) > 0 && kp_from(kc_symarg(c->a[0], env, &ks), ks.v[0], &p, NULL) && p.n < 60) {      /* polinomio: diferencas de Newton, exato para qualquer limite */
        KcV *d[64], *s = kv_i(0); for (int i = 0; i < p.n; i++) d[i] = kp_eval(p, kv_add(lo, kv_i(i)));
        for (int i = 0; i < p.n; i++) { s = kv_add(s, kv_mul(d[0], kv_b(kz_binom(n, i + 1)))); for (int j = 0; j + 1 < p.n - i; j++) d[j] = kv_sub(d[j + 1], d[j]); } return s;
    }
    if (!kb_fits64(n) || kb_i(n) > 200000000) kc_fail("the sum has too many terms (%s). Next: use fewer terms, or inf as the upper limit for a convergent series", kb_repr(n, 0));
    KcV *k = kv_i(0), *s = kv_i(pr); KcB *e = kb_bind(env, ks.v[0], k); const int64_t N = kb_i(n); const KcMark m = kc_mark(); const size_t tot = kc.ar.total;
    if (kb_fits64(lo->q.n)) { const int64_t a = kb_i(lo->q.n); for (int64_t i = 0; i < N; i++) { e->v = kv_i(a + i); KcV *t = kc_eval(c->a[0], e); s = kv_op(pr ? '*' : '+', s, t); kc_tick(); s = kv_keep(m, tot, s); } return s; }
    for (int64_t i = 0; i < N; i++) { e->v = kv_add(lo, kv_i(i)); s = kv_op(pr ? '*' : '+', s, kc_eval(c->a[0], e)); }
    return s;
}
static KcV *kq_table(const KcN *c, KcB *env) {      /* table(f, k, a, b[, passo]) ou table(f, k, lista) */
    const KcVs ks = kc_vars(c->a[1], "table"); KcV *a = kc_ev(c->a[2], env); KcB *e = kb_bind(env, ks.v[0], a);
    if (a->t == KT_LIST) { KcV *r = kv_list(a->l.n); for (int i = 0; i < a->l.n; i++) { e = kb_bind(env, ks.v[0], a->l.v[i]); r->l.v[i] = kc_eval(c->a[0], e); } return r; }
    if (c->n < 4) kc_fail("table takes (f, k, from, to) or (f, k, list). Next: add the upper limit");
    KcV *b = kc_ev(c->a[3], env), *s = c->n > 4 ? kc_ev(c->a[4], env) : kv_i(1); if (kv_is0(s)) kc_fail("the step cannot be 0. Next: pass another step");
    const double n = floor(kv_x(kv_div(kv_sub(b, a), s)) + 1e-9) + 1; if (n > 200000) kc_fail("the table has %.0f rows, too many. Next: use a larger step", n);
    KcV *r = kv_list(n > 0 ? (int)n : 0); for (int i = 0; i < r->l.n; i++) { e = kb_bind(env, ks.v[0], kv_add(a, kv_mul(kv_i(i), s))); r->l.v[i] = kc_eval(c->a[0], e); }
    return r;
}
static KcV *kr_poly(KcP p, KcV *all) {      /* raizes de um polinomio exato: racionais e quadraticas exatas, o resto numerico */
    KcFp *f = (KcFp *)kc_alloc((size_t)(p.n + 2) * sizeof *f); int k, n = 0; (void)all; kp_factor(p, f, &k); KcV *r = kv_list(p.n + 2); KcN *rt[2]; double ap[64]; int na = 0, irr = 0;
    for (int i = 0; i < k; i++) {
        const KcP q = f[i].p;
        if (q.n == 2) r->l.v[n++] = kv_neg(kv_div(q.c[0], q.c[1]));
        else if (q.n == 3) {
            KcV *d = kv_sub(kv_mul(q.c[1], q.c[1]), kv_mul(kv_i(4), kv_mul(q.c[0], q.c[2]))); KcN *b = kn_num(kv_neg(q.c[1])), *i2 = kn_num(kv_div(kv_i(1), kv_mul(kv_i(2), q.c[2])));
            if (kv_x(d) < 0) { const double s = sqrt(-kv_x(d)), a2 = 2 * kv_x(q.c[2]); KcV *h = kv_div(kv_neg(q.c[1]), kv_mul(kv_i(2), q.c[2])); r->l.v[n++] = kv_c(kv_x(h), -s / a2); r->l.v[n++] = kv_c(kv_x(h), s / a2); }
            else { KcN *s = kn_mkpow(kn_num(d), kn_num(kv_ii(1, 2))); for (int j = 0; j < 2; j++) { rt[j] = kn_expand(kn_mul2(i2, kn_add2(b, kn_mul2(kn_i(j ? 1 : -1), s)))); r->l.v[n++] = kv_sym(rt[j]); if (na < 64) ap[na++] = kv_x(kc_eval(rt[j], NULL)); } irr = 1; }
        } else { double c[256], re[256], im[256]; const int d = q.n - 1; if (d > 255) kc_fail("the degree is too high. Next: use a polynomial of degree 255 or less"); for (int j = 0; j <= d; j++) c[j] = kv_x(q.c[j]); if (!kp_roots(c, d, re, im)) kc_fail("the root finder did not converge. Next: scale the variable (x = 10*y)"); for (int j = 0; j < d; j++) r->l.v[n++] = kv_c(re[j], im[j]); }
        if (f[i].m > 1) kc_note("root of multiplicity %d: %s = 0", f[i].m, ({ KcS s_ = {0}; kn_print(&s_, kp_node(q, "x"), 0); s_.p; }));
    }
    r->l.n = n; if (irr) { KcS s = {0}; for (int i = 0; i < na; i++) ks_fmt(&s, "%s%s", i ? ", " : "", kc_dtext(ap[i])); kc_note("approx %s", s.p); }
    int real = 1; for (int i = 0; i < n; i++) if (!kv_real(r->l.v[i])) real = 0;
    if (real) qsort(r->l.v, (size_t)n, sizeof(KcV *), kvq_cmp);
    return r;
}
static KcV *kq_solve(const KcN *c, KcB *env) {      /* solve(A, b); solve(eq, x[, chute | a, b]); solve([eqs], [vars][, chutes]) */
    const KcN *v = c->a[1];
    if (!(v->t == NK_SYM && !(kb_find(env, v->s) && kb_find(env, v->s)->v && kb_find(env, v->s)->v->t == KT_LIST)) && !(v->t == NK_LIST && v->n && v->a[0]->t == NK_SYM && c->a[0]->t == NK_LIST && !kb_find(env, v->a[0]->s) && c->a[0]->a[0]->t != NK_LIST)) {
        KcV *A = kc_ev(c->a[0], env), *b = kc_ev(v, env); if (A->t == KT_SPARSE) return ks_solve(A->sp, b); return kl_solve(A, b);
    }
    const KcVs ks = kc_vars(v, "solve");
    if (v->t == NK_LIST) {
        const KcN *E = c->a[0]; if (E->t != NK_LIST) kc_fail("with several unknowns pass a list of equations. Next: solve([x + y = 3, x - y = 1], [x, y])");
        const int m = E->n, n = ks.n; KcN **e = (KcN **)kc_alloc((size_t)(m + 1) * sizeof *e); int lin = 1; KcV *A = kl_new(m, n), *b = kv_list(m); KcB *z = env; for (int j = 0; j < n; j++) z = kb_bind(z, ks.v[j], kv_i(0));
        for (int i = 0; i < m; i++) { e[i] = kc_symarg(E->a[i], env, &ks); if (lin) { KcN *s = kn_expand(kn_simp(e[i])); for (int j = 0; j < n && lin; j++) { KcDa d = {s, NULL, ks.v[j]}; if (!kc_try(kc_dtry, &d)) { lin = 0; break; } KcN *k = kn_simp(kn_expand(d.out)); for (int q = 0; q < n; q++) if (kn_has(k, ks.v[q])) lin = 0; if (lin) KM(A, i, j) = kn_value(k, env); } if (lin) { KcV *w = kc_eval(s, z); b->l.v[i] = kv_neg(w); } } }
        KcV *x; static const char *const *nm; nm = (const char *const *)ks.v;
        if (lin) x = kl_solve(A, b);
        else {
            KcFx **f = (KcFx **)kc_alloc((size_t)m * sizeof *f); for (int i = 0; i < m; i++) f[i] = kf_make(e[i], ks.v, n, env); double *y = kc_dbl((size_t)n), *r = kc_dbl((size_t)m), bestn = HUGE_VAL, *best = kc_dbl((size_t)n); const int g = c->n > 2;
            if (g) { int q; double *t = kv_vec(kc_ev(c->a[2], env), &q); if (q != n) kc_fail("give one starting value per unknown (%d). Next: fix the list", n); memcpy(y, t, (size_t)n * 8); }
            static const double st[] = {1, 0.5, -1, 2, 0.1, 3, -2, 10, -0.5, 5};
            for (int tr = 0; tr < (g ? 1 : 30); tr++) { if (!g) for (int j = 0; j < n; j++) y[j] = tr < 10 ? st[tr] * (1 + 0.1 * j) : 10 * (kc_rand01() - 0.5); double s = 0; for (int i = 0; i < m; i++) s = hypot(s, kf_run(f[i], y)); if (!kc_fin(s)) continue; kr_system(f, m, n, y, "solve"); s = 0; for (int i = 0; i < m; i++) { r[i] = kf_run(f[i], y); s = hypot(s, r[i]); } if (s < bestn) { bestn = s; memcpy(best, y, (size_t)n * 8); } if (s < 1e-10) break; }
            if (!(bestn < 1e-8 * (1 + kd_norm(best, n)))) kc_fail("no solution of the system was found (best residual %.2g). Next: give starting values near the solution: solve([...], [...], [x0, y0])", bestn);
            kc_note("one numeric solution; other solutions may exist, pass other starting values to look for them"); x = kv_fromv(best, n);
        }
        KcV *r = kv_rec(nm, n, x->l.v); return r;
    }
    KcN *f = kc_symarg(c->a[0], env, &ks); KcP p, q;
    if (!kn_has(f, ks.v[0])) kc_fail("the equation does not contain %s. Next: check the name of the unknown", ks.v[0]);
    if (c->n == 2 && (kp_from(f, ks.v[0], &p, &q) || kp_from(kn_simp(f), ks.v[0], &p, &q))) {
        const KcP g = kp_gcdp(p, q); if (g.n > 1) kp_divp(p, g, &p, NULL);
        if (!p.n) kc_fail("the equation is true for every %s. Next: check both sides", ks.v[0]);
        if (p.n == 1) kc_fail("the equation has no solution. Next: check both sides");
        KcV *r = kr_poly(p, NULL); return r;
    }
    const KcN *sf = kn_simp(f); const char *oth[4]; int no = 0; kn_syms(sf, oth, &no, 4); int free = 0; for (int i = 0; i < no; i++) if (strcmp(oth[i], ks.v[0]) && !kb_find(env, oth[i])) free = 1;
    if (free) {      /* outras letras: isola se for linear ou quadratica em x */
        KcN *e = kn_expand((KcN *)sf), *d = kn_simp(kn_expand(kn_diff(e, ks.v[0]))), *d2 = kn_simp(kn_expand(kn_diff(d, ks.v[0]))), *C = kn_simp(kn_subst(e, ks.v[0], kn_i(0)));
        if (!kn_has(d, ks.v[0])) return ky_num(kn_simplify(kn_neg(kn_mul2(C, kn_powi(d, -1)))));
        if (!kn_has(d2, ks.v[0])) { KcN *B = kn_simp(kn_subst(d, ks.v[0], kn_i(0))), *D = kn_simplify(kn_add2(kn_powi(B, 2), kn_mul3(kn_i(-2), d2, C))), *s = kn_mkpow(D, kn_num(kv_ii(1, 2))); KcV *r = kv_list(2); for (int j = 0; j < 2; j++) r->l.v[j] = ky_num(kn_mul2(kn_add2(kn_neg(B), kn_mul2(kn_i(j ? 1 : -1), s)), kn_powi(d2, -1))); return r; }
        kc_fail("the equation has other unknowns and is not linear or quadratic in %s. Next: give values to the other letters first", ks.v[0]);
    }
    KcFx *g = kf_make(f, ks.v, 1, env); double r[64]; int k;
    if (c->n == 3) { r[0] = kr_newton(g, kv_x(kc_ev(c->a[2], env))); return kv_d(r[0]); }
    const double lo = c->n > 3 ? kc_evx(c->a[2], env) : -100, hi = c->n > 3 ? kc_evx(c->a[3], env) : 100; k = kr_scan(g, lo, hi, 20000, r, 64);
    if (!k && c->n == 2) { k = kr_scan(g, -1e4, 1e4, 40000, r, 64); if (!k) k = kr_scan(g, -1e8, 1e8, 40000, r, 64); }
    if (!k) kc_fail("no real solution with a sign change was found%s. Next: give a starting point solve(f, x, x0) or an interval solve(f, x, a, b)", c->n > 3 ? " in this interval" : " between -1e8 and 1e8");
    if (c->n == 2) kc_note("numeric search for real solutions in [-100, 100]%s; pass solve(f, x, a, b) for another interval", k == 64 ? " (first 64 shown)" : "");
    return kv_fromv(r, k);
}
static KcV *kq_opt(const KcN *c, KcB *env) {      /* minimize/maximize(f, x, a, b) ou (f, [x, y], [x0, y0]) */
    const double sg = strstr(c->s, "max") ? -1 : 1; const KcVs ks = kc_vars(c->a[1], c->s); KcN *f = kc_symarg(c->a[0], env, &ks); const int n = ks.n; KcFx *g = kf_make(f, ks.v, n, env); double *x = kc_dbl((size_t)n + 1); static const char *const nm[] = {"value", "x"};
    if (n == 1 && c->n == 4) { x[0] = kn_golden(g, kc_evx(c->a[2], env), kc_evx(c->a[3], env), sg); }
    else if (c->n > 3) kc_fail("%s takes (f, x, a, b) for one variable or (f, [x, y], [x0, y0]). Next: check the arguments", c->s);
    else {
        if (c->n == 3) { KcV *v = kc_ev(c->a[2], env); if (v->t == KT_LIST) { int k; double *t = kv_vec(v, &k); if (k != n) kc_fail("give one starting value per variable (%d). Next: fix the list", n); memcpy(x, t, (size_t)n * 8); } else x[0] = kv_x(v); } else for (int i = 0; i < n; i++) x[i] = 0.5 + 0.1 * i;
        if (!kc_fin(kf_run(g, x))) kc_fail("the function is not defined at the starting point. Next: give another one as the third argument");
    }
    KcFx **dg = (KcFx **)kc_alloc((size_t)n * sizeof *dg); int sy = 1; for (int j = 0; j < n && sy; j++) { KcDa d = {f, NULL, ks.v[j]}; if (kc_try(kc_dtry, &d)) dg[j] = kf_make(d.out, ks.v, n, env); else sy = 0; }
    if (c->n != 4) {
        double *y = kc_dbl((size_t)n + 1); memcpy(y, x, (size_t)n * 8); const double v1 = kn_bfgs(g, sy ? dg : NULL, x, n, sg); double v2 = kn_nm(g, y, n, sg); v2 = kn_bfgs(g, sy ? dg : NULL, y, n, sg); if (v2 < v1 - 1e-12 * (1 + fabs(v1))) memcpy(x, y, (size_t)n * 8);
        double *G = kc_dbl((size_t)n); kn_grad(g, sy ? dg : NULL, x, n, sg, G); if (kd_norm(G, n) > 1e-4 * (1 + fabs(kf_run(g, x)))) kc_note("the gradient is not zero there (%.2g): the minimum may be at a corner, or the search stopped early", kd_norm(G, n));
        kc_note("local %s from the starting point; other starting points may give a better one", sg < 0 ? "maximum" : "minimum");
    } else if (sy) {      /* no intervalo: refina pela derivada */
        const double h = 1e-5 * (1 + fabs(x[0])), a = x[0] - h, b = x[0] + h, fa = kf_at(dg[0], a), fb = kf_at(dg[0], b); if (kc_fin(fa) && kc_fin(fb) && (fa > 0) != (fb > 0)) { const double z = kr_brent(dg[0], a, b, fa, fb), lo = kc_evx(c->a[2], env), hi = kc_evx(c->a[3], env); if (z >= lo && z <= hi && sg * kf_at(g, z) <= sg * kf_at(g, x[0]) + 1e-12 * (1 + fabs(kf_at(g, z)))) x[0] = z; }
    }
    return KV_REC(nm, kv_d(kf_run(g, x)), n == 1 ? kv_d(x[0]) : kv_fromv(x, n));
}
static KcV *kq_ode(const KcN *c, KcB *env) {      /* ode(f, t, y, t0, y0, t1[, n]): dy/dt = f(t, y) */
    KcVs t = kc_vars(c->a[1], "ode"), y = kc_vars(c->a[2], "ode"), all; const int n = y.n, stiff = strstr(c->s, "stiff") != NULL; all.n = n + 1; all.v = (const char **)kc_alloc((size_t)(n + 1) * sizeof *all.v); all.v[0] = t.v[0]; memcpy(all.v + 1, y.v, (size_t)n * sizeof *y.v);
    const KcN *F = c->a[0]; if (F->t == NK_LIST ? F->n != n : n != 1) kc_fail("the system needs one right-hand side per unknown (%d). Next: ode([y2, -y1], t, [y1, y2], 0, [1, 0], 10)", n);
    KcOd o = {(KcFx **)kc_alloc((size_t)n * sizeof(KcFx *)), n, kc_dbl((size_t)n + 1)}; for (int i = 0; i < n; i++) o.f[i] = kf_make(kc_symarg(F->t == NK_LIST ? F->a[i] : F, env, &all), all.v, n + 1, env);
    const double t0 = kc_evx(c->a[3], env), t1 = kc_evx(c->a[5], env); KcV *y0 = kc_ev(c->a[4], env); double *Y = kc_dbl((size_t)n + 1); if (y0->t == KT_LIST) { int k; double *q = kv_vec(y0, &k); if (k != n) kc_fail("give one initial value per unknown (%d). Next: fix the list", n); memcpy(Y, q, (size_t)n * 8); } else Y[0] = kv_x(y0);
    if (!kc_fin(t1) || !kc_fin(t0)) kc_fail("the interval must be finite. Next: give a final time");
    const int m = c->n > 6 ? (int)kv_int(kc_ev(c->a[6], env), "the number of points", 1, 10000) : 1; KcV *r = kv_list(m + 1);
    for (int i = 0; i <= m; i++) { if (i) (stiff ? ko_ros : ko_rk45)(&o, t0 + (t1 - t0) * (i - 1) / m, i == m ? t1 : t0 + (t1 - t0) * i / m, Y); KcV *w = kv_list(n + 1); w->l.v[0] = kv_d(t0 + (t1 - t0) * i / m); for (int j = 0; j < n; j++) w->l.v[j + 1] = kv_d(Y[j]); r->l.v[i] = w; }
    kc_note("numeric solution, relative tolerance %s", stiff ? "1e-9" : "1e-10");
    if (c->n > 6) return r;
    return n == 1 ? kv_d(Y[0]) : kv_fromv(Y, n);
}
static KcV *kq_pde(const KcN *c, KcB *env) {
    const KcVs x = kc_vars(c->a[2], c->s);
    if (*c->s == 'h') {      /* heat(alpha, u0(x), x, L, T, esq, dir[, n]): u_t = alpha u_xx, Crank-Nicolson com partida implicita */
        const double al = kc_evx(c->a[0], env), L = kc_evx(c->a[3], env), T = kc_evx(c->a[4], env), l = kc_evx(c->a[5], env), r = kc_evx(c->a[6], env); const int n = c->n > 7 ? (int)kv_int(kc_ev(c->a[7], env), "the number of intervals", 4, 2000) : 200; if (!(al > 0) || !(L > 0) || !(T >= 0)) kc_fail("alpha and L must be positive. Next: heat(alpha, u0, x, L, T, left, right)");
        KcFx *f = kf_make(kc_symarg(c->a[1], env, &x), x.v, 1, env); const size_t N = (size_t)n + 1; double *u = kc_dbl(N), *a = kc_dbl(N), *b = kc_dbl(N), *cc = kc_dbl(N), *d = kc_dbl(N), *w = kc_dbl(N), h = L / n; for (int i = 0; i <= n; i++) u[i] = kf_at(f, i * h); u[0] = l; u[n] = r; const int st = (int)fmin(20000, fmax(200, 4.0 * n)); const double dt = T / st;
        for (int s = 0; s < st + 2; s++) {      /* dois passos iniciais viram quatro meios implicitos (Rannacher) */
            const int im = s < 4; const double k = al * (im ? dt / 2 : dt) / (h * h), th = im ? 1 : 0.5; for (int i = 1; i < n; i++) { a[i] = cc[i] = -th * k; b[i] = 1 + 2 * th * k; d[i] = u[i] + (1 - th) * k * (u[i - 1] - 2 * u[i] + u[i + 1]); } a[0] = cc[0] = a[n] = cc[n] = 0; b[0] = b[n] = 1; d[0] = l; d[n] = r; kd_tri(a, b, cc, d, n + 1, w); memcpy(u, d, N * 8); kc_tickn((unsigned)n * 4);
        }
        kc_note("u at %d equally spaced points from 0 to L; second-order scheme, error about h^2", 11); KcV *o = kv_list(11); for (int i = 0; i <= 10; i++) { const double p = (double)n * i / 10; const int k = (int)fmin(floor(p), n - 1); o->l.v[i] = kv_d(u[k] + (p - k) * (u[k + 1] - u[k])); } return o;
    }
    if (*c->s == 'w') {      /* wave(c, u0, x, v0, L, T[, n]): u_tt = c^2 u_xx, pontas presas */
        const double v = kc_evx(c->a[0], env), L = kc_evx(c->a[4], env), T = kc_evx(c->a[5], env); const int n = c->n > 6 ? (int)kv_int(kc_ev(c->a[6], env), "the number of intervals", 4, 4000) : 400; if (!(v > 0) || !(L > 0) || !(T >= 0)) kc_fail("the speed and L must be positive. Next: wave(c, u0, x, v0, L, T)");
        KcFx *f = kf_make(kc_symarg(c->a[1], env, &x), x.v, 1, env), *g = kf_make(kc_symarg(c->a[3], env, &x), x.v, 1, env); const size_t N = (size_t)n + 1; double *p = kc_dbl(N), *u = kc_dbl(N), *q = kc_dbl(N), h = L / n; const double stp = ceil(v * T / h); if (stp > 1e7) kc_fail("too many time steps. Next: use a smaller T or fewer intervals"); const int st = (int)fmax(1, stp); const double dt = T / st, k = v * dt / h, k2 = k * k;
        for (int i = 0; i <= n; i++) p[i] = kf_at(f, i * h); p[0] = p[n] = 0; for (int i = 1; i < n; i++) u[i] = p[i] + dt * kf_at(g, i * h) + k2 / 2 * (p[i - 1] - 2 * p[i] + p[i + 1]);
        for (int s = 1; s < st; s++) { for (int i = 1; i < n; i++) q[i] = 2 * u[i] - p[i] + k2 * (u[i - 1] - 2 * u[i] + u[i + 1]); double *t = p; p = u; u = q; q = t; kc_tickn((unsigned)n); }
        if (T == 0) u = p;
        kc_note("u at 11 equally spaced points from 0 to L, ends fixed at 0; error about h^2"); KcV *o = kv_list(11); for (int i = 0; i <= 10; i++) { const double t = (double)n * i / 10; const int j = (int)fmin(floor(t), n - 1); o->l.v[i] = kv_d(u[j] + (t - j) * (u[j + 1] - u[j])); } return o;
    }
    /* poisson(f, borda, [x, y], Lx, Ly[, n]): u_xx + u_yy = f, u = borda no contorno; diferencas de 5 pontos e gradiente conjugado */
    if (x.n != 2) kc_fail("poisson needs the two variables. Next: poisson(f, border, [x, y], Lx, Ly)");
    const double X = kc_evx(c->a[3], env), Y = kc_evx(c->a[4], env); const int n = c->n > 5 ? (int)kv_int(kc_ev(c->a[5], env), "the number of intervals", 4, 200) : 60, q = (n + 1) * (n + 1); KcFx *f = kf_make(kc_symarg(c->a[0], env, &x), x.v, 2, env), *g = kf_make(kc_symarg(c->a[1], env, &x), x.v, 2, env); if (!(X > 0) || !(Y > 0)) kc_fail("Lx and Ly must be positive. Next: check them");
    const double hx = X / n, hy = Y / n, ax = 1 / (hx * hx), ay = 1 / (hy * hy); KsT *t = (KsT *)kc_alloc((size_t)q * 5 * sizeof *t); int k = 0; KcV *b = kv_list(q);
    for (int i = 0; i <= n; i++) for (int j = 0; j <= n; j++) {
        const int id = i * (n + 1) + j; double p[2] = {i * hx, j * hy}; if (!i || !j || i == n || j == n) { t[k++] = (KsT){id, id, 1}; b->l.v[id] = kv_d(kf_run(g, p)); continue; }
        double r = -kf_run(f, p); t[k++] = (KsT){id, id, 2 * ax + 2 * ay}; const int di[4] = {-1, 1, 0, 0}, dj[4] = {0, 0, -1, 1};
        for (int d = 0; d < 4; d++) { const int I = i + di[d], Jj = j + dj[d]; const double w = d < 2 ? ax : ay; if (!I || !Jj || I == n || Jj == n) { double z[2] = {I * hx, Jj * hy}; r += w * kf_run(g, z); } else t[k++] = (KsT){id, I * (n + 1) + Jj, -w}; } b->l.v[id] = kv_d(r);
    }
    KcV *u = ks_solve(ks_make(q, q, t, k)->sp, b), *o = kl_new(5, 5); for (int i = 0; i < 5; i++) for (int j = 0; j < 5; j++) KM(o, i, j) = u->l.v[(int)lround(n * i / 4.0) * (n + 1) + (int)lround(n * j / 4.0)];
    kc_note("u on a 5x5 grid: rows are x = 0..Lx, columns are y = 0..Ly%s; error about h^2", n % 4 ? " (nearest nodes)" : ""); return o;
}
static KcV *kq_mc(const KcN *c, KcB *env) {      /* montecarlo(expr, n[, semente]); mcintegral(f, [x, y], [[a, b], ...], n[, semente]) */
    static const char *const nm[] = {"mean", "stderr", "ci95"}; const int in = c->s[2] == 'i'; const int o = in ? 3 : 1; const int64_t n = kv_int(c->n > o ? kc_ev(c->a[o], env) : kv_i(1000000), "the number of samples", 2, 500000000); kc_seed(c->n > o + 1 ? (uint64_t)kv_int(kc_ev(c->a[o + 1], env), "the seed", 0, INT64_MAX - 1) : 1);
    KcVs ks = {NULL, 0}; double vol = 1, *lo = NULL, *w = NULL, *x = kc_dbl(64);
    if (in) { ks = kc_vars(c->a[1], c->s); KcV *b = kc_ev(c->a[2], env); if (ks.n > 60 || b->t != KT_LIST || b->l.n != ks.n || !kl_ismat(b)) kc_fail("give one interval per variable. Next: mcintegral(x*y, [x, y], [[0, 1], [0, 2]], 1000000)"); lo = kc_dbl(64); w = kc_dbl(64); for (int i = 0; i < ks.n; i++) { if (b->l.v[i]->l.n != 2) kc_fail("each interval is [a, b]. Next: fix interval %d", i); lo[i] = kv_x(KM(b, i, 0)); w[i] = kv_x(KM(b, i, 1)) - lo[i]; vol *= w[i]; } }
    const KcFx *f = kf_make(kc_symarg(c->a[0], env, &ks), ks.v, ks.n, env); double m = 0, s = 0;
    for (int64_t i = 0; i < n; i++) { for (int j = 0; j < ks.n; j++) x[j] = lo[j] + w[j] * kc_rand01(); const double y = kf_run(f, x) * vol, d = y - m; if (!kc_fin(y)) kc_fail("a sample gave an undefined value. Next: check the domain of the expression"); m += d / (double)(i + 1); s += d * (y - m); }
    const double se = sqrt(s / (double)(n - 1) / (double)n); KcV *ci = kv_list(2); ci->l.v[0] = kv_d(m - 1.959963984540054 * se); ci->l.v[1] = kv_d(m + 1.959963984540054 * se); return KV_REC(nm, kv_d(m), kv_d(se), ci);
}
static KcV *kq_fit(const KcN *c, KcB *env) {      /* fit(modelo, x, [params], xs, ys[, chutes]) */
    const KcVs x = kc_vars(c->a[1], "fit"), p = kc_vars(c->a[2], "fit"); KcVs all; all.n = p.n + 1; all.v = (const char **)kc_alloc((size_t)all.n * sizeof *all.v); memcpy(all.v, p.v, (size_t)p.n * sizeof *p.v); all.v[p.n] = x.v[0]; int m, k; double *X = kv_vec(kc_ev(c->a[3], env), &m), *Y = kv_vec(kc_ev(c->a[4], env), &k); if (m != k || m < p.n) kc_fail("fit needs x and y lists of the same size with at least one point per parameter. Next: check the data");
    KcN *f = kc_symarg(c->a[0], env, &all); KcFx **r = (KcFx **)kc_alloc((size_t)m * sizeof *r); for (int i = 0; i < m; i++) r[i] = kf_make(kn_2(NK_SUB, kn_subst(f, x.v[0], kn_num(kv_d(X[i]))), kn_num(kv_d(Y[i]))), p.v, p.n, env);
    double *q = kc_dbl((size_t)p.n), *best = kc_dbl((size_t)p.n), bs = HUGE_VAL; const int g = c->n > 5; if (g) { double *t = kv_vec(kc_ev(c->a[5], env), &k); if (k != p.n) kc_fail("give one starting value per parameter. Next: fix the last list"); memcpy(q, t, (size_t)k * 8); }
    static const double st[] = {1, 0.1, -1, 5, 0.5, 0.01, 10, -0.1};
    for (int tr = 0; tr < (g ? 1 : 8 + 24); tr++) { if (!g) for (int i = 0; i < p.n; i++) q[i] = tr < 8 ? st[tr] : st[kc_rand64() % 8]; double s = 0; for (int i = 0; i < m; i++) s = hypot(s, kf_run(r[i], q)); if (!kc_fin(s)) continue; kr_system(r, m, p.n, q, "fit"); s = 0; for (int i = 0; i < m; i++) s = hypot(s, kf_run(r[i], q)); if (s < bs) { bs = s; memcpy(best, q, (size_t)p.n * 8); } }
    if (!kc_fin(bs)) kc_fail("the fit did not start: the model is not defined for the starting values. Next: pass starting values as the last list");
    double my = 0, sy = 0; for (int i = 0; i < m; i++) my += Y[i] / m; for (int i = 0; i < m; i++) sy += (Y[i] - my) * (Y[i] - my); static const char *const nm[] = {"params", "r2", "rmse"}; return KV_REC(nm, kv_rec((const char *const *)p.v, p.n, kv_fromv(best, p.n)->l.v), kv_d(sy > 0 ? 1 - bs * bs / sy : 1), kv_d(bs / sqrt(m)));
}
static KcV *kq_alg(const KcN *c, KcB *env) {      /* simplify expand factor coeffs degree polydiv polygcd taylor subst grad hessian jacobian */
    const char *f = c->s; KcVs no = {NULL, 0};
    if (!strcmp(f, "factor")) { const char *v[4]; int k = 0; KcN *r = kn_resolve(c->a[0], env, &no, 0); kn_syms(r, v, &k, 4); KcP p; if (!k) { KcV *x = kc_ev(c->a[0], env); return kz_factorv(kv_big(x, "the number to factor")); }
        if (k == 1 && kp_from(r, v[0], &p, NULL)) return kv_sym(kp_factored(p, v[0]));
        kc_fail("factor works on integers and on polynomials in one variable with rational coefficients. Next: use simplify or expand"); }
    if (!strcmp(f, "simplify")) return ky_num(kn_simplify(kc_symarg(c->a[0], env, &no)));
    if (!strcmp(f, "expand")) return ky_num(kn_expand(kn_simp(kc_symarg(c->a[0], env, &no))));
    if (!strcmp(f, "subst")) { const KcVs ks = kc_vars(c->a[1], f); KcN *e = kc_symarg(c->a[0], env, &ks); KcV *v = kc_ev(c->a[2], env); if (v->t == KT_SYM) return ky_num(kn_simplify(kn_subst(kn_simp(e), ks.v[0], v->y))); return kn_value(kn_has(e, ks.v[0]) ? kn_subst(kn_simp(e), ks.v[0], kn_num(v)) : e, env); }
    if (!strcmp(f, "grad") || !strcmp(f, "hessian") || !strcmp(f, "jacobian")) {
        const KcVs ks = kc_vars(c->a[1], f); const int n = ks.n;
        if (*f == 'j') { if (c->a[0]->t != NK_LIST) kc_fail("jacobian needs a list of functions. Next: jacobian([x*y, x+y], [x, y])"); KcV *r = kl_new(c->a[0]->n, n); for (int i = 0; i < c->a[0]->n; i++) { KcN *e = kn_simp(kc_symarg(c->a[0]->a[i], env, &ks)); for (int j = 0; j < n; j++) KM(r, i, j) = ky_num(kn_simplify(kn_diff(e, ks.v[j]))); } return r; }
        KcN *e = kn_simp(kc_symarg(c->a[0], env, &ks)); if (*f == 'g') { KcV *r = kv_list(n); for (int i = 0; i < n; i++) r->l.v[i] = ky_num(kn_simplify(kn_diff(e, ks.v[i]))); return r; }
        KcV *r = kl_new(n, n); for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) KM(r, i, j) = ky_num(kn_simplify(kn_diff(kn_diff(e, ks.v[i]), ks.v[j]))); return r;
    }
    if (!strcmp(f, "taylor")) {
        const KcVs ks = kc_vars(c->a[1], f); KcV *a = kc_ev(c->a[2], env); const int64_t n = kv_int(kc_ev(c->a[3], env), "the order", 0, 40); KcN *e = kn_simp(kc_symarg(c->a[0], env, &ks)), *s = kn_i(0), *X = kn_symb(ks.v[0]), *dx = kn_add2(X, kn_num(kv_neg(a))); KcV *fa = kv_i(1);
        KcN **t = (KcN **)kc_alloc((size_t)(n + 1) * sizeof *t); for (int64_t i = 0; i <= n; i++) { if (i) { e = kn_diff(e, ks.v[0]); fa = kv_mul(fa, kv_i(i)); } KcN *v = kn_simp(kn_subst(e, ks.v[0], kn_num(a))); t[i] = kn_mul3(v, kn_powi(dx, i), kn_num(kv_div(kv_i(1), fa))); }
        s = kn_addv(t, (int)n + 1); return ky_num(s);
    }
    const KcVs ks = kc_vars(c->a[c->n - 1], f); KcP p, q, r; KcN *e = kc_symarg(c->a[0], env, &ks); if (!kp_from(e, ks.v[0], &p, NULL) && !kp_from(kn_simp(e), ks.v[0], &p, NULL)) kc_fail("%s needs a polynomial in %s with rational coefficients. Next: check the expression", f, ks.v[0]);
    if (!strcmp(f, "degree")) return kv_i(p.n - 1);
    if (!strcmp(f, "coeffs")) { KcV *l = kv_list(p.n ? p.n : 1); l->l.v[0] = kv_i(0); for (int i = 0; i < p.n; i++) l->l.v[i] = p.c[p.n - 1 - i]; return l; }
    if (!kp_from(kc_symarg(c->a[1], env, &ks), ks.v[0], &q, NULL)) kc_fail("%s needs two polynomials in %s. Next: check the second one", f, ks.v[0]);
    if (!strcmp(f, "polygcd")) return ky_num(kp_node(kp_gcdp(p, q), ks.v[0]));
    static const char *const nm[] = {"quotient", "remainder"}; KcP d; kp_divp(p, q, &d, &r); return KV_REC(nm, ky_num(kp_node(d, ks.v[0])), ky_num(kp_node(r, ks.v[0])));
}
