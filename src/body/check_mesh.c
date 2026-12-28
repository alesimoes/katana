/* ---------- body/check_mesh.c: arvore de caixas para raios e distancias; arestas, cascas e lados das malhas ---------- */
typedef struct { float lo[3], hi[3]; int a, n; } BckBox;           /* n > 0: folha com n triangulos a partir de a; n = 0: filhos em a e a + 1 */
typedef struct { int m, t; float c[3]; } BckRef;
typedef struct { const BckScene *S; BckBox *b; BckRef *r; int nb, nr; } BckTree;
typedef struct { double t; int m, tri, back; } BckHit;

static void bck_tri(const BckMesh *m, int t, double v[3][3]) { for (int k = 0; k < 3; k++) for (int c = 0; c < 3; c++) v[k][c] = m->p[m->t[t * 3 + k] * 3 + c]; }
static double bck_cross(double v[3][3], double *n) {               /* normal unitaria pela ordem dos vertices; devolve a area */
    double a[3], b[3]; for (int c = 0; c < 3; c++) { a[c] = v[1][c] - v[0][c]; b[c] = v[2][c] - v[0][c]; }
    n[0] = a[1] * b[2] - a[2] * b[1]; n[1] = a[2] * b[0] - a[0] * b[2]; n[2] = a[0] * b[1] - a[1] * b[0];
    const double l = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (l > 1e-20) for (int c = 0; c < 3; c++) n[c] /= l;
    return l / 2;
}
static int bck_ax; static int bck_refcmp(const void *a, const void *b) { const float x = ((const BckRef *)a)->c[bck_ax], y = ((const BckRef *)b)->c[bck_ax]; return x < y ? -1 : x > y; }
static void bck_build(BckTree *T, int id, int a, int n) {
    BckBox *b = &T->b[id]; float cl[3], ch[3]; for (int c = 0; c < 3; c++) { b->lo[c] = cl[c] = 1e30f; b->hi[c] = ch[c] = -1e30f; }
    for (int i = a; i < a + n; i++) { const BckMesh *m = &T->S->m[T->r[i].m]; for (int c = 0; c < 3; c++) { for (int k = 0; k < 3; k++) { const float x = m->p[m->t[T->r[i].t * 3 + k] * 3 + c]; if (x < b->lo[c]) b->lo[c] = x; if (x > b->hi[c]) b->hi[c] = x; } const float x = T->r[i].c[c]; if (x < cl[c]) cl[c] = x; if (x > ch[c]) ch[c] = x; } }
    if (n <= 6) { b->a = a; b->n = n; return; }
    int ax = 0; for (int c = 1; c < 3; c++) if (ch[c] - cl[c] > ch[ax] - cl[ax]) ax = c;
    const float mid = (cl[ax] + ch[ax]) / 2; int i = a, j = a + n - 1;
    while (i <= j) { if (T->r[i].c[ax] < mid) i++; else { const BckRef x = T->r[i]; T->r[i] = T->r[j]; T->r[j--] = x; } }
    int k = i - a; if (k < n / 8 || k > n - n / 8 || !k || k == n) { bck_ax = ax; qsort(T->r + a, (size_t)n, sizeof *T->r, bck_refcmp); k = n / 2; }
    const int ch0 = T->nb; T->nb += 2; b->a = ch0; b->n = 0;
    bck_build(T, ch0, a, k); bck_build(T, ch0 + 1, a + k, n - k);
}
static void bck_tree(BckTree *T, const BckScene *S) {
    memset(T, 0, sizeof *T); T->S = S; for (int i = 0; i < S->nm; i++) T->nr += S->m[i].nt;
    T->r = xalloc((size_t)T->nr, sizeof *T->r); T->b = xalloc((size_t)T->nr * 2 + 2, sizeof *T->b); int n = 0;
    for (int i = 0; i < S->nm; i++) for (int t = 0; t < S->m[i].nt; t++) { double v[3][3]; bck_tri(&S->m[i], t, v); T->r[n].m = i; T->r[n].t = t; for (int c = 0; c < 3; c++) T->r[n].c[c] = (float)((v[0][c] + v[1][c] + v[2][c]) / 3); n++; }
    T->nb = 1; bck_build(T, 0, 0, T->nr);
}
static void bck_untree(BckTree *T) { free(T->r); free(T->b); }
/* primeiro triangulo no raio entre t0 e t1; use[m] != 0 escolhe as malhas (NULL = todas) */
static int bck_ray(const BckTree *T, const double *o, const double *d, double t0, double t1, const uint8_t *use, BckHit *h) {
    int st[128], n = 0, got = 0; double iv[3]; st[n++] = 0; h->t = t1; h->m = -1;
    for (int c = 0; c < 3; c++) iv[c] = 1 / (fabs(d[c]) < 1e-12 ? 1e-12 : d[c]);
    while (n) {
        const BckBox *b = &T->b[st[--n]]; double a = t0, z = h->t;
        for (int c = 0; c < 3; c++) { double p = (b->lo[c] - 1e-6 - o[c]) * iv[c], q = (b->hi[c] + 1e-6 - o[c]) * iv[c]; if (p > q) { const double x = p; p = q; q = x; } if (p > a) a = p; if (q < z) z = q; }
        if (a > z) continue;
        if (!b->n) { if (n < 126) { st[n++] = b->a; st[n++] = b->a + 1; } continue; }
        for (int i = b->a; i < b->a + b->n; i++) {
            const BckRef *r = &T->r[i]; if (use && !use[r->m]) continue;
            double v[3][3], e1[3], e2[3], s[3]; bck_tri(&T->S->m[r->m], r->t, v);
            for (int c = 0; c < 3; c++) { e1[c] = v[1][c] - v[0][c]; e2[c] = v[2][c] - v[0][c]; s[c] = o[c] - v[0][c]; }
            const double P[3] = { d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0] }, det = e1[0] * P[0] + e1[1] * P[1] + e1[2] * P[2];
            if (fabs(det) < 1e-16) continue;
            const double u = (s[0] * P[0] + s[1] * P[1] + s[2] * P[2]) / det; if (u < 0 || u > 1) continue;
            const double Q[3] = { s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0] }, w = (d[0] * Q[0] + d[1] * Q[1] + d[2] * Q[2]) / det; if (w < 0 || u + w > 1) continue;
            const double t = (e2[0] * Q[0] + e2[1] * Q[1] + e2[2] * Q[2]) / det; if (t <= t0 || t >= h->t) continue;
            h->t = t; h->m = r->m; h->tri = r->t; h->back = det < 0; got = 1;
        }
    }
    return got;
}
static double bck_ptri(const double *p, double v[3][3]) {          /* distancia do ponto ao triangulo */
    double n[3]; const double ar = bck_cross(v, n); double d = 0, q[3]; int in = ar > 1e-18;
    for (int c = 0; c < 3; c++) d += (p[c] - v[0][c]) * n[c];
    for (int c = 0; c < 3; c++) q[c] = p[c] - d * n[c];
    for (int k = 0; k < 3 && in; k++) { const double *a = v[k], *b = v[(k + 1) % 3]; const double e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, f[3] = { q[0] - a[0], q[1] - a[1], q[2] - a[2] };
        if ((e[1] * f[2] - e[2] * f[1]) * n[0] + (e[2] * f[0] - e[0] * f[2]) * n[1] + (e[0] * f[1] - e[1] * f[0]) * n[2] < 0) in = 0; }
    if (in) return fabs(d);
    double r = 1e30; for (int k = 0; k < 3; k++) { const double x = bck_segdist(p, v[k], v[(k + 1) % 3]); if (x < r) r = x; }
    return r;
}
static double bck_near(const BckTree *T, const double *p, double max, const uint8_t *use, int *hm) {      /* distancia a superficie mais proxima; max = nada ate la */
    int st[128], n = 0; st[n++] = 0; double best = max;
    while (n) {
        const BckBox *b = &T->b[st[--n]]; double d = 0;
        for (int c = 0; c < 3; c++) { const double x = p[c] < b->lo[c] ? b->lo[c] - p[c] : p[c] > b->hi[c] ? p[c] - b->hi[c] : 0; d += x * x; }
        if (d >= best * best) continue;
        if (!b->n) { if (n < 126) { st[n++] = b->a; st[n++] = b->a + 1; } continue; }
        for (int i = b->a; i < b->a + b->n; i++) { if (use && !use[T->r[i].m]) continue; double v[3][3]; bck_tri(&T->S->m[T->r[i].m], T->r[i].t, v); const double x = bck_ptri(p, v); if (x < best) { best = x; if (hm) *hm = T->r[i].m; } }
    }
    return best;
}

