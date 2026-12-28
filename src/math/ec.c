/* ---------- math/ec.c: curvas elipticas como objeto matematico ----------
 * Forma curta de Weierstrass y^2 = x^3 + a x + b. Sobre F_p (p primo > 3): soma, multiplo, contagem de pontos (soma de simbolos de
 * Legendre para p pequeno; Shanks-Mestre com passo de bebe e gigante e a torcao quadratica ate p ~ 2^80), ordem de ponto,
 * estrutura do grupo, logaritmo discreto (Pohlig-Hellman + BSGS pelo grupo generico de ntheory.c). Sobre Q: discriminante,
 * invariante j, soma de pontos racionais e subgrupo de torcao (Nagell-Lutz + Mazur). */

typedef struct { Xz p, a, b; } XcE;

static void xc_norm(const XcE *E, Xz *v) { xz_mod(v, v, &E->p); }
/* r = P + Q (r pode ser P ou Q) */
static void xc_add(const XcE *E, XmEl *r, const XmEl *P, const XmEl *Q) {
    if (P->inf) { xel_copy(r, Q); return; }
    if (Q->inf) { xel_copy(r, P); return; }
    Xz l = {0}, t = {0}, u = {0}, x3 = {0}, y3 = {0};
    if (!xz_cmp(&P->x, &Q->x)) {
        xz_add(&t, &P->y, &Q->y); xc_norm(E, &t);
        if (xz_is0(&t)) { r->inf = 1; xz_zero(&r->x); xz_zero(&r->y); return; }
        /* tangente: (3x^2 + a) / 2y */
        xz_mulmod(&l, &P->x, &P->x, &E->p); xz_mul_i(&l, &l, 3); xz_add(&l, &l, &E->a);
        xz_mul_i(&u, &P->y, 2); xc_norm(E, &u);
    } else {
        xz_sub(&l, &Q->y, &P->y); xz_sub(&u, &Q->x, &P->x); xc_norm(E, &u);
    }
    if (!xz_invmod(&t, &u, &E->p)) xm_fail("elliptic curve: a denominator is not invertible mod p (p is not prime?).");
    xz_mulmod(&l, &l, &t, &E->p);
    xz_mulmod(&x3, &l, &l, &E->p); xz_sub(&x3, &x3, &P->x); xz_sub(&x3, &x3, &Q->x); xc_norm(E, &x3);
    xz_sub(&y3, &P->x, &x3); xz_mulmod(&y3, &y3, &l, &E->p); xz_sub(&y3, &y3, &P->y); xc_norm(E, &y3);
    xz_move(&r->x, &x3); xz_move(&r->y, &y3); r->inf = 0;
    xz_free(&l); xz_free(&t); xz_free(&u);
}
static void xc_neg(const XcE *E, XmEl *r, const XmEl *P) { xel_copy(r, P); if (!P->inf) { xz_sub(&r->y, &E->p, &P->y); xc_norm(E, &r->y); } }
static void xc_mul(const XcE *E, XmEl *r, const XmEl *P, const Xz *k0) {
    XmEl acc = {{0}, {0}, 1}, b = {{0}, {0}, 0}; xel_copy(&b, P);
    Xz k = xz_dup(k0);
    if (k.s) { xz_neg(&k, &k); xc_neg(E, &b, &b); }
    const int nb = xz_bits(&k);
    for (int i = 0; i < nb; i++) { if (xz_bit(&k, i)) xc_add(E, &acc, &acc, &b); if (i + 1 < nb) xc_add(E, &b, &b, &b); xm_tick(); }
    xel_copy(r, &acc);
}
static int xc_on(const XcE *E, const XmEl *P) {
    if (P->inf) return 1;
    Xz l = {0}, r = {0}; xz_mulmod(&l, &P->y, &P->y, &E->p);
    xz_mulmod(&r, &P->x, &P->x, &E->p); xz_add(&r, &r, &E->a); xz_mulmod(&r, &r, &P->x, &E->p); xz_add(&r, &r, &E->b); xc_norm(E, &r);
    return !xz_cmp(&l, &r);
}
/* grupo generico (ntheory.c) sobre a curva: mod = p, a, b */
static void xg_ec_op(const XmGrp *G, XmEl *r, const XmEl *a, const XmEl *b) { XcE E; E.p = G->mod; E.a = G->a; E.b = G->b; xc_add(&E, r, a, b); }
static void xg_ec_id(const XmGrp *G, XmEl *r) { (void)G; xz_zero(&r->x); xz_zero(&r->y); r->inf = 1; }

