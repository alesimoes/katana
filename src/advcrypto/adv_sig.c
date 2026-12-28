/* advcrypto/adv_sig.c: assinaturas alem do basico, sobre a P-256.
 *   Schnorr, multiassinatura n-de-n com agregacao de chaves, assinatura em limiar FROST (RFC 9591, com o vetor
 *   publico), assinatura cega de Schnorr e de RSA (Chaum), e funcao aleatoria verificavel ECVRF (RFC 9381,
 *   suite P256-SHA256-TAI, com o vetor publico).
 * AVISO: codigo de estudo, nao auditado, nao de tempo constante. A assinatura cega de Schnorr e quebravel com
 * sessoes paralelas (ataque ROS); a RSA cega aqui usa hash de dominio cheio simples, nao o RSABSSA da RFC 9474. */

/* ---- Schnorr: (R, s) com s*G = R + c*Y, c = H(R, Y, msg) ---- */
typedef struct { AdvPt R; AdvN s; } AdvSchnorrSig;
static void adv_schnorr_c(const AdvCurve *C, const AdvPt *R, const AdvPt *Y, const void *msg, size_t n, AdvN *c) {
    AdvTr t; advtr_init(&t, "katana-adv/schnorr-sig"); advtr_pt(&t, C, R); advtr_pt(&t, C, Y); advtr_bytes(&t, msg, n); advtr_challenge(&t, C, c);
}
static void adv_schnorr_sign(const AdvCurve *C, const AdvN *x, const void *msg, size_t n, AdvSchnorrSig *sg) {
    AdvN k, c, t; AdvPt Y;
    advsc_rand(C, &k); advec_gmul(C, &k, &sg->R); advec_gmul(C, x, &Y);
    adv_schnorr_c(C, &sg->R, &Y, msg, n, &c);
    advsc_mul(C, &c, x, &t); advsc_add(C, &k, &t, &sg->s);
}
static int adv_schnorr_verify(const AdvCurve *C, const AdvPt *Y, const void *msg, size_t n, const AdvSchnorrSig *sg) {
    AdvN c; AdvPt l, r;
    adv_schnorr_c(C, &sg->R, Y, msg, n, &c);
    advec_gmul(C, &sg->s, &l); advec_mul(C, Y, &c, &r); advec_add(C, &r, &sg->R, &r);
    return advec_eq(C, &l, &r);
}

/* ---- multiassinatura n-de-n (agregacao de chaves no estilo MuSig) ----
 * X = soma de a_i * Y_i com a_i = H(lista, Y_i): o coeficiente impede o ataque de chave forjada (rogue key).
 * Cada um publica antes o hash do seu nonce R_i e so depois o R_i (tres rodadas). A assinatura final e uma
 * assinatura de Schnorr comum sob X. */
#define ADV_MS_MAX 8
static void adv_musig_coef(const AdvCurve *C, const AdvPt *Y, int n, int i, AdvN *a) {
    AdvTr t; advtr_init(&t, "katana-adv/musig-coef");
    for (int j = 0; j < n; j++) advtr_pt(&t, C, &Y[j]);
    advtr_pt(&t, C, &Y[i]); advtr_challenge(&t, C, a);
}
static void adv_musig_aggkey(const AdvCurve *C, const AdvPt *Y, int n, AdvPt *X) {
    AdvN a; AdvPt t; advec_inf(X);
    for (int i = 0; i < n; i++) { adv_musig_coef(C, Y, n, i, &a); advec_mul(C, &Y[i], &a, &t); advec_add(C, X, &t, X); }
}
/* roda as tres rodadas com todos os signatarios no mesmo processo; 0 se algum compromisso de nonce nao confere */
static int adv_musig_sign(const AdvCurve *C, const AdvN *x, const AdvPt *Y, int n, const void *msg, size_t mn, AdvSchnorrSig *sg) {
    AdvN k[ADV_MS_MAX], a, c, t; AdvPt Ri[ADV_MS_MAX], X; uint8_t com[ADV_MS_MAX][32], enc[64], chk[32];
    for (int i = 0; i < n; i++) {                           /* rodada 1: compromisso com o nonce */
        advsc_rand(C, &k[i]); advec_gmul(C, &k[i], &Ri[i]);
        advec_encode(C, &Ri[i], enc); adv_sha256(enc, (size_t)C->fb + 1, com[i]);
    }
    advec_inf(&sg->R);
    for (int i = 0; i < n; i++) {                           /* rodada 2: revela e confere */
        advec_encode(C, &Ri[i], enc); adv_sha256(enc, (size_t)C->fb + 1, chk);
        if (memcmp(chk, com[i], 32)) return 0;
        advec_add(C, &sg->R, &Ri[i], &sg->R);
    }
    adv_musig_aggkey(C, Y, n, &X);
    adv_schnorr_c(C, &sg->R, &X, msg, mn, &c);
    advn_zero(&sg->s);
    for (int i = 0; i < n; i++) {                           /* rodada 3: parcelas s_i = k_i + c*a_i*x_i */
        adv_musig_coef(C, Y, n, i, &a); advsc_mul(C, &a, &x[i], &t); advsc_mul(C, &t, &c, &t);
        advsc_add(C, &t, &k[i], &t); advsc_add(C, &sg->s, &t, &sg->s);
    }
    return 1;
}

