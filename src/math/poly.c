/* ---------- math/poly.c: polinomios em uma variavel ----------
 * XqP: coeficientes racionais exatos (c[0] e o termo constante; d = grau, -1 para o zero).
 * XzP: coeficientes inteiros (para Hensel e recombinacao). XpP: coeficientes em F_p com p < 2^62.
 * Fatoracao em F_p: parte livre de quadrados, graus distintos e Cantor-Zassenhaus (traco quando p = 2).
 * Fatoracao em Z[x] (e Q[x]): Yun para as multiplicidades, um primo bom, Hensel linear fator a fator ate p^k acima da cota de
 * Mignotte e recombinacao de Zassenhaus (subconjuntos por tamanho; exponencial no pior caso, protegido pelo prazo). */
typedef struct { Xq *c; int d; } XqP;
typedef struct { Xz *c; int d; } XzP;
typedef struct { uint64_t *c; int d; } XpP;

/* ================= Q[x] ================= */
static XqP xqp_new(int d) { XqP p; p.d = d; p.c = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(d + 1 > 0 ? d + 1 : 1)); for (int i = 0; i <= d; i++) xq_set_i(&p.c[i], 0); return p; }
static void xqp_free(XqP *p) { if (p->c) for (int i = 0; i <= p->d; i++) xq_free(&p->c[i]); xm_free(p->c); p->c = NULL; p->d = -1; }
static void xqp_trim(XqP *p) { while (p->d >= 0 && xq_is0(&p->c[p->d])) { xq_free(&p->c[p->d]); p->d--; } }
static XqP xqp_dup(const XqP *a) { XqP r = xqp_new(a->d); for (int i = 0; i <= a->d; i++) xq_copy(&r.c[i], &a->c[i]); return r; }
static void xqp_set(XqP *r, XqP *a) { if (r == a) return; xqp_free(r); *r = *a; a->c = NULL; a->d = -1; }
static XqP xqp_const(long long v) { XqP r = xqp_new(0); xq_set_i(&r.c[0], v); xqp_trim(&r); return r; }
static XqP xqp_x(void) { XqP r = xqp_new(1); xq_set_i(&r.c[1], 1); return r; }
static XqP xqp_add(const XqP *a, const XqP *b) {
    const int d = a->d > b->d ? a->d : b->d; XqP r = xqp_new(d);
    for (int i = 0; i <= d; i++) { if (i <= a->d && i <= b->d) xq_add(&r.c[i], &a->c[i], &b->c[i]); else if (i <= a->d) xq_copy(&r.c[i], &a->c[i]); else xq_copy(&r.c[i], &b->c[i]); }
    xqp_trim(&r); return r;
}
static XqP xqp_sub(const XqP *a, const XqP *b) {
    const int d = a->d > b->d ? a->d : b->d; XqP r = xqp_new(d);
    for (int i = 0; i <= d; i++) { if (i <= a->d && i <= b->d) xq_sub(&r.c[i], &a->c[i], &b->c[i]); else if (i <= a->d) xq_copy(&r.c[i], &a->c[i]); else xq_neg(&r.c[i], &b->c[i]); }
    xqp_trim(&r); return r;
}
static XqP xqp_mul(const XqP *a, const XqP *b) {
    if (a->d < 0 || b->d < 0) return xqp_new(-1);
    XqP r = xqp_new(a->d + b->d); Xq t = {{0}, {0}};
    for (int i = 0; i <= a->d; i++) { if (xq_is0(&a->c[i])) continue; for (int j = 0; j <= b->d; j++) { xq_mul(&t, &a->c[i], &b->c[j]); xq_add(&r.c[i + j], &r.c[i + j], &t); } xm_tick(); }
    xq_free(&t); xqp_trim(&r); return r;
}
static XqP xqp_scale(const XqP *a, const Xq *s) { XqP r = xqp_new(a->d); for (int i = 0; i <= a->d; i++) xq_mul(&r.c[i], &a->c[i], s); xqp_trim(&r); return r; }
static void xqp_divmod(XqP *q, XqP *r, const XqP *a, const XqP *b) {
    if (b->d < 0) xm_fail("polynomial division by zero.");
    XqP R = xqp_dup(a), Q = xqp_new(a->d - b->d >= 0 ? a->d - b->d : -1);
    Xq inv = {{0}, {0}}, t = {{0}, {0}}, u = {{0}, {0}}; xq_inv(&inv, &b->c[b->d]);
    while (R.d >= b->d) {
        const int k = R.d - b->d; xq_mul(&t, &R.c[R.d], &inv); xq_copy(&Q.c[k], &t);
        for (int i = 0; i <= b->d; i++) { xq_mul(&u, &t, &b->c[i]); xq_sub(&R.c[i + k], &R.c[i + k], &u); }
        xqp_trim(&R); xm_tick();
    }
    xqp_trim(&Q);
    if (q) xqp_set(q, &Q); else xqp_free(&Q);
    if (r) xqp_set(r, &R); else xqp_free(&R);
    xq_free(&inv); xq_free(&t); xq_free(&u);
}
static XqP xqp_monic(const XqP *a) { if (a->d < 0) return xqp_new(-1); Xq inv = {{0}, {0}}; xq_inv(&inv, &a->c[a->d]); XqP r = xqp_scale(a, &inv); xq_free(&inv); return r; }
static XqP xqp_gcd(const XqP *a, const XqP *b) {
    XqP x = xqp_dup(a), y = xqp_dup(b), r = {0, -1};
    while (y.d >= 0) { xqp_divmod(NULL, &r, &x, &y); xqp_free(&x); x = y; y = r; r.c = NULL; r.d = -1; }
    XqP m = xqp_monic(&x); xqp_free(&x); xqp_free(&y); return m;
}
/* g = gcd(a, b) monico = s a + t b */
static void xqp_egcd(XqP *g, XqP *s, XqP *t, const XqP *a, const XqP *b) {
    XqP r0 = xqp_dup(a), r1 = xqp_dup(b), s0 = xqp_const(1), s1 = xqp_new(-1), t0 = xqp_new(-1), t1 = xqp_const(1), q = {0, -1}, rr = {0, -1};
    while (r1.d >= 0) {
        xqp_divmod(&q, &rr, &r0, &r1);
        XqP ns = xqp_mul(&q, &s1), nt = xqp_mul(&q, &t1), s2 = xqp_sub(&s0, &ns), t2 = xqp_sub(&t0, &nt);
        xqp_free(&ns); xqp_free(&nt); xqp_free(&r0); r0 = r1; r1 = rr; rr.c = NULL; rr.d = -1;
        xqp_free(&s0); s0 = s1; s1 = s2; xqp_free(&t0); t0 = t1; t1 = t2;
    }
    if (r0.d >= 0) { Xq inv = {{0}, {0}}; xq_inv(&inv, &r0.c[r0.d]); XqP a1 = xqp_scale(&r0, &inv), a2 = xqp_scale(&s0, &inv), a3 = xqp_scale(&t0, &inv); xqp_set(&r0, &a1); xqp_set(&s0, &a2); xqp_set(&t0, &a3); xq_free(&inv); }
    if (g) xqp_set(g, &r0); else xqp_free(&r0);
    if (s) xqp_set(s, &s0); else xqp_free(&s0);
    if (t) xqp_set(t, &t0); else xqp_free(&t0);
    xqp_free(&r1); xqp_free(&s1); xqp_free(&t1); xqp_free(&q);
}
static XqP xqp_deriv(const XqP *a) {
    if (a->d <= 0) return xqp_new(-1);
    XqP r = xqp_new(a->d - 1); Xq k = {{0}, {0}};
    for (int i = 1; i <= a->d; i++) { xq_set_i(&k, i); xq_mul(&r.c[i - 1], &a->c[i], &k); }
    xq_free(&k); xqp_trim(&r); return r;
}
static char *xqp_str(const XqP *a, const char *v) {
    XmS s = {0};
    if (a->d < 0) return xm_strdup("0");
    int first = 1;
    for (int i = a->d; i >= 0; i--) {
        if (xq_is0(&a->c[i])) continue;
        Xq ab = {{0}, {0}}; xq_copy(&ab, &a->c[i]); const int neg = ab.n.s; ab.n.s = 0;
        if (first) { if (neg) xs_puts(&s, "-"); } else xs_puts(&s, neg ? " - " : " + ");
        const int one = xq_is1(&ab);
        if (!one || i == 0) { char *c = xq_str(&ab); const int paren = !xq_isint(&ab) && i > 0; if (paren) xs_puts(&s, "("); xs_puts(&s, c); if (paren) xs_puts(&s, ")"); xm_free(c); if (i > 0) xs_puts(&s, "*"); }
        if (i >= 1) xs_puts(&s, v);
        if (i >= 2) xs_printf(&s, "^%d", i);
        xq_free(&ab); first = 0;
    }
    return s.p;
}
/* resultante (algoritmo de Euclides exato em Q) */
static void xqp_resultant(Xq *res, const XqP *a0, const XqP *b0) {
    if (a0->d < 0 || b0->d < 0) { xq_set_i(res, 0); return; }
    XqP a = xqp_dup(a0), b = xqp_dup(b0), r = {0, -1};
    Xq acc = xq_of(1), t = {{0}, {0}};
    for (;;) {
        if (b.d == 0) { xq_pow(&t, &b.c[0], a.d); xq_mul(&acc, &acc, &t); break; }
        xqp_divmod(NULL, &r, &a, &b);
        if (r.d < 0) { xq_set_i(&acc, 0); break; }
        if ((a.d & 1) && (b.d & 1)) xq_neg(&acc, &acc);
        xq_pow(&t, &b.c[b.d], a.d - r.d); xq_mul(&acc, &acc, &t);
        xqp_free(&a); a = b; b = r; r.c = NULL; r.d = -1;
    }
    xq_free(res); *res = acc; xq_free(&t); xqp_free(&a); xqp_free(&b); xqp_free(&r);
}
static void xqp_discriminant(Xq *disc, const XqP *f) {
    XqP fd = xqp_deriv(f); Xq r = {{0}, {0}};
    xqp_resultant(&r, f, &fd);
    xq_div(&r, &r, &f->c[f->d]);
    const long n = f->d; if (((n * (n - 1)) / 2) & 1) xq_neg(&r, &r);
    xq_free(disc); *disc = r; xqp_free(&fd);
}
/* decomposicao livre de quadrados (Yun): f = c * prod a_i^i; out[i-1] = a_i monico (grau 0 quando nao ha fator dessa multiplicidade) */
static int xqp_squarefree(const XqP *f, XqP *out, int maxn) {
    XqP fd = xqp_deriv(f), a0 = xqp_gcd(f, &fd), b = {0, -1}, c = {0, -1}, d = {0, -1};
    xqp_divmod(&b, NULL, f, &a0); xqp_divmod(&c, NULL, &fd, &a0);
    XqP bd = xqp_deriv(&b); d = xqp_sub(&c, &bd); xqp_free(&bd);
    int n = 0;
    while (b.d > 0 && n < maxn) {
        XqP a = xqp_gcd(&b, &d);
        out[n++] = a;
        XqP nb = {0, -1}, nc = {0, -1};
        xqp_divmod(&nb, NULL, &b, &a); xqp_divmod(&nc, NULL, &d, &a);
        xqp_free(&b); b = nb; xqp_free(&c); c = nc;
        bd = xqp_deriv(&b); xqp_free(&d); d = xqp_sub(&c, &bd); xqp_free(&bd);
        xm_tick();
    }
    xqp_free(&fd); xqp_free(&a0); xqp_free(&b); xqp_free(&c); xqp_free(&d);
    return n;
}