/* f(x) = x^3 + a x + b mod p */
static void xc_rhs(const XcE *E, Xz *r, const Xz *x) { xz_mulmod(r, x, x, &E->p); xz_add(r, r, &E->a); xz_mulmod(r, r, x, &E->p); xz_add(r, r, &E->b); xc_norm(E, r); }
/* ponto pseudoaleatorio */
static void xc_random_point(const XcE *E, XmEl *P) {
    Xz x = {0}, f = {0}, y = {0};
    for (int tries = 0; tries < 10000; tries++) {
        xz_set_u64(&x, xm_rand()); if (xz_bits(&E->p) > 64) { Xz h = {0}; xz_set_u64(&h, xm_rand()); xz_shl(&h, &h, 64); xz_add(&x, &x, &h); }
        xc_norm(E, &x); xc_rhs(E, &f, &x);
        if (xz_is0(&f)) { xz_copy(&P->x, &x); xz_zero(&P->y); P->inf = 0; return; }
        if (xz_jacobi(&f, &E->p) == 1 && xz_sqrtmod_p(&y, &f, &E->p)) { xz_copy(&P->x, &x); xz_copy(&P->y, &y); P->inf = 0; return; }
        xm_tick();
    }
    xm_fail("elliptic curve: could not find a point (is p prime?).");
}
/* ordem exata de P sabendo que M*P = O */
static void xc_order_from(const XcE *E, const XmEl *P, const Xz *M, Xz *ord) {
    XmFacs F; xz_factor_full(M, &F, "the order of a point");
    Xz o = xz_dup(M), q = {0}; XmEl T = {{0}, {0}, 0};
    for (int i = 0; i < F.n; i++) for (int k = 0; k < F.f[i].e; k++) {
        xz_div(&q, &o, &F.f[i].p); xc_mul(E, &T, P, &q);
        if (T.inf) xz_copy(&o, &q); else break;
    }
    xz_move(ord, &o); xf_free(&F);
}
/* contagem por simbolos de Legendre (p < 2^31) */
static uint64_t xc_count_small(uint64_t p, uint64_t a, uint64_t b) {
    /* tabela de quadrados: q[v] = numero de y com y^2 = v */
    uint8_t *sq = (uint8_t *)xm_alloc(p);
    for (uint64_t y = 0; y < p; y++) { const uint64_t v = y * y % p; if (sq[v] < 2) sq[v]++; xm_tick(); }
    uint64_t n = 1;
    for (uint64_t x = 0; x < p; x++) { const uint64_t f = ((x * x % p + a) % p * x % p + b) % p; n += sq[f]; xm_tick(); }
    xm_free(sq);
    return n;
}
/* m em [lo, lo + w] com m*P = O (o menor), por passo de bebe e gigante na coordenada x; 0 se nao ha */
static int xc_bsgs_interval(const XcE *E, const XmEl *P, const Xz *lo, uint64_t w, Xz *m) {
    uint64_t s = 1; while (s * s < w + 1) s++;
    uint64_t cap = 1; while (cap < 2 * s) cap <<= 1;
    if (cap > (1ull << 26)) xm_fail("point counting: p is too large for baby-step giant-step (needs Schoof or SEA, which this tool does not have). Up to about p ~ 2^80 works.");
    uint64_t *hk = (uint64_t *)xm_alloc(sizeof(uint64_t) * cap); uint32_t *hv = (uint32_t *)xm_alloc(sizeof(uint32_t) * cap);
    XmEl cur = {{0}, {0}, 1}, *pts = (XmEl *)xm_alloc(sizeof(XmEl) * (size_t)(s + 1));
    /* bebe: j P, j = 0..s (guarda +-) */
    for (uint64_t j = 0; j <= s; j++) {
        memset(&pts[j], 0, sizeof pts[j]); xel_copy(&pts[j], &cur);
        const uint64_t h = cur.inf ? 1 : (xz_get_u64(&cur.x) | 2);
        uint64_t slot = h & (cap - 1); while (hk[slot]) slot = (slot + 1) & (cap - 1);
        hk[slot] = h; hv[slot] = (uint32_t)j;
        xc_add(E, &cur, &cur, P); xm_tick();
    }
    /* gigante: R = lo P + i (2s) P; procura R = -+ j P -> (lo + 2 s i +- j) P = O, com centro em s */
    Xz c = {0}; xz_add_i(&c, lo, (long long)s);
    XmEl R = {{0}, {0}, 0}, step = {{0}, {0}, 0}, T = {{0}, {0}, 0};
    xc_mul(E, &R, P, &c);
    Xz s2 = {0}; xz_set_u64(&s2, 2 * s + 1); xc_mul(E, &step, P, &s2);
    int found = 0; Xz best = {0}, cand = {0};
    for (uint64_t i = 0; i * (2 * s + 1) <= w + 2 * s; i++) {
        const uint64_t h = R.inf ? 1 : (xz_get_u64(&R.x) | 2);
        uint64_t slot = h & (cap - 1);
        while (hk[slot]) {
            if (hk[slot] == h) {
                const uint64_t j = hv[slot];
                for (int sg = -1; sg <= 1; sg += 2) {
                    /* R + sg*jP = O ? entao m = c + i(2s+1) + sg*j */
                    XmEl Q = {{0}, {0}, 0}; if (sg < 0) xc_neg(E, &Q, &pts[j]); else xel_copy(&Q, &pts[j]);
                    xc_add(E, &T, &R, &Q);
                    if (T.inf) {
                        xz_set_u64(&cand, i * (2 * s + 1)); xz_add(&cand, &cand, &c); xz_add_i(&cand, &cand, sg * (long long)j);
                        Xz d = {0}; xz_sub(&d, &cand, lo);
                        if (xz_sgn(&d) >= 0 && xz_cmp_i(&d, (long long)w) <= 0 && (!found || xz_cmp(&cand, &best) < 0)) { xz_copy(&best, &cand); found = 1; }
                    }
                }
            }
            slot = (slot + 1) & (cap - 1);
        }
        if (found) break;
        xc_add(E, &R, &R, &step); xm_tick();
    }
    if (found) xz_copy(m, &best);
    return found;
}
/* numero de pontos de E(F_p), com estrutura de ordem */
static void xc_count(const XcE *E, Xz *N) {
    if (xz_bits(&E->p) <= 22) { xz_set_u64(N, xc_count_small(xz_get_u64(&E->p), xz_get_u64(&E->a), xz_get_u64(&E->b))); return; }
    /* Hasse: |N - (p + 1)| <= 2 sqrt(p) */
    Xz r = {0}, lo = {0}; xz_sqrt(&r, &E->p); xz_add_i(&r, &r, 1); xz_mul_i(&r, &r, 2);
    xz_add_i(&lo, &E->p, 1); xz_sub(&lo, &lo, &r);
    const uint64_t w = 2 * xz_get_u64(&r);
    Xz four = {0}; xz_mul_i(&four, &r, 2);         /* ~ 4 sqrt(p) */
    /* torcao quadratica por um nao-residuo d */
    XcE T; memset(&T, 0, sizeof T); xz_copy(&T.p, &E->p);
    Xz d = xz_of(2); while (xz_jacobi(&d, &E->p) != -1) xz_add_i(&d, &d, 1);
    Xz d2 = {0}; xz_mulmod(&d2, &d, &d, &E->p); xz_mulmod(&T.a, &E->a, &d2, &E->p); xz_mulmod(&T.b, &d2, &d, &E->p); xz_mulmod(&T.b, &T.b, &E->b, &E->p);
    Xz L = xz_of(1), Lt = xz_of(1), M = {0}, o = {0}, g = {0};
    xm_stage("point counting (Shanks-Mestre)", "Use a smaller p; for cryptographic sizes the count needs Schoof or SEA.");
    for (int it = 0; it < 40; it++) {
        const int tw = it & 1; const XcE *C = tw ? &T : E;
        XmEl P = {{0}, {0}, 0}; xc_random_point(C, &P);
        Xz *LL = tw ? &Lt : &L;
        /* P com ordem multipla conhecida: acha m no intervalo de Hasse com m P = O, depois a ordem */
        if (!xc_bsgs_interval(C, &P, &lo, w, &M)) xm_fail("point counting failed: no multiple of the order in the Hasse interval (is p prime and the curve nonsingular?).");
        xc_order_from(C, &P, &M, &o);
        xz_gcd(&g, LL, &o); xz_div(LL, LL, &g); xz_mul(LL, LL, &o);
        /* o unico multiplo de L no intervalo de Hasse */
        if (xz_cmp(LL, &four) > 0) {
            Xz k = {0}, cand = {0}; xz_add(&cand, &lo, LL); xz_add_i(&cand, &cand, -1); xz_div(&k, &cand, LL); xz_mul(&cand, &k, LL);
            if (tw) { Xz t = {0}; xz_add_i(&t, &E->p, 1); xz_mul_i(&t, &t, 2); xz_sub(N, &t, &cand); }
            else xz_copy(N, &cand);
            return;
        }
    }
    xm_fail("point counting did not converge (the group has a small exponent); try again or use a smaller p.");
}

