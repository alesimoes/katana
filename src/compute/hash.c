/* ---------- compute: resumos (hashes) ----------
 * MD5 (RFC 1321), SHA-1, SHA-2 (FIPS 180-4), SHA-3 e SHAKE (FIPS 202), BLAKE2b/2s (RFC 7693). MD5 e SHA-1 estao quebrados: so para conferir
 * arquivos antigos. E a UNICA implementacao de cada resumo no katana: engine/shards.c, agent/devtools.c, auth/prim.c, pq_hash.c, chain_base.c e
 * adv_base.c so dao nomes proprios a estas funcoes. Por isso cybase.c, hash.c e kdf.c entram em katana.c antes de engine/shards.c. */
enum { CYH_MD5, CYH_SHA1, CYH_SHA224, CYH_SHA256, CYH_SHA384, CYH_SHA512, CYH_SHA512_224, CYH_SHA512_256, CYH_SHA3_224, CYH_SHA3_256, CYH_SHA3_384, CYH_SHA3_512, CYH_SHAKE128, CYH_SHAKE256, CYH_BLAKE2B, CYH_BLAKE2S, CYH_N };
static const struct { const char *name; int out, block, weak; } CY_HASH[CYH_N] = {
    {"md5", 16, 64, 1}, {"sha1", 20, 64, 1}, {"sha224", 28, 64, 0}, {"sha256", 32, 64, 0}, {"sha384", 48, 128, 0}, {"sha512", 64, 128, 0}, {"sha512-224", 28, 128, 0}, {"sha512-256", 32, 128, 0},
    {"sha3-224", 28, 144, 0}, {"sha3-256", 32, 136, 0}, {"sha3-384", 48, 104, 0}, {"sha3-512", 64, 72, 0}, {"shake128", 32, 168, 0}, {"shake256", 64, 136, 0},
    {"blake2b", 64, 128, 0}, {"blake2s", 32, 64, 0} };
#define CY_HMAX 64
/* esponja do Keccak: rate em bytes; ds = byte de dominio (0x06 SHA-3, 0x1F SHAKE, 0x01 o Keccak original das redes de conta) */
typedef struct { uint64_t s[25]; unsigned rate, pos; uint8_t ds; int squeezing; } CySponge;
typedef struct { int alg, out; uint64_t n; size_t bl; uint8_t b[128]; union { uint32_t w[8]; uint64_t q[8]; CySponge k; } h; } CyHash;

static void cy_md5_block(uint32_t *h, const uint8_t *p) {
    static const uint8_t S[16] = {7,12,17,22, 5,9,14,20, 4,11,16,23, 6,10,15,21};
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f; int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; } else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; } else { f = c ^ (b | ~d); g = 7 * i & 15; }
        const uint32_t t = d; d = c; c = b; b += cy_rol32(a + f + CY_KMD5[i] + cy_r32le(p + 4 * g), S[i / 16 * 4 + i % 4]); a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}
