/* compute/adv_base.c: base do laboratorio de criptografia avancada (katana advcrypto).
 * SHA-256, HMAC, HKDF, Keccak (SHA3-256, SHAKE128/256), ChaCha20, gerador aleatorio e o arnes de teste.
 * AVISO: codigo de estudo. Nao foi auditado, nao e de tempo constante e nao deve proteger dado real.
 * Tudo aqui tem o prefixo adv_ / Adv para nao colidir com as outras partes da unidade de compilacao. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- arnes de teste: cada verificacao conta; a falha diz o grupo e o nome ---- */
static int adv_t_n, adv_t_fail, adv_t_verbose;
static const char *adv_t_group = "";
static void adv_check(int ok, const char *name) {
    adv_t_n++;
    if (!ok) { adv_t_fail++; printf("  FAIL [%s] %s\n", adv_t_group, name); }
    else if (adv_t_verbose) printf("  ok   [%s] %s\n", adv_t_group, name);
}

/* ---- hex ---- */
static int adv_hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
/* le hex (ignora espacos); devolve o numero de bytes gravados */
static int adv_unhex(const char *s, uint8_t *out, int max) {
    int n = 0, hi = -1;
    for (; *s; s++) {
        int v = adv_hexval((unsigned char)*s);
        if (v < 0) continue;
        if (hi < 0) hi = v; else { if (n < max) out[n++] = (uint8_t)(hi << 4 | v); hi = -1; }
    }
    return n;
}
static void adv_hex(const uint8_t *b, int n, char *out) {
    static const char *d = "0123456789abcdef";
    for (int i = 0; i < n; i++) { out[2 * i] = d[b[i] >> 4]; out[2 * i + 1] = d[b[i] & 15]; }
    out[2 * n] = 0;
}
/* compara bytes com um texto hex */
static int adv_eqhex(const uint8_t *b, int n, const char *hex) {
    uint8_t t[1024];
    int m = adv_unhex(hex, t, (int)sizeof t);
    return m == n && memcmp(b, t, (size_t)n) == 0;
}

