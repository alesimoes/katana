/* advcrypto/adv_he.c: criptografia homomorfica.
 *   Paillier (aditiva: soma de textos cifrados e produto por constante) e um esquema de reticulado no estilo
 *   BGV sobre o anel Z_q[x]/(x^n + 1) (soma e UMA multiplicacao de textos cifrados, sem relinearizacao).
 * AVISO: codigo de estudo, nao auditado. Os testes usam Paillier de 512 bits (inseguro; uso real pede 2048+).
 * O esquema de reticulado tem n = 256: os parametros NAO dao seguranca, servem para ver o ruido crescer e a
 * estrutura (chave, cifragem, soma, produto tensorial, decifragem com s^2). */

/* ---- Paillier ---- */
typedef struct { AdvN n, n2, phi, mu; AdvMod mn, mn2; } AdvPaillier;
static void adv_paillier_keygen(AdvPaillier *k, int pbits) {
    AdvN p, q, one, p1, q1;
    advn_u64(&one, 1);
    for (;;) {
        advn_gen_prime(&p, pbits); advn_gen_prime(&q, pbits);
        if (advn_eq(&p, &q)) continue;
        advn_mul(&k->n, &p, &q); advn_sub(&p1, &p, &one); advn_sub(&q1, &q, &one); advn_mul(&k->phi, &p1, &q1);
        if (!advn_modinv(&k->mu, &k->phi, &k->n)) continue;
        advn_mul(&k->n2, &k->n, &k->n); advmod_init(&k->mn, &k->n); advmod_init(&k->mn2, &k->n2);
        return;
    }
}
/* c = (1 + m*n) * r^n mod n^2, com g = n + 1 */
static void adv_paillier_enc(const AdvPaillier *k, const AdvN *m, AdvN *c) {
    AdvN r, rn, gm, one, g;
    advn_u64(&one, 1);
    do { advn_rand_below(&r, &k->n); advn_gcd(&g, &r, &k->n); } while (!advn_isu64(&g, 1));
    advmod_pow(&k->mn2, &r, &k->n, &rn);
    advn_mul(&gm, m, &k->n); advn_add(&gm, &gm, &one);
    advmod_mul(&k->mn2, &gm, &rn, c);
}
/* m = L(c^phi mod n^2) * mu mod n, L(x) = (x - 1) / n */
static void adv_paillier_dec(const AdvPaillier *k, const AdvN *c, AdvN *m) {
    AdvN x, one, l;
    advn_u64(&one, 1);
    advmod_pow(&k->mn2, c, &k->phi, &x); advn_sub(&x, &x, &one); advn_divmod(&x, &k->n, &l, NULL);
    advmod_mul(&k->mn, &l, &k->mu, m);
}
static void adv_paillier_add(const AdvPaillier *k, const AdvN *c1, const AdvN *c2, AdvN *c) { advmod_mul(&k->mn2, c1, c2, c); }
static void adv_paillier_mulc(const AdvPaillier *k, const AdvN *c1, const AdvN *konst, AdvN *c) { advmod_pow(&k->mn2, c1, konst, c); }