/* ---------- arestas ---------- */
typedef struct { int a, b, t, dir; } BckEdge;
static int bck_edgecmp(const void *x, const void *y) { const BckEdge *a = x, *b = y; return a->a != b->a ? (a->a < b->a ? -1 : 1) : a->b != b->b ? (a->b < b->b ? -1 : 1) : a->t - b->t; }
static int bck_find(int *u, int x) { while (u[x] != x) x = u[x] = u[u[x]]; return x; }
typedef struct {
    long edges, open, multi, wind, degen, dup, unwelded;  /* arestas soltas, com 3+ faces, com sentido trocado; triangulos sem area ou repetidos; bordas que se encostam sem estar soldadas */
    double pmulti[3], pwind[3], punw[3]; int nshell; int *shell;         /* casca de cada triangulo */
    uint8_t *border;                                       /* por vertice: esta numa borda aberta */
} BckTopo;
typedef struct { int k[3], v; } BckCell; static int bck_cellcmp(const void *a, const void *b) { return memcmp(a, b, 12); }
static void bck_mid(const BckMesh *m, int v0, int v1, double *o) { for (int c = 0; c < 3; c++) o[c] = (m->p[v0 * 3 + c] + m->p[v1 * 3 + c]) / 2; }
static void bck_topo(const BckMesh *m, BckTopo *o, double eps) {
    memset(o, 0, sizeof *o); const int nt = m->nt; BckEdge *e = xalloc((size_t)nt * 3 + 1, sizeof *e); int ne = 0; int *rep = xalloc((size_t)m->nweld + 1, sizeof(int));
    for (int i = 0; i < m->nv; i++) rep[m->weld[i]] = i;
    o->shell = xalloc((size_t)nt + 1, sizeof(int)); o->border = xalloc((size_t)m->nv + 1, 1); memset(o->border, 0, (size_t)m->nv + 1); for (int t = 0; t < nt; t++) o->shell[t] = t;
    for (int t = 0; t < nt; t++) {
        const int a = m->weld[m->t[t * 3]], b = m->weld[m->t[t * 3 + 1]], c = m->weld[m->t[t * 3 + 2]]; const int w[4] = { a, b, c, a };
        if (a == b || b == c || a == c) { o->degen++; continue; }
        for (int k = 0; k < 3; k++) { const int f = w[k] < w[k + 1]; e[ne].a = f ? w[k] : w[k + 1]; e[ne].b = f ? w[k + 1] : w[k]; e[ne].t = t; e[ne++].dir = f; }
    }
    qsort(e, (size_t)ne, sizeof *e, bck_edgecmp);
    uint8_t *bw = xalloc((size_t)m->nweld + 1, 1); memset(bw, 0, (size_t)m->nweld + 1);
    for (int i = 0, j; i < ne; i = j) {
        int fw = 0; for (j = i; j < ne && e[j].a == e[i].a && e[j].b == e[i].b; j++) { fw += e[j].dir; if (j > i) o->shell[bck_find(o->shell, e[j].t)] = bck_find(o->shell, e[i].t); }
        o->edges++; const int n = j - i;
        if (n == 1) { o->open++; bw[e[i].a] = bw[e[i].b] = 1; }
        else if (n > 2) { if (!o->multi++) bck_mid(m, rep[e[i].a], rep[e[i].b], o->pmulti); }
        else if (fw != 1) { if (!o->wind++) bck_mid(m, rep[e[i].a], rep[e[i].b], o->pwind); }
    }
    for (int t = 0; t < nt; t++) { o->shell[t] = bck_find(o->shell, t); o->nshell += o->shell[t] == t; }
    for (int i = 0; i < m->nv; i++) o->border[i] = bw[m->weld[i]];
    BckEdge *f = e; int nf = 0;                              /* triangulos repetidos: os mesmos tres vertices */
    for (int t = 0; t < nt; t++) { int a = m->weld[m->t[t * 3]], b = m->weld[m->t[t * 3 + 1]], c = m->weld[m->t[t * 3 + 2]], x; if (a == b || b == c || a == c) continue; if (a > b) { x = a; a = b; b = x; } if (b > c) { x = b; b = c; c = x; } if (a > b) { x = a; a = b; b = x; } f[nf].a = a; f[nf].b = b; f[nf].t = c; f[nf++].dir = t; }
    qsort(f, (size_t)nf, sizeof *f, bck_edgecmp); for (int i = 1; i < nf; i++) o->dup += f[i].a == f[i - 1].a && f[i].b == f[i - 1].b && f[i].t == f[i - 1].t;
    /* vertices de borda diferentes no mesmo lugar (menos de eps): a malha parece fechada, mas abre quando dobra */
    BckCell *g = xalloc((size_t)m->nweld * 8 + 1, sizeof *g); int ng = 0;
    for (int i = 0; i < m->nweld; i++) if (bw[i]) for (int q = 0; q < 8; q++) { for (int c = 0; c < 3; c++) g[ng].k[c] = (int)floor(m->p[rep[i] * 3 + c] / (2 * eps) + ((q >> c) & 1 ? 0.5 : 0)) * 8 + q; g[ng++].v = i; }
    qsort(g, (size_t)ng, sizeof *g, bck_cellcmp); uint8_t *un = xalloc((size_t)m->nweld + 1, 1); memset(un, 0, (size_t)m->nweld + 1);
    for (int i = 1; i < ng; i++) if (!memcmp(g[i].k, g[i - 1].k, 12) && g[i].v != g[i - 1].v) {
        const float *a = m->p + rep[g[i].v] * 3, *b = m->p + rep[g[i - 1].v] * 3; const double p[3] = { a[0], a[1], a[2] }, q[3] = { b[0], b[1], b[2] };
        if (bck_dist(p, q) < eps) { if (!un[g[i].v]) { un[g[i].v] = 1; if (!o->unwelded++) memcpy(o->punw, p, 24); } }
    }
    free(un); free(g); free(bw); free(rep); free(e);
}
static void bck_untopo(BckTopo *o) { free(o->shell); free(o->border); }

