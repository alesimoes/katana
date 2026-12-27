/* ---------- math/groebner.c: polinomios em varias variaveis e bases de Groebner ----------
 * Polinomios sobre Q com ordem lex, grlex ou grevlex; algoritmo de Buchberger com o criterio do produto e base reduzida.
 * Daqui saem pertinencia a ideal (forma normal), eliminacao (base lex) e solucao de sistemas polinomiais de dimensao zero
 * (base lex, raizes do polinomio em uma variavel e extensao das solucoes parciais; solucoes reais, numericas). */

#define XG_NV 8
typedef struct { Xq c; short e[XG_NV]; } XgT;
typedef struct { XgT *t; int n; } XgP;
static int g_xg_nv, g_xg_ord;      /* ordem: 0 lex, 1 grlex, 2 grevlex */
static int xg_cmp(const short *a, const short *b) {
    const int n = g_xg_nv;
    if (g_xg_ord) { int da = 0, db = 0; for (int i = 0; i < n; i++) { da += a[i]; db += b[i]; } if (da != db) return da > db ? 1 : -1; }
    if (g_xg_ord == 2) { for (int i = n - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] < b[i] ? 1 : -1; return 0; }
    for (int i = 0; i < n; i++) if (a[i] != b[i]) return a[i] > b[i] ? 1 : -1;
    return 0;
}
static int xg_divides(const short *a, const short *b) { for (int i = 0; i < g_xg_nv; i++) if (a[i] > b[i]) return 0; return 1; }
/* f - c * x^m * g (listas ordenadas decrescentes) */
static XgP xg_axpy(const XgP *f, const Xq *c, const short *m, const XgP *g) {
    XgP r; r.t = (XgT *)xm_alloc(sizeof(XgT) * (size_t)(f->n + g->n + 1)); r.n = 0;
    int i = 0, j = 0; Xq t = {{0}, {0}};
    while (i < f->n || j < g->n) {
        short gm[XG_NV]; int has_g = j < g->n;
        if (has_g) for (int k = 0; k < g_xg_nv; k++) gm[k] = (short)(g->t[j].e[k] + m[k]);
        const int cmp = i >= f->n ? -1 : !has_g ? 1 : xg_cmp(f->t[i].e, gm);
        XgT *o = &r.t[r.n]; memset(o, 0, sizeof *o);
        if (cmp > 0) { memcpy(o->e, f->t[i].e, sizeof o->e); xq_copy(&o->c, &f->t[i].c); i++; r.n++; }
        else if (cmp < 0) { memcpy(o->e, gm, sizeof gm); xq_mul(&o->c, c, &g->t[j].c); xq_neg(&o->c, &o->c); j++; r.n++; }
        else { memcpy(o->e, gm, sizeof gm); xq_mul(&t, c, &g->t[j].c); xq_sub(&o->c, &f->t[i].c, &t); i++; j++; if (!xq_is0(&o->c)) r.n++; }
    }
    return r;
}
static XgP xg_nf(XgP f, const XgP *G, int ng) {
    XgP r; r.t = (XgT *)xm_alloc(sizeof(XgT) * (size_t)(f.n + 1)); r.n = 0; int rc = f.n + 1;
    Xq q = {{0}, {0}}; short m[XG_NV];
    while (f.n) {
        int k = -1; for (int i = 0; i < ng; i++) if (G[i].n && xg_divides(G[i].t[0].e, f.t[0].e)) { k = i; break; }
        if (k < 0) {
            if (r.n == rc) { rc *= 2; r.t = (XgT *)xm_realloc(r.t, sizeof(XgT) * (size_t)rc); }
            memset(&r.t[r.n], 0, sizeof r.t[r.n]); memcpy(r.t[r.n].e, f.t[0].e, sizeof r.t[r.n].e); xq_copy(&r.t[r.n].c, &f.t[0].c); r.n++;
            f.t++; f.n--; continue;
        }
        xq_div(&q, &f.t[0].c, &G[k].t[0].c);
        for (int i = 0; i < g_xg_nv; i++) m[i] = (short)(f.t[0].e[i] - G[k].t[0].e[i]);
        f = xg_axpy(&f, &q, m, &G[k]);
        xm_tick();
    }
    return r;
}
static XgP xg_spoly(const XgP *f, const XgP *g) {
    short L[XG_NV], mf[XG_NV], mg[XG_NV];
    for (int i = 0; i < g_xg_nv; i++) { L[i] = f->t[0].e[i] > g->t[0].e[i] ? f->t[0].e[i] : g->t[0].e[i]; mf[i] = (short)(L[i] - f->t[0].e[i]); mg[i] = (short)(L[i] - g->t[0].e[i]); }
    Xq a = {{0}, {0}}, b = {{0}, {0}}; xq_inv(&a, &f->t[0].c); xq_inv(&b, &g->t[0].c);
    XgP z = {NULL, 0}; Xq na = {{0}, {0}}; xq_neg(&na, &a);
    XgP s = xg_axpy(&z, &na, mf, f);       /* a x^mf f */
    return xg_axpy(&s, &b, mg, g);         /* - b x^mg g */
}
static void xg_monic(XgP *f) { if (!f->n) return; Xq i = {{0}, {0}}; xq_inv(&i, &f->t[0].c); for (int k = 0; k < f->n; k++) xq_mul(&f->t[k].c, &f->t[k].c, &i); }
static int xg_buchberger(XgP **Gp, int n0) {
    int ng = n0, cap = n0 + 16; XgP *G = (XgP *)xm_alloc(sizeof(XgP) * (size_t)cap); memcpy(G, *Gp, sizeof(XgP) * (size_t)n0);
    int pc = 64, np = 0; int (*pairs)[2] = (int (*)[2])xm_alloc(sizeof(int[2]) * (size_t)pc);
    for (int i = 0; i < ng; i++) for (int j = i + 1; j < ng; j++) { if (np == pc) { pc *= 2; pairs = (int (*)[2])xm_realloc(pairs, sizeof(int[2]) * (size_t)pc); } pairs[np][0] = i; pairs[np][1] = j; np++; }
    xm_stage("Buchberger", "The Groebner basis is too expensive for the time given; try fewer variables, a lex order only when needed, or pass a larger time_ms.");
    while (np) {
        const int i = pairs[np - 1][0], j = pairs[np - 1][1]; np--;
        if (!G[i].n || !G[j].n) continue;
        /* criterio do produto: monomios lideres coprimos */
        int coprime = 1; for (int k = 0; k < g_xg_nv; k++) if (G[i].t[0].e[k] && G[j].t[0].e[k]) { coprime = 0; break; }
        if (coprime) continue;
        XgP s = xg_spoly(&G[i], &G[j]);
        XgP r = xg_nf(s, G, ng);
        if (!r.n) continue;
        xg_monic(&r);
        if (ng == cap) { cap *= 2; G = (XgP *)xm_realloc(G, sizeof(XgP) * (size_t)cap); }
        if (ng >= 2000) xm_fail("the Groebner basis grew past 2000 polynomials.");
        G[ng] = r;
        for (int k = 0; k < ng; k++) { if (np == pc) { pc *= 2; pairs = (int (*)[2])xm_realloc(pairs, sizeof(int[2]) * (size_t)pc); } pairs[np][0] = k; pairs[np][1] = ng; np++; }
        ng++;
        xm_tick();
    }
    /* minimal e reduzida */
    char *drop = (char *)xm_alloc((size_t)ng);
    for (int i = 0; i < ng; i++) { if (!G[i].n) { drop[i] = 1; continue; } for (int j = 0; j < ng; j++) if (j != i && !drop[j] && G[j].n && xg_divides(G[j].t[0].e, G[i].t[0].e) && (xg_cmp(G[j].t[0].e, G[i].t[0].e) || j < i)) { drop[i] = 1; break; } }
    int m = 0; for (int i = 0; i < ng; i++) if (!drop[i]) { G[m] = G[i]; xg_monic(&G[m]); m++; }
    for (int i = 0; i < m; i++) {
        XgP *others = (XgP *)xm_alloc(sizeof(XgP) * (size_t)(m ? m : 1)); int no = 0;
        for (int j = 0; j < m; j++) if (j != i) others[no++] = G[j];
        G[i] = xg_nf(G[i], others, no); xg_monic(&G[i]);
    }
    /* ordem decrescente do monomio lider */
    for (int i = 1; i < m; i++) for (int j = i; j > 0 && xg_cmp(G[j].t[0].e, G[j - 1].t[0].e) > 0; j--) { XgP t = G[j]; G[j] = G[j - 1]; G[j - 1] = t; }
    *Gp = G; return m;
}
/* ---- conversao de texto ---- */
static const char *g_xg_names[XG_NV];
static XgP xg_from_e(XE *e, const char *what) {
    e = xe_expand(e);
    const int n = e->k == XE_ADD ? e->n : (xe_is0(e) ? 0 : 1);
    XgP p; p.t = (XgT *)xm_alloc(sizeof(XgT) * (size_t)(n + 1)); p.n = 0;
    for (int i = 0; i < n; i++) {
        XE *t = e->k == XE_ADD ? e->a[i] : e; XgT *o = &p.t[p.n]; memset(o, 0, sizeof *o);
        Xq c = {{0}, {0}}; XE *r; xe_split_coef(t, &c, &r); xq_copy(&o->c, &c);
        const int nf = !r ? 0 : r->k == XE_MUL ? r->n : 1;
        for (int k = 0; k < nf; k++) {
            XE *f = r->k == XE_MUL ? r->a[k] : r, *b = f; long ex = 1;
            if (f->k == XE_POW) { if (!xe_isint(f->a[1]) || xq_sgn(&f->a[1]->q) < 0 || xz_cmp_i(&f->a[1]->q.n, 30000) > 0) xm_fail("%s is not a polynomial (negative or fractional power).", what); b = f->a[0]; ex = (long)xz_get_i64(&f->a[1]->q.n); }
            if (b->k != XE_SYM) xm_fail("%s is not a polynomial in the variables (it has %s).", what, xe_str(b));
            int v = -1; for (int q = 0; q < g_xg_nv; q++) if (!strcmp(g_xg_names[q], b->s)) v = q;
            if (v < 0) xm_fail("%s uses %s, which is not in vars.", what, b->s);
            o->e[v] = (short)(o->e[v] + ex);
        }
        p.n++;
    }
    for (int i = 1; i < p.n; i++) for (int j = i; j > 0 && xg_cmp(p.t[j].e, p.t[j - 1].e) > 0; j--) { XgT t = p.t[j]; p.t[j] = p.t[j - 1]; p.t[j - 1] = t; }
    return p;
}
static XE *xg_to_e(const XgP *p) {
    XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)(p->n + 1));
    for (int i = 0; i < p->n; i++) { XE *m = xe_numq(&p->t[i].c); for (int k = 0; k < g_xg_nv; k++) if (p->t[i].e[k]) m = xe_mul2(m, xe_powi(xe_sym(g_xg_names[k]), p->t[i].e[k])); t[i] = m; }
    return xe_add(t, p->n);
}
static void xg_put(const XgP *p) {
    /* termos na ordem monomial escolhida */
    if (!p->n) { xm_ps("0"); return; }
    for (int i = 0; i < p->n; i++) {
        XgP one = {&p->t[i], 1}; XE *e = xg_to_e(&one); const int neg = xe_negative_form(e);
        xm_ps(i ? (neg ? " - " : " + ") : (neg ? "-" : "")); xm_put_e(neg ? xe_neg(e) : e);
    }
}
static int xg_setup(XgP **F) {
    XJ *pj = xa("polys");
    if (!pj || pj->t != XJ_ARR || !pj->n) xm_fail("polys must be a list of polynomials (texts), like [\"x^2 + y^2 - 1\", \"x - y\"]; an equation a = b is read as a - b.");
    XE **E = (XE **)xm_alloc(sizeof(XE *) * (size_t)pj->n);
    const char *names[64]; int nn = 0;
    for (int i = 0; i < pj->n; i++) {
        const char *s = xj_text(pj->v[i]); if (!s) xm_fail("polys[%d] is not a text.", i);
        const char *eq = strchr(s, '=');
        E[i] = eq ? xe_sub(xe_parse(xm_strndup(s, (size_t)(eq - s)), "a polynomial"), xe_parse(eq + 1, "a polynomial")) : xe_parse(s, "a polynomial");
        nn = xe_syms(E[i], names, nn, 64);
    }
    XJ *vj = xa("vars");
    if (vj && vj->t == XJ_ARR) { nn = 0; for (int i = 0; i < vj->n && nn < 64; i++) { const char *s = xj_text(vj->v[i]); if (s) names[nn++] = s; } }
    if (nn > XG_NV) xm_fail("at most %d variables.", XG_NV);
    g_xg_nv = nn; for (int i = 0; i < nn; i++) g_xg_names[i] = names[i];
    const char *o = xa_str("order", "lex");
    g_xg_ord = !strcmp(o, "lex") ? 0 : !strcmp(o, "grlex") || !strcmp(o, "deglex") ? 1 : !strcmp(o, "grevlex") || !strcmp(o, "degrevlex") ? 2 : -1;
    if (g_xg_ord < 0) xm_fail("order must be lex, grlex or grevlex.");
    *F = (XgP *)xm_alloc(sizeof(XgP) * (size_t)pj->n); int m = 0;
    for (int i = 0; i < pj->n; i++) { XgP p = xg_from_e(E[i], "a polynomial"); if (p.n) { xg_monic(&p); (*F)[m++] = p; } }
    return m;
}
static void xg_put_vars(void) { xm_ps("vars "); for (int i = 0; i < g_xg_nv; i++) xm_p("%s%s", i ? " > " : "", g_xg_names[i]); xm_p(", order %s\n", g_xg_ord == 0 ? "lex" : g_xg_ord == 1 ? "grlex" : "grevlex"); }
static void xo_groebner(void) {
    XgP *F; const int m = xg_setup(&F);
    if (!m) { xm_ps("the ideal is zero: basis {}\n"); return; }
    const int ng = xg_buchberger(&F, m);
    xg_put_vars();
    xm_p("reduced Groebner basis (%d polynomial%s):\n", ng, ng == 1 ? "" : "s");
    for (int i = 0; i < ng; i++) { xm_ps("  "); xg_put(&F[i]); xm_ps("\n"); }
    if (ng == 1 && F[0].n == 1) { int c = 1; for (int k = 0; k < g_xg_nv; k++) if (F[0].t[0].e[k]) c = 0; if (c) xm_ps("the ideal is the whole ring (basis {1}): the equations have no common solution, even complex\n"); }
    const char *mem = xa_str("member", NULL);
    if (mem) {
        XgP f = xg_from_e(xe_parse(mem, "member"), "member"); XgP r = xg_nf(f, F, ng);
        xm_ps(r.n ? "member is NOT in the ideal; normal form: " : "member is in the ideal (normal form 0)\n");
        if (r.n) { xg_put(&r); xm_ps("\n"); }
    }
}
/* avalia um polinomio com valores reais em algumas variaveis; as demais ficam como polinomio na variavel v (coeficientes reais) */
static int xg_univar(const XgP *p, int v, const double *val, const char *known, double *c, int maxd) {
    int deg = -1; for (int i = 0; i <= maxd; i++) c[i] = 0;
    for (int i = 0; i < p->n; i++) {
        double t = xq_get_d(&p->t[i].c); int ok = 1;
        for (int k = 0; k < g_xg_nv; k++) { if (k == v) continue; if (p->t[i].e[k]) { if (!known[k]) { ok = 0; break; } t *= pow(val[k], p->t[i].e[k]); } }
        if (!ok) return -2;
        const int d = p->t[i].e[v]; if (d > maxd) return -3;
        c[d] += t; if (d > deg) deg = d;
    }
    return deg;
}
static void xo_solve_system(void) {
    g_xg_ord = 0;
    XgP *F; int m = xg_setup(&F); g_xg_ord = 0;
    if (!m) xm_fail("no equations.");
    const int ng = xg_buchberger(&F, m);
    const int n = g_xg_nv;
    if (ng == 1 && F[0].n == 1) { int c = 1; for (int k = 0; k < n; k++) if (F[0].t[0].e[k]) c = 0; if (c) { xm_ps("no solutions (the Groebner basis is {1}; not even complex solutions)\n"); return; } }
    /* dimensao zero: cada variavel tem uma potencia pura como monomio lider */
    for (int v = 0; v < n; v++) {
        int has = 0;
        for (int i = 0; i < ng && !has; i++) { int pure = F[i].t[0].e[v] > 0; for (int k = 0; k < n; k++) if (k != v && F[i].t[0].e[k]) pure = 0; if (pure) has = 1; }
        if (!has) xm_fail("the system has infinitely many solutions (positive-dimensional ideal: no leading term is a pure power of %s). Fix some variables or add equations. The lex Groebner basis has %d polynomials.", g_xg_names[v], ng);
    }
    xg_put_vars();
    xm_p("lex Groebner basis (%d):\n", ng); for (int i = 0; i < ng; i++) { xm_ps("  "); xg_put(&F[i]); xm_ps("\n"); }
    /* extensao das solucoes, da ultima variavel para a primeira */
    int cap = 4096, ns = 1; double *S = (double *)xm_alloc(sizeof(double) * (size_t)cap * XG_NV); char known[XG_NV] = {0};
    const int maxd = 256; double *c = (double *)xm_alloc(sizeof(double) * (size_t)(maxd + 1)); long double *re = (long double *)xm_alloc(sizeof(long double) * (size_t)(maxd + 1)), *im = (long double *)xm_alloc(sizeof(long double) * (size_t)(maxd + 1));
    xm_stage("solution extension", NULL);
    for (int v = n - 1; v >= 0; v--) {
        int nn2 = 0; double *S2 = (double *)xm_alloc(sizeof(double) * (size_t)cap * XG_NV);
        for (int s = 0; s < ns; s++) {
            double *val = &S[s * XG_NV];
            /* polinomios em x_v..x_n que usam x_v: o de menor grau com lider nao nulo da as raizes; os outros conferem */
            int best = -1, bd = 1 << 30; double bc[257];
            for (int i = 0; i < ng; i++) {
                int uses = 0, later = 0; for (int t = 0; t < F[i].n; t++) { if (F[i].t[t].e[v]) uses = 1; for (int k = 0; k < v; k++) if (F[i].t[t].e[k]) later = 1; }
                if (!uses || later) continue;
                const int d = xg_univar(&F[i], v, val, known, c, maxd);
                if (d < 1) continue;
                if (fabs(c[d]) < 1e-9 * (1 + fabs(c[0]))) continue;
                if (d < bd) { bd = d; best = i; memcpy(bc, c, sizeof(double) * (size_t)(d + 1)); }
            }
            if (best < 0) continue;
            xm_roots_numeric(bc, bd, re, im);
            for (int r = 0; r < bd; r++) {
                if (fabsl(im[r]) > 1e-8L * (1 + fabsl(re[r]))) continue;
                const double x = (double)re[r];
                int dup = 0; for (int q = 0; q < nn2; q++) { int same = fabs(S2[q * XG_NV + v] - x) < 1e-9 * (1 + fabs(x)); for (int k = v + 1; k < n && same; k++) if (S2[q * XG_NV + k] != val[k]) same = 0; if (same) { dup = 1; break; } }
                if (dup) continue;
                /* confere os outros polinomios do mesmo nivel */
                double tv[XG_NV]; memcpy(tv, val, sizeof tv); tv[v] = x; char kn[XG_NV]; memcpy(kn, known, sizeof kn); kn[v] = 1;
                int ok = 1;
                for (int i = 0; i < ng && ok; i++) {
                    int later = 0; for (int t = 0; t < F[i].n; t++) for (int k = 0; k < v; k++) if (F[i].t[t].e[k]) later = 1;
                    if (later) continue;
                    double s2 = 0, mag = 0; for (int t = 0; t < F[i].n; t++) { double term = xq_get_d(&F[i].t[t].c); for (int k = 0; k < n; k++) if (F[i].t[t].e[k]) term *= pow(tv[k], F[i].t[t].e[k]); s2 += term; mag += fabs(term); }
                    if (fabs(s2) > 1e-7 * (1 + mag)) ok = 0;
                }
                if (!ok) continue;
                if (nn2 >= cap) xm_fail("more than %d solutions.", cap);
                memcpy(&S2[nn2 * XG_NV], tv, sizeof tv); nn2++;
            }
        }
        S = S2; ns = nn2; known[v] = 1;
        xm_tick();
    }
    xm_p("%d real solution%s%s\n", ns, ns == 1 ? "" : "s", ns ? ":" : " (complex solutions may exist)");
    for (int s = 0; s < ns; s++) { xm_ps("  "); for (int k = 0; k < n; k++) { const double v = S[s * XG_NV + k]; xm_p("%s%s = %.12g", k ? ", " : "", g_xg_names[k], fabs(v) < 1e-14 ? 0.0 : v); } xm_ps("\n"); }
    xm_ps("(lex Groebner basis is exact; the roots are numeric, about 12 digits)\n");
}