/* ---- SHA-256 (FIPS 180-4) ---- */
typedef struct { uint32_t h[8]; uint8_t buf[64]; uint64_t len; int nb; } AdvSha256;
static const uint32_t adv_k256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
    0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
    0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
    0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ADV_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void adv_sha256_block(AdvSha256 *s, const uint8_t *p) {
    uint32_t w[64], a[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ADV_ROR(w[i - 15], 7) ^ ADV_ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ADV_ROR(w[i - 2], 17) ^ ADV_ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    memcpy(a, s->h, sizeof a);
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ADV_ROR(a[4], 6) ^ ADV_ROR(a[4], 11) ^ ADV_ROR(a[4], 25), ch = (a[4] & a[5]) ^ (~a[4] & a[6]);
        uint32_t t1 = a[7] + S1 + ch + adv_k256[i] + w[i];
        uint32_t S0 = ADV_ROR(a[0], 2) ^ ADV_ROR(a[0], 13) ^ ADV_ROR(a[0], 22), mj = (a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]);
        uint32_t t2 = S0 + mj;
        a[7] = a[6]; a[6] = a[5]; a[5] = a[4]; a[4] = a[3] + t1; a[3] = a[2]; a[2] = a[1]; a[1] = a[0]; a[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) s->h[i] += a[i];
}
static void adv_sha256_init(AdvSha256 *s) {
    static const uint32_t iv[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    memcpy(s->h, iv, sizeof iv); s->len = 0; s->nb = 0;
}
static void adv_sha256_update(AdvSha256 *s, const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data;
    s->len += n;
    while (n) {
        size_t k = 64 - (size_t)s->nb; if (k > n) k = n;
        memcpy(s->buf + s->nb, p, k); s->nb += (int)k; p += k; n -= k;
        if (s->nb == 64) { adv_sha256_block(s, s->buf); s->nb = 0; }
    }
}
static void adv_sha256_final(AdvSha256 *s, uint8_t out[32]) {
    uint64_t bits = s->len * 8; uint8_t pad[72]; int n = 0;
    pad[n++] = 0x80;
    while ((s->nb + n) % 64 != 56) pad[n++] = 0;
    for (int i = 7; i >= 0; i--) pad[n++] = (uint8_t)(bits >> (8 * i));
    adv_sha256_update(s, pad, (size_t)n);
    for (int i = 0; i < 8; i++) { out[4 * i] = (uint8_t)(s->h[i] >> 24); out[4 * i + 1] = (uint8_t)(s->h[i] >> 16); out[4 * i + 2] = (uint8_t)(s->h[i] >> 8); out[4 * i + 3] = (uint8_t)s->h[i]; }
}
static void adv_sha256(const void *d, size_t n, uint8_t out[32]) { AdvSha256 s; adv_sha256_init(&s); adv_sha256_update(&s, d, n); adv_sha256_final(&s, out); }

/* ---- HMAC-SHA256 (RFC 2104) e HKDF (RFC 5869) ---- */
typedef struct { AdvSha256 in, out; } AdvHmac;
static void adv_hmac_init(AdvHmac *h, const uint8_t *key, size_t kn) {
    uint8_t k[64] = { 0 }, x[64];
    if (kn > 64) adv_sha256(key, kn, k); else memcpy(k, key, kn);
    for (int i = 0; i < 64; i++) x[i] = k[i] ^ 0x36;
    adv_sha256_init(&h->in); adv_sha256_update(&h->in, x, 64);
    for (int i = 0; i < 64; i++) x[i] = k[i] ^ 0x5c;
    adv_sha256_init(&h->out); adv_sha256_update(&h->out, x, 64);
}
static void adv_hmac_update(AdvHmac *h, const void *d, size_t n) { adv_sha256_update(&h->in, d, n); }
static void adv_hmac_final(AdvHmac *h, uint8_t out[32]) {
    uint8_t t[32];
    adv_sha256_final(&h->in, t); adv_sha256_update(&h->out, t, 32); adv_sha256_final(&h->out, out);
}
static void adv_hmac(const uint8_t *key, size_t kn, const void *d, size_t n, uint8_t out[32]) {
    AdvHmac h; adv_hmac_init(&h, key, kn); adv_hmac_update(&h, d, n); adv_hmac_final(&h, out);
}
static void adv_hkdf_extract(const uint8_t *salt, size_t sn, const uint8_t *ikm, size_t in, uint8_t prk[32]) {
    uint8_t z[32] = { 0 };
    if (!salt || !sn) { salt = z; sn = 32; }
    adv_hmac(salt, sn, ikm, in, prk);
}
static void adv_hkdf_expand(const uint8_t prk[32], const uint8_t *info, size_t in, uint8_t *out, size_t on) {
    uint8_t t[32]; size_t tn = 0, done = 0;
    for (uint8_t c = 1; done < on; c++) {
        AdvHmac h; adv_hmac_init(&h, prk, 32);
        adv_hmac_update(&h, t, tn); adv_hmac_update(&h, info, in); adv_hmac_update(&h, &c, 1);
        adv_hmac_final(&h, t); tn = 32;
        size_t k = on - done < 32 ? on - done : 32;
        memcpy(out + done, t, k); done += k;
    }
}
static void adv_hkdf(const uint8_t *salt, size_t sn, const uint8_t *ikm, size_t in, const char *info, uint8_t *out, size_t on) {
    uint8_t prk[32];
    adv_hkdf_extract(salt, sn, ikm, in, prk);
    adv_hkdf_expand(prk, (const uint8_t *)info, strlen(info), out, on);
}

/* ---- Keccak-f[1600]: SHA3-256 e SHAKE (FIPS 202) ---- */
typedef struct { uint64_t st[25]; int rate, pos, squeezing; uint8_t dsuf; } AdvKeccak;
static void adv_keccakf(uint64_t s[25]) {
    static const uint64_t rc[24] = {
        0x0000000000000001ULL,0x0000000000008082ULL,0x800000000000808aULL,0x8000000080008000ULL,0x000000000000808bULL,0x0000000080000001ULL,
        0x8000000080008081ULL,0x8000000000008009ULL,0x000000000000008aULL,0x0000000000000088ULL,0x0000000080008009ULL,0x000000008000000aULL,
        0x000000008000808bULL,0x800000000000008bULL,0x8000000000008089ULL,0x8000000000008003ULL,0x8000000000008002ULL,0x8000000000000080ULL,
        0x000000000000800aULL,0x800000008000000aULL,0x8000000080008081ULL,0x8000000000008080ULL,0x0000000080000001ULL,0x8000000080008008ULL };
    static const int rot[24] = { 1,3,6,10,15,21,28,36,45,55,2,14,27,41,56,8,25,43,62,18,39,61,20,44 };
    static const int pil[24] = { 10,7,11,17,18,3,5,16,8,21,24,4,15,23,19,13,12,2,20,14,22,9,6,1 };
    for (int r = 0; r < 24; r++) {
        uint64_t bc[5], t;
        for (int i = 0; i < 5; i++) bc[i] = s[i] ^ s[i + 5] ^ s[i + 10] ^ s[i + 15] ^ s[i + 20];
        for (int i = 0; i < 5; i++) {
            t = bc[(i + 4) % 5] ^ (bc[(i + 1) % 5] << 1 | bc[(i + 1) % 5] >> 63);
            for (int j = 0; j < 25; j += 5) s[j + i] ^= t;
        }
        t = s[1];
        for (int i = 0; i < 24; i++) { int j = pil[i]; uint64_t b = s[j]; s[j] = t << rot[i] | t >> (64 - rot[i]); t = b; }
        for (int j = 0; j < 25; j += 5) {
            for (int i = 0; i < 5; i++) bc[i] = s[j + i];
            for (int i = 0; i < 5; i++) s[j + i] ^= ~bc[(i + 1) % 5] & bc[(i + 2) % 5];
        }
        s[0] ^= rc[r];
    }
}
static void adv_keccak_init(AdvKeccak *k, int rate, uint8_t dsuf) { memset(k, 0, sizeof *k); k->rate = rate; k->dsuf = dsuf; }
static void adv_keccak_absorb(AdvKeccak *k, const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < n; i++) {
        k->st[k->pos / 8] ^= (uint64_t)p[i] << (8 * (k->pos % 8));
        if (++k->pos == k->rate) { adv_keccakf(k->st); k->pos = 0; }
    }
}
static void adv_keccak_squeeze(AdvKeccak *k, uint8_t *out, size_t n) {
    if (!k->squeezing) {
        k->st[k->pos / 8] ^= (uint64_t)k->dsuf << (8 * (k->pos % 8));
        k->st[(k->rate - 1) / 8] ^= 0x80ULL << (8 * ((k->rate - 1) % 8));
        adv_keccakf(k->st); k->pos = 0; k->squeezing = 1;
    }
    for (size_t i = 0; i < n; i++) {
        if (k->pos == k->rate) { adv_keccakf(k->st); k->pos = 0; }
        out[i] = (uint8_t)(k->st[k->pos / 8] >> (8 * (k->pos % 8))); k->pos++;
    }
}
static void adv_shake(int bits, const void *in, size_t n, uint8_t *out, size_t on) {
    AdvKeccak k; adv_keccak_init(&k, bits == 128 ? 168 : 136, 0x1f);
    adv_keccak_absorb(&k, in, n); adv_keccak_squeeze(&k, out, on);
}
static void adv_sha3_256(const void *in, size_t n, uint8_t out[32]) {
    AdvKeccak k; adv_keccak_init(&k, 136, 0x06);
    adv_keccak_absorb(&k, in, n); adv_keccak_squeeze(&k, out, 32);
}