/* pontos espalhados pela superficie, proporcionais a area; sequencia fixa, a mesma entrada da o mesmo resultado */
typedef struct { double p[3], n[3], area; int m, t, v; } BckPt;       /* v: vertice mais perto do ponto */
static uint32_t bck_rng; static double bck_rnd(void) { bck_rng = bck_rng * 1664525u + 1013904223u; return (bck_rng >> 8) / 16777216.0; }
static int bck_samples(const BckScene *S, const uint8_t *use, int want, BckPt **out) {
    double A = 0; for (int i = 0; i < S->nm; i++) if (!use || use[i]) for (int t = 0; t < S->m[i].nt; t++) { double v[3][3], n[3]; bck_tri(&S->m[i], t, v); A += bck_cross(v, n); }
    *out = xalloc((size_t)want + 1, sizeof **out); if (A <= 0) return 0;
    const double step = A / want; double acc = step / 2; int k = 0; bck_rng = 12345;
    for (int i = 0; i < S->nm; i++) if (!use || use[i]) for (int t = 0; t < S->m[i].nt; t++) {
        double v[3][3], n[3]; bck_tri(&S->m[i], t, v); acc += bck_cross(v, n);
        for (; acc >= step && k < want; acc -= step) {
            double a = bck_rnd(), b = bck_rnd(); if (a + b > 1) { a = 1 - a; b = 1 - b; }
            BckPt *q = &(*out)[k++]; for (int c = 0; c < 3; c++) q->p[c] = v[0][c] + a * (v[1][c] - v[0][c]) + b * (v[2][c] - v[0][c]);
            memcpy(q->n, n, 24); q->area = step; q->m = i; q->t = t; const double z = 1 - a - b; q->v = S->m[i].t[t * 3 + (a > b ? (a > z ? 1 : 0) : (b > z ? 2 : 0))];
        }
    }
    return k;
}
