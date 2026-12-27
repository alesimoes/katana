/* ---------- math/ops_nt.c: operacoes de teoria dos numeros da ferramenta AdvancedMath ---------- */
typedef struct { const char *name, *area, *args, *what; void (*fn)(void); } XmOp;
typedef struct { const char *json, *expect; } XmTest;

static void xo_isprime(void) {
    Xz n = {0}; xz_arg_key(&n, "n");
    xm_ps("n = "); xm_put_z(&n); xm_ps("\n");
    int pe = 0; const int ll = xz_cmp_i(&n, 7) > 0 ? xz_lucas_lehmer(&n, &pe) : -1;
    if (ll >= 0) { xm_p("%s: n = 2^%d - 1, %s (Lucas-Lehmer test, a proof)\n", ll ? "prime" : "composite", pe, ll ? "a Mersenne prime" : (xm_isprime64((uint64_t)pe) ? "the Lucas-Lehmer residue is not 0" : "the exponent is composite, so 2^p-1 is composite")); return; }
    const int r = xz_isprime(&n);
    if (!r) {
        xm_ps("composite");
        xm_primes_init();
        for (int i = 0; i < 2000; i++) if (xz_cmp_i(&n, g_xm_pr[i]) > 0 && xz_mod_u32(&n, g_xm_pr[i]) == 0) { xm_p(" (divisible by %u)", g_xm_pr[i]); break; }
        xm_ps("\n"); return;
    }
    if (r == 2) { xm_ps("prime (proven: deterministic test, exact below 2^64)\n"); return; }
    XmS cert = {0};
    if (xz_pocklington(&n, 0, &cert)) xm_p("prime (proven: %s)\n", xs_str(&cert));
    else xm_ps("probable prime (BPSW: Miller-Rabin base 2 + strong Lucas; no counterexample is known, but this is not a proof; a proof needs n-1 or n+1 to be factored far enough, or ECPP)\n");
}
static void xo_factor(void) {
    Xz n = {0}; xz_arg_key(&n, "n");
    if (xz_is0(&n)) { xm_ps("0 has no factorization (every integer divides 0)\n"); return; }
    g_xm_soft = g_xm.deadline - 0.08 * (g_xm.deadline - g_xm.t0);
    XmFacs F; xz_factor(&n, &F);
    xm_put_z(&n); xm_ps(" = "); if (n.s) xm_ps("-1 * ");
    if (xz_cmp_i(&n, 1) == 0 || xz_cmp_i(&n, -1) == 0) xm_ps("1");
    xf_print(&F); xm_ps("\n");
    int probable = 0; for (int i = 0; i < F.n; i++) if (!F.f[i].proven) probable = 1;
    if (F.method[0]) xm_p("methods: %s\n", F.method);
    if (probable) { xm_ps("probable primes (BPSW, not proven):"); for (int i = 0; i < F.n; i++) if (!F.f[i].proven) { xm_ps(" "); xm_put_z(&F.f[i].p); } xm_ps("\n"); }
    if (F.nrest) xm_p("INCOMPLETE: the composite cofactor could not be split in %.0f ms (no factor below ~%s digits found by ECM). Pass a larger time_ms (up to 120000) to keep trying.\n", xm_elapsed_ms(), F.method[0] && strstr(F.method, "ECM") ? "25" : "20");
    xf_free(&F); xz_free(&n);
}
static void xo_nextprime(int dir) {
    Xz n = {0}; xz_arg_key(&n, "n");
    if (dir < 0 && xz_cmp_i(&n, 2) <= 0) xm_fail("there is no prime below 2.");
    xz_add_i(&n, &n, dir);
    if (dir > 0 && xz_cmp_i(&n, 2) <= 0) { xm_ps("2\n"); return; }
    if (!xz_odd(&n) && xz_cmp_i(&n, 2) != 0) xz_add_i(&n, &n, dir);
    while (!xz_isprime(&n)) { xz_add_i(&n, &n, 2 * dir); xm_tick(); }
    xm_put_z(&n); xm_ps(xz_bits(&n) > 64 ? " (probable prime, BPSW)\n" : "\n");
}
static void xo_next_prime(void) { xo_nextprime(1); }
static void xo_prev_prime(void) { xo_nextprime(-1); }
static void xo_prime_pi(void) {
    Xz n = {0}; xz_arg_key(&n, "n");
    if (xz_cmp_i(&n, 1000000000000LL) > 0) xm_fail("prime_pi goes up to 10^12 here (Lucy's O(n^(3/4)) method). For larger n give an estimate with li(n), or ask for a smaller bound.");
    const long long x = xz_get_i64(&n);
    xm_p("pi(%lld) = %lld (number of primes <= n, exact)\n", x, xm_prime_pi(x));
    if (x > 10) xm_p("compare: n/ln(n) = %.6g\n", (double)x / log((double)x));
}
typedef struct { long long need, ans; } XpNth;
static void xp_cb_nth(long long p, void *c) { XpNth *s = (XpNth *)c; if (s->need > 0 && --s->need == 0) s->ans = p; }
static void xo_nth_prime(void) {
    const long long n = xa_int("n", 0);
    if (n < 1 || n > 2000000000LL) xm_fail("nth_prime needs 1 <= n <= 2*10^9.");
    if (n < 7) { static const int s[] = {2, 3, 5, 7, 11, 13}; xm_p("prime number %lld is %d\n", n, s[n - 1]); return; }
    const double ln = log((double)n), lln = log(ln);
    long long lo = (long long)(n * (ln + lln - 1.0));          /* Dusart: p_n > n(ln n + ln ln n - 1) para n >= 6 */
    XpNth st = {n - xm_prime_pi(lo), 0};
    while (!st.ans) { xm_sieve_range(lo + 1, lo + 2000000, xp_cb_nth, &st); lo += 2000000; }
    xm_p("prime number %lld is %lld\n", n, st.ans);
}
typedef struct { int n, lim; } XpList;
static void xp_cb_print(long long p, void *c) { XpList *l = (XpList *)c; if (l->n < l->lim) xm_p("%s%lld", l->n ? ", " : "", p); l->n++; }
static void xo_primes(void) {
    Xz a = {0}, b = {0}; xz_arg(&a, xa_str("from", "2"), "from"); xz_arg(&b, xa_str("to", NULL), "to");
    if (!xz_fits64(&a) || !xz_fits64(&b) || xz_get_i64(&b) > 4000000000000000000LL) xm_fail("primes: from and to must be below 4*10^18.");
    const long long A = xz_get_i64(&a), B = xz_get_i64(&b);
    if (B - A > 50000000) xm_fail("primes: the range has more than 5*10^7 numbers; ask for a narrower range, or use prime_pi for a count.");
    XpList l = {0, (int)xa_int("limit", 200)};
    xm_p("primes in [%lld, %lld]: ", A, B);
    const long long cnt = xm_sieve_range(A, B, xp_cb_print, &l);
    if (cnt > l.lim) xm_p(", ... (%lld more)", cnt - l.lim);
    xm_p("\ncount: %lld\n", cnt);
}
static void xo_divisors(void) {
    Xz n = {0}; xz_arg_key(&n, "n"); n.s = 0;
    if (xz_is0(&n)) xm_fail("0 has infinitely many divisors.");
    XmFacs F; xz_factor_full(&n, &F, "divisors");
    Xz cnt = xz_of(1), sig = xz_of(1), t = {0}, u = {0};
    for (int i = 0; i < F.n; i++) {
        xz_mul_i(&cnt, &cnt, F.f[i].e + 1);
        xz_pow(&t, &F.f[i].p, (unsigned)F.f[i].e + 1); xz_add_i(&t, &t, -1); xz_add_i(&u, &F.f[i].p, -1); xz_div(&t, &t, &u); xz_mul(&sig, &sig, &t);
    }
    xm_ps("n = "); xf_print(&F); xm_ps("\nnumber of divisors: "); xm_put_z(&cnt); xm_ps("\nsum of divisors: "); xm_put_z(&sig);
    Xz two = {0}; xz_mul_i(&two, &n, 2);
    xm_p("  (%s)\n", !xz_cmp(&sig, &two) ? "perfect number" : xz_cmp(&sig, &two) > 0 ? "abundant" : "deficient");
    const long lim = (long)xa_int("limit", 500);
    if (xz_cmp_i(&cnt, 100000) <= 0) {
        long nd = (long)xz_get_i64(&cnt); Xz *d = (Xz *)xm_alloc(sizeof(Xz) * (size_t)nd); long k = 1; d[0] = xz_of(1);
        for (int i = 0; i < F.n; i++) { long cur = k; xz_set_i64(&t, 1); for (int e = 1; e <= F.f[i].e; e++) { xz_mul(&t, &t, &F.f[i].p); for (long j = 0; j < cur; j++) { d[k] = (Xz){0}; xz_mul(&d[k], &d[j], &t); k++; } } }
        for (long i = 1; i < k; i++) for (long j = i; j > 0 && xz_cmp(&d[j - 1], &d[j]) > 0; j--) { Xz s = d[j]; d[j] = d[j - 1]; d[j - 1] = s; }
        xm_ps("divisors: ");
        for (long i = 0; i < k && i < lim; i++) { if (i) xm_ps(", "); xm_put_z(&d[i]); }
        if (k > lim) xm_p(", ... (%ld more; pass limit)", k - lim);
        xm_ps("\n");
    }
    xf_free(&F);
}
static void xo_totient(void) {
    Xz n = {0}; xz_arg_key(&n, "n"); n.s = 0;
    if (xz_is0(&n)) xm_fail("totient of 0 is not defined.");
    XmFacs F; xz_factor_full(&n, &F, "totient");
    Xz phi = {0}, lam = {0}; xz_phi_from(&F, &phi); xz_lambda_from(&F, &lam);
    int mu = 1; for (int i = 0; i < F.n; i++) { if (F.f[i].e > 1) mu = 0; mu = -mu; } if (!F.n) mu = 1;
    int sqf = 1; for (int i = 0; i < F.n; i++) if (F.f[i].e > 1) sqf = 0;
    xm_ps("n = "); if (F.n) xf_print(&F); else xm_ps("1");
    xm_ps("\nEuler phi(n) = "); xm_put_z(&phi);
    xm_ps("\nCarmichael lambda(n) = "); xm_put_z(&lam);
    xm_p("\nMobius mu(n) = %d\nomega(n) (distinct primes) = %d\nsquarefree: %s\n", sqf ? mu : 0, F.n, sqf ? "yes" : "no");
    xf_free(&F);
}
static void xo_powmod(void) {
    Xz a = {0}, e = {0}, m = {0}, r = {0}; xz_arg_key(&a, "a"); xz_arg_key(&e, "e"); xz_arg_key(&m, "m");
    if (xz_sgn(&m) <= 0) xm_fail("m must be positive.");
    if (e.s) { if (!xz_invmod(&a, &a, &m)) xm_fail("a negative exponent needs a invertible mod m, and gcd(a, m) != 1."); e.s = 0; }
    xz_powmod(&r, &a, &e, &m); xm_put_z(&r); xm_ps("\n");
}
static void xo_invmod(void) {
    Xz a = {0}, m = {0}, r = {0}, g = {0}; xz_arg_key(&a, "a"); xz_arg_key(&m, "m");
    if (xz_sgn(&m) <= 0) xm_fail("m must be positive.");
    if (!xz_invmod(&r, &a, &m)) { xz_gcd(&g, &a, &m); xm_ps("no inverse: gcd(a, m) = "); xm_put_z(&g); xm_ps(" != 1\n"); return; }
    xm_put_z(&r); xm_ps("\n");
}
static void xo_gcd(void) {
    XJ *v = xa("values");
    if (v && v->t == XJ_ARR && v->n >= 2) {
        Xz g = {0}, l = xz_of(1), t = {0};
        for (int i = 0; i < v->n; i++) { xz_arg(&t, xj_text(v->v[i]), "values[i]"); xz_gcd(&g, &g, &t); xz_lcm(&l, &l, &t); }
        xm_ps("gcd = "); xm_put_z(&g); xm_ps("\nlcm = "); xm_put_z(&l); xm_ps("\n"); return;
    }
    Xz a = {0}, b = {0}, g = {0}, x = {0}, y = {0}, l = {0}; xz_arg_key(&a, "a"); xz_arg_key(&b, "b");
    xz_egcd(&g, &x, &y, &a, &b); xz_lcm(&l, &a, &b);
    xm_ps("gcd = "); xm_put_z(&g); xm_ps("\nlcm = "); xm_put_z(&l); xm_ps("\nBezout: ");
    xm_put_z(&g); xm_ps(" = ("); xm_put_z(&x); xm_ps(")*a + ("); xm_put_z(&y); xm_ps(")*b\n");
}
static void xo_crt(void) {
    XJ *r = xa("residues"), *m = xa("moduli");
    if (!r || !m || r->t != XJ_ARR || m->t != XJ_ARR || r->n != m->n || !r->n) xm_fail("crt needs residues and moduli: two lists of the same length, e.g. residues [2,3,2], moduli [3,5,7].");
    Xz x = xz_of(0), M = xz_of(1), a = {0}, mm = {0};
    for (int i = 0; i < r->n; i++) {
        xz_arg(&a, xj_text(r->v[i]), "residue"); xz_arg(&mm, xj_text(m->v[i]), "modulus");
        if (xz_sgn(&mm) <= 0) xm_fail("moduli must be positive.");
        xz_mod(&a, &a, &mm);
        if (!xz_crt2(&x, &M, &x, &M, &a, &mm)) { xm_p("no solution: congruence %d contradicts the earlier ones (residues differ modulo the gcd of the moduli)\n", i + 1); return; }
    }
    xm_ps("x = "); xm_put_z(&x); xm_ps(" (mod "); xm_put_z(&M); xm_ps(")\n");
}
static void xo_order(void) {
    Xz a = {0}, n = {0}, g = {0}; xz_arg_key(&a, "a"); xz_arg_key(&n, "n");
    if (xz_sgn(&n) <= 0) xm_fail("n must be positive.");
    xz_gcd(&g, &a, &n); if (!xz_is1(&g)) xm_fail("a and n are not coprime (gcd != 1), so a has no multiplicative order mod n.");
    XmFacs F; xz_factor_full(&n, &F, "the order");
    Xz lam = {0}, ord = {0}; xz_lambda_from(&F, &lam);
    XmFacs L; xz_factor_full(&lam, &L, "the order");
    xz_order_mod(&ord, &a, &n, &lam, &L);
    xm_ps("order of a mod n = "); xm_put_z(&ord); xm_ps(" (divides lambda(n) = "); xm_put_z(&lam); xm_ps(")\n");
    xf_free(&F); xf_free(&L);
}
static int xnt_primroot(const Xz *n, Xz *g, Xz *phi) {
    XmFacs F; xz_factor_full(n, &F, "the primitive root");
    int exists = xz_cmp_i(n, 4) <= 0 || (F.n == 1 && xz_cmp_i(&F.f[0].p, 2) != 0) || (F.n == 2 && xz_cmp_i(&F.f[0].p, 2) == 0 && F.f[0].e == 1);
    xz_phi_from(&F, phi);
    xf_free(&F);
    if (!exists) return 0;
    if (xz_cmp_i(n, 2) <= 0) { xz_set_i64(g, xz_cmp_i(n, 2) == 0 ? 1 : 0); return 1; }
    XmFacs P; xz_factor_full(phi, &P, "the primitive root");
    Xz t = {0}, r = {0}, gg = {0};
    for (long long c = 2;; c++) {
        xz_set_i64(g, c); xz_gcd(&gg, g, n); if (!xz_is1(&gg)) continue;
        int ok = 1;
        for (int i = 0; i < P.n && ok; i++) { xz_div(&t, phi, &P.f[i].p); xz_powmod(&r, g, &t, n); if (xz_is1(&r)) ok = 0; }
        if (ok) break;
        xm_tick();
    }
    xf_free(&P); xz_free(&t); xz_free(&r); xz_free(&gg);
    return 1;
}
static void xo_primitive_root(void) {
    Xz n = {0}, g = {0}, phi = {0}; xz_arg_key(&n, "n");
    if (xz_sgn(&n) <= 0) xm_fail("n must be positive.");
    if (!xnt_primroot(&n, &g, &phi)) { xm_ps("no primitive root: the group of units mod n is cyclic only for n = 1, 2, 4, p^k, 2p^k (p an odd prime)\n"); return; }
    xm_ps("smallest primitive root mod n: "); xm_put_z(&g); xm_ps(" (order phi(n) = "); xm_put_z(&phi); xm_ps(")\n");
}
static void xo_jacobi(void) {
    Xz a = {0}, n = {0}; xz_arg_key(&a, "a"); xz_arg_key(&n, "n");
    if (xz_sgn(&n) <= 0 || !xz_odd(&n)) xm_fail("the Jacobi symbol (a/n) needs n odd and positive.");
    const int j = xz_jacobi(&a, &n);
    xm_p("(a/n) = %d", j);
    if (xz_isprime(&n)) xm_p(" (n is prime, so this is the Legendre symbol: a is %s mod n)", j == 1 ? "a quadratic residue" : j == -1 ? "a non-residue" : "0");
    xm_ps("\n");
}
/* todas as raizes de x^2 = a mod n */
static void xo_sqrtmod(void) {
    Xz a = {0}, n = {0}; xz_arg_key(&a, "a"); xz_arg_key(&n, "n");
    if (xz_sgn(&n) <= 0) xm_fail("n must be positive.");
    XmFacs F; xz_factor_full(&n, &F, "the square root mod n");
    /* solucoes por potencia de primo, depois CRT de todas as combinacoes */
    Xz *sol[64]; int ns[64], nf = F.n; Xz pe[64];
    for (int i = 0; i < nf; i++) {
        pe[i] = (Xz){0}; xz_pow(&pe[i], &F.f[i].p, (unsigned)F.f[i].e);
        sol[i] = NULL; ns[i] = 0;
        Xz am = {0}; xz_mod(&am, &a, &pe[i]);
        if (xz_cmp_i(&pe[i], 1 << 20) <= 0) {      /* pequeno: forca bruta */
            const long long P = xz_get_i64(&pe[i]), A = xz_get_i64(&am);
            sol[i] = (Xz *)xm_alloc(sizeof(Xz) * 64);
            for (long long x = 0; x < P && ns[i] < 64; x++) if ((unsigned __int128)x * x % (unsigned long long)P == (unsigned long long)A) { sol[i][ns[i]] = (Xz){0}; xz_set_i64(&sol[i][ns[i]++], x); }
        } else if (xz_cmp_i(&F.f[i].p, 2) != 0) {
            Xz r = {0};
            if (xz_divisible(&am, &F.f[i].p)) xm_fail("square roots of a multiple of a large prime power factor are not handled; give a coprime to n.");
            if (!xz_sqrtmod_p(&r, &am, &F.f[i].p)) { xm_ps("no solution: a is not a square modulo "); xm_put_z(&F.f[i].p); xm_ps("\n"); return; }
            /* Hensel: r <- r - (r^2 - a)/(2r) mod p^k */
            Xz pk = {0}, t = {0}, inv = {0}; xz_copy(&pk, &F.f[i].p);
            for (int k = 1; k < F.f[i].e; k++) {
                xz_mul(&pk, &pk, &F.f[i].p);
                xz_sqr(&t, &r); xz_sub(&t, &t, &a); Xz r2 = {0}; xz_mul_i(&r2, &r, 2); xz_invmod(&inv, &r2, &pk); xz_mulmod(&t, &t, &inv, &pk); xz_sub(&r, &r, &t); xz_mod(&r, &r, &pk);
            }
            sol[i] = (Xz *)xm_alloc(sizeof(Xz) * 2); sol[i][0] = xz_dup(&r); sol[i][1] = (Xz){0}; xz_sub(&sol[i][1], &pe[i], &r); ns[i] = xz_is0(&r) ? 1 : 2;
        } else xm_fail("a power of 2 above 2^20 dividing n is not handled.");
        if (!ns[i]) { xm_ps("no solution: a is not a square modulo "); xm_put_z(&pe[i]); xm_ps("\n"); return; }
    }
    long long total = 1; for (int i = 0; i < nf; i++) total *= ns[i];
    xm_p("x^2 = a (mod n) has %lld solution%s", total, total == 1 ? "" : "s");
    if (total > 256) { xm_ps(" (showing 256)"); total = 256; }
    xm_ps(":");
    Xz *all = (Xz *)xm_alloc(sizeof(Xz) * (size_t)total);
    for (long long c = 0; c < total; c++) {
        long long k = c; Xz x = xz_of(0), M = xz_of(1);
        for (int i = 0; i < nf; i++) { xz_crt2(&x, &M, &x, &M, &sol[i][k % ns[i]], &pe[i]); k /= ns[i]; }
        all[c] = x; xz_free(&M);
    }
    for (long long i = 1; i < total; i++) for (long long j = i; j > 0 && xz_cmp(&all[j - 1], &all[j]) > 0; j--) { Xz s = all[j]; all[j] = all[j - 1]; all[j - 1] = s; }
    for (long long c = 0; c < total; c++) { xm_ps(c ? ", " : " "); xm_put_z(&all[c]); }
    xm_ps("\n");
    xf_free(&F);
}
static void xo_dlog(void) {
    Xz g = {0}, h = {0}, n = {0}, gg = {0}; xz_arg_key(&g, "g"); xz_arg_key(&h, "h"); xz_arg_key(&n, "n");
    if (xz_cmp_i(&n, 2) < 0) xm_fail("n must be at least 2.");
    xz_gcd(&gg, &g, &n); if (!xz_is1(&gg)) xm_fail("g must be coprime to n.");
    XmFacs F; xz_factor_full(&n, &F, "the discrete log");
    Xz lam = {0}, ord = {0}; xz_lambda_from(&F, &lam);
    XmFacs L; xz_factor_full(&lam, &L, "the discrete log");
    XmGrp G; memset(&G, 0, sizeof G); G.op = xg_mul_op; G.id = xg_mul_id; xz_copy(&G.mod, &n);
    xz_order_mod(&ord, &g, &n, &lam, &L);
    XmFacs O; xz_factor_full(&ord, &O, "the discrete log");
    XmEl eg = {{0}, {0}, 0}, eh = {{0}, {0}, 0}; xz_mod(&eg.x, &g, &n); xz_mod(&eh.x, &h, &n);
    Xz x = {0};
    xm_stage("Pohlig-Hellman", "The order of g has a large prime factor; the discrete log there is a hard problem.");
    if (!xg_dlog(&G, &eg, &eh, &ord, &O, &x)) { xm_ps("no solution: h is not a power of g mod n (order of g = "); xm_put_z(&ord); xm_ps(")\n"); return; }
    xm_ps("x = "); xm_put_z(&x); xm_ps(" (g^x = h mod n; every solution is x + k*"); xm_put_z(&ord); xm_ps(", the order of g)\nmethod: Pohlig-Hellman over the order "); xf_print(&O); xm_ps(", baby-step giant-step in each prime subgroup\n");
    xf_free(&F); xf_free(&L); xf_free(&O);
}
/* fracao continua de um racional, ou de sqrt(d) (periodica) */
static void xo_cf(void) {
    const char *e = xa_need("expr", "a rational like 415/93, a decimal like 3.14159, or sqrt(d)");
    const int terms = (int)xa_int("terms", 40);
    if (!strncmp(e, "sqrt(", 5)) {
        Xz d = {0}; char tmp[400]; snprintf(tmp, sizeof tmp, "%s", e + 5); char *cp = strrchr(tmp, ')'); if (cp) *cp = 0;
        xz_arg(&d, tmp, "d");
        Xz a0 = {0}; if (xz_is_square(&d, &a0)) { xm_ps("sqrt(d) is the integer "); xm_put_z(&a0); xm_ps("\n"); return; }
        xz_sqrt(&a0, &d);
        Xz m = xz_of(0), q = xz_of(1), a = xz_dup(&a0), t = {0}, twice = {0}; xz_mul_i(&twice, &a0, 2);
        xm_ps("sqrt(d) = ["); xm_put_z(&a0); xm_ps("; ");
        int period = 0;
        do {
            xz_mul(&t, &a, &q); xz_sub(&m, &t, &m);
            xz_sqr(&t, &m); xz_sub(&t, &d, &t); xz_div(&q, &t, &q);
            xz_add(&t, &a0, &m); xz_div(&a, &t, &q);
            if (period) xm_ps(", ");
            if (period < 200) xm_put_z(&a);
            period++;
            xm_tick();
        } while (xz_cmp(&a, &twice) && period < 100000);
        xm_p("%s] (the part after ; repeats forever; period %d)\n", period > 200 ? ", ..." : "", period);
        return;
    }
    Xq q = {{0}, {0}}; xq_arg(&q, e, "expr");
    Xz n = xz_dup(&q.n), dd = xz_dup(&q.d), a = {0}, r = {0};
    Xz p0 = xz_of(0), p1 = xz_of(1), q0 = xz_of(1), q1 = xz_of(0), t = {0};
    xm_ps("[");
    XmS conv = {0};
    for (int i = 0; dd.n && i < terms; i++) {
        xz_fdivmod(&a, &r, &n, &dd);
        if (i == 1) xm_ps("; "); else if (i) xm_ps(", ");
        xm_put_z(&a);
        xz_mul(&t, &a, &p1); xz_add(&t, &t, &p0); xz_swap(&p0, &p1); xz_swap(&p1, &t);
        xz_mul(&t, &a, &q1); xz_add(&t, &t, &q0); xz_swap(&q0, &q1); xz_swap(&q1, &t);
        if (i < 12) { char *s1 = xz_str(&p1), *s2 = xz_str(&q1); xs_printf(&conv, "%s%s/%s", i ? ", " : "", s1, s2); xm_free(s1); xm_free(s2); }
        xz_swap(&n, &dd); xz_swap(&dd, &r);
    }
    xm_p("]%s\nconvergents: %s\n", dd.n ? " (cut at terms)" : "", xs_str(&conv));
    if (strchr(e, '.')) xm_ps("note: a decimal is exactly the rational it writes; its last terms reflect the truncation, not the real number.\n");
}
/* x^2 - d y^2 = 1, solucao fundamental pela fracao continua de sqrt(d) */
static void xo_pell(void) {
    Xz d = {0}; xz_arg_key(&d, "d");
    if (xz_sgn(&d) <= 0) xm_fail("d must be positive.");
    Xz a0 = {0}; if (xz_is_square(&d, &a0)) xm_fail("d is a perfect square: x^2 - d y^2 = 1 has only the trivial solution.");
    xz_sqrt(&a0, &d);
    Xz m = xz_of(0), q = xz_of(1), a = xz_dup(&a0), t = {0}, twice = {0}; xz_mul_i(&twice, &a0, 2);
    Xz p0 = xz_of(1), p1 = xz_dup(&a0), q0 = xz_of(0), q1 = xz_of(1);
    int period = 0;
    xm_stage("Pell (continued fraction of sqrt(d))", NULL);
    for (;;) {
        xz_mul(&t, &a, &q); xz_sub(&m, &t, &m);
        xz_sqr(&t, &m); xz_sub(&t, &d, &t); xz_div(&q, &t, &q);
        xz_add(&t, &a0, &m); xz_div(&a, &t, &q);
        period++;
        if (!xz_cmp(&a, &twice)) break;
        xz_mul(&t, &a, &p1); xz_add(&t, &t, &p0); xz_swap(&p0, &p1); xz_swap(&p1, &t);
        xz_mul(&t, &a, &q1); xz_add(&t, &t, &q0); xz_swap(&q0, &q1); xz_swap(&q1, &t);
        xm_tick();
    }
    /* (p1, q1) resolve x^2 - d y^2 = (-1)^period */
    Xz x = xz_dup(&p1), y = xz_dup(&q1);
    if (period & 1) {
        xm_ps("x^2 - d*y^2 = -1: x = "); xm_put_z(&x); xm_ps(", y = "); xm_put_z(&y); xm_ps("\n");
        Xz x2 = {0}, y2 = {0}; xz_sqr(&x2, &x); xz_sqr(&t, &y); xz_mul(&t, &t, &d); xz_add(&x2, &x2, &t); xz_mul(&y2, &x, &y); xz_mul_i(&y2, &y2, 2); xz_move(&x, &x2); xz_move(&y, &y2);
    }
    xm_ps("fundamental solution of x^2 - d*y^2 = 1: x = "); xm_put_z(&x); xm_ps(", y = "); xm_put_z(&y);
    xm_p("\n(period of the continued fraction of sqrt(d): %d; all solutions are the powers (x + y*sqrt(d))^k)\n", period);
}

