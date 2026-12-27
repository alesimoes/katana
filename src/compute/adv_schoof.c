/* compute/adv_schoof.c: algoritmo de Schoof (1985) para contar os pontos de uma curva eliptica y^2 = x^3 + ax + b sobre F_p.
 *   #E = p + 1 - t com |t| <= 2 sqrt(p) (Hasse). Para cada primo pequeno l, o traco t mod l sai da equacao caracteristica do
 *   Frobenius pi(x, y) = (x^p, y^p) restrita aos pontos de l-torsao: pi^2 - t pi + p = 0. Os pontos de l-torsao sao as
 *   raizes do polinomio de divisao psi_l, entao a conta e feita no anel F_p[x, y] / (psi_l(x), y^2 - x^3 - ax - b):
 *   calcula pi^2 + [p mod l] e procura tau em 0..l-1 com tau * pi igual a isso. Quando um denominador nao e invertivel
 *   (psi_l nao e irredutivel), o mdc da um fator de psi_l estavel pelo Frobenius e a conta continua modulo esse fator.
 *   l = 2: t e par se e so se x^3 + ax + b tem raiz em F_p. Os restos se juntam pelo teorema chines ate o produto passar
 *   de 4 sqrt(p).
 *   Aritmetica: polinomios densos com multiplicacao e reducao de livro (O(d^2)); p < 2^62. Isso e o Schoof original; o
 *   SEA (Elkies e Atkin), que conta curvas de 256 bits em segundos, nao esta aqui.
 * AVISO: codigo de estudo, nao auditado. */

#include <math.h>
#define ADSCH_MAXD 1100                           /* grau maximo dos elementos do anel (psi_l, l <= 41) */
typedef struct { int d; uint64_t c[ADSCH_MAXD + 1]; } AdSchPoly;       /* d = -1 e o zero */
typedef struct { uint64_t p, a, b; } AdSchCurve;
static uint64_t adsch_p;
static uint64_t adsch_mul(uint64_t a, uint64_t b) { return (uint64_t)((unsigned __int128)a * b % adsch_p); }
static uint64_t adsch_add(uint64_t a, uint64_t b) { uint64_t s = a + b; return s >= adsch_p ? s - adsch_p : s; }
static uint64_t adsch_sub(uint64_t a, uint64_t b) { return a >= b ? a - b : a + adsch_p - b; }
static uint64_t adsch_powm(uint64_t a, uint64_t e) { uint64_t r = 1; while (e) { if (e & 1) r = adsch_mul(r, a); a = adsch_mul(a, a); e >>= 1; } return r; }
static uint64_t adsch_invm(uint64_t a) { return adsch_powm(a, adsch_p - 2); }