/* ---- FROST(P-256, SHA-256), RFC 9591: assinatura de Schnorr em limiar, duas rodadas ---- */
#define ADV_FROST_CTX "FROST-P256-SHA256-v1"
typedef struct { uint64_t id; AdvPt D, E; } AdvFrostCommit;       /* compromissos dos nonces: hiding e binding */
static void adv_frost_hs(const char *tag, const uint8_t *m, size_t n, AdvN *out) {     /* H1, H2, H3: hash para escalar */
    char dst[48]; snprintf(dst, sizeof dst, "%s%s", ADV_FROST_CTX, tag);
    adv_hash_to_field(m, n, dst, &adv_p256.q.m, 1, out);
}
static void adv_frost_hb(const char *tag, const uint8_t *m, size_t n, uint8_t out[32]) { /* H4, H5: hash comum */
    AdvSha256 s; adv_sha256_init(&s);
    adv_sha256_update(&s, ADV_FROST_CTX, strlen(ADV_FROST_CTX)); adv_sha256_update(&s, tag, strlen(tag)); adv_sha256_update(&s, m, n);
    adv_sha256_final(&s, out);
}
/* nonce = H3(32 bytes aleatorios || parte secreta) */
static void adv_frost_nonce(const uint8_t rnd[32], const AdvN *share, AdvN *nonce) {
    uint8_t b[64]; memcpy(b, rnd, 32); advn_to_be(share, b + 32, 32);
    adv_frost_hs("nonce", b, 64, nonce);
}
/* fator de ligacao de cada participante: amarra os nonces a mensagem e ao conjunto de signatarios */
static void adv_frost_binding(const AdvPt *PK, const AdvFrostCommit *cl, int m, const uint8_t *msg, size_t mn, AdvN *rho) {
    const AdvCurve *C = &adv_p256; uint8_t enc[ADV_MS_MAX * 98], in[33 + 32 + 32 + 32]; int p = 0;
    for (int i = 0; i < m; i++) {
        AdvN id; advn_u64(&id, cl[i].id); advn_to_be(&id, enc + p, 32); p += 32;
        advec_encode(C, &cl[i].D, enc + p); p += 33; advec_encode(C, &cl[i].E, enc + p); p += 33;
    }
    advec_encode(C, PK, in); adv_frost_hb("msg", msg, mn, in + 33); adv_frost_hb("com", enc, (size_t)p, in + 65);
    for (int i = 0; i < m; i++) {
        AdvN id; advn_u64(&id, cl[i].id); advn_to_be(&id, in + 97, 32);
        adv_frost_hs("rho", in, 129, &rho[i]);
    }
}
static void adv_frost_group_commit(const AdvFrostCommit *cl, int m, const AdvN *rho, AdvPt *R) {
    const AdvCurve *C = &adv_p256; AdvPt t; advec_inf(R);
    for (int i = 0; i < m; i++) { advec_mul(C, &cl[i].E, &rho[i], &t); advec_add(C, &t, &cl[i].D, &t); advec_add(C, R, &t, R); }
}
static void adv_frost_challenge(const AdvPt *R, const AdvPt *PK, const uint8_t *msg, size_t mn, AdvN *c) {
    uint8_t b[66 + 256];
    if (mn > 256) mn = 256;
    advec_encode(&adv_p256, R, b); advec_encode(&adv_p256, PK, b + 33); memcpy(b + 66, msg, mn);
    adv_frost_hs("chal", b, 66 + mn, c);
}
/* rodada 2 do participante de indice me na lista: z = d + e*rho + lambda*share*c */
static void adv_frost_sign(const AdvN *share, const AdvN *d, const AdvN *e, const AdvPt *PK, const AdvFrostCommit *cl, int m, int me,
                           const uint8_t *msg, size_t mn, AdvN *z) {
    const AdvCurve *C = &adv_p256; AdvN rho[ADV_MS_MAX], c, lam, t; AdvPt R; uint64_t ids[ADV_MS_MAX];
    adv_frost_binding(PK, cl, m, msg, mn, rho); adv_frost_group_commit(cl, m, rho, &R); adv_frost_challenge(&R, PK, msg, mn, &c);
    for (int i = 0; i < m; i++) ids[i] = cl[i].id;
    adv_lagrange0(C, ids, m, me, &lam);
    advsc_mul(C, e, &rho[me], &t); advsc_add(C, &t, d, z);
    advsc_mul(C, &lam, share, &t); advsc_mul(C, &t, &c, &t); advsc_add(C, z, &t, z);
}
/* o coordenador soma as parcelas; a assinatura (R, z) verifica como Schnorr: z*G = R + c*PK */
static void adv_frost_aggregate(const AdvPt *PK, const AdvFrostCommit *cl, int m, const uint8_t *msg, size_t mn, const AdvN *zs, AdvPt *R, AdvN *z) {
    AdvN rho[ADV_MS_MAX];
    adv_frost_binding(PK, cl, m, msg, mn, rho); adv_frost_group_commit(cl, m, rho, R);
    advn_zero(z);
    for (int i = 0; i < m; i++) advsc_add(&adv_p256, z, &zs[i], z);
}
static int adv_frost_verify(const AdvPt *PK, const uint8_t *msg, size_t mn, const AdvPt *R, const AdvN *z) {
    const AdvCurve *C = &adv_p256; AdvN c; AdvPt l, r;
    adv_frost_challenge(R, PK, msg, mn, &c);
    advec_gmul(C, z, &l); advec_mul(C, PK, &c, &r); advec_add(C, &r, R, &r);
    return advec_eq(C, &l, &r);
}

