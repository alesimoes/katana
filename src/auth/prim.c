/* ---------- auth/prim.c: as primitivas de criptografia que a autenticacao usa (docs/auth.md) ----------
 * UNICO lugar de src/auth/ que faz conta criptografica: os outros arquivos so chamam o que esta aqui. Quando src/compute/ tiver as
 * mesmas primitivas, troca-se o corpo destas funcoes e nada mais. Escrito do zero, so com a libc. AVISO: nao foi auditado.
 * Escalares e chaves privadas passam por contas sem desvio nem indice que dependa do segredo (soma completa, cmov); o compilador pode
 * desfazer isso. A exponenciacao modular (au_pow) tem expoente PUBLICO: nao serve para chave privada RSA, e por isso so ha verificacao RSA.
 * Convencao: 1 = certo, 0 = erro. Prefixo au_/Au. */
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#ifdef _WIN32
unsigned char __stdcall SystemFunction036(void *, unsigned long);      /* RtlGenRandom, advapi32; devolve BOOLEAN, de 1 byte */
#elif defined(__APPLE__)
#include <sys/random.h>
#include <unistd.h>
#else
#include <sys/random.h>
#include <unistd.h>
#endif
typedef unsigned __int128 AuU128;
typedef char AuErr[240];                     /* motivo da recusa, em ingles; e para o log do servidor, nunca para o cliente */
__attribute__((format(printf, 2, 3))) static int au_fail(char *err, const char *f, ...) {
    if (err) { va_list a; va_start(a, f); vsnprintf(err, sizeof(AuErr), f, a); va_end(a); }
    return 0;
}
/* ---- memoria, comparacao, sorteio ---- */
static void au_wipe(void *p, size_t n) { if (p && n) { memset(p, 0, n); __asm__ __volatile__("" : : "r"(p) : "memory"); } }
static int au_eq(const void *a, const void *b, size_t n) {      /* nao para na primeira diferenca */
    const volatile uint8_t *x = a, *y = b; unsigned d = 0;
    for (size_t i = 0; i < n; i++) d |= (unsigned)(x[i] ^ y[i]);
    return d == 0;
}
static int au_eqs(const char *a, const char *b) { const size_t n = strlen(a); return n == strlen(b) && au_eq(a, b, n); }
#ifdef AU_TEST
static const uint8_t *g_au_fake; static size_t g_au_fake_n;      /* so nos testes: a sequencia "sorteada" dos vetores das RFC */
#endif
static void au_random(void *buf, size_t n) {                     /* so a fonte do sistema; sem ela o programa para, nunca um substituto */
    uint8_t *p = buf;
#ifdef AU_TEST
    if (g_au_fake_n) { if (n > g_au_fake_n) die("vetor de sorteio curto"); memcpy(p, g_au_fake, n); g_au_fake += n; g_au_fake_n -= n; return; }
#endif
    while (n) {
        const size_t k = n > 256 ? 256 : n;
#ifdef _WIN32
        if (!SystemFunction036(p, (unsigned long)k)) die("sem fonte de numeros aleatorios");
#elif defined(__APPLE__)
        if (getentropy(p, k) != 0) die("sem fonte de numeros aleatorios");
#else
        const ssize_t g = getrandom(p, k, 0);
        if (g < 0 && errno == EINTR) continue;
        if (g != (ssize_t)k) die("sem fonte de numeros aleatorios");
#endif
        p += k; n -= k;
    }
}
/* bytes que crescem; sempre com um zero depois do fim; a memoria largada e apagada */
typedef struct { uint8_t *p; size_t n, cap; } AuB;
static void au_free(AuB *b) { if (b->p) { au_wipe(b->p, b->cap); free(b->p); } b->p = NULL; b->n = b->cap = 0; }
static uint8_t *au_room(AuB *b, size_t k) {
    if (k > (size_t)1 << 40) die("sem memoria");
    if (b->n + k + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 64; while (c < b->n + k + 1) c *= 2;
        uint8_t *q = malloc(c); if (!q) die("sem memoria");
        if (b->n) memcpy(q, b->p, b->n);
        if (b->p) { au_wipe(b->p, b->cap); free(b->p); }
        b->p = q; b->cap = c;
    }
    uint8_t *d = b->p + b->n; b->n += k; b->p[b->n] = 0;
    return d;
}
static void au_add(AuB *b, const void *p, size_t n) { uint8_t *d = au_room(b, n); if (n) memcpy(d, p, n); }
static void au_str(AuB *b, const char *s) { au_add(b, s, strlen(s)); }
static void au_put(AuB *b, unsigned c) { *au_room(b, 1) = (uint8_t)c; }
static void au_be(AuB *b, uint64_t v, int n) { uint8_t *d = au_room(b, (size_t)n); for (int i = n - 1; i >= 0; i--) { d[i] = (uint8_t)v; v >>= 8; } }
__attribute__((format(printf, 2, 3))) static void au_fmt(AuB *b, const char *f, ...) {
    va_list a; va_start(a, f); const int n = vsnprintf(NULL, 0, f, a); va_end(a);
    if (n < 0) return;
    uint8_t *d = au_room(b, (size_t)n); va_start(a, f); vsnprintf((char *)d, (size_t)n + 1, f, a); va_end(a);
}

