#include <stdlib.h>

typedef struct { int u, v, w; } Edge;

/* comp[v] = component id; ids come in reverse topological order of the condensation.
 * Returns the number of components, or -1 if out of memory. Iterative, O(V + E) */
int tarjan_scc(int n, int m, const Edge *e, int *comp) {
    int *mem = calloc(5 * (size_t)n + 1, sizeof *mem), *head = malloc(n * sizeof *head), *next = malloc((m ? m : 1) * sizeof *next);
    int count = -1;
    if (mem && head && next) {
        int *index = mem, *low = mem + n, *stack = mem + 2 * n, *call = mem + 3 * n, *on = mem + 4 * n;
        int sp = 0, clock = 1;
        count = 0;
        for (int i = 0; i < n; i++) head[i] = -1;
        for (int i = 0; i < m; i++) { next[i] = head[e[i].u]; head[e[i].u] = i; }
        for (int r = 0; r < n; r++) {
            if (index[r]) continue;
            int top = 0;
            call[top++] = r; index[r] = low[r] = clock++; stack[sp++] = r; on[r] = 1;
            while (top) {
                int u = call[top - 1], i = head[u];
                if (i >= 0) {
                    int v = e[i].v;
                    head[u] = next[i];
                    if (!index[v]) { index[v] = low[v] = clock++; stack[sp++] = v; on[v] = 1; call[top++] = v; }
                    else if (on[v] && index[v] < low[u]) low[u] = index[v];
                    continue;
                }
                top--;
                if (top && low[u] < low[call[top - 1]]) low[call[top - 1]] = low[u];
                if (low[u] == index[u]) {
                    int v;
                    do { v = stack[--sp]; on[v] = 0; comp[v] = count; } while (v != u);
                    count++;
                }
            }
        }
    }
    free(mem); free(head); free(next);
    return count;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
static int random_graph(Edge *e, int n, int lo, int hi) {
    int m = rand() % (2 * n + 1);
    for (int i = 0; i < m; i++) e[i] = (Edge){rand() % n, rand() % n, lo + rand() % (hi - lo + 1)};
    return m;
}

int main(void) {
    for (int t = 0; t < 2000; t++) {
        int n = 1 + rand() % 7, comp[7], r[7][7] = {{0}};
        Edge e[15];
        int m = random_graph(e, n, 1, 1);
        for (int i = 0; i < n; i++) r[i][i] = 1;
        for (int i = 0; i < m; i++) r[e[i].u][e[i].v] = 1;
        for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (r[i][k] && r[k][j]) r[i][j] = 1;
        assert(tarjan_scc(n, m, e, comp) > 0);
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) assert((comp[i] == comp[j]) == (r[i][j] && r[j][i]));
        for (int i = 0; i < m; i++) assert(comp[e[i].u] >= comp[e[i].v]);
    }
    puts("ok");
    return 0;
}
