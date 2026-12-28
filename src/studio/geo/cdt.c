/* ---------- studio/geo/cdt.c: triangulacao com arestas obrigatorias, sobre um predicado de orientacao exato ----------
 * Os pontos sao indices; quem chama da orient(a,b,c) exato (inteiros) e uma copia em double so para escolher triangulos bonitos.
 * Primeiro entram todos os pontos, depois as arestas. Como a orientacao e exata, a topologia nunca depende de arredondamento. */
typedef struct GeoCdt {
    int (*v)[3], (*nb)[3]; uint8_t (*con)[3];       /* aresta k: v[k] -> v[k+1]; nb[k] = vizinho; con[k] = quantas vezes foi obrigada */
    int n, cap, *vt, nvt, last;
    int (*orient)(void *ctx, int a, int b, int c); void *ctx; const GV2 *xy;
    long flips; int crossed;
} GeoCdt;
#define ON(a, b, c) (d->orient(d->ctx, (a), (b), (c)))
static int cdt_new(GeoCdt *d, int a, int b, int c) {
    if (d->n == d->cap) {
        d->cap = d->cap ? d->cap * 2 : 32;
        *(void **)&d->v = geo_realloc(d->v, 12 * (size_t)d->cap); *(void **)&d->nb = geo_realloc(d->nb, 12 * (size_t)d->cap); *(void **)&d->con = geo_realloc(d->con, 3 * (size_t)d->cap);
    }
    int t = d->n++; d->v[t][0] = a; d->v[t][1] = b; d->v[t][2] = c;
    for (int k = 0; k < 3; k++) { d->nb[t][k] = -1; d->con[t][k] = 0; d->vt[d->v[t][k]] = t; }
    return t;
}
static void cdt_free(GeoCdt *d) { free(d->v); free(d->nb); free(d->con); free(d->vt); d->v = NULL; d->nb = NULL; d->con = NULL; d->vt = NULL; }
static void cdt_link(GeoCdt *d, int t, int k, int o, uint8_t con) {      /* liga a aresta k de t ao triangulo o */
    d->nb[t][k] = o; d->con[t][k] = con; if (o < 0) return;
    int a = d->v[t][k], b = d->v[t][(k + 1) % 3];
    for (int j = 0; j < 3; j++) if (d->v[o][j] == b && d->v[o][(j + 1) % 3] == a) { d->nb[o][j] = t; d->con[o][j] = con; return; }
}
static void cdt_set(GeoCdt *d, int t, int a, int b, int c) { d->v[t][0] = a; d->v[t][1] = b; d->v[t][2] = c; d->vt[a] = d->vt[b] = d->vt[c] = t; }
/* troca a diagonal da aresta k de t; devolve 0 se o quadrilatero nao e estritamente convexo */
static int cdt_flip(GeoCdt *d, int t, int k) {
    int o = d->nb[t][k]; if (o < 0) return 0;
    int a = d->v[t][k], b = d->v[t][(k + 1) % 3], c = d->v[t][(k + 2) % 3], j = 0; while (d->v[o][j] != b) j++;
    int e = d->v[o][(j + 2) % 3];
    if (ON(c, a, e) <= 0 || ON(e, b, c) <= 0) return 0;
    int bc = d->nb[t][(k + 1) % 3], ca = d->nb[t][(k + 2) % 3], ae = d->nb[o][(j + 1) % 3], eb = d->nb[o][(j + 2) % 3];
    uint8_t cbc = d->con[t][(k + 1) % 3], cca = d->con[t][(k + 2) % 3], cae = d->con[o][(j + 1) % 3], ceb = d->con[o][(j + 2) % 3];
    cdt_set(d, t, c, a, e); cdt_set(d, o, e, b, c);
    cdt_link(d, t, 0, ca, cca); cdt_link(d, t, 1, ae, cae); cdt_link(d, o, 0, eb, ceb); cdt_link(d, o, 1, bc, cbc); cdt_link(d, t, 2, o, 0);
    d->flips++; return 1;
}
static int cdt_bad(GeoCdt *d, int t, int k) {        /* o vertice oposto esta dentro do circulo? (double: so afeta a qualidade) */
    int o = d->nb[t][k]; if (o < 0 || d->con[t][k]) return 0;
    int j = 0; while (d->v[o][j] != d->v[t][(k + 1) % 3]) j++;
    GV2 e = d->xy[d->v[o][(j + 2) % 3]], a = d->xy[d->v[t][0]], b = d->xy[d->v[t][1]], c = d->xy[d->v[t][2]];
    double ax = a.x - e.x, ay = a.y - e.y, bx = b.x - e.x, by = b.y - e.y, cx = c.x - e.x, cy = c.y - e.y;
    double A = ax * ax + ay * ay, B = bx * bx + by * by, C = cx * cx + cy * cy, m = A > B ? A : B; if (C > m) m = C;
    return ax * (by * C - B * cy) - ay * (bx * C - B * cx) + A * (bx * cy - by * cx) > 1e-9 * m * m;
}
static void cdt_legal(GeoCdt *d, GeoInts *q) {       /* fila de pares (triangulo, aresta) */
    long lim = d->flips + 200 + 40L * d->n;
    while (q->n >= 2) {
        int k = q->v[--q->n], t = q->v[--q->n]; if (d->flips > lim) { q->n = 0; break; }
        if (!cdt_bad(d, t, k)) continue;
        int o = d->nb[t][k]; if (!cdt_flip(d, t, k)) continue;
        for (int i = 0; i < 2; i++) { gi_push(q, t); gi_push(q, i); gi_push(q, o); gi_push(q, i); }
    }
}
static void cdt_insert(GeoCdt *d, int p) {
    int t = d->last < d->n ? d->last : 0, z = -1, zeros = 0, ok = 0;
    for (int s = 0; s < 3 * d->n + 50; s++) {
        int mv = -1; z = -1; zeros = 0;
        for (int i = 0; i < 3 && mv < 0; i++) { int k = (i + s) % 3, o = ON(d->v[t][k], d->v[t][(k + 1) % 3], p); if (o < 0) mv = k; else if (o == 0) { z = k; zeros++; } }
        if (mv < 0) { ok = 1; break; }
        if (d->nb[t][mv] < 0) break;
        t = d->nb[t][mv];
    }
    for (int i = 0; !ok && i < d->n; i++) {          /* a caminhada pode ciclar: varre tudo */
        z = -1; zeros = 0; ok = 1; t = i;
        for (int k = 0; k < 3 && ok; k++) { int o = ON(d->v[t][k], d->v[t][(k + 1) % 3], p); if (o < 0) ok = 0; else if (!o) { z = k; zeros++; } }
    }
    if (!ok || zeros > 1) return;                    /* fora do dominio ou repetido */
    GeoInts q = {0};
    if (z < 0) {
        int a = d->v[t][0], b = d->v[t][1], c = d->v[t][2], n1 = d->nb[t][1], n2 = d->nb[t][2]; uint8_t c1 = d->con[t][1], c2 = d->con[t][2];
        int u = cdt_new(d, b, c, p), w = cdt_new(d, c, a, p); cdt_set(d, t, a, b, p);
        cdt_link(d, u, 0, n1, c1); cdt_link(d, w, 0, n2, c2); cdt_link(d, t, 1, u, 0); cdt_link(d, u, 1, w, 0); cdt_link(d, w, 1, t, 0);
        int l[3] = {t, u, w}; for (int i = 0; i < 3; i++) { gi_push(&q, l[i]); gi_push(&q, 0); }
    } else {
        int a = d->v[t][z], b = d->v[t][(z + 1) % 3], c = d->v[t][(z + 2) % 3], o = d->nb[t][z], bc = d->nb[t][(z + 1) % 3], ca = d->nb[t][(z + 2) % 3];
        uint8_t ce = d->con[t][z], cbc = d->con[t][(z + 1) % 3], cca = d->con[t][(z + 2) % 3];
        int e = -1, ae = -1, eb = -1; uint8_t cae = 0, ceb = 0;
        if (o >= 0) { int j = 0; while (d->v[o][j] != b) j++; e = d->v[o][(j + 2) % 3]; ae = d->nb[o][(j + 1) % 3]; eb = d->nb[o][(j + 2) % 3]; cae = d->con[o][(j + 1) % 3]; ceb = d->con[o][(j + 2) % 3]; }
        int u = cdt_new(d, b, c, p); cdt_set(d, t, c, a, p);
        cdt_link(d, u, 0, bc, cbc); cdt_link(d, t, 0, ca, cca); cdt_link(d, u, 1, t, 0);
        gi_push(&q, u); gi_push(&q, 0); gi_push(&q, t); gi_push(&q, 0);
        if (o >= 0) {
            int w = cdt_new(d, e, b, p); cdt_set(d, o, a, e, p);
            cdt_link(d, w, 0, eb, ceb); cdt_link(d, o, 0, ae, cae); cdt_link(d, o, 1, w, 0); cdt_link(d, w, 1, u, ce); cdt_link(d, t, 1, o, ce);
            gi_push(&q, w); gi_push(&q, 0); gi_push(&q, o); gi_push(&q, 0);
        } else { d->nb[u][2] = -1; d->con[u][2] = ce; d->nb[t][1] = -1; d->con[t][1] = ce; }
    }
    d->last = d->vt[p]; cdt_legal(d, &q); free(q.v); d->last = d->vt[p];
}
static int cdt_edge(GeoCdt *d, int a, int b, int *kk) {      /* triangulo com a aresta a->b, ou -1 */
    for (int dir = 0; dir < 2; dir++) {
        int t = d->vt[a], t0 = t;
        do {
            int k = 0; while (d->v[t][k] != a) k++;
            if (d->v[t][(k + 1) % 3] == b) { *kk = k; return t; }
            t = d->nb[t][dir ? k : (k + 2) % 3];
        } while (t >= 0 && t != t0);
        if (t == t0) break;
    }
    return -1;
}
static void cdt_mark(GeoCdt *d, int t, int k) {
    if (d->con[t][k] < 250) d->con[t][k]++;
    int o = d->nb[t][k]; if (o >= 0) for (int j = 0; j < 3; j++) if (d->nb[o][j] == t && d->v[o][j] == d->v[t][(k + 1) % 3]) d->con[o][j] = d->con[t][k];
}
/* obriga a aresta a-b; crossed = 1 se ela cruza outra obrigatoria (erro de quem chamou) */
static void cdt_constrain(GeoCdt *d, int a, int b) {
    while (a != b) {
        int k, t = cdt_edge(d, a, b, &k); if (t < 0) { t = cdt_edge(d, b, a, &k); }
        if (t >= 0) { cdt_mark(d, t, k); return; }
        /* triangulo em volta de a por onde a reta sai */
        int st = -1, on = -1;
        for (int dir = 0; dir < 2 && st < 0 && on < 0; dir++) {
            int u = d->vt[a], u0 = u;
            do {
                int j = 0; while (d->v[u][j] != a) j++;
                int p1 = d->v[u][(j + 1) % 3], p2 = d->v[u][(j + 2) % 3], o1 = ON(a, b, p1), o2 = ON(a, b, p2);
                if (o1 == 0 && o2 > 0) { on = p1; break; }
                if (o2 == 0 && o1 < 0) { on = p2; break; }
                if (o1 < 0 && o2 > 0) { st = u; break; }
                u = d->nb[u][dir ? j : (j + 2) % 3];
            } while (u >= 0 && u != u0);
            if (u == u0) break;
        }
        if (on >= 0) { int kk, tt = cdt_edge(d, a, on, &kk); if (tt < 0) tt = cdt_edge(d, on, a, &kk); if (tt >= 0) cdt_mark(d, tt, kk); a = on; continue; }
        if (st < 0) { d->crossed = 1; return; }
        /* junta as arestas cruzadas ate chegar em b ou num vertice sobre a reta */
        GeoInts q = {0}; int u = st, j = 0, end = b; while (d->v[u][j] != a) j++; j = (j + 1) % 3;
        for (;;) {
            if (d->con[u][j]) { d->crossed = 1; free(q.v); return; }
            gi_push(&q, d->v[u][j]); gi_push(&q, d->v[u][(j + 1) % 3]);
            int o = d->nb[u][j]; if (o < 0) { d->crossed = 1; free(q.v); return; }
            int i = 0; while (d->v[o][i] != d->v[u][(j + 1) % 3]) i++;       /* aresta i de o = a mesma, ao contrario */
            int w = d->v[o][(i + 2) % 3]; if (w == b) break;
            int s = ON(a, b, w); if (s == 0) { end = w; break; }
            u = o; j = s > 0 ? (i + 1) % 3 : (i + 2) % 3;                     /* w a esquerda: sai pela aresta que liga a direita a w */
        }
        int head = 0; long guard = 0;
        while (head < q.n) {
            int x = q.v[head], y = q.v[head + 1], kk; head += 2; if (++guard > 4000000) { d->crossed = 1; break; }
            int tt = cdt_edge(d, x, y, &kk); if (tt < 0) tt = cdt_edge(d, y, x, &kk);
            if (tt < 0) continue;
            int c = d->v[tt][(kk + 2) % 3], o = d->nb[tt][kk], i = 0; while (d->v[o][i] == x || d->v[o][i] == y) i++;
            int e = d->v[o][i];
            if (!cdt_flip(d, tt, kk)) { gi_push(&q, x); gi_push(&q, y); continue; }
            if (c != a && c != end && e != a && e != end) { int s1 = ON(a, end, c), s2 = ON(a, end, e); if ((long)s1 * s2 < 0) { gi_push(&q, c); gi_push(&q, e); } }
        }
        free(q.v);
        int kk, tt = cdt_edge(d, a, end, &kk); if (tt < 0) tt = cdt_edge(d, end, a, &kk);
        if (tt < 0) { d->crossed = 1; return; }
        cdt_mark(d, tt, kk); a = end;
    }
}
static void cdt_polish(GeoCdt *d) { GeoInts q = {0}; for (int t = d->n - 1; t >= 0; t--) for (int k = 0; k < 3; k++) { gi_push(&q, t); gi_push(&q, k); } cdt_legal(d, &q); free(q.v); }
#undef ON
