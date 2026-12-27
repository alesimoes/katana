/* ---------- compute: cifras autenticadas: AES-GCM (FIPS 197, SP 800-38D) e ChaCha20-Poly1305 (RFC 8439) ----------
 * Tempo: com as instrucoes AES do processador nao ha consulta a tabela; sem elas a S-box e lida da memoria e o tempo vaza informacao da
 * chave pelo cache. GHASH, ChaCha20 e Poly1305 nao tem desvio nem indice que dependa de segredo. Nada disso foi auditado. */
typedef struct { uint8_t rk[15][16]; int nr, hw; } CyAes;
#if defined(__x86_64__)
#define CY_AESNI __attribute__((target("aes,sse4.1")))
static int cy_aes_have(void) { return __builtin_cpu_supports("aes") != 0; }
CY_AESNI static uint32_t cy_subw_hw(uint32_t w) { return (uint32_t)_mm_cvtsi128_si32(_mm_aeskeygenassist_si128(_mm_set1_epi32((int)w), 0)); }
CY_AESNI static void cy_aes_hw(const CyAes *a, const uint8_t *in, uint8_t *out) {
    __m128i x = _mm_xor_si128(_mm_loadu_si128((const __m128i *)in), _mm_loadu_si128((const __m128i *)a->rk[0]));
    for (int i = 1; i < a->nr; i++) x = _mm_aesenc_si128(x, _mm_loadu_si128((const __m128i *)a->rk[i]));
    _mm_storeu_si128((__m128i *)out, _mm_aesenclast_si128(x, _mm_loadu_si128((const __m128i *)a->rk[a->nr])));
}
CY_AESNI static void cy_aes_dhw(const CyAes *a, const uint8_t *in, uint8_t *out) {
    __m128i x = _mm_xor_si128(_mm_loadu_si128((const __m128i *)in), _mm_loadu_si128((const __m128i *)a->rk[a->nr]));
    for (int i = a->nr - 1; i > 0; i--) x = _mm_aesdec_si128(x, _mm_aesimc_si128(_mm_loadu_si128((const __m128i *)a->rk[i])));
    _mm_storeu_si128((__m128i *)out, _mm_aesdeclast_si128(x, _mm_loadu_si128((const __m128i *)a->rk[0])));
}
#else
static int cy_aes_have(void) { return 0; }
static void cy_aes_dhw(const CyAes *a, const uint8_t *in, uint8_t *out) { (void)a; (void)in; (void)out; }
static uint32_t cy_subw_hw(uint32_t w) { return w; }
static void cy_aes_hw(const CyAes *a, const uint8_t *in, uint8_t *out) { (void)a; (void)in; (void)out; }
#endif
static uint32_t cy_subw(uint32_t w) { return (uint32_t)CY_SBOX[w & 255] | (uint32_t)CY_SBOX[w >> 8 & 255] << 8 | (uint32_t)CY_SBOX[w >> 16 & 255] << 16 | (uint32_t)CY_SBOX[w >> 24] << 24; }
static void cy_aes_init(CyAes *a, const uint8_t *key, int kn, int hw) {      /* kn: 16, 24 ou 32 */
    uint32_t w[60]; const int nk = kn / 4; unsigned rc = 1;
    a->nr = nk + 6; a->hw = hw;
    for (int i = 0; i < 4 * (a->nr + 1); i++) {
        if (i < nk) { w[i] = cy_r32le(key + 4 * i); continue; }
        uint32_t t = w[i - 1];
        if (i % nk == 0) { t = cy_ror32(t, 8); t = (hw ? cy_subw_hw(t) : cy_subw(t)) ^ rc; rc = rc << 1 ^ (rc >> 7) * 0x11B; }
        else if (nk > 6 && i % nk == 4) t = hw ? cy_subw_hw(t) : cy_subw(t);
        w[i] = w[i - nk] ^ t;
    }
    for (int i = 0; i < 4 * (a->nr + 1); i++) cy_w32le(a->rk[i / 4] + 4 * (i % 4), w[i]);
    cy_wipe(w, sizeof w);
}
static uint8_t cy_x2(uint8_t v) { return (uint8_t)(v << 1 ^ (v >> 7) * 0x1B); }
static void cy_aes_enc(const CyAes *a, const uint8_t *in, uint8_t *out) {
    if (a->hw) { cy_aes_hw(a, in, out); return; }
    uint8_t s[16], t[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ a->rk[0][i];
    for (int r = 1; r <= a->nr; r++) {
        for (int i = 0; i < 16; i++) t[i] = CY_SBOX[s[(i + 4 * (i % 4)) & 15]];      /* SubBytes e ShiftRows */
        if (r < a->nr) for (int c = 0; c < 16; c += 4) {
            const uint8_t x = t[c] ^ t[c + 1] ^ t[c + 2] ^ t[c + 3], t0 = t[c];
            for (int j = 0; j < 4; j++) s[c + j] = t[c + j] ^ x ^ cy_x2(t[c + j] ^ (j < 3 ? t[c + j + 1] : t0));
        } else memcpy(s, t, 16);
        for (int i = 0; i < 16; i++) s[i] ^= a->rk[r][i];
    }
    memcpy(out, s, 16);
}
static void cy_aes_dec(const CyAes *a, const uint8_t *in, uint8_t *out) {
    if (a->hw) { cy_aes_dhw(a, in, out); return; }
    static uint8_t inv[256]; if (!inv[CY_SBOX[1]]) for (int i = 0; i < 256; i++) inv[CY_SBOX[i]] = (uint8_t)i;
    uint8_t s[16], t[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ a->rk[a->nr][i];
    for (int r = a->nr - 1; r >= 0; r--) {
        for (int i = 0; i < 16; i++) t[(i + 4 * (i % 4)) & 15] = inv[s[i]];
        for (int i = 0; i < 16; i++) t[i] ^= a->rk[r][i];
        if (r) for (int c = 0; c < 16; c += 4) {      /* InvMixColumns: 14, 11, 13, 9 = pre-passo com 4 e depois o MixColumns */
            const uint8_t u = cy_x2(cy_x2(t[c] ^ t[c + 2])), v = cy_x2(cy_x2(t[c + 1] ^ t[c + 3])); t[c] ^= u; t[c + 2] ^= u; t[c + 1] ^= v; t[c + 3] ^= v;
            const uint8_t x = t[c] ^ t[c + 1] ^ t[c + 2] ^ t[c + 3], t0 = t[c];
            for (int j = 0; j < 4; j++) s[c + j] = t[c + j] ^ x ^ cy_x2(t[c + j] ^ (j < 3 ? t[c + j + 1] : t0));
        } else memcpy(s, t, 16);
    }
    memcpy(out, s, 16);
}
typedef struct { uint64_t h1, h0, y1, y0; } CyGhash;
static void cy_ghash(CyGhash *g, const uint8_t *p, size_t n) {      /* completa o ultimo bloco com zeros; multiplicacao bit a bit com mascara */
    while (n) {
        uint8_t b[16] = {0}; const size_t k = n < 16 ? n : 16; memcpy(b, p, k); p += k; n -= k;
        const uint64_t x[2] = { g->y1 ^ cy_r64be(b), g->y0 ^ cy_r64be(b + 8) }; uint64_t v1 = g->h1, v0 = g->h0, z1 = 0, z0 = 0;
        for (int i = 0; i < 128; i++) {
            const uint64_t m = 0 - (x[i >> 6] >> (63 - (i & 63)) & 1), c = 0 - (v0 & 1);
            z1 ^= v1 & m; z0 ^= v0 & m; v0 = v0 >> 1 | v1 << 63; v1 = v1 >> 1 ^ (c & 0xE100000000000000ull);
        }
        g->y1 = z1; g->y0 = z0;
    }
}
/* cifra ou decifra e calcula a marca de 16 bytes; decifrar so entrega o texto se a marca confere (cy_aead_open). iv de 12 bytes e o normal */
static void cy_gcm(const uint8_t *key, int kn, int hw, const uint8_t *iv, size_t ivn, const uint8_t *aad, size_t an, const uint8_t *in, size_t n, uint8_t *out, uint8_t *tag, int dec) {
    CyAes a; uint8_t z[16] = {0}, j[16] = {0}, c[16], ks[16], ln[16]; cy_aes_init(&a, key, kn, hw); cy_aes_enc(&a, z, z);
    CyGhash g = { cy_r64be(z), cy_r64be(z + 8), 0, 0 };
    if (ivn == 12) { memcpy(j, iv, 12); j[15] = 1; }
    else { CyGhash y = g; cy_ghash(&y, iv, ivn); memset(ln, 0, 8); cy_w64be(ln + 8, (uint64_t)ivn * 8); cy_ghash(&y, ln, 16); cy_w64be(j, y.y1); cy_w64be(j + 8, y.y0); }
    cy_ghash(&g, aad, an);
    if (dec) cy_ghash(&g, in, n);
    memcpy(c, j, 16);
    for (size_t i = 0; i < n; i += 16) {
        cy_w32be(c + 12, cy_r32be(c + 12) + 1); cy_aes_enc(&a, c, ks);
        for (size_t k = i; k < n && k < i + 16; k++) out[k] = in[k] ^ ks[k - i];
    }
    if (!dec) cy_ghash(&g, out, n);
    cy_w64be(ln, (uint64_t)an * 8); cy_w64be(ln + 8, (uint64_t)n * 8); cy_ghash(&g, ln, 16);
    cy_w64be(tag, g.y1); cy_w64be(tag + 8, g.y0); cy_aes_enc(&a, j, ks);
    for (int i = 0; i < 16; i++) tag[i] ^= ks[i];
    cy_wipe(&a, sizeof a); cy_wipe(&g, sizeof g); cy_wipe(ks, 16); cy_wipe(z, 16);
}
/* HChaCha20: chave nova a partir de 16 bytes do nonce (XChaCha20) */
static void cy_hchacha(const uint8_t *key, const uint8_t *n16, uint8_t *out) {
    uint32_t x[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 };
    for (int i = 0; i < 8; i++) x[4 + i] = cy_r32le(key + 4 * i);
    for (int i = 0; i < 4; i++) x[12 + i] = cy_r32le(n16 + 4 * i);
    for (int r = 0; r < 10; r++) {
        CY_QR(x[0], x[4], x[8], x[12]) CY_QR(x[1], x[5], x[9], x[13]) CY_QR(x[2], x[6], x[10], x[14]) CY_QR(x[3], x[7], x[11], x[15])
        CY_QR(x[0], x[5], x[10], x[15]) CY_QR(x[1], x[6], x[11], x[12]) CY_QR(x[2], x[7], x[8], x[13]) CY_QR(x[3], x[4], x[9], x[14])
    }
    for (int i = 0; i < 4; i++) { cy_w32le(out + 4 * i, x[i]); cy_w32le(out + 16 + 4 * i, x[12 + i]); }
    cy_wipe(x, sizeof x);
}
static void cy_chacha(const uint8_t *key, uint32_t ctr, const uint8_t *nonce, const uint8_t *in, size_t n, uint8_t *out) {
    uint32_t s[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 }, x[16]; uint8_t ks[64];
    for (int i = 0; i < 8; i++) s[4 + i] = cy_r32le(key + 4 * i);
    s[12] = ctr; for (int i = 0; i < 3; i++) s[13 + i] = cy_r32le(nonce + 4 * i);
    for (size_t o = 0; o < n; o += 64, s[12]++) {
        memcpy(x, s, 64);
        for (int r = 0; r < 10; r++) {
            CY_QR(x[0], x[4], x[8], x[12]) CY_QR(x[1], x[5], x[9], x[13]) CY_QR(x[2], x[6], x[10], x[14]) CY_QR(x[3], x[7], x[11], x[15])
            CY_QR(x[0], x[5], x[10], x[15]) CY_QR(x[1], x[6], x[11], x[12]) CY_QR(x[2], x[7], x[8], x[13]) CY_QR(x[3], x[4], x[9], x[14])
        }
        for (int i = 0; i < 16; i++) cy_w32le(ks + 4 * i, x[i] + s[i]);
        for (size_t k = o; k < n && k < o + 64; k++) out[k] = in[k] ^ ks[k - o];
    }
    cy_wipe(s, sizeof s); cy_wipe(x, sizeof x); cy_wipe(ks, 64);
}
typedef struct { uint64_t r0, r1, h0, h1, h2; uint8_t s[16]; } CyPoly;
static void cy_poly_init(CyPoly *p, const uint8_t *k) { p->r0 = cy_r64le(k) & 0x0ffffffc0fffffffull; p->r1 = cy_r64le(k + 8) & 0x0ffffffc0ffffffcull; p->h0 = p->h1 = p->h2 = 0; memcpy(p->s, k + 16, 16); }
static void cy_poly_add(CyPoly *p, const uint8_t *d, size_t n, int pad) {      /* pad 1: blocos sempre de 16 com zeros (AEAD); 0: o ultimo leva o bit 1 logo depois */
    while (n) {
        uint8_t b[16] = {0}; const size_t k = n < 16 ? n : 16; memcpy(b, d, k); d += k; n -= k;
        uint64_t hi = 1; if (k < 16 && !pad) { b[k] = 1; hi = 0; }
        CyU128 t = (CyU128)p->h0 + cy_r64le(b); const uint64_t a0 = (uint64_t)t; t = (CyU128)p->h1 + cy_r64le(b + 8) + (uint64_t)(t >> 64); const uint64_t a1 = (uint64_t)t, a2 = p->h2 + hi + (uint64_t)(t >> 64);
        const CyU128 m0 = (CyU128)a0 * p->r0, m1 = (CyU128)a0 * p->r1, m2 = (CyU128)a1 * p->r0, m3 = (CyU128)a1 * p->r1; const uint64_t n0 = a2 * p->r0, n1 = a2 * p->r1;
        t = (m0 >> 64) + (uint64_t)m1 + (uint64_t)m2; const uint64_t d0 = (uint64_t)m0, d1 = (uint64_t)t;
        t = (t >> 64) + (m1 >> 64) + (m2 >> 64) + (uint64_t)m3 + n0; const uint64_t d2 = (uint64_t)t, d3 = (uint64_t)(t >> 64) + (uint64_t)(m3 >> 64) + n1;
        /* 2^130 = 5: a parte acima do bit 130 volta multiplicada por 5 (c * 4 + c) */
        const uint64_t c0 = d2 & ~3ull; t = (CyU128)d0 + c0; p->h0 = (uint64_t)t; t = (CyU128)d1 + d3 + (uint64_t)(t >> 64); p->h1 = (uint64_t)t; p->h2 = (d2 & 3) + (uint64_t)(t >> 64);
        const uint64_t e0 = d2 >> 2 | d3 << 62, e1 = d3 >> 2;
        t = (CyU128)p->h0 + e0; p->h0 = (uint64_t)t; t = (CyU128)p->h1 + e1 + (uint64_t)(t >> 64); p->h1 = (uint64_t)t; p->h2 += (uint64_t)(t >> 64);
    }
}
static void cy_poly_end(CyPoly *p, uint8_t *tag) {
    CyU128 t = (CyU128)p->h0 + (p->h2 >> 2) * 5; p->h0 = (uint64_t)t; t = (CyU128)p->h1 + (uint64_t)(t >> 64); p->h1 = (uint64_t)t; p->h2 = (p->h2 & 3) + (uint64_t)(t >> 64);
    t = (CyU128)p->h0 + 5; const uint64_t g0 = (uint64_t)t; t = (CyU128)p->h1 + (uint64_t)(t >> 64); const uint64_t g1 = (uint64_t)t, m = 0 - ((p->h2 + (uint64_t)(t >> 64)) >> 2 & 1);
    const uint64_t a = (p->h0 & ~m) | (g0 & m), b = (p->h1 & ~m) | (g1 & m);
    t = (CyU128)a + cy_r64le(p->s); cy_w64le(tag, (uint64_t)t); cy_w64le(tag + 8, b + cy_r64le(p->s + 8) + (uint64_t)(t >> 64));
    cy_wipe(p, sizeof *p);
}
static void cy_ccp(const uint8_t *key, const uint8_t *nonce, const uint8_t *aad, size_t an, const uint8_t *in, size_t n, uint8_t *out, uint8_t *tag, int dec) {
    uint8_t pk[64] = {0}, ln[16]; CyPoly p; cy_chacha(key, 0, nonce, pk, 64, pk); cy_poly_init(&p, pk);
    cy_poly_add(&p, aad, an, 1);
    if (dec) cy_poly_add(&p, in, n, 1);
    cy_chacha(key, 1, nonce, in, n, out);
    if (!dec) cy_poly_add(&p, out, n, 1);
    cy_w64le(ln, an); cy_w64le(ln + 8, n); cy_poly_add(&p, ln, 16, 1); cy_poly_end(&p, tag); cy_wipe(pk, 64);
}