/* ================= Z[x] ================= */
static XzP xzp_new(int d) { XzP p; p.d = d; p.c = (Xz *)xm_alloc(sizeof(Xz) * (size_t)(d + 1 > 0 ? d + 1 : 1)); return p; }
static void xzp_free(XzP *p) { if (p->c) for (int i = 0; i <= p->d; i++) xz_free(&p->c[i]); xm_free(p->c); p->c = NULL; p->d = -1; }
static void xzp_trim(XzP *p) { while (p->d >= 0 && xz_is0(&p->c[p->d])) { xz_free(&p->c[p->d]); p->d--; } }
static XzP xzp_dup(const XzP *a) { XzP r = xzp_new(a->d); for (int i = 0; i <= a->d; i++) xz_copy(&r.c[i], &a->c[i]); return r; }
static void xzp_set(XzP *r, XzP *a) { if (r == a) return; xzp_free(r); *r = *a; a->c = NULL; a->d = -1; }
static XzP xzp_mul(const XzP *a, const XzP *b) {
    if (a->d < 0 || b->d < 0) return xzp_new(-1);
    XzP r = xzp_new(a->d + b->d); Xz t = {0};
    for (int i = 0; i <= a->d; i++) { if (xz_is0(&a->c[i])) continue; for (int j = 0; j <= b->d; j++) { xz_mul(&t, &a->c[i], &b->c[j]); xz_add(&r.c[i + j], &r.c[i + j], &t); } xm_tick(); }
    xz_free(&t); xzp_trim(&r); return r;
}
static XzP xzp_sub(const XzP *a, const XzP *b) {
    const int d = a->d > b->d ? a->d : b->d; XzP r = xzp_new(d);
    for (int i = 0; i <= d; i++) { if (i <= a->d && i <= b->d) xz_sub(&r.c[i], &a->c[i], &b->c[i]); else if (i <= a->d) xz_copy(&r.c[i], &a->c[i]); else xz_neg(&r.c[i], &b->c[i]); }
    xzp_trim(&r); return r;
}
static void xzp_modm(XzP *a, const Xz *m) { for (int i = 0; i <= a->d; i++) xz_mod(&a->c[i], &a->c[i], m); xzp_trim(a); }
/* representante simetrico em (-m/2, m/2] */
static void xzp_symm(XzP *a, const Xz *m) {
    Xz h = {0}; xz_shr(&h, m, 1);
    for (int i = 0; i <= a->d; i++) { xz_mod(&a->c[i], &a->c[i], m); if (xz_cmp(&a->c[i], &h) > 0) xz_sub(&a->c[i], &a->c[i], m); }
    xz_free(&h); xzp_trim(a);
}
static void xzp_content(Xz *g, const XzP *a) { xz_zero(g); for (int i = 0; i <= a->d; i++) { xz_gcd(g, g, &a->c[i]); if (xz_is1(g)) break; } }
static void xzp_primpart(XzP *a) {
    Xz g = {0}; xzp_content(&g, a);
    if (!xz_is0(&g) && !xz_is1(&g)) for (int i = 0; i <= a->d; i++) xz_div(&a->c[i], &a->c[i], &g);
    if (a->d >= 0 && a->c[a->d].s) for (int i = 0; i <= a->d; i++) xz_neg(&a->c[i], &a->c[i]);
    xz_free(&g);
}
/* divisao exata em Z[x]: 1 e o quociente se b divide a */
static int xzp_divides(const XzP *b, const XzP *a, XzP *q) {
    if (b->d < 0) return 0;
    if (a->d < b->d) { if (a->d < 0) { if (q) { xzp_free(q); *q = xzp_new(-1); } return 1; } return 0; }
    XzP R = xzp_dup(a), Q = xzp_new(a->d - b->d); Xz t = {0}, r = {0}, u = {0}; int ok = 1;
    while (R.d >= b->d) {
        xz_tdivmod(&t, &r, &R.c[R.d], &b->c[b->d]);
        if (!xz_is0(&r)) { ok = 0; break; }
        const int k = R.d - b->d; xz_copy(&Q.c[k], &t);
        for (int i = 0; i <= b->d; i++) { xz_mul(&u, &t, &b->c[i]); xz_sub(&R.c[i + k], &R.c[i + k], &u); }
        xzp_trim(&R); xm_tick();
    }
    if (ok && R.d >= 0) ok = 0;
    if (ok && q) { xzp_trim(&Q); xzp_set(q, &Q); } else xzp_free(&Q);
    xzp_free(&R); xz_free(&t); xz_free(&r); xz_free(&u);
    return ok;
}
static XzP xzp_from_q(const XqP *a) {
    Xz l = xz_of(1); for (int i = 0; i <= a->d; i++) xz_lcm(&l, &l, &a->c[i].d);
    XzP r = xzp_new(a->d); Xz t = {0};
    for (int i = 0; i <= a->d; i++) { xz_div(&t, &l, &a->c[i].d); xz_mul(&r.c[i], &a->c[i].n, &t); }
    xz_free(&t); xz_free(&l); xzp_trim(&r); xzp_primpart(&r); return r;
}
static XqP xqp_from_z(const XzP *a) { XqP r = xqp_new(a->d); for (int i = 0; i <= a->d; i++) xq_set_z(&r.c[i], &a->c[i]); xqp_trim(&r); return r; }

