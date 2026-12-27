/* ---------- compute/algo_graph.c: grafos ----------
 * Entrada: edges = [[u, v], [u, v, w], ...] ou [{"from":..,"to":..,"weight"|"capacity":..}], nodes opcional (nos sem aresta),
 * directed. Os nos sao textos ou numeros; recebem ids em ordem crescente, o que torna toda resposta deterministica. */
typedef struct { int u, v; AlNum w; } AlEdge;
typedef struct { AlItem *node; int n; AlEdge *e; int m; int directed; int *head, *next, *to, *id; int na; } AlG;

static int al_node_ix(const AlG *g, const AlItem *x) {
    int lo = 0, hi = g->n;
    while (lo < hi) { const int m = (lo + hi) / 2; if (al_cmp(&g->node[m], x) < 0) lo = m + 1; else hi = m; }
    return lo < g->n && !al_cmp(&g->node[lo], x) ? lo : -1;
}
static int al_graph(Al *al, AlSpan in, AlG *g, int def_directed, const char *wkey) {
    AlSpan arr, el, nodes, d; const char *p = NULL;
    memset(g, 0, sizeof *g);
    if (!al_need_array(al, in, "edges", &arr)) return 0;
    const int m = al_count(al, arr); if (m < 0) return 0;
    g->directed = al_get(in, "directed", &d) ? al_flag(in, "directed") : def_directed;
    AlItem *ends = al_alloc(al, (size_t)m * 2 + 1, sizeof *ends);
    g->e = al_alloc(al, (size_t)m, sizeof *g->e); g->m = m;
    for (int i = 0; al_next(arr, &p, &el); i++) {
        AlSpan u, v, w; int hw;
        if (*el.a == '[') {
            const char *q = NULL;
            if (!al_next(el, &q, &u) || !al_next(el, &q, &v)) return al_fail(al, "edge %d must be [from, to] or [from, to, %s]", i, wkey);
            hw = al_next(el, &q, &w);
        } else {
            if (!al_get(el, "from", &u) || !al_get(el, "to", &v)) return al_fail(al, "edge %d needs from and to", i);
            hw = al_get(el, wkey, &w) || al_get(el, "weight", &w);
        }
        g->e[i].w = AL_SCALE;
        if (!al_item(al, u, &ends[2 * i]) || !al_item(al, v, &ends[2 * i + 1]) || (hw && !al_tonum(al, w, &g->e[i].w, wkey))) return 0;
    }
    int extra = 0;
    AlItem *more = NULL;
    if (al_get(in, "nodes", &nodes) && !al_items(al, in, "nodes", &more, &extra)) return 0;
    AlItem *all = al_alloc(al, (size_t)m * 2 + extra + 1, sizeof *all);
    memcpy(all, ends, (size_t)m * 2 * sizeof *all);
    if (extra) memcpy(all + 2 * m, more, (size_t)extra * sizeof *all);
    qsort(all, (size_t)m * 2 + extra, sizeof *all, al_qcmp);
    int n = 0;
    for (int i = 0; i < 2 * m + extra; i++) if (!n || al_cmp(&all[n - 1], &all[i])) all[n++] = all[i];
    g->node = all; g->n = n;
    for (int i = 0; i < m; i++) { g->e[i].u = al_node_ix(g, &ends[2 * i]); g->e[i].v = al_node_ix(g, &ends[2 * i + 1]); }
    /* listas de adjacencia: id[a] = aresta; nao dirigido entra nos dois sentidos */
    g->na = g->directed ? m : 2 * m;
    g->head = al_alloc(al, (size_t)n, sizeof *g->head); g->next = al_alloc(al, (size_t)g->na, sizeof *g->next);
    g->to = al_alloc(al, (size_t)g->na, sizeof *g->to); g->id = al_alloc(al, (size_t)g->na, sizeof *g->id);
    for (int i = 0; i < n; i++) g->head[i] = -1;
    int a = 0;
    for (int i = m - 1; i >= 0; i--) {
        g->to[a] = g->e[i].v; g->id[a] = i; g->next[a] = g->head[g->e[i].u]; g->head[g->e[i].u] = a; a++;
        if (!g->directed) { g->to[a] = g->e[i].u; g->id[a] = i; g->next[a] = g->head[g->e[i].v]; g->head[g->e[i].v] = a; a++; }
    }
    return 1;
}
static int al_node_in(Al *al, const AlG *g, AlSpan in, const char *key, int *ix) {
    AlSpan v; AlItem it;
    if (!al_need(al, in, key, &v) || !al_item(al, v, &it)) return 0;
    *ix = al_node_ix(g, &it);
    if (*ix < 0 && !it.isnum) { AlNum x; if (al_parse_num(it.s, strlen(it.s), &x) == 1) { it.isnum = 1; it.v = x; *ix = al_node_ix(g, &it); } }
    return *ix >= 0 ? 1 : al_fail(al, "input.%s: no node %s in the graph", key, it.s);
}
static void al_node(Al *al, const AlG *g, int i) { al_item_out(al, &g->node[i]); }
static void al_path_out(Al *al, const AlG *g, const int *par, int from, int to) {
    int *s = al_alloc(al, (size_t)g->n + 1, sizeof *s), k = 0;
    for (int v = to; k <= g->n; v = par[v]) { s[k++] = v; if (v == from) break; }
    while (k--) { al_node(al, g, s[k]); if (k) al_p(al, " -> "); }
}

