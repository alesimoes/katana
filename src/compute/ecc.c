/* ---------- compute: curvas de Weierstrass y^2 = x^3 + ax + b: P-256, P-384, P-521 (SP 800-186) e secp256k1 (SEC 2) ----------
 * Pontos projetivos em Montgomery e a formula de soma completa de Renes, Costello e Batina (2016, algoritmo 1): vale para qualquer par de
 * pontos, inclusive iguais e o infinito, entao a multiplicacao nao tem casos especiais. ECDH (SP 800-56A), ECDSA com k da RFC 6979 e
 * Schnorr da BIP 340 (secp256k1). */
#define CY_ECW 9
typedef struct { const char *name, *p, *a, *b, *gx, *gy, *n; int bits, hash; const uint8_t *oid; int oidn; } CyCurveDef;
enum { CYC_P256, CYC_P384, CYC_P521, CYC_K256, CYC_N };
static const uint8_t CY_OID_P256[] = {0x2A,0x86,0x48,0xCE,0x3D,3,1,7}, CY_OID_P384[] = {0x2B,0x81,4,0,0x22}, CY_OID_P521[] = {0x2B,0x81,4,0,0x23}, CY_OID_K256[] = {0x2B,0x81,4,0,0x0A};
static const CyCurveDef CY_CURVES[CYC_N] = {
    {"p256", "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff", "ffffffff00000001000000000000000000000000fffffffffffffffffffffffc",
     "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b", "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
     "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5", "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551", 256, CYH_SHA256, CY_OID_P256, 8},
    {"p384", "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff", "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000fffffffc",
     "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef", "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7",
     "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f", "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973", 384, CYH_SHA384, CY_OID_P384, 5},
    {"p521", "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     "01fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffc",
     "0051953eb9618e1c9a1f929a21a0b68540eea2da725b99b315f3b8b489918ef109e156193951ec7e937b1652c0bd3bb1bf073573df883d2c34f1ef451fd46b503f00",
     "00c6858e06b70404e9cd9e3ecb662395b4429c648139053fb521f828af606b4d3dbaa14b5e77efe75928fe1dc127a2ffa8de3348b3c1856a429bf97e7e31c2e5bd66",
     "011839296a789a3bc0045c8a5fb42c7d1bd998f54449579b446817afbd17273e662c97ee72995ef42640c550b9013fad0761353c7086a272c24088be94769fd16650",
     "01fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e91386409", 521, CYH_SHA512, CY_OID_P521, 5},
    {"secp256k1", "fffffffffffffffffffffffffffffffffffffffffffffffffffffffefffffc2f", "00", "07", "79be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798",
     "483ada7726a3c4655da4fbfc0e1108a8fd17b448a68554199c47d08ffb10d4b8", "fffffffffffffffffffffffffffffffebaaedce6af48a03bbfd25e8cd0364141", 256, CYH_SHA256, CY_OID_K256, 5} };
