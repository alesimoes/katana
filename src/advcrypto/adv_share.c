/* advcrypto/adv_share.c: compartilhamento de segredo.
 *   Shamir sobre GF(2^8) (bytes quaisquer), Shamir sobre o corpo dos escalares, e Feldman (Shamir verificavel).
 * AVISO: codigo de estudo, nao auditado. O Shamir puro nao detecta parte adulterada; o Feldman detecta, mas
 * os compromissos revelam segredo*G (seguranca computacional, nao incondicional). */

/* ---- GF(2^8) com o polinomio x^8+x^4+x^3+x+1 ---- */
static uint8_t adv_gf256_mul(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    while (b) { if (b & 1) r ^= a; a = (uint8_t)(a << 1 ^ (a & 0x80 ? 0x1b : 0)); b >>= 1; }
    return r;
}
static uint8_t adv_gf256_inv(uint8_t a) {       /* a^254 */
    uint8_t r = 1;
    for (int i = 0; i < 254; i++) r = adv_gf256_mul(r, a);
    return r;
}
/* divide segredo[len] em n partes com limiar k; a parte i (0..n-1) tem x = i+1 e vai em shares[i*len..] */
static void adv_shamir256_split(const uint8_t *secret, int len, int n, int k, uint8_t *shares) {
    uint8_t coef[255];
    for (int b = 0; b < len; b++) {
        coef[0] = secret[b];
        adv_random(coef + 1, (size_t)k - 1);
        for (int i = 0; i < n; i++) {
            uint8_t x = (uint8_t)(i + 1), y = 0;
            for (int j = k - 1; j >= 0; j--) y = adv_gf256_mul(y, x) ^ coef[j];
            shares[i * len + b] = y;
        }
    }
}
/* recompoe com m partes: xs[i] e o x da parte i, ys[i*len..] os bytes */
static void adv_shamir256_join(const uint8_t *xs, const uint8_t *ys, int m, int len, uint8_t *secret) {
    for (int b = 0; b < len; b++) {
        uint8_t acc = 0;
        for (int i = 0; i < m; i++) {
            uint8_t num = 1, den = 1;
            for (int j = 0; j < m; j++) if (j != i) { num = adv_gf256_mul(num, xs[j]); den = adv_gf256_mul(den, xs[j] ^ xs[i]); }
            acc ^= adv_gf256_mul(ys[i * len + b], adv_gf256_mul(num, adv_gf256_inv(den)));
        }
        secret[b] = acc;
    }
}

/* ---- Shamir sobre os escalares de uma curva ---- */
#define ADV_MAXDEG 16
/* avalia o polinomio coef[0..k-1] em x (Horner) */
static void adv_poly_eval(const AdvCurve *C, const AdvN *coef, int k, const AdvN *x, AdvN *y) {
    AdvN acc; advn_zero(&acc);
    for (int j = k - 1; j >= 0; j--) { advsc_mul(C, &acc, x, &acc); advsc_add(C, &acc, &coef[j], &acc); }
    *y = acc;
}
/* coeficiente de Lagrange em zero do participante ids[i]: produto de x_j / (x_j - x_i) */
static void adv_lagrange0(const AdvCurve *C, const uint64_t *ids, int m, int i, AdvN *lam) {
    AdvN num, den, xi, xj, t;
    advn_u64(&num, 1); advn_u64(&den, 1); advn_u64(&xi, ids[i]);
    for (int j = 0; j < m; j++) if (j != i) {
        advn_u64(&xj, ids[j]);
        advsc_mul(C, &num, &xj, &num); advsc_sub(C, &xj, &xi, &t); advsc_mul(C, &den, &t, &den);
    }
    advsc_inv(C, &den, &den); advsc_mul(C, &num, &den, lam);
}
/* polinomio aleatorio de grau k-1 com termo livre = segredo; partes f(1..n) */
static void adv_shamir_split(const AdvCurve *C, const AdvN *secret, int n, int k, AdvN *coef, AdvN *shares) {
    AdvN x;
    coef[0] = *secret;
    for (int j = 1; j < k; j++) advsc_rand(C, &coef[j]);
    for (int i = 0; i < n; i++) { advn_u64(&x, (uint64_t)i + 1); adv_poly_eval(C, coef, k, &x, &shares[i]); }
}
static void adv_shamir_join(const AdvCurve *C, const uint64_t *ids, const AdvN *shares, int m, AdvN *secret) {
    AdvN acc, lam, t; advn_zero(&acc);
    for (int i = 0; i < m; i++) { adv_lagrange0(C, ids, m, i, &lam); advsc_mul(C, &lam, &shares[i], &t); advsc_add(C, &acc, &t, &acc); }
    *secret = acc;
}

