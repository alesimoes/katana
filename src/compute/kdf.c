/* ---------- compute: HMAC (RFC 2104) e derivacao de chaves: HKDF (RFC 5869), PBKDF2 e scrypt (RFC 8018, 7914), Argon2 (RFC 9106) ---------- */
typedef struct { CyHash in, out; } CyHmac;
static void cy_hmac_init(CyHmac *m, int alg, const uint8_t *key, size_t n) {
    uint8_t k[200] = {0}, x[200]; const int B = CY_HASH[alg].block;
    if (n > (size_t)B) cy_hash(alg, key, n, k); else if (n) memcpy(k, key, n);
    for (int i = 0; i < B; i++) x[i] = k[i] ^ 0x36;
    cy_hash_init(&m->in, alg); cy_hash_add(&m->in, x, (size_t)B);
    for (int i = 0; i < B; i++) x[i] = k[i] ^ 0x5c;
    cy_hash_init(&m->out, alg); cy_hash_add(&m->out, x, (size_t)B);
    cy_wipe(k, sizeof k); cy_wipe(x, sizeof x);
}
static int cy_hmac_end(CyHmac *m, uint8_t *mac) { uint8_t t[CY_HMAX]; const int n = cy_hash_end(&m->in, t); cy_hash_add(&m->out, t, (size_t)n); return cy_hash_end(&m->out, mac); }
static int cy_hmac(int alg, const uint8_t *key, size_t kn, const void *p, size_t n, uint8_t *mac) { CyHmac m; cy_hmac_init(&m, alg, key, kn); cy_hash_add(&m.in, p, n); return cy_hmac_end(&m, mac); }

