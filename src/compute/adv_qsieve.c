/* compute/adv_qsieve.c: peneira quadratica com varios polinomios (MPQS, Silverman 1987) para fatorar inteiros de 20 a ~37 digitos.
 *   Ideia: achar X, Y com X^2 = Y^2 (mod N) e X != +-Y; entao mdc(X - Y, N) e um fator proprio.
 *   1. base de fatores: -1, 2 e os primos p com N residuo quadratico mod p (Legendre), cada um com a raiz de N mod p;
 *   2. polinomios Q(x) = a x^2 + 2 b x + c com a = q^2, b^2 = N (mod a) e c = (b^2 - N)/a, de modo que
 *      (a x + b)^2 - N = a Q(x): os valores de Q em [-M, M) ficam perto de M sqrt(N/2), bem menores que no polinomio unico;
 *   3. peneira: soma log p nas posicoes x = a^-1 (+-t_p - b) mod p; onde a soma chega perto de log |Q(x)|, divide de verdade e
 *      guarda as relacoes que fatoram inteiras na base (lisas);
 *   4. algebra linear em GF(2): eliminacao de Gauss sobre os vetores de expoentes mod 2 acha subconjuntos cujo produto e quadrado;
 *   5. raiz: X = produto de (a x + b), Y = produto de q vezes a raiz do produto dos Q(x); mdc(X - Y, N).
 *   N < 2^124 (os valores de Q cabem em 128 bits); a raiz final usa os inteiros grandes do laboratorio. Sem a variante de primo
 *   grande nem o SIQS (troca rapida de polinomio), que levam a peneira a 100 digitos.
 * AVISO: codigo de estudo, nao auditado. */

#include <math.h>
typedef __int128 adqs_i128;
typedef unsigned __int128 adqs_u128;
#define ADQS_FBMAX 1400
typedef struct { uint32_t p, t, lg, r1, r2; } AdQsPrime;             /* primo, raiz de N mod p, log2(p), posicoes do polinomio atual */
typedef struct { adqs_i128 X; uint32_t q; uint16_t nf; uint16_t f[48]; } AdQsRel;     /* fatores: indices na base (com repeticao) */

static uint64_t adqs_powm(uint64_t a, uint64_t e, uint64_t m) { uint64_t r = 1 % m; a %= m; while (e) { if (e & 1) r = (uint64_t)((adqs_u128)r * a % m); a = (uint64_t)((adqs_u128)a * a % m); e >>= 1; } return r; }
static uint32_t adqs_mod(adqs_u128 n, uint32_t p) { return (uint32_t)(n % p); }
static int adqs_isprime32(uint32_t n) { if (n < 2) return 0; for (uint32_t d = 2; (uint64_t)d * d <= n; d++) if (n % d == 0) return 0; return 1; }
/* raiz quadrada de n mod p (p primo impar, n residuo) por Tonelli-Shanks */
static uint32_t adqs_sqrtm(uint32_t n, uint32_t p) {
    uint64_t q = p - 1, s = 0, z = 2; while (!(q & 1)) { q >>= 1; s++; }
    if (s == 1) return (uint32_t)adqs_powm(n, (p + 1) / 4, p);
    while (adqs_powm(z, (p - 1) / 2, p) != p - 1) z++;
    uint64_t m = s, c = adqs_powm(z, q, p), t = adqs_powm(n, q, p), r = adqs_powm(n, (q + 1) / 2, p);
    while (t != 1) {
        uint64_t i = 0, tt = t; while (tt != 1) { tt = tt * tt % p; i++; }
        uint64_t b = c; for (uint64_t j = 0; j + 1 < m - i; j++) b = b * b % p;
        m = i; c = b * b % p; t = t * c % p; r = r * b % p;
    }
    return (uint32_t)r;
}
static int64_t adqs_inv(int64_t a, int64_t m) {                        /* inverso mod m por Euclides; a e m coprimos */
    int64_t t = 0, nt = 1, r = m, nr = ((a % m) + m) % m;
    while (nr) { int64_t q = r / nr, x; x = t - q * nt; t = nt; nt = x; x = r - q * nr; r = nr; nr = x; }
    return t < 0 ? t + m : t;
}
static adqs_u128 adqs_isqrt(adqs_u128 n) {
    adqs_u128 x = (adqs_u128)sqrtl((long double)n);
    while (x * x > n) x--;
    while ((x + 1) * (x + 1) <= n) x++;
    return x;
}
static void adqs_to_advn(adqs_u128 v, AdvN *r) { advn_zero(r); r->v[0] = (uint64_t)v; r->v[1] = (uint64_t)(v >> 64); }