#define XM_OPS_NT \
    {"isprime", "number theory", "n", "primality: proof below 2^64, Lucas-Lehmer for 2^p-1, Pocklington when n-1 factors, BPSW otherwise", xo_isprime}, \
    {"factor", "number theory", "n, time_ms?", "integer factorization: trial division, Pollard rho, p-1, ECM; partial result if time runs out", xo_factor}, \
    {"next_prime", "number theory", "n", "smallest prime > n", xo_next_prime}, \
    {"prev_prime", "number theory", "n", "largest prime < n", xo_prev_prime}, \
    {"prime_pi", "number theory", "n (<= 10^12)", "exact count of primes <= n", xo_prime_pi}, \
    {"nth_prime", "number theory", "n (<= 2*10^9)", "the n-th prime", xo_nth_prime}, \
    {"primes", "number theory", "from?, to, limit?", "primes in a range (segmented sieve)", xo_primes}, \
    {"divisors", "number theory", "n, limit?", "divisors, their count and sum, perfect/abundant", xo_divisors}, \
    {"totient", "number theory", "n", "Euler phi, Carmichael lambda, Mobius mu", xo_totient}, \
    {"powmod", "number theory", "a, e, m", "a^e mod m (negative e uses the inverse)", xo_powmod}, \
    {"invmod", "number theory", "a, m", "inverse of a mod m", xo_invmod}, \
    {"gcd", "number theory", "a, b | values", "gcd, lcm and Bezout coefficients", xo_gcd}, \
    {"crt", "number theory", "residues, moduli", "Chinese remainder theorem (moduli need not be coprime)", xo_crt}, \
    {"order", "number theory", "a, n", "multiplicative order of a mod n", xo_order}, \
    {"primitive_root", "number theory", "n", "smallest primitive root mod n, or why none exists", xo_primitive_root}, \
    {"jacobi", "number theory", "a, n", "Jacobi / Legendre symbol", xo_jacobi}, \
    {"sqrtmod", "number theory", "a, n", "all solutions of x^2 = a mod n (Tonelli-Shanks, Hensel, CRT)", xo_sqrtmod}, \
    {"dlog", "number theory", "g, h, n", "discrete log: x with g^x = h mod n (Pohlig-Hellman + baby-step giant-step)", xo_dlog}, \
    {"continued_fraction", "number theory", "expr (p/q, decimal or sqrt(d)), terms?", "continued fraction and convergents; periodic for sqrt(d)", xo_cf}, \
    {"pell", "number theory", "d", "fundamental solution of x^2 - d y^2 = 1 (and = -1 when it exists)", xo_pell},
