/* ---------- body/deform_mesh.c: malha triangular, BVH, distancia com sinal, intersecao, superficie de um campo ----------
 * Ponto mais proximo no triangulo: Ericson, "Real-Time Collision Detection" (2005), 5.1.5.
 * Sinal pela pseudonormal ponderada por angulo: Baerentzen e Aanaes, "Signed Distance Computation Using the Angle Weighted Pseudonormal" (2005).
 * Isosuperficie por surface nets: Gibson, "Constrained Elastic Surface Nets" (1998). */
typedef struct {
    int n, nt; BdV *p; int *t;              /* t: 3 por triangulo, anti-horario visto de fora */
    BdV *vn, *fn, *en;                      /* normais por vertice (peso do angulo), por face e por aresta (3 por triangulo) */
    int *adj;                               /* vizinho de cada aresta do triangulo (k: vertices k e k+1), -1 = borda */
    int *jt; double *w;                     /* BD_K influencias por vertice, ou NULL */
    double *uv;                             /* 2 por vertice, ou NULL */
} BdMesh;
typedef struct { BdV lo, hi; int a, n; } BdNode;       /* n > 0: folha com n triangulos a partir de a; senao filhos a e a+1 */
typedef struct { const BdMesh *m; BdNode *nd; int nn; int *ord; } BdBvh;
typedef struct { double d; BdV p, n; int tri; double b[3]; } BdHit;      /* d com sinal; n aponta para fora */

