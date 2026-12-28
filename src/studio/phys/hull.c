/* ---------- studio/phys/hull.c: poliedro convexo ----------
 * GpPoly e a forma de trabalho (vertices e faces como lacos, anti-horario vistos de fora); cortar por planos faz tudo o que o modulo
 * precisa: celulas de Voronoi, casco de um monte de pontos, volume submerso. GpHull e a forma pronta para colisao, com planos e
 * arestas (cada aresta sabe as duas faces). */
typedef struct { GpV *v; int nv, cv; int *fs, nf, cfs; int *fi, ni, ci; int *tag, ctag; } GpPoly;      /* face f = fi[fs[f] .. fs[f+1]) */
typedef struct { int a, b, f, g; } GpEdge;                                                             /* a -> b no laco da face f; g e a vizinha */
typedef struct { GpV *v; int nv, nf, ne, *fs, *fi, *tag; GpV *fn; double *fd; GpEdge *e; GpV lo, hi, mid; int refs, one_sided; } GpHull;

static void gp_poly_free(GpPoly *p) { free(p->v); free(p->fs); free(p->fi); free(p->tag); memset(p, 0, sizeof *p); }
static int gp_poly_v(GpPoly *p, GpV v) { GP_ROOM(p->v, p->nv, p->cv, 1); p->v[p->nv] = v; return p->nv++; }
static void gp_poly_face(GpPoly *p, const int *idx, int n, int tag) {
    GP_ROOM(p->fs, p->nf + 1, p->cfs, 1); GP_ROOM(p->fi, p->ni, p->ci, n); GP_ROOM(p->tag, p->nf, p->ctag, 1);
    if (!p->nf) p->fs[0] = 0;
    memcpy(p->fi + p->ni, idx, sizeof(int) * (size_t)n); p->ni += n; p->tag[p->nf++] = tag; p->fs[p->nf] = p->ni;
}
static GpPoly gp_poly_box(GpV lo, GpV hi) {
    GpPoly p = {0}; for (int i = 0; i < 8; i++) gp_poly_v(&p, gp_v(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z));
    static const int f[6][4] = {{1, 3, 7, 5}, {0, 4, 6, 2}, {2, 6, 7, 3}, {0, 1, 5, 4}, {4, 5, 7, 6}, {0, 2, 3, 1}};
    for (int i = 0; i < 6; i++) gp_poly_face(&p, f[i], 4, -1 - i); return p;
}
/* prisma de n lados em pe no eixo Y; r1 = raio da base, r2 = do topo (tronco de cone) */
static GpPoly gp_poly_prism(int n, double r1, double r2, double h) {
    GpPoly p = {0}; int top[64], bot[64]; if (n > 64) n = 64; if (n < 3) n = 3;
    for (int i = 0; i < n; i++) { const double a = 2 * GP_PI * i / n, c = gp_cos(a), s = gp_sin(a); gp_poly_v(&p, gp_v(r1 * c, -h / 2, r1 * s)); gp_poly_v(&p, gp_v(r2 * c, h / 2, r2 * s)); }
    for (int i = 0; i < n; i++) { bot[i] = 2 * i; top[i] = 2 * (n - 1 - i) + 1; const int j = (i + 1) % n, q[4] = {2 * i, 2 * i + 1, 2 * j + 1, 2 * j}; gp_poly_face(&p, q, 4, -1); }
    gp_poly_face(&p, top, n, -1); gp_poly_face(&p, bot, n, -1); return p;
}
static GpV gp_poly_area(const GpPoly *p, int f) {      /* vetor de area (normal vezes area) */
    GpV s = {0, 0, 0}; const GpV o = p->v[p->fi[p->fs[f]]];
    for (int i = p->fs[f] + 1; i + 1 < p->fs[f + 1]; i++) s = gp_add(s, gp_cross(gp_sub(p->v[p->fi[i]], o), gp_sub(p->v[p->fi[i + 1]], o)));
    return gp_mul(s, 0.5);
}
/* fica com o lado dot(n, x) <= d; a face nova leva a marca tag. 0 = nao sobrou nada (p fica vazio), 1 = sobrou, 2 = nem encostou */
static int gp_poly_cut(GpPoly *p, GpV n, double d, int tag) {
    if (!p->nf) return 0;
    double big = 0, *s = gp_grow(NULL, sizeof(double) * (size_t)p->nv); for (int i = 0; i < p->nv; i++) big = gp_max(big, fabs(p->v[i].x) + fabs(p->v[i].y) + fabs(p->v[i].z));
    const double eps = 1e-9 * (big + fabs(d)) + 1e-14; int in = 0, out = 0;
    for (int i = 0; i < p->nv; i++) { s[i] = gp_dot(n, p->v[i]) - d; in += s[i] < -eps; out += s[i] > eps; }
    if (!out) { free(s); return in ? 2 : 0; }
    if (!in) { free(s); gp_poly_free(p); return 0; }
    GpPoly q = {0}; int *map = gp_grow(NULL, sizeof(int) * (size_t)p->nv); for (int i = 0; i < p->nv; i++) map[i] = s[i] <= eps ? gp_poly_v(&q, p->v[i]) : -1;
    typedef struct { int a, b, v; } New; New *cut = gp_grow(NULL, sizeof(New) * (size_t)(p->ni + 1)); int nc = 0;
    int *from = gp_grow(NULL, sizeof(int) * (size_t)(p->nf + 1)), *to = gp_grow(NULL, sizeof(int) * (size_t)(p->nf + 1)), nk = 0, *loop = gp_grow(NULL, sizeof(int) * (size_t)(p->ni + p->nf + 4));
    for (int f = 0; f < p->nf; f++) {
        const int a = p->fs[f], b = p->fs[f + 1]; int m = 0, pex = -1, pen = -1;
        for (int i = a; i < b; i++) {
            const int u = p->fi[i], w = p->fi[i + 1 < b ? i + 1 : a], ku = map[u] >= 0, kw = map[w] >= 0;
            if (ku) loop[m++] = map[u];
            if (ku == kw) continue;
            const int lo = u < w ? u : w, hi = u < w ? w : u, inside = ku ? u : w; int id = -1;
            if (s[inside] >= -eps) id = map[inside];
            else { for (int k = 0; k < nc; k++) if (cut[k].a == lo && cut[k].b == hi) { id = cut[k].v; break; }
                if (id < 0) { const double t = s[lo] / (s[lo] - s[hi]); id = gp_poly_v(&q, gp_mad(p->v[lo], gp_sub(p->v[hi], p->v[lo]), t)); cut[nc].a = lo; cut[nc].b = hi; cut[nc++].v = id; } }
            loop[m++] = id; if (ku) pex = id; else pen = id;
        }
        int k = 0; for (int i = 0; i < m; i++) if (!k || loop[k - 1] != loop[i]) loop[k++] = loop[i];
        while (k > 1 && loop[k - 1] == loop[0]) k--;
        if (k >= 3) gp_poly_face(&q, loop, k, p->tag[f]);
        if (pex >= 0 && pen >= 0 && pex != pen) { from[nk] = pen; to[nk++] = pex; }
    }
    if (nk >= 3) {      /* a tampa: liga os segmentos deixados pelas faces cortadas */
        int m = 0, cur = from[0]; do { loop[m++] = cur; int nx = -1; for (int k = 0; k < nk; k++) if (from[k] == cur) { nx = to[k]; break; } cur = nx; } while (cur >= 0 && cur != from[0] && m <= nk);
        if (m >= 3) gp_poly_face(&q, loop, m, tag);
    }
    free(s); free(map); free(cut); free(from); free(to); free(loop); gp_poly_free(p); *p = q;
    if (p->nf < 4) { gp_poly_free(p); return 0; }
    return 1;
}
static GpPoly gp_poly_copy(const GpPoly *p) { GpPoly q = {0}; for (int i = 0; i < p->nv; i++) gp_poly_v(&q, p->v[i]); for (int f = 0; f < p->nf; f++) gp_poly_face(&q, p->fi + p->fs[f], p->fs[f + 1] - p->fs[f], p->tag[f]); return q; }
/* volume, centro e tensor de inercia em volta do centro (densidade 1), somando tetraedros */
static double gp_poly_mass(const GpPoly *p, GpV *cen, GpM *inertia) {
    if (cen) *cen = gp_v(0, 0, 0);
    if (inertia) memset(inertia, 0, sizeof *inertia);
    if (!p->nf) return 0;
    const GpV o = p->v[0]; double vol = 0, C[6] = {0}; GpV c = {0, 0, 0};
    for (int f = 0; f < p->nf; f++) for (int i = p->fs[f] + 1; i + 1 < p->fs[f + 1]; i++) {
        const GpV a = gp_sub(p->v[p->fi[p->fs[f]]], o), b = gp_sub(p->v[p->fi[i]], o), e = gp_sub(p->v[p->fi[i + 1]], o), s = gp_add(a, gp_add(b, e));
        const double w = gp_dot(a, gp_cross(b, e)) / 6; vol += w; c = gp_mad(c, s, w / 4);
#define GP_COV(i1, i2) (w / 20 * (a.i1 * a.i2 + b.i1 * b.i2 + e.i1 * e.i2 + s.i1 * s.i2))
        C[0] += GP_COV(x, x); C[1] += GP_COV(y, y); C[2] += GP_COV(z, z); C[3] += GP_COV(x, y); C[4] += GP_COV(x, z); C[5] += GP_COV(y, z);
    }
    if (!(vol > 1e-300)) return 0;
    c = gp_mul(c, 1 / vol); if (cen) *cen = gp_add(o, c);
    if (inertia) {
        C[0] -= vol * c.x * c.x; C[1] -= vol * c.y * c.y; C[2] -= vol * c.z * c.z; C[3] -= vol * c.x * c.y; C[4] -= vol * c.x * c.z; C[5] -= vol * c.y * c.z;
        GpM r = {{C[1] + C[2], -C[3], -C[4], -C[3], C[0] + C[2], -C[5], -C[4], -C[5], C[0] + C[1]}}; *inertia = r;
    }
    return vol;
}
static void gp_hull_free(GpHull *h) { if (h && --h->refs <= 0) { free(h->v); free(h->fs); free(h->fi); free(h->tag); free(h->fn); free(h->fd); free(h->e); free(h); } }
/* da forma de trabalho para a de colisao; faces sem area somem. NULL se nao e um solido */
static GpHull *gp_hull_make(const GpPoly *p) {
    if (p->nf < 4) return NULL;
    GpHull *h = gp_zero(sizeof *h); h->refs = 1; h->nv = p->nv; h->nf = p->nf;
    h->v = gp_grow(NULL, sizeof(GpV) * (size_t)p->nv); memcpy(h->v, p->v, sizeof(GpV) * (size_t)p->nv);
    h->fs = gp_grow(NULL, sizeof(int) * (size_t)(p->nf + 1)); memcpy(h->fs, p->fs, sizeof(int) * (size_t)(p->nf + 1));
    h->fi = gp_grow(NULL, sizeof(int) * (size_t)p->ni); memcpy(h->fi, p->fi, sizeof(int) * (size_t)p->ni);
    h->tag = gp_grow(NULL, sizeof(int) * (size_t)p->nf); memcpy(h->tag, p->tag, sizeof(int) * (size_t)p->nf);
    h->fn = gp_grow(NULL, sizeof(GpV) * (size_t)p->nf); h->fd = gp_grow(NULL, sizeof(double) * (size_t)p->nf); h->e = gp_grow(NULL, sizeof(GpEdge) * (size_t)p->ni);
    h->lo = h->hi = p->v[0]; for (int i = 1; i < p->nv; i++) { h->lo = gp_vmin(h->lo, p->v[i]); h->hi = gp_vmax(h->hi, p->v[i]); }
    for (int f = 0; f < p->nf; f++) {
        h->fn[f] = gp_norm(gp_poly_area(p, f)); double d = 0; const int a = h->fs[f], b = h->fs[f + 1]; for (int i = a; i < b; i++) d += gp_dot(h->fn[f], h->v[h->fi[i]]); h->fd[f] = d / (b - a);
        for (int i = a; i < b; i++) { const int u = h->fi[i], w = h->fi[i + 1 < b ? i + 1 : a]; int k = 0; for (; k < h->ne; k++) if (h->e[k].a == w && h->e[k].b == u && h->e[k].g < 0) { h->e[k].g = f; break; } if (k == h->ne) { GpEdge e = {u, w, f, -1}; h->e[h->ne++] = e; } }
    }
    for (int k = 0; k < h->ne; k++) if (h->e[k].g < 0) h->e[k].g = h->e[k].f;
    GpV c; gp_poly_mass(p, &c, NULL); h->mid = c; return h;
}
static GpPoly gp_hull_poly(const GpHull *h) { GpPoly q = {0}; for (int i = 0; i < h->nv; i++) gp_poly_v(&q, h->v[i]); for (int f = 0; f < h->nf; f++) gp_poly_face(&q, h->fi + h->fs[f], h->fs[f + 1] - h->fs[f], h->tag[f]); return q; }
/* envoltorio convexo de pontos por 26 direcoes: contem todos os pontos, exato para caixas, com numero de faces limitado (o que um
 * colisor de jogo quer); nao e o casco exato */
static GpPoly gp_poly_wrap(const GpV *v, int n) {
    GpPoly p = {0}; if (n < 1) return p;
    GpV lo = v[0], hi = v[0]; for (int i = 1; i < n; i++) { lo = gp_vmin(lo, v[i]); hi = gp_vmax(hi, v[i]); }
    const double pad = 1e-4 + 1e-4 * gp_len(gp_sub(hi, lo)); if (hi.x - lo.x < pad) { hi.x += pad; lo.x -= pad; } if (hi.y - lo.y < pad) { hi.y += pad; lo.y -= pad; } if (hi.z - lo.z < pad) { hi.z += pad; lo.z -= pad; }
    p = gp_poly_box(lo, hi);
    for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) for (int z = -1; z <= 1; z++) {
        if (abs(x) + abs(y) + abs(z) < 2) continue;
        const GpV e = gp_sub(hi, lo), k = gp_norm(gp_v(x / e.x, y / e.y, z / e.z)); double d = -1e300; for (int i = 0; i < n; i++) d = gp_max(d, gp_dot(k, v[i])); gp_poly_cut(&p, k, d, 0);
    }
    return p;
}
