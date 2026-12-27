/* ---------- math/ntheory.c: teoria dos numeros ----------
 * Primalidade: BPSW (Miller-Rabin base 2 + Lucas forte de Selfridge), provado abaixo de 2^64; Lucas-Lehmer para 2^p-1;
 * prova de Pocklington quando n-1 se fatora o bastante. Fatoracao: tentativa ate 2^20, rho de Brent (64 bits e grande),
 * p-1 de Pollard, ECM com curvas de Montgomery (estagio 1 e 2). Logaritmo discreto: Pohlig-Hellman + passo de bebe/gigante
 * sobre um grupo generico (o mesmo codigo serve as curvas elipticas). Tambem: ordem, raiz primitiva, raiz quadrada modular,
 * CRT geral, fracoes continuas, Pell, contagem de primos (Lucy), n-esimo primo. */

/* ---- primos pequenos (tabela global, calculada uma vez) ---- */
#define XM_SIEVE (1u << 20)
static uint32_t *g_xm_pr; static int g_xm_npr;
static void xm_primes_init(void) {
    if (g_xm_pr) return;
    unsigned char *c = (unsigned char *)calloc(XM_SIEVE + 1, 1);
    g_xm_pr = (uint32_t *)malloc(sizeof(uint32_t) * 83000);
    for (uint32_t i = 2; i <= XM_SIEVE; i++) {
        if (c[i]) continue;
        g_xm_pr[g_xm_npr++] = i;
        for (uint64_t j = (uint64_t)i * i; j <= XM_SIEVE; j += i) c[j] = 1;
    }
    free(c);
}