/* ---- assinatura cega de Schnorr: o assinante nao ve a mensagem nem reconhece a assinatura depois ---- */
static void adv_blind_schnorr(const AdvCurve *C, const AdvN *x, const AdvPt *Y, const void *msg, size_t n, AdvSchnorrSig *sg) {
    AdvN k, al, be, c2, c, s, t; AdvPt R, u;
    advsc_rand(C, &k); advec_gmul(C, &k, &R);                               /* assinante: R = kG */
    advsc_rand(C, &al); advsc_rand(C, &be);                                 /* usuario: R' = R + alfa*G + beta*Y */
    advec_gmul(C, &al, &u); advec_add(C, &R, &u, &sg->R); advec_mul(C, Y, &be, &u); advec_add(C, &sg->R, &u, &sg->R);
    adv_schnorr_c(C, &sg->R, Y, msg, n, &c2); advsc_add(C, &c2, &be, &c);   /* desafio cegado c = c' + beta */
    advsc_mul(C, &c, x, &t); advsc_add(C, &k, &t, &s);                      /* assinante: s = k + c*x */
    advsc_add(C, &s, &al, &sg->s);                                          /* usuario: s' = s + alfa */
}

/* ---- RSA: geracao de chave (para a assinatura cega e para a criptoanalise) ---- */
typedef struct { AdvN n, e, d, p, q; AdvMod mn; } AdvRsa;
static void adv_rsa_keygen(AdvRsa *k, int pbits, uint64_t e) {
    AdvN one, p1, q1, phi, g;
    advn_u64(&one, 1); advn_u64(&k->e, e);
    for (;;) {
        advn_gen_prime(&k->p, pbits); advn_gen_prime(&k->q, pbits);
        if (advn_eq(&k->p, &k->q)) continue;
        advn_sub(&p1, &k->p, &one); advn_sub(&q1, &k->q, &one); advn_mul(&phi, &p1, &q1);
        advn_gcd(&g, &k->e, &phi);
        if (!advn_isu64(&g, 1)) continue;
        advn_modinv(&k->d, &k->e, &phi); advn_mul(&k->n, &k->p, &k->q); advmod_init(&k->mn, &k->n);
        return;
    }
}
/* hash de dominio cheio: mensagem -> inteiro mod n */
static void adv_rsa_fdh(const AdvRsa *k, const void *msg, size_t n, AdvN *h) {
    uint8_t b[160]; int L = (advn_bits(&k->n) + 7) / 8 + 16;
    if (L > 160) L = 160;
    adv_expand_xmd((const uint8_t *)msg, n, (const uint8_t *)"katana-adv/rsa-fdh", 18, b, (size_t)L);
    advn_bytes_mod(h, b, L, &k->n);
}
/* Chaum: usuario cega com r^e, assinante eleva a d, usuario tira o r */
static void adv_blind_rsa(const AdvRsa *k, const void *msg, size_t n, AdvN *sig, AdvN *seen_by_signer) {
    AdvN h, r, re, bm, bs, ri;
    adv_rsa_fdh(k, msg, n, &h);
    do advn_rand_below(&r, &k->n); while (!advn_modinv(&ri, &r, &k->n));
    advmod_pow(&k->mn, &r, &k->e, &re); advmod_mul(&k->mn, &h, &re, &bm);
    *seen_by_signer = bm;
    advmod_pow(&k->mn, &bm, &k->d, &bs);
    advmod_mul(&k->mn, &bs, &ri, sig);
}
static int adv_rsa_fdh_verify(const AdvRsa *k, const void *msg, size_t n, const AdvN *sig) {
    AdvN h, v; adv_rsa_fdh(k, msg, n, &h); advmod_pow(&k->mn, sig, &k->e, &v);
    return advn_eq(&h, &v);
}

