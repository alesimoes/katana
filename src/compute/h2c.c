/* ---------- compute: hash para a curva (RFC 9380), codificacao aleatoria uniforme (_RO_) ----------
 * P-256, P-384, P-521: SWU simplificado direto. secp256k1 (a = 0): SWU numa curva vizinha e a isogenia de grau 3. edwards25519: Elligator 2 na
 * curva de Montgomery e a passagem para Edwards. Os desvios dependem da mensagem: nao serve para mensagem secreta (senha). */
static int cy_xmd(int alg, const uint8_t *msg, size_t n, const uint8_t *dst, size_t dn, uint8_t *out, size_t len) {
    const size_t H = (size_t)CY_HASH[alg].out; const uint8_t z[128] = {0}; uint8_t b0[64], b[64], lb[3] = { (uint8_t)(len >> 8), (uint8_t)len, 0 }, big[64], i = 0; CyHash c;
    if (dn > 255) { cy_hash_init(&c, alg); cy_hash_add(&c, "H2C-OVERSIZE-DST-", 17); cy_hash_add(&c, dst, dn); cy_hash_end(&c, big); dst = big; dn = H; }
    if ((len + H - 1) / H > 255 || !dn) return 0;
    const uint8_t dl = (uint8_t)dn;
    cy_hash_init(&c, alg); cy_hash_add(&c, z, (size_t)CY_HASH[alg].block); cy_hash_add(&c, msg, n); cy_hash_add(&c, lb, 3); cy_hash_add(&c, dst, dn); cy_hash_add(&c, &dl, 1); cy_hash_end(&c, b0);
    memset(b, 0, 64);
    for (size_t o = 0; o < len; ) {
        for (size_t k = 0; k < H; k++) b[k] ^= b0[k];
        i++; cy_hash_init(&c, alg); cy_hash_add(&c, b, H); cy_hash_add(&c, &i, 1); cy_hash_add(&c, dst, dn); cy_hash_add(&c, &dl, 1); cy_hash_end(&c, b);
        for (size_t k = 0; k < H && o < len; k++) out[o++] = b[k];
    }
    return 1;
}
static void cy_h2f(uint64_t *u, const uint8_t *b, size_t L, const uint64_t *p, int n) { uint64_t w[16]; cy_mp_rd(w, 16, b, L); cy_mp_mod(u, w, 16, p, n); }
static const char *const CY_ISO[13] = {      /* E.1: x_num k0..k3, x_den k0 k1, y_num k0..k3, y_den k0..k2 */
    "8e38e38e38e38e38e38e38e38e38e38e38e38e38e38e38e38e38e38daaaaa8c7", "07d3d4c80bc321d5b9f315cea7fd44c5d595d2fc0bf63b92dfff1044f17c6581", "534c328d23f234e6e2a413deca25caece4506144037c40314ecbd0b53d9dd262", "8e38e38e38e38e38e38e38e38e38e38e38e38e38e38e38e38e38e38daaaaa88c",
    "d35771193d94918a9ca34ccbb7b640dd86cd409542f8487d9fe6b745781eb49b", "edadc6f64383dc1df7c4b2d51b54225406d36b641f5e41bbc52a56612a8c6d14",
    "4bda12f684bda12f684bda12f684bda12f684bda12f684bda12f684b8e38e23c", "c75e0c32d5cb7c0fa9d0a54b12a0a6d5647ab046d686da6fdffc90fc201d71a3", "29a6194691f91a73715209ef6512e576722830a201be2018a765e85a9ecee931", "2f684bda12f684bda12f684bda12f684bda12f684bda12f684bda12f38e38d84",
    "fffffffffffffffffffffffffffffffffffffffffffffffffffffffefffff93b", "7a06534bb8bdb49fd5e9e6632722c2989467c1bfc8e8d978dfb425d2685c2573", "6484aa716545ca2cf3a70c3fa8fe337e0a3d21162f0d6299a7bf8192bfd2a76f" };