/* ================= F_p[x] ================= */
static uint64_t g_xp;      /* o primo das operacoes em F_p (definido por quem chama) */
static inline uint64_t xp_add(uint64_t a, uint64_t b) { uint64_t s = a + b; return s >= g_xp ? s - g_xp : s; }
static inline uint64_t xp_sub(uint64_t a, uint64_t b) { return a >= b ? a - b : a + g_xp - b; }
static inline uint64_t xp_mul(uint64_t a, uint64_t b) { return (uint64_t)((unsigned __int128)a * b % g_xp); }
static uint64_t xp_inv(uint64_t a) {
    if (!a) xm_fail("internal: inverse of 0 in F_p.");
    uint64_t r = g_xp, nr = a; __int128 T = 0, NT = 1;
    while (nr) { uint64_t q = r / nr; __int128 tmp = T - (__int128)q * NT; T = NT; NT = tmp; uint64_t tr = r - q * nr; r = nr; nr = tr; }
    if (r != 1) xm_fail("internal: not invertible mod p.");
    if (T < 0) T += g_xp;
    return (uint64_t)T;
}
static XpP xpp_new(int d) { XpP p; p.d = d; p.c = (uint64_t *)xm_alloc(sizeof(uint64_t) * (size_t)(d + 1 > 0 ? d + 1 : 1)); return p; }
static void xpp_free(XpP *p) { xm_free(p->c); p->c = NULL; p->d = -1; }
static void xpp_trim(XpP *p) { while (p->d >= 0 && !p->c[p->d]) p->d--; }
static XpP xpp_dup(const XpP *a) { XpP r = xpp_new(a->d); if (a->d >= 0) memcpy(r.c, a->c, sizeof(uint64_t) * (size_t)(a->d + 1)); return r; }
static void xpp_set(XpP *r, XpP *a) { if (r == a) return; xpp_free(r); *r = *a; a->c = NULL; a->d = -1; }
static XpP xpp_const(uint64_t v) { XpP r = xpp_new(0); r.c[0] = v % g_xp; xpp_trim(&r); return r; }
static XpP xpp_x(void) { XpP r = xpp_new(1); r.c[0] = 0; r.c[1] = 1 % g_xp; xpp_trim(&r); return r; }
static int xpp_eq(const XpP *a, const XpP *b) { if (a->d != b->d) return 0; for (int i = 0; i <= a->d; i++) if (a->c[i] != b->c[i]) return 0; return 1; }
static XpP xpp_add(const XpP *a, const XpP *b) { const int d = a->d > b->d ? a->d : b->d; XpP r = xpp_new(d); for (int i = 0; i <= d; i++) r.c[i] = xp_add(i <= a->d ? a->c[i] : 0, i <= b->d ? b->c[i] : 0); xpp_trim(&r); return r; }
static XpP xpp_sub(const XpP *a, const XpP *b) { const int d = a->d > b->d ? a->d : b->d; XpP r = xpp_new(d); for (int i = 0; i <= d; i++) r.c[i] = xp_sub(i <= a->d ? a->c[i] : 0, i <= b->d ? b->c[i] : 0); xpp_trim(&r); return r; }
static XpP xpp_mul(const XpP *a, const XpP *b) {
    if (a->d < 0 || b->d < 0) return xpp_new(-1);
    XpP r = xpp_new(a->d + b->d);
    if (g_xp < (1ull << 31)) {
        for (int k = 0; k <= r.d; k++) {
            unsigned __int128 acc = 0; const int i0 = k - b->d > 0 ? k - b->d : 0, i1 = k < a->d ? k : a->d;
            for (int i = i0; i <= i1; i++) acc += (unsigned __int128)a->c[i] * b->c[k - i];
            r.c[k] = (uint64_t)(acc % g_xp);
        }
    } else { memset(r.c, 0, sizeof(uint64_t) * (size_t)(r.d + 1)); for (int i = 0; i <= a->d; i++) for (int j = 0; j <= b->d; j++) r.c[i + j] = xp_add(r.c[i + j], xp_mul(a->c[i], b->c[j])); }
    xm_tick(); xpp_trim(&r); return r;
}
static XpP xpp_scale(const XpP *a, uint64_t s) { XpP r = xpp_new(a->d); for (int i = 0; i <= a->d; i++) r.c[i] = xp_mul(a->c[i], s); xpp_trim(&r); return r; }
static void xpp_divmod(XpP *q, XpP *r, const XpP *a, const XpP *b) {
    if (b->d < 0) xm_fail("internal: division by zero polynomial in F_p.");
    XpP R = xpp_dup(a), Q = xpp_new(a->d - b->d >= 0 ? a->d - b->d : -1);
    if (Q.d >= 0) memset(Q.c, 0, sizeof(uint64_t) * (size_t)(Q.d + 1));
    const uint64_t inv = xp_inv(b->c[b->d]);
    while (R.d >= b->d) {
        const int k = R.d - b->d; const uint64_t t = xp_mul(R.c[R.d], inv); Q.c[k] = t;
        for (int i = 0; i <= b->d; i++) R.c[i + k] = xp_sub(R.c[i + k], xp_mul(t, b->c[i]));
        xpp_trim(&R);
    }
    xpp_trim(&Q);
    if (q) xpp_set(q, &Q); else xpp_free(&Q);
    if (r) xpp_set(r, &R); else xpp_free(&R);
}
static XpP xpp_mod(const XpP *a, const XpP *m) { XpP r = {0, -1}; xpp_divmod(NULL, &r, a, m); return r; }
static XpP xpp_mulmod(const XpP *a, const XpP *b, const XpP *m) { XpP t = xpp_mul(a, b); XpP r = xpp_mod(&t, m); xpp_free(&t); return r; }
static XpP xpp_monic(const XpP *a) { if (a->d < 0) return xpp_new(-1); return xpp_scale(a, xp_inv(a->c[a->d])); }
static XpP xpp_gcd(const XpP *a, const XpP *b) {
    XpP x = xpp_dup(a), y = xpp_dup(b), r = {0, -1};
    while (y.d >= 0) { xpp_divmod(NULL, &r, &x, &y); xpp_free(&x); x = y; y = r; r.c = NULL; r.d = -1; }
    XpP m = xpp_monic(&x); xpp_free(&x); xpp_free(&y); return m;
}
static void xpp_egcd(XpP *g, XpP *s, XpP *t, const XpP *a, const XpP *b) {
    XpP r0 = xpp_dup(a), r1 = xpp_dup(b), s0 = xpp_const(1), s1 = xpp_new(-1), t0 = xpp_new(-1), t1 = xpp_const(1), q = {0, -1}, rr = {0, -1};
    while (r1.d >= 0) {
        xpp_divmod(&q, &rr, &r0, &r1);
        XpP a1 = xpp_mul(&q, &s1), a2 = xpp_mul(&q, &t1), s2 = xpp_sub(&s0, &a1), t2 = xpp_sub(&t0, &a2);
        xpp_free(&a1); xpp_free(&a2); xpp_free(&r0); r0 = r1; r1 = rr; rr.c = NULL; rr.d = -1;
        xpp_free(&s0); s0 = s1; s1 = s2; xpp_free(&t0); t0 = t1; t1 = t2;
    }
    if (r0.d >= 0) { const uint64_t inv = xp_inv(r0.c[r0.d]); XpP a1 = xpp_scale(&r0, inv), a2 = xpp_scale(&s0, inv), a3 = xpp_scale(&t0, inv); xpp_set(&r0, &a1); xpp_set(&s0, &a2); xpp_set(&t0, &a3); }
    if (g) xpp_set(g, &r0); else xpp_free(&r0);
    if (s) xpp_set(s, &s0); else xpp_free(&s0);
    if (t) xpp_set(t, &t0); else xpp_free(&t0);
    xpp_free(&r1); xpp_free(&s1); xpp_free(&t1); xpp_free(&q);
}
/* base^e mod m, e inteiro grande */
static XpP xpp_powmod(const XpP *base, const Xz *e, const XpP *m) {
    XpP r = xpp_const(1), b = xpp_mod(base, m);
    const int nb = xz_bits(e);
    for (int i = nb - 1; i >= 0; i--) {
        XpP t = xpp_mulmod(&r, &r, m); xpp_set(&r, &t);
        if (xz_bit(e, i)) { t = xpp_mulmod(&r, &b, m); xpp_set(&r, &t); }
        xm_tick();
    }
    xpp_free(&b); return r;
}
static XpP xpp_deriv(const XpP *a) { if (a->d <= 0) return xpp_new(-1); XpP r = xpp_new(a->d - 1); for (int i = 1; i <= a->d; i++) r.c[i - 1] = xp_mul(a->c[i], (uint64_t)i % g_xp); xpp_trim(&r); return r; }
static char *xpp_str(const XpP *a, const char *v) {
    XmS s = {0}; if (a->d < 0) return xm_strdup("0");
    int first = 1;
    for (int i = a->d; i >= 0; i--) {
        if (!a->c[i]) continue;
        if (!first) xs_puts(&s, " + ");
        if (a->c[i] != 1 || i == 0) { xs_printf(&s, "%llu", (unsigned long long)a->c[i]); if (i) xs_puts(&s, "*"); }
        if (i >= 1) xs_puts(&s, v);
        if (i >= 2) xs_printf(&s, "^%d", i);
        first = 0;
    }
    return s.p;
}
static XpP xpp_from_z(const XzP *a) { XpP r = xpp_new(a->d); Xz m = {0}, t = {0}; xz_set_u64(&m, g_xp); for (int i = 0; i <= a->d; i++) { xz_mod(&t, &a->c[i], &m); r.c[i] = xz_get_u64(&t); } xz_free(&m); xz_free(&t); xpp_trim(&r); return r; }
static XzP xzp_from_p(const XpP *a) { XzP r = xzp_new(a->d); for (int i = 0; i <= a->d; i++) xz_set_u64(&r.c[i], a->c[i]); xzp_trim(&r); return r; }

