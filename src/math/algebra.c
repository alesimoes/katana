/* ---------- math/algebra.c: algebra abstrata ----------
 * Grupos de permutacoes (Schreier-Sims deterministico: ordem, base, orbitas, pertinencia, transitividade, comutatividade),
 * aritmetica de permutacoes (composicao, inversa, ordem, sinal, ciclos), corpos finitos GF(p^k) (soma, produto, inverso, potencia,
 * ordem multiplicativa, polinomio minimo, traco e norma, com o modulo dado ou um irredutivel achado), e a estrutura do grupo de
 * unidades (Z/n)^*. Grupos abelianos dados por relacoes ficam em snf (lattice.c). */

/* ---- permutacoes: vetor 0-based de tamanho n; composicao (q o p)(x) = q[p[x]] ---- */
typedef struct { int n; int *p; } XPerm;
static int *xpm_id(int n) { int *p = (int *)xm_alloc(sizeof(int) * (size_t)n); for (int i = 0; i < n; i++) p[i] = i; return p; }
static int *xpm_mul(const int *q, const int *p, int n) { int *r = (int *)xm_alloc(sizeof(int) * (size_t)n); for (int i = 0; i < n; i++) r[i] = q[p[i]]; return r; }      /* primeiro p, depois q */
static int *xpm_inv(const int *p, int n) { int *r = (int *)xm_alloc(sizeof(int) * (size_t)n); for (int i = 0; i < n; i++) r[p[i]] = i; return r; }
static int xpm_isid(const int *p, int n) { for (int i = 0; i < n; i++) if (p[i] != i) return 0; return 1; }
/* le "(1,2,3)(4,5)" ou "[2,3,1,...]" (imagem de 1..n); devolve o grau lido em *deg */
static int *xpm_parse(const char *s, int n, int *maxpt) {
    int *p = xpm_id(n);
    const char *q = s; while (isspace((unsigned char)*q)) q++;
    if (*q == '[') {
        int i = 0; q++;
        while (*q && *q != ']') { while (*q == ' ' || *q == ',') q++; if (*q == ']') break; char *e; long v = strtol(q, &e, 10); if (e == q) xm_fail("bad permutation list \"%s\".", s); if (v < 1 || v > n || i >= n) xm_fail("permutation list \"%s\" has a value outside 1..%d.", s, n); p[i++] = (int)v - 1; q = e; }
        if (maxpt && i > *maxpt) *maxpt = i;
        int *seen = (int *)xm_alloc(sizeof(int) * (size_t)n); for (int k = 0; k < n; k++) { if (seen[p[k]]) xm_fail("\"%s\" is not a permutation (repeated image).", s); seen[p[k]] = 1; }
        return p;
    }
    while (*q) {
        while (*q && *q != '(') { if (!isspace((unsigned char)*q) && *q != '*') xm_fail("bad cycle notation \"%s\": write cycles like (1,2,3)(4,5).", s); q++; }
        if (!*q) break;
        q++;
        int cyc[4096], m = 0;
        while (*q && *q != ')') {
            while (*q == ' ' || *q == ',') q++;
            if (*q == ')') break;
            char *e; long v = strtol(q, &e, 10);
            if (e == q) xm_fail("bad cycle notation \"%s\".", s);
            if (v < 1 || v > n) xm_fail("point %ld in \"%s\" is outside 1..%d.", v, s, n);
            if (m >= 4096) xm_fail("cycle too long.");
            cyc[m++] = (int)v - 1; q = e;
            if (maxpt && v > *maxpt) *maxpt = (int)v;
        }
        if (*q == ')') q++;
        /* aplica o ciclo depois do que ja foi lido (produto da esquerda para a direita) */
        int *c = xpm_id(n);
        for (int i = 0; i < m; i++) { if (c[cyc[i]] != cyc[i]) xm_fail("point %d repeats inside a cycle of \"%s\".", cyc[i] + 1, s); c[cyc[i]] = cyc[(i + 1) % m]; }
        p = xpm_mul(c, p, n);
    }
    return p;
}
/* maior ponto citado numa lista de textos */
static int xpm_degree(XJ *arr) {
    int mx = 0;
    for (int i = 0; i < arr->n; i++) {
        const char *s = xj_text(arr->v[i]); if (!s) continue;
        const char *q = s; while (isspace((unsigned char)*q)) q++;
        if (*q == '[') { int c = 0; for (const char *r = q; *r; r++) if (*r == ',') c++; if (c + 1 > mx) mx = c + 1; }
        for (const char *r = s; *r;) { if (isdigit((unsigned char)*r)) { long v = strtol(r, (char **)&r, 10); if (v > mx) mx = (int)v; } else r++; }
    }
    return mx;
}
static void xpm_put(const int *p, int n) {
    int *seen = (int *)xm_alloc(sizeof(int) * (size_t)n); int any = 0;
    for (int i = 0; i < n; i++) {
        if (seen[i] || p[i] == i) continue;
        xm_ps("("); int j = i, first = 1;
        while (!seen[j]) { seen[j] = 1; xm_p("%s%d", first ? "" : ",", j + 1); first = 0; j = p[j]; }
        xm_ps(")"); any = 1;
    }
    if (!any) xm_ps("()");
    xm_free(seen);
}
/* ---- Schreier-Sims ---- */
typedef struct { int n, k, ng, cg; int *base; int **gen; int *glev; int ***T; int **orb; int *norb; } XSS;
static void xss_orbit(XSS *G, int j) {
    const int n = G->n;
    if (!G->T[j]) G->T[j] = (int **)xm_alloc(sizeof(int *) * (size_t)n);
    if (!G->orb[j]) G->orb[j] = (int *)xm_alloc(sizeof(int) * (size_t)n);
    memset(G->T[j], 0, sizeof(int *) * (size_t)n);
    int *o = G->orb[j], m = 0; const int b = G->base[j];
    G->T[j][b] = xpm_id(n); o[m++] = b;
    for (int h = 0; h < m; h++) {
        const int y = o[h];
        for (int g = 0; g < G->ng; g++) {
            if (G->glev[g] < j) continue;
            const int z = G->gen[g][y];
            if (!G->T[j][z]) { G->T[j][z] = xpm_mul(G->gen[g], G->T[j][y], n); o[m++] = z; }
        }
        xm_tick();
    }
    G->norb[j] = m;
}
/* peneira g a partir do nivel j; devolve o resto e o nivel onde parou (k se passou por todos) */
static int *xss_sift(const XSS *G, const int *g0, int j, int *lev) {
    const int n = G->n; int *g = (int *)g0;
    for (int i = j; i < G->k; i++) {
        const int x = g[G->base[i]];
        if (!G->T[i][x]) { *lev = i; return g; }
        g = xpm_mul(xpm_inv(G->T[i][x], n), g, n);
    }
    *lev = G->k; return g;
}
static void xss_addgen(XSS *G, int *g, int lev) {
    if (G->ng == G->cg) { G->cg = G->cg ? 2 * G->cg : 16; G->gen = (int **)xm_realloc(G->gen, sizeof(int *) * (size_t)G->cg); G->glev = (int *)xm_realloc(G->glev, sizeof(int) * (size_t)G->cg); }
    G->gen[G->ng] = g; G->glev[G->ng] = lev; G->ng++;
}
static void xss_build(XSS *G, int **gens, int ngens, int n) {
    memset(G, 0, sizeof *G); G->n = n;
    G->base = (int *)xm_alloc(sizeof(int) * (size_t)(n + 1)); G->T = (int ***)xm_alloc(sizeof(int **) * (size_t)(n + 1));
    G->orb = (int **)xm_alloc(sizeof(int *) * (size_t)(n + 1)); G->norb = (int *)xm_alloc(sizeof(int) * (size_t)(n + 1));
    for (int i = 0; i < ngens; i++) {
        if (xpm_isid(gens[i], n)) continue;
        if (!G->k) { int b = 0; while (gens[i][b] == b) b++; G->base[0] = b; G->k = 1; }
        xss_addgen(G, gens[i], 0);
    }
    if (!G->k) return;
    xss_orbit(G, 0);
    xm_stage("Schreier-Sims", "The group is too large for this degree; give fewer points or generators.");
    int i = G->k - 1;
    while (i >= 0) {
        int restart = 0;
        for (int h = 0; h < G->norb[i] && !restart; h++) {
            const int y = G->orb[i][h];
            for (int g = 0; g < G->ng && !restart; g++) {
                if (G->glev[g] < i) continue;
                const int *s = G->gen[g]; const int z = s[y];
                /* gerador de Schreier: T[z]^-1 s T[y] fixa base[i] */
                int *sg = xpm_mul(xpm_inv(G->T[i][z], n), xpm_mul(s, G->T[i][y], n), n);
                int lev; int *r = xss_sift(G, sg, i + 1, &lev);
                if (!xpm_isid(r, n)) {
                    if (lev == G->k) { int b = 0; while (r[b] == b) b++; G->base[G->k] = b; G->k++; }
                    xss_addgen(G, r, lev);
                    for (int l = i + 1; l <= lev; l++) xss_orbit(G, l);
                    i = lev; restart = 1;
                }
                xm_tick();
            }
        }
        if (!restart) i--;
    }
}
static void xss_order(const XSS *G, Xz *o) { *o = xz_of(1); for (int i = 0; i < G->k; i++) xz_mul_i(o, o, G->norb[i]); }
static int **xpm_gens_arg(const char *key, int *ng, int *n) {
    XJ *j = xa(key);
    if (!j || j->t != XJ_ARR || !j->n) xm_fail("%s must be a list of permutations in cycle notation, like [\"(1,2)\", \"(1,2,3,4,5)\"].", key);
    *n = xpm_degree(j); { const long long d = xa_int("degree", 0); if (d > *n) *n = (int)d; }
    if (*n < 1) xm_fail("the permutations move no points.");
    if (*n > 5000) xm_fail("degree above 5000 points is not supported.");
    int **g = (int **)xm_alloc(sizeof(int *) * (size_t)j->n);
    for (int i = 0; i < j->n; i++) { const char *s = xj_text(j->v[i]); if (!s) xm_fail("%s[%d] is not a text.", key, i); g[i] = xpm_parse(s, *n, NULL); }
    *ng = j->n; return g;
}
static void xo_perm_group(void) {
    int ng, n; int **g = xpm_gens_arg("gens", &ng, &n);
    XSS G; xss_build(&G, g, ng, n);
    Xz o; xss_order(&G, &o);
    xm_ps("order = "); xm_put_z(&o); xm_p("\ndegree = %d\n", n);
    if (G.k) { xm_ps("base = ["); for (int i = 0; i < G.k; i++) xm_p("%s%d", i ? ", " : "", G.base[i] + 1); xm_ps("], basic orbit lengths = ["); for (int i = 0; i < G.k; i++) xm_p("%s%d", i ? ", " : "", G.norb[i]); xm_ps("]\n"); }
    /* orbitas do grupo */
    int *comp = (int *)xm_alloc(sizeof(int) * (size_t)n); for (int i = 0; i < n; i++) comp[i] = -1;
    int nc = 0, nontriv = 0; XmS os = {0};
    for (int i = 0; i < n; i++) {
        if (comp[i] >= 0) continue;
        int *st = (int *)xm_alloc(sizeof(int) * (size_t)n), m = 0; st[m++] = i; comp[i] = nc;
        for (int h = 0; h < m; h++) for (int k = 0; k < ng; k++) { const int z = g[k][st[h]]; if (comp[z] < 0) { comp[z] = nc; st[m++] = z; } }
        if (m > 1) { nontriv++; if (nontriv <= 20) { xs_puts(&os, nontriv > 1 ? " " : ""); xs_puts(&os, "{"); for (int h = 0; h < m && h < 30; h++) xs_printf(&os, "%s%d", h ? "," : "", st[h] + 1); if (m > 30) xs_puts(&os, ",..."); xs_puts(&os, "}"); } }
        nc++; xm_free(st);
    }
    xm_p("orbits (nontrivial): %s\n", nontriv ? xs_str(&os) : "none");
    xm_p("transitive: %s\n", nc == 1 ? "yes" : "no");
    int ab = 1; for (int a = 0; a < ng && ab; a++) for (int b = a + 1; b < ng && ab; b++) { int *x = xpm_mul(g[a], g[b], n), *y = xpm_mul(g[b], g[a], n); if (memcmp(x, y, sizeof(int) * (size_t)n)) ab = 0; }
    xm_p("abelian: %s\n", ab ? "yes" : "no");
    const char *el = xa_str("element", NULL);
    if (el) {
        int *e = xpm_parse(el, n, NULL); int lev; int *r = G.k ? xss_sift(&G, e, 0, &lev) : e;
        xm_p("element %s is %sin the group\n", el, xpm_isid(r, n) ? "" : "NOT ");
    }
    /* sinal: todo gerador par -> subgrupo do alternado */
    int even = 1; for (int k = 0; k < ng; k++) { int *seen = (int *)xm_alloc(sizeof(int) * (size_t)n), par = 0; for (int i = 0; i < n; i++) if (!seen[i]) { int len = 0, j = i; while (!seen[j]) { seen[j] = 1; j = g[k][j]; len++; } par ^= (len - 1) & 1; } if (par) even = 0; }
    xm_p("inside the alternating group: %s\n", even ? "yes" : "no");
}
static void xo_perm(void) {
    XJ *j = xa("perms"); const char *one = xa_str("perm", NULL);
    int n = 0;
    if (j && j->t == XJ_ARR) n = xpm_degree(j);
    else if (one) { const char *t[1] = {one}; (void)t; XJ tmp; memset(&tmp, 0, sizeof tmp); XJ v; memset(&v, 0, sizeof v); v.t = XJ_STR; v.s = (char *)one; XJ *vv = &v; tmp.t = XJ_ARR; tmp.n = 1; tmp.v = &vv; n = xpm_degree(&tmp); }
    else xm_fail("pass perm (one permutation) or perms (a list, multiplied left to right) in cycle notation.");
    if (n < 1) n = 1;
    int *p = xpm_id(n);
    if (j && j->t == XJ_ARR) for (int i = 0; i < j->n; i++) { const char *s = xj_text(j->v[i]); if (!s) xm_fail("perms[%d] is not a text.", i); p = xpm_mul(xpm_parse(s, n, NULL), p, n); }
    else p = xpm_parse(one, n, NULL);
    xm_ps("product (apply left to right) = "); xpm_put(p, n);
    xm_ps("\ninverse = "); xpm_put(xpm_inv(p, n), n);
    /* ordem = mmc dos ciclos, sinal */
    int *seen = (int *)xm_alloc(sizeof(int) * (size_t)n); Xz o = xz_of(1), L = {0}, g = {0}; int par = 0; XmS ct = {0};
    for (int i = 0; i < n; i++) if (!seen[i]) { int len = 0, k = i; while (!seen[k]) { seen[k] = 1; k = p[k]; len++; } par ^= (len - 1) & 1; xz_set_i64(&L, len); xz_gcd(&g, &o, &L); xz_div(&o, &o, &g); xz_mul(&o, &o, &L); if (len > 1) xs_printf(&ct, "%s%d", ct.p ? "," : "", len); }
    xm_ps("\norder = "); xm_put_z(&o); xm_p("\nsign = %s (%s)\ncycle type = [%s]\n", par ? "-1" : "+1", par ? "odd" : "even", ct.p ? xs_str(&ct) : "");
}