/* ---- reticulado, estilo BGV: a mensagem fica nos bits baixos (m + t*ruido) ---- */
#define ADV_LN 256
#define ADV_LQ 2305843009213693951ULL             /* 2^61 - 1 */
#define ADV_LT 257ULL                             /* modulo das mensagens */
typedef struct { uint64_t c[ADV_LN]; } AdvPoly;
typedef struct { AdvPoly s, a, b; } AdvLatKey;    /* s secreto; (a, b) publico com b + a*s = t*e */
typedef struct { AdvPoly c[3]; int n; } AdvLatCt; /* 2 componentes; 3 depois de um produto */
static uint64_t advl_mul(uint64_t a, uint64_t b) { return (uint64_t)((adv_u128)a * b % ADV_LQ); }
static uint64_t advl_add(uint64_t a, uint64_t b) { uint64_t r = a + b; return r >= ADV_LQ ? r - ADV_LQ : r; }
static uint64_t advl_sub(uint64_t a, uint64_t b) { return a >= b ? a - b : a + ADV_LQ - b; }
static uint64_t advl_small(int64_t v) { return v >= 0 ? (uint64_t)v : ADV_LQ - (uint64_t)(-v); }
static void advl_padd(const AdvPoly *a, const AdvPoly *b, AdvPoly *r) { for (int i = 0; i < ADV_LN; i++) r->c[i] = advl_add(a->c[i], b->c[i]); }
/* produto negaciclico: x^n = -1 */
static void advl_pmul(const AdvPoly *a, const AdvPoly *b, AdvPoly *r) {
    AdvPoly o; memset(&o, 0, sizeof o);
    for (int i = 0; i < ADV_LN; i++) {
        if (!a->c[i]) continue;
        for (int j = 0; j < ADV_LN; j++) {
            uint64_t p = advl_mul(a->c[i], b->c[j]); int k = i + j;
            if (k < ADV_LN) o.c[k] = advl_add(o.c[k], p); else o.c[k - ADV_LN] = advl_sub(o.c[k - ADV_LN], p);
        }
    }
    *r = o;
}
/* ruido pequeno: binomial centrada em [-2, 2] */
static void advl_noise(AdvPoly *p) {
    for (int i = 0; i < ADV_LN; i++) { uint8_t b; adv_random(&b, 1); p->c[i] = advl_small((int)(b & 1) + (int)(b >> 1 & 1) - (int)(b >> 2 & 1) - (int)(b >> 3 & 1)); }
}
static void advl_ternary(AdvPoly *p) { for (int i = 0; i < ADV_LN; i++) p->c[i] = advl_small((int64_t)adv_rand_below(3) - 1); }
static void advl_uniform(AdvPoly *p) { for (int i = 0; i < ADV_LN; i++) p->c[i] = adv_rand_below(ADV_LQ); }
static void advl_scale_t(AdvPoly *p) { for (int i = 0; i < ADV_LN; i++) p->c[i] = advl_mul(p->c[i], ADV_LT); }
static void adv_lat_keygen(AdvLatKey *k) {
    AdvPoly e, as;
    advl_ternary(&k->s); advl_uniform(&k->a); advl_noise(&e); advl_scale_t(&e);
    advl_pmul(&k->a, &k->s, &as);
    for (int i = 0; i < ADV_LN; i++) k->b.c[i] = advl_sub(e.c[i], as.c[i]);          /* b = t*e - a*s */
}
/* m: coeficientes em [0, t) */
static void adv_lat_enc(const AdvLatKey *k, const AdvPoly *m, AdvLatCt *ct) {
    AdvPoly u, e1, e2;
    advl_ternary(&u); advl_noise(&e1); advl_scale_t(&e1); advl_noise(&e2); advl_scale_t(&e2);
    advl_pmul(&k->b, &u, &ct->c[0]); advl_padd(&ct->c[0], &e1, &ct->c[0]); advl_padd(&ct->c[0], m, &ct->c[0]);
    advl_pmul(&k->a, &u, &ct->c[1]); advl_padd(&ct->c[1], &e2, &ct->c[1]);
    memset(&ct->c[2], 0, sizeof ct->c[2]); ct->n = 2;
}
/* c0 + c1*s + c2*s^2 mod q, centrado, mod t. Devolve o maior ruido visto (em bits) para estudo. */
static int adv_lat_dec(const AdvLatKey *k, const AdvLatCt *ct, AdvPoly *m) {
    AdvPoly acc = ct->c[0], t, s2; int worst = 0;
    advl_pmul(&ct->c[1], &k->s, &t); advl_padd(&acc, &t, &acc);
    if (ct->n == 3) { advl_pmul(&k->s, &k->s, &s2); advl_pmul(&ct->c[2], &s2, &t); advl_padd(&acc, &t, &acc); }
    for (int i = 0; i < ADV_LN; i++) {
        uint64_t v = acc.c[i]; int neg = v > ADV_LQ / 2; uint64_t mag = neg ? ADV_LQ - v : v;
        int bits = mag ? 64 - __builtin_clzll(mag) : 0;
        if (bits > worst) worst = bits;
        m->c[i] = neg ? (ADV_LT - mag % ADV_LT) % ADV_LT : mag % ADV_LT;
    }
    return worst;
}
static void adv_lat_add(const AdvLatCt *x, const AdvLatCt *y, AdvLatCt *r) {
    for (int i = 0; i < 3; i++) advl_padd(&x->c[i], &y->c[i], &r->c[i]);
    r->n = x->n > y->n ? x->n : y->n;
}
/* produto tensorial de dois textos de 2 componentes: (c0 d0, c0 d1 + c1 d0, c1 d1) */
static void adv_lat_mul(const AdvLatCt *x, const AdvLatCt *y, AdvLatCt *r) {
    AdvLatCt o; AdvPoly t;
    advl_pmul(&x->c[0], &y->c[0], &o.c[0]);
    advl_pmul(&x->c[0], &y->c[1], &o.c[1]); advl_pmul(&x->c[1], &y->c[0], &t); advl_padd(&o.c[1], &t, &o.c[1]);
    advl_pmul(&x->c[1], &y->c[1], &o.c[2]); o.n = 3;
    *r = o;
}
/* produto negaciclico de mensagens mod t (para conferir) */
static void advl_plain_mul(const AdvPoly *a, const AdvPoly *b, AdvPoly *r) {
    int64_t o[ADV_LN] = { 0 };
    for (int i = 0; i < ADV_LN; i++) for (int j = 0; j < ADV_LN; j++) {
        int64_t p = (int64_t)(a->c[i] * b->c[j] % ADV_LT); int k = i + j;
        if (k < ADV_LN) o[k] = (o[k] + p) % (int64_t)ADV_LT; else o[k - ADV_LN] = (o[k - ADV_LN] - p + (int64_t)ADV_LT) % (int64_t)ADV_LT;
    }
    for (int i = 0; i < ADV_LN; i++) r->c[i] = (uint64_t)o[i];
}