/* ---- fatoracao em F_p ---- */
typedef struct { XpP f; int e; } XpFac;
/* graus distintos: f monico livre de quadrados; parts[i] = produto dos fatores de grau degs[i] */
static int xpp_ddf(const XpP *f, XpP *parts, int *degs, int maxn) {
    XpP h = xpp_x(), g = xpp_dup(f), x = xpp_x(); Xz P = {0}; xz_set_u64(&P, g_xp);
    int n = 0;
    for (int d = 1; 2 * d <= g.d && n < maxn; d++) {
        XpP t = xpp_powmod(&h, &P, &g); xpp_set(&h, &t);
        XpP hx = xpp_sub(&h, &x), gg = xpp_gcd(&g, &hx); xpp_free(&hx);
        if (gg.d > 0) {
            parts[n] = gg; degs[n] = d; n++;
            XpP q = {0, -1}; xpp_divmod(&q, NULL, &g, &parts[n - 1]); xpp_set(&g, &q);
            XpP hm = xpp_mod(&h, &g); xpp_set(&h, &hm);
        } else xpp_free(&gg);
        xm_tick();
    }
    if (g.d > 0 && n < maxn) { parts[n] = xpp_monic(&g); degs[n] = g.d; n++; }
    xpp_free(&h); xpp_free(&g); xpp_free(&x); xz_free(&P);
    return n;
}
/* graus iguais (Cantor-Zassenhaus): f produto de fatores de grau d */
static int xpp_edf(const XpP *f, int d, XpP *out, int maxn) {
    if (maxn <= 0) return 0;
    if (f->d == d) { out[0] = xpp_monic(f); return 1; }
    if (f->d <= 0) return 0;
    Xz e = {0}, P = {0}; xz_set_u64(&P, g_xp);
    if (g_xp != 2) { xz_pow(&e, &P, (unsigned)d); xz_add_i(&e, &e, -1); xz_shr(&e, &e, 1); }
    XpP g = {0, -1};
    for (int tries = 0; tries < 4000; tries++) {
        XpP a = xpp_new(f->d - 1);
        for (int i = 0; i <= a.d; i++) a.c[i] = xm_rand() % g_xp;
        xpp_trim(&a);
        if (a.d <= 0) { xpp_free(&a); continue; }
        XpP b;
        if (g_xp == 2) {      /* traco: a + a^2 + ... + a^(2^(d-1)) */
            b = xpp_dup(&a); XpP c = xpp_dup(&a);
            for (int i = 1; i < d; i++) { XpP c2 = xpp_mulmod(&c, &c, f); xpp_set(&c, &c2); XpP s = xpp_add(&b, &c); xpp_set(&b, &s); }
            xpp_free(&c);
        } else {
            b = xpp_powmod(&a, &e, f);
            XpP one = xpp_const(1), s = xpp_sub(&b, &one); xpp_set(&b, &s); xpp_free(&one);
        }
        g = xpp_gcd(f, &b); xpp_free(&a); xpp_free(&b);
        if (g.d > 0 && g.d < f->d) break;
        xpp_free(&g); xm_tick();
    }
    xz_free(&e); xz_free(&P);
    if (g.d <= 0) xm_fail("internal: equal-degree splitting did not converge.");
    XpP h = {0, -1}; xpp_divmod(&h, NULL, f, &g);
    int n = xpp_edf(&g, d, out, maxn);
    n += xpp_edf(&h, d, out + n, maxn - n);
    xpp_free(&g); xpp_free(&h);
    return n;
}
/* raiz p-esima de g (g' = 0): em F_p, a^(1/p) = a */
static XpP xpp_proot(const XpP *g) { XpP h = xpp_new(g->d / (int)g_xp); for (int i = 0; i <= h.d; i++) h.c[i] = g->c[i * (int)g_xp]; xpp_trim(&h); return h; }
/* f -> fatores monicos irredutiveis com multiplicidade; devolve o coeficiente lider em *lc */
static int xpp_factor(const XpP *f0, XpFac *out, int maxn, uint64_t *lc) {
    if (f0->d < 0) return 0;
    *lc = f0->c[f0->d];
    struct { XpP g; int mult; } st[64]; int ns = 0, n = 0;
    st[ns].g = xpp_monic(f0); st[ns].mult = 1; ns++;
    while (ns) {
        ns--; XpP g = st[ns].g; const int mult = st[ns].mult;
        if (g.d <= 0) { xpp_free(&g); continue; }
        XpP gd = xpp_deriv(&g);
        if (gd.d < 0) { if (ns < 64) { st[ns].g = xpp_proot(&g); st[ns].mult = mult * (int)g_xp; ns++; } xpp_free(&g); xpp_free(&gd); continue; }
        XpP c = xpp_gcd(&g, &gd), w = {0, -1}; xpp_divmod(&w, NULL, &g, &c);
        for (int i = 1; w.d > 0; i++) {
            XpP y = xpp_gcd(&w, &c), z = {0, -1}; xpp_divmod(&z, NULL, &w, &y);
            if (z.d > 0) {
                XpP parts[64]; int degs[64]; const int np = xpp_ddf(&z, parts, degs, 64);
                for (int k = 0; k < np; k++) {
                    XpP irr[256]; const int ni = xpp_edf(&parts[k], degs[k], irr, 256);
                    for (int j = 0; j < ni; j++) { if (n < maxn) { out[n].f = irr[j]; out[n].e = i * mult; n++; } else xpp_free(&irr[j]); }
                    xpp_free(&parts[k]);
                }
            }
            xpp_free(&z); xpp_free(&w); w = y;
            XpP cq = {0, -1}; xpp_divmod(&cq, NULL, &c, &y); xpp_set(&c, &cq);
            xm_tick();
        }
        xpp_free(&w);
        if (c.d > 0 && ns < 64) { st[ns].g = xpp_proot(&c); st[ns].mult = mult * (int)g_xp; ns++; }
        xpp_free(&c); xpp_free(&g); xpp_free(&gd);
    }
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (xpp_eq(&out[i].f, &out[j].f)) { out[i].e += out[j].e; xpp_free(&out[j].f); out[j] = out[--n]; j--; }
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
        int sw = out[j].f.d < out[i].f.d;
        if (out[j].f.d == out[i].f.d) for (int k = out[i].f.d; k >= 0; k--) if (out[j].f.c[k] != out[i].f.c[k]) { sw = out[j].f.c[k] < out[i].f.c[k]; break; }
        if (sw) { XpFac t = out[i]; out[i] = out[j]; out[j] = t; }
    }
    return n;
}
/* teste de irredutibilidade de Rabin */
static int xpp_irreducible(const XpP *f0) {
    if (f0->d < 1) return 0;
    if (f0->d == 1) return 1;
    XpP f = xpp_monic(f0); const int n = f.d;
    Xz P = {0}, e = {0}; xz_set_u64(&P, g_xp);
    XpP x = xpp_x();
    int ok = 1;
    for (int q = 2; q <= n && ok; q++) {
        if (n % q) continue;
        int isp = 1; for (int k = 2; k * k <= q; k++) if (q % k == 0) isp = 0;
        if (!isp) continue;
        xz_pow(&e, &P, (unsigned)(n / q));
        XpP h = xpp_powmod(&x, &e, &f), hx = xpp_sub(&h, &x), g = xpp_gcd(&f, &hx);
        if (g.d != 0) ok = 0;
        xpp_free(&h); xpp_free(&hx); xpp_free(&g);
    }
    if (ok) {
        xz_pow(&e, &P, (unsigned)n);
        XpP h = xpp_powmod(&x, &e, &f), hx = xpp_sub(&h, &x), r = xpp_mod(&hx, &f);
        if (r.d >= 0) ok = 0;
        xpp_free(&h); xpp_free(&hx); xpp_free(&r);
    }
    xpp_free(&x); xpp_free(&f); xz_free(&P); xz_free(&e);
    return ok;
}
/* x tem ordem p^n - 1 modulo f? (polinomio primitivo) */
static int xpp_primitive(const XpP *f) {
    if (!xpp_irreducible(f)) return 0;
    Xz P = {0}, N = {0}, t = {0}; xz_set_u64(&P, g_xp); xz_pow(&N, &P, (unsigned)f->d); xz_add_i(&N, &N, -1);
    XmFacs F; xz_factor_full(&N, &F, "the primitivity test");
    XpP x = xpp_x(); int ok = 1;
    for (int i = 0; i < F.n && ok; i++) { xz_div(&t, &N, &F.f[i].p); XpP h = xpp_powmod(&x, &t, f); if (h.d == 0 && h.c[0] == 1) ok = 0; xpp_free(&h); }
    xf_free(&F); xpp_free(&x); xz_free(&P); xz_free(&N); xz_free(&t);
    return ok;
}
/* primeiro polinomio monico irredutivel (ou primitivo) de grau n, em ordem dos coeficientes */
static XpP xpp_find_irreducible(int n, int primitive) {
    XpP f = xpp_new(n); memset(f.c, 0, sizeof(uint64_t) * (size_t)(n + 1)); f.c[n] = 1;
    for (;;) {
        int k = 0;
        for (; k < n; k++) { f.c[k]++; if (f.c[k] < g_xp) break; f.c[k] = 0; }
        if (k == n) xm_fail("no irreducible polynomial found (internal).");
        if (!f.c[0]) continue;
        if (primitive ? xpp_primitive(&f) : xpp_irreducible(&f)) return f;
        xm_tick();
    }
}

