/* Hash consistente com nos virtuais: ao entrar ou sair um servidor, so cerca de 1/n das chaves muda de lugar. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CH_VIRT 128                   /* pontos por servidor: mais pontos, carga mais igual */
#define CH_MAX 64
typedef struct { uint64_t pos; int node; } ChPoint;
typedef struct { ChPoint p[CH_MAX * CH_VIRT]; int n; } ChRing;      /* comece zerado */

static uint64_t ch_mix(uint64_t h) { h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ull; return h ^ h >> 33; }
static uint64_t ch_hash(const char *s) { uint64_t h = 1469598103934665603ull; while (*s) h = (h ^ (unsigned char)*s++) * 1099511628211ull; return ch_mix(h); }
static int ch_cmp(const void *a, const void *b) { const ChPoint *x = a, *y = b; return x->pos != y->pos ? (x->pos > y->pos) - (x->pos < y->pos) : (x->node > y->node) - (x->node < y->node); }
int ch_add(ChRing *r, int node) {                            /* node = identificador estavel do servidor; 0 = anel cheio */
    if (r->n + CH_VIRT > CH_MAX * CH_VIRT) return 0;
    for (int i = 0; i < CH_VIRT; i++) r->p[r->n++] = (ChPoint){ch_mix(((uint64_t)(uint32_t)node << 32 | (uint32_t)i) + 0x9e3779b97f4a7c15ull), node};
    qsort(r->p, (size_t)r->n, sizeof *r->p, ch_cmp); return 1;
}
void ch_remove(ChRing *r, int node) { int k = 0; for (int i = 0; i < r->n; i++) if (r->p[i].node != node) r->p[k++] = r->p[i]; r->n = k; }
/* escreve ate `want` servidores distintos (o primeiro e o dono, os outros sao replicas); devolve quantos */
int ch_lookup(const ChRing *r, const char *key, int *out, int want) {
    uint64_t h = ch_hash(key); int lo = 0, hi = r->n, k = 0;
    while (lo < hi) { int m = (lo + hi) / 2; if (r->p[m].pos < h) lo = m + 1; else hi = m; }
    for (int i = 0; i < r->n && k < want; i++) { int x = r->p[(lo + i) % r->n].node, dup = 0; for (int j = 0; j < k; j++) dup |= out[j] == x; if (!dup) out[k++] = x; }
    return k;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static ChRing r; static int own[20000]; int load[11] = {0}, moved = 0, o[5]; char k[16]; assert(ch_lookup(&r, "x", o, 1) == 0);
    for (int i = 0; i < 10; i++) assert(ch_add(&r, i));
    for (int i = 0; i < 20000; i++) { snprintf(k, sizeof k, "k%d", i); assert(ch_lookup(&r, k, o, 1) == 1); own[i] = o[0]; load[o[0]]++; }
    for (int i = 0; i < 10; i++) assert(load[i] > 1300 && load[i] < 2800);
    ch_add(&r, 10); for (int i = 0; i < 20000; i++) { snprintf(k, sizeof k, "k%d", i); ch_lookup(&r, k, o, 1); if (o[0] != own[i]) { assert(o[0] == 10); moved++; } }      /* so vai para o novo */
    assert(moved > 1000 && moved < 2800); ch_remove(&r, 10); ch_remove(&r, 3);
    for (int i = 0; i < 20000; i++) { snprintf(k, sizeof k, "k%d", i); assert(ch_lookup(&r, k, o, 3) == 3 && o[0] != o[1] && o[1] != o[2] && o[0] != o[2]); if (own[i] != 3) assert(o[0] == own[i]); }
    puts("ok"); return 0;
}
