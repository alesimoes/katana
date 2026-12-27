#include <stdlib.h>

typedef struct { int u, v, w; } Edge;

/* edge u -> v means u comes before v. Writes the order and returns how many nodes were placed:
 * fewer than n means there is a cycle. -1 if out of memory. O(V + E) */
int topological_sort(int n, int m, const Edge *e, int *order) {
    int *head = malloc(n * sizeof *head), *next = malloc((m ? m : 1) * sizeof *next), *deg = calloc(n, sizeof *deg);
    int t = -1;
    if (head && next && deg) {
        for (int i = 0; i < n; i++) head[i] = -1;
        for (int i = 0; i < m; i++) { next[i] = head[e[i].u]; head[e[i].u] = i; deg[e[i].v]++; }
        t = 0;
        for (int i = 0; i < n; i++) if (!deg[i]) order[t++] = i;
        for (int h = 0; h < t; h++)
            for (int i = head[order[h]]; i >= 0; i = next[i]) if (!--deg[e[i].v]) order[t++] = e[i].v;
    }
    free(head); free(next); free(deg);
    return t;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int t = 0; t < 1000; t++) {
        int n = 2 + rand() % 8, m = rand() % 15, order[9], pos[9], perm[9];
        Edge e[15];
        for (int i = 0; i < n; i++) perm[i] = i;
        for (int i = n - 1; i > 0; i--) { int j = rand() % (i + 1), x = perm[i]; perm[i] = perm[j]; perm[j] = x; }
        for (int i = 0; i < m; i++) {                    /* acyclic by construction */
            int a = rand() % (n - 1), b = a + 1 + rand() % (n - 1 - a);
            e[i] = (Edge){perm[a], perm[b], 0};
        }
        assert(topological_sort(n, m, e, order) == n);
        for (int i = 0; i < n; i++) pos[order[i]] = i;
        for (int i = 0; i < m; i++) assert(pos[e[i].u] < pos[e[i].v]);
    }
    Edge c[2] = {{0, 1, 0}, {1, 0, 0}};
    int o[2];
    assert(topological_sort(2, 2, c, o) == 0);
    puts("ok");
    return 0;
}