typedef struct {
    adqs_u128 N; int nfb; AdQsPrime fb[ADQS_FBMAX];
    int M, nrel, want; AdQsRel *rel;
    int polys;
} AdQs;

/* uma relacao por linha; expoentes mod 2 em bits; devolve 1 e o fator em out se achou */
static int adqs_linalg(AdQs *s, adqs_u128 *out) {
    int n = s->nrel, cols = s->nfb + 1, W = (cols + 63) / 64, H = (n + 63) / 64;
    uint64_t *m = calloc((size_t)n * W, 8), *id = calloc((size_t)n * H, 8);
    AdvN Nn; AdvMod Nm; adqs_to_advn(s->N, &Nn); advmod_init(&Nm, &Nn);
    int found = 0;
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < s->rel[i].nf; k++) m[(size_t)i * W + s->rel[i].f[k] / 64] ^= 1ull << (s->rel[i].f[k] % 64);
        id[(size_t)i * H + i / 64] |= 1ull << (i % 64);
    }
    /* eliminacao: para cada coluna, um pivo; as linhas que zeram sao dependencias */
    int *used = calloc((size_t)n, sizeof(int));
    for (int c = 0; c < cols; c++) {
        int piv = -1;
        for (int i = 0; i < n; i++) if (!used[i] && (m[(size_t)i * W + c / 64] >> (c % 64) & 1)) { piv = i; break; }
        if (piv < 0) continue;
        used[piv] = 1;
        for (int i = 0; i < n; i++) if (i != piv && (m[(size_t)i * W + c / 64] >> (c % 64) & 1)) {
            for (int w = 0; w < W; w++) m[(size_t)i * W + w] ^= m[(size_t)piv * W + w];
            for (int w = 0; w < H; w++) id[(size_t)i * H + w] ^= id[(size_t)piv * H + w];
        }
    }
    int *ex = calloc((size_t)cols, sizeof(int));
    for (int i = 0; i < n && !found; i++) {
        int zero = 1; for (int w = 0; w < W; w++) if (m[(size_t)i * W + w]) { zero = 0; break; }
        if (!zero) continue;
        /* X = prod (a x + b), Y = prod q * raiz(prod Q) */
        AdvN X, Y, t, e; advn_u64(&X, 1); advn_u64(&Y, 1); memset(ex, 0, sizeof(int) * (size_t)cols);
        for (int j = 0; j < n; j++) if (id[(size_t)i * H + j / 64] >> (j % 64) & 1) {
            adqs_i128 v = s->rel[j].X; adqs_u128 av = (adqs_u128)(v < 0 ? -v : v) % s->N;
            adqs_to_advn(av, &t); advmod_mul(&Nm, &X, &t, &X);
            advn_u64(&t, s->rel[j].q); advmod_mul(&Nm, &Y, &t, &Y);
            for (int k = 0; k < s->rel[j].nf; k++) ex[s->rel[j].f[k]]++;
        }
        for (int c = 1; c < cols; c++) if (ex[c]) { advn_u64(&t, s->fb[c - 1].p); advn_u64(&e, (uint64_t)(ex[c] / 2)); advmod_pow(&Nm, &t, &e, &t); advmod_mul(&Nm, &Y, &t, &Y); }
        /* mdc(X - Y, N) */
        AdvN d, g; if (advn_cmp(&X, &Y) >= 0) advn_sub(&d, &X, &Y); else advn_sub(&d, &Y, &X);
        advn_gcd(&g, &d, &Nn);
        if (!advn_isu64(&g, 1) && !advn_eq(&g, &Nn) && !advn_iszero(&g)) { *out = (adqs_u128)g.v[0] | (adqs_u128)g.v[1] << 64; found = 1; }
    }
    free(m); free(id); free(used); free(ex);
    return found;
}