/* ---- corpos finitos GF(p^k) ---- */
static XpP g_xgf_mod;
static int g_xgf_k;
/* elemento: inteiro (digitos na base p: soma c_i p^i; hex para p = 2) ou polinomio na variavel a|x|g */
static XpP xgf_parse(const char *s, const char *what) {
    while (isspace((unsigned char)*s)) s++;
    int poly = 0; for (const char *q = s; *q; q++) if (isalpha((unsigned char)*q) && !(q == s + 1 && (*q == 'x' || *q == 'X') && s[0] == '0') && !(q > s && (s[1] == 'x' || s[1] == 'X') && isxdigit((unsigned char)*q))) poly = 1;
    XpP r = xpp_new(-1);
    if (!poly) {
        Xz v = {0}; xz_arg(&v, s, what); if (xz_sgn(&v) < 0) xm_fail("%s must be nonnegative.", what);
        Xz P = {0}; xz_set_u64(&P, g_xp); Xz q = {0}, d = {0};
        int i = 0; r = xpp_new(g_xgf_k);
        while (!xz_is0(&v)) { xz_fdivmod(&q, &d, &v, &P); if (i > 4 * g_xgf_k + 64) xm_fail("%s is too large for the field.", what); if (i >= r.d + 1) { XpP t = xpp_new(i); for (int k = 0; k <= r.d; k++) t.c[k] = r.c[k]; r = t; } r.c[i++] = xz_get_u64(&d); xz_move(&v, &q); }
        xpp_trim(&r);
    } else {
        XE *e = xe_parse(s, what); const char *v = xe_pick_var(e, NULL);
        XqP q = {0, -1}; if (!xe_to_qpoly(e, v, &q)) xm_fail("%s must be a polynomial with integer coefficients.", what);
        r = xpp_new(q.d);
        Xz P = {0}; xz_set_u64(&P, g_xp);
        for (int i = 0; i <= q.d; i++) { if (!xq_isint(&q.c[i])) xm_fail("%s must have integer coefficients.", what); Xz m = {0}; xz_mod(&m, &q.c[i].n, &P); r.c[i] = xz_get_u64(&m); }
        xpp_trim(&r);
    }
    return xpp_mod(&r, &g_xgf_mod);
}
static void xgf_put(const char *label, const XpP *a) {
    char *s = xpp_str(a, "a");
    Xz v = xz_of(0), P = {0}; xz_set_u64(&P, g_xp);
    for (int i = a->d; i >= 0; i--) { xz_mul(&v, &v, &P); xz_add_i(&v, &v, (long long)a->c[i]); }
    xm_p("%s%s", label, s);
    if (g_xp == 2) { char *h = xz_hex(&v); xm_p("  (%s)", h); } else { xm_ps("  (integer "); xm_put_z(&v); xm_ps(")"); }
    xm_ps("\n");
}
static void xgf_setup(void) {
    Xz p = {0}; xz_arg_key(&p, "p");
    if (xz_bits(&p) > 62 || !xz_isprime(&p)) xm_fail("p must be a prime below 2^62.");
    g_xp = xz_get_u64(&p);
    const char *ms = xa_str("modulus", NULL);
    const long long k = xa_int("k", 0);
    if (ms) {
        XE *e = xe_parse(ms, "modulus"); XqP q = {0, -1};
        if (!xe_to_qpoly(e, xe_pick_var(e, NULL), &q) || q.d < 1) xm_fail("modulus must be a polynomial of degree >= 1.");
        XpP f = xpp_new(q.d); Xz m = {0};
        for (int i = 0; i <= q.d; i++) { if (!xq_isint(&q.c[i])) xm_fail("modulus must have integer coefficients."); xz_mod(&m, &q.c[i].n, &p); f.c[i] = xz_get_u64(&m); }
        xpp_trim(&f); f = xpp_monic(&f);
        if (!xpp_irreducible(&f)) xm_fail("modulus %s is reducible over GF(%llu): GF(p)[a]/(modulus) is not a field. Omit modulus to let the tool pick an irreducible one.", ms, (unsigned long long)g_xp);
        g_xgf_mod = f; g_xgf_k = f.d;
    } else {
        if (k < 1 || k > 4096) xm_fail("pass k (the extension degree, 1..4096) or a modulus polynomial.");
        g_xgf_mod = xpp_find_irreducible((int)k, 1); g_xgf_k = (int)k;
    }
}
static void xo_gf(void) {
    xgf_setup();
    const char *op = xa_str("do", xa_str("operation", "info"));
    char *ms = xpp_str(&g_xgf_mod, "a");
    xm_p("field GF(%llu^%d) = GF(%llu)[a] / (%s)%s\n", (unsigned long long)g_xp, g_xgf_k, (unsigned long long)g_xp, ms, xpp_primitive(&g_xgf_mod) ? ", modulus primitive (a generates the multiplicative group)" : "");
    Xz q = {0}, P = {0}; xz_set_u64(&P, g_xp); xz_pow(&q, &P, (unsigned long)g_xgf_k);
    Xz q1 = {0}; xz_add_i(&q1, &q, -1);
    if (!strcmp(op, "info")) { xm_ps("order = "); xm_put_z(&q); xm_ps("\nmultiplicative group order = "); xm_put_z(&q1); xm_ps("\n"); return; }
    const char *as = xa_str("x", xa_str("a", NULL)), *bs = xa_str("y", xa_str("b", NULL));
    if (!as) xm_fail("pass the element x (an integer, hex for p = 2, or a polynomial in a).");
    XpP A = xgf_parse(as, "x");
    if (!strcmp(op, "add") || !strcmp(op, "mul") || !strcmp(op, "sub") || !strcmp(op, "div")) {
        if (!bs) xm_fail("%s needs y.", op);
        XpP B = xgf_parse(bs, "y"), R;
        if (!strcmp(op, "add")) R = xpp_add(&A, &B); else if (!strcmp(op, "sub")) R = xpp_sub(&A, &B);
        else if (!strcmp(op, "mul")) R = xpp_mulmod(&A, &B, &g_xgf_mod);
        else { if (B.d < 0) xm_fail("division by zero."); XpP g = xpp_new(-1), s = xpp_new(-1), t = xpp_new(-1); xpp_egcd(&g, &s, &t, &B, &g_xgf_mod); R = xpp_mulmod(&A, &s, &g_xgf_mod); }
        xgf_put("result = ", &R); return;
    }
    if (!strcmp(op, "inv")) {
        if (A.d < 0) xm_fail("0 has no inverse.");
        XpP g = xpp_new(-1), s = xpp_new(-1), t = xpp_new(-1); xpp_egcd(&g, &s, &t, &A, &g_xgf_mod); s = xpp_mod(&s, &g_xgf_mod);
        xgf_put("inverse = ", &s); return;
    }
    if (!strcmp(op, "pow")) {
        Xz e = {0}; xz_arg_key(&e, "e");
        if (xz_sgn(&e) < 0) { XpP g = xpp_new(-1), s = xpp_new(-1), t = xpp_new(-1); xpp_egcd(&g, &s, &t, &A, &g_xgf_mod); A = xpp_mod(&s, &g_xgf_mod); xz_neg(&e, &e); }
        XpP R = xpp_powmod(&A, &e, &g_xgf_mod); xgf_put("result = ", &R); return;
    }
    if (!strcmp(op, "order")) {
        if (A.d < 0) xm_fail("0 has no multiplicative order.");
        XmFacs F; xz_factor_full(&q1, &F, "the multiplicative group order");
        Xz o = xz_dup(&q1), t = {0};
        for (int i = 0; i < F.n; i++) for (int e = 0; e < F.f[i].e; e++) { xz_div(&t, &o, &F.f[i].p); XpP R = xpp_powmod(&A, &t, &g_xgf_mod); if (R.d == 0 && R.c[0] == 1) xz_copy(&o, &t); else break; }
        xm_ps("multiplicative order = "); xm_put_z(&o); xm_ps(xz_cmp(&o, &q1) ? "\n" : " (a generator: primitive element)\n"); return;
    }
    if (!strcmp(op, "minpoly") || !strcmp(op, "trace") || !strcmp(op, "norm")) {
        /* conjugados A^(p^i); polinomio minimo = prod (X - conjugados distintos) */
        XpP *cj = (XpP *)xm_alloc(sizeof(XpP) * (size_t)g_xgf_k); int m = 0; XpP c = A;
        do { cj[m++] = c; c = xpp_powmod(&c, &P, &g_xgf_mod); } while (!xpp_eq(&c, &A) && m < g_xgf_k);
        /* produto em GF(q)[X]: coeficientes sao elementos do corpo */
        XpP *poly = (XpP *)xm_alloc(sizeof(XpP) * (size_t)(m + 1)); for (int i = 0; i <= m; i++) poly[i] = xpp_new(-1);
        poly[0] = xpp_const(1);
        for (int i = 0; i < m; i++) {
            for (int d = i + 1; d >= 0; d--) {
                XpP nw = d ? poly[d - 1] : xpp_new(-1);
                XpP t = xpp_mulmod(&poly[d], &cj[i], &g_xgf_mod); nw = xpp_sub(&nw, &t);
                poly[d] = nw;
            }
        }
        /* coeficientes ficam em GF(p) */
        XpP mp = xpp_new(m); for (int i = 0; i <= m; i++) mp.c[i] = poly[i].d < 0 ? 0 : poly[i].c[0];
        xpp_trim(&mp);
        if (!strcmp(op, "minpoly")) { char *s = xpp_str(&mp, "X"); xm_p("minimal polynomial over GF(%llu): %s (degree %d)\n", (unsigned long long)g_xp, s, m); return; }
        /* traco = soma de todos os k conjugados = (k/m) * soma da orbita; norma = produto */
        const int rep = g_xgf_k / m;
        uint64_t s = mp.d >= 1 ? (g_xp - mp.c[m - 1]) % g_xp : 0;
        if (!strcmp(op, "trace")) { const uint64_t tr = (uint64_t)(((unsigned __int128)s * (uint64_t)rep) % g_xp); xm_p("trace to GF(%llu) = %llu\n", (unsigned long long)g_xp, (unsigned long long)tr); return; }
        uint64_t nrm = mp.c[0]; if (m & 1) nrm = (g_xp - nrm) % g_xp;
        uint64_t r = 1; for (int i = 0; i < rep; i++) r = (uint64_t)(((unsigned __int128)r * nrm) % g_xp);
        xm_p("norm to GF(%llu) = %llu\n", (unsigned long long)g_xp, (unsigned long long)r); return;
    }
    xm_fail("unknown do=\"%s\": use info, add, sub, mul, div, inv, pow, order, minpoly, trace, norm.", op);
}
/* ---- (Z/n)^* ---- */
static void xo_unit_group(void) {
    Xz n = {0}; xz_arg_key(&n, "n");
    if (xz_cmp_i(&n, 1) < 0) xm_fail("n must be positive.");
    XmFacs F; xz_factor_full(&n, &F, "the unit group");
    /* componentes ciclicas: p^e impar -> Z/phi; 2 -> trivial; 4 -> Z/2; 2^e (e >= 3) -> Z/2 x Z/2^(e-2) */
    Xz *cy = (Xz *)xm_alloc(sizeof(Xz) * (size_t)(2 * F.n + 2)); int nc = 0;
    for (int i = 0; i < F.n; i++) {
        const int e = F.f[i].e;
        if (xz_cmp_i(&F.f[i].p, 2) == 0) {
            if (e == 2) cy[nc++] = xz_of(2);
            else if (e >= 3) { cy[nc++] = xz_of(2); Xz t = xz_of(1); xz_shl(&t, &t, e - 2); cy[nc++] = t; }
        } else { Xz t = {0}; xz_pow(&t, &F.f[i].p, (unsigned long)(e - 1)); Xz pm = {0}; xz_add_i(&pm, &F.f[i].p, -1); xz_mul(&t, &t, &pm); cy[nc++] = t; }
    }
    /* fatores invariantes: Smith da matriz diagonal */
    Xz phi = xz_of(1); for (int i = 0; i < nc; i++) xz_mul(&phi, &phi, &cy[i]);
    xm_ps("(Z/"); xm_put_z(&n); xm_ps("Z)^* has order phi(n) = "); xm_put_z(&phi); xm_ps("\n");
    if (!nc) { xm_ps("structure: trivial\n"); return; }
    XzM D = xzm_new(nc, nc); for (int i = 0; i < nc; i++) xz_copy(&XZM(&D, i, i), &cy[i]);
    Xz *d = (Xz *)xm_alloc(sizeof(Xz) * (size_t)nc); const int r = xl_snf(D, d);
    xm_ps("structure (invariant factors): ");
    int any = 0; for (int i = 0; i < r; i++) if (!xz_is1(&d[i])) { if (any) xm_ps(" x "); xm_ps("Z/"); xm_put_z(&d[i]); any = 1; }
    if (!any) xm_ps("trivial");
    xm_ps("\n");
    xm_p("cyclic: %s\n", any && (r == 1 || (r > 1 && xz_is1(&d[r - 2]))) ? "yes (a primitive root exists)" : (any ? "no" : "yes"));
}