/* polinomios grandes (temporarios) */
typedef struct { int d; uint64_t *c; } AdSchBig;
static void adsch_trim(int *d, const uint64_t *c) { while (*d >= 0 && !c[*d]) (*d)--; }
static void adsch_norm(AdSchPoly *a) { adsch_trim(&a->d, a->c); }
static void adsch_set(AdSchPoly *a, uint64_t v) { a->d = v ? 0 : -1; a->c[0] = v; }
static int adsch_eq(const AdSchPoly *a, const AdSchPoly *b) { if (a->d != b->d) return 0; for (int i = 0; i <= a->d; i++) if (a->c[i] != b->c[i]) return 0; return 1; }
static void adsch_addp(const AdSchPoly *a, const AdSchPoly *b, AdSchPoly *r) {
    int d = a->d > b->d ? a->d : b->d;
    for (int i = 0; i <= d; i++) r->c[i] = adsch_add(i <= a->d ? a->c[i] : 0, i <= b->d ? b->c[i] : 0);
    r->d = d; adsch_norm(r);
}
static void adsch_subp(const AdSchPoly *a, const AdSchPoly *b, AdSchPoly *r) {
    int d = a->d > b->d ? a->d : b->d;
    for (int i = 0; i <= d; i++) r->c[i] = adsch_sub(i <= a->d ? a->c[i] : 0, i <= b->d ? b->c[i] : 0);
    r->d = d; adsch_norm(r);
}
static void adsch_scal(const AdSchPoly *a, uint64_t k, AdSchPoly *r) { for (int i = 0; i <= a->d; i++) r->c[i] = adsch_mul(a->c[i], k); r->d = k ? a->d : -1; adsch_norm(r); }
/* r = a*b mod h (h monico); a, b de grau < deg h */
static uint64_t adsch_tmp[2 * ADSCH_MAXD + 8];
static void adsch_reduce_big(uint64_t *t, int d, const AdSchPoly *h, AdSchPoly *r) {
    int n = h->d;
    for (int i = d; i >= n; i--) {
        uint64_t q = t[i]; if (!q) continue;
        for (int j = 0; j < n; j++) t[i - n + j] = adsch_sub(t[i - n + j], adsch_mul(q, h->c[j]));
        t[i] = 0;
    }
    r->d = (d < n - 1 ? d : n - 1); for (int i = 0; i <= r->d; i++) r->c[i] = t[i];
    adsch_norm(r);
}
static void adsch_mulmod(const AdSchPoly *a, const AdSchPoly *b, const AdSchPoly *h, AdSchPoly *r) {
    if (a->d < 0 || b->d < 0) { r->d = -1; return; }
    int d = a->d + b->d;
    memset(adsch_tmp, 0, sizeof(uint64_t) * (size_t)(d + 1));
    for (int i = 0; i <= a->d; i++) { uint64_t x = a->c[i]; if (!x) continue; for (int j = 0; j <= b->d; j++) adsch_tmp[i + j] = adsch_add(adsch_tmp[i + j], adsch_mul(x, b->c[j])); }
    adsch_reduce_big(adsch_tmp, d, h, r);
}
static void adsch_powmod(const AdSchPoly *a, uint64_t e, const AdSchPoly *h, AdSchPoly *r) {
    static AdSchPoly acc, base; adsch_set(&acc, 1); base = *a;
    for (int i = 63; i >= 0; i--) { adsch_mulmod(&acc, &acc, h, &acc); if (e >> i & 1) adsch_mulmod(&acc, &base, h, &acc); }
    *r = acc;
}
static void adsch_monic(AdSchPoly *a) { if (a->d >= 0) { uint64_t k = adsch_invm(a->c[a->d]); adsch_scal(a, k, a); } }
/* resto de a por b (qualquer b != 0) */
static void adsch_rem(const AdSchPoly *a, const AdSchPoly *b, AdSchPoly *r) {
    static AdSchPoly t; t = *a; uint64_t li = adsch_invm(b->c[b->d]);
    for (int i = t.d; i >= b->d; i--) { uint64_t q = adsch_mul(t.c[i], li); if (!q) continue; for (int j = 0; j <= b->d; j++) t.c[i - b->d + j] = adsch_sub(t.c[i - b->d + j], adsch_mul(q, b->c[j])); }
    t.d = b->d - 1 < t.d ? b->d - 1 : t.d; adsch_norm(&t); *r = t;
}
static void adsch_gcd(const AdSchPoly *a, const AdSchPoly *b, AdSchPoly *g) {
    static AdSchPoly x, y, t; x = *a; y = *b;
    while (y.d >= 0) { adsch_rem(&x, &y, &t); x = y; y = t; }
    *g = x; adsch_monic(g);
}
/* inverso de a mod h por Euclides estendido; se mdc != 1, devolve 0 e o mdc (monico) em g */
static int adsch_invmod(const AdSchPoly *a, const AdSchPoly *h, AdSchPoly *inv, AdSchPoly *g) {
    static AdSchPoly r0, r1, s0, s1, q, t, u;
    r0 = *h; r1 = *a; adsch_set(&s0, 0); adsch_set(&s1, 1);
    while (r1.d > 0) {
        /* q = r0 / r1, r = r0 - q r1 */
        q.d = r0.d - r1.d; for (int i = 0; i <= q.d; i++) q.c[i] = 0;
        t = r0; uint64_t li = adsch_invm(r1.c[r1.d]);
        for (int i = t.d; i >= r1.d; i--) { uint64_t c = adsch_mul(t.c[i], li); q.c[i - r1.d] = c; if (!c) continue; for (int j = 0; j <= r1.d; j++) t.c[i - r1.d + j] = adsch_sub(t.c[i - r1.d + j], adsch_mul(c, r1.c[j])); }
        t.d = r1.d - 1; adsch_norm(&t); adsch_norm(&q);
        adsch_mulmod(&q, &s1, h, &u); adsch_subp(&s0, &u, &u);
        r0 = r1; r1 = t; s0 = s1; s1 = u;
    }
    if (r1.d < 0) { *g = r0; adsch_monic(g); return 0; }               /* r1 = 0: mdc = r0 */
    adsch_scal(&s1, adsch_invm(r1.c[0]), inv);
    return 1;
}