/* ---- Hensel e Zassenhaus ---- */
/* levanta f = g*h (mod p) para mod p^k; f monico mod p^k, g e h monicos com coeficientes em [0,p) */
static void xm_hensel2(const XzP *f, const XpP *g0, const XpP *h0, int k, XzP *G, XzP *H) {
    XpP s = {0, -1}, t = {0, -1}, gg = {0, -1};
    xpp_egcd(&gg, &s, &t, g0, h0);
    if (gg.d != 0) xm_fail("internal: Hensel factors not coprime.");
    *G = xzp_from_p(g0); *H = xzp_from_p(h0);
    Xz pj = {0}, pj1 = {0}, P = {0}, u = {0}; xz_set_u64(&P, g_xp); xz_copy(&pj, &P);
    for (int j = 1; j < k; j++) {
        xz_mul(&pj1, &pj, &P);
        XzP gh = xzp_mul(G, H), e = xzp_sub(f, &gh); xzp_free(&gh);
        xzp_modm(&e, &pj1);
        for (int i = 0; i <= e.d; i++) xz_div(&e.c[i], &e.c[i], &pj);
        XpP c = xpp_from_z(&e); xzp_free(&e);
        XpP tc = xpp_mul(&t, &c), tau = xpp_mod(&tc, g0), sc = xpp_mul(&s, &c), sig = xpp_mod(&sc, h0);
        for (int i = 0; i <= tau.d; i++) { xz_set_u64(&u, tau.c[i]); xz_mul(&u, &u, &pj); xz_add(&G->c[i], &G->c[i], &u); }
        for (int i = 0; i <= sig.d; i++) { xz_set_u64(&u, sig.c[i]); xz_mul(&u, &u, &pj); xz_add(&H->c[i], &H->c[i], &u); }
        xpp_free(&c); xpp_free(&tc); xpp_free(&tau); xpp_free(&sc); xpp_free(&sig);
        xz_copy(&pj, &pj1);
        xm_tick();
    }
    xpp_free(&s); xpp_free(&t); xpp_free(&gg); xz_free(&pj); xz_free(&pj1); xz_free(&P); xz_free(&u);
}
/* fatores irredutiveis em Z[x] de f primitivo e livre de quadrados; devolve quantos */
static int xzp_factor_sqfree(const XzP *f0, XzP *out, int maxn) {
    if (f0->d <= 1) { out[0] = xzp_dup(f0); return 1; }
    xm_primes_init();
    uint64_t bestp = 0; int bestr = 1 << 30;
    const uint64_t save = g_xp;
    for (int i = 1, tried = 0; i < g_xm_npr && tried < 6; i++) {
        g_xp = g_xm_pr[i];
        if (xz_mod_u32(&f0->c[f0->d], (uint32_t)g_xp) == 0) continue;
        XpP fp = xpp_from_z(f0), fd = xpp_deriv(&fp), g = xpp_gcd(&fp, &fd);
        const int sq = g.d == 0 && fp.d == f0->d;
        xpp_free(&fd); xpp_free(&g);
        if (sq) {
            XpP fm = xpp_monic(&fp), parts[64]; int degs[64]; const int np = xpp_ddf(&fm, parts, degs, 64); int r = 0;
            for (int k = 0; k < np; k++) { r += parts[k].d / degs[k]; xpp_free(&parts[k]); }
            xpp_free(&fm);
            if (r < bestr) { bestr = r; bestp = g_xp; }
            tried++;
            if (r == 1) { xpp_free(&fp); break; }
        }
        xpp_free(&fp);
    }
    if (!bestp) xm_fail("internal: no good prime for factoring.");
    if (bestr == 1) { g_xp = save; out[0] = xzp_dup(f0); return 1; }
    g_xp = bestp;
    XpP fp = xpp_from_z(f0); XpFac *pf = (XpFac *)xm_alloc(sizeof(XpFac) * 256); uint64_t lcp; const int r = xpp_factor(&fp, pf, 256, &lcp); xpp_free(&fp);
    /* cota de Mignotte para os coeficientes de um fator, vezes lc: B = |lc| * 2^(n+1) * ||f||_2 */
    Xz norm = xz_of(0), t = {0}, B = {0}, pk = xz_of(1), P = {0};
    for (int i = 0; i <= f0->d; i++) { xz_sqr(&t, &f0->c[i]); xz_add(&norm, &norm, &t); }
    xz_sqrt(&norm, &norm); xz_add_i(&norm, &norm, 1);
    xz_abs(&B, &f0->c[f0->d]); xz_mul(&B, &B, &norm); xz_shl(&B, &B, f0->d + 1);
    xz_set_u64(&P, g_xp);
    int k = 0; while (xz_cmp(&pk, &B) <= 0) { xz_mul(&pk, &pk, &P); k++; }
    XzP F = xzp_dup(f0); Xz li = {0};
    if (!xz_invmod(&li, &f0->c[f0->d], &pk)) xm_fail("internal: leading coefficient not invertible.");
    for (int i = 0; i <= F.d; i++) xz_mulmod(&F.c[i], &F.c[i], &li, &pk);
    XzP *L = (XzP *)xm_alloc(sizeof(XzP) * (size_t)r);
    XzP cur = xzp_dup(&F);
    for (int i = 0; i < r; i++) {
        if (i == r - 1) { L[i] = cur; cur.c = NULL; cur.d = -1; break; }
        XpP rest = xpp_const(1);
        for (int j = i + 1; j < r; j++) { XpP m = xpp_mul(&rest, &pf[j].f); xpp_set(&rest, &m); }
        XzP G, H; xm_hensel2(&cur, &pf[i].f, &rest, k, &G, &H);
        xzp_modm(&G, &pk); xzp_modm(&H, &pk);
        L[i] = G; xzp_free(&cur); cur = H; xpp_free(&rest);
    }
    for (int i = 0; i < r; i++) xpp_free(&pf[i].f);
    xm_free(pf);
    XzP f = xzp_dup(f0); int n = 0;
    int *alive = (int *)xm_alloc(sizeof(int) * (size_t)r), na = r;
    for (int i = 0; i < r; i++) alive[i] = 1;
    xm_stage("recombining modular factors", "This polynomial has many modular factors (a hard case for Zassenhaus); pass a larger time_ms.");
    for (int s = 1; 2 * s <= na; ) {
        int found = 0;
        int *ix = (int *)xm_alloc(sizeof(int) * (size_t)(s + 1)), *av = (int *)xm_alloc(sizeof(int) * (size_t)na); int m = 0;
        for (int i = 0; i < r; i++) if (alive[i]) av[m++] = i;
        for (int i = 0; i < s; i++) ix[i] = i;
        for (;;) {
            XzP g = xzp_new(0); xz_copy(&g.c[0], &f.c[f.d]);
            for (int i = 0; i < s; i++) { XzP tmp = xzp_mul(&g, &L[av[ix[i]]]); xzp_modm(&tmp, &pk); xzp_set(&g, &tmp); }
            xzp_symm(&g, &pk); xzp_primpart(&g);
            XzP q = {0, -1};
            if (g.d > 0 && xzp_divides(&g, &f, &q)) {
                if (n < maxn) out[n++] = g; else xzp_free(&g);
                xzp_set(&f, &q);
                for (int i = 0; i < s; i++) alive[av[ix[i]]] = 0;
                na -= s; found = 1;
            } else xzp_free(&g);
            xzp_free(&q);
            if (found) break;
            int i = s - 1; while (i >= 0 && ix[i] == m - s + i) i--;
            if (i < 0) break;
            ix[i]++; for (int j = i + 1; j < s; j++) ix[j] = ix[j - 1] + 1;
            xm_tick();
        }
        xm_free(ix); xm_free(av);
        if (!found) s++;
    }
    xzp_primpart(&f);
    if (f.d > 0) { if (n < maxn) out[n++] = f; else xzp_free(&f); } else xzp_free(&f);
    for (int i = 0; i < r; i++) xzp_free(&L[i]);
    xm_free(L); xm_free(alive); xzp_free(&F); xzp_free(&cur);
    xz_free(&norm); xz_free(&t); xz_free(&B); xz_free(&pk); xz_free(&P); xz_free(&li);
    g_xp = save;
    return n;
}
/* fatoracao em Q[x]: f = content * prod f_i^e_i com f_i primitivos de lc positivo */
typedef struct { XzP f; int e; } XzFac;
static int xqp_factor(const XqP *f, Xq *content, XzFac *out, int maxn) {
    if (f->d < 0) { xq_set_i(content, 0); return 0; }
    if (f->d == 0) { xq_copy(content, &f->c[0]); return 0; }
    XqP sq[64]; const int ns = xqp_squarefree(f, sq, 64);
    int n = 0;
    XqP prod = xqp_const(1);
    for (int i = 0; i < ns; i++) {
        if (sq[i].d > 0) {
            XzP a = xzp_from_q(&sq[i]); XzP fs[256]; const int nf = xzp_factor_sqfree(&a, fs, 256);
            for (int j = 0; j < nf; j++) {
                XqP fq = xqp_from_z(&fs[j]);
                for (int k = 0; k <= i; k++) { XqP m = xqp_mul(&prod, &fq); xqp_set(&prod, &m); }
                xqp_free(&fq);
                if (n < maxn) { out[n].f = fs[j]; out[n].e = i + 1; n++; } else xzp_free(&fs[j]);
            }
            xzp_free(&a);
        }
        xqp_free(&sq[i]);
    }
    xq_div(content, &f->c[f->d], &prod.c[prod.d]);
    xqp_free(&prod);
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (out[j].f.d < out[i].f.d) { XzFac t = out[i]; out[i] = out[j]; out[j] = t; }
    return n;
}
static char *xzp_str(const XzP *a, const char *v) { XqP q = xqp_from_z(a); char *s = xqp_str(&q, v); xqp_free(&q); return s; }