/* ---- ECVRF-P256-SHA256-TAI (RFC 9381): saida pseudoaleatoria que qualquer um confere com a chave publica ---- */
#define ADV_VRF_PI 81                                  /* ponto (33) + c (16) + s (32) */
static int adv_vrf_encode_to_curve(const AdvPt *Y, const uint8_t *alpha, size_t an, AdvPt *H) {
    uint8_t pk[33], d[33]; AdvSha256 s;
    advec_encode(&adv_p256, Y, pk);
    for (int ctr = 0; ctr < 256; ctr++) {
        uint8_t pre[2] = { 0x01, 0x01 }, suf[2] = { (uint8_t)ctr, 0x00 };
        adv_sha256_init(&s); adv_sha256_update(&s, pre, 2); adv_sha256_update(&s, pk, 33); adv_sha256_update(&s, alpha, an);
        adv_sha256_update(&s, suf, 2); adv_sha256_final(&s, d + 1);
        d[0] = 2;
        if (advec_decode(&adv_p256, d, H)) return 1;
    }
    return 0;
}
static void adv_vrf_challenge(const AdvPt *P[5], AdvN *c) {
    uint8_t pre[2] = { 0x01, 0x02 }, z = 0, enc[33], d[32]; AdvSha256 s;
    adv_sha256_init(&s); adv_sha256_update(&s, pre, 2);
    for (int i = 0; i < 5; i++) { advec_encode(&adv_p256, P[i], enc); adv_sha256_update(&s, enc, 33); }
    adv_sha256_update(&s, &z, 1); adv_sha256_final(&s, d);
    advn_from_be(c, d, 16);
}
static int adv_vrf_prove(const AdvN *x, const uint8_t *alpha, size_t an, uint8_t pi[ADV_VRF_PI]) {
    const AdvCurve *C = &adv_p256; AdvPt Y, H, Gam, U, V; AdvN k, c, s, t; uint8_t hs[33], h1[32];
    advec_gmul(C, x, &Y);
    if (!adv_vrf_encode_to_curve(&Y, alpha, an, &H)) return 0;
    advec_mul(C, &H, x, &Gam);
    advec_encode(C, &H, hs); adv_sha256(hs, 33, h1); adv_rfc6979(C, x, h1, &k);
    advec_gmul(C, &k, &U); advec_mul(C, &H, &k, &V);
    const AdvPt *pts[5] = { &Y, &H, &Gam, &U, &V };
    adv_vrf_challenge(pts, &c);
    advsc_mul(C, &c, x, &t); advsc_add(C, &k, &t, &s);
    advec_encode(C, &Gam, pi); advn_to_be(&c, pi + 33, 16); advn_to_be(&s, pi + 49, 32);
    return 1;
}
static int adv_vrf_proof_to_hash(const uint8_t pi[ADV_VRF_PI], uint8_t beta[32]) {
    AdvPt Gam; uint8_t pre[2] = { 0x01, 0x03 }, z = 0, enc[33]; AdvSha256 s;
    if (!advec_decode(&adv_p256, pi, &Gam)) return 0;
    advec_encode(&adv_p256, &Gam, enc);
    adv_sha256_init(&s); adv_sha256_update(&s, pre, 2); adv_sha256_update(&s, enc, 33); adv_sha256_update(&s, &z, 1); adv_sha256_final(&s, beta);
    return 1;
}
static int adv_vrf_verify(const AdvPt *Y, const uint8_t *alpha, size_t an, const uint8_t pi[ADV_VRF_PI], uint8_t beta[32]) {
    const AdvCurve *C = &adv_p256; AdvPt H, Gam, U, V, t; AdvN c, s, c2;
    if (!advec_decode(C, pi, &Gam)) return 0;
    advn_from_be(&c, pi + 33, 16); advn_from_be(&s, pi + 49, 32);
    if (advn_cmp(&s, &C->q.m) >= 0 || !adv_vrf_encode_to_curve(Y, alpha, an, &H)) return 0;
    advec_gmul(C, &s, &U); advec_mul(C, Y, &c, &t); advec_sub(C, &U, &t, &U);
    advec_mul(C, &H, &s, &V); advec_mul(C, &Gam, &c, &t); advec_sub(C, &V, &t, &V);
    const AdvPt *pts[5] = { Y, &H, &Gam, &U, &V };
    adv_vrf_challenge(pts, &c2);
    if (!advn_eq(&c, &c2)) return 0;
    return adv_vrf_proof_to_hash(pi, beta);
}