/* ---- argumentos ---- */
static void xc_curve_args(XcE *E, int need_p) {
    memset(E, 0, sizeof *E);
    xz_arg_key(&E->a, "a"); xz_arg_key(&E->b, "b");
    if (need_p) {
        xz_arg_key(&E->p, "p");
        if (xz_cmp_i(&E->p, 3) <= 0 || !xz_isprime(&E->p)) xm_fail("p must be a prime above 3 (the short form y^2 = x^3 + a x + b needs characteristic > 3).");
        xc_norm(E, &E->a); xc_norm(E, &E->b);
        Xz D = {0}, t = {0}; xz_mulmod(&D, &E->a, &E->a, &E->p); xz_mulmod(&D, &D, &E->a, &E->p); xz_mul_i(&D, &D, 4);
        xz_mulmod(&t, &E->b, &E->b, &E->p); xz_mul_i(&t, &t, 27); xz_add(&D, &D, &t); xc_norm(E, &D);
        if (xz_is0(&D)) xm_fail("the curve is singular mod p (4a^3 + 27b^2 = 0 mod p): it is not an elliptic curve. Change a or b.");
    }
}
/* ponto em JSON: [x, y] ou "O" */
static void xc_point_arg(const XcE *E, const char *key, XmEl *P) {
    memset(P, 0, sizeof *P);
    XJ *j = xa(key);
    if (!j) xm_fail("missing %s: pass the point as [x, y] (or \"O\" for the point at infinity).", key);
    const char *t = xj_text(j);
    if (t && (!strcmp(t, "O") || !strcmp(t, "inf") || !strcmp(t, "0"))) { P->inf = 1; return; }
    if (j->t != XJ_ARR || j->n != 2) xm_fail("%s must be [x, y] (or \"O\").", key);
    xz_arg(&P->x, xj_text(j->v[0]) ? xj_text(j->v[0]) : "", key); xz_arg(&P->y, xj_text(j->v[1]) ? xj_text(j->v[1]) : "", key);
    xc_norm(E, &P->x); xc_norm(E, &P->y);
    if (!xc_on(E, P)) xm_fail("the point %s is not on the curve y^2 = x^3 + a x + b mod p.", key);
}
static void xc_put(const XmEl *P) { if (P->inf) { xm_ps("O (point at infinity)"); return; } xm_ps("("); xm_put_z(&P->x); xm_ps(", "); xm_put_z(&P->y); xm_ps(")"); }

