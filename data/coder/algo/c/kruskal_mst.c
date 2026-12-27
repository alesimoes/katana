#include <stdlib.h>

typedef struct { int u, v, w; } Edge;

static int by_weight(const void *a, const void *b) {
    int x = ((const Edge *)a)->w, y = ((const Edge *)b)->w;
    return (x > y) - (x < y);
}
static int find(int *p, int x) {
    while (p[x] != x) x = p[x] = p[p[x]];
    return x;
}

/* undirected; sorts e in place, marks chosen[i], returns the total weight (a forest if not connected),
 * or -1 if out of memory (weights assumed >= 0). O(E log E) */
long long kruskal(int n, int m, Edge *e, char *chosen) {
    int *p = malloc(n * sizeof *p);
    if (!p) return -1;
    for (int i = 0; i < n; i++) p[i] = i;
    qsort(e, m, sizeof *e, by_weight);
    long long total = 0;
    for (int i = 0; i < m; i++) {
        int a = find(p, e[i].u), b = find(p, e[i].v);
        chosen[i] = a != b;
        if (a != b) { p[a] = b; total += e[i].w; }
    }
    free(p);
    return total;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int t = 0; t < 1000; t++) {
        int n = 2 + rand() % 5, m = rand() % 10;
        Edge e[10];
        char ch[10];
        for (int i = 0; i < m; i++) e[i] = (Edge){rand() % n, rand() % n, rand() % 9};
        long long got = kruskal(n, m, e, ch), best = -1;
        int most = -1;                        /* brute force: largest forest, then lightest */
        for (int mask = 0; mask < 1 << m; mask++) {
            int p[6], k = 0, ok = 1;
            long long w = 0;
            for (int i = 0; i < n; i++) p[i] = i;
            for (int i = 0; i < m && ok; i++) if (mask >> i & 1) {
                int a = find(p, e[i].u), b = find(p, e[i].v);
                if (a == b) ok = 0; else { p[a] = b; w += e[i].w; k++; }
            }
            if (ok && (k > most || (k == most && w < best))) { most = k; best = w; }
        }
        assert(got == best);
    }
    puts("ok");
    return 0;
}