typedef struct { uint64_t k; int v; } BdKV;
static int bkv_cmp(const void *a, const void *b) { const BdKV *x = a, *y = b; return x->k < y->k ? -1 : x->k > y->k ? 1 : (x->v > y->v) - (x->v < y->v); }
static uint64_t bd_ekey(int a, int b) { return a < b ? (uint64_t)a << 32 | (unsigned)b : (uint64_t)b << 32 | (unsigned)a; }
static void bd_adjacency(BdMesh *m) {
    m->adj = BD_NEW(int, 3 * m->nt); BdKV *e = BD_NEW(BdKV, 3 * m->nt);
    for (int i = 0; i < 3 * m->nt; i++) { e[i].k = bd_ekey(m->t[i], m->t[i % 3 == 2 ? i - 2 : i + 1]); e[i].v = i; m->adj[i] = -1; }
    qsort(e, (size_t)(3 * m->nt), sizeof *e, bkv_cmp);
    for (int i = 0; i + 1 < 3 * m->nt; i++) if (e[i].k == e[i + 1].k) { m->adj[e[i].v] = e[i + 1].v / 3; m->adj[e[i + 1].v] = e[i].v / 3; i++; }
    bd_free(e);
}
static void bd_normals(BdMesh *m) {
    if (!m->vn) m->vn = BD_NEW(BdV, m->n);
    if (!m->fn) m->fn = BD_NEW(BdV, m->nt);
    memset(m->vn, 0, sizeof(BdV) * (size_t)m->n);
    for (int i = 0; i < m->nt; i++) {
        const int *t = m->t + 3 * i; const BdV a = m->p[t[0]], b = m->p[t[1]], c = m->p[t[2]], n = bv_cross(bv_sub(b, a), bv_sub(c, a));
        const double l = bv_len(n); m->fn[i] = l > 1e-18 ? bv_mul(n, 1 / l) : bv(0, 0, 0);
        if (l <= 1e-18) continue;
        const BdV e[3] = {bv_norm(bv_sub(b, a)), bv_norm(bv_sub(c, b)), bv_norm(bv_sub(a, c))};
        for (int k = 0; k < 3; k++) m->vn[t[k]] = bv_mad(m->vn[t[k]], m->fn[i], acos(bd_clamp(-bv_dot(e[k], e[(k + 2) % 3]), -1, 1)));
    }
    for (int i = 0; i < m->n; i++) m->vn[i] = bv_norm(m->vn[i]);
}
static void bd_mesh_update(BdMesh *m) {     /* depois de mexer em p: normais de face, vertice e aresta */
    if (!m->adj) bd_adjacency(m);
    bd_normals(m); if (!m->en) m->en = BD_NEW(BdV, 3 * m->nt);
    for (int i = 0; i < 3 * m->nt; i++) m->en[i] = m->adj[i] < 0 ? m->fn[i / 3] : bv_add(m->fn[i / 3], m->fn[m->adj[i]]);
}
static BdV bd_vmin(BdV a, BdV b) { return bv(a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z); }
static BdV bd_vmax(BdV a, BdV b) { return bv(a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z); }
static void bd_bounds(const BdMesh *m, BdV *lo, BdV *hi) { *lo = bv(1e30, 1e30, 1e30); *hi = bv(-1e30, -1e30, -1e30); for (int i = 0; i < m->n; i++) { *lo = bd_vmin(*lo, m->p[i]); *hi = bd_vmax(*hi, m->p[i]); } }
static void bd_bvh_refit(BdBvh *b) {
    const BdMesh *m = b->m;
    for (int i = b->nn - 1; i >= 0; i--) {
        BdNode *n = b->nd + i;
        if (n->n) { n->lo = bv(1e30, 1e30, 1e30); n->hi = bv(-1e30, -1e30, -1e30); for (int k = n->a; k < n->a + n->n; k++) for (int c = 0; c < 3; c++) { const BdV p = m->p[m->t[3 * b->ord[k] + c]]; n->lo = bd_vmin(n->lo, p); n->hi = bd_vmax(n->hi, p); } }
        else { n->lo = bd_vmin(b->nd[n->a].lo, b->nd[n->a + 1].lo); n->hi = bd_vmax(b->nd[n->a].hi, b->nd[n->a + 1].hi); }
    }
}
static BdBvh *bd_bvh_new(const BdMesh *m) {
    if (!m->nt) bd_fail("remove this item from the request", "internal: empty mesh in a distance query");
    BdBvh *b = BD_NEW(BdBvh, 1); b->m = m; b->nd = BD_NEW(BdNode, 2 * m->nt); b->ord = BD_NEW(int, m->nt); b->nn = 1;
    BdV *c = BD_NEW(BdV, m->nt);
    for (int i = 0; i < m->nt; i++) { b->ord[i] = i; c[i] = bv_mul(bv_add(bv_add(m->p[m->t[3 * i]], m->p[m->t[3 * i + 1]]), m->p[m->t[3 * i + 2]]), 1 / 3.0); }
    b->nd[0].a = 0; b->nd[0].n = m->nt;
    for (int i = 0; i < b->nn; i++) {
        BdNode *n = b->nd + i; if (n->n <= 4) continue;
        BdV lo = bv(1e30, 1e30, 1e30), hi = bv(-1e30, -1e30, -1e30);
        for (int k = n->a; k < n->a + n->n; k++) { lo = bd_vmin(lo, c[b->ord[k]]); hi = bd_vmax(hi, c[b->ord[k]]); }
        BdV d = bv_sub(hi, lo); const int ax = d.x >= d.y && d.x >= d.z ? 0 : d.y >= d.z ? 1 : 2;
        const int mid = n->a + n->n / 2; int l = n->a, r = n->a + n->n - 1;          /* mediana por quickselect */
        while (l < r) {
            const double pv = *bv_at(&c[b->ord[(l + r) / 2]], ax); int x = l, y = r;
            while (x <= y) { while (*bv_at(&c[b->ord[x]], ax) < pv) x++; while (*bv_at(&c[b->ord[y]], ax) > pv) y--; if (x <= y) { const int t = b->ord[x]; b->ord[x] = b->ord[y]; b->ord[y] = t; x++; y--; } }
            if (mid <= y) r = y; else if (mid >= x) l = x; else break;
        }
        const int a = n->a, cnt = n->n, L = b->nn; b->nn += 2;
        b->nd[L].a = a; b->nd[L].n = mid - a; b->nd[L + 1].a = mid; b->nd[L + 1].n = a + cnt - mid; n->a = L; n->n = 0;
    }
    bd_free(c); bd_bvh_refit(b); return b;
}
static void bd_bvh_free(BdBvh *b) { bd_free(b->nd); bd_free(b->ord); bd_free(b); }
/* devolve a regiao: 0..2 vertice, 3..5 aresta k (k, k+1), 6 face */
static int bd_closest_tri(BdV p, BdV a, BdV b, BdV c, double *w) {
    const BdV ab = bv_sub(b, a), ac = bv_sub(c, a), ap = bv_sub(p, a); const double d1 = bv_dot(ab, ap), d2 = bv_dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) { w[0] = 1; w[1] = w[2] = 0; return 0; }
    const BdV bp = bv_sub(p, b); const double d3 = bv_dot(ab, bp), d4 = bv_dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) { w[1] = 1; w[0] = w[2] = 0; return 1; }
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) { const double v = d1 / (d1 - d3); w[0] = 1 - v; w[1] = v; w[2] = 0; return 3; }
    const BdV cp = bv_sub(p, c); const double d5 = bv_dot(ab, cp), d6 = bv_dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) { w[2] = 1; w[0] = w[1] = 0; return 2; }
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) { const double v = d2 / (d2 - d6); w[0] = 1 - v; w[2] = v; w[1] = 0; return 5; }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { const double v = (d4 - d3) / ((d4 - d3) + (d5 - d6)); w[1] = 1 - v; w[2] = v; w[0] = 0; return 4; }
    const double s = va + vb + vc; if (!(fabs(s) > 1e-300)) { w[0] = 1; w[1] = w[2] = 0; return 0; }
    w[1] = vb / s; w[2] = vc / s; w[0] = 1 - w[1] - w[2]; return 6;
}
static BdV bd_bary(const BdMesh *m, const BdV *v, int tri, const double *b) { const int *t = m->t + 3 * tri; return bv_add(bv_add(bv_mul(v[t[0]], b[0]), bv_mul(v[t[1]], b[1])), bv_mul(v[t[2]], b[2])); }
static inline double bd_box_d2(const BdNode *n, BdV p) {
    const double x = p.x < n->lo.x ? n->lo.x - p.x : p.x > n->hi.x ? p.x - n->hi.x : 0, y = p.y < n->lo.y ? n->lo.y - p.y : p.y > n->hi.y ? p.y - n->hi.y : 0, z = p.z < n->lo.z ? n->lo.z - p.z : p.z > n->hi.z ? p.z - n->hi.z : 0;
    return x * x + y * y + z * z;
}
static int bd_nearest(const BdBvh *b, BdV p, double maxd, BdHit *h) {       /* 0: nada a menos de maxd */
    const BdMesh *m = b->m; double best = maxd * maxd; int st[128], sp = 0, reg = -1; h->tri = -1; st[sp++] = 0;
    while (sp) {
        const BdNode *n = b->nd + st[--sp]; if (bd_box_d2(n, p) >= best) continue;
        if (n->n) { for (int k = n->a; k < n->a + n->n; k++) {
            const int i = b->ord[k], *t = m->t + 3 * i; double w[3]; const int r = bd_closest_tri(p, m->p[t[0]], m->p[t[1]], m->p[t[2]], w);
            const BdV q = bd_bary(m, m->p, i, w), d = bv_sub(p, q); const double d2 = bv_dot(d, d);
            if (d2 < best) { best = d2; h->tri = i; h->p = q; memcpy(h->b, w, sizeof w); reg = r; }
        } } else {
            const double l = bd_box_d2(b->nd + n->a, p), r = bd_box_d2(b->nd + n->a + 1, p); const int a = n->a;
            if (l < r) { st[sp++] = a + 1; st[sp++] = a; } else { st[sp++] = a; st[sp++] = a + 1; }
        }
    }
    if (h->tri < 0) return 0;
    const BdV pn = reg == 6 ? m->fn[h->tri] : reg >= 3 ? m->en[3 * h->tri + reg - 3] : m->vn[m->t[3 * h->tri + reg]], d = bv_sub(p, h->p);
    const double s = bv_dot(d, pn) < 0 ? -1 : 1, l = sqrt(best); h->d = s * l;
    h->n = l > 1e-7 ? bv_mul(d, s / l) : bv_norm(pn); return 1;
}
/* segmento contra triangulo (Moller e Trumbore, 1997) */
static int bd_seg_tri(BdV p, BdV q, BdV a, BdV b, BdV c) {
    const BdV d = bv_sub(q, p), e1 = bv_sub(b, a), e2 = bv_sub(c, a), h = bv_cross(d, e2); const double det = bv_dot(e1, h);
    if (fabs(det) < 1e-18) return 0;
    const BdV s = bv_sub(p, a); const double u = bv_dot(s, h) / det; if (u < 0 || u > 1) return 0;
    const BdV k = bv_cross(s, e1); const double v = bv_dot(d, k) / det; if (v < 0 || u + v > 1) return 0;
    const double t = bv_dot(e2, k) / det; return t > 0 && t < 1;
}
static int bd_tri_tri(const BdV *a, const BdV *b) {
    for (int k = 0; k < 3; k++) if (bd_seg_tri(a[k], a[(k + 1) % 3], b[0], b[1], b[2]) || bd_seg_tri(b[k], b[(k + 1) % 3], a[0], a[1], a[2])) return 1;
    return 0;
}
static int bd_tri_hits(const BdBvh *b, const BdV *q, const int *shared) {     /* triangulo de b cortado por q, ou -1; shared: ignora quem divide vertice */
    const BdV lo = bd_vmin(bd_vmin(q[0], q[1]), q[2]), hi = bd_vmax(bd_vmax(q[0], q[1]), q[2]); int st[128], sp = 0; st[sp++] = 0;
    while (sp) {
        const BdNode *n = b->nd + st[--sp];
        if (n->lo.x > hi.x || n->hi.x < lo.x || n->lo.y > hi.y || n->hi.y < lo.y || n->lo.z > hi.z || n->hi.z < lo.z) continue;
        if (!n->n) { st[sp++] = n->a; st[sp++] = n->a + 1; continue; }
        for (int k = n->a; k < n->a + n->n; k++) {
            const int *t = b->m->t + 3 * b->ord[k];
            if (shared) { int sh = 0; for (int x = 0; x < 3; x++) for (int y = 0; y < 3; y++) sh |= t[x] == shared[y]; if (sh) continue; }
            const BdV r[3] = {b->m->p[t[0]], b->m->p[t[1]], b->m->p[t[2]]}; if (bd_tri_tri(q, r)) return b->ord[k];
        }
    }
    return -1;
}
static int bd_count_cross(const int *t, int nt, const BdV *p, const BdBvh *b) { int c = 0; for (int i = 0; i < nt; i++) { const BdV q[3] = {p[t[3 * i]], p[t[3 * i + 1]], p[t[3 * i + 2]]}; c += bd_tri_hits(b, q, NULL) >= 0; } return c; }
static double bd_volume(const BdMesh *m, const BdV *p) { double v = 0; for (int i = 0; i < m->nt; i++) v += bv_dot(p[m->t[3 * i]], bv_cross(p[m->t[3 * i + 1]], p[m->t[3 * i + 2]])); return v / 6; }