static void xo_ec_add(void) {
    XcE E; xc_curve_args(&E, 1); XmEl P, Q, R = {{0}, {0}, 0}; xc_point_arg(&E, "P", &P); xc_point_arg(&E, "Q", &Q);
    xc_add(&E, &R, &P, &Q); xm_ps("P + Q = "); xc_put(&R); xm_ps("\n");
}
static void xo_ec_mul(void) {
    XcE E; xc_curve_args(&E, 1); XmEl P, R = {{0}, {0}, 0}; xc_point_arg(&E, "P", &P);
    Xz k = {0}; xz_arg_key(&k, "k");
    xc_mul(&E, &R, &P, &k); xm_ps("k*P = "); xc_put(&R); xm_ps("\n");
}
static void xo_ec_order(void) {
    XcE E; xc_curve_args(&E, 1);
    Xz N = {0}; xc_count(&E, &N);
    Xz t = {0}; xz_add_i(&t, &E.p, 1); xz_sub(&t, &t, &N);
    xm_ps("#E(F_p) = "); xm_put_z(&N); xm_ps("\ntrace of Frobenius t = p + 1 - #E = "); xm_put_z(&t); xm_ps("\n");
    XmFacs F; xz_factor_full(&N, &F, "the group order"); xm_ps("factored: "); xf_print(&F); xm_ps("\n");
    if (xz_is0(&t)) xm_ps("supersingular (t = 0)\n");
    if (F.n == 1 && F.f[0].e == 1) xm_ps("the order is prime: every point except O generates the group\n");
    XJ *pj = xa("P");
    if (pj) { XmEl P; xc_point_arg(&E, "P", &P); Xz o = {0}; if (P.inf) o = xz_of(1); else xc_order_from(&E, &P, &N, &o); xm_ps("order of P = "); xm_put_z(&o); xm_ps("\n"); }
}
static void xo_ec_dlog(void) {
    XcE E; xc_curve_args(&E, 1); XmEl P, Q; xc_point_arg(&E, "P", &P); xc_point_arg(&E, "Q", &Q);
    if (P.inf) xm_fail("P is the point at infinity: it generates nothing.");
    Xz N = {0}, o = {0};
    const char *nt = xa_str("n", NULL);
    if (nt) xz_arg(&N, nt, "n"); else xc_count(&E, &N);
    xc_order_from(&E, &P, &N, &o);
    XmFacs O; xz_factor_full(&o, &O, "the order of P");
    XmGrp G; memset(&G, 0, sizeof G); G.op = xg_ec_op; G.id = xg_ec_id; xz_copy(&G.mod, &E.p); xz_copy(&G.a, &E.a); xz_copy(&G.b, &E.b);
    Xz k = {0};
    xm_stage("Pohlig-Hellman on the curve", "The order of P has a large prime factor; that is the hard elliptic-curve discrete log problem.");
    if (!xg_dlog(&G, &P, &Q, &o, &O, &k)) { xm_ps("no solution: Q is not a multiple of P (order of P = "); xm_put_z(&o); xm_ps(")\n"); return; }
    xm_ps("k = "); xm_put_z(&k); xm_ps(" (k*P = Q; every solution is k + j*"); xm_put_z(&o); xm_ps(")\norder of P = "); xf_print(&O); xm_ps("\nmethod: Pohlig-Hellman, baby-step giant-step in each prime subgroup\n");
}
static void xo_ec_info(void) {
    const char *pt = xa_str("p", NULL);
    Xz a = {0}, b = {0}; xz_arg_key(&a, "a"); xz_arg_key(&b, "b");
    /* sobre Q: Delta = -16 (4 a^3 + 27 b^2), j = 1728 * 4a^3 / (4a^3 + 27b^2) */
    Xz a3 = {0}, b2 = {0}, D = {0};
    xz_pow(&a3, &a, 3); xz_mul_i(&a3, &a3, 4); xz_mul(&b2, &b, &b); xz_mul_i(&b2, &b2, 27); xz_add(&D, &a3, &b2);
    if (!pt) {
        xm_ps("curve y^2 = x^3 + a x + b over Q\n");
        if (xz_is0(&D)) { xm_ps("singular (4a^3 + 27b^2 = 0): not an elliptic curve\n"); return; }
        Xz Del = {0}; xz_mul_i(&Del, &D, -16); xm_ps("discriminant = -16(4a^3 + 27b^2) = "); xm_put_z(&Del); xm_ps("\n");
        Xq j = {{0}, {0}}; Xz num = {0}; xz_mul_i(&num, &a3, 1728); xq_set_z(&j, &num); Xq den = {{0}, {0}}; xq_set_z(&den, &D); xq_div(&j, &j, &den);
        char *js = xq_str(&j); xm_p("j-invariant = %s\n", js);
        XmFacs F; Xz ad = {0}; xz_abs(&ad, &Del); xz_factor_full(&ad, &F, "the discriminant"); xm_ps("primes of bad reduction (divide the discriminant): ");
        for (int i = 0; i < F.n; i++) { if (i) xm_ps(", "); xm_put_z(&F.f[i].p); } xm_ps("\n");
        return;
    }
    XcE E; xc_curve_args(&E, 1);
    Xz Dp = {0}; xz_mod(&Dp, &D, &E.p);
    Xz j = {0}, inv = {0}; xz_mul_i(&j, &a3, 1728); xz_mod(&j, &j, &E.p); xz_invmod(&inv, &Dp, &E.p); xz_mulmod(&j, &j, &inv, &E.p);
    xm_ps("curve y^2 = x^3 + a x + b over F_p, nonsingular\nj-invariant = "); xm_put_z(&j); xm_ps("\n");
}

