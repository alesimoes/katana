/* Troca de paginas CLOCK (segunda chance): aproxima LRU com 1 bit por quadro, sem mover nada a cada acesso.
 * Quadro fixado (pin > 0) nunca sai. Procura linear por pagina; num cache grande, use uma tabela de dispersao. */

#define CK_N 64
typedef struct { long page[CK_N]; unsigned char used[CK_N], ref[CK_N], dirty[CK_N]; int pin[CK_N], n, hand; } Clock;   /* zere e defina n <= CK_N */

int clock_find(const Clock *c, long page) { for (int i = 0; i < c->n; i++) if (c->used[i] && c->page[i] == page) return i; return -1; }
/* devolve o quadro da pagina, ou -1 se todos estao fixados. *miss = 1: quem chama le a pagina do disco;
 * *evicted = pagina que saiu suja e precisa ser gravada antes, ou -1 */
int clock_get(Clock *c, long page, int *miss, long *evicted) {
    int f = clock_find(c, page); *evicted = -1; *miss = f < 0;
    if (f >= 0) { c->ref[f] = 1; return f; }
    for (int step = 0; step < 2 * c->n + 1; step++) {
        f = c->hand; c->hand = (c->hand + 1) % c->n;
        if (c->used[f] && c->pin[f]) continue;
        if (c->used[f] && c->ref[f]) { c->ref[f] = 0; continue; }          /* segunda chance */
        if (c->used[f] && c->dirty[f]) *evicted = c->page[f];
        c->used[f] = c->ref[f] = 1; c->dirty[f] = 0; c->pin[f] = 0; c->page[f] = page; return f;
    }
    return -1;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    Clock c = {.n = 3}; int m; long e;
    for (long p = 1; p <= 3; p++) { clock_get(&c, p, &m, &e); assert(m && e == -1); }
    clock_get(&c, 2, &m, &e); assert(!m);
    assert(clock_get(&c, 4, &m, &e) == 0 && m && clock_find(&c, 1) < 0);     /* todos com bit: volta completa, sai o 1 */
    clock_get(&c, 2, &m, &e); assert(!m);
    clock_get(&c, 5, &m, &e); assert(clock_find(&c, 2) >= 0 && clock_find(&c, 3) < 0);     /* 2 foi usada: fica; 3 sai */
    c.dirty[clock_find(&c, 4)] = 1; for (int i = 0; i < 3; i++) c.pin[i] = 1;
    assert(clock_get(&c, 6, &m, &e) == -1); c.pin[clock_find(&c, 4)] = 0;
    clock_get(&c, 6, &m, &e); assert(e == 4 && clock_find(&c, 6) >= 0);
    Clock d = {.n = 32}; unsigned s = 1; int hit = 0;        /* acesso enviesado: acerta bem mais que 32/256 */
    for (int i = 0; i < 20000; i++) { s = s * 1103515245u + 12345u; long p = (s >> 8) % 10 < 8 ? (s >> 16) % 24 : (s >> 16) % 256; clock_get(&d, p, &m, &e); hit += !m; }
    assert(hit > 13000); puts("ok"); return 0;
}
