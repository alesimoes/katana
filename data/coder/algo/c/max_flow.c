#include <stdlib.h>

typedef struct { int u, v, w; } Edge;

/* directed capacities (Edge.w >= 0). Dinic. Returns the maximum flow from s to t (s != t), or -1 if out of memory */
typedef struct { int n, *head, *next, *to, *level, *it, *queue; long long *cap; } Flow;

static int levels(Flow *f, int s, int t) {
    int h = 0, k = 0;
    for (int i = 0; i < f->n; i++) f->level[i] = -1;
    f->queue[k++] = s; f->level[s] = 0;
    while (h < k) {
        int u = f->queue[h++];
        for (int a = f->head[u]; a >= 0; a = f->next[a])
            if (f->cap[a] > 0 && f->level[f->to[a]] < 0) { f->level[f->to[a]] = f->level[u] + 1; f->queue[k++] = f->to[a]; }
    }
    return f->level[t] >= 0;
}

static long long augment(Flow *f, int u, int t, long long limit) {   /* depth <= number of nodes */
    if (u == t) return limit;
    for (int *a = &f->it[u]; *a >= 0; *a = f->next[*a]) {
        int v = f->to[*a];
        if (f->cap[*a] <= 0 || f->level[v] != f->level[u] + 1) continue;
        long long x = augment(f, v, t, f->cap[*a] < limit ? f->cap[*a] : limit);
        if (x) { f->cap[*a] -= x; f->cap[*a ^ 1] += x; return x; }
    }
    return 0;
}

long long max_flow(int n, int m, const Edge *e, int s, int t) {
    size_t arcs = 2 * (size_t)m + 1;
    Flow f = {n, malloc(n * sizeof(int)), malloc(arcs * sizeof(int)), malloc(arcs * sizeof(int)),
              malloc(n * sizeof(int)), malloc(n * sizeof(int)), malloc(n * sizeof(int)), malloc(arcs * sizeof(long long))};
    long long total = -1;
    if (f.head && f.next && f.to && f.level && f.it && f.queue && f.cap) {
        for (int i = 0; i < n; i++) f.head[i] = -1;
        for (int i = 0; i < m; i++) {
            f.to[2 * i] = e[i].v; f.cap[2 * i] = e[i].w; f.next[2 * i] = f.head[e[i].u]; f.head[e[i].u] = 2 * i;
            f.to[2 * i + 1] = e[i].u; f.cap[2 * i + 1] = 0; f.next[2 * i + 1] = f.head[e[i].v]; f.head[e[i].v] = 2 * i + 1;
        }
        total = 0;
        while (levels(&f, s, t)) {
            for (int i = 0; i < n; i++) f.it[i] = f.head[i];
            for (long long x; (x = augment(&f, s, t, 1LL << 60));) total += x;
        }
    }
    free(f.head); free(f.next); free(f.to); free(f.level); free(f.it); free(f.queue); free(f.cap);
    return total;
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
        int n = 2 + rand() % 6;
        Edge e[15];
        int m = random_graph(e, n, 0, 9);
        long long cut = 1LL << 40;                /* max flow = minimum cut, checked by brute force */
        for (int mask = 0; mask < 1 << n; mask++) {
            if (!(mask & 1) || (mask >> (n - 1) & 1)) continue;
            long long c = 0;
            for (int i = 0; i < m; i++) if ((mask >> e[i].u & 1) && !(mask >> e[i].v & 1)) c += e[i].w;
            if (c < cut) cut = c;
        }
        assert(max_flow(n, m, e, 0, n - 1) == cut);
    }
    puts("ok");
    return 0;
}