/* ---- polinomios de divisao: psi_n = P_n (n impar) ou y P_n (n par), com y^2 = f ---- */
typedef struct { int d; uint64_t *c; } AdSchDp;
static void adsch_bmul(const AdSchDp *a, const AdSchDp *b, AdSchDp *r) {
    if (a->d < 0 || b->d < 0) { r->d = -1; r->c = calloc(1, 8); return; }
    r->d = a->d + b->d; r->c = calloc((size_t)r->d + 1, 8);
    for (int i = 0; i <= a->d; i++) for (int j = 0; j <= b->d; j++) r->c[i + j] = adsch_add(r->c[i + j], adsch_mul(a->c[i], b->c[j]));
}
static void adsch_bsub(AdSchDp *a, const AdSchDp *b) {             /* a -= b, no lugar */
    int d = a->d > b->d ? a->d : b->d;
    if (d > a->d) { a->c = realloc(a->c, ((size_t)d + 1) * 8); for (int i = a->d + 1; i <= d; i++) a->c[i] = 0; a->d = d; }
    for (int i = 0; i <= b->d; i++) a->c[i] = adsch_sub(a->c[i], b->c[i]);
    adsch_trim(&a->d, a->c);
}
static void adsch_bfree(AdSchDp *a) { free(a->c); a->c = NULL; }
static AdSchDp adsch_bmul3(const AdSchDp *a, const AdSchDp *b, const AdSchDp *c) { AdSchDp t, r; adsch_bmul(a, b, &t); adsch_bmul(&t, c, &r); adsch_bfree(&t); return r; }
/* psi_l para l impar, monico, em out; devolve 0 se o grau passa do limite */
static int adsch_divpoly(const AdSchCurve *E, int l, AdSchPoly *out) {
    AdSchDp P[64], f, f2; int n = l + 3 > 6 ? l + 3 : 6;
    if (l >= 64) return 0;
    uint64_t a = E->a, b = E->b, a2 = adsch_mul(a, a), a3 = adsch_mul(a2, a);
    f.d = 3; f.c = calloc(4, 8); f.c[0] = b; f.c[1] = a; f.c[3] = 1; adsch_bmul(&f, &f, &f2);
    P[0].d = -1; P[0].c = calloc(1, 8);
    P[1].d = 0; P[1].c = calloc(1, 8); P[1].c[0] = 1;
    P[2].d = 0; P[2].c = calloc(1, 8); P[2].c[0] = 2;
    P[3].d = 4; P[3].c = calloc(5, 8); P[3].c[4] = 3; P[3].c[2] = adsch_mul(6, a); P[3].c[1] = adsch_mul(12, b); P[3].c[0] = adsch_sub(0, a2);
    P[4].d = 6; P[4].c = calloc(7, 8);
    P[4].c[6] = 1; P[4].c[4] = adsch_mul(5, a); P[4].c[3] = adsch_mul(20, b); P[4].c[2] = adsch_sub(0, adsch_mul(5, a2));
    P[4].c[1] = adsch_sub(0, adsch_mul(4, adsch_mul(a, b))); P[4].c[0] = adsch_sub(adsch_sub(0, adsch_mul(8, adsch_mul(b, b))), a3);
    for (int i = 0; i <= 6; i++) P[4].c[i] = adsch_mul(P[4].c[i], 4);
    for (int k = 5; k <= l && k < n; k++) {
        int m = k / 2;
        if (k & 1) {                                                    /* 2m+1 */
            AdSchDp t1, t2, cube1, cube2;
            cube1 = adsch_bmul3(&P[m], &P[m], &P[m]); cube2 = adsch_bmul3(&P[m + 1], &P[m + 1], &P[m + 1]);
            if (m % 2 == 0) { t1 = adsch_bmul3(&f2, &P[m + 2], &cube1); adsch_bmul(&P[m - 1], &cube2, &t2); }
            else { adsch_bmul(&P[m + 2], &cube1, &t1); t2 = adsch_bmul3(&f2, &P[m - 1], &cube2); }
            adsch_bsub(&t1, &t2); P[k] = t1; adsch_bfree(&t2); adsch_bfree(&cube1); adsch_bfree(&cube2);
        } else {                                                        /* 2m: (P_{m+2} P_{m-1}^2 - P_{m-2} P_{m+1}^2) P_m / 2 */
            AdSchDp t1, t2, r; uint64_t inv2 = adsch_invm(2);
            t1 = adsch_bmul3(&P[m + 2], &P[m - 1], &P[m - 1]); t2 = adsch_bmul3(&P[m - 2], &P[m + 1], &P[m + 1]);
            adsch_bsub(&t1, &t2); adsch_bmul(&t1, &P[m], &r);
            for (int i = 0; i <= r.d; i++) r.c[i] = adsch_mul(r.c[i], inv2);
            P[k] = r; adsch_bfree(&t1); adsch_bfree(&t2);
        }
    }
    int ok = P[l].d >= 1 && P[l].d <= ADSCH_MAXD;
    if (ok) { out->d = P[l].d; for (int i = 0; i <= out->d; i++) out->c[i] = P[l].c[i]; adsch_monic(out); }
    for (int k = 0; k <= (l > 4 ? l : 4); k++) adsch_bfree(&P[k]);
    adsch_bfree(&f); adsch_bfree(&f2);
    return ok;
}