/* ---- ChaCha20 (RFC 8439): cifra de fluxo, usada na catraca e no gerador deterministico ---- */
#define ADV_ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define ADV_QR(a, b, c, d) a += b, d ^= a, d = ADV_ROL(d, 16), c += d, b ^= c, b = ADV_ROL(b, 12), a += b, d ^= a, d = ADV_ROL(d, 8), c += d, b ^= c, b = ADV_ROL(b, 7)
static void adv_chacha20_block(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t out[64]) {
    uint32_t s[16], x[16];
    s[0] = 0x61707865; s[1] = 0x3320646e; s[2] = 0x79622d32; s[3] = 0x6b206574;
    for (int i = 0; i < 8; i++) s[4 + i] = (uint32_t)key[4 * i] | (uint32_t)key[4 * i + 1] << 8 | (uint32_t)key[4 * i + 2] << 16 | (uint32_t)key[4 * i + 3] << 24;
    s[12] = counter;
    for (int i = 0; i < 3; i++) s[13 + i] = (uint32_t)nonce[4 * i] | (uint32_t)nonce[4 * i + 1] << 8 | (uint32_t)nonce[4 * i + 2] << 16 | (uint32_t)nonce[4 * i + 3] << 24;
    memcpy(x, s, sizeof x);
    for (int i = 0; i < 10; i++) {
        ADV_QR(x[0], x[4], x[8], x[12]); ADV_QR(x[1], x[5], x[9], x[13]); ADV_QR(x[2], x[6], x[10], x[14]); ADV_QR(x[3], x[7], x[11], x[15]);
        ADV_QR(x[0], x[5], x[10], x[15]); ADV_QR(x[1], x[6], x[11], x[12]); ADV_QR(x[2], x[7], x[8], x[13]); ADV_QR(x[3], x[4], x[9], x[14]);
    }
    for (int i = 0; i < 16; i++) { uint32_t v = x[i] + s[i]; out[4 * i] = (uint8_t)v; out[4 * i + 1] = (uint8_t)(v >> 8); out[4 * i + 2] = (uint8_t)(v >> 16); out[4 * i + 3] = (uint8_t)(v >> 24); }
}
static void adv_chacha20_xor(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], const uint8_t *in, uint8_t *out, size_t n) {
    uint8_t ks[64];
    for (size_t off = 0; off < n; off += 64, counter++) {
        adv_chacha20_block(key, counter, nonce, ks);
        for (size_t i = 0; i < 64 && off + i < n; i++) out[off + i] = in[off + i] ^ ks[i];
    }
}