typedef struct { uint64_t x[CY_ECW], y[CY_ECW], z[CY_ECW]; } CyPt;
typedef struct { const CyCurveDef *d; int id, n, fb, ready; CyMont p, q; uint64_t a[CY_ECW], b[CY_ECW], b3[CY_ECW]; CyPt g; } CyCurve;      /* fb: bytes de uma coordenada */
static void cy_hexw(uint64_t *w, int n, const char *h) { CyBuf b = {0}; cy_hex_dec(&b, (const uint8_t *)h, strlen(h)); cy_mp_rd(w, n, b.p, b.n); cy_free(&b); }
static const CyCurve *cy_curve(int id) {
    static CyCurve C[CYC_N]; CyCurve *c = &C[id];
    if (c->ready) return c;
    c->d = &CY_CURVES[id]; c->id = id; c->fb = (c->d->bits + 7) / 8; c->n = (c->d->bits + 63) / 64;
    uint64_t t[CY_ECW]; const int n = c->n;
    cy_hexw(t, n, c->d->p); cy_mt_init(&c->p, t, n); cy_hexw(t, n, c->d->n); cy_mt_init(&c->q, t, n);
    cy_hexw(t, n, c->d->a); cy_mt_to(c->a, t, &c->p); cy_hexw(t, n, c->d->b); cy_mt_to(c->b, t, &c->p);
    cy_mt_add(c->b3, c->b, c->b, &c->p); cy_mt_add(c->b3, c->b3, c->b, &c->p);
    cy_hexw(t, n, c->d->gx); cy_mt_to(c->g.x, t, &c->p); cy_hexw(t, n, c->d->gy); cy_mt_to(c->g.y, t, &c->p); memcpy(c->g.z, c->p.one, (size_t)n * 8);
    c->ready = 1; return c;
}
static void cy_pt_inf(const CyCurve *c, CyPt *r) { memset(r, 0, sizeof *r); memcpy(r->y, c->p.one, (size_t)c->n * 8); }
static void cy_pt_add(const CyCurve *c, CyPt *r, const CyPt *P, const CyPt *Q) {
    uint64_t t0[CY_ECW], t1[CY_ECW], t2[CY_ECW], t3[CY_ECW], t4[CY_ECW], t5[CY_ECW], X[CY_ECW], Y[CY_ECW], Z[CY_ECW]; const CyMont *M = &c->p;
#define MU(r, a, b) cy_mt_mul(r, a, b, M)
#define AD(r, a, b) cy_mt_add(r, a, b, M)
#define SU(r, a, b) cy_mt_sub(r, a, b, M)
    MU(t0, P->x, Q->x); MU(t1, P->y, Q->y); MU(t2, P->z, Q->z);
    AD(t3, P->x, P->y); AD(t4, Q->x, Q->y); MU(t3, t3, t4); AD(t4, t0, t1); SU(t3, t3, t4);
    AD(t4, P->x, P->z); AD(t5, Q->x, Q->z); MU(t4, t4, t5); AD(t5, t0, t2); SU(t4, t4, t5);
    AD(t5, P->y, P->z); AD(X, Q->y, Q->z); MU(t5, t5, X); AD(X, t1, t2); SU(t5, t5, X);
    MU(Z, c->a, t4); MU(X, c->b3, t2); AD(Z, X, Z); SU(X, t1, Z); AD(Z, t1, Z); MU(Y, X, Z);
    AD(t1, t0, t0); AD(t1, t1, t0); MU(t2, c->a, t2); MU(t4, c->b3, t4); AD(t1, t1, t2); SU(t2, t0, t2); MU(t2, c->a, t2); AD(t4, t4, t2);
    MU(t0, t1, t4); AD(Y, Y, t0); MU(t0, t5, t4); MU(X, t3, X); SU(X, X, t0); MU(t0, t3, t1); MU(Z, t5, Z); AD(Z, Z, t0);
    memcpy(r->x, X, sizeof X); memcpy(r->y, Y, sizeof Y); memcpy(r->z, Z, sizeof Z);
}
static void cy_pt_neg(const CyCurve *c, CyPt *r, const CyPt *P) { const uint64_t z[CY_ECW] = {0}; *r = *P; cy_mt_sub(r->y, z, P->y, &c->p); }
static void cy_pt_mul(const CyCurve *c, CyPt *r, const CyPt *P, const uint64_t *k) {      /* janela de 4 bits com leitura da tabela inteira */
    CyPt T[16], R, S; const int n = c->n;
    memset(T, 0, sizeof T); cy_pt_inf(c, &T[0]);
    for (int i = 1; i < 16; i++) cy_pt_add(c, &T[i], &T[i - 1], P);
    cy_pt_inf(c, &R); memset(&S, 0, sizeof S);
    for (int i = n * 16 - 1; i >= 0; i--) {
        for (int j = 0; j < 4; j++) cy_pt_add(c, &R, &R, &R);
        const uint64_t w = k[i / 16] >> 4 * (i % 16) & 15;
        for (uint64_t j = 0; j < 16; j++) { const uint64_t m = 0 - (uint64_t)(((j ^ w) - 1) >> 63); cy_mp_sel(S.x, T[j].x, m, n); cy_mp_sel(S.y, T[j].y, m, n); cy_mp_sel(S.z, T[j].z, m, n); }
        cy_pt_add(c, &R, &R, &S);
    }
    *r = R; cy_wipe(T, sizeof T); cy_wipe(&R, sizeof R); cy_wipe(&S, sizeof S);
}
static int cy_pt_affine(const CyCurve *c, const CyPt *P, uint64_t *x, uint64_t *y) {      /* coordenadas normais (fora de Montgomery); 0 = infinito */
    if (cy_mp_zero(P->z, c->n)) return 0;
    uint64_t zi[CY_ECW], t[CY_ECW]; cy_mt_inv(zi, P->z, &c->p);
    cy_mt_mul(t, P->x, zi, &c->p); cy_mt_from(x, t, &c->p);
    if (y) { cy_mt_mul(t, P->y, zi, &c->p); cy_mt_from(y, t, &c->p); }
    cy_wipe(zi, sizeof zi); return 1;
}
static void cy_ec_rhs(const CyCurve *c, uint64_t *r, const uint64_t *x) { uint64_t t[CY_ECW]; cy_mt_mul(t, x, x, &c->p); cy_mt_add(t, t, c->a, &c->p); cy_mt_mul(t, t, x, &c->p); cy_mt_add(r, t, c->b, &c->p); }
static int cy_pt_set(const CyCurve *c, CyPt *P, const uint64_t *x, const uint64_t *y) {      /* confere que o ponto esta na curva */
    uint64_t l[CY_ECW], r[CY_ECW]; const int n = c->n;
    if (!cy_mp_lt(x, c->p.m, n) || !cy_mp_lt(y, c->p.m, n)) return 0;
    memset(P, 0, sizeof *P); cy_mt_to(P->x, x, &c->p); cy_mt_to(P->y, y, &c->p); memcpy(P->z, c->p.one, (size_t)n * 8);
    cy_mt_mul(l, P->y, P->y, &c->p); cy_ec_rhs(c, r, P->x);
    return !memcmp(l, r, (size_t)n * 8);
}
static int cy_pt_lift(const CyCurve *c, CyPt *P, const uint64_t *x, int odd) {      /* y a partir de x; os quatro primos sao 3 mod 4: raiz = v^((p+1)/4) */
    uint64_t e[CY_ECW], t[CY_ECW], one[CY_ECW] = {1}, y[CY_ECW]; const int n = c->n;
    if (!cy_mp_lt(x, c->p.m, n)) return 0;
    cy_mp_add(e, c->p.m, one, n);
    for (int k = 0; k < 2; k++) for (int i = 0; i < n; i++) e[i] = e[i] >> 1 | (i + 1 < n ? e[i + 1] << 63 : 0);
    cy_mt_to(t, x, &c->p); cy_ec_rhs(c, t, t); cy_mt_pow(t, t, e, n, &c->p); cy_mt_from(y, t, &c->p);
    if ((int)(y[0] & 1) != odd) { if (cy_mp_zero(y, n)) return 0; cy_mp_sub(y, c->p.m, y, n); }
    return cy_pt_set(c, P, x, y);
}
static int cy_pt_dec(const CyCurve *c, CyPt *P, const uint8_t *b, size_t len) {      /* SEC 1: 04 x y, ou 02/03 x */
    uint64_t x[CY_ECW], y[CY_ECW]; const size_t f = (size_t)c->fb;
    if (len == 2 * f + 1 && b[0] == 4) { cy_mp_rd(x, c->n, b + 1, f); cy_mp_rd(y, c->n, b + 1 + f, f); return cy_pt_set(c, P, x, y); }
    if (len == f + 1 && (b[0] == 2 || b[0] == 3)) { cy_mp_rd(x, c->n, b + 1, f); return cy_pt_lift(c, P, x, b[0] & 1); }
    return 0;
}
static size_t cy_pt_enc(const CyCurve *c, const CyPt *P, uint8_t *o, int compact) {      /* infinito = um byte zero */
    uint64_t x[CY_ECW], y[CY_ECW]; const size_t f = (size_t)c->fb;
    if (!cy_pt_affine(c, P, x, y)) { o[0] = 0; return 1; }
    cy_mp_wr(x, o + 1, f); if (compact) { o[0] = (uint8_t)(2 | (y[0] & 1)); return f + 1; }
    o[0] = 4; cy_mp_wr(y, o + 1 + f, f); return 2 * f + 1;
}
static int cy_ec_scalar(const CyCurve *c, uint64_t *d, const uint8_t *p) {      /* fb bytes; 1..n-1 */
    cy_mp_rd(d, c->n, p, (size_t)c->fb); return !cy_mp_zero(d, c->n) && cy_mp_lt(d, c->q.m, c->n);
}
static int cy_ec_keygen(const CyCurve *c, uint8_t *priv) {
    uint64_t d[CY_ECW];
    for (int i = 0; i < 256; i++) { if (!cy_random(priv, (size_t)c->fb)) return 0; if (c->d->bits % 8) priv[0] &= (uint8_t)((1 << c->d->bits % 8) - 1); if (cy_ec_scalar(c, d, priv)) { cy_wipe(d, sizeof d); return 1; } }
    return 0;
}
static int cy_ec_pub(const CyCurve *c, const uint8_t *priv, uint8_t *pub) {
    uint64_t d[CY_ECW]; CyPt R; if (!cy_ec_scalar(c, d, priv)) return 0;
    cy_pt_mul(c, &R, &c->g, d); cy_pt_enc(c, &R, pub, 0); cy_wipe(d, sizeof d); return 1;
}
static int cy_ecdh(const CyCurve *c, const uint8_t *priv, const uint8_t *pub, size_t pn, uint8_t *out) {      /* a coordenada x */
    uint64_t d[CY_ECW], x[CY_ECW]; CyPt P, R; if (!cy_ec_scalar(c, d, priv) || !cy_pt_dec(c, &P, pub, pn)) return 0;
    cy_pt_mul(c, &R, &P, d); const int ok = cy_pt_affine(c, &R, x, NULL); if (ok) cy_mp_wr(x, out, (size_t)c->fb);
    cy_wipe(d, sizeof d); cy_wipe(x, sizeof x); cy_wipe(&R, sizeof R); return ok;
}
/* bits2int da RFC 6979: os bits mais altos do resumo, tantos quantos os da ordem */
static void cy_bits2int(const CyCurve *c, uint64_t *r, const uint8_t *h, size_t hn) {
    const size_t f = (size_t)c->fb; cy_mp_rd(r, c->n, h, hn < f ? hn : f);
    const int ex = (int)(hn < f ? hn : f) * 8 - c->d->bits;
    if (ex > 0) for (int i = 0; i < c->n; i++) r[i] = r[i] >> ex | (i + 1 < c->n ? r[i + 1] << (64 - ex) : 0);
}
static void cy_modq(const CyCurve *c, uint64_t *r) { uint64_t u[CY_ECW]; const uint64_t b = cy_mp_sub(u, r, c->q.m, c->n); cy_mp_sel(r, u, b - 1, c->n); }      /* r < 2q */
/* assinatura = r | s, fb bytes cada; alg = o resumo que gerou h */
static int cy_ecdsa_sign(const CyCurve *c, const uint8_t *priv, int alg, const uint8_t *h, size_t hn, uint8_t *sig) {
    uint64_t d[CY_ECW], z[CY_ECW], k[CY_ECW], r[CY_ECW], s[CY_ECW], t[CY_ECW]; const size_t f = (size_t)c->fb, H = (size_t)CY_HASH[alg].out;
    uint8_t V[CY_HMAX], K[CY_HMAX], zb[80], sep = 0, T[160]; int ok = 0;
    if (!cy_ec_scalar(c, d, priv)) return 0;
    cy_bits2int(c, z, h, hn); cy_modq(c, z); cy_mp_wr(z, zb, f); memset(V, 1, H); memset(K, 0, H);
    for (sep = 0; sep < 2; sep++) { CyHmac m; cy_hmac_init(&m, alg, K, H); cy_hash_add(&m.in, V, H); cy_hash_add(&m.in, &sep, 1); cy_hash_add(&m.in, priv, f); cy_hash_add(&m.in, zb, f); cy_hmac_end(&m, K); cy_hmac(alg, K, H, V, H, V); }
    for (int tries = 0; tries < 100 && !ok; tries++) {
        size_t n = 0; while (n < f) { cy_hmac(alg, K, H, V, H, V); memcpy(T + n, V, H); n += H; }
        cy_bits2int(c, k, T, n);
        if (!cy_mp_zero(k, c->n) && cy_mp_lt(k, c->q.m, c->n)) {
            CyPt R; cy_pt_mul(c, &R, &c->g, k); cy_pt_affine(c, &R, r, NULL); cy_modq(c, r); cy_wipe(&R, sizeof R);
            uint64_t kd[CY_ECW]; cy_mt_to(kd, k, &c->q); cy_mt_inv(kd, kd, &c->q);      /* s = k^-1 (z + r d) */
            cy_mt_to(t, r, &c->q); cy_mt_mul(s, t, d, &c->q); cy_mt_add(s, s, z, &c->q); cy_mt_mul(s, s, kd, &c->q); cy_wipe(kd, sizeof kd);
            ok = !cy_mp_zero(r, c->n) && !cy_mp_zero(s, c->n);
        }
        if (!ok) { CyHmac m; sep = 0; cy_hmac_init(&m, alg, K, H); cy_hash_add(&m.in, V, H); cy_hash_add(&m.in, &sep, 1); cy_hmac_end(&m, K); cy_hmac(alg, K, H, V, H, V); }
    }
    if (ok) { cy_mp_wr(r, sig, f); cy_mp_wr(s, sig + f, f); }
    cy_wipe(d, sizeof d); cy_wipe(k, sizeof k); cy_wipe(V, sizeof V); cy_wipe(K, sizeof K); cy_wipe(T, sizeof T);
    return ok;
}
static int cy_ecdsa_verify(const CyCurve *c, const uint8_t *pub, size_t pn, const uint8_t *h, size_t hn, const uint8_t *sig) {
    uint64_t r[CY_ECW], s[CY_ECW], z[CY_ECW], w[CY_ECW], u[CY_ECW], x[CY_ECW]; CyPt P, A, B; const size_t f = (size_t)c->fb;
    if (!cy_pt_dec(c, &P, pub, pn) || !cy_ec_scalar(c, r, sig) || !cy_ec_scalar(c, s, sig + f)) return 0;
    cy_bits2int(c, z, h, hn); cy_modq(c, z);
    cy_mt_to(w, s, &c->q); cy_mt_inv(w, w, &c->q);      /* w em Montgomery vezes um numero normal da um numero normal */
    cy_mt_mul(u, z, w, &c->q); cy_pt_mul(c, &A, &c->g, u); cy_mt_mul(u, r, w, &c->q); cy_pt_mul(c, &B, &P, u); cy_pt_add(c, &A, &A, &B);
    if (!cy_pt_affine(c, &A, x, NULL)) return 0;
    cy_modq(c, x); return !memcmp(x, r, (size_t)c->n * 8);
}
/* ---- Schnorr, BIP 340: chave publica = so o x (32 bytes); assinatura = x de R | s ---- */
static void cy_tagged(const char *tag, const CyStr *in, int k, uint64_t *e, uint8_t *raw) {
    uint8_t t[32]; CyHash h; cy_hash(CYH_SHA256, tag, strlen(tag), t); cy_hash_init(&h, CYH_SHA256); cy_hash_add(&h, t, 32); cy_hash_add(&h, t, 32);
    for (int i = 0; i < k; i++) cy_hash_add(&h, in[i].p, in[i].n);
    cy_hash_end(&h, t);
    if (raw) memcpy(raw, t, 32);
    if (e) { const CyCurve *c = cy_curve(CYC_K256); cy_mp_rd(e, 4, t, 32); cy_modq(c, e); }
    cy_wipe(t, 32);
}
static int cy_schnorr_verify(const uint8_t *px, const uint8_t *msg, size_t n, const uint8_t *sig) {
    const CyCurve *c = cy_curve(CYC_K256); uint64_t x[CY_ECW], s[CY_ECW], e[CY_ECW], y[CY_ECW]; CyPt P, A, B;
    cy_mp_rd(x, 4, px, 32); cy_mp_rd(s, 4, sig + 32, 32);
    if (!cy_pt_lift(c, &P, x, 0) || !cy_mp_lt(s, c->q.m, 4)) return 0;
    const CyStr in[3] = { {sig, 32}, {px, 32}, {msg, n} }; cy_tagged("BIP0340/challenge", in, 3, e, NULL);
    cy_pt_neg(c, &P, &P); cy_pt_mul(c, &A, &c->g, s); cy_pt_mul(c, &B, &P, e); cy_pt_add(c, &A, &A, &B);
    if (!cy_pt_affine(c, &A, x, y) || (y[0] & 1)) return 0;
    uint8_t r[32]; cy_mp_wr(x, r, 32); return !memcmp(r, sig, 32);
}
static int cy_schnorr_sign(const uint8_t *priv, const uint8_t *msg, size_t n, const uint8_t *aux, uint8_t *sig) {
    const CyCurve *c = cy_curve(CYC_K256); uint64_t d[CY_ECW], k[CY_ECW], e[CY_ECW], x[CY_ECW], y[CY_ECW], t[CY_ECW]; CyPt P; uint8_t px[32], b[32], a[32];
    if (!cy_ec_scalar(c, d, priv)) return 0;
    cy_pt_mul(c, &P, &c->g, d); cy_pt_affine(c, &P, x, y); cy_mp_wr(x, px, 32);
    cy_mp_sub(t, c->q.m, d, 4); cy_mp_sel(d, t, 0 - (y[0] & 1), 4);
    const CyStr ia = { aux, 32 }; cy_tagged("BIP0340/aux", &ia, 1, NULL, a); cy_mp_wr(d, b, 32); for (int i = 0; i < 32; i++) b[i] ^= a[i];
    const CyStr in[3] = { {b, 32}, {px, 32}, {msg, n} }; cy_tagged("BIP0340/nonce", in, 3, k, NULL);
    int ok = !cy_mp_zero(k, 4);
    if (ok) {
        cy_pt_mul(c, &P, &c->g, k); cy_pt_affine(c, &P, x, y); cy_mp_wr(x, sig, 32);
        cy_mp_sub(t, c->q.m, k, 4); cy_mp_sel(k, t, 0 - (y[0] & 1), 4);
        const CyStr ie[3] = { {sig, 32}, {px, 32}, {msg, n} }; cy_tagged("BIP0340/challenge", ie, 3, e, NULL);
        cy_mt_to(t, e, &c->q); cy_mt_mul(t, t, d, &c->q); cy_mt_add(t, t, k, &c->q); cy_mp_wr(t, sig + 32, 32);
        ok = cy_schnorr_verify(px, msg, n, sig);
    }
    cy_wipe(d, sizeof d); cy_wipe(k, sizeof k); cy_wipe(b, 32); cy_wipe(&P, sizeof P); cy_wipe(t, sizeof t);
    return ok;
}