#define XM_TESTS_NT \
    {"{\"op\":\"powmod\",\"a\":\"2\",\"e\":\"10^18\",\"m\":\"10^9+7\"}", "719476260"}, \
    {"{\"op\":\"powmod\",\"a\":\"3\",\"e\":\"-1\",\"m\":\"7\"}", "5"}, \
    {"{\"op\":\"invmod\",\"a\":\"17\",\"m\":\"3120\"}", "2753"}, \
    {"{\"op\":\"gcd\",\"a\":\"240\",\"b\":\"46\"}", "gcd = 2\nlcm = 5520\nBezout: 2 = (-9)*a + (47)*b"}, \
    {"{\"op\":\"crt\",\"residues\":[2,3,2],\"moduli\":[3,5,7]}", "x = 23 (mod 105)"}, \
    {"{\"op\":\"crt\",\"residues\":[1,2],\"moduli\":[4,6]}", "no solution"}, \
    {"{\"op\":\"isprime\",\"n\":\"2^61-1\"}", "prime: n = 2^61 - 1, a Mersenne prime"}, \
    {"{\"op\":\"isprime\",\"n\":\"2^127-1\"}", "a Mersenne prime"}, \
    {"{\"op\":\"isprime\",\"n\":\"2^67-1\"}", "composite"}, \
    {"{\"op\":\"isprime\",\"n\":\"561\"}", "composite (divisible by 3)"}, \
    {"{\"op\":\"isprime\",\"n\":\"3825123056546413051\"}", "composite"}, \
    {"{\"op\":\"isprime\",\"n\":\"18446744073709551557\"}", "prime (proven"}, \
    {"{\"op\":\"isprime\",\"n\":\"10^30+57\"}", "prime (proven: Pocklington"}, \
    {"{\"op\":\"isprime\",\"n\":\"170141183460469231731687303715884105727*2+1\"}", "composite"}, \
    {"{\"op\":\"factor\",\"n\":\"2^67-1\"}", "= 193707721 * 761838257287"}, \
    {"{\"op\":\"factor\",\"n\":\"600851475143\"}", "= 71 * 839 * 1471 * 6857"}, \
    {"{\"op\":\"factor\",\"n\":\"2^64+1\"}", "= 274177 * 67280421310721"}, \
    {"{\"op\":\"factor\",\"n\":\"10^20-1\"}", "= 3^2 * 11 * 41 * 101 * 271 * 3541 * 9091 * 27961"}, \
    {"{\"op\":\"factor\",\"n\":\"2^128+1\"}", "= 59649589127497217 * 5704689200685129054721"}, \
    {"{\"op\":\"factor\",\"n\":\"3^100\"}", "= 3^100"}, \
    {"{\"op\":\"factor\",\"n\":\"1000000007*998244353\"}", "= 998244353 * 1000000007"}, \
    {"{\"op\":\"factor\",\"n\":\"(2^31-1)^3*(10^12+39)\"}", "2147483647^3 * 1000000000039"}, \
    {"{\"op\":\"prime_pi\",\"n\":\"10^9\"}", "= 50847534"}, \
    {"{\"op\":\"prime_pi\",\"n\":\"10^11\"}", "= 4118054813"}, \
    {"{\"op\":\"nth_prime\",\"n\":\"1000000\"}", "is 15485863"}, \
    {"{\"op\":\"nth_prime\",\"n\":\"10\"}", "is 29"}, \
    {"{\"op\":\"primes\",\"from\":\"100\",\"to\":\"130\"}", "101, 103, 107, 109, 113, 127"}, \
    {"{\"op\":\"next_prime\",\"n\":\"10^18\"}", "1000000000000000003"}, \
    {"{\"op\":\"prev_prime\",\"n\":\"2^64\"}", "18446744073709551557"}, \
    {"{\"op\":\"divisors\",\"n\":\"28\"}", "perfect number"}, \
    {"{\"op\":\"divisors\",\"n\":\"720\"}", "number of divisors: 30\nsum of divisors: 2418"}, \
    {"{\"op\":\"totient\",\"n\":\"1000000\"}", "Euler phi(n) = 400000\nCarmichael lambda(n) = 50000"}, \
    {"{\"op\":\"totient\",\"n\":\"30\"}", "Mobius mu(n) = -1"}, \
    {"{\"op\":\"order\",\"a\":\"2\",\"n\":\"1000000007\"}", "= 500000003"}, \
    {"{\"op\":\"primitive_root\",\"n\":\"1000000007\"}", "primitive root mod n: 5"}, \
    {"{\"op\":\"primitive_root\",\"n\":\"8\"}", "no primitive root"}, \
    {"{\"op\":\"jacobi\",\"a\":\"1001\",\"n\":\"9907\"}", "(a/n) = -1"}, \
    {"{\"op\":\"sqrtmod\",\"a\":\"10\",\"n\":\"13\"}", "2 solutions: 6, 7"}, \
    {"{\"op\":\"sqrtmod\",\"a\":\"1\",\"n\":\"15\"}", "4 solutions: 1, 4, 11, 14"}, \
    {"{\"op\":\"sqrtmod\",\"a\":\"5\",\"n\":\"10^9+7\"}", "no solution"}, \
    {"{\"op\":\"sqrtmod\",\"a\":\"2\",\"n\":\"2^127-1\"}", "2 solutions: 18446744073709551616, 170141183460469231713240559642174554111"}, \
    {"{\"op\":\"dlog\",\"g\":\"3\",\"h\":\"13\",\"n\":\"17\"}", "x = 4"}, \
    {"{\"op\":\"dlog\",\"g\":\"5\",\"h\":\"372224738\",\"n\":\"1000000007\"}", "x = 123456789"}, \
    {"{\"op\":\"dlog\",\"g\":\"2\",\"h\":\"604462909807314587353088\",\"n\":\"2^89-1\"}", "x = 79 (g^x"}, \
    {"{\"op\":\"continued_fraction\",\"expr\":\"415/93\"}", "[4; 2, 6, 7]"}, \
    {"{\"op\":\"continued_fraction\",\"expr\":\"sqrt(14)\"}", "[3; 1, 2, 1, 6] (the part after ; repeats forever; period 4)"}, \
    {"{\"op\":\"pell\",\"d\":\"61\"}", "x = 1766319049, y = 226153980"}, \
    {"{\"op\":\"pell\",\"d\":\"2\"}", "x = 3, y = 2"}, \
    {"{\"op\":\"factr\",\"n\":\"10\"}", "error: unknown op \"factr\"; did you mean factor"}, \
    {"{\"op\":\"powmod\",\"a\":\"2\",\"e\":\"3\"}", "error: missing m"},
