/* LZ77 por bytes, com tabela de dispersao da ultima posicao de cada 4 bytes. Formato proprio, em sequencias:
 * [literais: varint][bytes][tamanho-4: varint][distancia: 2 bytes LE]; a ultima sequencia tem so os literais. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define LZ_BITS 14
#define LZ_WIN 65535
/* espaco de saida suficiente no pior caso */
size_t lz_bound(size_t n) { return n + n / 64 + 32; }
static size_t lz_put(uint8_t *o, size_t v) { size_t k = 0; while (v > 127) { o[k++] = (uint8_t)(v | 128); v >>= 7; } o[k++] = (uint8_t)v; return k; }
static uint32_t lz_read(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

/* out precisa de lz_bound(n) bytes; n ate 4 GiB */
size_t lz_compress(const uint8_t *in, size_t n, uint8_t *out) {
    static _Thread_local uint32_t tab[1 << LZ_BITS];     /* posicao + 1 */
    size_t i = 0, lit = 0, o = 0; memset(tab, 0, sizeof tab);
    while (i + 4 <= n) {
        uint32_t v = lz_read(in + i), *slot = &tab[v * 2654435761u >> (32 - LZ_BITS)]; size_t c = *slot; *slot = (uint32_t)(i + 1);
        if (!c || i - (c - 1) > LZ_WIN || lz_read(in + c - 1) != v) { i++; continue; }
        size_t m = c - 1, l = 4; while (i + l < n && in[m + l] == in[i + l]) l++;
        o += lz_put(out + o, i - lit); memcpy(out + o, in + lit, i - lit); o += i - lit;
        o += lz_put(out + o, l - 4); out[o++] = (uint8_t)(i - m); out[o++] = (uint8_t)((i - m) >> 8);
        i += l; lit = i;
    }
    o += lz_put(out + o, n - lit); if (n > lit) memcpy(out + o, in + lit, n - lit);
    return o + (n - lit);
}
static int lz_get(const uint8_t *in, size_t n, size_t *i, size_t *v) {
    *v = 0;
    for (int s = 0; s < 35; s += 7) { if (*i >= n) return 0; uint8_t b = in[(*i)++]; *v |= (size_t)(b & 127) << s; if (b < 128) return 1; }
    return 0;
}
/* confere todos os limites: entrada corrompida devolve -1, nunca escreve fora; senao, os bytes gerados */
ptrdiff_t lz_decompress(const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    size_t i = 0, o = 0, l, m;
    for (;;) {
        if (!lz_get(in, n, &i, &l) || l > n - i || l > cap - o) return -1;
        if (l) memcpy(out + o, in + i, l);
        i += l; o += l;
        if (i == n) return (ptrdiff_t)o;
        if (!lz_get(in, n, &i, &m) || n - i < 2) return -1;
        size_t d = in[i] | (size_t)in[i + 1] << 8; i += 2; m += 4;
        if (!d || d > o || m > cap - o) return -1;
        for (; m; m--, o++) out[o] = out[o - d];         /* byte a byte: a copia pode se sobrepor */
    }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static uint8_t in[100000], c[110000], d[100000]; unsigned s = 1;
    for (int t = 0; t < 40; t++) {
        size_t n = (size_t)t * 2500;
        for (size_t i = 0; i < n; i++) { s = s * 1103515245u + 12345u; in[i] = t % 4 == 0 ? (uint8_t)(s >> 16) : t % 4 == 1 ? 'a' : i > 300 && (s >> 8) % 50 ? in[i - 300] : (uint8_t)(s >> 16); }
        size_t k = lz_compress(in, n, c); assert(k <= lz_bound(n));
        assert(lz_decompress(c, k, d, n) == (ptrdiff_t)n && !memcmp(in, d, n));
        if (t % 4 == 1) assert(k < 40);
        if (n) assert(lz_decompress(c, k, d, n - 1) == -1);
        for (int f = 0; f < 200 && k; f++) { s = s * 1103515245u + 12345u; size_t p = (s >> 4) % k; uint8_t old = c[p]; c[p] = (uint8_t)(s >> 20); lz_decompress(c, k, d, n); c[p] = old; }
    }
    puts("ok"); return 0;
}