#define XM_OPS_ALG \
    {"perm_group", "algebra", "gens [cycles], element?, degree?", "order, base, orbits, transitivity, membership (Schreier-Sims)", xo_perm_group}, \
    {"perm", "algebra", "perm or perms [list, applied left to right]", "product, inverse, order, sign, cycle type", xo_perm}, \
    {"gf", "algebra", "p, k or modulus, do (info|add|sub|mul|div|inv|pow|order|minpoly|trace|norm), x, y?, e?", "finite field GF(p^k) arithmetic", xo_gf}, \
    {"unit_group", "algebra", "n", "structure of (Z/n)^* as a product of cyclic groups", xo_unit_group},
#define XM_TESTS_ALG \
    {"{\"op\":\"perm_group\",\"gens\":[\"(1,2)\",\"(3,4)\"]}", "orbits (nontrivial): {1,2} {3,4}\ntransitive: no"}, \
    {"{\"op\":\"gf\",\"p\":2,\"modulus\":\"x^4+x+1\",\"do\":\"trace\",\"x\":\"a^3\"}", "trace to GF(2) = 1"}, \
    {"{\"op\":\"gf\",\"p\":2,\"modulus\":\"x^4+x+1\",\"do\":\"norm\",\"x\":\"a\"}", "norm to GF(2) = 1"}, \
    {"{\"op\":\"perm_group\",\"gens\":[\"(1,2)\",\"(1,2,3,4,5)\"]}", "order = 120"}, \
    {"{\"op\":\"perm_group\",\"gens\":[\"(1,2,3)\",\"(1,2,3,4,5)\"],\"element\":\"(1,2)\"}", "order = 60"}, \
    {"{\"op\":\"perm_group\",\"gens\":[\"(1,2,3)\",\"(1,2,3,4,5)\"],\"element\":\"(1,2)\"}", "is NOT in the group"}, \
    {"{\"op\":\"perm_group\",\"gens\":[\"(1,2,3,4,5,6,7,8,9,10,11)\",\"(3,7,11,8)(4,10,5,6)\"]}", "order = 7920"}, \
    {"{\"op\":\"perm_group\",\"gens\":[\"(1,2,3,4,5,6,7,8,9,10,11)\",\"(3,7,11,8)(4,10,5,6)\",\"(1,12)(2,11)(3,6)(4,8)(5,9)(7,10)\"]}", "order = 95040"}, \
    {"{\"op\":\"perm_group\",\"gens\":[\"(1,3,8,6)(2,5,7,4)(9,33,25,17)(10,34,26,18)(11,35,27,19)\",\"(9,11,16,14)(10,13,15,12)(1,17,41,40)(4,20,44,37)(6,22,46,35)\",\"(17,19,24,22)(18,21,23,20)(6,25,43,16)(7,28,42,13)(8,30,41,11)\",\"(25,27,32,30)(26,29,31,28)(3,38,43,19)(5,36,45,21)(8,33,48,24)\",\"(33,35,40,38)(34,37,39,36)(3,9,46,32)(2,12,47,29)(1,14,48,27)\",\"(41,43,48,46)(42,45,47,44)(14,22,30,38)(15,23,31,39)(16,24,32,40)\"]}", "order = 43252003274489856000"}, \
    {"{\"op\":\"perm\",\"perms\":[\"(1,2,3)\",\"(2,3)\"]}", "product (apply left to right) = (1,3)"}, \
    {"{\"op\":\"perm\",\"perm\":\"(1,2,3)(4,5)\"}", "order = 6\nsign = -1"}, \
    {"{\"op\":\"gf\",\"p\":2,\"modulus\":\"x^8+x^4+x^3+x+1\",\"do\":\"inv\",\"x\":\"0x53\"}", "(0xca)"}, \
    {"{\"op\":\"gf\",\"p\":2,\"modulus\":\"x^8+x^4+x^3+x+1\",\"do\":\"mul\",\"x\":\"0x57\",\"y\":\"0x83\"}", "(0xc1)"}, \
    {"{\"op\":\"gf\",\"p\":2,\"modulus\":\"x^8+x^4+x^3+x+1\",\"do\":\"order\",\"x\":\"0x02\"}", "multiplicative order = 51"}, \
    {"{\"op\":\"gf\",\"p\":2,\"modulus\":\"x^8+x^4+x^3+x+1\",\"do\":\"order\",\"x\":\"0x03\"}", "order = 255 (a generator"}, \
    {"{\"op\":\"gf\",\"p\":3,\"k\":5,\"do\":\"info\"}", "order = 243"}, \
    {"{\"op\":\"gf\",\"p\":2,\"modulus\":\"x^4+x+1\",\"do\":\"minpoly\",\"x\":\"a^3\"}", "X^4 + X^3 + X^2 + X + 1"}, \
    {"{\"op\":\"gf\",\"p\":2,\"modulus\":\"x^4+x^2+1\",\"do\":\"info\"}", "error: modulus"}, \
    {"{\"op\":\"unit_group\",\"n\":100}", "Z/2 x Z/20"}, \
    {"{\"op\":\"unit_group\",\"n\":7}", "Z/6\ncyclic: yes"}, \
    {"{\"op\":\"unit_group\",\"n\":8}", "Z/2 x Z/2"},
