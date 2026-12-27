#include <stdlib.h>

typedef struct { int u, v, w; } Edge;

#include <limits.h>

/* weights may be negative; dist[v] = LLONG_MAX if unreachable.
 * Returns 0, or 1 if a negative cycle is reachable from src (distances are then meaningless). O(V E) */
int bellman_ford(int n, int m, const Edge *e, int src, long long *dist) {
    for (int i = 0; i < n; i++) dist[i] = LLONG_MAX;
    dist[src] = 0;
    for (int round = 0; round <= n; round++) {
        int changed = 0;
        for (int i = 0; i < m; i++) {
            if (dist[e[i].u] == LLONG_MAX) continue;
            long long d = dist[e[i].u] + e[i].w;
            if (d < dist[e[i].v]) { dist[e[i].v] = d; changed = 1; }
        }
        if (!changed) return 0;
    }
    return 1;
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
        int n = 1 + rand() % 6;
        Edge e[13];
        int m = random_graph(e, n, -3, 8);
        long long d[6], f[6][6];                 /* Floyd-Warshall as the reference */
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) f[i][j] = i == j ? 0 : LLONG_MAX / 4;
        for (int i = 0; i < m; i++) if (e[i].w < f[e[i].u][e[i].v]) f[e[i].u][e[i].v] = e[i].w;
        for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) for (int j = 0; j < n; j++)
            if (f[i][k] < LLONG_MAX / 8 && f[k][j] < LLONG_MAX / 8 && f[i][k] + f[k][j] < f[i][j]) f[i][j] = f[i][k] + f[k][j];
        int neg = 0;
        for (int i = 0; i < n; i++) if (f[i][i] < 0 && f[0][i] < LLONG_MAX / 8) neg = 1;
        assert(bellman_ford(n, m, e, 0, d) == neg);
        if (!neg) for (int i = 0; i < n; i++) assert(d[i] == (f[0][i] < LLONG_MAX / 8 ? f[0][i] : LLONG_MAX));
    }
    puts("ok");
    return 0;
}