static void adv_he_test(void) {
    adv_t_group = "homomorphic";
    static AdvPaillier k; AdvN m1, m2, c1, c2, c3, d, t, k7;
    adv_paillier_keygen(&k, 256);
    advn_u64(&m1, 123456789); advn_u64(&m2, 987654321); advn_u64(&k7, 7);
    adv_paillier_enc(&k, &m1, &c1); adv_paillier_enc(&k, &m2, &c2);
    adv_paillier_dec(&k, &c1, &d);
    adv_check(advn_eq(&d, &m1), "Paillier: decrypt(encrypt(m)) = m");
    adv_paillier_enc(&k, &m1, &c3);
    adv_check(!advn_eq(&c1, &c3), "Paillier: encryption is randomized");
    adv_paillier_add(&k, &c1, &c2, &c3); adv_paillier_dec(&k, &c3, &d); advn_add(&t, &m1, &m2);
    adv_check(advn_eq(&d, &t), "Paillier: E(a) * E(b) decrypts to a + b");
    adv_paillier_mulc(&k, &c1, &k7, &c3); adv_paillier_dec(&k, &c3, &d); advn_mul(&t, &m1, &k7);
    adv_check(advn_eq(&d, &t), "Paillier: E(a)^k decrypts to k * a");
    /* reticulado */
    static AdvLatKey lk; static AdvPoly a, b, r, want; static AdvLatCt ca, cb, cs, cm;
    adv_lat_keygen(&lk);
    for (int i = 0; i < ADV_LN; i++) { a.c[i] = adv_rand_below(ADV_LT); b.c[i] = adv_rand_below(ADV_LT); }
    adv_lat_enc(&lk, &a, &ca); adv_lat_enc(&lk, &b, &cb);
    int n1 = adv_lat_dec(&lk, &ca, &r);
    adv_check(memcmp(&r, &a, sizeof r) == 0, "lattice scheme: decrypt(encrypt(m)) = m");
    adv_lat_add(&ca, &cb, &cs); adv_lat_dec(&lk, &cs, &r);
    for (int i = 0; i < ADV_LN; i++) want.c[i] = (a.c[i] + b.c[i]) % ADV_LT;
    adv_check(memcmp(&r, &want, sizeof r) == 0, "lattice scheme: ciphertext sum decrypts to the sum");
    adv_lat_mul(&ca, &cb, &cm); int n2 = adv_lat_dec(&lk, &cm, &r); advl_plain_mul(&a, &b, &want);
    adv_check(memcmp(&r, &want, sizeof r) == 0, "lattice scheme: ciphertext product decrypts to the ring product");
    adv_check(n1 < n2 && n2 < 60, "lattice scheme: noise grows with the product and stays under q/2");
    /* um segundo produto estoura o ruido: e o limite que relinearizacao e troca de modulo existem para empurrar */
    if (adv_t_verbose) printf("       noise: fresh %d bits, after one product %d bits (q has 61)\n", n1, n2);
}
