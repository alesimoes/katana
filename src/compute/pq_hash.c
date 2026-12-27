/* ---------- compute/pq_hash.c: funcoes de hash usadas pela criptografia pos-quantica ----------
 * Keccak (FIPS 202: SHA3-224/256/384/512, SHAKE128, SHAKE256, em modo incremental) e SHA-2 (FIPS 180-4: SHA-224/256/384/512,
 * SHA-512/224, SHA-512/256), HMAC e MGF1. So o que ML-KEM, ML-DSA e SLH-DSA pedem. Tudo com prefixo pq_ para nao colidir com
 * a criptografia classica, que tem arquivos proprios. So depende da libc (stdint, string).
 * AVISO: codigo nao auditado; nao ha garantia de tempo constante nem de limpeza de segredos da memoria. */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* ---- Keccak-f[1600] ---- */
static const uint64_t PQ_KRC[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL, 0x000000000000808bULL, 0x0000000080000001ULL,
    0x8000000080008081ULL, 0x8000000000008009ULL, 0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL, 0x8000000000008002ULL, 0x8000000000000080ULL,
    0x000000000000800aULL, 0x800000008000000aULL, 0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL};
static const unsigned char PQ_KROT[24] = {1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44};
static const unsigned char PQ_KPIL[24] = {10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1};
#define PQ_ROL64(x, n) (((x) << (n)) | ((x) >> (64 - (n))))
static void pq_keccakf(uint64_t s[25]) {
    uint64_t bc[5], t;
    for (int r = 0; r < 24; r++) {
        for (int i = 0; i < 5; i++) bc[i] = s[i] ^ s[i + 5] ^ s[i + 10] ^ s[i + 15] ^ s[i + 20];
        for (int i = 0; i < 5; i++) { t = bc[(i + 4) % 5] ^ PQ_ROL64(bc[(i + 1) % 5], 1); for (int j = 0; j < 25; j += 5) s[j + i] ^= t; }
        t = s[1];
        for (int i = 0; i < 24; i++) { const int j = PQ_KPIL[i]; const uint64_t b = s[j]; s[j] = PQ_ROL64(t, PQ_KROT[i]); t = b; }
        for (int j = 0; j < 25; j += 5) {
            for (int i = 0; i < 5; i++) bc[i] = s[j + i];
            for (int i = 0; i < 5; i++) s[j + i] ^= (~bc[(i + 1) % 5]) & bc[(i + 2) % 5];
        }
        s[0] ^= PQ_KRC[r];
    }
}
/* esponja incremental: absorve, fecha com o byte de dominio (0x06 SHA-3, 0x1F SHAKE) e espreme quantos bytes forem pedidos */
typedef struct { uint64_t s[25]; unsigned rate, pos; unsigned char ds; int squeezing; } PqXof;
static void pq_xof_init(PqXof *x, unsigned rate, unsigned char ds) { memset(x, 0, sizeof *x); x->rate = rate; x->ds = ds; }
static void pq_xof_absorb(PqXof *x, const unsigned char *in, size_t n) {
    for (size_t i = 0; i < n; i++) {
        x->s[x->pos >> 3] ^= (uint64_t)in[i] << (8 * (x->pos & 7));
        if (++x->pos == x->rate) { pq_keccakf(x->s); x->pos = 0; }
    }
}
static void pq_xof_squeeze(PqXof *x, unsigned char *out, size_t n) {
    if (!x->squeezing) {
        x->s[x->pos >> 3] ^= (uint64_t)x->ds << (8 * (x->pos & 7));
        x->s[(x->rate - 1) >> 3] ^= 0x80ULL << (8 * ((x->rate - 1) & 7));
        pq_keccakf(x->s); x->pos = 0; x->squeezing = 1;
    }
    for (size_t i = 0; i < n; i++) {
        if (x->pos == x->rate) { pq_keccakf(x->s); x->pos = 0; }
        out[i] = (unsigned char)(x->s[x->pos >> 3] >> (8 * (x->pos & 7))); x->pos++;
    }
}
static void pq_shake128_init(PqXof *x) { pq_xof_init(x, 168, 0x1F); }
static void pq_shake256_init(PqXof *x) { pq_xof_init(x, 136, 0x1F); }
static void pq_shake256(unsigned char *out, size_t on, const unsigned char *in, size_t n) { PqXof x; pq_shake256_init(&x); pq_xof_absorb(&x, in, n); pq_xof_squeeze(&x, out, on); }
static void pq_shake128(unsigned char *out, size_t on, const unsigned char *in, size_t n) { PqXof x; pq_shake128_init(&x); pq_xof_absorb(&x, in, n); pq_xof_squeeze(&x, out, on); }
/* SHA3-<bits>: taxa = 200 - 2*bits/8 */
static void pq_sha3(int bits, unsigned char *out, const unsigned char *in, size_t n) { PqXof x; pq_xof_init(&x, 200 - 2 * (unsigned)bits / 8, 0x06); pq_xof_absorb(&x, in, n); pq_xof_squeeze(&x, out, (size_t)bits / 8); }