/* ---- sobre Q: pontos racionais e torcao ---- */
typedef struct { Xq x, y; int inf; } XcQ;
static void xcq_add(const Xq *a, XcQ *r, const XcQ *P, const XcQ *Q) {
    if (P->inf) { *r = *Q; return; }
    if (Q->inf) { *r = *P; return; }
    Xq l = {{0}, {0}}, t = {{0}, {0}}, u = {{0}, {0}}, x3 = {{0}, {0}}, y3 = {{0}, {0}};
    if (xq_eq(&P->x, &Q->x)) {
        xq_add(&t, &P->y, &Q->y);
        if (xq_is0(&t)) { r->inf = 1; return; }
        xq_mul(&l, &P->x, &P->x); Xq three = xq_of(3); xq_mul(&l, &l, &three); xq_add(&l, &l, a);
        Xq two = xq_of(2); xq_mul(&u, &P->y, &two);
    } else { xq_sub(&l, &Q->y, &P->y); xq_sub(&u, &Q->x, &P->x); }
    xq_div(&l, &l, &u);
    xq_mul(&x3, &l, &l); xq_sub(&x3, &x3, &P->x); xq_sub(&x3, &x3, &Q->x);
    xq_sub(&y3, &P->x, &x3); xq_mul(&y3, &y3, &l); xq_sub(&y3, &y3, &P->y);
    r->x = x3; r->y = y3; r->inf = 0;
}
static void xcq_put(const XcQ *P) { if (P->inf) { xm_ps("O"); return; } char *x = xq_str(&P->x), *y = xq_str(&P->y); xm_p("(%s, %s)", x, y); }
static void xo_ec_torsion(void) {
    Xz a = {0}, b = {0}; xz_arg_key(&a, "a"); xz_arg_key(&b, "b");
    Xz a3 = {0}, b2 = {0}, D = {0}; xz_pow(&a3, &a, 3); xz_mul_i(&a3, &a3, 4); xz_mul(&b2, &b, &b); xz_mul_i(&b2, &b2, 27); xz_add(&D, &a3, &b2);
    if (xz_is0(&D)) xm_fail("the curve is singular (4a^3 + 27b^2 = 0).");
    /* Nagell-Lutz: ponto de torcao tem coordenadas inteiras e y = 0 ou y^2 | D */
    Xz ad = {0}; xz_abs(&ad, &D);
    XmFacs F; xz_factor_full(&ad, &F, "the discriminant");
    /* divisores y com y^2 | D */
    int nd = 1; for (int i = 0; i < F.n; i++) nd *= F.f[i].e / 2 + 1;
    if (nd > 20000) xm_fail("the discriminant has too many square divisors for this search.");
    Xz *ys = (Xz *)xm_alloc(sizeof(Xz) * (size_t)(nd + 1)); int ny = 0; ys[ny++] = xz_of(0);
    for (int c = 0; c < nd; c++) {
        int k = c; Xz y = xz_of(1);
        for (int i = 0; i < F.n; i++) { const int m = F.f[i].e / 2 + 1; for (int e = 0; e < k % m; e++) xz_mul(&y, &y, &F.f[i].p); k /= m; }
        ys[ny++] = y;
    }
    Xq aq = {{0}, {0}}; xq_set_z(&aq, &a);
    XcQ pts[64]; int np = 0; int ords[64];
    xm_stage("torsion search (Nagell-Lutz)", NULL);
    for (int i = 0; i < ny; i++) {
        /* x^3 + a x + (b - y^2) = 0 com x inteiro */
        XqP f = xqp_new(3); xq_set_i(&f.c[3], 1); xq_set_z(&f.c[1], &a); Xz c0 = {0}; xz_mul(&c0, &ys[i], &ys[i]); xz_sub(&c0, &b, &c0); xq_set_z(&f.c[0], &c0); xqp_trim(&f);
        Xq ct = {{0}, {0}}; XzFac fac[4]; const int nf = xqp_factor(&f, &ct, fac, 4);
        for (int k = 0; k < nf; k++) {
            if (fac[k].f.d != 1 || !xz_is1(&fac[k].f.c[1])) continue;
            for (int sg = 1; sg >= -1; sg -= 2) {
                if (sg < 0 && xz_is0(&ys[i])) break;
                XcQ P; memset(&P, 0, sizeof P); Xz xv = {0}; xz_neg(&xv, &fac[k].f.c[0]); xq_set_z(&P.x, &xv); xq_set_z(&P.y, &ys[i]); if (sg < 0) xq_neg(&P.y, &P.y);
                /* ordem finita? Mazur: <= 12; multiplos devem continuar inteiros */
                XcQ Q = P; int ord = 0;
                for (int m = 1; m <= 12; m++) {
                    if (Q.inf) { ord = m; break; }
                    if (!xq_isint(&Q.x) || !xq_isint(&Q.y)) break;
                    xcq_add(&aq, &Q, &Q, &P);
                }
                if (ord && np < 63) { pts[np] = P; ords[np] = ord; np++; }
            }
        }
    }
    const int total = np + 1;
    int n2 = 0, maxo = 1; for (int i = 0; i < np; i++) { if (ords[i] == 2) n2++; if (ords[i] > maxo) maxo = ords[i]; }
    xm_p("torsion subgroup of E(Q) has %d point%s: ", total, total == 1 ? "" : "s");
    if (n2 == 3) xm_p("Z/2 x Z/%d\n", total / 2); else if (total == 1) xm_ps("trivial\n"); else xm_p("Z/%d\n", total);
    xm_ps("points: O");
    for (int i = 0; i < np; i++) { xm_ps(", "); xcq_put(&pts[i]); xm_p(" [order %d]", ords[i]); }
    xm_ps("\n(Nagell-Lutz: torsion points have integer coordinates with y = 0 or y^2 | 4a^3 + 27b^2; Mazur: orders are at most 12)\n");
    (void)maxo;
}
static void xo_ec_add_q(void) {
    Xz a = {0}; xz_arg_key(&a, "a"); Xq aq = {{0}, {0}}; xq_set_z(&aq, &a);
    XcQ P[2]; const char *keys[2] = {"P", "Q"};
    for (int i = 0; i < 2; i++) {
        memset(&P[i], 0, sizeof P[i]);
        XJ *j = xa(keys[i]);
        if (!j || j->t != XJ_ARR || j->n != 2) xm_fail("%s must be [x, y] with rational coordinates.", keys[i]);
        xq_arg(&P[i].x, xj_text(j->v[0]) ? xj_text(j->v[0]) : "", keys[i]); xq_arg(&P[i].y, xj_text(j->v[1]) ? xj_text(j->v[1]) : "", keys[i]);
    }
    const long long k = xa_int("k", 1);
    XcQ R; memset(&R, 0, sizeof R);
    if (xa("Q")) { xcq_add(&aq, &R, &P[0], &P[1]); xm_ps("P + Q = "); xcq_put(&R); xm_ps("\n"); }
    (void)k;
}

