#include <stdlib.h>

typedef struct { int u, v, w; } Edge;

/* fewest edges from src in a directed graph; dist[v] = -1 if unreachable. O(V + E); returns -1 if out of memory */
int bfs(int n, int m, const Edge *e, int src, int *dist) {
    int *head = malloc(n * sizeof *head), *next = malloc((m ? m : 1) * sizeof *next), *q = malloc(n * sizeof *q);
    if (!head || !next || !q) { free(head); free(next); free(q); return -1; }
    for (int i = 0; i < n; i++) { head[i] = -1; dist[i] = -1; }
    for (int i = 0; i < m; i++) { next[i] = head[e[i].u]; head[e[i].u] = i; }
    int h = 0, t = 0;
    q[t++] = src; dist[src] = 0;
    while (h < t) {
        int u = q[h++];
        for (int i = head[u]; i >= 0; i = next[i])
            if (dist[e[i].v] < 0) { dist[e[i].v] = dist[u] + 1; q[t++] = e[i].v; }
    }
    free(head); free(next); free(q);
    return 0;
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
    for (int t = 0; t < 500; t++) {
        int n = 1 + rand() % 10, d[10], want[10];
        Edge e[21];
        int m = random_graph(e, n, 1, 1);
        for (int i = 0; i < n; i++) want[i] = i ? 1000 : 0;
        for (int k = 0; k < n; k++) for (int i = 0; i < m; i++) if (want[e[i].u] + 1 < want[e[i].v]) want[e[i].v] = want[e[i].u] + 1;
        assert(bfs(n, m, e, 0, d) == 0);
        for (int i = 0; i < n; i++) assert(d[i] == (want[i] >= 1000 ? -1 : want[i]));
    }
    puts("ok");
    return 0;
}