#define XM_OPS_GB \
    {"groebner", "polynomials", "polys [texts], vars? (order of variables), order? (lex|grlex|grevlex), member?", "reduced Groebner basis (Buchberger) and ideal membership", xo_groebner}, \
    {"solve_system", "polynomials", "polys [equations], vars?", "real solutions of a zero-dimensional polynomial system (lex Groebner basis + root extension)", xo_solve_system},
#define XM_TESTS_GB \
    {"{\"op\":\"groebner\",\"polys\":[\"x^2+y^2-1\",\"x-y\"]}", "  x - y\n  y^2 - 1/2"}, \
    {"{\"op\":\"groebner\",\"polys\":[\"x^3-2*x*y\",\"x^2*y-2*y^2+x\"],\"order\":\"grlex\"}", "  x^2\n  x*y\n  y^2 - x/2"}, \
    {"{\"op\":\"groebner\",\"polys\":[\"x*y-1\",\"x^2-1\",\"y-2\"]}", "basis {1}"}, \
    {"{\"op\":\"groebner\",\"polys\":[\"x^2+y^2-1\",\"x-y\"],\"member\":\"2*y^3-y\"}", "member is in the ideal"}, \
    {"{\"op\":\"groebner\",\"polys\":[\"x-t^2\",\"y-t^3\"],\"vars\":[\"t\",\"x\",\"y\"]}", "x^3 - y^2"}, \
    {"{\"op\":\"solve_system\",\"polys\":[\"x^2+y^2=1\",\"x=y\"]}", "2 real solutions"}, \
    {"{\"op\":\"solve_system\",\"polys\":[\"x^2+y^2+z^2=1\",\"x^2+z^2=y\",\"x=z\"]}", "2 real solutions:\n  x = 0.555892970251, y = 0.61803398875"}, \
    {"{\"op\":\"solve_system\",\"polys\":[\"x^2+y^2+z^2=1\",\"x^2+z^2=y\",\"x=z\"]}", "z^4 + z^2/2 - 1/4"}, \
    {"{\"op\":\"solve_system\",\"polys\":[\"x*y=1\",\"x+y=3\"]}", "x = 0.38196601125"},
