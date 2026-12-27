/* compute/adv_ec.c: curvas elipticas de Weierstrass curta sobre corpo primo (y^2 = x^3 + ax + b), genericas.
 * Duas instancias: P-256 (grupo de todos os protocolos de logaritmo discreto daqui) e o G1 da BLS12-381.
 * Inclui: escalares, transcricao de Fiat-Shamir, hash para o corpo e para a curva (RFC 9380, SSWU na P-256),
 * e ECDSA com nonce deterministico (RFC 6979), que o VRF e a criptoanalise usam.
 * AVISO: codigo de estudo, nao auditado e nao de tempo constante. */

typedef struct { AdvN X, Y, Z; } AdvPt;          /* Jacobiano, coordenadas no dominio de Montgomery; Z = 0 e o infinito */
typedef struct {
    AdvMod p, q;                                  /* corpo e ordem do grupo */
    AdvN a, b;                                    /* coeficientes (Montgomery) */
    AdvPt g;
    int fb, sb;                                   /* bytes de um elemento do corpo e de um escalar */
} AdvCurve;

static AdvCurve adv_p256, adv_bls1;
static int adv_curves_ready;

static void advec_inf(AdvPt *P) { memset(P, 0, sizeof *P); }
static int advec_isinf(const AdvPt *P) { return advn_iszero(&P->Z); }
static void advec_set_affine(const AdvCurve *C, AdvPt *P, const AdvN *x, const AdvN *y) {
    advmod_to(&C->p, x, &P->X); advmod_to(&C->p, y, &P->Y); P->Z = C->p.one;
}
static int advec_get_affine(const AdvCurve *C, const AdvPt *P, AdvN *x, AdvN *y) {
    AdvN zi, z2, t;
    if (advec_isinf(P)) { advn_zero(x); if (y) advn_zero(y); return 0; }
    advmod_minv(&C->p, &P->Z, &zi); adv_mm(&C->p, &zi, &zi, &z2);
    adv_mm(&C->p, &P->X, &z2, &t); advmod_from(&C->p, &t, x);
    if (y) { adv_mm(&C->p, &z2, &zi, &z2); adv_mm(&C->p, &P->Y, &z2, &t); advmod_from(&C->p, &t, y); }
    return 1;
}
/* x^3 + ax + b (Montgomery) */
static void advec_rhs(const AdvCurve *C, const AdvN *x, AdvN *r) {
    AdvN t, u;
    adv_mm(&C->p, x, x, &t); adv_mm(&C->p, &t, x, &t);
    adv_mm(&C->p, &C->a, x, &u); advmod_add(&C->p, &t, &u, &t); advmod_add(&C->p, &t, &C->b, r);
}
static int advec_on_curve(const AdvCurve *C, const AdvPt *P) {
    AdvN x, y, xm, ym, l, r;
    if (!advec_get_affine(C, P, &x, &y)) return 1;
    advmod_to(&C->p, &x, &xm); advmod_to(&C->p, &y, &ym);
    adv_mm(&C->p, &ym, &ym, &l); advec_rhs(C, &xm, &r);
    return advn_eq(&l, &r);
}
static void advec_dbl(const AdvCurve *C, const AdvPt *P, AdvPt *R) {
    const AdvMod *F = &C->p; AdvN xx, yy, yyyy, zz, s, m, t, x3, y3, z3;
    if (advec_isinf(P) || advn_iszero(&P->Y)) { advec_inf(R); return; }
    adv_mm(F, &P->X, &P->X, &xx); adv_mm(F, &P->Y, &P->Y, &yy); adv_mm(F, &yy, &yy, &yyyy); adv_mm(F, &P->Z, &P->Z, &zz);
    adv_mm(F, &P->X, &yy, &s); advmod_add(F, &s, &s, &s); advmod_add(F, &s, &s, &s);
    advmod_add(F, &xx, &xx, &m); advmod_add(F, &m, &xx, &m);
    adv_mm(F, &zz, &zz, &t); adv_mm(F, &t, &C->a, &t); advmod_add(F, &m, &t, &m);
    adv_mm(F, &m, &m, &x3); advmod_sub(F, &x3, &s, &x3); advmod_sub(F, &x3, &s, &x3);
    advmod_sub(F, &s, &x3, &t); adv_mm(F, &m, &t, &y3);
    advmod_add(F, &yyyy, &yyyy, &t); advmod_add(F, &t, &t, &t); advmod_add(F, &t, &t, &t); advmod_sub(F, &y3, &t, &y3);
    adv_mm(F, &P->Y, &P->Z, &z3); advmod_add(F, &z3, &z3, &z3);
    R->X = x3; R->Y = y3; R->Z = z3;
}
static void advec_add(const AdvCurve *C, const AdvPt *P, const AdvPt *Q, AdvPt *R) {
    const AdvMod *F = &C->p; AdvN z1z1, z2z2, u1, u2, s1, s2, h, r, hh, hhh, v, t, x3, y3, z3;
    if (advec_isinf(P)) { *R = *Q; return; }
    if (advec_isinf(Q)) { *R = *P; return; }
    adv_mm(F, &P->Z, &P->Z, &z1z1); adv_mm(F, &Q->Z, &Q->Z, &z2z2);
    adv_mm(F, &P->X, &z2z2, &u1); adv_mm(F, &Q->X, &z1z1, &u2);
    adv_mm(F, &P->Y, &Q->Z, &s1); adv_mm(F, &s1, &z2z2, &s1);
    adv_mm(F, &Q->Y, &P->Z, &s2); adv_mm(F, &s2, &z1z1, &s2);
    advmod_sub(F, &u2, &u1, &h); advmod_sub(F, &s2, &s1, &r);
    if (advn_iszero(&h)) { if (advn_iszero(&r)) advec_dbl(C, P, R); else advec_inf(R); return; }
    adv_mm(F, &h, &h, &hh); adv_mm(F, &h, &hh, &hhh); adv_mm(F, &u1, &hh, &v);
    adv_mm(F, &r, &r, &x3); advmod_sub(F, &x3, &hhh, &x3); advmod_sub(F, &x3, &v, &x3); advmod_sub(F, &x3, &v, &x3);
    advmod_sub(F, &v, &x3, &t); adv_mm(F, &r, &t, &y3); adv_mm(F, &s1, &hhh, &t); advmod_sub(F, &y3, &t, &y3);
    adv_mm(F, &P->Z, &Q->Z, &z3); adv_mm(F, &z3, &h, &z3);
    R->X = x3; R->Y = y3; R->Z = z3;
}
static void advec_neg(const AdvCurve *C, const AdvPt *P, AdvPt *R) { *R = *P; advmod_neg(&C->p, &P->Y, &R->Y); }
static void advec_sub(const AdvCurve *C, const AdvPt *P, const AdvPt *Q, AdvPt *R) { AdvPt n; advec_neg(C, Q, &n); advec_add(C, P, &n, R); }
/* R = k*P (duplica e soma; k qualquer inteiro nao negativo) */
static void advec_mul(const AdvCurve *C, const AdvPt *P, const AdvN *k, AdvPt *R) {
    AdvPt acc, base = *P; advec_inf(&acc);
    for (int i = advn_bits(k) - 1; i >= 0; i--) {
        advec_dbl(C, &acc, &acc);
        if (advn_bit(k, i)) advec_add(C, &acc, &base, &acc);
    }
    *R = acc;
}
static void advec_gmul(const AdvCurve *C, const AdvN *k, AdvPt *R) { advec_mul(C, &C->g, k, R); }
static int advec_eq(const AdvCurve *C, const AdvPt *P, const AdvPt *Q) {
    AdvPt d; advec_sub(C, P, Q, &d);
    return advec_isinf(&d);
}
/* SEC1 comprimido: 02/03 || x. O infinito vira fb+1 zeros. */
static void advec_encode(const AdvCurve *C, const AdvPt *P, uint8_t *out) {
    AdvN x, y;
    if (!advec_get_affine(C, P, &x, &y)) { memset(out, 0, (size_t)C->fb + 1); return; }
    out[0] = (uint8_t)(2 + (y.v[0] & 1)); advn_to_be(&x, out + 1, C->fb);
}
/* le o ponto comprimido; 0 se nao esta na curva (so vale para p = 3 mod 4) */
static int advec_decode(const AdvCurve *C, const uint8_t *in, AdvPt *P) {
    AdvN x, xm, r, y, yn;
    if (in[0] != 2 && in[0] != 3) return 0;
    advn_from_be(&x, in + 1, C->fb);
    if (advn_cmp(&x, &C->p.m) >= 0) return 0;
    advmod_to(&C->p, &x, &xm); advec_rhs(C, &xm, &r);
    if (!advmod_msqrt(&C->p, &r, &y)) return 0;
    advmod_from(&C->p, &y, &yn);
    if ((int)(yn.v[0] & 1) != (in[0] & 1)) advmod_neg(&C->p, &y, &y);
    P->X = xm; P->Y = y; P->Z = C->p.one;
    return 1;
}