static int cy_hkdf_expand(int alg, const uint8_t *prk, const uint8_t *info, size_t in, uint8_t *out, size_t len) {      /* prk do tamanho do resumo */
    uint8_t t[CY_HMAX]; const size_t H = (size_t)CY_HASH[alg].out;
    if (len > 255 * H) return 0;
    uint8_t c = 0;
    for (size_t o = 0; o < len; ) {
        CyHmac m; cy_hmac_init(&m, alg, prk, H);
        if (c) cy_hash_add(&m.in, t, H);
        cy_hash_add(&m.in, info, in); c++; cy_hash_add(&m.in, &c, 1); cy_hmac_end(&m, t);
        const size_t k = len - o < H ? len - o : H; memcpy(out + o, t, k); o += k;
    }
    cy_wipe(t, sizeof t);
    return 1;
}
static int cy_hkdf(int alg, const uint8_t *ikm, size_t n, const uint8_t *salt, size_t sn, const uint8_t *info, size_t in, uint8_t *out, size_t len) {
    uint8_t prk[CY_HMAX]; cy_hmac(alg, salt, sn, ikm, n, prk);
    const int ok = cy_hkdf_expand(alg, prk, info, in, out, len); cy_wipe(prk, sizeof prk); return ok;
}
static void cy_pbkdf2(int alg, const uint8_t *pw, size_t n, const uint8_t *salt, size_t sn, uint64_t it, uint8_t *out, size_t len) {
    CyHmac base, m; cy_hmac_init(&base, alg, pw, n);      /* os dois blocos da chave ja digeridos: copia em vez de refazer */
    uint8_t u[CY_HMAX], t[CY_HMAX], be[4]; const size_t H = (size_t)CY_HASH[alg].out; uint32_t b = 0;
    for (size_t o = 0; o < len; ) {
        cy_w32be(be, ++b); m = base; cy_hash_add(&m.in, salt, sn); cy_hash_add(&m.in, be, 4); cy_hmac_end(&m, u); memcpy(t, u, H);
        for (uint64_t i = 1; i < it; i++) { m = base; cy_hash_add(&m.in, u, H); cy_hmac_end(&m, u); for (size_t j = 0; j < H; j++) t[j] ^= u[j]; }
        const size_t k = len - o < H ? len - o : H; memcpy(out + o, t, k); o += k;
    }
    cy_wipe(&base, sizeof base); cy_wipe(u, sizeof u); cy_wipe(t, sizeof t);
}
#define CY_QR(a, b, c, d) a += b; d = cy_rol32(d ^ a, 16); c += d; b = cy_rol32(b ^ c, 12); a += b; d = cy_rol32(d ^ a, 8); c += d; b = cy_rol32(b ^ c, 7);
static void cy_salsa8(uint32_t *b) {
    uint32_t x[16]; memcpy(x, b, 64);
#define CY_SQ(a, b, c, d) x[b] ^= cy_rol32(x[a] + x[d], 7); x[c] ^= cy_rol32(x[b] + x[a], 9); x[d] ^= cy_rol32(x[c] + x[b], 13); x[a] ^= cy_rol32(x[d] + x[c], 18);
    for (int i = 0; i < 4; i++) {
        CY_SQ(0, 4, 8, 12) CY_SQ(5, 9, 13, 1) CY_SQ(10, 14, 2, 6) CY_SQ(15, 3, 7, 11)
        CY_SQ(0, 1, 2, 3) CY_SQ(5, 6, 7, 4) CY_SQ(10, 11, 8, 9) CY_SQ(15, 12, 13, 14)
    }
#undef CY_SQ
    for (int i = 0; i < 16; i++) b[i] += x[i];
}
static void cy_blockmix(uint32_t *b, uint32_t *t, int r) {
    uint32_t x[16]; memcpy(x, b + (2 * r - 1) * 16, 64);
    for (int i = 0; i < 2 * r; i++) { for (int j = 0; j < 16; j++) x[j] ^= b[i * 16 + j]; cy_salsa8(x); memcpy(t + (i / 2 + (i & 1) * r) * 16, x, 64); }
    memcpy(b, t, (size_t)r * 128);
}
/* n potencia de dois; o acesso a memoria depende da senha (e assim no padrao) */
static int cy_scrypt(const uint8_t *pw, size_t pn, const uint8_t *salt, size_t sn, uint64_t n, int r, int p, uint8_t *out, size_t len) {
    const size_t W = (size_t)r * 32, L = W * 4;
    uint8_t *B = malloc(L * (size_t)p); uint32_t *V = malloc(L * n), *X = malloc(L * 2);
    const int ok = B && V && X;
    if (ok) {
        cy_pbkdf2(CYH_SHA256, pw, pn, salt, sn, 1, B, L * (size_t)p);
        for (int q = 0; q < p; q++) {
            uint8_t *b = B + L * (size_t)q;
            for (size_t i = 0; i < W; i++) X[i] = cy_r32le(b + 4 * i);
            for (uint64_t i = 0; i < n; i++) { memcpy(V + W * i, X, L); cy_blockmix(X, X + W, r); }
            for (uint64_t i = 0; i < n; i++) { const uint32_t *v = V + W * (X[W - 16] & (n - 1)); for (size_t k = 0; k < W; k++) X[k] ^= v[k]; cy_blockmix(X, X + W, r); }
            for (size_t i = 0; i < W; i++) cy_w32le(b + 4 * i, X[i]);
        }
        cy_pbkdf2(CYH_SHA256, pw, pn, B, L * (size_t)p, 1, out, len);
    }
    if (B) cy_wipe(B, L * (size_t)p);
    if (V) cy_wipe(V, L * n);
    if (X) cy_wipe(X, L * 2);
    free(B); free(V); free(X);
    return ok;
}
/* ---- Argon2 versao 0x13; tipo 0 = d, 1 = i, 2 = id. As faixas rodam em sequencia (o resultado e o mesmo) ---- */
typedef struct { const uint8_t *p; size_t n; } CyStr;
static void cy_a2_h(const CyStr *in, int k, uint8_t *out, size_t len) {      /* H' */
    CyHash c; uint8_t v[64], le[4]; cy_w32le(le, (uint32_t)len);
    cy_hash_init_k(&c, CYH_BLAKE2B, len < 64 ? (int)len : 64, NULL, 0); cy_hash_add(&c, le, 4);
    for (int i = 0; i < k; i++) cy_hash_add(&c, in[i].p, in[i].n);
    if (len <= 64) { cy_hash_end(&c, out); return; }
    cy_hash_end(&c, v);
    while (len > 64) {
        memcpy(out, v, 32); out += 32; len -= 32;
        cy_hash_init_k(&c, CYH_BLAKE2B, len > 64 ? 64 : (int)len, NULL, 0); cy_hash_add(&c, v, 64); cy_hash_end(&c, v);
    }
    memcpy(out, v, len); cy_wipe(v, 64);
}
static void cy_a2_p(uint64_t **v) {
    for (int g = 0; g < 8; g++) {
        uint64_t *a = v[CY_MIX[g][0]], *b = v[CY_MIX[g][1]], *c = v[CY_MIX[g][2]], *d = v[CY_MIX[g][3]];
#define CY_M(x, y) (x) + (y) + 2 * (uint64_t)(uint32_t)(x) * (uint32_t)(y)
        *a = CY_M(*a, *b); *d = cy_ror64(*d ^ *a, 32); *c = CY_M(*c, *d); *b = cy_ror64(*b ^ *c, 24);
        *a = CY_M(*a, *b); *d = cy_ror64(*d ^ *a, 16); *c = CY_M(*c, *d); *b = cy_ror64(*b ^ *c, 63);
#undef CY_M
    }
}
static void cy_a2_g(uint64_t *o, const uint64_t *x, const uint64_t *y, int with) {      /* with: soma (xor) ao que ja estava em o */
    uint64_t r[128], z[128], *v[16];
    for (int i = 0; i < 128; i++) z[i] = r[i] = x[i] ^ y[i];
    for (int i = 0; i < 8; i++) { for (int j = 0; j < 16; j++) v[j] = z + 16 * i + j; cy_a2_p(v); }
    for (int i = 0; i < 8; i++) { for (int j = 0; j < 16; j++) v[j] = z + 2 * i + 16 * (j / 2) + j % 2; cy_a2_p(v); }
    for (int i = 0; i < 128; i++) o[i] = (with ? o[i] : 0) ^ r[i] ^ z[i];
}
static int cy_argon2(int type, const uint8_t *pw, size_t pn, const uint8_t *salt, size_t sn, const uint8_t *key, size_t kn, const uint8_t *ad, size_t an,
                     uint32_t t, uint32_t mkib, uint32_t lanes, uint8_t *out, size_t len) {
    if (!t || !lanes || mkib < 8 * lanes || len < 4 || sn < 8) return 0;
    const uint32_t seg = mkib / (4 * lanes), q = seg * 4, blocks = q * lanes;
    uint64_t *M = malloc((size_t)blocks * 1024); if (!M) return 0;
    uint8_t h[72], le[4], bb[1024]; CyHash c; cy_hash_init(&c, CYH_BLAKE2B);
    const uint32_t hd[6] = { lanes, (uint32_t)len, mkib, t, 0x13, (uint32_t)type };
    for (int i = 0; i < 6; i++) { cy_w32le(le, hd[i]); cy_hash_add(&c, le, 4); }
    const CyStr fs[4] = { {pw, pn}, {salt, sn}, {key, kn}, {ad, an} };
    for (int i = 0; i < 4; i++) { cy_w32le(le, (uint32_t)fs[i].n); cy_hash_add(&c, le, 4); cy_hash_add(&c, fs[i].p, fs[i].n); }
    cy_hash_end(&c, h);
    for (uint32_t l = 0; l < lanes; l++) for (uint32_t j = 0; j < 2; j++) {
        cy_w32le(h + 64, j); cy_w32le(h + 68, l); const CyStr s = { h, 72 }; cy_a2_h(&s, 1, bb, 1024);
        for (int k = 0; k < 128; k++) M[((size_t)l * q + j) * 128 + (size_t)k] = cy_r64le(bb + 8 * k);
    }
    for (uint32_t pass = 0; pass < t; pass++) for (uint32_t s = 0; s < 4; s++) for (uint32_t l = 0; l < lanes; l++) {
        uint64_t zero[128] = {0}, in[128] = {0}, ad2[128];
        const int indep = type == 1 || (type == 2 && !pass && s < 2);      /* enderecos que nao dependem da senha */
        in[0] = pass; in[1] = l; in[2] = s; in[3] = blocks; in[4] = t; in[5] = (uint64_t)type;
        for (uint32_t i = 0; i < seg; i++) {
            if (indep && (i & 127) == 0) { in[6]++; cy_a2_g(ad2, zero, in, 0); cy_a2_g(ad2, zero, ad2, 0); }
            if (!pass && !s && i < 2) continue;
            const uint32_t cur = s * seg + i, pv = cur ? cur - 1 : q - 1;
            const uint64_t *P = M + ((size_t)l * q + pv) * 128, J = indep ? ad2[i & 127] : P[0];
            uint32_t rl = (uint32_t)(J >> 32) % lanes; if (!pass && !s) rl = l;
            uint32_t area = pass ? q - seg : s * seg;      /* quantos blocos podem ser citados */
            if (rl == l) area += i - 1; else if (!i) area--;
            const uint64_t x = (J & 0xFFFFFFFF) * (J & 0xFFFFFFFF) >> 32, rel = area - 1 - (area * x >> 32);
            const uint32_t ref = (uint32_t)(((pass ? (uint64_t)(s + 1) * seg : 0) + rel) % q);
            cy_a2_g(M + ((size_t)l * q + cur) * 128, P, M + ((size_t)rl * q + ref) * 128, pass > 0);
        }
    }
    uint64_t *f = M + ((size_t)q - 1) * 128;
    for (uint32_t l = 1; l < lanes; l++) for (int k = 0; k < 128; k++) f[k] ^= M[((size_t)l * q + q - 1) * 128 + (size_t)k];
    for (int k = 0; k < 128; k++) cy_w64le(bb + 8 * k, f[k]);
    const CyStr fb = { bb, 1024 }; cy_a2_h(&fb, 1, out, len);
    cy_wipe(M, (size_t)blocks * 1024); free(M); cy_wipe(bb, sizeof bb); cy_wipe(h, sizeof h);
    return 1;
}