/* fatora N (impar, composto, sem fatores pequenos); 0 se nao conseguir */
static adqs_u128 adqs_factor(adqs_u128 N, int *rels_out, int *polys_out) {
    static AdQs s; int digits = 0; for (adqs_u128 t = N; t; t /= 10) digits++;
    memset(&s, 0, sizeof s); s.N = N;
    int fbsize = digits <= 20 ? 120 : digits <= 25 ? 220 : digits <= 30 ? 400 : digits <= 33 ? 600 : digits <= 36 ? 900 : 1300;
    s.M = digits <= 25 ? 8192 : digits <= 30 ? 32768 : 65536;
    /* base: indice 0 e -1; depois 2 e os primos com (N/p) = 1 */
    s.fb[0].p = 2; s.fb[0].t = 1; s.fb[0].lg = 1; s.nfb = 1;
    for (uint32_t p = 3; s.nfb < fbsize && s.nfb < ADQS_FBMAX; p += 2) {
        if (!adqs_isprime32(p)) continue;
        uint32_t np = adqs_mod(N, p);
        if (np == 0) return p;
        if (adqs_powm(np, (p - 1) / 2, p) != 1) continue;
        s.fb[s.nfb].p = p; s.fb[s.nfb].t = adqs_sqrtm(np, p); s.fb[s.nfb].lg = (uint32_t)(log2((double)p) + 0.5); s.nfb++;
    }
    s.want = s.nfb + 24; s.rel = calloc((size_t)s.want, sizeof(AdQsRel));
    uint8_t *sieve = malloc((size_t)2 * s.M);
    /* q perto de sqrt(sqrt(2N)/M), q = 3 mod 4, (N/q) = 1 */
    adqs_u128 target = adqs_isqrt(adqs_isqrt(2 * N) / (adqs_u128)s.M);
    uint32_t pmax = s.fb[s.nfb - 1].p, thr_slack = (uint32_t)(log2((double)pmax) * 1.6 + 3);
    if (target <= pmax) target = pmax + 1;                                /* q fora da base: a e inversivel mod todo p da base */
    uint64_t q = (uint64_t)target | 3;
    adqs_u128 found = 0;
    while (s.nrel < s.want && s.polys < 20000) {
        /* proximo q */
        for (q += 4;; q += 4) {
            int pr = 1; for (uint64_t d = 3; d * d <= q; d += 2) if (q % d == 0) { pr = 0; break; }
            if (pr && adqs_powm((uint64_t)(N % q), (q - 1) / 2, q) == 1) break;
        }
        s.polys++;
        adqs_i128 a = (adqs_i128)q * q;
        /* b0^2 = N mod q (q = 3 mod 4), levantado por Hensel ate mod q^2 */
        uint64_t Nq = (uint64_t)(N % q), b0 = adqs_powm(Nq, (q + 1) / 4, q);
        adqs_i128 diff = ((adqs_i128)N - (adqs_i128)b0 * b0) / (adqs_i128)q;            /* exato */
        int64_t dm = (int64_t)(diff % (adqs_i128)q); if (dm < 0) dm += (int64_t)q;
        int64_t k = (int64_t)((adqs_u128)(uint64_t)dm * (uint64_t)adqs_inv((int64_t)(2 * b0 % q), (int64_t)q) % q);
        adqs_i128 b = (adqs_i128)b0 + (adqs_i128)k * q;
        if (((adqs_i128)b * b - (adqs_i128)N) % a != 0) continue;
        adqs_i128 c = ((adqs_i128)b * b - (adqs_i128)N) / a;
        /* peneira em [-M, M) */
        memset(sieve, 0, (size_t)2 * s.M);
        for (int i = 1; i < s.nfb; i++) {
            uint32_t p = s.fb[i].p;
            int64_t ai = adqs_inv((int64_t)(a % p), p), bp = (int64_t)(((b % p) + p) % p);
            int64_t r1 = ((int64_t)s.fb[i].t - bp + p) % p * ai % p, r2 = ((int64_t)(p - s.fb[i].t) - bp + p) % p * ai % p;
            int64_t off = (int64_t)s.M % p;                                   /* indice j = x + M */
            s.fb[i].r1 = (uint32_t)((r1 + off) % p); s.fb[i].r2 = (uint32_t)((r2 + off) % p);
            if (p < 30) continue;                                             /* os primos pequenos nao entram na peneira */
            for (int64_t r = s.fb[i].r1; r < 2 * s.M; r += p) sieve[r] += (uint8_t)s.fb[i].lg;
            if (r2 != r1) for (int64_t r = s.fb[i].r2; r < 2 * s.M; r += p) sieve[r] += (uint8_t)s.fb[i].lg;
        }
        for (int j = 0; j < 2 * s.M && s.nrel < s.want; j++) {
            int64_t x = (int64_t)j - s.M;
            adqs_i128 Q = (a * x + 2 * b) * x + c;
            if (!Q) continue;
            adqs_u128 aq = (adqs_u128)(Q < 0 ? -Q : Q);
            uint32_t lq = (uint32_t)log2((double)aq);
            if (sieve[j] + thr_slack < lq) continue;
            /* divisao de verdade */
            AdQsRel r; r.nf = 0; r.q = (uint32_t)q; r.X = a * x + b;
            if (Q < 0) r.f[r.nf++] = 0;
            while (!(aq & 1) && r.nf < 48) { aq >>= 1; r.f[r.nf++] = 1; }
            for (int i = 1; i < s.nfb && aq > 1 && r.nf < 48; i++) {
                uint32_t p = s.fb[i].p, jm = (uint32_t)(j % p);
                if (jm != s.fb[i].r1 && jm != s.fb[i].r2) continue;          /* so divide onde a raiz bate */
                while (aq % p == 0 && r.nf < 48) { aq /= p; r.f[r.nf++] = (uint16_t)(i + 1); }
            }
            if (aq != 1 || r.nf >= 48) continue;
            s.rel[s.nrel++] = r;
        }
    }
    if (s.nrel >= s.want && adqs_linalg(&s, &found)) {}
    if (rels_out) *rels_out = s.nrel;
    if (polys_out) *polys_out = s.polys;
    free(sieve); free(s.rel);
    return found;
}