/* ---- escalares (mod q, dominio normal) ---- */
static void advsc_add(const AdvCurve *C, const AdvN *a, const AdvN *b, AdvN *r) { AdvN t; advn_zero(&t); advmod_add(&C->q, a, b, &t); *r = t; }
static void advsc_sub(const AdvCurve *C, const AdvN *a, const AdvN *b, AdvN *r) { AdvN t; advn_zero(&t); advmod_sub(&C->q, a, b, &t); *r = t; }
static void advsc_mul(const AdvCurve *C, const AdvN *a, const AdvN *b, AdvN *r) { advmod_mul(&C->q, a, b, r); }
static void advsc_inv(const AdvCurve *C, const AdvN *a, AdvN *r) { advmod_inv(&C->q, a, r); }
static void advsc_neg(const AdvCurve *C, const AdvN *a, AdvN *r) { AdvN z; advn_zero(&z); advsc_sub(C, &z, a, r); }
static void advsc_rand(const AdvCurve *C, AdvN *r) { do advn_rand_below(r, &C->q.m); while (advn_iszero(r)); }
static void advsc_u64(AdvN *r, uint64_t x) { advn_u64(r, x); }

/* ---- transcricao de Fiat-Shamir: tudo o que o provador mostrou entra no hash antes do desafio ---- */
typedef struct { AdvSha256 h; } AdvTr;
static void advtr_bytes(AdvTr *t, const void *d, size_t n) {
    uint8_t len[4] = { (uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n };
    adv_sha256_update(&t->h, len, 4); adv_sha256_update(&t->h, d, n);
}
static void advtr_init(AdvTr *t, const char *label) { adv_sha256_init(&t->h); advtr_bytes(t, label, strlen(label)); }
static void advtr_pt(AdvTr *t, const AdvCurve *C, const AdvPt *P) { uint8_t b[64]; advec_encode(C, P, b); advtr_bytes(t, b, (size_t)C->fb + 1); }
static void advtr_sc(AdvTr *t, const AdvCurve *C, const AdvN *s) { uint8_t b[64]; advn_to_be(s, b, C->sb); advtr_bytes(t, b, (size_t)C->sb); }
/* desafio: 64 bytes de hash reduzidos mod q; o desafio tambem entra na transcricao (protocolos de varias rodadas) */
static void advtr_challenge(AdvTr *t, const AdvCurve *C, AdvN *c) {
    uint8_t d[64]; AdvSha256 a = t->h, b = t->h;
    adv_sha256_update(&a, "\x00", 1); adv_sha256_final(&a, d);
    adv_sha256_update(&b, "\x01", 1); adv_sha256_final(&b, d + 32);
    advn_bytes_mod(c, d, 64, &C->q.m);
    advtr_bytes(t, d, 64);
}

/* ---- RFC 9380: expand_message_xmd (SHA-256), hash_to_field e SSWU ---- */
static void adv_expand_xmd(const uint8_t *msg, size_t mn, const uint8_t *dst, size_t dn, uint8_t *out, size_t on) {
    uint8_t zpad[64] = { 0 }, b0[32], bi[32], lib[3] = { (uint8_t)(on >> 8), (uint8_t)on, 0 }, dl = (uint8_t)dn, ctr = 1;
    AdvSha256 s;
    adv_sha256_init(&s); adv_sha256_update(&s, zpad, 64); adv_sha256_update(&s, msg, mn); adv_sha256_update(&s, lib, 3);
    adv_sha256_update(&s, dst, dn); adv_sha256_update(&s, &dl, 1); adv_sha256_final(&s, b0);
    adv_sha256_init(&s); adv_sha256_update(&s, b0, 32); adv_sha256_update(&s, &ctr, 1);
    adv_sha256_update(&s, dst, dn); adv_sha256_update(&s, &dl, 1); adv_sha256_final(&s, bi);
    for (size_t done = 0;;) {
        size_t k = on - done < 32 ? on - done : 32;
        memcpy(out + done, bi, k); done += k;
        if (done >= on) break;
        for (int i = 0; i < 32; i++) bi[i] ^= b0[i];
        ctr++;
        adv_sha256_init(&s); adv_sha256_update(&s, bi, 32); adv_sha256_update(&s, &ctr, 1);
        adv_sha256_update(&s, dst, dn); adv_sha256_update(&s, &dl, 1); adv_sha256_final(&s, bi);
    }
}
/* count elementos mod m, cada um de L bytes uniformes (L = bytes de m + 16) */
static void adv_hash_to_field(const uint8_t *msg, size_t mn, const char *dst, const AdvN *m, int count, AdvN *out) {
    uint8_t buf[4 * 80]; int L = (advn_bits(m) + 7) / 8 + 16;
    adv_expand_xmd(msg, mn, (const uint8_t *)dst, strlen(dst), buf, (size_t)(L * count));
    for (int i = 0; i < count; i++) advn_bytes_mod(&out[i], buf + L * i, L, m);
}
/* SSWU simplificado (RFC 9380 6.6.2) para curvas com a*b != 0; z e o nao-residuo da suite, u no dominio normal */
static void adv_sswu(const AdvCurve *C, const AdvN *u, int64_t zsmall, AdvPt *P) {
    const AdvMod *F = &C->p; AdvN z, um, tv1, tv2, x1, gx1, x2, gx2, c1, c2, t, y, yn, x;
    advn_u64(&t, (uint64_t)(zsmall < 0 ? -zsmall : zsmall)); advmod_to(F, &t, &z);
    if (zsmall < 0) advmod_neg(F, &z, &z);
    advmod_to(F, u, &um);
    advmod_minv(F, &C->a, &t); adv_mm(F, &t, &C->b, &c1); advmod_neg(F, &c1, &c1);        /* c1 = -b/a */
    advmod_minv(F, &z, &c2); advmod_neg(F, &c2, &c2);                                     /* c2 = -1/z */
    adv_mm(F, &um, &um, &tv1); adv_mm(F, &tv1, &z, &tv1);
    adv_mm(F, &tv1, &tv1, &tv2);
    advmod_add(F, &tv1, &tv2, &x1); advmod_minv(F, &x1, &x1);
    if (advn_iszero(&x1)) x1 = c2; else advmod_add(F, &x1, &F->one, &x1);
    adv_mm(F, &x1, &c1, &x1);
    advec_rhs(C, &x1, &gx1);
    adv_mm(F, &tv1, &x1, &x2); adv_mm(F, &tv1, &tv2, &tv2); adv_mm(F, &gx1, &tv2, &gx2);
    if (advmod_msqrt(F, &gx1, &y)) x = x1; else { advmod_msqrt(F, &gx2, &y); x = x2; }
    advmod_from(F, &y, &yn);
    if ((u->v[0] & 1) != (yn.v[0] & 1)) advmod_neg(F, &y, &y);
    P->X = x; P->Y = y; P->Z = F->one;
}
/* hash_to_curve da suite P256_XMD:SHA-256_SSWU_RO_ */
static void adv_p256_hash_to_curve(const uint8_t *msg, size_t mn, const char *dst, AdvPt *P) {
    AdvN u[2]; AdvPt q0, q1;
    adv_hash_to_field(msg, mn, dst, &adv_p256.p.m, 2, u);
    adv_sswu(&adv_p256, &u[0], -10, &q0); adv_sswu(&adv_p256, &u[1], -10, &q1);
    advec_add(&adv_p256, &q0, &q1, P);
}

/* ---- as curvas ---- */
static void advec_setup(AdvCurve *C, const char *p, const char *q, const char *a, const char *b, const char *gx, const char *gy, int fb, int sb) {
    AdvN P = advn_hex(p), Q = advn_hex(q), t, x = advn_hex(gx), y = advn_hex(gy);
    advmod_init(&C->p, &P); advmod_init(&C->q, &Q);
    t = advn_hex(a); advmod_to(&C->p, &t, &C->a);
    t = advn_hex(b); advmod_to(&C->p, &t, &C->b);
    advec_set_affine(C, &C->g, &x, &y);
    C->fb = fb; C->sb = sb;
}
static void adv_curves_init(void) {
    if (adv_curves_ready) return;
    advec_setup(&adv_p256,
        "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff",
        "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551",
        "ffffffff00000001000000000000000000000000fffffffffffffffffffffffc",
        "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b",
        "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
        "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5", 32, 32);
    advec_setup(&adv_bls1,
        "1a0111ea397fe69a4b1ba7b6434bacd764774b84f38512bf6730d2a0f6b0f6241eabfffeb153ffffb9feffffffffaaab",
        "73eda753299d7d483339d80809a1d80553bda402fffe5bfeffffffff00000001",
        "0", "4",
        "17f1d3a73197d7942695638c4fa9ac0fc3688c4f9774b905a14e3a3f171bac586c55e83ff97a1aeffb3af00adb22c6bb",
        "08b3f481e3aaa0f1a09e30ed741d8ae4fcf5e095d5d00af600db18cb2c04b3edd03cc744a2888ae40caa232946c5e7e1", 48, 32);
    adv_curves_ready = 1;
}

/* ---- ECDSA (P-256, SHA-256) com nonce da RFC 6979 ---- */
/* nonce deterministico: HMAC_DRBG com a chave privada e o hash da mensagem (RFC 6979 3.2) */
static void adv_rfc6979(const AdvCurve *C, const AdvN *x, const uint8_t h1[32], AdvN *k) {
    uint8_t V[32], K[32], xb[32], hb[32], buf[32 + 1 + 32 + 32]; AdvN h;
    advn_to_be(x, xb, 32);
    advn_bytes_mod(&h, h1, 32, &C->q.m); advn_to_be(&h, hb, 32);
    memset(V, 1, 32); memset(K, 0, 32);
    for (int step = 0; step < 2; step++) {
        memcpy(buf, V, 32); buf[32] = (uint8_t)step; memcpy(buf + 33, xb, 32); memcpy(buf + 65, hb, 32);
        adv_hmac(K, 32, buf, 97, K); adv_hmac(K, 32, V, 32, V);
    }
    for (;;) {
        adv_hmac(K, 32, V, 32, V);
        advn_from_be(k, V, 32);
        if (!advn_iszero(k) && advn_cmp(k, &C->q.m) < 0) return;
        memcpy(buf, V, 32); buf[32] = 0;
        adv_hmac(K, 32, buf, 33, K); adv_hmac(K, 32, V, 32, V);
    }
}
/* assina o hash h1 com o nonce k dado (k explicito para a criptoanalise poder repetir o nonce) */
static void adv_ecdsa_sign_k(const AdvCurve *C, const AdvN *x, const uint8_t h1[32], const AdvN *k, AdvN *r, AdvN *s) {
    AdvPt R; AdvN rx, e, ki, t;
    advec_gmul(C, k, &R); advec_get_affine(C, &R, &rx, NULL);
    advn_mod(r, &rx, &C->q.m);
    advn_bytes_mod(&e, h1, 32, &C->q.m);
    advsc_mul(C, r, x, &t); advsc_add(C, &t, &e, &t);
    advsc_inv(C, k, &ki); advsc_mul(C, &ki, &t, s);
}
static void adv_ecdsa_sign(const AdvCurve *C, const AdvN *x, const void *msg, size_t n, AdvN *r, AdvN *s) {
    uint8_t h1[32]; AdvN k;
    adv_sha256(msg, n, h1); adv_rfc6979(C, x, h1, &k);
    adv_ecdsa_sign_k(C, x, h1, &k, r, s);
}
static int adv_ecdsa_verify(const AdvCurve *C, const AdvPt *Y, const void *msg, size_t n, const AdvN *r, const AdvN *s) {
    uint8_t h1[32]; AdvN e, w, u1, u2, rx; AdvPt A, B;
    if (advn_iszero(r) || advn_iszero(s) || advn_cmp(r, &C->q.m) >= 0 || advn_cmp(s, &C->q.m) >= 0) return 0;
    adv_sha256(msg, n, h1); advn_bytes_mod(&e, h1, 32, &C->q.m);
    advsc_inv(C, s, &w); advsc_mul(C, &e, &w, &u1); advsc_mul(C, r, &w, &u2);
    advec_gmul(C, &u1, &A); advec_mul(C, Y, &u2, &B); advec_add(C, &A, &B, &A);
    if (!advec_get_affine(C, &A, &rx, NULL)) return 0;
    advn_mod(&rx, &rx, &C->q.m);
    return advn_eq(&rx, r);
}

static void adv_ec_test(void) {
    adv_curves_init();
    adv_t_group = "curves";
    const AdvCurve *C = &adv_p256; AdvPt P, Q, R; AdvN k, a, b, t;
    adv_check(advec_on_curve(C, &C->g), "P-256 generator is on the curve");
    advec_gmul(C, &C->q.m, &P);
    adv_check(advec_isinf(&P), "P-256: n*G is the point at infinity");
    adv_check(advec_on_curve(&adv_bls1, &adv_bls1.g), "BLS12-381 G1 generator is on the curve");
    advec_gmul(&adv_bls1, &adv_bls1.q.m, &P);
    adv_check(advec_isinf(&P), "BLS12-381 G1: r*G is the point at infinity");
    advsc_rand(C, &a); advsc_rand(C, &b); advsc_add(C, &a, &b, &t);
    advec_gmul(C, &a, &P); advec_gmul(C, &b, &Q); advec_add(C, &P, &Q, &R); advec_gmul(C, &t, &Q);
    adv_check(advec_eq(C, &R, &Q), "aG + bG = (a+b)G");
    uint8_t enc[49];
    advec_encode(C, &R, enc);
    adv_check(advec_decode(C, enc, &P) && advec_eq(C, &P, &R), "compressed point round trip");
    /* RFC 6979 A.2.5: P-256, SHA-256, mensagem "sample" */
    AdvN x = advn_hex("c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721"), r, s; uint8_t h1[32];
    adv_sha256("sample", 6, h1); adv_rfc6979(C, &x, h1, &k);
    t = advn_hex("a6e3c57dd01abe90086538398355dd4c3b17aa873382b0f24d6129493d8aad60");
    adv_check(advn_eq(&k, &t), "RFC 6979 nonce k (A.2.5)");
    adv_ecdsa_sign(C, &x, "sample", 6, &r, &s);
    a = advn_hex("efd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716");
    b = advn_hex("f7cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8");
    adv_check(advn_eq(&r, &a) && advn_eq(&s, &b), "ECDSA P-256 signature (RFC 6979 A.2.5)");
    advec_gmul(C, &x, &P);
    adv_check(adv_ecdsa_verify(C, &P, "sample", 6, &r, &s) && !adv_ecdsa_verify(C, &P, "sampl3", 6, &r, &s), "ECDSA verify accepts and rejects");
    /* RFC 9380 J.1.1: P256_XMD:SHA-256_SSWU_RO_, msg vazia */
    adv_p256_hash_to_curve((const uint8_t *)"", 0, "QUUX-V01-CS02-with-P256_XMD:SHA-256_SSWU_RO_", &P);
    advec_get_affine(C, &P, &a, &b);
    t = advn_hex("2c15230b26dbc6fc9a37051158c95b79656e17a1a920b11394ca91c44247d3e4");
    adv_check(advn_eq(&a, &t) && advec_on_curve(C, &P), "hash_to_curve P-256 (RFC 9380 J.1.1)");
}