/* junta vertices de mesma posicao (costuras de uv): malha fechada para a simulacao; map[v] = vertice novo */
static BdMesh *bd_weld(const BdMesh *m, int *map) {
    BdMesh *r = BD_NEW(BdMesh, 1); BdKV *h = BD_NEW(BdKV, m->n);
    for (int i = 0; i < m->n; i++) {
        const double c[3] = {m->p[i].x, m->p[i].y, m->p[i].z}; uint64_t k = 1469598103934665603ull;
        for (int a = 0; a < 3; a++) { k ^= (uint64_t)(int64_t)floor(c[a] * 1e5 + 0.5); k *= 0x9E3779B97F4A7C15ull; k ^= k >> 29; }
        h[i].k = k; h[i].v = i;
    }
    qsort(h, (size_t)m->n, sizeof *h, bkv_cmp);
    int *first = BD_NEW(int, m->n);
    for (int i = 0; i < m->n; i++) first[h[i].v] = i && h[i].k == h[i - 1].k ? first[h[i - 1].v] : h[i].v;
    r->p = BD_NEW(BdV, m->n); if (m->jt) { r->jt = BD_NEW(int, m->n * BD_K); r->w = BD_NEW(double, m->n * BD_K); }
    for (int i = 0; i < m->n; i++) if (first[i] == i) { map[i] = r->n; r->p[r->n] = m->p[i]; if (m->jt) { memcpy(r->jt + r->n * BD_K, m->jt + i * BD_K, sizeof(int) * BD_K); memcpy(r->w + r->n * BD_K, m->w + i * BD_K, sizeof(double) * BD_K); } r->n++; }
    for (int i = 0; i < m->n; i++) if (first[i] != i) map[i] = map[first[i]];
    r->t = BD_NEW(int, 3 * m->nt);
    for (int i = 0; i < m->nt; i++) { const int a = map[m->t[3 * i]], b = map[m->t[3 * i + 1]], c = map[m->t[3 * i + 2]]; if (a != b && b != c && a != c) { r->t[3 * r->nt] = a; r->t[3 * r->nt + 1] = b; r->t[3 * r->nt + 2] = c; r->nt++; } }
    bd_free(h); bd_free(first); return r;
}

