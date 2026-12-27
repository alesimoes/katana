/* CRDT conjunto com remocao observada (OR-Set otimizado, sem marcas de apagado): replicas aceitam escritas sem coordenacao e
 * convergem ao trocar estado em qualquer ordem. Numa inclusao concorrente com uma remocao, a inclusao vence. */
#include <string.h>

#define OR_REP 4                      /* replicas */
#define OR_ITEMS 32                   /* universo de itens: 0..31 */
typedef struct { unsigned dot[OR_ITEMS][OR_REP]; unsigned seen[OR_REP]; } OrSet;    /* dot[x][r] = contador da inclusao viva vinda de r; zere */

int or_has(const OrSet *s, int x) { for (int r = 0; r < OR_REP; r++) if (s->dot[x][r]) return 1; return 0; }
void or_add(OrSet *s, int me, int x) { memset(s->dot[x], 0, sizeof s->dot[x]); s->dot[x][me] = ++s->seen[me]; }
void or_remove(OrSet *s, int x) { memset(s->dot[x], 0, sizeof s->dot[x]); }       /* apaga so o que esta replica ja viu */
/* junta b em a: comutativa, associativa e idempotente */
void or_merge(OrSet *a, const OrSet *b) {
    for (int x = 0; x < OR_ITEMS; x++) for (int r = 0; r < OR_REP; r++) {
        unsigned p = a->dot[x][r], q = b->dot[x][r]; if (p == q) continue;
        if (p && p <= b->seen[r]) p = 0;                     /* b ja viu essa inclusao e nao a tem: foi removida */
        if (q && q <= a->seen[r]) q = 0;
        a->dot[x][r] = p > q ? p : q;
    }
    for (int r = 0; r < OR_REP; r++) if (b->seen[r] > a->seen[r]) a->seen[r] = b->seen[r];
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    OrSet a = {0}, b = {0}, c; or_add(&a, 0, 5); or_merge(&b, &a); assert(or_has(&b, 5)); or_remove(&b, 5); or_merge(&a, &b); assert(!or_has(&a, 5));      /* remocao propaga */
    or_add(&a, 0, 7); or_merge(&b, &a); or_remove(&a, 7); or_add(&b, 1, 7); c = a; or_merge(&a, &b); or_merge(&b, &c); assert(or_has(&a, 7) && !memcmp(&a, &b, sizeof a));   /* inclusao concorrente vence */
    unsigned s = 1;
    for (int t = 0; t < 300; t++) {
        OrSet r[OR_REP]; memset(r, 0, sizeof r); static char tag[OR_REP][OR_ITEMS][400], dead[OR_REP][OR_ITEMS][400]; memset(tag, 0, sizeof tag); memset(dead, 0, sizeof dead); int nt = 0;
        for (int i = 0; i < 200 + 40; i++) {                  /* modelo de referencia: marcas unicas e marcas mortas */
            s = s * 1103515245u + 12345u; int k = (s >> 8) % OR_REP, x = (s >> 11) % 6, o = (s >> 16) % OR_REP, op = i < 200 ? (s >> 20) % 3 : 2;
            if (i >= 200) { k = (i - 200) % 4; o = (i - 200) / 4 % 4; }          /* no fim, todos trocam com todos */
            if (op == 0) { or_add(&r[k], k, x); tag[k][x][nt++] = 1; } else if (op == 1) { or_remove(&r[k], x); for (int g = 0; g < 400; g++) dead[k][x][g] |= tag[k][x][g]; }
            else { or_merge(&r[k], &r[o]); for (int y = 0; y < OR_ITEMS; y++) for (int g = 0; g < 400; g++) { tag[k][y][g] |= tag[o][y][g]; dead[k][y][g] |= dead[o][y][g]; } }
            for (int y = 0; y < 6; y++) { int live = 0; for (int g = 0; g < nt; g++) live |= tag[k][y][g] && !dead[k][y][g]; assert(or_has(&r[k], y) == live); }
        }
        for (int k = 1; k < OR_REP; k++) assert(!memcmp(&r[0], &r[k], sizeof r[0]));
    }
    puts("ok"); return 0;
}
