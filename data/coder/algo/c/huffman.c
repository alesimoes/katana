/* Codigo de Huffman canonico para bytes: basta guardar o comprimento de cada codigo (256 bytes) para reconstruir a tabela.
 * Comprimento limitado a 32 bits: as frequencias sao reduzidas a metade enquanto passar. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct { uint8_t len[256]; uint32_t code[256]; } Huff;

static int hf_lengths(const uint64_t *freq, uint8_t *len) {      /* devolve o maior comprimento */
    uint64_t w[511]; int up[511], n = 0, sym[256], alive[256], na, max = 0;
    memset(len, 0, 256);
    for (int i = 0; i < 256; i++) if (freq[i]) { sym[n] = i; w[n] = freq[i]; alive[n] = n; n++; }
    if (n == 1) { len[sym[0]] = 1; return 1; }
    int top = n; na = n;
    while (na > 1) {                                             /* junta os dois menores; O(256^2) basta */
        int a = 0, b = 1; if (w[alive[b]] < w[alive[a]]) { a = 1; b = 0; }
        for (int i = 2; i < na; i++) { if (w[alive[i]] < w[alive[a]]) { b = a; a = i; } else if (w[alive[i]] < w[alive[b]]) b = i; }
        w[top] = w[alive[a]] + w[alive[b]]; up[alive[a]] = up[alive[b]] = top;
        alive[a] = top++; alive[b] = alive[--na];
    }
    for (int i = 0; i < n; i++) { int d = 0; for (int x = i; x != top - 1; x = up[x]) d++; len[sym[i]] = (uint8_t)d; if (d > max) max = d; }
    return max;
}
static void hf_codes(Huff *h) {                                  /* canonico: por comprimento e depois por simbolo */
    uint32_t c = 0;
    for (int l = 1; l <= 32; l++, c <<= 1) for (int i = 0; i < 256; i++) if (h->len[i] == l) h->code[i] = c++;
}
/* grava bits do mais alto para o mais baixo; devolve os bytes, ou 0 se nao couber (n = 0 tambem da 0) */
size_t huff_encode(Huff *h, const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    uint64_t f[256] = {0}, acc = 0; int nb = 0; size_t o = 0;
    for (size_t i = 0; i < n; i++) f[in[i]]++;
    if (!n) { memset(h, 0, sizeof *h); return 0; }
    while (hf_lengths(f, h->len) > 32) for (int i = 0; i < 256; i++) f[i] = f[i] ? f[i] / 2 + 1 : 0;
    hf_codes(h);
    for (size_t i = 0; i < n; i++) {
        acc = acc << h->len[in[i]] | h->code[in[i]]; nb += h->len[in[i]];
        while (nb >= 8) { if (o == cap) return 0; nb -= 8; out[o++] = (uint8_t)(acc >> nb); }
    }
    if (nb) { if (o == cap) return 0; out[o++] = (uint8_t)(acc << (8 - nb)); }
    return o;
}
/* so h->len precisa estar preenchido; decodifica n bytes; 0 = dado invalido */
int huff_decode(const Huff *h, const uint8_t *in, size_t inlen, uint8_t *out, size_t n) {
    uint32_t cnt[33] = {0}, off[33]; uint8_t sym[256]; uint32_t k = 0; size_t bit = 0;
    for (int l = 1; l <= 32; l++) { off[l] = k; for (int i = 0; i < 256; i++) if (h->len[i] == l) { sym[k++] = (uint8_t)i; cnt[l]++; } }
    for (size_t i = 0; i < n; i++) {
        uint64_t code = 0, first = 0; int l;
        for (l = 1; l <= 32; l++) {
            if (bit >= inlen * 8) return 0;
            code = code << 1 | (in[bit / 8] >> (7 - bit % 8) & 1); bit++;
            if (code - first < cnt[l]) { out[i] = sym[off[l] + (code - first)]; break; }
            first = (first + cnt[l]) << 1;
        }
        if (l > 32) return 0;
    }
    return 1;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static uint8_t in[20000], enc[40000], dec[20000]; unsigned s = 1; Huff h, g;
    for (int t = 0; t < 60; t++) {
        size_t n = 1 + (size_t)t * 300;
        for (size_t i = 0; i < n; i++) { s = s * 1103515245u + 12345u; unsigned r = (s >> 8) % 1000; in[i] = t == 0 ? 7 : t % 3 == 0 ? (uint8_t)(s >> 16) : (uint8_t)(r * r / 20000); }
        size_t e = huff_encode(&h, in, n, enc, sizeof enc); assert(e);
        memset(&g, 0, sizeof g); memcpy(g.len, h.len, 256);
        assert(huff_decode(&g, enc, e, dec, n) && !memcmp(in, dec, n));
        assert(!huff_decode(&g, enc, e / 2, dec, n) || n < 9);
        if (t > 3 && t % 3) assert(e < n * 3 / 4);
    }
    uint64_t fib[256] = {1, 1}; for (int i = 2; i < 60; i++) fib[i] = fib[i - 1] + fib[i - 2];
    assert(hf_lengths(fib, h.len) > 32);                         /* caso que exige o limite */
    puts("ok"); return 0;
}