/* ---- Feldman: o distribuidor publica A_j = coef_j * G; cada um confere a sua parte ---- */
static void adv_feldman_commit(const AdvCurve *C, const AdvN *coef, int k, AdvPt *A) {
    for (int j = 0; j < k; j++) advec_gmul(C, &coef[j], &A[j]);
}
/* share*G == soma de id^j * A_j ? */
static int adv_feldman_verify(const AdvCurve *C, const AdvPt *A, int k, uint64_t id, const AdvN *share) {
    AdvPt lhs, rhs, t; AdvN x, pw;
    advec_gmul(C, share, &lhs); advec_inf(&rhs);
    advn_u64(&x, id); advn_u64(&pw, 1);
    for (int j = 0; j < k; j++) { advec_mul(C, &A[j], &pw, &t); advec_add(C, &rhs, &t, &rhs); advsc_mul(C, &pw, &x, &pw); }
    return advec_eq(C, &lhs, &rhs);
}

static void adv_share_test(void) {
    adv_curves_init();
    adv_t_group = "secret-sharing";
    const AdvCurve *C = &adv_p256;
    /* GF(2^8): 3 de 5 */
    const char *msg = "katana secret"; int len = (int)strlen(msg);
    uint8_t sh[5 * 32], out[32], xs[3] = { 5, 2, 4 }, ys[3 * 32];
    adv_shamir256_split((const uint8_t *)msg, len, 5, 3, sh);
    for (int i = 0; i < 3; i++) memcpy(ys + i * len, sh + (xs[i] - 1) * len, (size_t)len);
    adv_shamir256_join(xs, ys, 3, len, out);
    adv_check(memcmp(out, msg, (size_t)len) == 0, "Shamir GF(256): 3 of 5 shares recover the secret");
    adv_shamir256_join(xs, ys, 2, len, out);
    adv_check(memcmp(out, msg, (size_t)len) != 0, "Shamir GF(256): 2 shares do not recover it");
    adv_check(adv_gf256_mul(0x57, 0x83) == 0xc1 && adv_gf256_mul(0x53, adv_gf256_inv(0x53)) == 1, "GF(256) product (FIPS 197 example 57*83=c1)");
    /* corpo primo: 3 de 5, com Feldman */
    AdvN secret, coef[3], shares[5], rec, pick[3]; AdvPt A[3]; uint64_t ids[3] = { 1, 3, 5 };
    advsc_rand(C, &secret);
    adv_shamir_split(C, &secret, 5, 3, coef, shares);
    for (int i = 0; i < 3; i++) pick[i] = shares[ids[i] - 1];
    adv_shamir_join(C, ids, pick, 3, &rec);
    adv_check(advn_eq(&rec, &secret), "Shamir prime field: 3 of 5 shares recover the secret");
    adv_shamir_join(C, ids, pick, 2, &rec);
    adv_check(!advn_eq(&rec, &secret), "Shamir prime field: 2 shares do not");
    adv_feldman_commit(C, coef, 3, A);
    int ok = 1;
    for (int i = 0; i < 5; i++) ok &= adv_feldman_verify(C, A, 3, (uint64_t)i + 1, &shares[i]);
    adv_check(ok, "Feldman: every honest share verifies");
    AdvN bad, one; advn_u64(&one, 1); advsc_add(C, &shares[1], &one, &bad);
    adv_check(!adv_feldman_verify(C, A, 3, 2, &bad), "Feldman: a tampered share is rejected");
    /* as partes somam: partes de s1 + partes de s2 sao partes de s1+s2 */
    AdvN s2, c2[3], sh2[5], sum[3], tot;
    advsc_rand(C, &s2); adv_shamir_split(C, &s2, 5, 3, c2, sh2);
    for (int i = 0; i < 3; i++) advsc_add(C, &shares[ids[i] - 1], &sh2[ids[i] - 1], &sum[i]);
    adv_shamir_join(C, ids, sum, 3, &rec); advsc_add(C, &secret, &s2, &tot);
    adv_check(advn_eq(&rec, &tot), "Shamir shares are additively homomorphic");
}
