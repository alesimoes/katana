/* Dominadores imediatos (Cooper, Harvey e Kennedy) e fronteira de dominancia. O grafo vem como sucessores; bloco 0 = entrada. */
#include <stdint.h>
#include <string.h>

#define DM_MAX 64
typedef struct { int n, nsucc[DM_MAX], succ[DM_MAX][4]; } DmGraph;
typedef struct { int idom[DM_MAX]; uint64_t front[DM_MAX]; } DmResult;       /* idom -1 = inalcancavel; idom[0] = 0 */

static void dm_post(const DmGraph *g, int x, int *num, int *order, int *k) {
    num[x] = 0;
    for (int i = 0; i < g->nsucc[x]; i++) if (num[g->succ[x][i]] < 0) dm_post(g, g->succ[x][i], num, order, k);
    num[x] = *k; order[(*k)++] = x;
}
void dominators(const DmGraph *g, DmResult *r) {
    int num[DM_MAX], order[DM_MAX], k = 0; uint64_t pred[DM_MAX] = {0};
    memset(num, -1, sizeof num); memset(r->idom, -1, sizeof r->idom); memset(r->front, 0, sizeof r->front);
    dm_post(g, 0, num, order, &k);
    for (int i = 0; i < g->n; i++) if (num[i] >= 0) for (int j = 0; j < g->nsucc[i]; j++) pred[g->succ[i][j]] |= 1ull << i;
    r->idom[0] = 0;
    for (int changed = 1; changed;) {
        changed = 0;
        for (int i = k - 2; i >= 0; i--) {                       /* pos-ordem inversa, sem a entrada */
            int x = order[i], d = -1;
            for (uint64_t p = pred[x]; p; p &= p - 1) {
                int a = __builtin_ctzll(p);
                if (r->idom[a] < 0) continue;
                if (d < 0) { d = a; continue; }
                while (a != d) { while (num[a] < num[d]) a = r->idom[a]; while (num[d] < num[a]) d = r->idom[d]; }
            }
            if (r->idom[x] != d) { r->idom[x] = d; changed = 1; }
        }
    }
    for (int x = 0; x < g->n; x++) {
        if (r->idom[x] < 0) continue;
        for (uint64_t p = pred[x]; p; p &= p - 1)                /* sobe de cada predecessor ate o dominador de x */
            for (int a = __builtin_ctzll(p); (x == 0 || a != r->idom[x]); a = r->idom[a]) { r->front[a] |= 1ull << x; if (a == 0) break; }
    }
}
int dominates(const DmResult *r, int a, int b) { if (r->idom[b] < 0) return 0; while (b != a && b != 0) b = r->idom[b]; return a == b; }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static int reach(const DmGraph *g, int x, int avoid, char *seen) {
    if (x == avoid || seen[x]) return 0;
    seen[x] = 1; for (int i = 0; i < g->nsucc[x]; i++) reach(g, g->succ[x][i], avoid, seen);
    return 0;
}
int main(void) {
    unsigned s = 9;
    for (int t = 0; t < 400; t++) {
        DmGraph g = {.n = 12}; DmResult r;
        for (int i = 0; i < g.n; i++) { s = s * 1103515245u + 12345u; g.nsucc[i] = (s >> 8) % 3; for (int j = 0; j < g.nsucc[i]; j++) { s = s * 1103515245u + 12345u; g.succ[i][j] = (s >> 8) % 12; } }
        dominators(&g, &r);
        char all[DM_MAX] = {0}; reach(&g, 0, -1, all);
        static char dom[12][12]; memset(dom, 0, sizeof dom);     /* dom[a][b] por definicao: sem a, b fica inalcancavel */
        for (int a = 0; a < 12; a++) { char c[DM_MAX] = {0}; reach(&g, 0, a, c); for (int b = 0; b < 12; b++) dom[a][b] = all[b] && all[a] && !c[b]; }
        for (int a = 0; a < 12; a++) for (int b = 0; b < 12; b++) if (all[a] && all[b]) assert(dominates(&r, a, b) == dom[a][b]);
        for (int a = 0; a < 12; a++) for (int y = 0; y < 12; y++) {      /* fronteira: a domina um predecessor de y, mas nao y estritamente */
            int e = 0; for (int p = 0; p < 12; p++) for (int j = 0; j < g.nsucc[p]; j++) if (g.succ[p][j] == y && dom[a][p]) e = 1;
            e = e && !(dom[a][y] && a != y); assert((int)(r.front[a] >> y & 1) == e);
        }
    }
    puts("ok"); return 0;
}
