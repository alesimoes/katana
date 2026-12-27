/* ---------- compute: modos de operacao do AES e a mesa das cifras ----------
 * Com autenticacao: GCM, GCM-SIV (RFC 8452), CCM (SP 800-38C), ChaCha20-Poly1305 e XChaCha20-Poly1305, KW (RFC 3394, para embrulhar chaves).
 * Sem autenticacao (nao percebem alteracao, a saida avisa): CBC, CTR, XTS (discos) e ECB (nem esconde repeticao). CMAC (RFC 4493). */
static void cy_inc_dbl(uint8_t *b, int le) {      /* dobro em GF(2^128): ordem do CMAC (le 0) ou do XTS (le 1) */
    unsigned c = 0; for (int i = 0; i < 16; i++) { uint8_t *p = le ? b + i : b + 15 - i; const unsigned v = (unsigned)*p << 1 | c; *p = (uint8_t)v; c = v >> 8; }
    b[le ? 0 : 15] ^= (uint8_t)(0x87 & (0 - c));
}
static void cy_cmac(const uint8_t *key, int kn, const uint8_t *p, size_t n, uint8_t *tag) {
    CyAes a; uint8_t k[16] = {0}, x[16] = {0}, b[16] = {0}; cy_aes_init(&a, key, kn, cy_aes_have()); cy_aes_enc(&a, k, k); cy_inc_dbl(k, 0);
    while (n > 16) { for (int i = 0; i < 16; i++) x[i] ^= p[i]; cy_aes_enc(&a, x, x); p += 16; n -= 16; }
    if (n) memcpy(b, p, n);
    if (n < 16) { b[n] = 0x80; cy_inc_dbl(k, 0); }
    for (int i = 0; i < 16; i++) x[i] ^= b[i] ^ k[i];
    cy_aes_enc(&a, x, tag); cy_wipe(&a, sizeof a); cy_wipe(k, 16);
}
static void cy_ctr(const CyAes *a, uint8_t *c, int le, const uint8_t *in, size_t n, uint8_t *out) {      /* le 1: contador de 32 bits no inicio (SIV); 0: os 16 bytes, maior primeiro */
    uint8_t ks[16];
    for (size_t i = 0; i < n; i += 16) {
        cy_aes_enc(a, c, ks); for (size_t k = i; k < n && k < i + 16; k++) out[k] = in[k] ^ ks[k - i];
        if (le) cy_w32le(c, cy_r32le(c) + 1); else for (int k = 15; k >= 0 && !++c[k]; k--) { }
    }
    cy_wipe(ks, 16);
}
/* POLYVAL pela relacao com o GHASH: bytes invertidos e a chave multiplicada por x */
static void cy_polyval(CyGhash *g, const uint8_t *p, size_t n) {
    while (n) { uint8_t b[16] = {0}, r[16]; const size_t k = n < 16 ? n : 16; memcpy(b, p, k); for (int i = 0; i < 16; i++) r[i] = b[15 - i]; cy_ghash(g, r, 16); p += k; n -= k; }
}
static void cy_siv_tag(const uint8_t *ak, const CyAes *e, const uint8_t *nonce, const uint8_t *aad, size_t an, const uint8_t *m, size_t n, uint8_t *tag) {
    uint8_t ln[16]; CyGhash g = { 0, 0, 0, 0 }; const uint64_t h0 = cy_r64le(ak), h1 = cy_r64le(ak + 8), c = 0 - (h0 & 1);
    g.h0 = h0 >> 1 | h1 << 63; g.h1 = h1 >> 1 ^ (c & 0xE100000000000000ull);
    cy_polyval(&g, aad, an); cy_polyval(&g, m, n); cy_w64le(ln, (uint64_t)an * 8); cy_w64le(ln + 8, (uint64_t)n * 8); cy_polyval(&g, ln, 16);
    cy_w64le(tag, g.y0); cy_w64le(tag + 8, g.y1);
    for (int i = 0; i < 12; i++) tag[i] ^= nonce[i];
    tag[15] &= 127; cy_aes_enc(e, tag, tag); cy_wipe(&g, sizeof g);
}
static void cy_gcm_siv(const uint8_t *key, int kn, const uint8_t *nonce, const uint8_t *aad, size_t an, const uint8_t *in, size_t n, uint8_t *out, uint8_t *tag, int dec) {      /* dec: tag entra a recebida e sai a calculada */
    CyAes a, e; uint8_t b[16], o[16], dk[48], c[16]; cy_aes_init(&a, key, kn, cy_aes_have()); memcpy(b + 4, nonce, 12);
    for (uint32_t i = 0; i < (kn == 32 ? 6u : 4u); i++) { cy_w32le(b, i); cy_aes_enc(&a, b, o); memcpy(dk + 8 * i, o, 8); }
    cy_aes_init(&e, dk + 16, kn, cy_aes_have());
    if (!dec) cy_siv_tag(dk, &e, nonce, aad, an, in, n, tag);
    memcpy(c, tag, 16); c[15] |= 128; cy_ctr(&e, c, 1, in, n, out);
    if (dec) cy_siv_tag(dk, &e, nonce, aad, an, out, n, tag);
    cy_wipe(&a, sizeof a); cy_wipe(&e, sizeof e); cy_wipe(dk, 48); cy_wipe(o, 16);
}
static void cy_ccm(const uint8_t *key, int kn, const uint8_t *nonce, size_t nn, const uint8_t *aad, size_t an, const uint8_t *in, size_t n, uint8_t *out, uint8_t *tag, int tn, int dec) {      /* nonce 7..13, marca 4..16 */
    CyAes a; uint8_t c[16] = {0}, b[16] = {0}, x[16], s0[16], h[10]; const int L = 15 - (int)nn; int hn = 0; cy_aes_init(&a, key, kn, cy_aes_have());
    c[0] = (uint8_t)(L - 1); memcpy(c + 1, nonce, nn); cy_aes_enc(&a, c, s0); c[15] = 1;
    if (dec) cy_ctr(&a, c, 0, in, n, out);
    const uint8_t *m = dec ? out : in;
    b[0] = (uint8_t)((an ? 64 : 0) | (tn - 2) / 2 << 3 | (L - 1)); memcpy(b + 1, nonce, nn); for (int i = 0; i < L && i < 8; i++) b[15 - i] = (uint8_t)((uint64_t)n >> 8 * i);
    cy_aes_enc(&a, b, x);
    if (an) {
        if (an < 0xFF00) { h[0] = (uint8_t)(an >> 8); h[1] = (uint8_t)an; hn = 2; } else { h[0] = 0xFF; h[1] = 0xFE; cy_w32be(h + 2, (uint32_t)an); hn = 6; }
        size_t j = 0; for (int i = 0; i < hn; i++) x[j++] ^= h[i];
        for (size_t i = 0; i < an; i++) { x[j++] ^= aad[i]; if (j == 16) { cy_aes_enc(&a, x, x); j = 0; } }
        if (j) cy_aes_enc(&a, x, x);
    }
    for (size_t i = 0; i < n; i += 16) { for (size_t k = i; k < n && k < i + 16; k++) x[k - i] ^= m[k]; cy_aes_enc(&a, x, x); }
    for (int i = 0; i < tn; i++) tag[i] = x[i] ^ s0[i];
    if (!dec) cy_ctr(&a, c, 0, in, n, out);
    cy_wipe(&a, sizeof a); cy_wipe(x, 16); cy_wipe(s0, 16);
}
static void cy_xts(const uint8_t *key, int kn, const uint8_t *tweak, const uint8_t *in, size_t n, uint8_t *out, int dec) {      /* kn: 32 ou 64 (duas chaves); n >= 16, com roubo de texto no fim */
    CyAes a, b; uint8_t t[16], u[16], x[16]; cy_aes_init(&a, key, kn / 2, cy_aes_have()); cy_aes_init(&b, key + kn / 2, kn / 2, cy_aes_have()); cy_aes_enc(&b, tweak, t);
#define CY_XB(src, dst, tw) do { for (int j_ = 0; j_ < 16; j_++) x[j_] = (src)[j_] ^ (tw)[j_]; if (dec) cy_aes_dec(&a, x, x); else cy_aes_enc(&a, x, x); for (int j_ = 0; j_ < 16; j_++) (dst)[j_] = x[j_] ^ (tw)[j_]; } while (0)
    const size_t r = n % 16, full = n / 16 - (r ? 1 : 0); size_t i = 0;
    for (; i < full * 16; i += 16) { CY_XB(in + i, out + i, t); cy_inc_dbl(t, 1); }
    if (r) {
        uint8_t c[16], p[16]; memcpy(u, t, 16); cy_inc_dbl(u, 1);
        CY_XB(in + i, c, dec ? u : t); memcpy(p, in + i + 16, r); memcpy(p + r, c + r, 16 - r); memcpy(out + i + 16, c, r); CY_XB(p, out + i, dec ? t : u);
        cy_wipe(c, 16); cy_wipe(p, 16);
    }
#undef CY_XB
    cy_wipe(&a, sizeof a); cy_wipe(&b, sizeof b); cy_wipe(t, 16); cy_wipe(u, 16); cy_wipe(x, 16);
}
/* mesa: nonce que o sistema sorteia e vai na frente, marca no fim, auth 1 = percebe alteracao */
enum { CYA_GCM, CYA_SIV, CYA_CCM, CYA_CCP, CYA_XCP, CYA_KW, CYA_CBC, CYA_CTR, CYA_XTS, CYA_ECB, CYA_N };
static const struct { const char *name; int nonce, tag, auth; } CY_CIPH[CYA_N] = {
    {"aes-gcm", 12, 16, 1}, {"aes-gcm-siv", 12, 16, 1}, {"aes-ccm", 12, 16, 1}, {"chacha20-poly1305", 12, 16, 1}, {"xchacha20-poly1305", 24, 16, 1}, {"aes-kw", 0, 8, 1},
    {"aes-cbc", 16, 0, 0}, {"aes-ctr", 16, 0, 0}, {"aes-xts", 16, 0, 0}, {"aes-ecb", 0, 0, 0} };