static void adv_qsieve_test(void) {
    adv_t_group = "qsieve";
    struct { adqs_u128 N, f1, f2; const char *name; } cs[] = {
        { ((adqs_u128)1 << 64) + 1, 274177, 67280421310721ull, "F6 = 2^64 + 1 = 274177 x 67280421310721 (20 digits, Landry 1880)" },
        { ((adqs_u128)1 << 101) - 1, 7432339208719ull, 341117531003194129ull, "M101 = 2^101 - 1 = 7432339208719 x 341117531003194129 (31 digits)" },
        { ((adqs_u128)1 << 103) - 1, 2550183799ull, 0, "M103 = 2^103 - 1 = 2550183799 x 3976656429941438590393 (31 digits)" },
        { (adqs_u128)100000000000000003ull * 300000000000000011ull, 100000000000000003ull, 300000000000000011ull, "planted 35-digit semiprime (10^17 + 3)(3 10^17 + 11)" },
    };
    for (size_t i = 0; i < sizeof cs / sizeof *cs; i++) {
        int rels = 0, polys = 0; adqs_u128 f = adqs_factor(cs[i].N, &rels, &polys);
        int ok = f > 1 && f < cs[i].N && cs[i].N % f == 0 && (f == cs[i].f1 || cs[i].N / f == cs[i].f1);
        if (adv_t_verbose) printf("       %s: %d relations from %d polynomials\n", ok ? "found" : "failed", rels, polys);
        adv_check(ok, cs[i].name);
    }
}