/* ---- gerador aleatorio: do sistema por padrao; nos testes, ChaCha20 com semente fixa (reproduzivel) ---- */
static int adv_rng_det;
static uint8_t adv_rng_key[32];
static uint32_t adv_rng_ctr;
static void adv_rng_seed(const char *seed) { adv_sha256(seed, strlen(seed), adv_rng_key); adv_rng_ctr = 0; adv_rng_det = 1; }
static void adv_rng_system(void) { adv_rng_det = 0; }
static void adv_random(void *out, size_t n) {
    uint8_t *p = (uint8_t *)out;
    if (!adv_rng_det) {
#ifdef _WIN32
        extern unsigned char __stdcall SystemFunction036(void *, unsigned long);      /* RtlGenRandom */
        if (n <= 0x7fffffff && SystemFunction036(p, (unsigned long)n)) return;
#else
        FILE *f = fopen("/dev/urandom", "rb");
        size_t got = f ? fread(p, 1, n, f) : 0;
        if (f) fclose(f);
        if (got == n) return;
#endif
        /* sem fonte do sistema: recusa em vez de gerar chave previsivel */
        fprintf(stderr, "advcrypto: no system random source available\n");
        exit(1);
    }
    static const uint8_t nonce[12] = { 0 };
    uint8_t ks[64];
    while (n) {
        adv_chacha20_block(adv_rng_key, adv_rng_ctr++, nonce, ks);
        size_t k = n < 64 ? n : 64;
        memcpy(p, ks, k); p += k; n -= k;
    }
}
static uint64_t adv_rand64(void) { uint64_t v; adv_random(&v, 8); return v; }
/* uniforme em [0, n) por rejeicao */
static uint64_t adv_rand_below(uint64_t n) {
    uint64_t lim = UINT64_MAX - UINT64_MAX % n, v;
    do v = adv_rand64(); while (v >= lim);
    return v % n;
}