/* ---- pontos no anel: (X(x), Y(x) y) ou o infinito ---- */
typedef struct { AdSchPoly X, Y; int inf; } AdSchPt;
static AdSchPoly adsch_f;                                              /* x^3 + ax + b mod h */
static uint64_t adsch_a;
/* soma; devolve 0 e o fator em g se um denominador nao e invertivel */
static int adsch_padd(const AdSchPt *P, const AdSchPt *Q, const AdSchPoly *h, AdSchPt *R, AdSchPoly *g) {
    static AdSchPoly L, t, u, inv, X3;
    if (P->inf) { *R = *Q; return 1; }
    if (Q->inf) { *R = *P; return 1; }
    if (adsch_eq(&P->X, &Q->X)) {
        adsch_addp(&P->Y, &Q->Y, &t);
        if (t.d < 0) { R->inf = 1; return 1; }                          /* Q = -P */
        if (!adsch_eq(&P->Y, &Q->Y)) { adsch_subp(&P->Y, &Q->Y, &u); adsch_gcd(h, &u, g); return 0; }
        /* duplicacao: L = (3X^2 + a) / (2 Y f) */
        adsch_mulmod(&P->X, &P->X, h, &t); adsch_scal(&t, 3, &t); { AdSchPoly ac; adsch_set(&ac, adsch_a); adsch_addp(&t, &ac, &t); }
        adsch_mulmod(&P->Y, &adsch_f, h, &u); adsch_scal(&u, 2, &u);
        if (!adsch_invmod(&u, h, &inv, g)) return 0;
        adsch_mulmod(&t, &inv, h, &L);
    } else {
        adsch_subp(&Q->X, &P->X, &u);
        if (!adsch_invmod(&u, h, &inv, g)) return 0;
        adsch_subp(&Q->Y, &P->Y, &t); adsch_mulmod(&t, &inv, h, &L);
    }
    /* X3 = L^2 f - X1 - X2 ; Y3 = L (X1 - X3) - Y1 */
    adsch_mulmod(&L, &L, h, &t); adsch_mulmod(&t, &adsch_f, h, &t); adsch_subp(&t, &P->X, &t); adsch_subp(&t, &Q->X, &X3);
    adsch_subp(&P->X, &X3, &u); adsch_mulmod(&L, &u, h, &u); adsch_subp(&u, &P->Y, &R->Y);
    R->X = X3; R->inf = 0;
    return 1;
}
static int adsch_pmul(const AdSchPt *P, uint64_t k, const AdSchPoly *h, AdSchPt *R, AdSchPoly *g) {
    static AdSchPt acc, base; acc.inf = 1; base = *P;
    while (k) { if (k & 1) { if (!adsch_padd(&acc, &base, h, &acc, g)) return 0; } k >>= 1; if (k && !adsch_padd(&base, &base, h, &base, g)) return 0; }
    *R = acc;
    return 1;
}
static int adsch_peq(const AdSchPt *P, const AdSchPt *Q) { if (P->inf || Q->inf) return P->inf == Q->inf; return adsch_eq(&P->X, &Q->X) && adsch_eq(&P->Y, &Q->Y); }