static int cy_mt_sqrt34(uint64_t *r, const uint64_t *a, const CyMont *M) {      /* p = 3 mod 4; 0 = nao e quadrado */
    uint64_t e[CY_MPMAX], one[CY_MPMAX] = {1}, x[CY_MPMAX], t[CY_MPMAX]; const int n = M->n; cy_mp_add(e, M->m, one, n);
    for (int k = 0; k < 2; k++) for (int i = 0; i < n; i++) e[i] = e[i] >> 1 | (i + 1 < n ? e[i + 1] << 63 : 0);
    cy_mt_pow(x, a, e, n, M); cy_mt_mul(t, x, x, M); if (memcmp(t, a, (size_t)n * 8)) return 0;
    memcpy(r, x, (size_t)n * 8); return 1;
}
static void cy_sswu(const CyCurve *c, const uint64_t *u0, CyPt *P) {
    const CyMont *M = &c->p; const int n = c->n; uint64_t A[CY_ECW], B[CY_ECW], Z[CY_ECW] = {0}, u[CY_ECW], t[CY_ECW], v[CY_ECW], x[CY_ECW], y[CY_ECW], g[CY_ECW]; const uint64_t zero[CY_ECW] = {0};
    static const uint8_t zz[CYC_N] = {10, 12, 4, 11}; Z[0] = zz[c->id]; cy_mt_to(Z, Z, M); cy_mt_sub(Z, zero, Z, M);
    if (c->id == CYC_K256) { cy_hexw(t, n, "3f8731abdd661adca08a5558f0f5d272e953d363cb6f0e5d405447c01a444533"); cy_mt_to(A, t, M); memset(t, 0, sizeof t); t[0] = 1771; cy_mt_to(B, t, M); } else { memcpy(A, c->a, sizeof A); memcpy(B, c->b, sizeof B); }
    cy_mt_to(u, u0, M); cy_mt_mul(t, u, u, M); cy_mt_mul(t, Z, t, M); cy_mt_mul(v, t, t, M); cy_mt_add(v, v, t, M);      /* t = Z u^2, v = t^2 + t */
    if (cy_mp_zero(v, n)) { cy_mt_mul(x, Z, A, M); cy_mt_inv(x, x, M); cy_mt_mul(x, x, B, M); }
    else { cy_mt_inv(v, v, M); cy_mt_add(v, v, M->one, M); cy_mt_inv(x, A, M); cy_mt_mul(x, x, B, M); cy_mt_mul(x, x, v, M); cy_mt_sub(x, zero, x, M); }
    for (int k = 0; k < 2; k++) {      /* x1 ou x2 = Z u^2 x1: um dos dois tem raiz */
        cy_mt_mul(g, x, x, M); cy_mt_add(g, g, A, M); cy_mt_mul(g, g, x, M); cy_mt_add(g, g, B, M); if (cy_mt_sqrt34(y, g, M)) break;
        cy_mt_mul(x, x, t, M);
    }
    cy_mt_from(v, y, M); if ((v[0] ^ u0[0]) & 1) cy_mt_sub(y, zero, y, M);
    if (c->id == CYC_K256) {      /* isogenia: x = xn/xd, y = y yn/yd */
        uint64_t k[13][CY_ECW], f[4][CY_ECW]; static const int8_t ix[4][4] = {{3,2,1,0}, {-1,5,4,-1}, {9,8,7,6}, {-1,12,11,10}};
        for (int i = 0; i < 13; i++) { cy_hexw(v, n, CY_ISO[i]); cy_mt_to(k[i], v, M); }
        for (int j = 0; j < 4; j++) { memcpy(f[j], ix[j][0] < 0 ? M->one : k[ix[j][0]], sizeof f[j]); for (int i = 1; i < 4; i++) if (ix[j][i] >= 0) { cy_mt_mul(f[j], f[j], x, M); cy_mt_add(f[j], f[j], k[ix[j][i]], M); } }
        cy_mt_mul(P->x, f[0], f[3], M); cy_mt_mul(P->y, y, f[2], M); cy_mt_mul(P->y, P->y, f[1], M); cy_mt_mul(P->z, f[1], f[3], M);
    } else { memset(P, 0, sizeof *P); memcpy(P->x, x, (size_t)n * 8); memcpy(P->y, y, (size_t)n * 8); memcpy(P->z, M->one, (size_t)n * 8); }
}
static int cy_h2c(const CyCurve *c, const uint8_t *msg, size_t n, const uint8_t *dst, size_t dn, CyPt *R) {
    const size_t L = (size_t)(c->d->bits + (c->d->bits > 512 ? 256 : c->d->bits / 2) + 7) / 8; uint8_t b[196]; uint64_t u[CY_ECW]; CyPt Q;
    if (!cy_xmd(c->d->hash, msg, n, dst, dn, b, 2 * L)) return 0;
    cy_h2f(u, b, L, c->p.m, c->n); cy_sswu(c, u, R); cy_h2f(u, b + L, L, c->p.m, c->n); cy_sswu(c, u, &Q); cy_pt_add(c, R, R, &Q); return 1;
}
static const uint64_t CY_P25519[4] = { 0xFFFFFFFFFFFFFFEDull, ~0ull, ~0ull, 0x7FFFFFFFFFFFFFFFull };
static void cy_ell2(const uint64_t *u0, CyEd *P) {
    uint8_t b[32]; CyFe u, t, x, y, g, d, z = {0}, one = {1}, J = {486662}; cy_ed_wr(u0, b); cy_fe_rd(u, b);
    cy_fe_mul(t, u, u); cy_fe_add(t, t, t); cy_fe_add(t, t, one); cy_fe_inv(t, t); cy_fe_mul(x, t, J); cy_fe_sub(x, z, x);      /* 1 + 2u^2 nunca e zero: -1/2 nao e quadrado */
    int e2 = 0;
    for (;; e2++) {
        cy_fe_add(g, x, J); cy_fe_mul(g, g, x); cy_fe_add(g, g, one); cy_fe_mul(g, g, x); if (cy_fe_sqrt(y, g, one) || e2) break;
        cy_fe_add(x, x, J); cy_fe_sub(x, z, x);
    }
    cy_fe_wr(y, b); if ((b[0] & 1) == e2) cy_fe_sub(y, z, y);
    cy_fe_add(d, x, one); cy_fe_mul(t, d, y); cy_fe_wr(t, b); int zr = 1; for (int i = 0; i < 32; i++) if (b[i]) zr = 0;
    if (zr) { cy_ed_id(P); return; }
    CyFe c1, m = {486664}, a, i; cy_fe_sub(m, z, m); cy_fe_sqrt(c1, m, one); cy_fe_wr(c1, b); if (b[0] & 1) cy_fe_sub(c1, z, c1);
    cy_fe_inv(i, y); cy_fe_mul(a, x, i); cy_fe_mul(P->x, a, c1); cy_fe_inv(i, d); cy_fe_sub(a, x, one); cy_fe_mul(P->y, a, i);
    memcpy(P->z, one, 40); cy_fe_mul(P->t, P->x, P->y);
}
static int cy_h2c_ed(const uint8_t *msg, size_t n, const uint8_t *dst, size_t dn, CyEd *R) {
    uint8_t b[96]; uint64_t u[4]; CyEd Q; if (!cy_xmd(CYH_SHA512, msg, n, dst, dn, b, 96)) return 0;
    cy_h2f(u, b, 48, CY_P25519, 4); cy_ell2(u, R); cy_h2f(u, b + 48, 48, CY_P25519, 4); cy_ell2(u, &Q); cy_ed_add(R, R, &Q);
    for (int i = 0; i < 3; i++) cy_ed_add(R, R, R);      /* tira a parte de ordem 8 */
    return 1;
}