static void adv_sig_test(void) {
    adv_curves_init();
    adv_t_group = "signatures";
    const AdvCurve *C = &adv_p256; AdvN x; AdvPt Y; AdvSchnorrSig sg;
    advsc_rand(C, &x); advec_gmul(C, &x, &Y);
    adv_schnorr_sign(C, &x, "hello", 5, &sg);
    adv_check(adv_schnorr_verify(C, &Y, "hello", 5, &sg) && !adv_schnorr_verify(C, &Y, "hellp", 5, &sg), "Schnorr signature accepts and rejects");
    /* multiassinatura 3-de-3 */
    AdvN xs[3]; AdvPt Ys[3], X;
    for (int i = 0; i < 3; i++) { advsc_rand(C, &xs[i]); advec_gmul(C, &xs[i], &Ys[i]); }
    adv_musig_aggkey(C, Ys, 3, &X);
    adv_check(adv_musig_sign(C, xs, Ys, 3, "pay 10", 6, &sg) && adv_schnorr_verify(C, &X, "pay 10", 6, &sg), "3-of-3 multisignature verifies under the aggregate key");
    adv_check(!adv_schnorr_verify(C, &X, "pay 99", 6, &sg), "multisignature rejects another message");
    /* FROST: vetor da RFC 9591 E.4 (2 de 3, participantes 1 e 3) */
    {
        AdvPt PK; AdvFrostCommit cl[2]; AdvN sh[2], d[2], e[2], z[2], zz, t; AdvPt R; uint8_t b[64], rnd[32], msg[4] = { 0x74, 0x65, 0x73, 0x74 };
        adv_unhex("023a309ad94e9fe8a7ba45dfc58f38bf091959d3c99cfbd02b4dc00585ec45ab70", b, 33); advec_decode(C, b, &PK);
        t = advn_hex("8ba9bba2e0fd8c4767154d35a0b7562244a4aaf6f36c8fb8735fa48b301bd8de"); advec_gmul(C, &t, &R);
        adv_check(advec_eq(C, &R, &PK), "FROST: group public key matches the group secret (RFC 9591 E.4)");
        sh[0] = advn_hex("0c9c1a0fe806c184add50bbdcac913dda73e482daf95dcb9f35dbb0d8a9f7731");
        sh[1] = advn_hex("0e80d6e8f6192c003b5488ce1eec8f5429587d48cf001541e713b2d53c09d928");
        d[0] = advn_hex("9f0542a5ba879a58f255c09f06da7102ef6a2dec6279700c656d58394d8facd4");
        e[0] = advn_hex("6513dfe7429aa2fc972c69bb495b27118c45bbc6e654bb9dc9be55385b55c0d7");
        d[1] = advn_hex("f73444a8972bcda9e506bbca3d2b1c083c10facdf4bb5d47fef7c2dc1d9f2a0d");
        e[1] = advn_hex("44c6a29075d6e7e4f8b97796205f9e22062e7835141470afe9417fd317c1c303");
        adv_unhex("ec4c891c85fee802a9d757a67d1252e7f4e5efb8a538991ac18fbd0e06fb6fd3", rnd, 32);
        adv_frost_nonce(rnd, &sh[0], &t);
        adv_check(advn_eq(&t, &d[0]), "FROST: nonce generation H3 (RFC 9591 E.4)");
        cl[0].id = 1; cl[1].id = 3;
        for (int i = 0; i < 2; i++) { advec_gmul(C, &d[i], &cl[i].D); advec_gmul(C, &e[i], &cl[i].E); }
        advec_encode(C, &cl[0].D, b);
        adv_check(adv_eqhex(b, 33, "0213b3e6298bf8ad46fd5e9389519a8665d63d98f4ec6a1fcca434e809d2d8070e"), "FROST: nonce commitment (RFC 9591 E.4)");
        AdvN rho[2]; adv_frost_binding(&PK, cl, 2, msg, 4, rho);
        t = advn_hex("7925f0d4693f204e6e59233e92227c7124664a99739d2c06b81cf64ddf90559e");
        adv_check(advn_eq(&rho[0], &t), "FROST: binding factor (RFC 9591 E.4)");
        for (int i = 0; i < 2; i++) adv_frost_sign(&sh[i], &d[i], &e[i], &PK, cl, 2, i, msg, 4, &z[i]);
        t = advn_hex("400308eaed7a2ddee02a265abe6a1cfe04d946ee8720768899619cfabe7a3aeb");
        adv_check(advn_eq(&z[0], &t), "FROST: signature share of P1 (RFC 9591 E.4)");
        adv_frost_aggregate(&PK, cl, 2, msg, 4, z, &R, &zz);
        advec_encode(C, &R, b); advn_to_be(&zz, b + 33, 32);
        adv_check(adv_eqhex(b, 65, "026d8d434874f87bdb7bc0dfd239b2c00639044f9dcb195e9a04426f70bfa4b70d"
                                    "9620acac6767e8e3e3036815fca4eb3a3caa69992b902bcd3352fc34f1ac192f"), "FROST: aggregate signature (RFC 9591 E.4)");
        adv_check(adv_frost_verify(&PK, msg, 4, &R, &zz), "FROST: aggregate signature verifies");
    }
    /* FROST com chave nossa: distribuidor com Shamir, 3 de 5 */
    {
        AdvN sk, coef[3], shares[5], d[3], e[3], z[3], zz; AdvPt PK, R; AdvFrostCommit cl[3]; uint64_t ids[3] = { 2, 4, 5 }; uint8_t rnd[32];
        advsc_rand(C, &sk); advec_gmul(C, &sk, &PK); adv_shamir_split(C, &sk, 5, 3, coef, shares);
        for (int i = 0; i < 3; i++) {
            adv_random(rnd, 32); adv_frost_nonce(rnd, &shares[ids[i] - 1], &d[i]);
            adv_random(rnd, 32); adv_frost_nonce(rnd, &shares[ids[i] - 1], &e[i]);
            cl[i].id = ids[i]; advec_gmul(C, &d[i], &cl[i].D); advec_gmul(C, &e[i], &cl[i].E);
        }
        for (int i = 0; i < 3; i++) adv_frost_sign(&shares[ids[i] - 1], &d[i], &e[i], &PK, cl, 3, i, (const uint8_t *)"block 7", 7, &z[i]);
        adv_frost_aggregate(&PK, cl, 3, (const uint8_t *)"block 7", 7, z, &R, &zz);
        adv_check(adv_frost_verify(&PK, (const uint8_t *)"block 7", 7, &R, &zz), "FROST: 3 of 5 signers produce a valid signature");
        adv_frost_aggregate(&PK, cl, 2, (const uint8_t *)"block 7", 7, z, &R, &zz);
        adv_check(!adv_frost_verify(&PK, (const uint8_t *)"block 7", 7, &R, &zz), "FROST: 2 shares are not enough");
    }
    /* assinaturas cegas */
    adv_blind_schnorr(C, &x, &Y, "vote A", 6, &sg);
    adv_check(adv_schnorr_verify(C, &Y, "vote A", 6, &sg), "blind Schnorr signature verifies as a normal one");
    {
        static AdvRsa k; AdvN sig, seen, h;
        adv_rsa_keygen(&k, 256, 65537);
        adv_blind_rsa(&k, "coin 42", 7, &sig, &seen); adv_rsa_fdh(&k, "coin 42", 7, &h);
        adv_check(adv_rsa_fdh_verify(&k, "coin 42", 7, &sig), "blind RSA signature (Chaum) verifies");
        adv_check(!advn_eq(&seen, &h) && !adv_rsa_fdh_verify(&k, "coin 43", 7, &sig), "blind RSA: signer saw a blinded value; other message fails");
    }
    /* ECVRF: RFC 9381 B.1 exemplo 10 */
    {
        uint8_t pi[ADV_VRF_PI], beta[32], beta2[32];
        x = advn_hex("c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721"); advec_gmul(C, &x, &Y);
        adv_check(adv_vrf_prove(&x, (const uint8_t *)"sample", 6, pi) &&
                  adv_eqhex(pi, ADV_VRF_PI, "035b5c726e8c0e2c488a107c600578ee75cb702343c153cb1eb8dec77f4b5071b4"
                                            "a53f0a46f018bc2c56e58d383f2305e0975972c26feea0eb122fe7893c15af376b33edf7de17c6ea056d4d82de6bc02f"), "ECVRF proof pi (RFC 9381 example 10)");
        adv_check(adv_vrf_verify(&Y, (const uint8_t *)"sample", 6, pi, beta) &&
                  adv_eqhex(beta, 32, "a3ad7b0ef73d8fc6655053ea22f9bede8c743f08bbed3d38821f0e16474b505e"), "ECVRF output beta (RFC 9381 example 10)");
        adv_check(!adv_vrf_verify(&Y, (const uint8_t *)"sampla", 6, pi, beta2), "ECVRF rejects the proof for another input");
        pi[60] ^= 1;
        adv_check(!adv_vrf_verify(&Y, (const uint8_t *)"sample", 6, pi, beta2), "ECVRF rejects a tampered proof");
    }
}