typedef struct { AlNum d; int v; } AlHeap;
static void al_hpush(AlHeap *h, int *n, AlNum d, int v) {
    int i = (*n)++;
    while (i && (h[(i - 1) / 2].d > d || (h[(i - 1) / 2].d == d && h[(i - 1) / 2].v > v))) { h[i] = h[(i - 1) / 2]; i = (i - 1) / 2; }
    h[i] = (AlHeap){d, v};
}
static AlHeap al_hpop(AlHeap *h, int *n) {
    const AlHeap top = h[0], x = h[--*n]; int i = 0;
    for (;;) {
        int c = 2 * i + 1; if (c >= *n) break;
        if (c + 1 < *n && (h[c + 1].d < h[c].d || (h[c + 1].d == h[c].d && h[c + 1].v < h[c].v))) c++;
        if (h[c].d > x.d || (h[c].d == x.d && h[c].v > x.v)) break;
        h[i] = h[c]; i = c;
    }
    h[i] = x; return top;
}
static int al_op_shortest_path(Al *al, AlSpan in) {
    AlG g; int src, dst = -1; AlSpan t;
    if (!al_graph(al, in, &g, 0, "weight") || !al_node_in(al, &g, in, "from", &src)) return 0;
    if (al_get(in, "to", &t) && !al_node_in(al, &g, in, "to", &dst)) return 0;
    AlNum *d = al_alloc(al, (size_t)g.n, sizeof *d); int *par = al_alloc(al, (size_t)g.n, sizeof *par);
    for (int i = 0; i < g.n; i++) { d[i] = AL_INF; par[i] = -1; }
    d[src] = 0;
    int neg = 0;
    for (int i = 0; i < g.m; i++) if (g.e[i].w < 0) neg = 1;
    if (!neg) {
        AlHeap *h = al_alloc(al, (size_t)g.na + 2, sizeof *h); int nh = 0;
        al_hpush(h, &nh, 0, src);
        while (nh) {
            const AlHeap x = al_hpop(h, &nh);
            if (x.d != d[x.v]) continue;
            for (int a = g.head[x.v]; a >= 0; a = g.next[a]) {
                const AlNum nd = x.d + g.e[g.id[a]].w;
                if (nd < d[g.to[a]]) { d[g.to[a]] = nd; par[g.to[a]] = x.v; al_hpush(h, &nh, nd, g.to[a]); }
            }
        }
    } else {
        if ((long long)g.n * g.na > AL_DPMAX * 4) return al_fail(al, "graph too large for negative weights (Bellman-Ford)");
        int changed = 1;
        for (int round = 0; changed; round++) {
            changed = 0;
            for (int u = 0; u < g.n; u++) if (d[u] != AL_INF) for (int a = g.head[u]; a >= 0; a = g.next[a]) {
                const AlNum nd = d[u] + g.e[g.id[a]].w;
                if (nd < d[g.to[a]]) {
                    d[g.to[a]] = nd; par[g.to[a]] = u; changed = 1;
                    if (round >= g.n) { al_p(al, "there is a negative cycle reachable from the source: no shortest path exists%s",
                        g.directed ? "" : " (an undirected edge with negative weight is already one)"); return 1; }
                }
            }
        }
    }
    const char *how = neg ? "Bellman-Ford" : "Dijkstra";
    if (dst >= 0) {
        if (d[dst] == AL_INF) { al_p(al, "no path from "); al_node(al, &g, src); al_p(al, " to "); al_node(al, &g, dst); return 1; }
        al_p(al, "distance: "); al_num(al, d[dst]);
        al_p(al, "\npath: "); al_path_out(al, &g, par, src, dst);
        al_p(al, "\n(%s, %s graph)", how, g.directed ? "directed" : "undirected");
        return 1;
    }
    al_p(al, "distances from "); al_node(al, &g, src); al_p(al, " (%s, %s graph):", how, g.directed ? "directed" : "undirected");
    long from; const long to = al_page(al, g.n, &from);
    for (long i = from; i < to && !al->cut; i++) {
        al_p(al, "\n"); al_node(al, &g, (int)i); al_p(al, ": ");
        if (d[i] == AL_INF) { al_p(al, "unreachable"); continue; }
        al_num(al, d[i]);
        if ((int)i != src && g.n <= 2000) { al_p(al, "  via "); al_path_out(al, &g, par, src, (int)i); }
    }
    al_more(al, from, to, g.n);
    return 1;
}
static int al_op_toposort(Al *al, AlSpan in) {
    AlG g;
    if (!al_graph(al, in, &g, 1, "weight")) return 0;
    if (!g.directed) return al_fail(al, "topological order needs a directed graph");
    int *deg = al_alloc(al, (size_t)g.n, sizeof *deg), *level = al_alloc(al, (size_t)g.n, sizeof *level), *order = al_alloc(al, (size_t)g.n, sizeof *order), no = 0;
    for (int i = 0; i < g.m; i++) deg[g.e[i].v]++;
    AlHeap *h = al_alloc(al, (size_t)g.n + 1, sizeof *h); int nh = 0;
    for (int i = 0; i < g.n; i++) if (!deg[i]) al_hpush(h, &nh, 0, i);
    while (nh) {
        const int u = al_hpop(h, &nh).v; order[no++] = u;
        for (int a = g.head[u]; a >= 0; a = g.next[a]) {
            const int v = g.to[a];
            if (level[u] + 1 > level[v]) level[v] = level[u] + 1;
            if (!--deg[v]) al_hpush(h, &nh, 0, v);
        }
    }
    if (no < g.n) {      /* sobra so o que depende de um ciclo: anda para tras ate repetir um no */
        int *pred = al_alloc(al, (size_t)g.n, sizeof *pred), *seen = al_alloc(al, (size_t)g.n, sizeof *seen);
        for (int i = 0; i < g.m; i++) if (deg[g.e[i].u] && deg[g.e[i].v]) pred[g.e[i].v] = g.e[i].u;
        int v = 0; while (!deg[v]) v++;
        for (int k = 1; !seen[v]; k++) { seen[v] = k; v = pred[v]; }
        int *c = al_alloc(al, (size_t)g.n + 1, sizeof *c), nc = 0, x = v;
        do { c[nc++] = x; x = pred[x]; } while (x != v);
        al_p(al, "no topological order: the graph has a cycle: ");
        for (int k = nc - 1; k >= 0; k--) { al_node(al, &g, c[k]); al_p(al, " -> "); }
        al_node(al, &g, c[nc - 1]);
        return 1;
    }
    long from; const long to = al_page(al, g.n, &from);
    al_p(al, "topological order (smallest ready node first): [");
    for (long i = from; i < to; i++) { if (i > from) al_p(al, ", "); al_node(al, &g, order[i]); }
    al_p(al, "]"); al_more(al, from, to, g.n);
    int maxl = 0; for (int i = 0; i < g.n; i++) if (level[i] > maxl) maxl = level[i];
    if (g.n && g.n <= 2000) {
        al_p(al, "\nlevels (each level can run in parallel after the previous ones):");
        for (int l = 0; l <= maxl && !al->cut; l++) {
            al_p(al, "\n%d:", l);
            for (int i = 0; i < g.n; i++) if (level[i] == l) { al_p(al, " "); al_node(al, &g, i); }
        }
    }
    return 1;
}
typedef struct { int to, rev; AlNum cap; int eid; } AlArc;
typedef struct { AlArc *a; int *start, *lvl, *it, *q; int n; } AlFlow;
static int al_bfs_level(AlFlow *f, int s, int t) {
    for (int i = 0; i < f->n; i++) f->lvl[i] = -1;
    int h = 0, k = 0; f->q[k++] = s; f->lvl[s] = 0;
    while (h < k) { const int u = f->q[h++];
        for (int i = f->start[u]; i < f->start[u + 1]; i++) if (f->a[i].cap > 0 && f->lvl[f->a[i].to] < 0) { f->lvl[f->a[i].to] = f->lvl[u] + 1; f->q[k++] = f->a[i].to; } }
    return f->lvl[t] >= 0;
}
/* Dinic com pilha explicita: um caminho por vez no grafo de niveis */
static AlNum al_dinic(AlFlow *f, int s, int t, int *stack) {
    AlNum total = 0;
    while (al_bfs_level(f, s, t)) {
        for (int i = 0; i < f->n; i++) f->it[i] = f->start[i];
        int top = 0, u = s;
        for (;;) {
            if (u == t) {
                AlNum m = AL_INF;
                for (int k = 0; k < top; k++) if (f->a[stack[k]].cap < m) m = f->a[stack[k]].cap;
                for (int k = 0; k < top; k++) { f->a[stack[k]].cap -= m; f->a[f->a[stack[k]].rev].cap += m; }
                total += m; top = 0; u = s; continue;
            }
            int *i = &f->it[u];
            while (*i < f->start[u + 1] && !(f->a[*i].cap > 0 && f->lvl[f->a[*i].to] == f->lvl[u] + 1)) (*i)++;
            if (*i < f->start[u + 1]) { stack[top++] = *i; u = f->a[*i].to; continue; }
            f->lvl[u] = -1;
            if (!top) break;
            const int arc = stack[--top]; u = f->a[f->a[arc].rev].to; f->it[u]++;
        }
    }
    return total;
}
static int al_op_max_flow(Al *al, AlSpan in) {
    AlG g; int s, t;
    if (!al_graph(al, in, &g, 1, "capacity") || !al_node_in(al, &g, in, "source", &s) || !al_node_in(al, &g, in, "sink", &t)) return 0;
    if (s == t) return al_fail(al, "source and sink are the same node");
    if (g.n > 5000 || g.m > 50000) return al_fail(al, "max flow: at most 5000 nodes and 50000 edges");
    for (int i = 0; i < g.m; i++) if (g.e[i].w < 0) return al_fail(al, "capacities must be non-negative");
    AlFlow f = {0}; f.n = g.n;
    f.a = al_alloc(al, (size_t)g.m * 2, sizeof *f.a); f.start = al_alloc(al, (size_t)g.n + 1, sizeof *f.start);
    f.lvl = al_alloc(al, (size_t)g.n, sizeof *f.lvl); f.it = al_alloc(al, (size_t)g.n, sizeof *f.it); f.q = al_alloc(al, (size_t)g.n, sizeof *f.q);
    for (int i = 0; i < g.m; i++) { f.start[g.e[i].u + 1]++; f.start[g.e[i].v + 1]++; }
    for (int i = 0; i < g.n; i++) f.start[i + 1] += f.start[i];
    int *fill = al_alloc(al, (size_t)g.n, sizeof *fill), *fwd = al_alloc(al, (size_t)g.m, sizeof *fwd);
    for (int i = 0; i < g.m; i++) {
        const int u = g.e[i].u, v = g.e[i].v;
        const int x = f.start[u] + fill[u]++, y = f.start[v] + fill[v]++;
        f.a[x] = (AlArc){v, y, g.e[i].w, i}; f.a[y] = (AlArc){u, x, g.directed ? 0 : g.e[i].w, i}; fwd[i] = x;
    }
    int *stack = al_alloc(al, (size_t)g.n + 1, sizeof *stack);
    const AlNum total = al_dinic(&f, s, t, stack);
    al_p(al, "maximum flow: "); al_num(al, total);
    al_p(al, "\nflow per edge (edges with flow):");
    long shown = 0;
    for (int i = 0; i < g.m && !al->cut; i++) {
        const AlNum fl = g.e[i].w - f.a[fwd[i]].cap;          /* nao dirigido: negativo = sentido contrario */
        if (!fl || shown++ >= al->lim) continue;
        al_p(al, "\n"); al_node(al, &g, fl > 0 ? g.e[i].u : g.e[i].v); al_p(al, " -> "); al_node(al, &g, fl > 0 ? g.e[i].v : g.e[i].u);
        al_p(al, ": "); al_num(al, fl > 0 ? fl : -fl); al_p(al, " of "); al_num(al, g.e[i].w);
    }
    al_bfs_level(&f, s, t);      /* corte minimo: arestas que saem do lado alcancavel no residual */
    al_p(al, "\nminimum cut edges:");
    for (int i = 0; i < g.m && !al->cut; i++) {
        const int a = f.lvl[g.e[i].u] >= 0, b = f.lvl[g.e[i].v] >= 0;
        if (g.directed ? !(a && !b) : a == b) continue;
        al_p(al, " "); al_node(al, &g, g.e[i].u); al_p(al, "->"); al_node(al, &g, g.e[i].v); al_p(al, " (cap "); al_num(al, g.e[i].w); al_p(al, ")");
    }
    return 1;
}
static int al_find_set(int *p, int x) { while (p[x] != x) x = p[x] = p[p[x]]; return x; }
typedef struct { AlNum w; int i; } AlWE;
static int al_wecmp(const void *a, const void *b) { const AlWE *x = a, *y = b; return x->w < y->w ? -1 : x->w > y->w ? 1 : x->i - y->i; }
static int al_op_mst(Al *al, AlSpan in) {
    AlG g;
    if (!al_graph(al, in, &g, 0, "weight")) return 0;
    if (g.directed) return al_fail(al, "minimum spanning tree needs an undirected graph");
    AlWE *o = al_alloc(al, (size_t)g.m, sizeof *o); int *p = al_alloc(al, (size_t)g.n, sizeof *p), *ch = al_alloc(al, (size_t)g.n, sizeof *ch), nc = 0;
    for (int i = 0; i < g.m; i++) o[i] = (AlWE){g.e[i].w, i};
    qsort(o, (size_t)g.m, sizeof *o, al_wecmp);
    for (int i = 0; i < g.n; i++) p[i] = i;
    AlNum total = 0;
    for (int i = 0; i < g.m; i++) {
        const int a = al_find_set(p, g.e[o[i].i].u), b = al_find_set(p, g.e[o[i].i].v);
        if (a == b) continue;
        p[a] = b; total += o[i].w; ch[nc++] = o[i].i;
    }
    al_p(al, "%s total weight: ", nc == g.n - 1 || !g.n ? "minimum spanning tree," : "minimum spanning FOREST (graph not connected),");
    al_num(al, total);
    al_p(al, "\nedges (%d):", nc);
    long from; const long to = al_page(al, nc, &from);
    for (long k = from; k < to && !al->cut; k++) { al_p(al, "\n"); al_node(al, &g, g.e[ch[k]].u); al_p(al, " - "); al_node(al, &g, g.e[ch[k]].v); al_p(al, ": "); al_num(al, g.e[ch[k]].w); }
    al_more(al, from, to, nc);
    return 1;
}
/* componentes conexos (nao dirigido) ou fortemente conexos (dirigido: Tarjan sem recursao) */
static int al_op_components(Al *al, AlSpan in) {
    AlG g;
    if (!al_graph(al, in, &g, 0, "weight")) return 0;
    const size_t n = (size_t)g.n;
    int *comp = al_alloc(al, n, sizeof *comp), nc = 0;
    int *idx = al_alloc(al, n, sizeof *idx), *low = al_alloc(al, n, sizeof *low), *st = al_alloc(al, n, sizeof *st), *cur = al_alloc(al, n, sizeof *cur), *call = al_alloc(al, n, sizeof *call);
    unsigned char *on = al_alloc(al, n, 1);
    int sp = 0, t = 1;
    for (int r = 0; r < g.n; r++) {
        if (idx[r]) continue;
        int top = 0; call[top++] = r; idx[r] = low[r] = t++; st[sp++] = r; on[r] = 1; cur[r] = g.head[r];
        while (top) {
            const int u = call[top - 1];
            if (cur[u] >= 0) {
                const int v = g.to[cur[u]]; cur[u] = g.next[cur[u]];
                if (!idx[v]) { idx[v] = low[v] = t++; st[sp++] = v; on[v] = 1; cur[v] = g.head[v]; call[top++] = v; }
                else if (on[v] && idx[v] < low[u]) low[u] = idx[v];
                continue;
            }
            top--;
            if (top && low[u] < low[call[top - 1]]) low[call[top - 1]] = low[u];
            if (low[u] == idx[u]) { int v; do { v = st[--sp]; on[v] = 0; comp[v] = nc; } while (v != u); nc++; }
        }
    }
    al_p(al, "%s components: %d", g.directed ? "strongly connected" : "connected", nc);
    /* lista por componente, na ordem do menor no de cada um */
    int *first = al_alloc(al, (size_t)nc, sizeof *first), *link = al_alloc(al, n, sizeof *link);
    for (int i = 0; i < nc; i++) first[i] = -1;
    for (int i = g.n - 1; i >= 0; i--) { link[i] = first[comp[i]]; first[comp[i]] = i; }
    long shown = 0;
    for (int i = 0; i < g.n && !al->cut; i++) {
        if (first[comp[i]] != i) continue;
        if (shown++ >= al->lim) { al_p(al, "\n[more components not shown]"); break; }
        al_p(al, "\n[");
        for (int v = i; v >= 0 && !al->cut; v = link[v]) { if (v != i) al_p(al, ", "); al_node(al, &g, v); }
        al_p(al, "]");
    }
    return 1;
}
