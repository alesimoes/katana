/* Alocador buddy: blocos em potencias de 2, divididos ao alocar e fundidos com o vizinho ao liberar.
 * O endereco do vizinho de um bloco de ordem k e off ^ (1 << k). A ordem de cada bloco fica fora da area. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define BD_MIN 5                      /* menor bloco: 32 bytes */
#define BD_MAX 16                     /* area: 64 KiB */
#define BD_UNITS (1 << (BD_MAX - BD_MIN))
typedef struct { _Alignas(64) uint8_t mem[1 << BD_MAX]; int32_t head[BD_MAX + 1], next[BD_UNITS], prev[BD_UNITS]; int8_t state[BD_UNITS]; } Buddy;
/* state: 0 = meio de um bloco, k = livre de ordem k, -k = ocupado de ordem k */

static void bd_link(Buddy *b, int u, int k) { b->state[u] = (int8_t)k; b->prev[u] = -1; b->next[u] = b->head[k]; if (b->head[k] >= 0) b->prev[b->head[k]] = u; b->head[k] = u; }
static void bd_unlink(Buddy *b, int u, int k) {
    if (b->prev[u] >= 0) b->next[b->prev[u]] = b->next[u]; else b->head[k] = b->next[u];
    if (b->next[u] >= 0) b->prev[b->next[u]] = b->prev[u];
    b->state[u] = 0;
}
void buddy_init(Buddy *b) { memset(b->state, 0, sizeof b->state); for (int k = 0; k <= BD_MAX; k++) b->head[k] = -1; bd_link(b, 0, BD_MAX); }
void *buddy_alloc(Buddy *b, size_t n) {
    int k = BD_MIN, j; while (k <= BD_MAX && ((size_t)1 << k) < n) k++;
    for (j = k; j <= BD_MAX && b->head[j] < 0; j++) { }
    if (j > BD_MAX) return NULL;
    int u = b->head[j]; bd_unlink(b, u, j);
    while (j > k) { j--; bd_link(b, u + (1 << (j - BD_MIN)), j); }       /* devolve a metade de cima */
    b->state[u] = (int8_t)-k; return b->mem + ((size_t)u << BD_MIN);
}
/* 0 = ponteiro invalido ou ja liberado */
int buddy_free(Buddy *b, void *p) {
    if (!p) return 1;
    uintptr_t off = (uintptr_t)p - (uintptr_t)b->mem;
    if (off >= sizeof b->mem || off % (1 << BD_MIN) || b->state[off >> BD_MIN] >= 0) return 0;
    int u = (int)(off >> BD_MIN), k = -b->state[u]; b->state[u] = 0;
    for (; k < BD_MAX; k++) {
        int v = u ^ (1 << (k - BD_MIN)); if (b->state[v] != k) break;    /* vizinho ocupado ou dividido */
        bd_unlink(b, v, k); if (v < u) u = v;
    }
    bd_link(b, u, k); return 1;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static Buddy b; buddy_init(&b); void *p[300] = {0}; size_t n[300]; unsigned s = 1; int fails = 0;
    void *all = buddy_alloc(&b, 1 << BD_MAX); assert(all && !buddy_alloc(&b, 1)); assert(buddy_free(&b, all) && !buddy_free(&b, all) && !buddy_free(&b, b.mem + 1));
    assert(!buddy_alloc(&b, (1 << BD_MAX) + 1));
    for (int i = 0; i < 50000; i++) {
        s = s * 1103515245u + 12345u; int k = (s >> 8) % 300;
        if (p[k]) { for (size_t j = 0; j < n[k]; j++) assert(((uint8_t *)p[k])[j] == (uint8_t)k); assert(buddy_free(&b, p[k])); p[k] = NULL; }
        else { n[k] = 1 + (s >> 18) % 900; p[k] = buddy_alloc(&b, n[k]); if (p[k]) memset(p[k], k, n[k]); else fails++; }
    }
    assert(fails); for (int k = 0; k < 300; k++) assert(buddy_free(&b, p[k]));
    assert(buddy_alloc(&b, 1 << BD_MAX) == b.mem);           /* tudo fundiu de volta */
    puts("ok"); return 0;
}