/* ---- 64 bits ---- */
static uint64_t xm_mulmod64(uint64_t a, uint64_t b, uint64_t m) { return (uint64_t)((unsigned __int128)a * b % m); }
static uint64_t xm_powmod64(uint64_t a, uint64_t e, uint64_t m) {
    uint64_t r = 1 % m; a %= m;
    while (e) { if (e & 1) r = xm_mulmod64(r, a, m); a = xm_mulmod64(a, a, m); e >>= 1; }
    return r;
}
static uint64_t xm_gcd64(uint64_t a, uint64_t b) { while (b) { uint64_t t = a % b; a = b; b = t; } return a; }
static int xm_isprime64(uint64_t n) {
    if (n < 2) return 0;
    static const uint32_t sp[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
    for (int i = 0; i < 12; i++) { if (n == sp[i]) return 1; if (n % sp[i] == 0) return 0; }
    uint64_t d = n - 1; int s = 0; while (!(d & 1)) { d >>= 1; s++; }
    static const uint64_t bases[] = {2, 325, 9375, 28178, 450775, 9780504, 1795265022};
    for (int i = 0; i < 7; i++) {
        uint64_t a = bases[i] % n; if (!a) continue;
        uint64_t x = xm_powmod64(a, d, n);
        if (x == 1 || x == n - 1) continue;
        int ok = 0;
        for (int r = 1; r < s; r++) { x = xm_mulmod64(x, x, n); if (x == n - 1) { ok = 1; break; } }
        if (!ok) return 0;
    }
    return 1;
}
/* rho de Brent em 64 bits: um fator proprio de n composto (0 se nao achou) */
static uint64_t xm_rho64(uint64_t n) {
    if (!(n & 1)) return 2;
    for (uint64_t c = 1; c < 200; c++) {
        uint64_t y = 2 + c, x = y, q = 1, g = 1, ys = y; const uint64_t m = 128;
        for (uint64_t r = 1; g == 1; r <<= 1) {
            x = y;
            for (uint64_t i = 0; i < r; i++) y = (xm_mulmod64(y, y, n) + c) % n;
            for (uint64_t k = 0; k < r && g == 1; k += m) {
                ys = y;
                for (uint64_t i = 0; i < m && i < r - k; i++) { y = (xm_mulmod64(y, y, n) + c) % n; q = xm_mulmod64(q, x > y ? x - y : y - x, n); }
                g = xm_gcd64(q, n);
                xm_tick();
            }
            if (r > ((uint64_t)1 << 40)) break;
        }
        if (g == n) { do { ys = (xm_mulmod64(ys, ys, n) + c) % n; g = xm_gcd64(x > ys ? x - ys : ys - x, n); } while (g == 1); }
        if (g != n && g != 1) return g;
    }
    return 0;
}

/* ---- primalidade em inteiros grandes ---- */
static int xz_mr(const Xz *n, uint32_t base) {
    Xz d = {0}, nm1 = {0}, x = {0}, a = {0};
    xz_add_i(&nm1, n, -1); const int s = xz_ctz(&nm1); xz_shr(&d, &nm1, s);
    xz_set_u64(&a, base); xz_powmod(&x, &a, &d, n);
    int ok = xz_is1(&x) || !xz_cmp(&x, &nm1);
    for (int r = 1; !ok && r < s; r++) { xz_mulmod(&x, &x, &x, n); if (!xz_cmp(&x, &nm1)) ok = 1; if (xz_is1(&x)) break; }
    xz_free(&d); xz_free(&nm1); xz_free(&x); xz_free(&a);
    return ok;
}
static void xz_half_mod(Xz *x, const Xz *n) { if (xz_odd(x)) xz_add(x, x, n); xz_shr(x, x, 1); }
/* Lucas forte com parametros de Selfridge (P = 1) */
static int xz_lucas_strong(const Xz *n) {
    if (xz_is_square(n, NULL)) return 0;
    long long D = 5; Xz Dz = {0};
    for (int i = 0;; i++) {
        xz_set_i64(&Dz, D);
        const int j = xz_jacobi(&Dz, n);
        if (j == -1) break;
        if (j == 0) { Xz ad = {0}; xz_abs(&ad, &Dz); const int c = xz_cmp(&ad, n); xz_free(&ad); xz_free(&Dz); return c == 0; }
        D = D > 0 ? -(D + 2) : -D + 2;
        if (i > 1000) { xz_free(&Dz); return 0; }
    }
    const long long Q = (1 - D) / 4;
    Xz d = {0}, U = xz_of(1), V = xz_of(1), Qk = {0}, Qz = xz_of(Q), t = {0}, u2 = {0}, v2 = {0};
    xz_add_i(&d, n, 1); const int s = xz_ctz(&d); xz_shr(&d, &d, s);
    xz_mod(&Qk, &Qz, n); xz_mod(&Dz, &Dz, n); xz_mod(&Qz, &Qz, n);
    for (int b = xz_bits(&d) - 2; b >= 0; b--) {
        xz_mulmod(&U, &U, &V, n);
        xz_sqr(&t, &V); xz_sub(&t, &t, &Qk); xz_sub(&t, &t, &Qk); xz_mod(&V, &t, n);
        xz_mulmod(&Qk, &Qk, &Qk, n);
        if (xz_bit(&d, b)) {
            xz_add(&u2, &U, &V); xz_mod(&u2, &u2, n); xz_half_mod(&u2, n);
            xz_mul(&v2, &Dz, &U); xz_add(&v2, &v2, &V); xz_mod(&v2, &v2, n); xz_half_mod(&v2, n);
            xz_swap(&U, &u2); xz_swap(&V, &v2);
            xz_mulmod(&Qk, &Qk, &Qz, n);
        }
        xm_tick();
    }
    int ok = xz_is0(&U) || xz_is0(&V);
    for (int r = 1; !ok && r < s; r++) {
        xz_sqr(&t, &V); xz_sub(&t, &t, &Qk); xz_sub(&t, &t, &Qk); xz_mod(&V, &t, n);
        if (xz_is0(&V)) ok = 1;
        xz_mulmod(&Qk, &Qk, &Qk, n);
    }
    xz_free(&d); xz_free(&U); xz_free(&V); xz_free(&Qk); xz_free(&Qz); xz_free(&t); xz_free(&u2); xz_free(&v2); xz_free(&Dz);
    return ok;
}
/* 0 composto, 1 primo provavel (BPSW), 2 primo provado (n < 2^64 ou divisao) */
static int xz_isprime(const Xz *n) {
    if (n->s || xz_cmp_i(n, 2) < 0) return 0;
    if (xz_bits(n) <= 64) return xm_isprime64(xz_get_u64(n)) ? 2 : 0;
    xm_primes_init();
    for (int i = 0; i < 300; i++) if (xz_mod_u32(n, g_xm_pr[i]) == 0) return 0;
    if (!xz_mr(n, 2)) return 0;
    return xz_lucas_strong(n) ? 1 : 0;
}

/* ---- fatoracao ---- */
typedef struct { Xz p; int e, proven; } XmFac;
typedef struct { XmFac *f; int n, c; Xz *rest; int nrest; char method[200]; } XmFacs;
static void xf_add(XmFacs *F, const Xz *p, int e, int proven) {
    for (int i = 0; i < F->n; i++) if (!xz_cmp(&F->f[i].p, p)) { F->f[i].e += e; return; }
    if (F->n == F->c) { F->c = F->c ? F->c * 2 : 16; F->f = (XmFac *)xm_realloc(F->f, sizeof(XmFac) * (size_t)F->c); }
    memset(&F->f[F->n], 0, sizeof(XmFac)); xz_copy(&F->f[F->n].p, p); F->f[F->n].e = e; F->f[F->n].proven = proven; F->n++;
}
static void xf_method(XmFacs *F, const char *m) { if (!strstr(F->method, m) && strlen(F->method) + strlen(m) + 3 < sizeof F->method) { if (F->method[0]) strcat(F->method, ", "); strcat(F->method, m); } }
static int xf_cmp(const void *a, const void *b) { return xz_cmp(&((const XmFac *)a)->p, &((const XmFac *)b)->p); }
static void xf_free(XmFacs *F) { for (int i = 0; i < F->n; i++) xz_free(&F->f[i].p); xm_free(F->f); for (int i = 0; i < F->nrest; i++) xz_free(&F->rest[i]); xm_free(F->rest); memset(F, 0, sizeof *F); }
static double g_xm_soft;            /* prazo brando da fatoracao: acabado, devolve o que achou */
static int xm_soft_over(void) { return g_xm_soft > 0 && xm_now() > g_xm_soft; }

/* rho de Brent em inteiro grande; ate maxit iteracoes */
static int xz_rho(const Xz *n, Xz *fac, long maxit, uint32_t c0) {
    Xz y = xz_of(2), x = {0}, ys = {0}, q = xz_of(1), g = xz_of(1), c = xz_of(c0), t = {0};
    long it = 0; int found = 0;
    for (long r = 1; xz_is1(&g) && it < maxit; r <<= 1) {
        xz_copy(&x, &y);
        for (long i = 0; i < r; i++) { xz_sqr(&t, &y); xz_add(&t, &t, &c); xz_mod(&y, &t, n); }
        for (long k = 0; k < r && xz_is1(&g); k += 64) {
            xz_copy(&ys, &y);
            for (long i = 0; i < 64 && i < r - k; i++) { xz_sqr(&t, &y); xz_add(&t, &t, &c); xz_mod(&y, &t, n); xz_sub(&t, &x, &y); t.s = 0; xz_mulmod(&q, &q, &t, n); it++; }
            xz_gcd(&g, &q, n);
            xm_tick();
            if (xm_soft_over()) break;
        }
        if (xm_soft_over()) break;
    }
    if (!xz_cmp(&g, n)) {
        do { xz_sqr(&t, &ys); xz_add(&t, &t, &c); xz_mod(&ys, &t, n); xz_sub(&t, &x, &ys); t.s = 0; xz_gcd(&g, &t, n); xm_tick(); } while (xz_is1(&g));
    }
    if (!xz_is1(&g) && xz_cmp(&g, n)) { xz_copy(fac, &g); found = 1; }
    xz_free(&y); xz_free(&x); xz_free(&ys); xz_free(&q); xz_free(&g); xz_free(&c); xz_free(&t);
    return found;
}
/* p-1 de Pollard, estagio 1 ate B1 */
static int xz_pm1(const Xz *n, Xz *fac, uint32_t B1) {
    xm_primes_init();
    Xz a = xz_of(2), g = {0}, t = {0}; int found = 0;
    for (int i = 0; i < g_xm_npr && g_xm_pr[i] <= B1; i++) {
        uint64_t q = g_xm_pr[i], qe = q; while (qe * q <= B1) qe *= q;
        xz_powmod_u(&a, &a, qe, n);
        if ((i & 255) == 255 || g_xm_pr[i + 1] > B1) {
            xz_add_i(&t, &a, -1); xz_gcd(&g, &t, n);
            if (!xz_is1(&g)) { if (xz_cmp(&g, n)) { xz_copy(fac, &g); found = 1; } break; }
            if (xm_soft_over()) break;
        }
    }
    xz_free(&a); xz_free(&g); xz_free(&t);
    return found;
}
/* ---- ECM: curvas de Montgomery By^2 = x^3 + Ax^2 + x, so coordenadas X:Z ---- */
typedef struct { Xz X, Z; } XmMp;
static void xmp_free(XmMp *p) { xz_free(&p->X); xz_free(&p->Z); }
static void xmp_dbl(XmMp *r, const XmMp *p, const Xz *a24, const Xz *n) {
    Xz t1 = {0}, t2 = {0}, t3 = {0};
    xz_add(&t1, &p->X, &p->Z); xz_mulmod(&t1, &t1, &t1, n);
    xz_sub(&t2, &p->X, &p->Z); xz_mulmod(&t2, &t2, &t2, n);
    xz_sub(&t3, &t1, &t2); xz_mod(&t3, &t3, n);
    xz_mulmod(&r->X, &t1, &t2, n);
    xz_mulmod(&t1, a24, &t3, n); xz_add(&t1, &t1, &t2); xz_mulmod(&r->Z, &t3, &t1, n);
    xz_free(&t1); xz_free(&t2); xz_free(&t3);
}
static void xmp_add(XmMp *r, const XmMp *p, const XmMp *q, const XmMp *d, const Xz *n) {
    Xz u = {0}, v = {0}, t = {0}, s = {0};
    xz_sub(&u, &p->X, &p->Z); xz_add(&t, &q->X, &q->Z); xz_mulmod(&u, &u, &t, n);
    xz_add(&v, &p->X, &p->Z); xz_sub(&t, &q->X, &q->Z); xz_mulmod(&v, &v, &t, n);
    xz_add(&s, &u, &v); xz_mulmod(&s, &s, &s, n);
    xz_sub(&t, &u, &v); xz_mulmod(&t, &t, &t, n);
    Xz nx = {0}, nz = {0};
    xz_mulmod(&nx, &d->Z, &s, n); xz_mulmod(&nz, &d->X, &t, n);
    xz_move(&r->X, &nx); xz_move(&r->Z, &nz);
    xz_free(&u); xz_free(&v); xz_free(&t); xz_free(&s);
}
static void xmp_mul(XmMp *r, const XmMp *p, uint64_t k, const Xz *a24, const Xz *n) {
    if (k == 1) { xz_copy(&r->X, &p->X); xz_copy(&r->Z, &p->Z); return; }
    XmMp r0 = {{0}, {0}}, r1 = {{0}, {0}};
    xz_copy(&r0.X, &p->X); xz_copy(&r0.Z, &p->Z); xmp_dbl(&r1, p, a24, n);
    int b = 63; while (!((k >> b) & 1)) b--;
    for (b--; b >= 0; b--) {
        if ((k >> b) & 1) { xmp_add(&r0, &r1, &r0, p, n); xmp_dbl(&r1, &r1, a24, n); }
        else { xmp_add(&r1, &r0, &r1, p, n); xmp_dbl(&r0, &r0, a24, n); }
    }
    xz_move(&r->X, &r0.X); xz_move(&r->Z, &r0.Z); xmp_free(&r1);
}
/* uma curva: 1 se achou fator */
static int xz_ecm_curve(const Xz *n, Xz *fac, uint32_t B1, uint64_t B2, uint64_t sigma) {
    xm_primes_init();
    Xz u = {0}, v = {0}, t = {0}, w = {0}, a24 = {0}, g = {0}, sg = {0};
    int found = 0;
    xz_set_u64(&sg, sigma);
    xz_mul(&u, &sg, &sg); xz_add_i(&u, &u, -5); xz_mod(&u, &u, n);
    xz_mul_i(&v, &sg, 4); xz_mod(&v, &v, n);
    XmMp P = {{0}, {0}};
    xz_mul(&t, &u, &u); xz_mulmod(&P.X, &t, &u, n);
    xz_mul(&t, &v, &v); xz_mulmod(&P.Z, &t, &v, n);
    /* a24 = (v-u)^3 (3u+v) / (16 u^3 v) */
    xz_sub(&t, &v, &u); xz_mul(&w, &t, &t); xz_mulmod(&w, &w, &t, n);
    xz_mul_i(&t, &u, 3); xz_add(&t, &t, &v); xz_mulmod(&w, &w, &t, n);
    xz_mul_i(&t, &P.X, 16); xz_mulmod(&t, &t, &v, n);
    if (!xz_invmod(&g, &t, n)) {
        xz_gcd(&g, &t, n);
        if (!xz_is1(&g) && xz_cmp(&g, n)) { xz_copy(fac, &g); found = 1; }
        goto done;
    }
    xz_mulmod(&a24, &w, &g, n);
    for (int i = 0; i < g_xm_npr && g_xm_pr[i] <= B1; i++) {
        uint64_t q = g_xm_pr[i], qe = q; while (qe * q <= B1) qe *= q;
        xmp_mul(&P, &P, qe, &a24, n);
        if ((i & 511) == 0 && xm_soft_over()) goto done;
    }
    xz_gcd(&g, &P.Z, n);
    if (!xz_is1(&g)) { if (xz_cmp(&g, n)) { xz_copy(fac, &g); found = 1; } goto done; }
    /* estagio 2: passo de bebe e gigante com D = 2310; acumula X_R Z_S - X_S Z_R */
    if (B2 > B1) {
        enum { D = 2310 };
        XmMp *S = (XmMp *)xm_alloc(sizeof(XmMp) * (D / 2 + 1));
        XmMp Q2 = {{0}, {0}};
        xmp_dbl(&Q2, &P, &a24, n);
        xz_copy(&S[1].X, &P.X); xz_copy(&S[1].Z, &P.Z);
        xmp_add(&S[3], &Q2, &S[1], &S[1], n);
        for (int j = 5; j < D / 2; j += 2) xmp_add(&S[j], &S[j - 2], &Q2, &S[j - 4], n);
        XmMp T = {{0}, {0}}, R = {{0}, {0}}, Rp = {{0}, {0}};
        xmp_mul(&T, &P, D, &a24, n);
        uint64_t k0 = B1 / D; if (k0 < 1) k0 = 1;
        xmp_mul(&R, &P, k0 * D, &a24, n);
        if (k0 > 1) xmp_mul(&Rp, &P, (k0 - 1) * D, &a24, n); else { xz_copy(&Rp.X, &P.X); xz_set_i64(&Rp.Z, 0); }
        Xz acc = xz_of(1);
        unsigned char *isp = (unsigned char *)xm_alloc(D + 1);
        for (uint64_t k = k0; k * D <= B2 + D; k++) {
            /* primos em (kD - D/2, kD + D/2): kD +- j */
            memset(isp, 0, D + 1);
            for (int j = 1; j < D / 2; j += 2) {
                const uint64_t a = k * D - (uint64_t)j, b = k * D + (uint64_t)j;
                if ((a > B1 && a <= B2 && xm_isprime64(a)) || (b > B1 && b <= B2 && xm_isprime64(b))) isp[j] = 1;
            }
            for (int j = 1; j < D / 2; j += 2) if (isp[j]) {
                xz_mul(&t, &R.X, &S[j].Z); xz_mul(&w, &S[j].X, &R.Z); xz_sub(&t, &t, &w); xz_mulmod(&acc, &acc, &t, n);
            }
            if (k > k0 || 1) { XmMp nr = {{0}, {0}}; if (xz_is0(&Rp.Z) && k == 1) xmp_dbl(&nr, &T, &a24, n); else xmp_add(&nr, &R, &T, &Rp, n); xmp_free(&Rp); Rp = R; R = nr; }
            if ((k & 15) == 0) { xz_gcd(&g, &acc, n); if (!xz_is1(&g)) break; if (xm_soft_over()) break; }
            xm_tick();
        }
        xz_gcd(&g, &acc, n);
        if (!xz_is1(&g) && xz_cmp(&g, n)) { xz_copy(fac, &g); found = 1; }
        for (int j = 1; j < D / 2; j += 2) xmp_free(&S[j]);
        xm_free(S); xm_free(isp); xmp_free(&Q2); xmp_free(&T); xmp_free(&R); xmp_free(&Rp); xz_free(&acc);
    }
done:
    xmp_free(&P); xz_free(&u); xz_free(&v); xz_free(&t); xz_free(&w); xz_free(&a24); xz_free(&g); xz_free(&sg);
    return found;
}
/* um fator proprio de n composto, ou 0 se o prazo brando acabou */
static int xz_split(const Xz *n, Xz *fac, XmFacs *F) {
    if (xz_bits(n) <= 64) {
        uint64_t f = xm_rho64(xz_get_u64(n));
        if (f) { xz_set_u64(fac, f); xf_method(F, "Pollard rho (Brent)"); return 1; }
    }
    if (xz_rho(n, fac, 1L << 16, 1)) { xf_method(F, "Pollard rho (Brent)"); return 1; }
    if (xm_soft_over()) return 0;
    if (xz_pm1(n, fac, 200000)) { xf_method(F, "Pollard p-1"); return 1; }
    static const uint32_t B1s[] = {2000, 11000, 50000, 250000, 1000000, 3000000, 11000000};
    static const int curves[] = {25, 90, 300, 700, 1800, 5100, 10600};
    for (int lv = 0; lv < 7; lv++) for (int c = 0; c < curves[lv]; c++) {
        if (xm_soft_over()) return 0;
        const uint64_t sigma = 6 + (xm_rand() % 4000000000u);
        if (xz_ecm_curve(n, fac, B1s[lv], (uint64_t)B1s[lv] * 50, sigma)) { xf_method(F, "ECM"); return 1; }
    }
    return 0;
}
/* fatoracao completa ate o prazo brando; o que nao saiu fica em F->rest */
static void xz_factor(const Xz *n0, XmFacs *F) {
    memset(F, 0, sizeof *F);
    xm_primes_init();
    Xz n = {0}; xz_abs(&n, n0);
    if (xz_cmp_i(&n, 2) < 0) { xz_free(&n); return; }
    xm_stage("trial division", NULL);
    Xz p = {0};
    for (int i = 0; i < g_xm_npr; i++) {
        const uint32_t q = g_xm_pr[i];
        if (n.n <= 2 && (uint64_t)q * q > xz_get_u64(&n)) break;
        if (xz_mod_u32(&n, q) == 0) {
            int e = 0; while (xz_mod_u32(&n, q) == 0) { xz_divmod_u32(&n, &n, q); e++; }
            xz_set_u64(&p, q); xf_add(F, &p, e, 1);
        }
        if ((i & 1023) == 0) xm_tick();
    }
    if (F->n) xf_method(F, "trial division");
    /* pilha de compostos */
    Xz *stk = (Xz *)xm_alloc(sizeof(Xz) * 256); int ns = 0;
    if (xz_cmp_i(&n, 1) > 0) stk[ns++] = xz_dup(&n);
    xm_stage("factoring", "The remaining cofactor has no small factors. Pass a larger time_ms (up to 120000); factors above ~35 digits need methods this tool does not have (quadratic or number field sieve).");
    while (ns) {
        Xz m = stk[--ns];
        const int pr = xz_isprime(&m);
        if (pr) { xf_add(F, &m, 1, pr == 2); xz_free(&m); continue; }
        Xz b = {0}; const int k = xz_perfect_power(&m, &b);
        if (k > 1) { for (int i = 0; i < k && ns < 255; i++) stk[ns++] = xz_dup(&b); xz_free(&b); xz_free(&m); xf_method(F, "perfect power"); continue; }
        xz_free(&b);
        Xz f = {0};
        if (ns < 250 && xz_split(&m, &f, F)) {
            Xz c = {0}; xz_div(&c, &m, &f);
            stk[ns++] = f; stk[ns++] = c; xz_free(&m);
        } else {
            F->rest = (Xz *)xm_realloc(F->rest, sizeof(Xz) * (size_t)(F->nrest + 1)); F->rest[F->nrest++] = m; xz_free(&f);
        }
    }
    xm_free(stk); xz_free(&n); xz_free(&p);
    qsort(F->f, (size_t)F->n, sizeof(XmFac), xf_cmp);
}
/* fatoracao exigida completa (para phi, ordem etc.); falha com mensagem se nao deu */
static void xz_factor_full(const Xz *n, XmFacs *F, const char *why) {
    const double save = g_xm_soft; if (g_xm_soft <= 0) g_xm_soft = g_xm.deadline > 0 ? g_xm.deadline - 0.05 * (g_xm.deadline - g_xm.t0) : 0;
    xz_factor(n, F); g_xm_soft = save;
    if (F->nrest) { char *s = xz_str(&F->rest[0]); xm_fail("%s needs the full factorization, and the cofactor %.80s%s could not be split in time. Pass a larger time_ms, or give a number whose factors are smaller.", why, s, strlen(s) > 80 ? "..." : ""); }
}
/* imprime a fatoracao como 2^3 * 3 * 7 */
static void xf_print(const XmFacs *F) {
    for (int i = 0; i < F->n; i++) { if (i) xm_ps(" * "); xm_put_z(&F->f[i].p); if (F->f[i].e > 1) xm_p("^%d", F->f[i].e); }
    for (int i = 0; i < F->nrest; i++) { if (i || F->n) xm_ps(" * "); xm_ps("("); xm_put_z(&F->rest[i]); xm_ps(", composite)"); }
}
static void xz_phi_from(const XmFacs *F, Xz *phi) {
    xz_set_i64(phi, 1); Xz t = {0};
    for (int i = 0; i < F->n; i++) { xz_pow(&t, &F->f[i].p, (unsigned)F->f[i].e - 1); xz_mul(phi, phi, &t); xz_add_i(&t, &F->f[i].p, -1); xz_mul(phi, phi, &t); }
    xz_free(&t);
}
/* lambda de Carmichael */
static void xz_lambda_from(const XmFacs *F, Xz *lam) {
    xz_set_i64(lam, 1); Xz t = {0}, u = {0};
    for (int i = 0; i < F->n; i++) {
        xz_pow(&t, &F->f[i].p, (unsigned)F->f[i].e - 1); xz_add_i(&u, &F->f[i].p, -1); xz_mul(&t, &t, &u);
        if (xz_cmp_i(&F->f[i].p, 2) == 0 && F->f[i].e >= 3) xz_shr(&t, &t, 1);
        xz_lcm(lam, lam, &t);
    }
    xz_free(&t); xz_free(&u);
}
/* ordem multiplicativa de a mod n, dados os fatores primos de um multiplo da ordem (expo) */
static void xz_order_mod(Xz *ord, const Xz *a, const Xz *n, const Xz *expo, const XmFacs *EF) {
    Xz o = xz_dup(expo), t = {0}, r = {0};
    for (int i = 0; i < EF->n; i++) for (int k = 0; k < EF->f[i].e; k++) {
        xz_div(&t, &o, &EF->f[i].p); xz_powmod(&r, a, &t, n);
        if (xz_is1(&r)) xz_copy(&o, &t); else break;
    }
    xz_move(ord, &o); xz_free(&t); xz_free(&r);
}
/* prova de Pocklington: n-1 = F*R com F > sqrt(n) totalmente fatorado e primos provados; 1 se provou */
static int xz_pocklington(const Xz *n, int depth, XmS *cert) {
    if (xz_bits(n) <= 64) return xm_isprime64(xz_get_u64(n));
    if (depth > 6) return 0;
    Xz nm1 = {0}; xz_add_i(&nm1, n, -1);
    XmFacs F; const double save = g_xm_soft; g_xm_soft = xm_now() + 2.0; if (save > 0 && g_xm_soft > save) g_xm_soft = save;
    xz_factor(&nm1, &F); g_xm_soft = save;
    Xz Fp = xz_of(1), t = {0}, a = {0}, g = {0}, f2 = {0};
    for (int i = 0; i < F.n; i++) { xz_pow(&t, &F.f[i].p, (unsigned)F.f[i].e); xz_mul(&Fp, &Fp, &t); }
    xz_sqr(&f2, &Fp);
    int ok = xz_cmp(&f2, n) > 0;
    for (int i = 0; ok && i < F.n; i++) {
        if (!F.f[i].proven && !xz_pocklington(&F.f[i].p, depth + 1, NULL)) { ok = 0; break; }
        int found = 0;
        for (uint32_t base = 2; base < 200 && !found; base++) {
            xz_set_u64(&a, base); xz_powmod(&t, &a, &nm1, n);
            if (!xz_is1(&t)) { ok = 0; break; }
            xz_div(&t, &nm1, &F.f[i].p); xz_powmod(&t, &a, &t, n); xz_add_i(&t, &t, -1); xz_gcd(&g, &t, n);
            if (xz_is1(&g)) found = 1;
        }
        if (!found) ok = 0;
    }
    if (ok && cert && depth == 0) { xs_puts(cert, "Pocklington: n-1 = "); for (int i = 0; i < F.n && i < 12; i++) { char *s = xz_str(&F.f[i].p); xs_printf(cert, "%s%s", i ? " * " : "", s); if (F.f[i].e > 1) xs_printf(cert, "^%d", F.f[i].e); xm_free(s); } if (F.n > 12) xs_puts(cert, " * ..."); if (F.nrest) xs_puts(cert, " * (unfactored part)"); xs_puts(cert, ", the factored part exceeds sqrt(n) and every factor q has a base a with a^(n-1) = 1 and gcd(a^((n-1)/q) - 1, n) = 1"); }
    xf_free(&F); xz_free(&nm1); xz_free(&Fp); xz_free(&t); xz_free(&a); xz_free(&g); xz_free(&f2);
    return ok;
}
/* Lucas-Lehmer: n = 2^p - 1 com p primo; 1 primo, 0 composto, -1 nao e dessa forma */
static int xz_lucas_lehmer(const Xz *n, int *pexp) {
    Xz t = {0}; xz_add_i(&t, n, 1);
    const int b = xz_bits(&t) - 1;
    Xz pw = xz_of(1); xz_shl(&pw, &pw, b);
    const int isform = !xz_cmp(&pw, &t) && b > 2;
    xz_free(&pw); xz_free(&t);
    if (!isform) return -1;
    *pexp = b;
    if (!xm_isprime64((uint64_t)b)) return 0;
    if (b > 200000) return -1;
    Xz s = xz_of(4), q = {0}, lo = {0};
    for (int i = 0; i < b - 2; i++) {
        xz_sqr(&s, &s); xz_add_i(&s, &s, -2);
        /* reducao mod 2^b - 1 por dobra */
        while (xz_bits(&s) > b) { xz_shr(&q, &s, b); Xz mask = {0}; xz_copy(&lo, &s); if (lo.n > (b + 31) / 32) lo.n = (b + 31) / 32; if (b & 31) lo.d[lo.n - 1] &= (1u << (b & 31)) - 1; xz_trim(&lo); xz_add(&s, &lo, &q); xz_free(&mask); }
        if (!xz_cmp(&s, n)) xz_zero(&s);
        if (s.s) xz_add(&s, &s, n);
        xm_tick();
    }
    const int r = xz_is0(&s) || !xz_cmp(&s, n);
    xz_free(&s); xz_free(&q); xz_free(&lo);
    return r;
}

/* ---- grupo generico para logaritmo discreto (multiplicativo mod n, ou curva eliptica) ---- */
typedef struct { Xz x, y; int inf; } XmEl;
typedef struct XmGrp {
    void (*op)(const struct XmGrp *, XmEl *r, const XmEl *a, const XmEl *b);
    void (*id)(const struct XmGrp *, XmEl *r);
    Xz mod, a, b;              /* modulo e, para curvas, y^2 = x^3 + a x + b */
} XmGrp;
static void xel_free(XmEl *e) { xz_free(&e->x); xz_free(&e->y); }
static void xel_copy(XmEl *r, const XmEl *a) { xz_copy(&r->x, &a->x); xz_copy(&r->y, &a->y); r->inf = a->inf; }
static int xel_eq(const XmEl *a, const XmEl *b) { if (a->inf || b->inf) return a->inf == b->inf; return !xz_cmp(&a->x, &b->x) && !xz_cmp(&a->y, &b->y); }
static uint64_t xel_hash(const XmEl *a) { if (a->inf) return 0x1234567ull; uint64_t h = 1469598103934665603ull; for (int i = 0; i < a->x.n; i++) { h ^= a->x.d[i]; h *= 1099511628211ull; } for (int i = 0; i < a->y.n; i++) { h ^= a->y.d[i] * 31u; h *= 1099511628211ull; } return h | 1; }
static void xel_pow(const XmGrp *G, XmEl *r, const XmEl *a, const Xz *k) {
    XmEl acc = {{0}, {0}, 0}, b = {{0}, {0}, 0}; G->id(G, &acc); xel_copy(&b, a);
    const int nb = xz_bits(k);
    for (int i = 0; i < nb; i++) { if (xz_bit(k, i)) G->op(G, &acc, &acc, &b); if (i + 1 < nb) G->op(G, &b, &b, &b); xm_tick(); }
    xel_free(r); *r = acc; xel_free(&b);
}
static void xg_mul_op(const XmGrp *G, XmEl *r, const XmEl *a, const XmEl *b) { xz_mulmod(&r->x, &a->x, &b->x, &G->mod); r->inf = 0; }
static void xg_mul_id(const XmGrp *G, XmEl *r) { (void)G; xz_set_i64(&r->x, 1); xz_zero(&r->y); r->inf = 0; }
/* passo de bebe e gigante: x em [0, ord) com g^x = h; 0 se nao ha */
static int xg_bsgs(const XmGrp *G, const XmEl *g, const XmEl *h, const Xz *ord, Xz *x) {
    if (xz_bits(ord) > 46) xm_fail("discrete log: a prime factor of the group order is about 2^%d; baby-step giant-step here goes up to about 2^46. A group whose order has a large prime factor is exactly where the discrete log is hard (what Diffie-Hellman and ECDSA rely on).", xz_bits(ord));
    Xz m = {0}; xz_sqrt(&m, ord); xz_add_i(&m, &m, 1);
    const uint64_t M = xz_get_u64(&m);
    uint64_t cap = 1; while (cap < 2 * M) cap <<= 1;
    uint64_t *hk = (uint64_t *)xm_alloc(sizeof(uint64_t) * cap); uint32_t *hv = (uint32_t *)xm_alloc(sizeof(uint32_t) * cap);
    XmEl cur = {{0}, {0}, 0}; G->id(G, &cur);
    xm_stage("baby-step giant-step", NULL);
    for (uint64_t j = 0; j < M; j++) {
        uint64_t hh = xel_hash(&cur), slot = hh & (cap - 1);
        while (hk[slot] && hk[slot] != hh) slot = (slot + 1) & (cap - 1);
        if (!hk[slot]) { hk[slot] = hh; hv[slot] = (uint32_t)j; }
        G->op(G, &cur, &cur, g);
        xm_tick();
    }
    /* fator gigante: g^-m = (g^(ord-m)) */
    Xz e = {0}; xz_sub(&e, ord, &m); xz_mod(&e, &e, ord);
    XmEl gm = {{0}, {0}, 0}; xel_pow(G, &gm, g, &e);
    XmEl y = {{0}, {0}, 0}; xel_copy(&y, h);
    int found = 0; XmEl chk = {{0}, {0}, 0};
    for (uint64_t i = 0; i <= M && !found; i++) {
        uint64_t hh = xel_hash(&y), slot = hh & (cap - 1);
        while (hk[slot]) {
            if (hk[slot] == hh) {
                Xz cand = {0}; xz_set_u64(&cand, i * M + hv[slot]); xz_mod(&cand, &cand, ord);
                xel_pow(G, &chk, g, &cand);
                if (xel_eq(&chk, h)) { xz_move(x, &cand); found = 1; }
                xz_free(&cand);
                break;
            }
            slot = (slot + 1) & (cap - 1);
        }
        G->op(G, &y, &y, &gm);
        xm_tick();
    }
    xm_free(hk); xm_free(hv); xel_free(&cur); xel_free(&gm); xel_free(&y); xel_free(&chk); xz_free(&m); xz_free(&e);
    return found;
}
/* Pohlig-Hellman: g de ordem ord (fatorada em OF), h no grupo gerado; 1 se achou x */
static int xg_dlog(const XmGrp *G, const XmEl *g, const XmEl *h, const Xz *ord, const XmFacs *OF, Xz *x) {
    Xz X = xz_of(0), M = xz_of(1), t = {0}, qe = {0}, cof = {0}, xi = {0}, d = {0}, qk = {0};
    XmEl g0 = {{0}, {0}, 0}, gi = {{0}, {0}, 0}, hi = {{0}, {0}, 0}, tmp = {{0}, {0}, 0}, inv = {{0}, {0}, 0};
    int ok = 1;
    for (int i = 0; ok && i < OF->n; i++) {
        const Xz *q = &OF->f[i].p; const int e = OF->f[i].e;
        xz_pow(&qe, q, (unsigned)e); xz_div(&cof, ord, &qe);
        /* subgrupo de ordem q^e: resolver x_i digito a digito na base q */
        xel_pow(G, &gi, g, &cof); xel_pow(G, &hi, h, &cof);
        xz_div(&t, &qe, q); xel_pow(G, &g0, &gi, &t);              /* g0 de ordem q */
        xz_zero(&xi); xz_set_i64(&qk, 1);
        for (int k = 0; k < e; k++) {
            /* (hi * gi^-xi)^(q^(e-1-k)) = g0^d */
            xz_sub(&t, &qe, &xi); xz_mod(&t, &t, &qe); xel_pow(G, &inv, &gi, &t);
            G->op(G, &tmp, &hi, &inv);
            Xz pw = {0}; xz_pow(&pw, q, (unsigned)(e - 1 - k)); xel_pow(G, &tmp, &tmp, &pw); xz_free(&pw);
            if (!xg_bsgs(G, &g0, &tmp, q, &d)) { ok = 0; break; }
            xz_mul(&t, &d, &qk); xz_add(&xi, &xi, &t); xz_mul(&qk, &qk, q);
        }
        if (!ok) break;
        /* CRT: X = X mod M, X = xi mod qe */
        Xz inv2 = {0}, diff = {0};
        xz_sub(&diff, &xi, &X); xz_invmod(&inv2, &M, &qe); xz_mulmod(&diff, &diff, &inv2, &qe);
        xz_mul(&diff, &diff, &M); xz_add(&X, &X, &diff); xz_mul(&M, &M, &qe); xz_mod(&X, &X, &M);
        xz_free(&inv2); xz_free(&diff);
    }
    if (ok) { xel_pow(G, &tmp, g, &X); ok = xel_eq(&tmp, h); if (ok) xz_move(x, &X); }
    xz_free(&X); xz_free(&M); xz_free(&t); xz_free(&qe); xz_free(&cof); xz_free(&xi); xz_free(&d); xz_free(&qk);
    xel_free(&g0); xel_free(&gi); xel_free(&hi); xel_free(&tmp); xel_free(&inv);
    return ok;
}

/* ---- raiz quadrada mod p (Tonelli-Shanks), p primo impar; 0 se a nao e resto ---- */
static int xz_sqrtmod_p(Xz *r, const Xz *a0, const Xz *p) {
    Xz a = {0}; xz_mod(&a, a0, p);
    if (xz_is0(&a)) { xz_zero(r); xz_free(&a); return 1; }
    if (xz_cmp_i(p, 2) == 0) { xz_copy(r, &a); xz_free(&a); return 1; }
    if (xz_jacobi(&a, p) != 1) { xz_free(&a); return 0; }
    Xz q = {0}, z = xz_of(2), c = {0}, t = {0}, R = {0}, b = {0}, e = {0};
    xz_add_i(&q, p, -1); int s = xz_ctz(&q); xz_shr(&q, &q, s);
    while (xz_jacobi(&z, p) != -1) { xz_add_i(&z, &z, 1); xm_tick(); }
    xz_powmod(&c, &z, &q, p);
    xz_add_i(&e, &q, 1); xz_shr(&e, &e, 1); xz_powmod(&R, &a, &e, p);
    xz_powmod(&t, &a, &q, p);
    int M = s;
    while (!xz_is1(&t)) {
        int i = 0; xz_copy(&b, &t);
        while (!xz_is1(&b)) { xz_mulmod(&b, &b, &b, p); i++; if (i == M) { xm_fail("internal: Tonelli-Shanks."); } }
        xz_copy(&b, &c); for (int k = 0; k < M - i - 1; k++) xz_mulmod(&b, &b, &b, p);
        M = i; xz_mulmod(&c, &b, &b, p); xz_mulmod(&t, &t, &c, p); xz_mulmod(&R, &R, &b, p);
        xm_tick();
    }
    xz_copy(r, &R);
    xz_free(&a); xz_free(&q); xz_free(&z); xz_free(&c); xz_free(&t); xz_free(&R); xz_free(&b); xz_free(&e);
    return 1;
}
/* CRT de duas congruencias (modulos quaisquer): 0 se incompativeis */
static int xz_crt2(Xz *r, Xz *m, const Xz *a1, const Xz *m1, const Xz *a2, const Xz *m2) {
    Xz g = {0}, p = {0}, d = {0}, t = {0}, l = {0};
    xz_egcd(&g, &p, NULL, m1, m2);
    xz_sub(&d, a2, a1);
    if (!xz_divisible(&d, &g)) { xz_free(&g); xz_free(&p); xz_free(&d); return 0; }
    xz_div(&t, m2, &g); xz_div(&d, &d, &g); xz_mulmod(&d, &d, &p, &t);
    xz_mul(&d, &d, m1); xz_add(&d, &d, a1);
    xz_lcm(&l, m1, m2); xz_mod(r, &d, &l); xz_move(m, &l);
    xz_free(&g); xz_free(&p); xz_free(&d); xz_free(&t);
    return 1;
}

/* ---- contagem de primos (Lucy Hedgehog, O(x^(3/4))) ---- */
static long long xm_prime_pi(long long x) {
    if (x < 2) return 0;
    long long r = (long long)sqrtl((long double)x); while (r * r > x) r--; while ((r + 1) * (r + 1) <= x) r++;
    const long long nv = r + x / r;
    long long *V = (long long *)xm_alloc(sizeof(long long) * (size_t)(nv + 2)), *S = (long long *)xm_alloc(sizeof(long long) * (size_t)(nv + 2));
    /* V em ordem decrescente: x/1, x/2, ..., x/r, depois x/r-1 ... 1 */
    long long k = 0;
    for (long long i = 1; i <= r; i++) V[k++] = x / i;
    for (long long v = V[k - 1] - 1; v >= 1; v--) V[k++] = v;
    const long long n = k;
    for (long long i = 0; i < n; i++) S[i] = V[i] - 1;
#define XM_IDX(v) ((v) <= x / r ? n - (v) : (x / (v)) - 1)
    for (long long p = 2; p <= r; p++) {
        if (S[XM_IDX(p)] == S[XM_IDX(p - 1)]) continue;
        const long long sp = S[XM_IDX(p - 1)], p2 = p * p;
        for (long long i = 0; i < n && V[i] >= p2; i++) S[i] -= S[XM_IDX(V[i] / p)] - sp;
        xm_tick();
    }
    const long long res = S[0];
#undef XM_IDX
    xm_free(V); xm_free(S);
    return res;
}
/* crivo segmentado: chama f para cada primo em [a, b] (b - a ate alguns milhoes) */
static long long xm_sieve_range(long long a, long long b, void (*f)(long long, void *), void *ctx) {
    if (a < 2) a = 2;
    if (b < a) return 0;
    long long r = (long long)sqrtl((long double)b) + 1;
    unsigned char *small = (unsigned char *)xm_alloc((size_t)r + 1), *seg = (unsigned char *)xm_alloc((size_t)(b - a + 1));
    long long cnt = 0;
    for (long long i = 2; i <= r; i++) if (!small[i]) {
        for (long long j = i * i; j <= r; j += i) small[j] = 1;
        long long st = (a + i - 1) / i * i; if (st < i * i) st = i * i;
        for (long long j = st; j <= b; j += i) seg[j - a] = 1;
        xm_tick();
    }
    for (long long i = 0; i <= b - a; i++) if (!seg[i]) { cnt++; if (f) f(a + i, ctx); }
    xm_free(small); xm_free(seg);
    return cnt;
}
