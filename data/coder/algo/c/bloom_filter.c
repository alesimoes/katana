/* Filtro de Bloom: "talvez esteja" ou "com certeza nao esta". k posicoes tiradas de dois hashes (h1 + i*h2). Compile com -lm. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#define BL_LN2 0.69314718055994530942
typedef struct { uint64_t *bit, m; int k; } Bloom;

static uint64_t bl_hash(const void *p, size_t n, uint64_t seed) {
    const unsigned char *s = p; uint64_t h = 1469598103934665603ull ^ seed;
    for (size_t i = 0; i < n; i++) h = (h ^ s[i]) * 1099511628211ull;
    h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ull; return h ^ h >> 33;
}
/* n itens esperados, fp = taxa de falso positivo desejada (0 < fp < 1) */
int bl_init(Bloom *b, size_t n, double fp) {
    if (!n) n = 1;
    b->m = ((uint64_t)ceil(-(double)n * log(fp) / (BL_LN2 * BL_LN2)) + 63) / 64 * 64;
    b->k = (int)lround((double)b->m / (double)n * BL_LN2);
    if (b->k < 1) b->k = 1;
    if (b->k > 30) b->k = 30;
    b->bit = calloc(b->m / 64, 8); return b->bit != NULL;
}
void bl_add(Bloom *b, const void *p, size_t n) {
    uint64_t h = bl_hash(p, n, 0), g = bl_hash(p, n, 0x9e3779b97f4a7c15ull) | 1;
    for (int i = 0; i < b->k; i++, h += g) b->bit[h % b->m / 64] |= 1ull << (h % b->m % 64);
}
int bl_maybe(const Bloom *b, const void *p, size_t n) {
    uint64_t h = bl_hash(p, n, 0), g = bl_hash(p, n, 0x9e3779b97f4a7c15ull) | 1;
    for (int i = 0; i < b->k; i++, h += g) if (!(b->bit[h % b->m / 64] >> (h % b->m % 64) & 1)) return 0;
    return 1;
}
void bl_free(Bloom *b) { free(b->bit); }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    Bloom b; assert(bl_init(&b, 10000, 0.01)); int fp = 0;
    for (int i = 0; i < 10000; i++) bl_add(&b, &i, sizeof i);
    for (int i = 0; i < 10000; i++) assert(bl_maybe(&b, &i, sizeof i));
    for (int i = 10000; i < 110000; i++) fp += bl_maybe(&b, &i, sizeof i);
    assert(fp < 1500);                /* pedido 1%: perto de 1000 em 100000 */
    bl_free(&b); puts("ok"); return 0;
}
