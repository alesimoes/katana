/* ---------- compute: teoria dos numeros, combinatoria, corpos finitos ---------- */
static int kz_mr64(uint64_t n, uint64_t a) {      /* passa no teste de Miller-Rabin na base a? */
    if (a % n == 0) return 1;
    uint64_t d = n - 1; const int s = __builtin_ctzll(d); d >>= s; uint64_t x = kc_pm64(a, d, n);
    if (x == 1 || x == n - 1) return 1;
    for (int i = 1; i < s; i++) { x = kc_mm64(x, x, n); if (x == n - 1) return 1; }
    return 0;
}
static int kz_prime64(uint64_t n) {      /* exato para todo n de 64 bits (as 12 primeiras bases) */
    static const int p[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};
    if (n < 2) return 0;
    for (int i = 0; i < 12; i++) if (n % (uint64_t)p[i] == 0) return n == (uint64_t)p[i];
    for (int i = 0; i < 12; i++) if (!kz_mr64(n, (uint64_t)p[i])) return 0;
    return 1;
}
static int kz_jacobi(const Kb *a, const Kb *n) {      /* n impar > 0 */
    Kb *x = kb_mod(a, n), *y = (Kb *)n; int r = 1;
    while (x->n) {
        long s = 0; while (!kb_bit(x, s)) s++;
        x = kb_shra(x, s); const int m = (int)(kb_lo64(y) & 7); if ((s & 1) && (m == 3 || m == 5)) r = -r;
        if ((kb_lo64(x) & 3) == 3 && (m & 3) == 3) r = -r;
        Kb *t = kb_mod(y, x); y = x; x = t; kc_tick();
    }
    return kb_is1(y) ? r : 0;
}
static int kz_lucas(const Kb *n) {      /* Lucas forte com os parametros de Selfridge */
    int64_t D = 5; for (;; D = D > 0 ? -D - 2 : -D + 2) { const int j = kz_jacobi(kb_i64(D), n); if (j < 0) break; if (!j && kb_cmpa(kb_i64(D), n)) return 0; if (D == 21) { Kb *r = kb_isqrt(n); if (!kb_cmp(kb_mul(r, r), n)) return 0; } }
    const Kb *Q = kb_i64((1 - D) / 4), *np = kb_add(n, kb_u64(1)); long s = 0; while (!kb_bit(np, s)) s++;
    const Kb *d = kb_shra(np, s); Kb *U = kb_u64(1), *V = kb_u64(1), *q = kb_mod(Q, n); const Kb *Qm = q;
    #define KZ_HALF(x) (kb_odd(x) ? kb_shra(kb_add(x, n), 1) : kb_shra(x, 1))
    for (long i = kb_bits(d) - 2; i >= 0; i--) {
        U = kb_mod(kb_mul(U, V), n); V = kb_mod(kb_sub(kb_mul(V, V), kb_shl(q, 1)), n); q = kb_mod(kb_mul(q, q), n);
        if (kb_bit(d, i)) { Kb *u = kb_mod(kb_add(U, V), n), *v = kb_mod(kb_add(kb_muls(U, D), V), n); U = KZ_HALF(u); V = KZ_HALF(v); q = kb_mod(kb_mul(q, Qm), n); }
        kc_tick();
    }
    if (!U->n || !V->n) return 1;
    for (long i = 1; i < s; i++) { V = kb_mod(kb_sub(kb_mul(V, V), kb_shl(q, 1)), n); if (!V->n) return 1; q = kb_mod(kb_mul(q, q), n); }
    return 0;
}
static int kz_prime(const Kb *n) {      /* 64 bits: prova; acima: Baillie-PSW (sem contraexemplo conhecido) mais 8 bases */
    if (n->neg) return 0;
    if (n->n <= 2) return kz_prime64(kb_lo64(n));
    if (!kb_odd(n)) return 0;
    for (int64_t p = 3; p < 2000; p += 2) { Kb *q = kb_copy(n); if (!kb_divs(q, (uint32_t)p)) return 0; }
    const Kb *n1 = kb_sub(n, kb_u64(1)); long s = 0; while (!kb_bit(n1, s)) s++;
    const Kb *d = kb_shra(n1, s); static const int bs[] = {2, 3, 5, 7, 11, 13, 17, 19};
    for (int i = 0; i < 8; i++) {
        Kb *x = kb_modpow(kb_u64((uint64_t)bs[i]), d, n); int ok = kb_is1(x) || !kb_cmp(x, n1);
        for (long k = 1; k < s && !ok; k++) { x = kb_mod(kb_mul(x, x), n); ok = !kb_cmp(x, n1); }
        if (!ok) return 0;
        if (!i && !kz_lucas(n)) return 0;
    }
    return 1;
}
static Kb *kz_next(const Kb *n, int dir) {
    Kb *x = (Kb *)n; if (dir < 0 && kb_cmp(n, kb_u64(2)) <= 0) kc_fail("there is no prime below 2. Next: use a larger number");
    if (dir > 0 && kb_cmp(n, kb_u64(2)) < 0) return kb_u64(2);
    if (dir < 0 && kb_cmp(n, kb_u64(3)) == 0) return kb_u64(2);
    x = kb_add(x, kb_i64(kb_odd(x) ? 2 * dir : dir));
    while (!kz_prime(x)) { x = kb_add(x, kb_i64(2 * dir)); kc_tick(); }
    return x;
}
/* rho de Pollard (Brent) em Montgomery; devolve um divisor proprio de n (composto, impar) */
static Kb *kz_rho(const Kb *n) {
    KcMont M; km_init(&M, n); const int w = M.n; const size_t sz = (size_t)w * 8;
    uint64_t *y = (uint64_t *)kc_zero(sz), *x = (uint64_t *)kc_zero(sz), *q = (uint64_t *)kc_zero(sz), *ys = (uint64_t *)kc_zero(sz), *d = (uint64_t *)kc_zero(sz), *t = (uint64_t *)kc_zero(sz + 16), *c = (uint64_t *)kc_zero(sz), *one = (uint64_t *)kc_zero(sz);
    km_enter(&M, one, kb_u64(1));
    #define KZ_F(v) do { km_mul(&M, v, v, v, t); uint64_t k_ = 0; for (int i_ = 0; i_ < w; i_++) { const KcU128 z_ = (KcU128)v[i_] + c[i_] + k_; v[i_] = (uint64_t)z_; k_ = (uint64_t)(z_ >> 64); } if (k_ || km_ge(v, M.m, w)) km_subn(v, M.m, w); } while (0)
    #define KZ_D(o, a, b) do { if (km_ge(a, b, w)) { memcpy(o, a, sz); km_subn(o, b, w); } else { memcpy(o, b, sz); km_subn(o, a, w); } } while (0)
    for (uint64_t cc = 1;; cc++) {
        km_enter(&M, c, kb_u64(cc)); km_enter(&M, y, kb_u64(2)); memcpy(q, one, sz); Kb *g = kb_u64(1);
        for (uint64_t r = 1; kb_is1(g); r *= 2) {
            memcpy(x, y, sz); for (uint64_t i = 0; i < r; i++) KZ_F(y);
            for (uint64_t k = 0; k < r && kb_is1(g); k += 256) {
                memcpy(ys, y, sz);
                for (uint64_t i = 0; i < 256 && i < r - k; i++) { KZ_F(y); KZ_D(d, x, y); km_mul(&M, q, q, d, t); }
                const KcMark mk = kc_mark(); g = kb_gcd(km_to(q, w), n); if (kb_is1(g)) { kc_release(mk); g = kc_one(); }
            }
        }
        if (!kb_cmp(g, n) || !g->n) do { KZ_F(ys); KZ_D(d, x, ys); g = kb_gcd(km_to(d, w), n); } while (kb_is1(g));
        if (kb_cmp(g, n) && g->n) return g;
    }
}
typedef struct { Kb *p; int e; } KzF;
static void kz_push(KzF *f, int *k, Kb *p, int e) { for (int i = 0; i < *k; i++) if (!kb_cmp(f[i].p, p)) { f[i].e += e; return; } if (*k < 256) { f[*k].p = p; f[(*k)++].e = e; } }
static void kz_split(const Kb *n, int e, KzF *f, int *k) {
    if (kb_is1(n)) return;
    if (kz_prime(n)) { kz_push(f, k, (Kb *)n, e); return; }
    for (int r = 2; r < 60 && r < kb_bits(n); r = r == 2 ? 3 : r + 2) { Kb *s = kb_iroot(n, r); if (!kb_cmp(kb_pow(s, (uint64_t)r), n)) { kz_split(s, e * r, f, k); return; } }
    if (kb_bits(n) > 200) kc_note("factoring a number of %ld digits with no small factor may not finish in the time limit", kb_ndig(n));
    Kb *d = kz_rho(n); kz_split(d, e, f, k); kz_split(kb_div(n, d), e, f, k);
}
static int kzf_cmp(const void *a, const void *b) { return kb_cmp(((const KzF *)a)->p, ((const KzF *)b)->p); }
static KzF *kz_factor(const Kb *n, int *k) {      /* n > 0 */
    KzF *f = (KzF *)kc_alloc(256 * sizeof *f); *k = 0; Kb *m = kb_copy(n);
    for (uint32_t p = 2; p < 5000 && m->n; p += p == 2 ? 1 : 2) for (;;) { Kb *q = kb_copy(m); if (kb_divs(q, p)) break; m = q; kz_push(f, k, kb_u64(p), 1); }
    kz_split(m, 1, f, k); qsort(f, (size_t)*k, sizeof *f, kzf_cmp); return f;
}
static Kb *kz_pos(const KcV *v, const char *what) { Kb *b = kv_big(v, what); if (kb_sgn(b) <= 0) kc_fail("%s must be a positive integer. Next: pass a number above 0", what); return b; }
static Kb *kz_modulus(const KcV *v) { Kb *b = kv_big(v, "the modulus"); if (kb_sgn(b) <= 0) kc_fail("the modulus must be positive. Next: pass a modulus of 1 or more"); return b; }
static KcV *kz_factorv(const Kb *n) {
    if (kb_sgn(n) == 0) kc_fail("0 has no factorization. Next: pass a nonzero integer");
    int k; KzF *f = kz_factor(kb_abs(n), &k); KcV *r = kv_list(k + n->neg); int o = 0;
    if (n->neg) { r->l.v[o] = kv_list(2); r->l.v[o]->l.v[0] = kv_i(-1); r->l.v[o++]->l.v[1] = kv_i(1); }
    for (int i = 0; i < k; i++) { r->l.v[o] = kv_list(2); r->l.v[o]->l.v[0] = kv_b(f[i].p); r->l.v[o++]->l.v[1] = kv_i(f[i].e); }
    return r;
}
static Kb *kz_totient(const Kb *n) { int k; KzF *f = kz_factor(n, &k); Kb *r = kb_u64(1); for (int i = 0; i < k; i++) r = kb_mul(r, kb_mul(kb_sub(f[i].p, kb_u64(1)), kb_pow(f[i].p, (uint64_t)f[i].e - 1))); return r; }
static Kb *kz_carmichael(const Kb *n) {
    int k; KzF *f = kz_factor(n, &k); Kb *r = kb_u64(1);
    for (int i = 0; i < k; i++) { Kb *t = kb_mul(kb_sub(f[i].p, kb_u64(1)), kb_pow(f[i].p, (uint64_t)f[i].e - 1)); if (f[i].p->n == 1 && f[i].p->d[0] == 2 && f[i].e > 2) t = kb_shra(t, 1); r = kb_mul(r, kb_div(t, kb_gcd(r, t))); }
    return r;
}
static Kb *kz_sigma(const Kb *n, uint64_t j) {
    int k; KzF *f = kz_factor(n, &k); Kb *r = kb_u64(1);
    for (int i = 0; i < k; i++) { if (!j) { r = kb_muls(r, f[i].e + 1); continue; } Kb *p = kb_pow(f[i].p, j); r = kb_mul(r, kb_div(kb_sub(kb_pow(p, (uint64_t)f[i].e + 1), kb_u64(1)), kb_sub(p, kb_u64(1)))); }
    return r;
}
static int kvq_cmp(const void *a, const void *b) { return kv_cmp(*(KcV *const *)a, *(KcV *const *)b); }
static KcV *kz_divisors(const Kb *n) {
    int k; KzF *f = kz_factor(n, &k); double c = 1; for (int i = 0; i < k; i++) c *= f[i].e + 1;
    if (c > 100000) kc_fail("there are %.0f divisors, too many to list. Next: use numdivisors(n) or sigma(n)", c);
    KcV *r = kv_list((int)c); int m = 1; r->l.v[0] = kv_i(1);
    for (int i = 0; i < k; i++) { const int m0 = m; Kb *p = kb_u64(1); for (int e = 1; e <= f[i].e; e++) { p = kb_mul(p, f[i].p); for (int j = 0; j < m0; j++) r->l.v[m++] = kv_b(kb_mul(r->l.v[j]->q.n, p)); } }
    qsort(r->l.v, (size_t)m, sizeof(KcV *), kvq_cmp); return r;
}
static Kb *kz_order(const Kb *a, const Kb *n) {
    if (!kb_is1(kb_gcd(kb_mod(a, n), n)) && !kb_is1(n)) kc_fail("the order exists only when a and n have no common factor. Next: check gcd(a, n)");
    Kb *o = kz_carmichael(n); int k; KzF *f = kz_factor(o, &k);
    for (int i = 0; i < k; i++) for (int e = 0; e < f[i].e; e++) { Kb *t = kb_div(o, f[i].p); if (kb_cmp(kb_modpow(a, t, n), kb_mod(kb_u64(1), n))) break; o = t; }
    return o;
}
static Kb *kz_primroot(const Kb *n) {
    Kb *phi = kz_totient(n); int k; KzF *f = kz_factor(phi, &k);
    if (kb_cmp(kz_carmichael(n), phi)) kc_fail("this modulus has no primitive root (only 1, 2, 4, p^k and 2 p^k have). Next: use another modulus");
    if (kb_lo64(n) <= 2 && n->n <= 1) return kb_u64(kb_lo64(n) - 1);
    for (uint64_t g = 2;; g++) { Kb *G = kb_u64(g); if (!kb_is1(kb_gcd(G, n))) continue; int ok = 1; for (int i = 0; i < k && ok; i++) if (kb_is1(kb_modpow(G, kb_div(phi, f[i].p), n))) ok = 0; if (ok) return G; kc_tick(); }
}
static Kb *kz_sqrtmod(const Kb *a, const Kb *p) {      /* Tonelli-Shanks, p primo; NULL sem raiz */
    a = kb_mod(a, p); if (!a->n || p->d[0] == 2) return (Kb *)a;
    if (kz_jacobi(a, p) != 1) return NULL;
    const Kb *p1 = kb_sub(p, kb_u64(1)); long s = 0; while (!kb_bit(p1, s)) s++;
    const Kb *q = kb_shra(p1, s); Kb *z = kb_u64(2); while (kz_jacobi(z, p) != -1) z = kb_add(z, kb_u64(1));
    Kb *c = kb_modpow(z, q, p), *r = kb_modpow(a, kb_shra(kb_add(q, kb_u64(1)), 1), p), *t = kb_modpow(a, q, p); long m = s;
    while (!kb_is1(t)) {
        long i = 0; Kb *u = t; while (!kb_is1(u)) { u = kb_mod(kb_mul(u, u), p); i++; }
        Kb *b = c; for (long j = 0; j < m - i - 1; j++) b = kb_mod(kb_mul(b, b), p);
        r = kb_mod(kb_mul(r, b), p); c = kb_mod(kb_mul(b, b), p); t = kb_mod(kb_mul(t, c), p); m = i; kc_tick();
    }
    Kb *o = kb_sub(p, r); return kb_cmp(o, r) < 0 ? o : r;
}
typedef struct { uint64_t k, v; } KzH;
static int kzh_cmp(const void *a, const void *b) { const KzH *x = (const KzH *)a, *y = (const KzH *)b; return x->k < y->k ? -1 : x->k > y->k ? 1 : x->v < y->v ? -1 : 1; }
/* log discreto: g^x = h mod n, Pohlig-Hellman com passo de bebe por fator primo; n < 2^63 */
static KcV *kz_dlog(const Kb *gb, const Kb *hb, const Kb *nb) {
    if (!kb_fits64(nb)) kc_fail("dlog accepts a modulus below 2^63. Next: use a smaller modulus");
    const uint64_t n = kb_lo64(nb), g = kb_lo64(kb_mod(gb, nb)), h = kb_lo64(kb_mod(hb, nb)), N = kb_lo64(kz_order(gb, nb)); int k; KzF *f = kz_factor(kb_u64(N), &k); Kb *x = kb_u64(0), *m = kb_u64(1);
    for (int i = 0; i < k; i++) {
        const uint64_t p = kb_lo64(f[i].p); uint64_t pe = 1; for (int e = 0; e < f[i].e; e++) pe *= p;
        if (p > ((uint64_t)1 << 44)) kc_fail("the order of g has a prime factor of %d bits, too large for a discrete logarithm here. Next: use a smaller group", (int)kb_bits(f[i].p));
        const uint64_t gi = kc_pm64(g, N / pe, n), hi = kc_pm64(h, N / pe, n), gp = kc_pm64(gi, pe / p, n); uint64_t xi = 0, pk = 1; const uint64_t s = (uint64_t)sqrt((double)p) + 1;
        KzH *t = (KzH *)kc_alloc(s * sizeof *t); uint64_t v = 1; for (uint64_t j = 0; j < s; j++) { t[j].k = v; t[j].v = j; v = kc_mm64(v, gp, n); kc_tick(); }
        qsort(t, s, sizeof *t, kzh_cmp); const uint64_t st = kc_pm64(gp, p - s % p, n);
        for (int e = 0; e < f[i].e; e++) {
            uint64_t y = kc_mm64(hi, kc_pm64(gi, pe - xi % pe, n), n); y = kc_pm64(y, pe / pk / p, n); uint64_t j = 0; int ok = 0;
            for (; j <= s && !ok; j++) { size_t a = 0, b = s; while (a < b) { const size_t c = (a + b) / 2; if (t[c].k < y) a = c + 1; else b = c; } if (a < s && t[a].k == y) { xi += (j * s + t[a].v) % p * pk; ok = 1; break; } y = kc_mm64(y, st, n); kc_tick(); }
            if (!ok) return NULL;
            pk *= p;
        }
        Kb *P = kb_u64(pe), *iv = kb_modinv(m, P); x = kb_add(x, kb_mul(m, kb_mod(kb_mul(kb_sub(kb_u64(xi), x), iv ? iv : kb_u64(0)), P))); m = kb_mul(m, P);
    }
    x = kb_mod(x, m); return kc_pm64(g, kb_lo64(x), n) == h ? kv_b(x) : NULL;
}
static unsigned char *kz_sieve(int64_t n) {      /* bit i: 2i+1 composto */
    if (n > 1000000000) kc_fail("the limit for listing or counting primes is 1e9. Next: use a smaller range, or isprime/nextprime for single numbers");
    unsigned char *s = (unsigned char *)kc_zero((size_t)n / 16 + 2);
    for (int64_t i = 3; i * i <= n; i += 2) if (!(s[i >> 4] >> ((i >> 1) & 7) & 1)) { for (int64_t j = i * i; j <= n; j += 2 * i) s[j >> 4] |= (unsigned char)(1 << ((j >> 1) & 7)); kc_tickn((unsigned)(n / i / 8)); }
    return s;
}
#define KZ_ISP(s, i) ((i) == 2 || ((i) > 1 && ((i) & 1) && !((s)[(i) >> 4] >> (((i) >> 1) & 7) & 1)))
static int64_t kz_primepi(int64_t n) {
    if (n < 2) return 0;
    const unsigned char *s = kz_sieve(n); int64_t c = 1; for (int64_t i = 3; i <= n; i += 2) if (KZ_ISP(s, i)) c++;
    return c;
}
/* produto lo..hi por arvore */
static Kb *kz_prodr(uint64_t lo, uint64_t hi) { if (lo > hi) return kb_u64(1); if (hi - lo < 4) { Kb *r = kb_u64(lo); while (lo < hi) r = kb_mul(r, kb_u64(++lo)); return r; } const uint64_t m = (lo + hi) / 2; return kb_mul(kz_prodr(lo, m), kz_prodr(m + 1, hi)); }
static Kb *kz_fact(int64_t n) { if (n > 200000) kc_fail("the factorial of a number above 200000 is too long. Next: use lgamma(n + 1) for its logarithm"); return kz_prodr(1, (uint64_t)n); }
static Kb *kz_binom(const Kb *n, int64_t k) {
    if (k < 0 || (!n->neg && kb_cmp(n, kb_i64(k)) < 0)) return kb_u64(0);
    if (!n->neg) { Kb *o = kb_sub(n, kb_i64(k)); if (kb_cmp(o, kb_i64(k)) < 0) k = kb_i(o); }
    if (k > 200000) kc_fail("this binomial is too long to write. Next: use lgamma for its logarithm");
    Kb *r = kb_u64(1);
    if (kb_fits64(n) && !n->neg) return kb_div(kz_prodr(kb_lo64(n) - (uint64_t)k + 1, kb_lo64(n)), kz_fact(k));
    for (int64_t i = 0; i < k; i++) r = kb_div(kb_mul(r, kb_sub(n, kb_i64(i))), kb_i64(i + 1));
    return r;
}
static void kz_fib(uint64_t n, Kb **a, Kb **b) {      /* F(n), F(n+1) */
    if (!n) { *a = kb_u64(0); *b = kb_u64(1); return; }
    Kb *x, *y; kz_fib(n / 2, &x, &y); Kb *c = kb_mul(x, kb_sub(kb_shl(y, 1), x)), *d = kb_add(kb_mul(x, x), kb_mul(y, y));
    if (n & 1) { *a = d; *b = kb_add(c, d); } else { *a = c; *b = d; }
}
static KcV *kz_bernoulli(int n) {      /* pelos numeros tangentes: exato, O(n^2) */
    if (n == 1) return kv_ii(-1, 2);
    if (!n) return kv_i(1);
    if (n & 1) return kv_i(0);
    const int m = n / 2; Kb **T = (Kb **)kc_alloc((size_t)(m + 1) * sizeof *T); T[1] = kb_u64(1);
    for (int k = 2; k <= m; k++) T[k] = kb_muls(T[k - 1], k - 1);
    for (int k = 2; k <= m; k++) for (int j = k; j <= m; j++) { T[j] = kb_add(kb_muls(T[j - 1], j - k), kb_muls(T[j], j - k + 2)); kc_tick(); }
    Kb *f = kb_shl(kb_u64(1), n); KcV *r = kv_q(kb_muls(T[m], n), kb_mul(f, kb_sub(f, kb_u64(1)))); return m & 1 ? r : kv_neg(r);
}
static Kb *kz_partitions(int n) {
    Kb **p = (Kb **)kc_alloc((size_t)(n + 1) * sizeof *p); p[0] = kb_u64(1);
    for (int i = 1; i <= n; i++) { Kb *s = kb_u64(0); for (int k = 1;; k++) { const int a = i - k * (3 * k - 1) / 2, b = i - k * (3 * k + 1) / 2; if (a < 0) break; Kb *t = b >= 0 ? kb_add(p[a], p[b]) : p[a]; s = k & 1 ? kb_add(s, t) : kb_sub(s, t); kc_tick(); } p[i] = s; }
    return p[n];
}
static Kb **kz_stirling2(int n) { Kb **s = (Kb **)kc_alloc((size_t)(n + 2) * sizeof *s); for (int i = 0; i <= n; i++) s[i] = kb_u64(!i); for (int i = 1; i <= n; i++) { for (int k = i; k; k--) s[k] = kb_add(kb_muls(s[k], k), s[k - 1]); s[0] = kb_u64(0); kc_tick(); } return s; }