/* ---- vetores publicos da base ---- */
static void adv_base_test(void) {
    uint8_t d[64], buf[256]; char hx[200];
    adv_t_group = "base";
    adv_sha256("abc", 3, d);
    adv_check(adv_eqhex(d, 32, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), "SHA-256 abc (FIPS 180-4)");
    adv_sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, d);
    adv_check(adv_eqhex(d, 32, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"), "SHA-256 two blocks (FIPS 180-4)");
    /* RFC 4231 caso 2 */
    adv_hmac((const uint8_t *)"Jefe", 4, "what do ya want for nothing?", 28, d);
    adv_check(adv_eqhex(d, 32, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"), "HMAC-SHA256 (RFC 4231 case 2)");
    /* RFC 5869 caso 1 */
    {
        uint8_t ikm[22], salt[13], info[10], prk[32], okm[42];
        memset(ikm, 0x0b, 22);
        for (int i = 0; i < 13; i++) salt[i] = (uint8_t)i;
        for (int i = 0; i < 10; i++) info[i] = (uint8_t)(0xf0 + i);
        adv_hkdf_extract(salt, 13, ikm, 22, prk);
        adv_hkdf_expand(prk, info, 10, okm, 42);
        adv_check(adv_eqhex(prk, 32, "077709362c2e32df0ddc3f0dc47bba6390b6c73bb50f9c3122ec844ad7c2b3e5"), "HKDF extract (RFC 5869 case 1)");
        adv_check(adv_eqhex(okm, 42, "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865"), "HKDF expand (RFC 5869 case 1)");
    }
    adv_sha3_256("", 0, d);
    adv_check(adv_eqhex(d, 32, "a7ffc6f8bf1ed76651c14756a061d662f580ff4de43b49fa82d80a4b80f8434a"), "SHA3-256 empty (FIPS 202)");
    adv_shake(128, "", 0, d, 32);
    adv_check(adv_eqhex(d, 32, "7f9c2ba4e88f827d616045507605853ed73b8093f6efbc88eb1a6eacfa66ef26"), "SHAKE128 empty (FIPS 202)");
    adv_shake(256, "", 0, d, 32);
    adv_check(adv_eqhex(d, 32, "46b9dd2b0ba88d13233b3feb743eeb243fcd52ea62b81b82b50c27646ed5762f"), "SHAKE256 empty (FIPS 202)");
    /* RFC 8439 2.3.2: bloco do ChaCha20 */
    {
        uint8_t key[32], nonce[12] = { 0, 0, 0, 9, 0, 0, 0, 0x4a, 0, 0, 0, 0 };
        for (int i = 0; i < 32; i++) key[i] = (uint8_t)i;
        adv_chacha20_block(key, 1, nonce, buf);
        adv_hex(buf, 16, hx);
        adv_check(adv_eqhex(buf, 64, "10f1e7e4d13b5915500fdd1fa32071c4c7d1f4c733c068030422aa9ac3d46c4e"
                                     "d2826446079faa0914c2d705d98b02a2b5129cd1de164eb9cbd083e8a2503c4e"), "ChaCha20 block (RFC 8439 2.3.2)");
    }
}