static void cy_sha1_block(uint32_t *h, const uint8_t *p) {
    uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) w[i] = i < 16 ? cy_r32be(p + 4 * i) : cy_rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    for (int i = 0; i < 80; i++) {
        const uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 || i >= 60 ? b ^ c ^ d : (b & c) | (b & d) | (c & d);
        const uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6, t = cy_rol32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = cy_rol32(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}
static void cy_sha256_block(uint32_t *s, const uint8_t *p) {      /* a tabela do SHA-256 sao os 32 bits altos da do SHA-512 */
    uint32_t w[64], a = s[0], b = s[1], c = s[2], d = s[3], e = s[4], f = s[5], g = s[6], h = s[7];
    for (int i = 0; i < 16; i++) w[i] = cy_r32be(p + 4 * i);
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + w[i - 7] + (cy_ror32(w[i - 15], 7) ^ cy_ror32(w[i - 15], 18) ^ w[i - 15] >> 3) + (cy_ror32(w[i - 2], 17) ^ cy_ror32(w[i - 2], 19) ^ w[i - 2] >> 10);
    for (int i = 0; i < 64; i++) {
        const uint32_t t1 = h + (cy_ror32(e, 6) ^ cy_ror32(e, 11) ^ cy_ror32(e, 25)) + ((e & f) ^ (~e & g)) + (uint32_t)(CY_K512[i] >> 32) + w[i];
        const uint32_t t2 = (cy_ror32(a, 2) ^ cy_ror32(a, 13) ^ cy_ror32(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s[0] += a; s[1] += b; s[2] += c; s[3] += d; s[4] += e; s[5] += f; s[6] += g; s[7] += h;
}
static void cy_sha512_block(uint64_t *h, const uint8_t *p) {
    uint64_t w[80], v[8];
    for (int i = 0; i < 16; i++) w[i] = cy_r64be(p + 8 * i);
    for (int i = 16; i < 80; i++) w[i] = w[i - 16] + w[i - 7] + (cy_ror64(w[i - 15], 1) ^ cy_ror64(w[i - 15], 8) ^ w[i - 15] >> 7) + (cy_ror64(w[i - 2], 19) ^ cy_ror64(w[i - 2], 61) ^ w[i - 2] >> 6);
    memcpy(v, h, 64);
    for (int i = 0; i < 80; i++) {
        const uint64_t t1 = v[7] + (cy_ror64(v[4], 14) ^ cy_ror64(v[4], 18) ^ cy_ror64(v[4], 41)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + CY_K512[i] + w[i];
        const uint64_t t2 = (cy_ror64(v[0], 28) ^ cy_ror64(v[0], 34) ^ cy_ror64(v[0], 39)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        memmove(v + 1, v, 56); v[4] += t1; v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
    cy_wipe(w, sizeof w);
}
static void cy_keccak(uint64_t *a) {
    static const uint8_t rot[24] = {1,3,6,10,15,21,28,36,45,55,2,14,27,41,56,8,25,43,62,18,39,61,20,44}, pi[24] = {10,7,11,17,18,3,5,16,8,21,24,4,15,23,19,13,12,2,20,14,22,9,6,1};
    for (int r = 0; r < 24; r++) {
        uint64_t c[5], t;
        for (int x = 0; x < 5; x++) c[x] = a[x] ^ a[x + 5] ^ a[x + 10] ^ a[x + 15] ^ a[x + 20];
        for (int x = 0; x < 5; x++) { t = c[(x + 4) % 5] ^ cy_ror64(c[(x + 1) % 5], 63); for (int y = 0; y < 25; y += 5) a[y + x] ^= t; }
        t = a[1]; for (int i = 0; i < 24; i++) { const uint64_t u = a[pi[i]]; a[pi[i]] = cy_ror64(t, 64 - rot[i]); t = u; }
        for (int y = 0; y < 25; y += 5) { memcpy(c, a + y, 40); for (int x = 0; x < 5; x++) a[y + x] = c[x] ^ (~c[(x + 1) % 5] & c[(x + 2) % 5]); }
        a[0] ^= CY_KRC[r];
    }
}
static void cy_sponge_init(CySponge *x, unsigned rate, uint8_t ds) { memset(x, 0, sizeof *x); x->rate = rate; x->ds = ds; }
static void cy_sponge_absorb(CySponge *x, const void *data, size_t n) {
    const uint8_t *p = data;
    while (n) {
        if (!x->pos && n >= x->rate) { for (unsigned i = 0; i < x->rate / 8; i++) x->s[i] ^= cy_r64le(p + 8 * i); cy_keccak(x->s); p += x->rate; n -= x->rate; continue; }
        x->s[x->pos >> 3] ^= (uint64_t)*p++ << 8 * (x->pos & 7); n--;
        if (++x->pos == x->rate) { cy_keccak(x->s); x->pos = 0; }
    }
}
static void cy_sponge_squeeze(CySponge *x, uint8_t *out, size_t n) {      /* a primeira chamada fecha a entrada; as seguintes continuam a saida */
    if (!x->squeezing) {
        x->s[x->pos >> 3] ^= (uint64_t)x->ds << 8 * (x->pos & 7); x->s[(x->rate - 1) >> 3] ^= 0x80ull << 8 * ((x->rate - 1) & 7);
        cy_keccak(x->s); x->pos = 0; x->squeezing = 1;
    }
    for (size_t i = 0; i < n; i++) {
        if (x->pos == x->rate) { cy_keccak(x->s); x->pos = 0; }
        out[i] = (uint8_t)(x->s[x->pos >> 3] >> 8 * (x->pos & 7)); x->pos++;
    }
}
static const uint8_t CY_SIGMA[10][16] = {
    {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15}, {14,10,4,8,9,15,13,6,1,12,0,2,11,7,5,3}, {11,8,12,0,5,2,15,13,10,14,3,6,7,1,9,4}, {7,9,3,1,13,12,11,14,2,6,5,10,4,0,15,8},
    {9,0,5,7,2,4,10,15,14,1,11,12,6,8,3,13}, {2,12,6,10,0,11,8,3,4,13,7,5,15,14,1,9}, {12,5,1,15,14,13,4,10,0,7,6,3,9,2,8,11}, {13,11,7,14,12,1,3,9,5,0,15,4,8,6,2,10},
    {6,15,14,9,11,3,0,8,12,2,13,7,1,4,10,5}, {10,2,8,4,7,6,1,5,15,11,9,14,3,12,13,0} };
static const uint8_t CY_MIX[8][4] = {{0,4,8,12},{1,5,9,13},{2,6,10,14},{3,7,11,15},{0,5,10,15},{1,6,11,12},{2,7,8,13},{3,4,9,14}};
#define CY_B2(T, V, M, ROR, R1, R2, R3, R4, ROUNDS) \
    for (int r = 0; r < ROUNDS; r++) for (int g = 0; g < 8; g++) { \
        T *a = &V[CY_MIX[g][0]], *b = &V[CY_MIX[g][1]], *c = &V[CY_MIX[g][2]], *d = &V[CY_MIX[g][3]]; const uint8_t *s = CY_SIGMA[r % 10]; \
        *a += *b + M[s[2 * g]]; *d = ROR(*d ^ *a, R1); *c += *d; *b = ROR(*b ^ *c, R2); *a += *b + M[s[2 * g + 1]]; *d = ROR(*d ^ *a, R3); *c += *d; *b = ROR(*b ^ *c, R4); }
static void cy_b2b_block(uint64_t *h, const uint8_t *p, uint64_t t, int last) {
    uint64_t v[16], m[16];
    for (int i = 0; i < 16; i++) m[i] = cy_r64le(p + 8 * i);
    memcpy(v, h, 64); memcpy(v + 8, CY_IV512, 64); v[12] ^= t; if (last) v[14] = ~v[14];
    CY_B2(uint64_t, v, m, cy_ror64, 32, 24, 16, 63, 12)
    for (int i = 0; i < 8; i++) h[i] ^= v[i] ^ v[i + 8];
}
static void cy_b2s_block(uint32_t *h, const uint8_t *p, uint64_t t, int last) {
    uint32_t v[16], m[16];
    for (int i = 0; i < 16; i++) m[i] = cy_r32le(p + 4 * i);
    memcpy(v, h, 32); memcpy(v + 8, CY_IV256, 32); v[12] ^= (uint32_t)t; v[13] ^= (uint32_t)(t >> 32); if (last) v[14] = ~v[14];
    CY_B2(uint32_t, v, m, cy_ror32, 16, 12, 8, 7, 10)
    for (int i = 0; i < 8; i++) h[i] ^= v[i] ^ v[i + 8];
}
static int cy_hash_find(const char *s) {
    char t[24]; size_t n = 0; for (; *s && n < sizeof t - 1; s++) t[n++] = (char)tolower((unsigned char)*s);
    t[n] = 0;
    if (!strncmp(t, "sha-", 4)) memmove(t + 3, t + 4, strlen(t + 4) + 1);
    for (char *q = t; *q; q++) if (*q == '/' || *q == '_') *q = '-';
    if (!strcmp(t, "sha2-256")) return CYH_SHA256;
    if (!strcmp(t, "sha2-512")) return CYH_SHA512;
    for (int i = 0; i < CYH_N; i++) if (!strcmp(t, CY_HASH[i].name)) return i;
    return -1;
}
/* out: 0 = tamanho padrao; outro valor vale so para SHAKE e BLAKE2. klen: chave do BLAKE2 */
static void cy_hash_init_k(CyHash *c, int alg, int out, const uint8_t *key, size_t klen) {
    static const uint32_t I1[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    memset(c, 0, sizeof *c); c->alg = alg; c->out = out ? out : CY_HASH[alg].out;
    switch (alg) {
    case CYH_MD5: case CYH_SHA1: memcpy(c->h.w, I1, 20); break;
    case CYH_SHA224: memcpy(c->h.w, CY_IV224, 32); break;
    case CYH_SHA256: memcpy(c->h.w, CY_IV256, 32); break;
    case CYH_SHA384: memcpy(c->h.q, CY_IV384, 64); break;
    case CYH_SHA512: memcpy(c->h.q, CY_IV512, 64); break;
    case CYH_SHA512_224: case CYH_SHA512_256: {      /* FIPS 180-4, 5.3.6: o proprio SHA-512 com o inicio mascarado gera o inicio */
        CyHash g; cy_hash_init_k(&g, CYH_SHA512, 0, NULL, 0); for (int i = 0; i < 8; i++) g.h.q[i] ^= 0xa5a5a5a5a5a5a5a5ull;
        uint8_t b[128] = "SHA-512/256"; if (alg == CYH_SHA512_224) memcpy(b + 8, "224", 3); b[11] = 0x80; b[127] = 88; cy_sha512_block(g.h.q, b); memcpy(c->h.q, g.h.q, 64); break; }
    case CYH_BLAKE2B: memcpy(c->h.q, CY_IV512, 64); c->h.q[0] ^= 0x01010000u ^ (uint64_t)klen << 8 ^ (uint64_t)c->out; break;
    case CYH_BLAKE2S: memcpy(c->h.w, CY_IV256, 32); c->h.w[0] ^= 0x01010000u ^ (uint32_t)klen << 8 ^ (uint32_t)c->out; break;
    default: cy_sponge_init(&c->h.k, (unsigned)CY_HASH[alg].block, alg >= CYH_SHAKE128 ? 0x1F : 6);
    }
    if (klen) { memcpy(c->b, key, klen); c->bl = (size_t)CY_HASH[alg].block; }
}
static void cy_hash_init(CyHash *c, int alg) { cy_hash_init_k(c, alg, 0, NULL, 0); }
static void cy_hash_block(CyHash *c, const uint8_t *p, int last) {
    switch (c->alg) {
    case CYH_MD5: cy_md5_block(c->h.w, p); break;
    case CYH_SHA1: cy_sha1_block(c->h.w, p); break;
    case CYH_SHA224: case CYH_SHA256: cy_sha256_block(c->h.w, p); break;
    case CYH_BLAKE2B: cy_b2b_block(c->h.q, p, c->n, last); break;
    case CYH_BLAKE2S: cy_b2s_block(c->h.w, p, c->n, last); break;
    default: cy_sha512_block(c->h.q, p);
    }
}
static void cy_hash_add(CyHash *c, const void *data, size_t n) {
    const uint8_t *p = data; const size_t B = (size_t)CY_HASH[c->alg].block; const int b2 = c->alg >= CYH_BLAKE2B;
    if (c->alg >= CYH_SHA3_224 && !b2) { cy_sponge_absorb(&c->h.k, p, n); return; }
    while (n) {
        if (b2 && c->bl == B) { c->n += B; cy_hash_block(c, c->b, 0); c->bl = 0; }      /* BLAKE2: o ultimo bloco cheio espera o fim */
        if (!c->bl && n > B) { do { c->n += B; cy_hash_block(c, p, 0); p += B; n -= B; } while (n > B); continue; }
        size_t k = B - c->bl; if (k > n) k = n;
        memcpy(c->b + c->bl, p, k); c->bl += k; p += k; n -= k;
        if (!b2 && c->bl == B) { c->n += B; cy_hash_block(c, c->b, 0); c->bl = 0; }
    }
}
static int cy_hash_end(CyHash *c, uint8_t *out) {      /* escreve c->out bytes e apaga o estado */
    const size_t B = (size_t)CY_HASH[c->alg].block; const int a = c->alg, n = c->out; const uint64_t bits = (c->n + c->bl) * 8;
    if (a >= CYH_SHA3_224 && a <= CYH_SHAKE256) { cy_sponge_squeeze(&c->h.k, out, (size_t)n); cy_wipe(c, sizeof *c); return n; }
    if (a >= CYH_BLAKE2B) { c->n += c->bl; memset(c->b + c->bl, 0, B - c->bl); cy_hash_block(c, c->b, 1); }
    else {
        const size_t L = B / 8;      /* campo do tamanho: 8 ou 16 bytes */
        c->b[c->bl++] = 0x80;
        if (c->bl > B - L) { memset(c->b + c->bl, 0, B - c->bl); cy_hash_block(c, c->b, 0); c->bl = 0; }
        memset(c->b + c->bl, 0, B - c->bl);
        if (a == CYH_MD5) cy_w64le(c->b + 56, bits); else cy_w64be(c->b + B - 8, bits);
        cy_hash_block(c, c->b, 1);
    }
    for (int i = 0; i < n; i++) switch (a) {
        case CYH_MD5: case CYH_BLAKE2S: out[i] = (uint8_t)(c->h.w[i / 4] >> 8 * (i % 4)); break;
        case CYH_SHA1: case CYH_SHA224: case CYH_SHA256: out[i] = (uint8_t)(c->h.w[i / 4] >> (24 - 8 * (i % 4))); break;
        case CYH_BLAKE2B: out[i] = (uint8_t)(c->h.q[i / 8] >> 8 * (i % 8)); break;
        default: out[i] = (uint8_t)(c->h.q[i / 8] >> (56 - 8 * (i % 8)));
    }
    cy_wipe(c, sizeof *c);
    return n;
}
static int cy_hash(int alg, const void *p, size_t n, uint8_t *out) { CyHash c; cy_hash_init(&c, alg); cy_hash_add(&c, p, n); return cy_hash_end(&c, out); }