#define XM_OPS_EC \
    {"ec_info", "elliptic curves", "a, b, p? (omit p for the curve over Q)", "discriminant, j-invariant, bad primes", xo_ec_info}, \
    {"ec_add", "elliptic curves", "a, b, p, P [x,y], Q [x,y]", "point addition over F_p", xo_ec_add}, \
    {"ec_mul", "elliptic curves", "a, b, p, P, k", "scalar multiple k*P over F_p", xo_ec_mul}, \
    {"ec_order", "elliptic curves", "a, b, p, P?", "number of points (Legendre sum or Shanks-Mestre, p up to ~2^80), trace, order of P", xo_ec_order}, \
    {"ec_dlog", "elliptic curves", "a, b, p, P, Q, n? (group order)", "k with k*P = Q (Pohlig-Hellman + BSGS)", xo_ec_dlog}, \
    {"ec_torsion", "elliptic curves", "a, b (integers, curve over Q)", "torsion subgroup of E(Q) (Nagell-Lutz + Mazur)", xo_ec_torsion}, \
    {"ec_add_q", "elliptic curves", "a, b, P, Q (rational points)", "point addition over Q", xo_ec_add_q},
#define XM_TESTS_EC \
    {"{\"op\":\"ec_order\",\"a\":1,\"b\":1,\"p\":23}", "#E(F_p) = 28"}, \
    {"{\"op\":\"ec_add\",\"a\":1,\"b\":1,\"p\":23,\"P\":[3,10],\"Q\":[9,7]}", "P + Q = (17, 20)"}, \
    {"{\"op\":\"ec_add\",\"a\":1,\"b\":1,\"p\":23,\"P\":[3,10],\"Q\":[3,10]}", "P + Q = (7, 12)"}, \
    {"{\"op\":\"ec_mul\",\"a\":0,\"b\":7,\"p\":\"2^256-2^32-977\",\"P\":[\"0x79BE667EF9DCBBAC55A06295CE870B07029BFCDB2DCE28D959F2815B16F81798\",\"0x483ADA7726A3C4655DA4FBFC0E1108A8FD17B448A68554199C47D08FFB10D4B8\"],\"k\":2}", "k*P = (89565891926547004231252920425935692360644145829622209833684329913297188986597, 12158399299693830322967808612713398636155367887041628176798871954788371653930)"}, \
    {"{\"op\":\"ec_mul\",\"a\":0,\"b\":7,\"p\":\"2^256-2^32-977\",\"P\":[\"0x79BE667EF9DCBBAC55A06295CE870B07029BFCDB2DCE28D959F2815B16F81798\",\"0x483ADA7726A3C4655DA4FBFC0E1108A8FD17B448A68554199C47D08FFB10D4B8\"],\"k\":\"0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141\"}", "k*P = O"}, \
    {"{\"op\":\"ec_order\",\"a\":2,\"b\":3,\"p\":1000003}", "#E(F_p) = 999708"}, \
    {"{\"op\":\"ec_order\",\"a\":2,\"b\":3,\"p\":1000000007}", "#E(F_p) = 1000004178"}, \
    {"{\"op\":\"ec_order\",\"a\":-3,\"b\":5,\"p\":\"10^15+37\"}", "#E(F_p) = 1000000039163200"}, \
    {"{\"op\":\"ec_order\",\"a\":0,\"b\":7,\"p\":\"2^61-1\"}", "#E(F_p) = 2305843011064986121"}, \
    {"{\"op\":\"ec_dlog\",\"a\":2,\"b\":3,\"p\":1000000007,\"P\":[3,6],\"Q\":[241443746,158625821]}", "k = 123456789"}, \
    {"{\"op\":\"ec_torsion\",\"a\":-1,\"b\":0}", "Z/2 x Z/2"}, \
    {"{\"op\":\"ec_torsion\",\"a\":0,\"b\":1}", "6 points: Z/6"}, \
    {"{\"op\":\"ec_torsion\",\"a\":0,\"b\":-2}", "trivial"}, \
    {"{\"op\":\"ec_torsion\",\"a\":-43,\"b\":166}", "Z/7"}, \
    {"{\"op\":\"ec_info\",\"a\":-1,\"b\":0}", "j-invariant = 1728"}, \
    {"{\"op\":\"ec_add_q\",\"a\":0,\"b\":-2,\"P\":[3,5],\"Q\":[3,5]}", "P + Q = (129/100, -383/1000)"},