/* t mod l; -1 se falhar (grau grande) */
static int adsch_trace_mod(const AdSchCurve *E, int l) {
    static AdSchPoly h, xp, yp, xp2, yp2, g, fx, xx; static AdSchPt pi, pi2, Q, S, T, id;
    if (!adsch_divpoly(E, l, &h)) return -1;
    for (int attempt = 0; attempt < 64; attempt++) {
        /* f mod h, x^p, y^p = y f^((p-1)/2), e os quadrados de Frobenius */
        fx.d = 3; fx.c[0] = E->b; fx.c[1] = E->a; fx.c[2] = 0; fx.c[3] = 1; adsch_norm(&fx);
        if (h.d <= 3) adsch_rem(&fx, &h, &adsch_f); else adsch_f = fx;
        xx.d = 1; xx.c[0] = 0; xx.c[1] = 1; if (h.d <= 1) adsch_rem(&xx, &h, &xx);
        adsch_powmod(&xx, E->p, &h, &xp); adsch_powmod(&adsch_f, (E->p - 1) / 2, &h, &yp);
        adsch_powmod(&xp, E->p, &h, &xp2); adsch_powmod(&yp, E->p, &h, &yp2); adsch_mulmod(&yp2, &yp, &h, &yp2);
        pi.X = xp; pi.Y = yp; pi.inf = 0; pi2.X = xp2; pi2.Y = yp2; pi2.inf = 0;
        id.X = xx; adsch_set(&id.Y, 1); id.inf = 0;
        int ok = adsch_pmul(&id, E->p % (uint64_t)l, &h, &Q, &g) && adsch_padd(&pi2, &Q, &h, &S, &g);
        if (ok) {
            if (S.inf) return 0;                                          /* pi^2 + p = O: tau = 0 */
            T = pi;
            for (int tau = 1; tau < l && ok; tau++) {
                if (adsch_peq(&T, &S)) return tau;
                ok = adsch_padd(&T, &pi, &h, &T, &g);
            }
            if (ok) return -1;                                            /* nao deveria acontecer */
        }
        /* fator de psi_l achado: continua modulo ele */
        if (g.d < 1 || g.d >= h.d) return -1;
        h = g;
    }
    return -1;
}
static uint64_t adsch_isqrt(uint64_t n) { uint64_t r = (uint64_t)sqrtl((long double)n); while (r * r > n) r--; while ((r + 1) * (r + 1) <= n) r++; return r; }
static int adsch_isprime(uint64_t n) {
    if (n < 2) return 0;
    for (uint64_t q = 2; q < 64 && q < n; q++) if (n % q == 0) return 0;
    if (n < 4096) return 1;
    uint64_t d = n - 1, s = 0, save = adsch_p; while (!(d & 1)) { d >>= 1; s++; }
    adsch_p = n; int pr = 1;
    static const uint64_t bases[] = { 2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37 };
    for (int i = 0; i < 12 && pr; i++) {
        uint64_t x = adsch_powm(bases[i] % n, d); if (x == 1 || x == n - 1) continue;
        int c = 0; for (uint64_t r = 1; r < s; r++) { x = adsch_mul(x, x); if (x == n - 1) { c = 1; break; } }
        if (!c) pr = 0;
    }
    adsch_p = save; return pr;
}
/* #E(F_p) pelo Schoof; 0 se falhar. p primo > 3, curva nao singular. */
static uint64_t adsch_count(uint64_t p, uint64_t a, uint64_t b) {
    AdSchCurve E = { p, a % p, b % p };
    adsch_p = p; adsch_a = E.a;
    unsigned __int128 M = 1; uint64_t t = 0, bound = 4 * adsch_isqrt(p) + 4;
    /* l = 2: t par se e so se f tem raiz, i.e. mdc(x^p - x, f) != 1 */
    {
        static AdSchPoly fx, xx, xp, g; fx.d = 3; fx.c[0] = E.b; fx.c[1] = E.a; fx.c[2] = 0; fx.c[3] = 1;
        xx.d = 1; xx.c[0] = 0; xx.c[1] = 1; adsch_powmod(&xx, p, &fx, &xp); adsch_subp(&xp, &xx, &xp);
        if (xp.d < 0) g = fx; else adsch_gcd(&fx, &xp, &g);
        t = g.d >= 1 ? 0 : 1; M = 2;
    }
    for (int l = 3; M <= bound; l += 2) {
        if (!adsch_isprime((uint64_t)l) || (uint64_t)l == p) continue;
        int r = adsch_trace_mod(&E, l);
        if (r < 0) return 0;
        /* teorema chines: t = t (mod M), t = r (mod l) */
        uint64_t Mm = (uint64_t)(M % (unsigned)l), k;
        adsch_p = (uint64_t)l;
        k = adsch_mul(adsch_sub((uint64_t)r, t % (uint64_t)l), adsch_invm(Mm));
        adsch_p = p;
        t = (uint64_t)(t + M * k); M *= (unsigned)l;
    }
    /* t no intervalo de Hasse: representante simetrico */
    __int128 ts = (__int128)t; if ((unsigned __int128)ts > M / 2) ts -= (__int128)M;
    return (uint64_t)((__int128)p + 1 - ts);
}

