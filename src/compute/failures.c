/* ---------- compute: falhas classicas, demonstradas com dados que a propria demonstracao gera ----------
 * Cada uma sorteia chaves e mensagens de brinquedo, comete o erro e mostra a consequencia. Nenhuma recebe dado de fora. */
static void cy_sayf(CyBuf *o, const char *fmt, ...) { char t[600]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a); cy_str(o, t); }
static int cy_f_ecdsa(CyBuf *o) {      /* k repetido: duas assinaturas dao a chave */
    const CyCurve *c = cy_curve(CYC_P256); const CyMont *Q = &c->q; uint8_t db[32], kb[32], h[32]; uint64_t d[9], k[9], r[9], z[2][9], s[2][9], t[9], u[9]; CyPt R;
    if (!cy_ec_keygen(c, db) || !cy_ec_keygen(c, kb)) return 0;
    cy_ec_scalar(c, d, db); cy_ec_scalar(c, k, kb); cy_pt_mul(c, &R, &c->g, k); cy_pt_affine(c, &R, r, NULL); cy_modq(c, r); cy_mt_to(k, k, Q); cy_mt_inv(k, k, Q);
    for (int i = 0; i < 2; i++) { cy_hash(CYH_SHA256, i ? "second message" : "first message", i ? 14 : 13, h); cy_bits2int(c, z[i], h, 32); cy_modq(c, z[i]); cy_mt_to(t, r, Q); cy_mt_mul(t, t, d, Q); cy_mt_add(t, t, z[i], Q); cy_mt_mul(s[i], t, k, Q); }
    cy_sayf(o, "ECDSA on P-256: two messages signed with the same nonce k, so both signatures have the same r.\n"); cy_say_num(o, "r  = ", r, 4); cy_say_num(o, "s1 = ", s[0], 4); cy_say_num(o, "s2 = ", s[1], 4);
    cy_mt_sub(t, s[0], s[1], Q); cy_mt_to(t, t, Q); cy_mt_inv(t, t, Q); cy_mt_sub(u, z[0], z[1], Q); cy_mt_mul(u, u, t, Q);      /* k = (z1 - z2) / (s1 - s2) */
    cy_mt_to(t, u, Q); cy_mt_mul(t, t, s[0], Q); cy_mt_sub(t, t, z[0], Q); cy_mt_to(u, r, Q); cy_mt_inv(u, u, Q); cy_mt_mul(t, t, u, Q);      /* d = (s1 k - z1) / r */
    const int ok = !memcmp(t, d, 32); cy_sayf(o, "k = (z1 - z2)/(s1 - s2) mod n, then d = (s1 k - z1)/r mod n.\nprivate key recovered: %s\nDefence: derive k from the key and the message (RFC 6979, what katana does) or use Ed25519.\n", ok ? "yes" : "NO"); return ok;
}
static int cy_f_stream(CyBuf *o) {
    static const char a[] = "transfer 100 to alice", b[] = "transfer 999 to mario"; uint8_t k[32], n[12], x[21], y[21], t[16]; if (!cy_random(k, 32) || !cy_random(n, 12)) return 0;
    cy_gcm(k, 32, cy_aes_have(), n, 12, NULL, 0, (const uint8_t *)a, 21, x, t, 0); cy_gcm(k, 32, cy_aes_have(), n, 12, NULL, 0, (const uint8_t *)b, 21, y, t, 0);
    cy_sayf(o, "AES-GCM: two messages under the same key and nonce get the same keystream.\n"); cy_say_hex(o, "c1 = ", x, 21); cy_say_hex(o, "c2 = ", y, 21); for (int i = 0; i < 21; i++) x[i] = (uint8_t)(x[i] ^ y[i] ^ a[i]);
    const int ok = !memcmp(x, b, 21); cy_sayf(o, "c1 xor c2 = p1 xor p2: who knows p1 (\"%s\") reads p2: \"%.21s\"\nIt also gives away the authentication key. Defence: never repeat a nonce (katana draws it itself), or use aes-gcm-siv.\n", a, (const char *)x); return ok;
}
static int cy_f_padding(CyBuf *o) {      /* oraculo de preenchimento do CBC */
    static const char p[] = "the vault code is 7301"; uint8_t k[16], iv[16], got[32]; CyBuf c = {0}, t = {0}; long q = 0; if (!cy_random(k, 16) || !cy_random(iv, 16)) return 0;
    cy_ciph_run(CYA_CBC, k, 16, iv, NULL, 0, (const uint8_t *)p, 22, &c, 0);
    for (int b = 0; b < 2; b++) {
        const uint8_t *prev = b ? c.p : iv; uint8_t z[16] = {0}, f[16];
        for (int i = 15; i >= 0; i--) for (int g = 0; g < 256; g++) {
            memset(f, 0, 16); for (int j = i + 1; j < 16; j++) f[j] = (uint8_t)(z[j] ^ (16 - i));
            f[i] = (uint8_t)g; q++; t.n = 0; if (cy_ciph_run(CYA_CBC, k, 16, f, NULL, 0, c.p + 16 * b, 16, &t, 1)) continue;
            if (i == 15) { f[14] ^= 1; q++; t.n = 0; if (cy_ciph_run(CYA_CBC, k, 16, f, NULL, 0, c.p + 16 * b, 16, &t, 1)) continue; }      /* confirma que o final e 01 */
            z[i] = (uint8_t)(g ^ (16 - i)); break;
        }
        for (int i = 0; i < 16; i++) got[16 * b + i] = z[i] ^ prev[i];
    }
    const int ok = !memcmp(got, p, 22); cy_free(&c); cy_free(&t);
    cy_sayf(o, "AES-CBC without authentication, and a server that only says whether the padding was valid.\nThe text came out byte by byte in %ld questions, without the key: \"%.22s\"\nDefence: authenticated encryption (aes-gcm, chacha20-poly1305); never report why a decryption failed.\n", q, (const char *)got); return ok;
}
static int cy_f_ecb(CyBuf *o) {
    uint8_t k[16], m[64]; CyBuf c = {0}; if (!cy_random(k, 16)) return 0;
    memset(m, 'A', 64); memset(m + 32, 'B', 16); cy_ciph_run(CYA_ECB, k, 16, NULL, NULL, 0, m, 64, &c, 0);
    cy_sayf(o, "AES-ECB: equal blocks of text give equal blocks of ciphertext. Text blocks: A, A, B, A.\n"); for (size_t i = 0; i < 4; i++) cy_say_hex(o, "  ", c.p + 16 * i, 16);
    const int ok = !memcmp(c.p, c.p + 16, 16) && !memcmp(c.p, c.p + 48, 16) && memcmp(c.p, c.p + 32, 16); cy_free(&c); cy_sayf(o, "The pattern of the message is visible. Defence: any mode with a nonce, and with authentication.\n"); return ok;
}
static int cy_f_length(CyBuf *o) {      /* SHA-256(segredo | mensagem) nao e um MAC */
    uint8_t sec[16], mac[32], forged[32], real[32]; static const char m[] = "user=guest", x[] = "&admin=1"; if (!cy_random(sec, 16)) return 0;
    CyHash c; cy_hash_init(&c, CYH_SHA256); cy_hash_add(&c, sec, 16); cy_hash_add(&c, m, 10); cy_hash_end(&c, mac);
    CyHash f; cy_hash_init(&f, CYH_SHA256); for (int i = 0; i < 8; i++) f.h.s2.h[i] = cy_r32be(mac + 4 * i);      /* continua do resumo publicado */
    f.n = 64; cy_hash_add(&f, x, 8); cy_hash_end(&f, forged);
    uint8_t full[72]; memset(full, 0, 72); memcpy(full, sec, 16); memcpy(full + 16, m, 10); full[26] = 0x80; full[63] = 26 * 8; memcpy(full + 64, x, 8); cy_hash(CYH_SHA256, full, 72, real);
    const int ok = !memcmp(real, forged, 32); cy_sayf(o, "tag = SHA-256(secret | \"%s\"). Without the secret, the published tag is the internal state of the hash:\n", m); cy_say_hex(o, "tag        = ", mac, 32); cy_say_hex(o, "forged tag = ", forged, 32);
    cy_sayf(o, "The forged tag is valid for \"%s\" + padding + \"%s\": %s\nDefence: HMAC, SHA-3 or keyed BLAKE2.\n", m, x, ok ? "yes" : "NO"); return ok;
}
static void cy_mp_gcd(uint64_t *a, uint64_t *b, int n) {      /* binario, a impar; o resultado fica em a */
#define CY_SHR(v) for (int i_ = 0; i_ < n; i_++) v[i_] = v[i_] >> 1 | (i_ + 1 < n ? v[i_ + 1] << 63 : 0)
    while (!cy_mp_zero(b, n)) { while (!(b[0] & 1)) { CY_SHR(b); } if (cy_mp_lt(b, a, n)) for (int i = 0; i < n; i++) { const uint64_t t = a[i]; a[i] = b[i]; b[i] = t; } cy_mp_sub(b, b, a, n); }
#undef CY_SHR
}
static int cy_toy_rsa(CyRsa *k) { return cy_rsa_keygen(k, 1024); }
static int cy_f_crt(CyBuf *o) {
    CyRsa *k = malloc(sizeof *k); uint64_t m[64] = {0}, s[64], t[64], d[64]; if (!k) die("sem memoria");
    int ok = cy_toy_rsa(k) && cy_random(m, 120) && cy_rsa_prv(k, m, s);
    if (ok) {      /* erro na metade de p: soma q ao resultado, que continua certo modulo q */
        memcpy(t, k->Q, sizeof t); if (cy_mp_add(d, s, t, k->n) || !cy_mp_lt(d, k->N, k->n)) cy_mp_sub(d, s, t, k->n);
        memcpy(s, d, (size_t)k->n * 8); cy_rsa_pub(k, s, t); if (cy_mp_lt(t, m, k->n)) cy_mp_sub(t, m, t, k->n); else cy_mp_sub(t, t, m, k->n);
        memcpy(d, k->N, sizeof d); cy_mp_gcd(d, t, k->n); ok = !memcmp(d, k->Q, sizeof d);
        cy_sayf(o, "RSA with the Chinese remainder theorem: one computing error in the half modulo p gives a signature s' that is right modulo q and wrong modulo p.\n"); cy_say_num(o, "gcd(s'^e - m, N) = ", d, k->pn);
        cy_sayf(o, "is it a prime factor of N: %s\nDefence: check the result with the public key before giving it out (what katana does).\n", ok ? "yes" : "NO");
    }
    cy_wipe(k, sizeof *k); free(k); return ok;
}
/* maior x com x^e <= a, bit a bit (e = 2 ou 3) */
static void cy_mp_root(uint64_t *x, const uint64_t *a, int n, int e) {
    memset(x, 0, (size_t)n * 8); uint64_t s[64], t[128], u[192];
    for (int b = cy_mp_bits(a, n) / e + 1; b >= 0; b--) { memcpy(s, x, (size_t)n * 8); s[b / 64] |= 1ull << (b % 64); cy_mp_mul(t, s, n, s, n); int big; if (e == 2) big = !cy_mp_zero(t + n, n) || cy_mp_lt(a, t, n); else { cy_mp_mul(u, t, 2 * n, s, n); big = !cy_mp_zero(u + n, 2 * n) || cy_mp_lt(a, u, n); } if (!big) memcpy(x, s, (size_t)n * 8); }
}
static int cy_f_fermat(CyBuf *o) {
    uint64_t p[64] = {0}, q[64], N[64], a[64], t[128], r[64], two[64] = {2}, one[64] = {1}; int steps = 0; if (!cy_random(p, 64)) return 0;
    p[7] |= 3ull << 62; p[0] |= 1; while (cy_prime(p, 8, 16) != 1) cy_mp_add(p, p, two, 8);
    memcpy(q, p, sizeof q); do cy_mp_add(q, q, two, 8); while (cy_prime(q, 8, 16) != 1);
    cy_mp_mul(N, p, 8, q, 8); cy_mp_root(a, N, 16, 2);
    for (; steps < 1000; steps++) { cy_mp_add(a, a, one, 16); cy_mp_mul(t, a, 16, a, 16); cy_mp_sub(t, t, N, 16); cy_mp_root(r, t, 16, 2); uint64_t w[128]; cy_mp_mul(w, r, 16, r, 16); if (!memcmp(w, t, 128)) break; }
    cy_mp_sub(a, a, r, 16); const int ok = !memcmp(a, p, 64); cy_sayf(o, "RSA with two 512-bit primes picked one after the other: N = a^2 - b^2 with a just above sqrt(N) (Fermat).\n"); cy_say_num(o, "N = ", N, 16); cy_say_num(o, "p = ", a, 8);
    cy_sayf(o, "factored: %s, in %d step(s)\nDefence: independent random primes that differ in the top 100 bits (checked in katana's key generation).\n", ok ? "yes" : "NO", steps + 1); return ok;
}
static int cy_f_cube(CyBuf *o) {
    static const char m[] = "pin 4821"; uint64_t w[64], t[128], c[192], r[64]; uint8_t b[8]; cy_mp_rd(w, 16, (const uint8_t *)m, 8); cy_mp_mul(t, w, 16, w, 16); cy_mp_mul(c, t, 16, w, 16); cy_mp_root(r, c, 16, 3); cy_mp_wr(r, b, 8);
    const int ok = !memcmp(b, m, 8); cy_sayf(o, "RSA with e = 3 and no padding: a short message has m^3 smaller than N, so nothing was reduced.\n"); cy_say_num(o, "c = m^3 = ", c, 16); cy_sayf(o, "the ordinary cube root of c is the message: \"%.8s\"\nDefence: OAEP, which fills the whole block with random data.\n", (const char *)b); return ok;
}
static int cy_f_curve(CyBuf *o) {      /* (x, 0) tem ordem 2 na curva y^2 = x^3 + ax + b' */
    const CyCurve *c = cy_curve(CYC_P256); int hit = 0; uint8_t sec1[65] = {4}, out[32], kb[32] = {0};
    for (int i = 0; i < 16; i++) {
        CyPt P, R; CyCnt n = {0, 0}; uint64_t k[9], x[9] = {5}; if (!cy_ec_keygen(c, kb)) return 0;
        cy_ec_scalar(c, k, kb); memset(&P, 0, sizeof P); cy_mt_to(P.x, x, &c->p); memcpy(P.z, c->p.one, 32); cy_mul_da(c, &R, &P, k, &n); hit += cy_mp_zero(R.z, 4) == !(k[0] & 1);
    }
    sec1[32] = 5; const int refused = !cy_ecdh(c, kb, sec1, 65, out), ok = hit == 16 && refused;
    cy_sayf(o, "ECDH on P-256 with the point (5, 0), which is on another curve (same a, other b) where it has order 2.\nThe addition formulas never use b, so code that does not check the point computes d*P there: infinity exactly when d is even.\nparity of 16 random private keys guessed right: %d of 16. With points of other small orders the whole key comes out by remainders.\nkatana's ECDH refuses the point: %s\nDefence: check that every received point is on the curve.\n", hit, refused ? "yes" : "NO"); return ok;
}
static int cy_f_md5(CyBuf *o) {      /* o par de Wang e Yu (2005) */
    static const char A[] = "d131dd02c5e6eec4693d9a0698aff95c2fcab58712467eab4004583eb8fb7f8955ad340609f4b30283e488832571415a085125e8f7cdc99fd91dbdf280373c5bd8823e3156348f5bae6dacd436c919c6dd53e2b487da03fd02396306d248cda0e99f33420f577ee8ce54b67080a80d1ec69821bcb6a8839396f9652b6ff72a70";
    static const uint8_t at[6] = {19, 45, 59, 83, 109, 123}; CyBuf a = {0}, b = {0}; uint8_t h[2][16], s[2][32]; cy_hex_dec(&a, (const uint8_t *)A, 256); cy_add(&b, a.p, a.n); for (int i = 0; i < 6; i++) b.p[at[i]] ^= 0x80;
    cy_hash(CYH_MD5, a.p, 128, h[0]); cy_hash(CYH_MD5, b.p, 128, h[1]); cy_hash(CYH_SHA256, a.p, 128, s[0]); cy_hash(CYH_SHA256, b.p, 128, s[1]);
    const int ok = !memcmp(h[0], h[1], 16) && memcmp(s[0], s[1], 32); cy_sayf(o, "Two different 128-byte blocks (six bits changed) with the same MD5, published in 2005:\n"); cy_say_hex(o, "MD5 of both    = ", h[0], 16); cy_say_hex(o, "SHA-256 of one = ", s[0], 32); cy_say_hex(o, "SHA-256 of two = ", s[1], 32);
    cy_sayf(o, "Defence: SHA-256, SHA-3 or BLAKE2 for anything someone may want to forge.\n"); cy_free(&a); cy_free(&b); return ok;
}
static const struct { const char *name; int (*fn)(CyBuf *); } CY_FAIL[] = {
    {"ecdsa-nonce-reuse", cy_f_ecdsa}, {"aead-nonce-reuse", cy_f_stream}, {"cbc-padding-oracle", cy_f_padding}, {"ecb-patterns", cy_f_ecb}, {"hash-length-extension", cy_f_length},
    {"rsa-crt-fault", cy_f_crt}, {"rsa-close-primes", cy_f_fermat}, {"rsa-small-exponent", cy_f_cube}, {"invalid-curve", cy_f_curve}, {"md5-collision", cy_f_md5} };
#define CY_NFAIL ((int)(sizeof CY_FAIL / sizeof CY_FAIL[0]))