/* ---- SHA-2 de 32 bits (SHA-224, SHA-256) ---- */
static const uint32_t PQ_K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
typedef struct { uint32_t h[8]; unsigned char buf[64]; uint64_t len; unsigned pos, outlen; } PqSha256;
#define PQ_ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void pq_sha256_block(uint32_t h[8], const unsigned char *p) {
    uint32_t w[64], a[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        const uint32_t s0 = PQ_ROR32(w[i - 15], 7) ^ PQ_ROR32(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = PQ_ROR32(w[i - 2], 17) ^ PQ_ROR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    memcpy(a, h, sizeof a);
    for (int i = 0; i < 64; i++) {
        const uint32_t t1 = a[7] + (PQ_ROR32(a[4], 6) ^ PQ_ROR32(a[4], 11) ^ PQ_ROR32(a[4], 25)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + PQ_K256[i] + w[i];
        const uint32_t t2 = (PQ_ROR32(a[0], 2) ^ PQ_ROR32(a[0], 13) ^ PQ_ROR32(a[0], 22)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
        a[7] = a[6]; a[6] = a[5]; a[5] = a[4]; a[4] = a[3] + t1; a[3] = a[2]; a[2] = a[1]; a[1] = a[0]; a[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += a[i];
}
static void pq_sha256_init(PqSha256 *c, int bits) {
    static const uint32_t iv256[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    static const uint32_t iv224[8] = {0xc1059ed8, 0x367cd507, 0x3070dd17, 0xf70e5939, 0xffc00b31, 0x68581511, 0x64f98fa7, 0xbefa4fa4};
    memset(c, 0, sizeof *c); memcpy(c->h, bits == 224 ? iv224 : iv256, sizeof c->h); c->outlen = (unsigned)bits / 8;
}
static void pq_sha256_update(PqSha256 *c, const unsigned char *in, size_t n) {
    c->len += n;
    while (n) {
        if (c->pos == 0 && n >= 64) { pq_sha256_block(c->h, in); in += 64; n -= 64; continue; }
        size_t k = 64 - c->pos; if (k > n) k = n;
        memcpy(c->buf + c->pos, in, k); c->pos += (unsigned)k; in += k; n -= k;
        if (c->pos == 64) { pq_sha256_block(c->h, c->buf); c->pos = 0; }
    }
}
static void pq_sha256_final(PqSha256 *c, unsigned char *out) {
    const uint64_t bits = c->len * 8; unsigned char pad[72]; size_t pn = (c->pos < 56 ? 56 : 120) - c->pos;
    memset(pad, 0, sizeof pad); pad[0] = 0x80;
    for (int i = 0; i < 8; i++) pad[pn + i] = (unsigned char)(bits >> (56 - 8 * i));
    pq_sha256_update(c, pad, pn + 8);
    unsigned char full[32];
    for (int i = 0; i < 8; i++) { full[4 * i] = (unsigned char)(c->h[i] >> 24); full[4 * i + 1] = (unsigned char)(c->h[i] >> 16); full[4 * i + 2] = (unsigned char)(c->h[i] >> 8); full[4 * i + 3] = (unsigned char)c->h[i]; }
    memcpy(out, full, c->outlen);
}

/* ---- SHA-2 de 64 bits (SHA-384, SHA-512, SHA-512/224, SHA-512/256) ---- */
static const uint64_t PQ_K512[80] = {
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL, 0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL, 0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL, 0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL, 0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL, 0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL, 0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL, 0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL, 0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
    0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL, 0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
    0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL, 0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL};
typedef struct { uint64_t h[8]; unsigned char buf[128]; uint64_t len; unsigned pos, outlen; } PqSha512;
#define PQ_ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))
static void pq_sha512_block(uint64_t h[8], const unsigned char *p) {
    uint64_t w[80], a[8];
    for (int i = 0; i < 16; i++) { w[i] = 0; for (int j = 0; j < 8; j++) w[i] = w[i] << 8 | p[8 * i + j]; }
    for (int i = 16; i < 80; i++) {
        const uint64_t s0 = PQ_ROR64(w[i - 15], 1) ^ PQ_ROR64(w[i - 15], 8) ^ (w[i - 15] >> 7), s1 = PQ_ROR64(w[i - 2], 19) ^ PQ_ROR64(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    memcpy(a, h, sizeof a);
    for (int i = 0; i < 80; i++) {
        const uint64_t t1 = a[7] + (PQ_ROR64(a[4], 14) ^ PQ_ROR64(a[4], 18) ^ PQ_ROR64(a[4], 41)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + PQ_K512[i] + w[i];
        const uint64_t t2 = (PQ_ROR64(a[0], 28) ^ PQ_ROR64(a[0], 34) ^ PQ_ROR64(a[0], 39)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
        a[7] = a[6]; a[6] = a[5]; a[5] = a[4]; a[4] = a[3] + t1; a[3] = a[2]; a[2] = a[1]; a[1] = a[0]; a[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += a[i];
}
/* variant: 512, 384, 5224 (SHA-512/224), 5256 (SHA-512/256) */
static void pq_sha512_init(PqSha512 *c, int variant) {
    static const uint64_t iv512[8] = {0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL, 0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL};
    static const uint64_t iv384[8] = {0xcbbb9d5dc1059ed8ULL, 0x629a292a367cd507ULL, 0x9159015a3070dd17ULL, 0x152fecd8f70e5939ULL, 0x67332667ffc00b31ULL, 0x8eb44a8768581511ULL, 0xdb0c2e0d64f98fa7ULL, 0x47b5481dbefa4fa4ULL};
    static const uint64_t iv5224[8] = {0x8c3d37c819544da2ULL, 0x73e1996689dcd4d6ULL, 0x1dfab7ae32ff9c82ULL, 0x679dd514582f9fcfULL, 0x0f6d2b697bd44da8ULL, 0x77e36f7304c48942ULL, 0x3f9d85a86a1d36c8ULL, 0x1112e6ad91d692a1ULL};
    static const uint64_t iv5256[8] = {0x22312194fc2bf72cULL, 0x9f555fa3c84c64c2ULL, 0x2393b86b6f53b151ULL, 0x963877195940eabdULL, 0x96283ee2a88effe3ULL, 0xbe5e1e2553863992ULL, 0x2b0199fc2c85b8aaULL, 0x0eb72ddc81c52ca2ULL};
    memset(c, 0, sizeof *c);
    memcpy(c->h, variant == 384 ? iv384 : variant == 5224 ? iv5224 : variant == 5256 ? iv5256 : iv512, sizeof c->h);
    c->outlen = variant == 384 ? 48 : variant == 5224 ? 28 : variant == 5256 ? 32 : 64;
}
static void pq_sha512_update(PqSha512 *c, const unsigned char *in, size_t n) {
    c->len += n;
    while (n) {
        if (c->pos == 0 && n >= 128) { pq_sha512_block(c->h, in); in += 128; n -= 128; continue; }
        size_t k = 128 - c->pos; if (k > n) k = n;
        memcpy(c->buf + c->pos, in, k); c->pos += (unsigned)k; in += k; n -= k;
        if (c->pos == 128) { pq_sha512_block(c->h, c->buf); c->pos = 0; }
    }
}
static void pq_sha512_final(PqSha512 *c, unsigned char *out) {
    const uint64_t bits = c->len * 8; unsigned char pad[144]; size_t pn = (c->pos < 112 ? 112 : 240) - c->pos;
    memset(pad, 0, sizeof pad); pad[0] = 0x80;
    for (int i = 0; i < 8; i++) pad[pn + 8 + i] = (unsigned char)(bits >> (56 - 8 * i));
    pq_sha512_update(c, pad, pn + 16);
    unsigned char full[64];
    for (int i = 0; i < 8; i++) for (int j = 0; j < 8; j++) full[8 * i + j] = (unsigned char)(c->h[i] >> (56 - 8 * j));
    memcpy(out, full, c->outlen);
}

/* ---- hash por nome, para o pre-hash das assinaturas (HashML-DSA, HashSLH-DSA) ----
 * Devolve o tamanho do resumo (0 = nome desconhecido) e o ultimo byte do OID 2.16.840.1.101.3.4.2.x em *oid. */
static int pq_hash_named(const char *name, const unsigned char *in, size_t n, unsigned char *out, unsigned char *oid) {
    static const struct { const char *nm; int kind, arg, len; unsigned char oid; } T[] = {
        {"SHA2-224", 0, 224, 28, 4}, {"SHA2-256", 0, 256, 32, 1}, {"SHA2-384", 1, 384, 48, 2}, {"SHA2-512", 1, 512, 64, 3},
        {"SHA2-512/224", 1, 5224, 28, 5}, {"SHA2-512/256", 1, 5256, 32, 6},
        {"SHA3-224", 2, 224, 28, 7}, {"SHA3-256", 2, 256, 32, 8}, {"SHA3-384", 2, 384, 48, 9}, {"SHA3-512", 2, 512, 64, 10},
        {"SHAKE-128", 3, 128, 32, 11}, {"SHAKE-256", 3, 256, 64, 12}};
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
        if (strcmp(T[i].nm, name)) continue;
        if (T[i].kind == 0) { PqSha256 c; pq_sha256_init(&c, T[i].arg); pq_sha256_update(&c, in, n); pq_sha256_final(&c, out); }
        else if (T[i].kind == 1) { PqSha512 c; pq_sha512_init(&c, T[i].arg); pq_sha512_update(&c, in, n); pq_sha512_final(&c, out); }
        else if (T[i].kind == 2) pq_sha3(T[i].arg, out, in, n);
        else if (T[i].arg == 128) pq_shake128(out, 32, in, n);
        else pq_shake256(out, 64, in, n);
        *oid = T[i].oid;
        return T[i].len;
    }
    return 0;
}

/* ---- utilitarios comuns ---- */
/* bytes aleatorios do sistema; 0 se nao houver fonte (a chamada falha em vez de usar algo fraco) */
static int pq_random(unsigned char *out, size_t n) {
#ifdef _WIN32
    /* RtlGenRandom (SystemFunction036), presente em advapi32 desde o Windows XP */
    extern unsigned char __stdcall SystemFunction036(void *, unsigned long);
    return SystemFunction036(out, (unsigned long)n) ? 1 : 0;
#else
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return 0;
    const size_t g = fread(out, 1, n, f);
    fclose(f);
    return g == n;
#endif
}
/* comparacao sem saida antecipada: 0 se iguais */
static int pq_ct_diff(const unsigned char *a, const unsigned char *b, size_t n) { unsigned char d = 0; for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i]; return d; }