/* ---- conferencia independente: contagem pelo simbolo de Legendre e multiplicacao de pontos afins ---- */
static uint64_t adsch_naive(uint64_t p, uint64_t a, uint64_t b) {
    adsch_p = p; long long s = 0;
    for (uint64_t x = 0; x < p; x++) {
        uint64_t v = adsch_add(adsch_add(adsch_mul(adsch_mul(x, x), x), adsch_mul(a, x)), b);
        if (!v) continue;
        s += adsch_powm(v, (p - 1) / 2) == 1 ? 1 : -1;
    }
    return (uint64_t)((long long)p + 1 + s);
}
typedef struct { uint64_t x, y; int inf; } AdSchAff;
static AdSchAff adsch_aadd(AdSchAff P, AdSchAff Q, uint64_t a) {
    AdSchAff R = { 0, 0, 1 }; uint64_t L;
    if (P.inf) return Q;
    if (Q.inf) return P;
    if (P.x == Q.x) { if (adsch_add(P.y, Q.y) == 0) return R; L = adsch_mul(adsch_add(adsch_mul(3, adsch_mul(P.x, P.x)), a), adsch_invm(adsch_mul(2, P.y))); }
    else L = adsch_mul(adsch_sub(Q.y, P.y), adsch_invm(adsch_sub(Q.x, P.x)));
    R.x = adsch_sub(adsch_sub(adsch_mul(L, L), P.x), Q.x); R.y = adsch_sub(adsch_mul(L, adsch_sub(P.x, R.x)), P.y); R.inf = 0;
    return R;
}
static AdSchAff adsch_amul(AdSchAff P, uint64_t k, uint64_t a) { AdSchAff R = { 0, 0, 1 }; while (k) { if (k & 1) R = adsch_aadd(R, P, a); P = adsch_aadd(P, P, a); k >>= 1; } return R; }
static int adsch_random_point(uint64_t p, uint64_t a, uint64_t b, AdSchAff *P) {
    adsch_p = p;
    for (int tries = 0; tries < 200; tries++) {
        uint64_t x = adv_rand64() % p, v = adsch_add(adsch_add(adsch_mul(adsch_mul(x, x), x), adsch_mul(a, x)), b);
        if (!v || adsch_powm(v, (p - 1) / 2) != 1) continue;
        /* raiz quadrada por Tonelli-Shanks */
        uint64_t q = p - 1, s = 0, z = 2; while (!(q & 1)) { q >>= 1; s++; }
        while (adsch_powm(z, (p - 1) / 2) != p - 1) z++;
        uint64_t m = s, c = adsch_powm(z, q), t = adsch_powm(v, q), r = adsch_powm(v, (q + 1) / 2);
        while (t != 1) { uint64_t i = 0, tt = t; while (tt != 1) { tt = adsch_mul(tt, tt); i++; } uint64_t bb = c; for (uint64_t j = 0; j + 1 < m - i; j++) bb = adsch_mul(bb, bb); m = i; c = adsch_mul(bb, bb); t = adsch_mul(t, c); r = adsch_mul(r, bb); }
        P->x = x; P->y = r; P->inf = 0; return 1;
    }
    return 0;
}