#define CY_AEAD_MAX ((size_t)1 << 30)
static const char *cy_ciph_key(int alg, int kn) {      /* NULL = tamanho de chave certo */
    if (alg == CYA_CCP || alg == CYA_XCP) return kn == 32 ? NULL : "this cipher needs a key of exactly 32 bytes";
    if (alg == CYA_XTS) return kn == 32 || kn == 64 ? NULL : "aes-xts needs a key of 32 or 64 bytes (two keys together)";
    if (alg == CYA_SIV) return kn == 16 || kn == 32 ? NULL : "aes-gcm-siv needs a key of 16 or 32 bytes";
    return kn == 16 || kn == 24 || kn == 32 ? NULL : "AES needs a key of 16, 24 or 32 bytes";
}
static const char CY_BADTAG[] = "authentication failed: wrong key, wrong aad, or the data was changed; nothing was written";
/* acrescenta em o o cifrado e a marca (ou o texto, se dec). NULL = certo */
static const char *cy_ciph_run(int alg, const uint8_t *key, int kn, const uint8_t *nonce, const uint8_t *aad, size_t an, const uint8_t *in, size_t n, CyBuf *o, int dec) {
    const char *e = cy_ciph_key(alg, kn); if (e) return e;
    const size_t T = (size_t)CY_CIPH[alg].tag; uint8_t tag[16], got[16]; CyAes a;
    if (alg == CYA_CBC || alg == CYA_ECB) {      /* completados com PKCS#7 */
        cy_aes_init(&a, key, kn, cy_aes_have()); uint8_t c[16] = {0}, x[16]; if (alg == CYA_CBC) memcpy(c, nonce, 16);
        if (!dec) for (size_t i = 0; i <= n; i += 16) {
            for (size_t k = 0; k < 16; k++) x[k] = (uint8_t)((i + k < n ? in[i + k] : 16 - n % 16) ^ (alg == CYA_CBC ? c[k] : 0));
            cy_aes_enc(&a, x, c); cy_add(o, c, 16);
        }
        unsigned bad = !dec ? 0 : !n || n % 16; const size_t s = o->n;
        if (dec && !bad) {
            for (size_t i = 0; i < n; i += 16) { cy_aes_dec(&a, in + i, x); if (alg == CYA_CBC) for (int k = 0; k < 16; k++) x[k] ^= i ? in[i - 16 + (size_t)k] : nonce[k]; cy_add(o, x, 16); }
            const unsigned p = o->p[o->n - 1]; bad = p - 1u > 15u; for (unsigned k = 0; k < 16; k++) bad |= (k < p) & (o->p[o->n - 1 - k] != p);
            if (bad) { cy_wipe(o->p + s, o->n - s); o->n = s; } else { o->n -= p; o->p[o->n] = 0; }
        }
        cy_wipe(&a, sizeof a); cy_wipe(x, 16); return bad ? "wrong key or damaged data (the length or the padding is not valid)" : NULL;
    }
    if (alg == CYA_KW) {      /* RFC 3394: 16 bytes ou mais, multiplos de 8 */
        if (dec ? n < 24 || n % 8 : n < 16 || n % 8) return dec ? "wrapped keys have 24 bytes or more, in multiples of 8" : "aes-kw wraps keys of 16 bytes or more, in multiples of 8";
        const size_t m = dec ? n / 8 - 1 : n / 8; uint8_t b[16], *r = malloc(m * 8); if (!r) die("sem memoria");
        cy_aes_init(&a, key, kn, cy_aes_have()); memset(b, 0xA6, 8); if (dec) memcpy(b, in, 8);
        memcpy(r, dec ? in + 8 : in, m * 8);
        for (size_t q = 0; q < 6 * m; q++) {
            const size_t t = dec ? 6 * m - q : q + 1, i = (t - 1) % m;
            if (dec) cy_w64be(b, cy_r64be(b) ^ t);
            memcpy(b + 8, r + 8 * i, 8);
            if (dec) cy_aes_dec(&a, b, b); else { cy_aes_enc(&a, b, b); cy_w64be(b, cy_r64be(b) ^ t); }
            memcpy(r + 8 * i, b + 8, 8);
        }
        memset(got, 0xA6, 8); const int ok = !dec || cy_eq(got, b, 8);
        if (!dec) cy_add(o, b, 8);
        if (ok) cy_add(o, r, m * 8);
        cy_wipe(r, m * 8); free(r); cy_wipe(&a, sizeof a); cy_wipe(b, 16); return ok ? NULL : CY_BADTAG;
    }
    if (alg == CYA_XTS && n < 16) return "aes-xts needs at least 16 bytes";
    if (dec && n < T) return CY_BADTAG;
    const size_t m = dec ? n - T : n; uint8_t *d = cy_room(o, m + T);
    if (dec && T) memcpy(tag, in + m, T);
    memcpy(got, tag, 16);
    switch (alg) {
    case CYA_GCM: cy_gcm(key, kn, cy_aes_have(), nonce, 12, aad, an, in, m, d, got, dec); break;
    case CYA_SIV: cy_gcm_siv(key, kn, nonce, aad, an, in, m, d, got, dec); break;
    case CYA_CCM: cy_ccm(key, kn, nonce, 12, aad, an, in, m, d, got, 16, dec); break;
    case CYA_CCP: cy_ccp(key, nonce, aad, an, in, m, d, got, dec); break;
    case CYA_XCP: { uint8_t k[32], z[12] = {0}; cy_hchacha(key, nonce, k); memcpy(z + 4, nonce + 16, 8); cy_ccp(k, z, aad, an, in, m, d, got, dec); cy_wipe(k, 32); break; }
    case CYA_CTR: { uint8_t c[16]; memcpy(c, nonce, 16); cy_aes_init(&a, key, kn, cy_aes_have()); cy_ctr(&a, c, 0, in, m, d); cy_wipe(&a, sizeof a); break; }
    case CYA_XTS: cy_xts(key, kn, nonce, in, m, d, dec); break;
    }
    if (dec && T && !cy_eq(got, tag, T)) { cy_wipe(d, m); return CY_BADTAG; }
    if (!dec && T) memcpy(d + m, got, T);
    o->n += dec ? m : m + T; o->p[o->n] = 0; return NULL;
}
/* selado = nonce do sistema + cifrado + marca */
static const char *cy_seal(int alg, const uint8_t *key, int kn, const uint8_t *aad, size_t an, const uint8_t *in, size_t n, CyBuf *o) {
    uint8_t nc[24]; const size_t N = (size_t)CY_CIPH[alg].nonce; if (!cy_random(nc, N)) return "the system gave no random bytes";
    cy_add(o, nc, N); return cy_ciph_run(alg, key, kn, nc, aad, an, in, n, o, 0);
}
static const char *cy_open(int alg, const uint8_t *key, int kn, const uint8_t *aad, size_t an, const uint8_t *in, size_t n, CyBuf *o) {
    const size_t N = (size_t)CY_CIPH[alg].nonce; if (n < N) return CY_BADTAG;
    return cy_ciph_run(alg, key, kn, in, aad, an, in + N, n - N, o, 1);
}
/* ---- HPKE (RFC 9180), modo base: DHKEM(X25519, HKDF-SHA256), HKDF-SHA256, ChaCha20-Poly1305: cifrar para uma chave publica ---- */
static void cy_hp_lab(const uint8_t *key, size_t kn, const char *suite, size_t sn, const char *label, const CyStr *in, int k, uint8_t *out, int L) {      /* L < 0: extract; senao expand com L <= 32 bytes */
    CyHmac m; uint8_t t[32], h[2] = { 0, (uint8_t)L }, one = 1; cy_hmac_init(&m, CYH_SHA256, key, kn);
    if (L >= 0) cy_hash_add(&m.in, h, 2);
    cy_hash_add(&m.in, "HPKE-v1", 7); cy_hash_add(&m.in, suite, sn); cy_hash_add(&m.in, label, strlen(label));
    for (int i = 0; i < k; i++) cy_hash_add(&m.in, in[i].p, in[i].n);
    if (L >= 0) cy_hash_add(&m.in, &one, 1);
    cy_hmac_end(&m, t); memcpy(out, t, L < 0 ? 32 : (size_t)L); cy_wipe(t, 32);
}
/* mine: privada de quem calcula; peer: publica do outro lado; enc e pkr formam o contexto. key 32, nonce 12 */
static int cy_hp_key(const uint8_t *mine, const uint8_t *peer, const uint8_t *enc, const uint8_t *pkr, const uint8_t *info, size_t in, uint8_t *key, uint8_t *nonce) {
    static const char S1[5] = {'K','E','M',0,0x20}, S2[10] = {'H','P','K','E',0,0x20,0,1,0,3}; uint8_t dh[32], ss[32], prk[32], ctx[65]; const uint8_t mode = 0;
    if (!cy_x25519(dh, mine, peer)) return 0;
    const CyStr a = {dh, 32}, kc[2] = { {enc, 32}, {pkr, 32} }, inf = {info, in}, s = {ss, 32}, c = {ctx, 65};
    cy_hp_lab(NULL, 0, S1, 5, "eae_prk", &a, 1, prk, -1); cy_hp_lab(prk, 32, S1, 5, "shared_secret", kc, 2, ss, 32);
    ctx[0] = mode; cy_hp_lab(NULL, 0, S2, 10, "psk_id_hash", NULL, 0, ctx + 1, -1); cy_hp_lab(NULL, 0, S2, 10, "info_hash", &inf, 1, ctx + 33, -1);
    cy_hp_lab(ss, 32, S2, 10, "secret", NULL, 0, prk, -1); (void)s;
    cy_hp_lab(prk, 32, S2, 10, "key", &c, 1, key, 32); cy_hp_lab(prk, 32, S2, 10, "base_nonce", &c, 1, nonce, 12);
    cy_wipe(dh, 32); cy_wipe(ss, 32); cy_wipe(prk, 32); return 1;
}
static const char *cy_hpke_seal(const uint8_t *pkr, const uint8_t *info, size_t in, const uint8_t *aad, size_t an, const uint8_t *m, size_t n, CyBuf *o) {
    uint8_t e[32], enc[32], k[32], nc[12]; const uint8_t nine[32] = {9}; if (!cy_random(e, 32) || !cy_x25519(enc, e, nine)) return "the system gave no random bytes";
    const int ok = cy_hp_key(e, pkr, enc, pkr, info, in, k, nc); cy_wipe(e, 32); if (!ok) return "the public key is not valid (low order point)";
    cy_add(o, enc, 32); const char *r = cy_ciph_run(CYA_CCP, k, 32, nc, aad, an, m, n, o, 0); cy_wipe(k, 32); return r;
}
static const char *cy_hpke_open(const uint8_t *skr, const uint8_t *info, size_t in, const uint8_t *aad, size_t an, const uint8_t *c, size_t n, CyBuf *o) {
    uint8_t pk[32], k[32], nc[12]; const uint8_t nine[32] = {9}; if (n < 48 || !cy_x25519(pk, skr, nine) || !cy_hp_key(skr, c, c, pk, info, in, k, nc)) return CY_BADTAG;
    const char *r = cy_ciph_run(CYA_CCP, k, 32, nc, aad, an, c + 32, n - 32, o, 1); cy_wipe(k, 32); return r;
}
