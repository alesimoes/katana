/* rANS por bytes: codificacao por entropia perto do limite de Shannon, com frequencias somando 2^12. Codifica de tras para
 * frente e decodifica para frente. O receptor precisa de freq (soma exata 4096) e de n. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define RA_BITS 12
#define RA_SUM (1u << RA_BITS)
#define RA_LOW (1u << 23)             /* estado sempre em [2^23, 2^31) */

/* ajusta as contagens para somar 4096, com no minimo 1 para quem aparece; n >= 1 */
void rans_model(const uint8_t *in, size_t n, uint16_t *freq) {
    uint64_t c[256] = {0}; int32_t sum = 0;
    for (size_t i = 0; i < n; i++) c[in[i]]++;
    for (int i = 0; i < 256; i++) { uint64_t f = c[i] * RA_SUM / n; freq[i] = (uint16_t)(c[i] && !f ? 1 : f); sum += freq[i]; }
    while (sum != (int32_t)RA_SUM) {                 /* acerta a sobra no simbolo mais frequente */
        int b = 0; for (int i = 1; i < 256; i++) if (freq[i] > freq[b]) b = i;
        int32_t d = (int32_t)RA_SUM - sum; if (d < 0 && -d > freq[b] / 2) d = -(freq[b] / 2);
        freq[b] = (uint16_t)(freq[b] + d); sum += d;
    }
}
/* escreve no FIM de out; os dados sao out[cap - devolvido .. cap); 0 = nao coube */
size_t rans_encode(const uint16_t *freq, const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    uint32_t cum[257] = {0}, x = RA_LOW; size_t o = cap;
    for (int i = 0; i < 256; i++) cum[i + 1] = cum[i] + freq[i];
    for (size_t i = n; i-- > 0;) {
        uint32_t f = freq[in[i]], lim = ((RA_LOW >> RA_BITS) << 8) * f;
        while (x >= lim) { if (!o) return 0; out[--o] = (uint8_t)x; x >>= 8; }
        x = ((x / f) << RA_BITS) + x % f + cum[in[i]];
    }
    if (o < 4) return 0;
    for (int i = 0; i < 4; i++) { out[--o] = (uint8_t)x; x >>= 8; }          /* fica em big endian */
    return cap - o;
}
/* 1 = ok e estado final confere */
int rans_decode(const uint16_t *freq, const uint8_t *in, size_t len, uint8_t *out, size_t n) {
    static _Thread_local uint8_t sym[RA_SUM]; uint32_t cum[257] = {0}, x = 0; size_t p = 0;
    for (int i = 0; i < 256; i++) { cum[i + 1] = cum[i] + freq[i]; if (cum[i + 1] > RA_SUM) return 0; memset(sym + cum[i], i, freq[i]); }
    if (cum[256] != RA_SUM || len < 4) return 0;
    while (p < 4) x = x << 8 | in[p++];
    for (size_t i = 0; i < n; i++) {
        uint32_t r = x & (RA_SUM - 1); uint8_t s = sym[r]; out[i] = s;
        x = freq[s] * (x >> RA_BITS) + r - cum[s];
        while (x < RA_LOW) { if (p == len) return 0; x = x << 8 | in[p++]; }
    }
    return x == RA_LOW && p == len;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void) {
    static uint8_t in[50000], enc[60000], dec[50000]; uint16_t f[256]; unsigned s = 1;
    for (int t = 0; t < 30; t++) {
        size_t n = 1 + (size_t)t * 1700;
        for (size_t i = 0; i < n; i++) { s = s * 1103515245u + 12345u; unsigned r = (s >> 8) % 1000; in[i] = t % 5 == 0 ? 9 : t % 5 == 1 ? (uint8_t)(s >> 16) : (uint8_t)(r * r / 30000); }
        rans_model(in, n, f); unsigned sum = 0; for (int i = 0; i < 256; i++) sum += f[i];
        assert(sum == RA_SUM);
        size_t k = rans_encode(f, in, n, enc, sizeof enc); assert(k);
        assert(rans_decode(f, enc + sizeof enc - k, k, dec, n) && !memcmp(in, dec, n));
        uint64_t c[256] = {0}; double h = 0; for (size_t i = 0; i < n; i++) c[in[i]]++;
        for (int i = 0; i < 256; i++) if (c[i]) h -= (double)c[i] * log2((double)c[i] / (double)n);
        assert((double)k <= h / 8 * 1.02 + 8);                   /* a ate 2% da entropia */
        assert(!rans_decode(f, enc + sizeof enc - k, k - 1, dec, n));
    }
    puts("ok"); return 0;
}