/* ---- SHA-1 (so para HOTP e para ler dado antigo), SHA-256, SHA-384, SHA-512 ---- */
enum { AU_SHA1 = 1, AU_SHA256, AU_SHA384, AU_SHA512 };
/* raizes cubicas dos 80 primeiros primos (SHA-512); os 32 bits altos dos 64 primeiros sao a tabela do SHA-256 */
static const uint64_t AU_K[80] = {
    0x428a2f98d728ae22ull, 0x7137449123ef65cdull, 0xb5c0fbcfec4d3b2full, 0xe9b5dba58189dbbcull,
    0x3956c25bf348b538ull, 0x59f111f1b605d019ull, 0x923f82a4af194f9bull, 0xab1c5ed5da6d8118ull,
    0xd807aa98a3030242ull, 0x12835b0145706fbeull, 0x243185be4ee4b28cull, 0x550c7dc3d5ffb4e2ull,
    0x72be5d74f27b896full, 0x80deb1fe3b1696b1ull, 0x9bdc06a725c71235ull, 0xc19bf174cf692694ull,
    0xe49b69c19ef14ad2ull, 0xefbe4786384f25e3ull, 0x0fc19dc68b8cd5b5ull, 0x240ca1cc77ac9c65ull,
    0x2de92c6f592b0275ull, 0x4a7484aa6ea6e483ull, 0x5cb0a9dcbd41fbd4ull, 0x76f988da831153b5ull,
    0x983e5152ee66dfabull, 0xa831c66d2db43210ull, 0xb00327c898fb213full, 0xbf597fc7beef0ee4ull,
    0xc6e00bf33da88fc2ull, 0xd5a79147930aa725ull, 0x06ca6351e003826full, 0x142929670a0e6e70ull,
    0x27b70a8546d22ffcull, 0x2e1b21385c26c926ull, 0x4d2c6dfc5ac42aedull, 0x53380d139d95b3dfull,
    0x650a73548baf63deull, 0x766a0abb3c77b2a8ull, 0x81c2c92e47edaee6ull, 0x92722c851482353bull,
    0xa2bfe8a14cf10364ull, 0xa81a664bbc423001ull, 0xc24b8b70d0f89791ull, 0xc76c51a30654be30ull,
    0xd192e819d6ef5218ull, 0xd69906245565a910ull, 0xf40e35855771202aull, 0x106aa07032bbd1b8ull,
    0x19a4c116b8d2d0c8ull, 0x1e376c085141ab53ull, 0x2748774cdf8eeb99ull, 0x34b0bcb5e19b48a8ull,
    0x391c0cb3c5c95a63ull, 0x4ed8aa4ae3418acbull, 0x5b9cca4f7763e373ull, 0x682e6ff3d6b2b8a3ull,
    0x748f82ee5defb2fcull, 0x78a5636f43172f60ull, 0x84c87814a1f0ab72ull, 0x8cc702081a6439ecull,
    0x90befffa23631e28ull, 0xa4506cebde82bde9ull, 0xbef9a3f7b2c67915ull, 0xc67178f2e372532bull,
    0xca273eceea26619cull, 0xd186b8c721c0c207ull, 0xeada7dd6cde0eb1eull, 0xf57d4f7fee6ed178ull,
    0x06f067aa72176fbaull, 0x0a637dc5a2c898a6ull, 0x113f9804bef90daeull, 0x1b710b35131c471bull,
    0x28db77f523047d84ull, 0x32caab7b40c72493ull, 0x3c9ebe0a15c9bebcull, 0x431d67c49c100d4cull,
    0x4cc5d4becb3e42b6ull, 0x597f299cfc657e2aull, 0x5fcb6fab3ad6faecull, 0x6c44198c4a475817ull,
};
static const uint64_t AU_I512[8] = {
    0x6a09e667f3bcc908ull, 0xbb67ae8584caa73bull, 0x3c6ef372fe94f82bull, 0xa54ff53a5f1d36f1ull,
    0x510e527fade682d1ull, 0x9b05688c2b3e6c1full, 0x1f83d9abfb41bd6bull, 0x5be0cd19137e2179ull,
};
static const uint64_t AU_I384[8] = {
    0xcbbb9d5dc1059ed8ull, 0x629a292a367cd507ull, 0x9159015a3070dd17ull, 0x152fecd8f70e5939ull,
    0x67332667ffc00b31ull, 0x8eb44a8768581511ull, 0xdb0c2e0d64f98fa7ull, 0x47b5481dbefa4fa4ull,
};
typedef struct { int alg; uint64_t s[8], len; uint8_t b[128]; size_t bl; } AuHash;
static int au_hlen(int alg) { return alg == AU_SHA1 ? 20 : alg == AU_SHA256 ? 32 : alg == AU_SHA384 ? 48 : 64; }
static int au_hblock(int alg) { return alg <= AU_SHA256 ? 64 : 128; }
static uint32_t au_ror32(uint32_t v, int n) { return v >> n | v << (32 - n); }
static uint64_t au_ror64(uint64_t v, int n) { return v >> n | v << (64 - n); }
static uint64_t au_rbe(const uint8_t *p, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | p[i]; return v; }
static void au_wbe(uint8_t *p, uint64_t v, int n) { for (int i = n - 1; i >= 0; i--) { p[i] = (uint8_t)v; v >>= 8; } }
static void au_hblk(AuHash *h, const uint8_t *p) {
    if (h->alg == AU_SHA1) {
        uint32_t w[80], a = (uint32_t)h->s[0], b = (uint32_t)h->s[1], c = (uint32_t)h->s[2], d = (uint32_t)h->s[3], e = (uint32_t)h->s[4];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)au_rbe(p + 4 * i, 4);
        for (int i = 16; i < 80; i++) w[i] = au_ror32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 31);
        for (int i = 0; i < 80; i++) {
            const uint32_t f = i < 20 ? ((b & c) | (~b & d)) : i >= 40 && i < 60 ? ((b & c) | (b & d) | (c & d)) : (b ^ c ^ d);
            const uint32_t k = i < 20 ? 0x5A827999u : i < 40 ? 0x6ED9EBA1u : i < 60 ? 0x8F1BBCDCu : 0xCA62C1D6u;
            const uint32_t t = au_ror32(a, 27) + f + e + k + w[i];
            e = d; d = c; c = au_ror32(b, 2); b = a; a = t;
        }
        const uint32_t v[5] = { a, b, c, d, e };
        for (int i = 0; i < 5; i++) h->s[i] = (uint32_t)(h->s[i] + v[i]);
    } else if (h->alg == AU_SHA256) {
        uint32_t w[64], v[8];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)au_rbe(p + 4 * i, 4);
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + w[i - 7] + (au_ror32(w[i - 15], 7) ^ au_ror32(w[i - 15], 18) ^ w[i - 15] >> 3) + (au_ror32(w[i - 2], 17) ^ au_ror32(w[i - 2], 19) ^ w[i - 2] >> 10);
        for (int i = 0; i < 8; i++) v[i] = (uint32_t)h->s[i];
        for (int i = 0; i < 64; i++) {
            const uint32_t t1 = v[7] + (au_ror32(v[4], 6) ^ au_ror32(v[4], 11) ^ au_ror32(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + (uint32_t)(AU_K[i] >> 32) + w[i];
            const uint32_t t2 = (au_ror32(v[0], 2) ^ au_ror32(v[0], 13) ^ au_ror32(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 7 * sizeof v[0]); v[4] += t1; v[0] = t1 + t2;
        }
        for (int i = 0; i < 8; i++) h->s[i] = (uint32_t)(h->s[i] + v[i]);
    } else {
        uint64_t w[80], v[8];
        for (int i = 0; i < 16; i++) w[i] = au_rbe(p + 8 * i, 8);
        for (int i = 16; i < 80; i++) w[i] = w[i - 16] + w[i - 7] + (au_ror64(w[i - 15], 1) ^ au_ror64(w[i - 15], 8) ^ w[i - 15] >> 7) + (au_ror64(w[i - 2], 19) ^ au_ror64(w[i - 2], 61) ^ w[i - 2] >> 6);
        memcpy(v, h->s, sizeof v);
        for (int i = 0; i < 80; i++) {
            const uint64_t t1 = v[7] + (au_ror64(v[4], 14) ^ au_ror64(v[4], 18) ^ au_ror64(v[4], 41)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + AU_K[i] + w[i];
            const uint64_t t2 = (au_ror64(v[0], 28) ^ au_ror64(v[0], 34) ^ au_ror64(v[0], 39)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 7 * sizeof v[0]); v[4] += t1; v[0] = t1 + t2;
        }
        for (int i = 0; i < 8; i++) h->s[i] += v[i];
    }
}
static void au_hinit(AuHash *h, int alg) {
    static const uint32_t s1[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    memset(h, 0, sizeof *h); h->alg = alg;
    for (int i = 0; i < 8; i++) h->s[i] = alg == AU_SHA1 ? (i < 5 ? s1[i] : 0) : alg == AU_SHA256 ? AU_I512[i] >> 32 : alg == AU_SHA384 ? AU_I384[i] : AU_I512[i];
}
static void au_hadd(AuHash *h, const void *d, size_t n) {
    const uint8_t *p = d; const size_t B = (size_t)au_hblock(h->alg);
    h->len += n;
    while (n) {
        if (!h->bl && n >= B) { au_hblk(h, p); p += B; n -= B; continue; }
        const size_t k = n < B - h->bl ? n : B - h->bl;
        memcpy(h->b + h->bl, p, k); h->bl += k; p += k; n -= k;
        if (h->bl == B) { au_hblk(h, h->b); h->bl = 0; }
    }
}
static int au_hend(AuHash *h, uint8_t *out) {
    const size_t B = (size_t)au_hblock(h->alg), L = B == 64 ? 8 : 16; const uint64_t bits = h->len * 8; const int hl = au_hlen(h->alg), w = B == 64 ? 4 : 8;
    h->b[h->bl++] = 0x80;
    if (h->bl > B - L) { memset(h->b + h->bl, 0, B - h->bl); au_hblk(h, h->b); h->bl = 0; }
    memset(h->b + h->bl, 0, B - h->bl); au_wbe(h->b + B - 8, bits, 8); au_hblk(h, h->b);
    for (int i = 0; i < hl / w; i++) au_wbe(out + i * w, h->s[i], w);
    au_wipe(h, sizeof *h);
    return hl;
}
static int au_hash(int alg, const void *d, size_t n, uint8_t *out) { AuHash h; au_hinit(&h, alg); au_hadd(&h, d, n); return au_hend(&h, out); }
static void au_sha256(const void *d, size_t n, uint8_t out[32]) { au_hash(AU_SHA256, d, n, out); }

/* ---- HMAC, HKDF, PBKDF2, scrypt ---- */
typedef struct { AuHash in, out; } AuHmac;
static void au_minit(AuHmac *m, int alg, const void *key, size_t kn) {
    uint8_t k[128] = {0}, x[128]; const int B = au_hblock(alg);
    if (kn > (size_t)B) au_hash(alg, key, kn, k); else if (kn) memcpy(k, key, kn);
    for (int i = 0; i < B; i++) x[i] = k[i] ^ 0x36;
    au_hinit(&m->in, alg); au_hadd(&m->in, x, (size_t)B);
    for (int i = 0; i < B; i++) x[i] = k[i] ^ 0x5c;
    au_hinit(&m->out, alg); au_hadd(&m->out, x, (size_t)B);
    au_wipe(k, sizeof k); au_wipe(x, sizeof x);
}
static void au_madd(AuHmac *m, const void *d, size_t n) { au_hadd(&m->in, d, n); }
static int au_mend(AuHmac *m, uint8_t *out) { uint8_t t[64]; const int n = au_hend(&m->in, t); au_hadd(&m->out, t, (size_t)n); return au_hend(&m->out, out); }
static int au_hmac(int alg, const void *key, size_t kn, const void *d, size_t n, uint8_t *out) { AuHmac m; au_minit(&m, alg, key, kn); au_madd(&m, d, n); return au_mend(&m, out); }
static void au_hkdf_expand(const uint8_t prk[32], const void *info, size_t in, uint8_t *out, size_t n) {      /* SHA-256 */
    uint8_t t[32]; size_t tn = 0;
    if (n > 255 * 32) die("hkdf: tamanho");
    for (uint8_t c = 1; n; c++) {
        AuHmac m; au_minit(&m, AU_SHA256, prk, 32); au_madd(&m, t, tn); au_madd(&m, info, in); au_madd(&m, &c, 1); au_mend(&m, t); tn = 32;
        const size_t k = n < 32 ? n : 32; memcpy(out, t, k); out += k; n -= k;
    }
    au_wipe(t, sizeof t);
}
static void au_pbkdf2(int alg, const void *pw, size_t pn, const void *salt, size_t sn, uint32_t it, uint8_t *out, size_t n) {
    AuHmac base; au_minit(&base, alg, pw, pn); const size_t hl = (size_t)au_hlen(alg);
    for (uint32_t c = 1; n; c++) {
        uint8_t u[64], t[64], cb[4]; au_wbe(cb, c, 4);
        AuHmac m = base; au_madd(&m, salt, sn); au_madd(&m, cb, 4); au_mend(&m, u); memcpy(t, u, hl);
        for (uint32_t i = 1; i < it; i++) { m = base; au_madd(&m, u, hl); au_mend(&m, u); for (size_t j = 0; j < hl; j++) t[j] ^= u[j]; }
        const size_t k = n < hl ? n : hl; memcpy(out, t, k); out += k; n -= k;
        au_wipe(u, sizeof u); au_wipe(t, sizeof t);
    }
    au_wipe(&base, sizeof base);
}
static void au_salsa8(uint32_t b[16]) {
    uint32_t x[16]; memcpy(x, b, 64);
#define AU_QR(a, b, c, d) x[b] ^= au_ror32(x[a] + x[d], 25); x[c] ^= au_ror32(x[b] + x[a], 23); x[d] ^= au_ror32(x[c] + x[b], 19); x[a] ^= au_ror32(x[d] + x[c], 14);
    for (int i = 0; i < 4; i++) {
        AU_QR(0, 4, 8, 12) AU_QR(5, 9, 13, 1) AU_QR(10, 14, 2, 6) AU_QR(15, 3, 7, 11)
        AU_QR(0, 1, 2, 3) AU_QR(5, 6, 7, 4) AU_QR(10, 11, 8, 9) AU_QR(15, 12, 13, 14)
    }
#undef AU_QR
    for (int i = 0; i < 16; i++) b[i] += x[i];
}
static void au_scmix(uint32_t *b, uint32_t *y, size_t r) {
    uint32_t x[16]; memcpy(x, b + (2 * r - 1) * 16, 64);
    for (size_t i = 0; i < 2 * r; i++) { for (int j = 0; j < 16; j++) x[j] ^= b[i * 16 + (size_t)j]; au_salsa8(x); memcpy(y + (i / 2 + (i & 1) * r) * 16, x, 64); }
    memcpy(b, y, r * 128);
}
static int au_scrypt(const void *pw, size_t pn, const void *salt, size_t sn, uint32_t N, uint32_t r, uint32_t p, uint8_t *out, size_t n) {
    if (N < 2 || (N & (N - 1)) || !r || !p || r > 32 || p > 16 || (uint64_t)N * r > (uint64_t)1 << 23) return 0;      /* teto de 1 GB: parametros vem de texto guardado */
    const size_t bl = (size_t)r * 128; uint8_t *B = malloc(bl * p); uint32_t *V = malloc(bl * N), *X = malloc(bl), *Y = malloc(bl);
    const int ok = B && V && X && Y;
    if (ok) {
        au_pbkdf2(AU_SHA256, pw, pn, salt, sn, 1, B, bl * p);
        for (uint32_t k = 0; k < p; k++) {
            uint8_t *b = B + bl * k;
            for (size_t i = 0; i < bl / 4; i++) X[i] = (uint32_t)b[4 * i] | (uint32_t)b[4 * i + 1] << 8 | (uint32_t)b[4 * i + 2] << 16 | (uint32_t)b[4 * i + 3] << 24;
            for (uint32_t i = 0; i < N; i++) { memcpy(V + i * (bl / 4), X, bl); au_scmix(X, Y, r); }
            for (uint32_t i = 0; i < N; i++) {
                const uint32_t *v = V + (size_t)(X[(2 * r - 1) * 16] & (N - 1)) * (bl / 4);
                for (size_t j = 0; j < bl / 4; j++) X[j] ^= v[j];
                au_scmix(X, Y, r);
            }
            for (size_t i = 0; i < bl / 4; i++) for (int j = 0; j < 4; j++) b[4 * i + (size_t)j] = (uint8_t)(X[i] >> (8 * j));
        }
        au_pbkdf2(AU_SHA256, pw, pn, B, bl * p, 1, out, n);
        au_wipe(B, bl * p); au_wipe(V, bl * N); au_wipe(X, bl); au_wipe(Y, bl);
    }
    free(B); free(V); free(X); free(Y);
    return ok;
}

/* ---- inteiros modulares (Montgomery, ate 4096 bits), palavra menos significativa primeiro ---- */
#define AU_LIMBS 64
typedef struct { int n; uint64_t m[AU_LIMBS], one[AU_LIMBS], rr[AU_LIMBS], k0; } AuMod;
static uint64_t au_subn(uint64_t *r, const uint64_t *a, const uint64_t *b, int n) {
    uint64_t c = 0; for (int i = 0; i < n; i++) { const AuU128 t = (AuU128)a[i] - b[i] - c; r[i] = (uint64_t)t; c = (uint64_t)(t >> 64) & 1; } return c;
}
static uint64_t au_addn(uint64_t *r, const uint64_t *a, const uint64_t *b, int n) {
    uint64_t c = 0; for (int i = 0; i < n; i++) { const AuU128 t = (AuU128)a[i] + b[i] + c; r[i] = (uint64_t)t; c = (uint64_t)(t >> 64); } return c;
}
static void au_sel(uint64_t *r, const uint64_t *a, uint64_t bit, int n) { const uint64_t k = (uint64_t)0 - bit; for (int i = 0; i < n; i++) r[i] ^= k & (r[i] ^ a[i]); }      /* bit=1: r = a */
static void au_modadd(const AuMod *M, uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t t[AU_LIMBS], u[AU_LIMBS]; const uint64_t c = au_addn(t, a, b, M->n), d = au_subn(u, t, M->m, M->n);
    au_sel(t, u, c | (d ^ 1), M->n); memcpy(r, t, (size_t)M->n * 8);
}
static void au_modsub(const AuMod *M, uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t t[AU_LIMBS], u[AU_LIMBS]; const uint64_t c = au_subn(t, a, b, M->n);
    au_addn(u, t, M->m, M->n); au_sel(t, u, c, M->n); memcpy(r, t, (size_t)M->n * 8);
}
static void au_mul(const AuMod *M, uint64_t *r, const uint64_t *a, const uint64_t *b) {      /* a*b/R mod m */
    const int n = M->n; uint64_t t[AU_LIMBS + 2] = {0}, u[AU_LIMBS];
    for (int i = 0; i < n; i++) {
        uint64_t c = 0;
        for (int j = 0; j < n; j++) { const AuU128 x = (AuU128)a[j] * b[i] + t[j] + c; t[j] = (uint64_t)x; c = (uint64_t)(x >> 64); }
        AuU128 x = (AuU128)t[n] + c; t[n] = (uint64_t)x; t[n + 1] = (uint64_t)(x >> 64);
        const uint64_t q = t[0] * M->k0;
        x = (AuU128)q * M->m[0] + t[0]; c = (uint64_t)(x >> 64);
        for (int j = 1; j < n; j++) { x = (AuU128)q * M->m[j] + t[j] + c; t[j - 1] = (uint64_t)x; c = (uint64_t)(x >> 64); }
        x = (AuU128)t[n] + c; t[n - 1] = (uint64_t)x; t[n] = t[n + 1] + (uint64_t)(x >> 64);
    }
    const uint64_t d = au_subn(u, t, M->m, n);
    au_sel(t, u, t[n] | (d ^ 1), n); memcpy(r, t, (size_t)n * 8);
}
static int au_limbs(uint64_t *r, int n, const uint8_t *p, size_t len) {      /* big-endian -> palavras; 0 se nao cabe */
    while (len && !*p) { p++; len--; }
    if (len > (size_t)n * 8) return 0;
    memset(r, 0, (size_t)n * 8);
    for (size_t i = 0; i < len; i++) r[i / 8] |= (uint64_t)p[len - 1 - i] << (8 * (i % 8));
    return 1;
}
static void au_bytes(uint8_t *p, size_t len, const uint64_t *a) { for (size_t i = 0; i < len; i++) p[len - 1 - i] = (uint8_t)(a[i / 8] >> (8 * (i % 8))); }
static int au_modset(AuMod *M, const uint8_t *p, size_t len) {
    while (len && !*p) { p++; len--; }
    if (!len || len > AU_LIMBS * 8 || !(p[len - 1] & 1)) return 0;
    memset(M, 0, sizeof *M); M->n = (int)((len + 7) / 8); au_limbs(M->m, M->n, p, len);
    uint64_t k = 1; for (int i = 0; i < 6; i++) k *= 2 - M->m[0] * k;
    M->k0 = (uint64_t)0 - k;
    uint64_t x[AU_LIMBS] = {1};
    if (M->n == 1 && M->m[0] == 1) return 0;
    for (int i = 0; i < 128 * M->n; i++) { if (i == 64 * M->n) memcpy(M->one, x, sizeof x); au_modadd(M, x, x, x); }
    memcpy(M->rr, x, sizeof x);
    return 1;
}
static void au_enter(const AuMod *M, uint64_t *r, const uint64_t *a) { au_mul(M, r, a, M->rr); }
static void au_leave(const AuMod *M, uint64_t *r, const uint64_t *a) { uint64_t o[AU_LIMBS] = {1}; au_mul(M, r, a, o); }
static void au_pow(const AuMod *M, uint64_t *r, const uint64_t *a, const uint8_t *e, size_t en) {      /* expoente publico */
    uint64_t t[AU_LIMBS], b[AU_LIMBS]; memcpy(t, M->one, (size_t)M->n * 8); memcpy(b, a, (size_t)M->n * 8);
    for (size_t i = 0; i < en * 8; i++) { au_mul(M, t, t, t); if (e[i / 8] >> (7 - i % 8) & 1) au_mul(M, t, t, b); }
    memcpy(r, t, (size_t)M->n * 8);
}
static void au_inv(const AuMod *M, uint64_t *r, const uint64_t *a) {      /* m primo: a^(m-2); inverso de 0 da 0 */
    uint8_t e[AU_LIMBS * 8]; uint64_t two[AU_LIMBS] = {2}, t[AU_LIMBS]; au_subn(t, M->m, two, M->n);
    au_bytes(e, (size_t)M->n * 8, t); au_pow(M, r, a, e, (size_t)M->n * 8);
}
static uint64_t au_nz(const uint64_t *a, int n) { uint64_t d = 0; for (int i = 0; i < n; i++) d |= a[i]; return (d | ((uint64_t)0 - d)) >> 63; }      /* 1 se nao e zero */
static int au_less(const uint64_t *a, const uint64_t *b, int n) { uint64_t t[AU_LIMBS]; return (int)au_subn(t, a, b, n); }

/* ---- curvas P-256 e P-384 (a = -3), coordenadas projetivas, soma completa (Renes, Costello e Batina 2016, algoritmo 4) ---- */
enum { AU_P256 = 1, AU_P384 };
typedef struct { uint64_t x[6], y[6], z[6]; } AuPt;
typedef struct { uint64_t v[6]; } AuSc;                       /* escalar modulo a ordem, na forma de Montgomery */
typedef struct { int id, nb; AuMod p, q; uint64_t b[6]; AuPt g; } AuCurve;
static size_t au_unhex(const char *h, uint8_t *o, size_t cap) {
    size_t n = 0;
    for (; h[0] && h[1] && n < cap; h += 2) { unsigned v; char t[3] = { h[0], h[1], 0 }; if (sscanf(t, "%2x", &v) != 1) return 0; o[n++] = (uint8_t)v; }
    return n;
}
static void au_curve_init(AuCurve *c, int id, const char *const k[5]) {
    uint8_t t[48]; uint64_t v[6]; size_t n = au_unhex(k[0], t, 48); c->id = id; c->nb = (int)n; au_modset(&c->p, t, n);
    au_unhex(k[1], t, 48); au_modset(&c->q, t, n);
    uint64_t *d[3] = { c->b, c->g.x, c->g.y };
    for (int i = 0; i < 3; i++) { au_unhex(k[2 + i], t, 48); au_limbs(v, c->p.n, t, n); au_enter(&c->p, d[i], v); }
    memcpy(c->g.z, c->p.one, 48);
}
static AuCurve g_au_curve[2];
__attribute__((constructor)) static void au_curves(void) {      /* antes do main: sem corrida entre as threads do servidor */
    static const char *const A[5] = { "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff", "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551",
        "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b", "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296", "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5" };
    static const char *const B[5] = { "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff",
        "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973", "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef",
        "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7", "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f" };
    au_curve_init(&g_au_curve[0], AU_P256, A); au_curve_init(&g_au_curve[1], AU_P384, B);
}
static const AuCurve *au_curve(int id) { return &g_au_curve[id - 1]; }
static void au_ptadd(const AuCurve *c, AuPt *r, const AuPt *a, const AuPt *b) {
    const AuMod *M = &c->p; uint64_t t0[6], t1[6], t2[6], t3[6], t4[6], X[6], Y[6], Z[6];
#define AU_M(r, a, b) au_mul(M, r, a, b);
#define AU_A(r, a, b) au_modadd(M, r, a, b);
#define AU_S(r, a, b) au_modsub(M, r, a, b);
    AU_M(t0, a->x, b->x) AU_M(t1, a->y, b->y) AU_M(t2, a->z, b->z) AU_A(t3, a->x, a->y) AU_A(t4, b->x, b->y) AU_M(t3, t3, t4) AU_A(t4, t0, t1) AU_S(t3, t3, t4)
    AU_A(t4, a->y, a->z) AU_A(X, b->y, b->z) AU_M(t4, t4, X) AU_A(X, t1, t2) AU_S(t4, t4, X) AU_A(X, a->x, a->z) AU_A(Y, b->x, b->z) AU_M(X, X, Y)
    AU_A(Y, t0, t2) AU_S(Y, X, Y) AU_M(Z, c->b, t2) AU_S(X, Y, Z) AU_A(Z, X, X) AU_A(X, X, Z) AU_S(Z, t1, X) AU_A(X, t1, X) AU_M(Y, c->b, Y)
    AU_A(t1, t2, t2) AU_A(t2, t1, t2) AU_S(Y, Y, t2) AU_S(Y, Y, t0) AU_A(t1, Y, Y) AU_A(Y, t1, Y) AU_A(t1, t0, t0) AU_A(t0, t1, t0) AU_S(t0, t0, t2)
    AU_M(t1, t4, Y) AU_M(t2, t0, Y) AU_M(Y, X, Z) AU_A(Y, Y, t2) AU_M(X, t3, X) AU_S(X, X, t1) AU_M(Z, t4, Z) AU_M(t1, t3, t0) AU_A(Z, Z, t1)
#undef AU_M
#undef AU_A
#undef AU_S
    memcpy(r->x, X, 48); memcpy(r->y, Y, 48); memcpy(r->z, Z, 48);
}
static void au_ptzero(const AuCurve *c, AuPt *r) { memset(r, 0, sizeof *r); memcpy(r->y, c->p.one, 48); }
static void au_ptmul(const AuCurve *c, AuPt *r, const AuSc *k, const AuPt *p) {      /* mesma sequencia de contas para qualquer escalar */
    uint64_t e[6]; AuPt a, t, P = *p; au_leave(&c->q, e, k->v); au_ptzero(c, &a);
    for (int i = c->nb * 8 - 1; i >= 0; i--) { au_ptadd(c, &a, &a, &a); au_ptadd(c, &t, &a, &P); const uint64_t b = e[i / 64] >> (i % 64) & 1; au_sel(a.x, t.x, b, 6); au_sel(a.y, t.y, b, 6); au_sel(a.z, t.z, b, 6); }
    *r = a; au_wipe(e, sizeof e); au_wipe(&t, sizeof t);
}
static void au_ptneg(const AuCurve *c, AuPt *p) { const uint64_t z[6] = {0}; au_modsub(&c->p, p->y, z, p->y); }
static int au_ptinf(const AuCurve *c, const AuPt *p) { return !au_nz(p->z, c->p.n); }
static int au_pteq(const AuCurve *c, const AuPt *a, const AuPt *b) { AuPt t = *b; au_ptneg(c, &t); au_ptadd(c, &t, a, &t); return au_ptinf(c, &t); }
static void au_ycube(const AuCurve *c, uint64_t *r, const uint64_t *x) {      /* x^3 - 3x + b */
    const AuMod *M = &c->p; uint64_t t[6], u[6]; au_mul(M, t, x, x); au_mul(M, t, t, x); au_modadd(M, u, x, x); au_modadd(M, u, u, x); au_modsub(M, t, t, u); au_modadd(M, r, t, c->b);
}
static void au_sqrt(const AuCurve *c, uint64_t *r, const uint64_t *a) {      /* p = 3 mod 4: a^((p+1)/4); quem chama confere o quadrado */
    uint64_t e[6], o[6] = {1}; uint8_t b[48]; const int n = c->p.n; au_addn(e, c->p.m, o, n);
    for (int k = 0; k < 2; k++) for (int i = 0; i < n; i++) e[i] = e[i] >> 1 | (i + 1 < n ? e[i + 1] << 63 : 0);
    au_bytes(b, (size_t)n * 8, e); au_pow(&c->p, r, a, b, (size_t)n * 8);
}
/* ponto -> SEC1 (comprimido: 1+nb; inteiro: 1+2nb). Devolve o tamanho; 0 = ponto no infinito */
static size_t au_ptput(const AuCurve *c, uint8_t *o, const AuPt *p, int comp) {
    uint64_t zi[6], x[6], y[6]; const size_t nb = (size_t)c->nb;
    if (au_ptinf(c, p)) return 0;
    au_inv(&c->p, zi, p->z); au_mul(&c->p, x, p->x, zi); au_leave(&c->p, x, x); au_mul(&c->p, y, p->y, zi); au_leave(&c->p, y, y);
    au_bytes(o + 1, nb, x);
    if (comp) { o[0] = (uint8_t)(2 + (y[0] & 1)); return 1 + nb; }
    o[0] = 4; au_bytes(o + 1 + nb, nb, y); return 1 + 2 * nb;
}
/* SEC1 -> ponto: coordenada fora do campo, ponto fora da curva, infinito e forma hibrida sao recusados */
static int au_ptget(const AuCurve *c, AuPt *p, const uint8_t *s, size_t n) {
    const size_t nb = (size_t)c->nb; uint64_t x[6] = {0}, y[6] = {0}, t[6], u[6];
    if (!(n == 1 + nb && (s[0] == 2 || s[0] == 3)) && !(n == 1 + 2 * nb && s[0] == 4)) return 0;
    if (!au_limbs(x, c->p.n, s + 1, nb) || !au_less(x, c->p.m, c->p.n)) return 0;
    au_enter(&c->p, x, x); au_ycube(c, t, x);
    if (s[0] == 4) { if (!au_limbs(y, c->p.n, s + 1 + nb, nb) || !au_less(y, c->p.m, c->p.n)) return 0; au_enter(&c->p, y, y); }
    else { au_sqrt(c, y, t); au_leave(&c->p, u, y); if ((u[0] & 1) != (s[0] & 1)) { const uint64_t z[6] = {0}; au_modsub(&c->p, y, z, y); } }
    au_mul(&c->p, u, y, y);
    if (memcmp(u, t, (size_t)c->p.n * 8)) return 0;
    memset(p, 0, sizeof *p); memcpy(p->x, x, 48); memcpy(p->y, y, 48); memcpy(p->z, c->p.one, 48);
    return 1;
}
/* ---- escalares ---- */
static int au_scget(const AuCurve *c, AuSc *r, const uint8_t *b, size_t n) {      /* recusa valor >= ordem */
    uint64_t t[6] = {0}; if (n != (size_t)c->nb || !au_limbs(t, c->q.n, b, n) || !au_less(t, c->q.m, c->q.n)) return 0;
    memset(r, 0, sizeof *r); au_enter(&c->q, r->v, t); au_wipe(t, sizeof t); return 1;
}
static void au_scput(const AuCurve *c, uint8_t *o, const AuSc *a) { uint64_t t[6]; au_leave(&c->q, t, a->v); au_bytes(o, (size_t)c->nb, t); au_wipe(t, sizeof t); }
static void au_scadd(const AuCurve *c, AuSc *r, const AuSc *a, const AuSc *b) { au_modadd(&c->q, r->v, a->v, b->v); }
static void au_scsub(const AuCurve *c, AuSc *r, const AuSc *a, const AuSc *b) { au_modsub(&c->q, r->v, a->v, b->v); }
static void au_scmul(const AuCurve *c, AuSc *r, const AuSc *a, const AuSc *b) { au_mul(&c->q, r->v, a->v, b->v); }
static void au_scinv(const AuCurve *c, AuSc *r, const AuSc *a) { au_inv(&c->q, r->v, a->v); }
static int au_sczero(const AuCurve *c, const AuSc *a) { return !au_nz(a->v, c->q.n); }
static void au_scint(const AuCurve *c, AuSc *r, uint64_t v) { uint64_t t[6] = {v}; memset(r, 0, sizeof *r); au_enter(&c->q, r->v, t); }
/* bytes quaisquer reduzidos modulo m, na forma de Montgomery (hash_to_field: 48 bytes) */
static void au_reduce(const AuMod *M, uint64_t *r, const uint8_t *b, size_t n) {
    uint64_t acc[AU_LIMBS] = {0}, d[AU_LIMBS] = {0}, k[AU_LIMBS] = {256}; au_enter(M, k, k);
    for (size_t i = 0; i < n; i++) { memset(d, 0, sizeof d); d[0] = b[i]; au_enter(M, d, d); au_mul(M, acc, acc, k); au_modadd(M, acc, acc, d); }
    memcpy(r, acc, (size_t)M->n * 8); au_wipe(acc, sizeof acc); au_wipe(d, sizeof d);
}
static void au_screduce(const AuCurve *c, AuSc *r, const uint8_t *b, size_t n) { memset(r, 0, sizeof *r); au_reduce(&c->q, r->v, b, n); }
static void au_scrand(const AuCurve *c, AuSc *r) { uint8_t b[48]; do { au_random(b, (size_t)c->nb); } while (!au_scget(c, r, b, (size_t)c->nb) || au_sczero(c, r)); au_wipe(b, sizeof b); }
static void au_gmul(const AuCurve *c, AuPt *r, const AuSc *k) { au_ptmul(c, r, k, &c->g); }

/* ---- ECDSA: verifica com a chave ja validada por au_ptget; assina com o nonce deterministico da RFC 6979 (P-256, SHA-256) ---- */
static void au_hashsc(const AuCurve *c, AuSc *r, const uint8_t *h, size_t hn) { if (hn > (size_t)c->nb) hn = (size_t)c->nb; au_screduce(c, r, h, hn); }
static int au_ecdsa_verify(const AuCurve *c, const AuPt *Q, const uint8_t *h, size_t hn, const uint8_t *r, const uint8_t *s) {
    AuSc R, S, e, u1, u2; AuPt a, b; uint8_t x[97]; const size_t nb = (size_t)c->nb;
    if (!au_scget(c, &R, r, nb) || !au_scget(c, &S, s, nb) || au_sczero(c, &R) || au_sczero(c, &S)) return 0;
    au_hashsc(c, &e, h, hn); au_scinv(c, &S, &S); au_scmul(c, &u1, &e, &S); au_scmul(c, &u2, &R, &S);
    au_gmul(c, &a, &u1); au_ptmul(c, &b, &u2, Q); au_ptadd(c, &a, &a, &b);
    if (!au_ptput(c, x, &a, 1)) return 0;
    AuSc X; au_screduce(c, &X, x + 1, nb);
    return !memcmp(X.v, R.v, (size_t)c->q.n * 8);
}
static int au_ecdsa_sign(const AuSc *d, const uint8_t h[32], uint8_t sig[64]) {
    const AuCurve *c = au_curve(AU_P256); uint8_t K[32] = {0}, V[32], seed[64], x[33]; AuSc e, k, r, s; AuPt R; int ok = 0;
    au_scput(c, seed, d); au_hashsc(c, &e, h, 32); au_scput(c, seed + 32, &e); memset(V, 1, 32);
    for (uint8_t i = 0; i < 2; i++) {
        AuHmac m; au_minit(&m, AU_SHA256, K, 32); au_madd(&m, V, 32); au_madd(&m, &i, 1); au_madd(&m, seed, 64); au_mend(&m, K);
        au_hmac(AU_SHA256, K, 32, V, 32, V);
    }
    for (int tries = 0; tries < 64 && !ok; tries++) {
        au_hmac(AU_SHA256, K, 32, V, 32, V);
        if (au_scget(c, &k, V, 32) && !au_sczero(c, &k)) {
            au_gmul(c, &R, &k); au_ptput(c, x, &R, 1); au_screduce(c, &r, x + 1, 32);
            au_scmul(c, &s, &r, d); au_scadd(c, &s, &s, &e); au_scinv(c, &k, &k); au_scmul(c, &s, &s, &k);
            if (!au_sczero(c, &r) && !au_sczero(c, &s)) { au_scput(c, sig, &r); au_scput(c, sig + 32, &s); ok = 1; }
        }
        if (!ok) { AuHmac m; const uint8_t z = 0; au_minit(&m, AU_SHA256, K, 32); au_madd(&m, V, 32); au_madd(&m, &z, 1); au_mend(&m, K); au_hmac(AU_SHA256, K, 32, V, 32, V); }
    }
    au_wipe(K, 32); au_wipe(V, 32); au_wipe(seed, 64); au_wipe(&k, sizeof k);
    return ok;
}

/* ---- RSA: so verificacao. n de 2048 a 4096 bits, e impar >= 3 ---- */
static int au_rsa_open(const uint8_t *n, size_t nn, const uint8_t *e, size_t en, const uint8_t *sig, size_t sn, uint8_t *em) {
    AuMod M; uint64_t s[AU_LIMBS];
    while (nn && !*n) { n++; nn--; }
    while (en && !*e) { e++; en--; }
    if (nn < 256 || nn > 512 || !(n[0] & 0x80) || !en || en > 8 || !(e[en - 1] & 1) || (en == 1 && e[0] < 3) || sn != nn || !au_modset(&M, n, nn)) return 0;
    if (!au_limbs(s, M.n, sig, sn) || !au_less(s, M.m, M.n)) return 0;
    au_enter(&M, s, s); au_pow(&M, s, s, e, en); au_leave(&M, s, s); au_bytes(em, nn, s);
    return (int)nn;
}
static int au_rsa_pkcs1(int alg, const uint8_t *n, size_t nn, const uint8_t *e, size_t en, const uint8_t *h, const uint8_t *sig, size_t sn) {
    /* monta o bloco esperado e compara inteiro: nada do bloco recebido e interpretado (o erro classico de Bleichenbacher 2006) */
    static const uint8_t pre[15] = { 0x30, 0, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0 };
    uint8_t em[512], want[512]; const int hl = au_hlen(alg), k = au_rsa_open(n, nn, e, en, sig, sn, em);
    if (!k || alg < AU_SHA256) return 0;
    uint8_t *t = want + k - hl - 19; memset(want, 0xff, (size_t)k); want[0] = 0; want[1] = 1; t[-1] = 0;
    memcpy(t, pre, 15); t[1] = (uint8_t)(17 + hl); t[14] = (uint8_t)(alg - AU_SHA256 + 1); t[15] = 5; t[16] = 0; t[17] = 4; t[18] = (uint8_t)hl; memcpy(t + 19, h, (size_t)hl);
    return au_eq(em, want, (size_t)k);
}
static int au_rsa_pss(int alg, const uint8_t *n, size_t nn, const uint8_t *e, size_t en, const uint8_t *mh, const uint8_t *sig, size_t sn) {      /* sal do tamanho do hash (RFC 7518) */
    uint8_t em[512], t[64]; const int hl = au_hlen(alg), k = au_rsa_open(n, nn, e, en, sig, sn, em), db = k - hl - 1;
    if (!k || em[k - 1] != 0xbc || (em[0] & 0x80)) return 0;
    const uint8_t *H = em + db;
    for (int i = 0, c = 0; i < db; c++) { AuHash x; uint8_t cb[4]; au_wbe(cb, (uint64_t)c, 4); au_hinit(&x, alg); au_hadd(&x, H, (size_t)hl); au_hadd(&x, cb, 4); au_hend(&x, t); for (int j = 0; j < hl && i < db; j++, i++) em[i] ^= t[j]; }
    em[0] &= 0x7f;
    unsigned bad = 0; for (int i = 0; i < db - hl - 1; i++) bad |= em[i];
    if (bad || em[db - hl - 1] != 1) return 0;
    AuHash x; const uint8_t z[8] = {0}; au_hinit(&x, alg); au_hadd(&x, z, 8); au_hadd(&x, mh, (size_t)hl); au_hadd(&x, em + db - hl, (size_t)hl); au_hend(&x, t);
    return au_eq(t, H, (size_t)hl);
}

/* ---- RFC 9380: expand_message_xmd e hash_to_curve P256_XMD:SHA-256_SSWU_RO_ ---- */
static void au_xmd(const void *msg, size_t mn, const void *dst, size_t dn, uint8_t *out, size_t n) {
    uint8_t b0[32], b[32] = {0}, z[64] = {0}, l[3] = { (uint8_t)(n >> 8), (uint8_t)n, 0 }, dl = (uint8_t)dn; AuHash h;
    if (dn > 255 || n > 255 * 32) die("xmd: tamanho");
    au_hinit(&h, AU_SHA256); au_hadd(&h, z, 64); au_hadd(&h, msg, mn); au_hadd(&h, l, 3); au_hadd(&h, dst, dn); au_hadd(&h, &dl, 1); au_hend(&h, b0);
    for (uint8_t i = 1; n; i++) {
        for (int j = 0; j < 32; j++) b[j] ^= b0[j];
        au_hinit(&h, AU_SHA256); au_hadd(&h, b, 32); au_hadd(&h, &i, 1); au_hadd(&h, dst, dn); au_hadd(&h, &dl, 1); au_hend(&h, b);
        const size_t k = n < 32 ? n : 32; memcpy(out, b, k); out += k; n -= k;
    }
    au_wipe(b0, 32);
}
static void au_sswu(const AuCurve *c, AuPt *r, const uint64_t *u) {      /* calcula os dois candidatos e escolhe sem desvio: u pode vir de uma senha */
    const AuMod *M = &c->p; uint64_t Z[6] = {10}, A[6] = {3}, zero[6] = {0}, zu[6], tv[6], x1[6], x2[6], g1[6], g2[6], y1[6], y2[6], t[6], q[6];
    au_enter(M, Z, Z); au_modsub(M, Z, zero, Z); au_enter(M, A, A); au_modsub(M, A, zero, A);
    au_mul(M, zu, u, u); au_mul(M, zu, zu, Z); au_mul(M, tv, zu, zu); au_modadd(M, tv, tv, zu);
    const uint64_t nz = au_nz(tv, 4);
    au_inv(M, t, tv); au_modadd(M, t, t, M->one); au_inv(M, q, A); au_mul(M, q, q, c->b); au_modsub(M, q, zero, q); au_mul(M, x1, q, t);      /* -B/A (1 + 1/tv) */
    au_mul(M, t, Z, A); au_inv(M, t, t); au_mul(M, t, t, c->b); au_sel(x1, t, nz ^ 1, 4);                                                          /* tv = 0: B/(ZA) */
    au_mul(M, x2, zu, x1); au_ycube(c, g1, x1); au_ycube(c, g2, x2); au_sqrt(c, y1, g1); au_sqrt(c, y2, g2);
    au_mul(M, t, y1, y1); au_modsub(M, t, t, g1); const uint64_t second = au_nz(t, 4);
    au_sel(x1, x2, second, 4); au_sel(y1, y2, second, 4);
    uint64_t a[6], b[6]; au_leave(M, a, u); au_leave(M, b, y1); au_modsub(M, t, zero, y1); au_sel(y1, t, (a[0] ^ b[0]) & 1, 4);
    memset(r, 0, sizeof *r); memcpy(r->x, x1, 32); memcpy(r->y, y1, 32); memcpy(r->z, M->one, 32);
}
static void au_h2c(AuPt *r, const void *msg, size_t n, const void *dst, size_t dn) {
    const AuCurve *c = au_curve(AU_P256); uint8_t b[96]; uint64_t u[6] = {0}; AuPt a, d;
    au_xmd(msg, n, dst, dn, b, 96); au_reduce(&c->p, u, b, 48); au_sswu(c, &a, u); au_reduce(&c->p, u, b + 48, 48); au_sswu(c, &d, u); au_ptadd(c, r, &a, &d); au_wipe(b, 96);
}
static void au_h2s(AuSc *r, const void *msg, size_t n, const void *dst, size_t dn) { uint8_t b[48]; au_xmd(msg, n, dst, dn, b, 48); au_screduce(au_curve(AU_P256), r, b, 48); au_wipe(b, 48); }
