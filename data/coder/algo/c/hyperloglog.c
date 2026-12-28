/* HyperLogLog: conta itens distintos com 2^P bytes; erro padrao perto de 1.04/sqrt(2^P) (P=12: 1.6%). Compile com -lm. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>

#define HLL_P 12
#define HLL_M (1 << HLL_P)
typedef struct { uint8_t r[HLL_M]; } Hll;     /* comece zerado */

static uint64_t hll_hash(const void *p, size_t n) {
    const unsigned char *s = p; uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) h = (h ^ s[i]) * 1099511628211ull;
    h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ull; return h ^ h >> 33;
}
void hll_add(Hll *h, const void *p, size_t n) {
    uint64_t x = hll_hash(p, n), rest = x << HLL_P; uint32_t i = (uint32_t)(x >> (64 - HLL_P));
    uint8_t rank = rest ? (uint8_t)(__builtin_clzll(rest) + 1) : 64 - HLL_P + 1;
    if (rank > h->r[i]) h->r[i] = rank;
}
double hll_count(const Hll *h) {
    double z = 0; int zero = 0;
    for (int i = 0; i < HLL_M; i++) { z += ldexp(1, -h->r[i]); zero += !h->r[i]; }
    double e = 0.7213 / (1 + 1.079 / HLL_M) * HLL_M * HLL_M / z;
    if (e <= 2.5 * HLL_M && zero) return HLL_M * log((double)HLL_M / zero);     /* poucos itens: contagem linear */
    return e;
}
/* a uniao de dois conjuntos e o maximo de cada registrador */
void hll_merge(Hll *a, const Hll *b) { for (int i = 0; i < HLL_M; i++) if (b->r[i] > a->r[i]) a->r[i] = b->r[i]; }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static Hll a, b; assert(hll_count(&a) == 0);
    for (int k = 0; k < 2; k++) for (int i = 0; i < 100; i++) hll_add(&a, &i, sizeof i);
    assert(fabs(hll_count(&a) - 100) < 5);
    for (int i = 0; i < 200000; i++) hll_add(&a, &i, sizeof i);
    for (int i = 100000; i < 300000; i++) hll_add(&b, &i, sizeof i);
    assert(fabs(hll_count(&a) / 200000 - 1) < 0.07);
    hll_merge(&a, &b); assert(fabs(hll_count(&a) / 300000 - 1) < 0.07);
    puts("ok"); return 0;
}
