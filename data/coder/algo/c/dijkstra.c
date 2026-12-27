#include <stdlib.h>

typedef struct { int u, v, w; } Edge;

#include <limits.h>

typedef struct { long long d; int v; } Item;

static void push(Item *h, int *n, long long d, int v) {
    int i = (*n)++;
    while (i && h[(i - 1) / 2].d > d) { h[i] = h[(i - 1) / 2]; i = (i - 1) / 2; }
    h[i] = (Item){d, v};
}
static Item pop(Item *h, int *n) {
    Item top = h[0], x = h[--*n];
    int i = 0;
    for (;;) {
        int c = 2 * i + 1;
        if (c >= *n) break;
        if (c + 1 < *n && h[c + 1].d < h[c].d) c++;
        if (h[c].d >= x.d) break;
        h[i] = h[c]; i = c;
    }
    h[i] = x;
    return top;
}

/* directed graph, weights >= 0; dist[v] = LLONG_MAX if unreachable. O((V + E) log V); -1 if out of memory */
int dijkstra(int n, int m, const Edge *e, int src, long long *dist) {
    int *head = malloc(n * sizeof *head), *next = malloc((m ? m : 1) * sizeof *next), size = 0;
    Item *heap = malloc(((size_t)m + 1) * sizeof *heap);
    if (!head || !next || !heap) { free(head); free(next); free(heap); return -1; }
    for (int i = 0; i < n; i++) { head[i] = -1; dist[i] = LLONG_MAX; }
    for (int i = 0; i < m; i++) { next[i] = head[e[i].u]; head[e[i].u] = i; }
    dist[src] = 0;
    push(heap, &size, 0, src);
    while (size) {
        Item x = pop(heap, &size);
        if (x.d != dist[x.v]) continue;            /* stale entry */
        for (int i = head[x.v]; i >= 0; i = next[i]) {
            long long d = x.d + e[i].w;
            if (d < dist[e[i].v]) { dist[e[i].v] = d; push(heap, &size, d, e[i].v); }
        }
    }
    free(head); free(next); free(heap);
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
    for (int t = 0; t < 1000; t++) {
        int n = 1 + rand() % 10;
        Edge e[21];
        int m = random_graph(e, n, 0, 9);
        long long d[10], want[10];
        for (int i = 0; i < n; i++) want[i] = i ? LLONG_MAX : 0;
        for (int k = 0; k < n; k++) for (int i = 0; i < m; i++)
            if (want[e[i].u] != LLONG_MAX && want[e[i].u] + e[i].w < want[e[i].v]) want[e[i].v] = want[e[i].u] + e[i].w;
        assert(dijkstra(n, m, e, 0, d) == 0);
        for (int i = 0; i < n; i++) assert(d[i] == want[i]);
    }
    puts("ok");
    return 0;
}