static void adv_schoof_test(void) {
    adv_t_group = "schoof";
    /* curvas pequenas: Schoof contra a contagem direta por Legendre */
    int ok = 1, cases = 0;
    static const uint64_t ps[] = { 101, 103, 107, 1009, 1013, 4999, 10007, 65537, 100003 };
    for (size_t i = 0; i < sizeof ps / sizeof *ps; i++) for (int k = 0; k < 6; k++) {
        uint64_t p = ps[i], a = (adv_rand64() % p), b = (adv_rand64() % p);
        adsch_p = p;
        if (adsch_add(adsch_mul(4, adsch_mul(adsch_mul(a, a), a)), adsch_mul(27, adsch_mul(b, b))) == 0) continue;
        uint64_t s = adsch_count(p, a, b), nv = adsch_naive(p, a, b); cases++;
        if (s != nv) { ok = 0; printf("  Schoof p=%llu a=%llu b=%llu: %llu, direct count %llu\n", (unsigned long long)p, (unsigned long long)a, (unsigned long long)b, (unsigned long long)s, (unsigned long long)nv); }
    }
    char nm[128]; snprintf(nm, sizeof nm, "Schoof equals the direct Legendre count on %d random curves (p from 101 to 100003)", cases);
    adv_check(ok, nm);
    /* p de 40 e de 61 bits: N dentro de Hasse e N P = O para pontos aleatorios (a contagem direta seria longa demais) */
    uint64_t big[2] = { (1ull << 40) + 1, 2305843009213693951ull };                       /* primeiro primo acima de 2^40; 2^61 - 1 */
    while (!adsch_isprime(big[0])) big[0] += 2;
    for (int i = 0; i < 2; i++) {
        uint64_t p = big[i], a = adv_rand64() % p, b = adv_rand64() % p, N = adsch_count(p, a, b), sq = adsch_isqrt(p);
        int good = N != 0 && N + 2 * sq + 2 >= p + 1 && N <= p + 1 + 2 * sq + 2;
        for (int k = 0; k < 8 && good; k++) { AdSchAff P; if (!adsch_random_point(p, a, b, &P)) { good = 0; break; } adsch_p = p; AdSchAff R = adsch_amul(P, N, a); if (!R.inf) good = 0; }
        snprintf(nm, sizeof nm, "Schoof on a %d-bit prime: N lies in the Hasse interval and N P = O for 8 random points", i ? 61 : 40);
        adv_check(good, nm);
    }
    /* grau do polinomio de divisao */
    {
        AdSchCurve E = { 1000003, 3, 5 }; AdSchPoly h; adsch_p = E.p; adsch_a = E.a;
        adv_check(adsch_divpoly(&E, 13, &h) && h.d == (13 * 13 - 1) / 2, "division polynomial psi_13 has degree (13^2 - 1)/2 = 84");
    }
}