/* lista de vizinhos por vertice (CSR) */
typedef struct { int *off, *v; } BdNbr;
static BdNbr bd_neighbors(const BdMesh *m) {
    BdNbr r; r.off = BD_NEW(int, m->n + 1); BdKV *e = BD_NEW(BdKV, 6 * m->nt); int n = 0;
    for (int i = 0; i < m->nt; i++) for (int k = 0; k < 3; k++) { const int a = m->t[3 * i + k], b = m->t[3 * i + (k + 1) % 3]; e[n++].k = (uint64_t)a << 32 | (unsigned)b; e[n++].k = (uint64_t)b << 32 | (unsigned)a; }
    qsort(e, (size_t)n, sizeof *e, bkv_cmp); r.v = BD_NEW(int, n); int c = 0;
    for (int i = 0; i < n; i++) if (!i || e[i].k != e[i - 1].k) { r.v[c++] = (int)(e[i].k & 0xffffffffu); r.off[(e[i].k >> 32) + 1]++; }
    for (int i = 0; i < m->n; i++) r.off[i + 1] += r.off[i];
    bd_free(e); return r;
}

/* campo escalar -> malha (surface nets). f < 0 e dentro. Vertices puxados para a isosuperficie por passos de Newton */
typedef double (*BdField)(void *u, BdV p);
static BdV bd_grad(BdField f, void *u, BdV p, double h) { return bv_mul(bv(f(u, bv(p.x + h, p.y, p.z)) - f(u, bv(p.x - h, p.y, p.z)), f(u, bv(p.x, p.y + h, p.z)) - f(u, bv(p.x, p.y - h, p.z)), f(u, bv(p.x, p.y, p.z + h)) - f(u, bv(p.x, p.y, p.z - h))), 0.5 / h); }
static BdMesh *bd_isosurface(BdField f, void *u, BdV lo, BdV hi, double cell) {
    const int nx = (int)ceil((hi.x - lo.x) / cell) + 3, ny = (int)ceil((hi.y - lo.y) / cell) + 3, nz = (int)ceil((hi.z - lo.z) / cell) + 3;
    if ((double)nx * ny * nz > 3e7) bd_fail("set \"cell\":0.03", "cell %.4f m is too small for a region of %.1f x %.1f x %.1f m", cell, hi.x - lo.x, hi.y - lo.y, hi.z - lo.z);
    lo = bv_sub(lo, bv(cell, cell, cell)); float *g = BD_NEW(float, nx * ny * nz); int *id = BD_NEW(int, nx * ny * nz);
    #define BD_G(i, j, k) ((i) + nx * ((j) + ny * (k)))
    const int B = 4;
    for (int k = 0; k < nz; k += B) { bd_tick("the distance grid"); for (int j = 0; j < ny; j += B) for (int i = 0; i < nx; i += B) {        /* blocos longe da superficie levam um valor so (o campo e 1-Lipschitz) */
        const double c = f(u, bv(lo.x + (i + 1.5) * cell, lo.y + (j + 1.5) * cell, lo.z + (k + 1.5) * cell)); const int far = fabs(c) > 4.5 * cell;
        for (int c2 = k; c2 < k + B && c2 < nz; c2++) for (int b = j; b < j + B && b < ny; b++) for (int a = i; a < i + B && a < nx; a++)
            g[BD_G(a, b, c2)] = (float)(far ? c : f(u, bv(lo.x + a * cell, lo.y + b * cell, lo.z + c2 * cell)));
    } }
    BdMesh *m = BD_NEW(BdMesh, 1); int cp = 0, ct = 0;
    for (int k = 0; k + 1 < nz; k++) for (int j = 0; j + 1 < ny; j++) for (int i = 0; i + 1 < nx; i++) {
        double v[8]; int neg = 0; for (int c = 0; c < 8; c++) { v[c] = g[BD_G(i + (c & 1), j + (c >> 1 & 1), k + (c >> 2))]; neg += v[c] < 0; }
        id[BD_G(i, j, k)] = -1; if (!neg || neg == 8) continue;
        BdV s = bv(0, 0, 0); int n = 0;
        for (int a = 0; a < 8; a++) for (int ax = 0; ax < 3; ax++) if (!(a >> ax & 1)) { const int b = a | 1 << ax; if ((v[a] < 0) != (v[b] < 0)) { BdV q = bv(a & 1, a >> 1 & 1, a >> 2); *bv_at(&q, ax) = v[a] / (v[a] - v[b]); s = bv_add(s, q); n++; } }
        BD_PUSH(m->p, m->n, cp); id[BD_G(i, j, k)] = m->n; m->p[m->n++] = bv(lo.x + (i + s.x / n) * cell, lo.y + (j + s.y / n) * cell, lo.z + (k + s.z / n) * cell);
    }
    for (int k = 1; k + 1 < nz; k++) for (int j = 1; j + 1 < ny; j++) for (int i = 1; i + 1 < nx; i++) for (int ax = 0; ax < 3; ax++) {
        const int a = (ax + 1) % 3, b = (ax + 2) % 3; int o[3] = {i, j, k}, q[4]; const double v0 = g[BD_G(i, j, k)]; o[ax]++; const double v1 = g[BD_G(o[0], o[1], o[2])];
        if ((v0 < 0) == (v1 < 0)) continue;
        for (int c = 0; c < 4; c++) { int r[3] = {i, j, k}; r[a] -= c == 1 || c == 2; r[b] -= c >= 2; q[c] = id[BD_G(r[0], r[1], r[2])]; }
        if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        if (v0 >= 0) { const int t = q[1]; q[1] = q[3]; q[3] = t; }
        const int alt = bv_dist(m->p[q[0]], m->p[q[2]]) > bv_dist(m->p[q[1]], m->p[q[3]]);        /* corta pela diagonal menor */
        const int tr[6] = {q[0], q[1], alt ? q[3] : q[2], alt ? q[1] : q[0], q[2], q[3]};
        if (ct < m->nt * 3 + 6) { ct = ct ? ct * 2 : 1024; m->t = bd_realloc(m->t, sizeof(int) * (size_t)ct); }
        memcpy(m->t + 3 * m->nt, tr, sizeof tr); m->nt += 2;
    }
    for (int it = 0; it < 2; it++) for (int i = 0; i < m->n; i++) { const double d = f(u, m->p[i]); const BdV gr = bd_grad(f, u, m->p[i], cell * 0.1); const double l = bv_dot(gr, gr); if (l > 0.05) m->p[i] = bv_mad(m->p[i], gr, -bd_clamp(d / l, -cell * 0.5, cell * 0.5)); }
    bd_free(g); bd_free(id); return m;
}
static int bd_find(int *c, int x) { while (c[x] != x) { c[x] = c[c[x]]; x = c[x]; } return x; }
static void bd_keep_largest(BdMesh *m) {    /* fica so com o maior pedaco ligado */
    int *c = BD_NEW(int, m->n), *cnt = BD_NEW(int, m->n), best = 0;
    for (int i = 0; i < m->n; i++) c[i] = i;
    for (int i = 0; i < m->nt; i++) { const int a = bd_find(c, m->t[3 * i]); c[bd_find(c, m->t[3 * i + 1])] = a; c[bd_find(c, m->t[3 * i + 2])] = a; }
    for (int i = 0; i < m->nt; i++) { const int a = bd_find(c, m->t[3 * i]); if (++cnt[a] > cnt[best]) best = a; }
    int nt = 0; for (int i = 0; i < m->nt; i++) if (bd_find(c, m->t[3 * i]) == best) { memmove(m->t + 3 * nt, m->t + 3 * i, sizeof(int) * 3); nt++; }
    m->nt = nt; bd_free(c); bd_free(cnt);
}
static void bd_compact(BdMesh *m) {         /* tira vertices sem uso */
    int *id = BD_NEW(int, m->n), n = 0; for (int i = 0; i < 3 * m->nt; i++) id[m->t[i]] = 1;
    for (int i = 0; i < m->n; i++) if (id[i]) {
        m->p[n] = m->p[i]; if (m->uv) { m->uv[2 * n] = m->uv[2 * i]; m->uv[2 * n + 1] = m->uv[2 * i + 1]; }
        if (m->jt) { memmove(m->jt + n * BD_K, m->jt + i * BD_K, sizeof(int) * BD_K); memmove(m->w + n * BD_K, m->w + i * BD_K, sizeof(double) * BD_K); }
        id[i] = n++;
    }
    for (int i = 0; i < 3 * m->nt; i++) m->t[i] = id[m->t[i]];
    m->n = n; bd_free(id); bd_free(m->adj); bd_free(m->vn); bd_free(m->fn); bd_free(m->en); m->adj = NULL; m->vn = m->fn = m->en = NULL;
}
/* corta a malha onde s = 0 e guarda s > 0; antes puxa para o corte os vertices que ja estao quase nele (sem lascas) */
static BdMesh *bd_clip(BdMesh *m, double *s, double cell, const char *what) {
    const BdNbr nb = bd_neighbors(m);
    for (int i = 0; i < m->n; i++) if (fabs(s[i]) < 0.4 * cell && s[i] != 0) for (int k = nb.off[i]; k < nb.off[i + 1]; k++) { const int j = nb.v[k]; if (s[i] * s[j] < 0 && fabs(s[j]) < 3 * cell) { const double t = s[i] / (s[i] - s[j]); if (t < 0.5) { m->p[i] = bv_lerp(m->p[i], m->p[j], t); s[i] = 0; break; } } }
    BdMesh *r = BD_NEW(BdMesh, 1); int cp = m->n + 1, ct = 0; r->p = BD_NEW(BdV, cp); memcpy(r->p, m->p, sizeof(BdV) * (size_t)m->n); r->n = m->n;
    BdKV *cut = NULL; int nc = 0, cc = 0;               /* cada triangulo cria os seus cortes; os iguais sao juntados no fim */
    for (int i = 0; i < m->nt; i++) {
        const int *t = m->t + 3 * i; int poly[4], np = 0;
        if (s[t[0]] <= 0 && s[t[1]] <= 0 && s[t[2]] <= 0) continue;
        for (int k = 0; k < 3; k++) {
            const int a = t[k], b = t[(k + 1) % 3]; if (s[a] >= 0) poly[np++] = a;
            if ((s[a] > 0 && s[b] < 0) || (s[a] < 0 && s[b] > 0)) {
                const int lo = a < b ? a : b, hi = a < b ? b : a; BD_PUSH(r->p, r->n, cp); BD_PUSH(cut, nc, cc);
                cut[nc].k = bd_ekey(lo, hi); cut[nc++].v = r->n; r->p[r->n] = bv_lerp(m->p[lo], m->p[hi], s[lo] / (s[lo] - s[hi])); poly[np++] = r->n++;
            }
        }
        for (int k = 1; k + 1 < np; k++) { if (ct < 3 * r->nt + 3) { ct = ct ? ct * 2 : 384; r->t = bd_realloc(r->t, sizeof(int) * (size_t)ct); } r->t[3 * r->nt] = poly[0]; r->t[3 * r->nt + 1] = poly[k]; r->t[3 * r->nt + 2] = poly[k + 1]; r->nt++; }
    }
    if (!r->nt) bd_fail("remove this item, or send a model whose joints have usual names (hips, spine, chest, neck, head, upper_arm_l, ...)", "\"%s\": this body has no surface in that region", what);
    if (nc) { qsort(cut, (size_t)nc, sizeof *cut, bkv_cmp); int *to = BD_NEW(int, r->n); for (int i = 0; i < r->n; i++) to[i] = i; for (int i = 1; i < nc; i++) if (cut[i].k == cut[i - 1].k) to[cut[i].v] = to[cut[i - 1].v]; for (int i = 0; i < 3 * r->nt; i++) r->t[i] = to[r->t[i]]; bd_free(to); }
    bd_keep_largest(r); bd_compact(r);
    bd_adjacency(r); int *n = BD_NEW(int, r->n); BdV *a = BD_NEW(BdV, r->n);                        /* barra lisa: media ao longo da borda */
    for (int it = 0; it < 4; it++) {
        memset(n, 0, sizeof(int) * (size_t)r->n); memset(a, 0, sizeof(BdV) * (size_t)r->n);
        for (int i = 0; i < 3 * r->nt; i++) if (r->adj[i] < 0) { const int x = r->t[i], y = r->t[i % 3 == 2 ? i - 2 : i + 1]; a[x] = bv_add(a[x], r->p[y]); a[y] = bv_add(a[y], r->p[x]); n[x]++; n[y]++; }
        for (int i = 0; i < r->n; i++) if (n[i] == 2) r->p[i] = bv_lerp(r->p[i], bv_mul(a[i], 0.5), 0.5);
    }
    bd_free(n); bd_free(a); return r;
}
