/* ---------- compute: RSA (RFC 8017): geracao de chaves, CRT, OAEP, PSS e PKCS#1 v1.5 (so assinatura) ----------
 * Modulos de 1024 (so para verificar e ler) a 4096 bits. A conta privada usa o teorema chines do resto e confere o resultado com a chave
 * publica antes de entregar (um erro de conta numa das metades revelaria os primos). Sem cegamento: ver docs/compute/crypto-classic.md. */
typedef struct { int n, pn, bits; uint64_t N[64], D[64], P[64], Q[64], DP[64], DQ[64], QI[64]; uint64_t e; int priv; } CyRsa;      /* n: palavras de N; pn: palavras de cada primo */
static int cy_rsa_len(const CyRsa *k) { return (k->bits + 7) / 8; }
static void cy_rsa_pub(const CyRsa *k, const uint64_t *in, uint64_t *out) {      /* in^e mod N */
    CyMont M; uint64_t t[64], e[1] = { k->e }; cy_mt_init(&M, k->N, k->n); cy_mt_to(t, in, &M); cy_mt_pow(t, t, e, 1, &M); cy_mt_from(out, t, &M);
}
static int cy_rsa_prv(const CyRsa *k, const uint64_t *src, uint64_t *out) {      /* out pode ser o proprio src */
    uint64_t in[64]; memcpy(in, src, (size_t)k->n * 8);
    CyMont *M = malloc(2 * sizeof *M); if (!M) die("sem memoria");
    const int h = k->pn; uint64_t a[64], b[64], t[128], q[64] = {0}, c[64];
    cy_mt_init(&M[0], k->P, h); cy_mt_init(&M[1], k->Q, h);
    cy_mp_mod(a, in, k->n, k->P, h); cy_mt_to(a, a, &M[0]); cy_mt_pow(a, a, k->DP, h, &M[0]);      /* m1 (Montgomery) */
    cy_mp_mod(b, in, k->n, k->Q, h); cy_mt_to(b, b, &M[1]); cy_mt_pow(b, b, k->DQ, h, &M[1]); cy_mt_from(b, b, &M[1]);      /* m2 */
    cy_mp_mod(q, b, h, k->P, h); cy_mt_to(q, q, &M[0]); cy_mt_sub(a, a, q, &M[0]); cy_mt_mul(a, a, k->QI, &M[0]);      /* h = (m1 - m2) qinv mod p */
    cy_mp_mul(t, a, h, k->Q, h);
    uint64_t w[128] = {0}; memcpy(w, b, (size_t)h * 8); cy_mp_add(t, t, w, 2 * h);
    memset(out, 0, (size_t)k->n * 8); memcpy(out, t, (size_t)(k->n < 2 * h ? k->n : 2 * h) * 8);
    cy_rsa_pub(k, out, c); const int ok = !memcmp(c, in, (size_t)k->n * 8);
    if (!ok) cy_wipe(out, (size_t)k->n * 8);
    cy_wipe(M, 2 * sizeof *M); free(M); cy_wipe(a, sizeof a); cy_wipe(b, sizeof b); cy_wipe(t, sizeof t); cy_wipe(q, sizeof q); cy_wipe(w, sizeof w); cy_wipe(in, sizeof in);
    return ok;
}
static uint32_t cy_mp_mod32(const uint64_t *a, int n, uint32_t m) { uint64_t r = 0; for (int i = n - 1; i >= 0; i--) { r = (r << 32 | a[i] >> 32) % m; r = (r << 32 | (a[i] & 0xFFFFFFFF)) % m; } return (uint32_t)r; }
static int cy_prime(const uint64_t *p, int n, int rounds) {      /* crivo e Miller-Rabin com bases do sistema; -1 = sem aleatoriedade */
    if (!(p[0] & 1)) return 0;
    for (int i = 0; i < CY_NPRIMES; i++) if (!cy_mp_mod32(p, n, CY_PRIMES[i])) return cy_mp_bits(p, n) <= 13 && p[0] == CY_PRIMES[i];
    CyMont M; uint64_t m1[64], d[64], a[64], one[64] = {1}; cy_mt_init(&M, p, n); cy_mp_sub(m1, M.m, M.one, n); cy_mp_sub(d, p, one, n);      /* m1 = -1 em Montgomery */
    int s = 0; while (!(d[s / 64] >> (s % 64) & 1)) s++;
    for (int k = 0; k < s; k++) for (int i = 0; i < n; i++) d[i] = d[i] >> 1 | (i + 1 < n ? d[i + 1] << 63 : 0);
    int ok = 1;
    for (int r = 0; r < rounds && ok; r++) {
        if (!cy_random(a, (size_t)n * 8)) return -1;
        cy_mp_mod(a, a, n, p, n);
        if (cy_mp_zero(a, n)) a[0] = 2;
        cy_mt_pow(a, a, d, n, &M);      /* a base e um valor qualquer: vale tambem ja lida como Montgomery */
        ok = !memcmp(a, M.one, (size_t)n * 8) || !memcmp(a, m1, (size_t)n * 8);
        for (int i = 1; i < s && !ok; i++) { cy_mt_mul(a, a, a, &M); ok = !memcmp(a, m1, (size_t)n * 8); }
    }
    cy_wipe(&M, sizeof M); cy_wipe(d, sizeof d); cy_wipe(a, sizeof a); cy_wipe(m1, sizeof m1);
    return ok;
}
/* dos primos e do expoente publico, o resto da chave; 0 se nao servem */
static int cy_rsa_from_pq(CyRsa *k) {
    const int h = k->pn; uint64_t p1[64], q1[64], one[64] = {1}, phi[65], t[65]; const uint32_t e = (uint32_t)k->e;
    if (k->e > 0xFFFFFFFFull || !(e & 1) || e < 3) return 0;
    cy_mp_mul(k->N, k->P, h, k->Q, h); k->n = 2 * h; k->bits = cy_mp_bits(k->N, k->n);
    cy_mp_sub(p1, k->P, one, h); cy_mp_sub(q1, k->Q, one, h); cy_mp_mul(phi, p1, h, q1, h); phi[2 * h] = 0;
    /* d = (1 + k phi) / e com k = -phi^-1 mod e: so conta pequena, sem inversao grande */
    const uint32_t f = cy_mp_mod32(phi, 2 * h, e); int64_t a = e, b = f, u = 0, v = 1; while (b) { const int64_t q = a / b, r = a - q * b, w = u - q * v; a = b; b = r; u = v; v = w; }
    if (a != 1) return 0;
    const uint64_t kk = (uint64_t)(((-u) % (int64_t)e + (int64_t)e) % (int64_t)e); uint64_t c = 1;
    for (int i = 0; i <= 2 * h; i++) { const CyU128 x = (CyU128)phi[i] * kk + c; t[i] = (uint64_t)x; c = (uint64_t)(x >> 64); }
    CyU128 r = 0; for (int i = 2 * h; i >= 0; i--) { r = r << 64 | t[i]; const uint64_t q = (uint64_t)(r / e); r %= e; if (i < 2 * h) k->D[i] = q; }
    cy_mp_mod(k->DP, k->D, 2 * h, p1, h); cy_mp_mod(k->DQ, k->D, 2 * h, q1, h);
    CyMont M; uint64_t x[64]; cy_mt_init(&M, k->P, h); cy_mp_mod(x, k->Q, h, k->P, h); cy_mt_to(x, x, &M); cy_mt_inv(x, x, &M); cy_mt_from(k->QI, x, &M);
    k->priv = 1; cy_wipe(&M, sizeof M); cy_wipe(p1, sizeof p1); cy_wipe(q1, sizeof q1); cy_wipe(phi, sizeof phi); cy_wipe(t, sizeof t); cy_wipe(x, sizeof x);
    return r == 0;
}
static int cy_rsa_keygen(CyRsa *k, int bits) {      /* 2048, 3072 ou 4096; e = 65537 */
    memset(k, 0, sizeof *k); const int h = bits / 128; k->pn = h; k->e = 65537;
    for (int i = 0; i < 2; ) {
        uint64_t *p = i ? k->Q : k->P;
        if (!cy_random(p, (size_t)h * 8)) return 0;
        p[h - 1] |= 3ull << 62; p[0] |= 1;      /* os dois bits de cima: o produto tem exatamente o tamanho pedido */
        if (cy_mp_mod32(p, h, 65537) == 1) continue;
        const int r = cy_prime(p, h, 16); if (r < 0) return 0;
        if (!r) continue;
        if (i) { uint64_t d = 0; for (int j = h - 2; j < h; j++) d |= k->P[j] ^ k->Q[j]; if (!d) continue; }      /* primos proximos demais: Fermat fatoraria */
        i++;
    }
    return cy_rsa_from_pq(k);
}
static void cy_mgf1(int alg, const uint8_t *seed, size_t sn, uint8_t *x, size_t n) {      /* soma (xor) a mascara em x */
    uint8_t h[CY_HMAX], c[4]; uint32_t i = 0;
    for (size_t o = 0; o < n; ) { CyHash H; cy_w32be(c, i++); cy_hash_init(&H, alg); cy_hash_add(&H, seed, sn); cy_hash_add(&H, c, 4); const int l = cy_hash_end(&H, h); for (int j = 0; j < l && o < n; j++) x[o++] ^= h[j]; }
    cy_wipe(h, sizeof h);
}
static int cy_oaep_enc(const CyRsa *k, int alg, const uint8_t *lab, size_t ln, const uint8_t *msg, size_t n, uint8_t *out) {
    const size_t L = (size_t)cy_rsa_len(k), H = (size_t)CY_HASH[alg].out; uint8_t em[512] = {0}; uint64_t w[64];
    if (L < 2 * H + 2 || n > L - 2 * H - 2 || !cy_random(em + 1, H)) return 0;
    uint8_t *db = em + 1 + H; const size_t dn = L - 1 - H;
    cy_hash(alg, lab, ln, db); db[dn - n - 1] = 1; if (n) memcpy(db + dn - n, msg, n);
    cy_mgf1(alg, em + 1, H, db, dn); cy_mgf1(alg, db, dn, em + 1, H);
    cy_mp_rd(w, k->n, em, L); cy_rsa_pub(k, w, w); cy_mp_wr(w, out, L); cy_wipe(em, sizeof em); return 1;
}
static int cy_oaep_dec(const CyRsa *k, int alg, const uint8_t *lab, size_t ln, const uint8_t *in, size_t n, CyBuf *o) {      /* um erro so, qualquer que seja a causa */
    const size_t L = (size_t)cy_rsa_len(k), H = (size_t)CY_HASH[alg].out; uint8_t em[512], lh[CY_HMAX]; uint64_t w[64], r[64];
    if (n != L || L < 2 * H + 2) return 0;
    cy_mp_rd(w, k->n, in, L); if (!cy_mp_lt(w, k->N, k->n) || !cy_rsa_prv(k, w, r)) return 0;
    cy_mp_wr(r, em, L); uint8_t *db = em + 1 + H; const size_t dn = L - 1 - H;
    cy_mgf1(alg, db, dn, em + 1, H); cy_mgf1(alg, em + 1, H, db, dn); cy_hash(alg, lab, ln, lh);
    unsigned bad = em[0], found = 0; size_t at = 0;
    for (size_t i = 0; i < H; i++) bad |= db[i] ^ lh[i];
    for (size_t i = H; i < dn; i++) {      /* zeros, depois 1; percorre tudo */
        const unsigned v = db[i], is1 = ((v ^ 1) - 1u) >> 31, is0 = (v - 1u) >> 31, now = is1 & ~found & 1;
        at |= i & (0 - (size_t)now); bad |= ~(found | is0 | is1) & 1; found |= is1;
    }
    bad |= found ^ 1;
    if (!bad) cy_add(o, db + at + 1, dn - at - 1);
    cy_wipe(em, sizeof em); cy_wipe(r, sizeof r); return !bad;
}
static int cy_pss_sign(const CyRsa *k, int alg, const uint8_t *mh, uint8_t *sig) {      /* sal do tamanho do resumo */
    const size_t L = (size_t)cy_rsa_len(k), H = (size_t)CY_HASH[alg].out, E = (size_t)(k->bits + 6) / 8, dn = E - H - 1; uint8_t em[512] = {0}, salt[CY_HMAX], z[8] = {0}; uint64_t w[64];
    if (E < 2 * H + 2 || !cy_random(salt, H)) return 0;
    CyHash c; cy_hash_init(&c, alg); cy_hash_add(&c, z, 8); cy_hash_add(&c, mh, H); cy_hash_add(&c, salt, H); cy_hash_end(&c, em + dn);
    em[dn - H - 1] = 1; memcpy(em + dn - H, salt, H); cy_mgf1(alg, em + dn, H, em, dn); em[0] &= (uint8_t)(0xFF >> (8 * E - (size_t)k->bits + 1)); em[E - 1] = 0xBC;
    cy_mp_rd(w, k->n, em, E); if (!cy_rsa_prv(k, w, w)) return 0;
    cy_mp_wr(w, sig, L); return 1;
}
static int cy_rsa_open(const CyRsa *k, const uint8_t *sig, size_t n, uint8_t *em, size_t E) {
    uint64_t w[64]; if (n != (size_t)cy_rsa_len(k)) return 0;
    cy_mp_rd(w, k->n, sig, n); if (!cy_mp_lt(w, k->N, k->n)) return 0;
    cy_rsa_pub(k, w, w); if ((size_t)cy_mp_bits(w, k->n) > 8 * E) return 0;
    cy_mp_wr(w, em, E); return 1;
}
static int cy_pss_verify(const CyRsa *k, int alg, const uint8_t *mh, const uint8_t *sig, size_t n) {      /* o tamanho do sal sai do proprio bloco */
    const size_t H = (size_t)CY_HASH[alg].out, E = (size_t)(k->bits + 6) / 8, dn = E - H - 1; uint8_t em[512], h[CY_HMAX], z[8] = {0}; const unsigned top = (unsigned)(8 * E - (size_t)k->bits + 1);
    if (E < H + 2 || !cy_rsa_open(k, sig, n, em, E) || em[E - 1] != 0xBC || em[0] & (uint8_t)~(0xFF >> top)) return 0;
    cy_mgf1(alg, em + dn, H, em, dn); em[0] &= (uint8_t)(0xFF >> top);
    size_t i = 0; while (i < dn && !em[i]) i++;
    if (i == dn || em[i] != 1) return 0;
    CyHash c; cy_hash_init(&c, alg); cy_hash_add(&c, z, 8); cy_hash_add(&c, mh, H); cy_hash_add(&c, em + i + 1, dn - i - 1); cy_hash_end(&c, h);
    return cy_eq(h, em + dn, H);
}
static int cy_p15_em(size_t L, int alg, const uint8_t *mh, uint8_t *em) {
    uint8_t pre[19] = {0x30,0,0x30,0x0D,6,9,0x60,0x86,0x48,1,0x65,3,4,2,0,5,0,4,0}; const size_t H = (size_t)CY_HASH[alg].out;
    pre[14] = alg == CYH_SHA256 ? 1 : alg == CYH_SHA384 ? 2 : 3; pre[1] = (uint8_t)(17 + H); pre[18] = (uint8_t)H;
    if (L < H + 19 + 11) return 0;
    memset(em, 0xFF, L); em[0] = 0; em[1] = 1; em[L - H - 20] = 0; memcpy(em + L - H - 19, pre, 19); memcpy(em + L - H, mh, H); return 1;
}
static int cy_p15_sign(const CyRsa *k, int alg, const uint8_t *mh, uint8_t *sig) {
    const size_t L = (size_t)cy_rsa_len(k); uint8_t em[512]; uint64_t w[64]; if (!cy_p15_em(L, alg, mh, em)) return 0;
    cy_mp_rd(w, k->n, em, L); if (!cy_rsa_prv(k, w, w)) return 0;
    cy_mp_wr(w, sig, L); return 1;
}
static int cy_p15_verify(const CyRsa *k, int alg, const uint8_t *mh, const uint8_t *sig, size_t n) {
    const size_t L = (size_t)cy_rsa_len(k); uint8_t em[512], got[512]; return cy_p15_em(L, alg, mh, em) && cy_rsa_open(k, sig, n, got, L) && cy_eq(em, got, L);
}