/* ---- raizes numericas (Aberth-Ehrlich em long double) ---- */
static int xm_roots_numeric(const double *c, int n, long double *re, long double *im) {
    if (n < 1) return 0;
    if (n > 256) xm_fail("degree above 256 for numeric roots.");
    long double a[260]; const long double lc = c[n];
    for (int i = 0; i <= n; i++) a[i] = c[i] / lc;
    long double rad = 0; for (int i = 0; i < n; i++) { long double v = powl(fabsl(a[i]), 1.0L / (n - i)); if (v > rad) rad = v; }
    rad = rad * 2 + 0.1L;
    for (int i = 0; i < n; i++) { long double ang = 2 * 3.14159265358979323846L * i / n + 0.4L; re[i] = rad * cosl(ang); im[i] = rad * sinl(ang); }
    for (int it = 0; it < 1000; it++) {
        long double maxd = 0;
        for (int i = 0; i < n; i++) {
            long double pr = 1, pi = 0, dr = 0, di = 0;
            for (int k = n - 1; k >= 0; k--) {
                long double ndr = dr * re[i] - di * im[i] + pr, ndi = dr * im[i] + di * re[i] + pi; dr = ndr; di = ndi;
                long double npr = pr * re[i] - pi * im[i] + a[k], npi = pr * im[i] + pi * re[i]; pr = npr; pi = npi;
            }
            long double den = dr * dr + di * di; if (den == 0) den = 1e-300L;
            long double wr = (pr * dr + pi * di) / den, wi = (pi * dr - pr * di) / den;
            long double sr = 0, si = 0;
            for (int j = 0; j < n; j++) if (j != i) { long double xr = re[i] - re[j], xi = im[i] - im[j], dd = xr * xr + xi * xi; if (dd == 0) dd = 1e-300L; sr += xr / dd; si += -xi / dd; }
            long double tr = 1 - (wr * sr - wi * si), ti = -(wr * si + wi * sr), td = tr * tr + ti * ti; if (td == 0) td = 1e-300L;
            long double cr = (wr * tr + wi * ti) / td, ci = (wi * tr - wr * ti) / td;
            re[i] -= cr; im[i] -= ci;
            long double m = fabsl(cr) + fabsl(ci); if (m > maxd) maxd = m;
        }
        if (maxd < 1e-18L * (1 + rad)) break;
        xm_tick();
    }
    return n;
}