/* ---- polinomios em GF(p): coeficientes Kb do grau 0 para cima ---- */
typedef struct { Kb **c; int n; } KzP;
static KzP kzp_new(int n) { KzP p = {(Kb **)kc_alloc((size_t)(n > 0 ? n : 1) * sizeof(Kb *)), n}; for (int i = 0; i < n; i++) p.c[i] = kb_u64(0); return p; }
static KzP kzp_trim(KzP p) { while (p.n && !p.c[p.n - 1]->n) p.n--; return p; }
static KzP kzp_from(const KcV *v, const Kb *p) {      /* lista do maior grau para o menor */
    if (v->t != KT_LIST) kc_fail("a polynomial over GF(p) is a list of integers, highest degree first: x^2+1 is [1, 0, 1]. Next: pass it that way");
    KzP r = kzp_new(v->l.n); for (int i = 0; i < r.n; i++) r.c[r.n - 1 - i] = kb_mod(kv_big(v->l.v[i], "a coefficient"), p);
    return kzp_trim(r);
}
static KcV *kzp_to(KzP p) { if (!p.n) { KcV *z = kv_list(1); z->l.v[0] = kv_i(0); return z; } KcV *r = kv_list(p.n); for (int i = 0; i < p.n; i++) r->l.v[i] = kv_b(p.c[p.n - 1 - i]); return r; }
static KzP kzp_add(KzP a, KzP b, const Kb *p, int sg) { KzP r = kzp_new(a.n > b.n ? a.n : b.n); for (int i = 0; i < r.n; i++) { Kb *x = i < a.n ? a.c[i] : kb_u64(0), *y = i < b.n ? b.c[i] : kb_u64(0); r.c[i] = kb_mod(sg > 0 ? kb_add(x, y) : kb_sub(x, y), p); } return kzp_trim(r); }
static KzP kzp_mul(KzP a, KzP b, const Kb *p) {
    if (!a.n || !b.n) return kzp_new(0);
    KzP r = kzp_new(a.n + b.n - 1); for (int i = 0; i < a.n; i++) for (int j = 0; j < b.n; j++) r.c[i + j] = kb_add(r.c[i + j], kb_mul(a.c[i], b.c[j]));
    for (int i = 0; i < r.n; i++) r.c[i] = kb_mod(r.c[i], p);
    kc_tick(); return kzp_trim(r);
}
static void kzp_div(KzP a, KzP b, const Kb *p, KzP *q, KzP *r) {
    if (!b.n) kc_fail("division by the zero polynomial. Next: check the divisor");
    Kb *iv = kb_modinv(b.c[b.n - 1], p); if (!iv) kc_fail("the leading coefficient has no inverse modulo p. Next: use a prime p");
    KzP t = kzp_new(a.n), s = kzp_new(a.n >= b.n ? a.n - b.n + 1 : 0); memcpy(t.c, a.c, (size_t)a.n * sizeof(Kb *));
    for (int i = a.n - b.n; i >= 0; i--) { Kb *k = kb_mod(kb_mul(t.c[i + b.n - 1], iv), p); s.c[i] = k; if (k->n) for (int j = 0; j < b.n; j++) t.c[i + j] = kb_mod(kb_sub(t.c[i + j], kb_mul(k, b.c[j])), p); }
    kc_tick(); if (q) *q = kzp_trim(s);
    if (r) *r = kzp_trim(t);
}
static KzP kzp_monic(KzP a, const Kb *p) { if (!a.n) return a; Kb *iv = kb_modinv(a.c[a.n - 1], p); if (!iv) kc_fail("the leading coefficient has no inverse modulo p. Next: use a prime p"); KzP r = kzp_new(a.n); for (int i = 0; i < a.n; i++) r.c[i] = kb_mod(kb_mul(a.c[i], iv), p); return r; }
static KzP kzp_gcd(KzP a, KzP b, const Kb *p) { while (b.n) { KzP r; kzp_div(a, b, p, NULL, &r); a = b; b = r; } return kzp_monic(a, p); }
static KzP kzp_powmod(KzP a, const Kb *e, KzP m, const Kb *p) {
    KzP r = kzp_new(1); r.c[0] = kb_u64(1); kzp_div(r, m, p, NULL, &r); kzp_div(a, m, p, NULL, &a);
    for (long i = kb_bits(e) - 1; i >= 0; i--) { kzp_div(kzp_mul(r, r, p), m, p, NULL, &r); if (kb_bit(e, i)) kzp_div(kzp_mul(r, a, p), m, p, NULL, &r); }
    return r;
}
static KzP kzp_inv(KzP a, KzP m, const Kb *p) {
    KzP r0 = m, r1, t0 = kzp_new(0), t1 = kzp_new(1); t1.c[0] = kb_u64(1); kzp_div(a, m, p, NULL, &r1);
    while (r1.n > 1) { KzP q, r; kzp_div(r0, r1, p, &q, &r); KzP t = kzp_add(t0, kzp_mul(q, t1, p), p, -1); t0 = t1; t1 = t; r0 = r1; r1 = r; }
    if (!r1.n) kc_fail("this element has no inverse modulo the given polynomial. Next: check that the modulus is irreducible (gfirreducible) and the element is not 0");
    KzP k = kzp_new(1); k.c[0] = kb_modinv(r1.c[0], p); if (!k.c[0]) kc_fail("p must be prime. Next: check isprime(p)"); return kzp_mul(t1, k, p);
}
static int kzp_irred(KzP f, const Kb *p) {      /* Rabin */
    const int n = f.n - 1; if (n < 1) return 0;
    KzP x = kzp_new(2); x.c[1] = kb_u64(1); KzP h = x; int k; KzF *q = kz_factor(kb_u64((uint64_t)n), &k);
    for (int i = 1; i <= n; i++) {
        h = kzp_powmod(h, p, f, p);
        for (int j = 0; j < k; j++) if (i == n / (int)kb_lo64(q[j].p) && i != n && kzp_gcd(f, kzp_add(h, x, p, -1), p).n > 1) return 0;
    }
    KzP r; kzp_div(kzp_add(h, x, p, -1), f, p, NULL, &r); return !r.n;
}
