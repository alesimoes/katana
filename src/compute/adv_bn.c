/* compute/adv_bn.c: inteiros grandes de tamanho fixo (ate 2176 bits) e aritmetica modular de Montgomery.
 * Base de tudo o que vem depois (curvas, emparelhamentos, Paillier, RSA cego).
 * AVISO: codigo de estudo; os tempos dependem dos dados (nao e de tempo constante). */

#define ADV_NL 34
typedef struct { uint64_t v[ADV_NL]; } AdvN;
typedef struct { uint64_t v[2 * ADV_NL]; } AdvW;
typedef unsigned __int128 adv_u128;

/* ---- operacoes em vetores de limbs (little-endian) ---- */
static int advr_cmp(const uint64_t *a, const uint64_t *b, int n) {
    for (int i = n - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}
static uint64_t advr_add(uint64_t *r, const uint64_t *a, const uint64_t *b, int n) {
    uint64_t c = 0;
    for (int i = 0; i < n; i++) { adv_u128 t = (adv_u128)a[i] + b[i] + c; r[i] = (uint64_t)t; c = (uint64_t)(t >> 64); }
    return c;
}
static uint64_t advr_sub(uint64_t *r, const uint64_t *a, const uint64_t *b, int n) {
    uint64_t c = 0;
    for (int i = 0; i < n; i++) { adv_u128 t = (adv_u128)a[i] - b[i] - c; r[i] = (uint64_t)t; c = (uint64_t)(t >> 64) & 1; }
    return c;
}
static int advr_bits(const uint64_t *a, int n) {
    for (int i = n - 1; i >= 0; i--) if (a[i]) return 64 * i + 64 - __builtin_clzll(a[i]);
    return 0;
}
static void advr_shl(uint64_t *r, const uint64_t *a, int n, int sh) {
    int w = sh / 64, b = sh % 64;
    for (int i = n - 1; i >= 0; i--) {
        uint64_t x = i - w >= 0 ? a[i - w] << b : 0;
        if (b && i - w - 1 >= 0) x |= a[i - w - 1] >> (64 - b);
        r[i] = x;
    }
}
static void advr_shr1(uint64_t *a, int n) {
    for (int i = 0; i < n; i++) a[i] = a[i] >> 1 | (i + 1 < n ? a[i + 1] << 63 : 0);
}
/* divisao bit a bit: num fica com o resto, q (opcional) com o quociente. den tem n limbs. */
static void advr_divmod(uint64_t *num, int n, const uint64_t *den, uint64_t *q) {
    uint64_t d[2 * ADV_NL];
    int nb = advr_bits(num, n), db = advr_bits(den, n);
    if (q) memset(q, 0, (size_t)n * 8);
    if (!db || nb < db) return;
    int sh = nb - db;
    advr_shl(d, den, n, sh);
    for (int i = sh; i >= 0; i--) {
        if (advr_cmp(num, d, n) >= 0) { advr_sub(num, num, d, n); if (q) q[i / 64] |= 1ULL << (i % 64); }
        advr_shr1(d, n);
    }
}
static void advr_mul(uint64_t *r, const uint64_t *a, int an, const uint64_t *b, int bn) {
    memset(r, 0, (size_t)(an + bn) * 8);
    for (int i = 0; i < an; i++) {
        uint64_t c = 0;
        if (!a[i]) continue;
        for (int j = 0; j < bn; j++) { adv_u128 t = (adv_u128)a[i] * b[j] + r[i + j] + c; r[i + j] = (uint64_t)t; c = (uint64_t)(t >> 64); }
        r[i + bn] = c;
    }
}

/* ---- AdvN ---- */
static void advn_zero(AdvN *a) { memset(a, 0, sizeof *a); }
static void advn_u64(AdvN *a, uint64_t x) { advn_zero(a); a->v[0] = x; }
static int advn_cmp(const AdvN *a, const AdvN *b) { return advr_cmp(a->v, b->v, ADV_NL); }
static int advn_iszero(const AdvN *a) { for (int i = 0; i < ADV_NL; i++) if (a->v[i]) return 0; return 1; }
static int advn_isu64(const AdvN *a, uint64_t x) { for (int i = 1; i < ADV_NL; i++) if (a->v[i]) return 0; return a->v[0] == x; }
static int advn_eq(const AdvN *a, const AdvN *b) { return advn_cmp(a, b) == 0; }
static void advn_add(AdvN *r, const AdvN *a, const AdvN *b) { advr_add(r->v, a->v, b->v, ADV_NL); }
static void advn_sub(AdvN *r, const AdvN *a, const AdvN *b) { advr_sub(r->v, a->v, b->v, ADV_NL); }
static int advn_bit(const AdvN *a, int i) { return (int)(a->v[i / 64] >> (i % 64) & 1); }
static int advn_bits(const AdvN *a) { return advr_bits(a->v, ADV_NL); }
static int advn_limbs(const AdvN *a) { return (advn_bits(a) + 63) / 64; }
static void advn_shr1(AdvN *a) { advr_shr1(a->v, ADV_NL); }
static void advn_from_be(AdvN *a, const uint8_t *b, int n) {
    advn_zero(a);
    for (int i = 0; i < n && i < ADV_NL * 8; i++) a->v[i / 8] |= (uint64_t)b[n - 1 - i] << (8 * (i % 8));
}
static void advn_to_be(const AdvN *a, uint8_t *b, int n) {
    for (int i = 0; i < n; i++) b[n - 1 - i] = i < ADV_NL * 8 ? (uint8_t)(a->v[i / 8] >> (8 * (i % 8))) : 0;
}
static AdvN advn_hex(const char *s) {
    uint8_t b[ADV_NL * 8]; AdvN a; char t[ADV_NL * 16 + 2];
    size_t L = strlen(s);
    if (L % 2) { t[0] = '0'; memcpy(t + 1, s, L + 1); s = t; }
    int n = adv_unhex(s, b, (int)sizeof b);
    advn_from_be(&a, b, n);
    return a;
}
static void advn_mulw(AdvW *r, const AdvN *a, const AdvN *b) { advr_mul(r->v, a->v, ADV_NL, b->v, ADV_NL); }
/* w mod m */
static void advw_mod(AdvN *r, const AdvW *w, const AdvN *m) {
    uint64_t t[2 * ADV_NL], d[2 * ADV_NL] = { 0 };
    memcpy(t, w->v, sizeof t); memcpy(d, m->v, sizeof m->v);
    advr_divmod(t, 2 * ADV_NL, d, NULL);
    memcpy(r->v, t, sizeof r->v);
}
static void advn_divmod(const AdvN *a, const AdvN *b, AdvN *q, AdvN *r) {
    AdvN t = *a, qq;
    advr_divmod(t.v, ADV_NL, b->v, qq.v);
    if (q) *q = qq;
    if (r) *r = t;
}
static void advn_mod(AdvN *r, const AdvN *a, const AdvN *m) { advn_divmod(a, m, NULL, r); }
/* produto que cabe em AdvN (quem chama garante) */
static void advn_mul(AdvN *r, const AdvN *a, const AdvN *b) { AdvW w; advn_mulw(&w, a, b); memcpy(r->v, w.v, sizeof r->v); }
/* (a*b) mod m para qualquer m (lento: divisao bit a bit) */
static void advn_mulmod(AdvN *r, const AdvN *a, const AdvN *b, const AdvN *m) { AdvW w; advn_mulw(&w, a, b); advw_mod(r, &w, m); }
/* bytes big-endian (ate 2*ADV_NL*8) reduzidos mod m */
static void advn_bytes_mod(AdvN *r, const uint8_t *b, int n, const AdvN *m) {
    AdvW w; memset(&w, 0, sizeof w);
    for (int i = 0; i < n && i < 2 * ADV_NL * 8; i++) w.v[i / 8] |= (uint64_t)b[n - 1 - i] << (8 * (i % 8));
    advw_mod(r, &w, m);
}
static uint64_t advn_mod_u64(const AdvN *a, uint64_t d) {
    adv_u128 r = 0;
    for (int i = ADV_NL - 1; i >= 0; i--) r = ((r << 64) | a->v[i]) % d;
    return (uint64_t)r;
}
static void advn_gcd(AdvN *g, const AdvN *a, const AdvN *b) {
    AdvN x = *a, y = *b, t;
    while (!advn_iszero(&y)) { advn_mod(&t, &x, &y); x = y; y = t; }
    *g = x;
}
/* inverso de a mod m pelo algoritmo de Euclides estendido; 0 se nao existe */
static int advn_modinv(AdvN *out, const AdvN *a, const AdvN *m) {
    AdvN r0 = *m, r1, t0, t1, q, r2, qt, t2;
    advn_mod(&r1, a, m); advn_zero(&t0); advn_u64(&t1, 1);
    while (!advn_iszero(&r1)) {
        advn_divmod(&r0, &r1, &q, &r2);
        advn_mulmod(&qt, &q, &t1, m);
        if (advn_cmp(&t0, &qt) >= 0) advn_sub(&t2, &t0, &qt); else { advn_sub(&t2, m, &qt); advn_add(&t2, &t2, &t0); }
        t0 = t1; t1 = t2; r0 = r1; r1 = r2;
    }
    if (!advn_isu64(&r0, 1)) return 0;
    *out = t0;
    return 1;
}
static void advn_rand_bits(AdvN *a, int bits) {
    advn_zero(a);
    adv_random(a->v, (size_t)((bits + 63) / 64) * 8);
    if (bits % 64) a->v[bits / 64] &= (1ULL << (bits % 64)) - 1;
}
/* uniforme em [0, m) por rejeicao */
static void advn_rand_below(AdvN *a, const AdvN *m) {
    int bits = advn_bits(m);
    do advn_rand_bits(a, bits); while (advn_cmp(a, m) >= 0);
}

/* ---- Montgomery: modulo impar, n limbs; R = 2^(64n) ---- */
typedef struct { AdvN m; int n; uint64_t ni; AdvN rr, one; } AdvMod;
static void advmod_init(AdvMod *c, const AdvN *m) {
    AdvW w; uint64_t x = 1;
    c->m = *m; c->n = advn_limbs(m);
    for (int i = 0; i < 6; i++) x *= 2 - m->v[0] * x;      /* inverso de m mod 2^64 (Newton) */
    c->ni = (uint64_t)0 - x;
    memset(&w, 0, sizeof w); w.v[2 * c->n] = 1; advw_mod(&c->rr, &w, m);
    memset(&w, 0, sizeof w); w.v[c->n] = 1; advw_mod(&c->one, &w, m);
}
/* r = a*b/R mod m (CIOS) */
static void adv_mm(const AdvMod *c, const AdvN *a, const AdvN *b, AdvN *r) {
    uint64_t t[ADV_NL + 2]; int n = c->n; const uint64_t *M = c->m.v;
    memset(t, 0, (size_t)(n + 2) * 8);
    for (int i = 0; i < n; i++) {
        uint64_t carry = 0, bi = b->v[i], mq;
        adv_u128 uv;
        for (int j = 0; j < n; j++) { uv = (adv_u128)a->v[j] * bi + t[j] + carry; t[j] = (uint64_t)uv; carry = (uint64_t)(uv >> 64); }
        uv = (adv_u128)t[n] + carry; t[n] = (uint64_t)uv; t[n + 1] = (uint64_t)(uv >> 64);
        mq = t[0] * c->ni;
        uv = (adv_u128)mq * M[0] + t[0]; carry = (uint64_t)(uv >> 64);
        for (int j = 1; j < n; j++) { uv = (adv_u128)mq * M[j] + t[j] + carry; t[j - 1] = (uint64_t)uv; carry = (uint64_t)(uv >> 64); }
        uv = (adv_u128)t[n] + carry; t[n - 1] = (uint64_t)uv; t[n] = t[n + 1] + (uint64_t)(uv >> 64);
    }
    if (t[n] || advr_cmp(t, M, n) >= 0) advr_sub(t, t, M, n);
    memcpy(r->v, t, (size_t)n * 8);
    for (int i = n; i < ADV_NL; i++) r->v[i] = 0;
}
static void advmod_to(const AdvMod *c, const AdvN *a, AdvN *r) { adv_mm(c, a, &c->rr, r); }
static void advmod_from(const AdvMod *c, const AdvN *a, AdvN *r) { AdvN one; advn_u64(&one, 1); adv_mm(c, a, &one, r); }
/* soma e subtracao modulares (valem nos dois dominios); entradas < m */
static void advmod_add(const AdvMod *c, const AdvN *a, const AdvN *b, AdvN *r) {
    uint64_t t[ADV_NL]; int n = c->n;
    uint64_t cy = advr_add(t, a->v, b->v, n);
    if (cy || advr_cmp(t, c->m.v, n) >= 0) advr_sub(t, t, c->m.v, n);
    memcpy(r->v, t, (size_t)n * 8);
    for (int i = n; i < ADV_NL; i++) r->v[i] = 0;
}
static void advmod_sub(const AdvMod *c, const AdvN *a, const AdvN *b, AdvN *r) {
    uint64_t t[ADV_NL]; int n = c->n;
    if (advr_sub(t, a->v, b->v, n)) advr_add(t, t, c->m.v, n);
    memcpy(r->v, t, (size_t)n * 8);
    for (int i = n; i < ADV_NL; i++) r->v[i] = 0;
}
static void advmod_neg(const AdvMod *c, const AdvN *a, AdvN *r) { AdvN z; advn_zero(&z); advmod_sub(c, &z, a, r); }
/* produto no dominio normal: duas multiplicacoes de Montgomery */
static void advmod_mul(const AdvMod *c, const AdvN *a, const AdvN *b, AdvN *r) { AdvN t; adv_mm(c, a, b, &t); adv_mm(c, &t, &c->rr, r); }
/* potencia com base ja no dominio de Montgomery; resultado tambem */
static void advmod_mpow(const AdvMod *c, const AdvN *base, const AdvN *e, AdvN *r) {
    AdvN acc = c->one, b = *base;
    for (int i = advn_bits(e) - 1; i >= 0; i--) {
        adv_mm(c, &acc, &acc, &acc);
        if (advn_bit(e, i)) adv_mm(c, &acc, &b, &acc);
    }
    *r = acc;
}
/* potencia no dominio normal */
static void advmod_pow(const AdvMod *c, const AdvN *base, const AdvN *e, AdvN *r) {
    AdvN b; advn_mod(&b, base, &c->m); advmod_to(c, &b, &b);
    advmod_mpow(c, &b, e, &b); advmod_from(c, &b, r);
}
/* inverso por Fermat (modulo primo), dominio normal; inverso de 0 e 0 */
static void advmod_inv(const AdvMod *c, const AdvN *a, AdvN *r) {
    AdvN e, two; advn_u64(&two, 2); advn_sub(&e, &c->m, &two);
    advmod_pow(c, a, &e, r);
}
/* inverso por Fermat no dominio de Montgomery */
static void advmod_minv(const AdvMod *c, const AdvN *a, AdvN *r) {
    AdvN e, two; advn_u64(&two, 2); advn_sub(&e, &c->m, &two);
    advmod_mpow(c, a, &e, r);
}
/* raiz quadrada no dominio de Montgomery para primo = 3 mod 4; 0 se a nao e quadrado */
static int advmod_msqrt(const AdvMod *c, const AdvN *a, AdvN *r) {
    AdvN e, one, s, chk; advn_u64(&one, 1); advn_add(&e, &c->m, &one); advn_shr1(&e); advn_shr1(&e);
    advmod_mpow(c, a, &e, &s); adv_mm(c, &s, &s, &chk);
    int ok = advn_eq(&chk, a);
    *r = s;
    return ok;
}

/* ---- primos ---- */
static int advn_is_prime(const AdvN *n, int rounds) {
    static const uint16_t sp[] = { 3,5,7,11,13,17,19,23,29,31,37,41,43,47,53,59,61,67,71,73,79,83,89,97,101,103,107,109,113,127,131,137,139,149,151,157,163,167,173,179,181,191,193,197,199,211,223,227,229,233,239,241,251 };
    AdvN one, nm1, d, a, x; AdvMod c; int s = 0;
    if (advn_bits(n) <= 1) return 0;
    if (advn_isu64(n, 2)) return 1;
    if (!(n->v[0] & 1)) return 0;
    for (size_t i = 0; i < sizeof sp / sizeof *sp; i++) { if (advn_isu64(n, sp[i])) return 1; if (advn_mod_u64(n, sp[i]) == 0) return 0; }
    advn_u64(&one, 1); advn_sub(&nm1, n, &one); d = nm1;
    while (!(d.v[0] & 1)) { advn_shr1(&d); s++; }
    advmod_init(&c, n);
    for (int k = 0; k < rounds; k++) {
        do advn_rand_below(&a, &nm1); while (advn_bits(&a) < 2);
        advmod_pow(&c, &a, &d, &x);
        if (advn_isu64(&x, 1) || advn_eq(&x, &nm1)) continue;
        int comp = 1;
        for (int r = 1; r < s && comp; r++) { advmod_mul(&c, &x, &x, &x); if (advn_eq(&x, &nm1)) comp = 0; }
        if (comp) return 0;
    }
    return 1;
}
static void advn_gen_prime(AdvN *p, int bits) {
    for (;;) {
        advn_rand_bits(p, bits);
        p->v[(bits - 1) / 64] |= 1ULL << ((bits - 1) % 64);
        if (bits >= 3) p->v[(bits - 2) / 64] |= 1ULL << ((bits - 2) % 64);     /* os dois bits de cima: o produto de dois primos tem 2*bits */
        p->v[0] |= 1;
        if (advn_is_prime(p, 24)) return;
    }
}

static void adv_bn_test(void) {
    adv_t_group = "bignum";
    AdvN a = advn_hex("ffffffffffffffffffffffffffffffffffffffffffffffff"), b = advn_hex("123456789abcdef0fedcba9876543210"), q, r, t, u;
    advn_divmod(&a, &b, &q, &r);
    advn_mul(&t, &q, &b); advn_add(&t, &t, &r);
    adv_check(advn_eq(&t, &a) && advn_cmp(&r, &b) < 0, "a = q*b + r");
    /* 2^127-1 e 2^521-1 sao primos de Mersenne; 2^128+1 e composto */
    AdvN one, m127, m521, f7; advn_u64(&one, 1);
    advn_zero(&m127); m127.v[1] = 1ULL << 63; advn_sub(&m127, &m127, &one);
    advn_zero(&m521); m521.v[8] = 1ULL << 9; advn_sub(&m521, &m521, &one);
    advn_zero(&f7); f7.v[2] = 1; f7.v[0] = 1;
    adv_check(advn_is_prime(&m127, 8), "2^127-1 is prime");
    adv_check(advn_is_prime(&m521, 4), "2^521-1 is prime");
    adv_check(!advn_is_prime(&f7, 8), "2^128+1 is composite");
    /* Montgomery contra a divisao lenta */
    AdvMod c; advmod_init(&c, &m521);
    advn_rand_below(&a, &m521); advn_rand_below(&b, &m521);
    advmod_mul(&c, &a, &b, &t); advn_mulmod(&u, &a, &b, &m521);
    adv_check(advn_eq(&t, &u), "Montgomery product equals schoolbook product");
    advmod_inv(&c, &a, &t); advmod_mul(&c, &t, &a, &u);
    adv_check(advn_isu64(&u, 1), "Fermat inverse");
    adv_check(advn_modinv(&t, &a, &m521) && (advmod_mul(&c, &t, &a, &u), advn_isu64(&u, 1)), "Euclid inverse");
    AdvN six, nine, g; advn_u64(&six, 6); advn_u64(&nine, 9); advn_gcd(&g, &six, &nine);
    adv_check(advn_isu64(&g, 3) && !advn_modinv(&t, &six, &nine), "gcd and non-invertible element");
    AdvN p; advn_gen_prime(&p, 96);
    adv_check(advn_bits(&p) == 96 && advn_is_prime(&p, 8), "random 96-bit prime");
}
