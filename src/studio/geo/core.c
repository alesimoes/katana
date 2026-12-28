/* ---------- studio/geo/core.c: malha, vetores, mapa de arestas, conferencia ---------- */
static __thread char g_geo_err[300];
GEO_API const char *geo_err(void) { return g_geo_err; }
__attribute__((format(printf, 1, 2))) static int geo_fail(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(g_geo_err, sizeof g_geo_err, fmt, ap); va_end(ap); return 0;
}
static void *geo_realloc(void *p, size_t n) { void *q = realloc(p, n ? n : 1); if (!q) { fprintf(stderr, "geo: out of memory (%zu bytes)\n", n); abort(); } return q; }
static void *geo_zalloc(size_t n) { void *q = calloc(1, n ? n : 1); if (!q) { fprintf(stderr, "geo: out of memory (%zu bytes)\n", n); abort(); } return q; }
#define GEO_NEW(T, n) ((T *)geo_zalloc(sizeof(T) * (size_t)(n)))
#define GEO_MAXT 40000000            /* teto de triangulos de qualquer malha gerada */
#define GEO_PI 3.14159265358979323846

static inline GV3 gv(double x, double y, double z) { GV3 r = {x, y, z}; return r; }
static inline GV3 gv_add(GV3 a, GV3 b) { return gv(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline GV3 gv_sub(GV3 a, GV3 b) { return gv(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline GV3 gv_mul(GV3 a, double s) { return gv(a.x * s, a.y * s, a.z * s); }
static inline GV3 gv_mad(GV3 a, GV3 b, double s) { return gv(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline double gv_dot(GV3 a, GV3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline GV3 gv_cross(GV3 a, GV3 b) { return gv(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline double gv_len(GV3 a) { return sqrt(gv_dot(a, a)); }
static inline double gv_dist(GV3 a, GV3 b) { return gv_len(gv_sub(a, b)); }
static inline GV3 gv_norm(GV3 a) { double l = gv_len(a); return l > 1e-300 ? gv_mul(a, 1 / l) : gv(0, 0, 0); }
static inline GV3 gv_lerp(GV3 a, GV3 b, double t) { return gv_mad(a, gv_sub(b, a), t); }
static inline double gv_get(GV3 a, int k) { return k == 0 ? a.x : k == 1 ? a.y : a.z; }
static inline double geo_clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static int geo_finite(double x) { uint64_t b; memcpy(&b, &x, 8); return (b & 0x7ff0000000000000ull) != 0x7ff0000000000000ull; }
static GV3 gv_perp(GV3 d) { GV3 a = fabs(d.x) < 0.6 * gv_len(d) ? gv(1, 0, 0) : gv(0, 1, 0); return gv_norm(gv_cross(d, a)); }

/* mapa uint64 -> int, enderecamento aberto; a chave ~0 e reservada */
typedef struct { uint64_t *k; int *v; size_t cap, n; } GeoMap;
static uint64_t geo_mix(uint64_t x) { x ^= x >> 31; x *= 0x9E3779B97F4A7C15ull; x ^= x >> 29; x *= 0xBF58476D1CE4E5B9ull; return x ^ (x >> 32); }
static void gm_init(GeoMap *m, size_t want) { size_t c = 16; while (c < want * 2) c *= 2; m->cap = c; m->n = 0; m->k = (uint64_t *)geo_realloc(NULL, c * 8); memset(m->k, 0xff, c * 8); m->v = (int *)geo_realloc(NULL, c * sizeof(int)); }
static void gm_free(GeoMap *m) { free(m->k); free(m->v); memset(m, 0, sizeof *m); }
static int *gm_put(GeoMap *m, uint64_t k, int *isnew) {      /* devolve a casa do valor */
    if (m->n * 2 >= m->cap) {
        GeoMap o = *m; gm_init(m, o.cap);
        for (size_t i = 0; i < o.cap; i++) if (o.k[i] != ~0ull) { int nw; *gm_put(m, o.k[i], &nw) = o.v[i]; }
        free(o.k); free(o.v);
    }
    size_t i = geo_mix(k) & (m->cap - 1);
    while (m->k[i] != ~0ull && m->k[i] != k) i = (i + 1) & (m->cap - 1);
    *isnew = m->k[i] == ~0ull;
    if (*isnew) { m->k[i] = k; m->v[i] = -1; m->n++; }
    return &m->v[i];
}
static int gm_get(const GeoMap *m, uint64_t k) {
    size_t i = geo_mix(k) & (m->cap - 1);
    while (m->k[i] != ~0ull) { if (m->k[i] == k) return m->v[i]; i = (i + 1) & (m->cap - 1); }
    return -1;
}
static inline uint64_t geo_ekey(int a, int b) { return a < b ? (uint64_t)(uint32_t)a << 32 | (uint32_t)b : (uint64_t)(uint32_t)b << 32 | (uint32_t)a; }
static inline uint64_t geo_dkey(int a, int b) { return (uint64_t)(uint32_t)a << 32 | (uint32_t)b; }

typedef struct { int *v; int n, cap; } GeoInts;
static void gi_push(GeoInts *a, int x) { if (a->n == a->cap) { a->cap = a->cap ? a->cap * 2 : 16; a->v = (int *)geo_realloc(a->v, sizeof(int) * (size_t)a->cap); } a->v[a->n++] = x; }

static int uf_find(int *u, int a) { while (u[a] != a) { u[a] = u[u[a]]; a = u[a]; } return a; }
static void uf_join(int *u, int a, int b) { a = uf_find(u, a); b = uf_find(u, b); if (a < b) u[b] = a; else u[a] = b; }

/* internas usadas antes de definidas */
static uint8_t *geo_split_pairs(GeoMesh *m, int **opp, int nlock);
static void geo_tidy(GeoMesh *m, const uint8_t *lock);

/* ---- malha ---- */
GEO_API GeoMesh *geo_new(void) { return GEO_NEW(GeoMesh, 1); }
GEO_API void geo_free(GeoMesh *m) {
    if (!m) return;
    free(m->p); free(m->t); free(m->mat); free(m->grp); free(m->uv); free(m->nr); free(m->tg); free(m->col); free(m->jn); free(m->wt); free(m);
}
static void geo_reserve(GeoMesh *m, int nv, int nt) {
    if (nv > m->cv) {
        int c = m->cv ? m->cv : 64, o = m->cv; while (c < nv) c = c > 700000000 ? nv : c * 2;
#define GR(f) if (m->f) { *(void **)&m->f = geo_realloc(m->f, sizeof *m->f * (size_t)c); memset(m->f + o, 0, sizeof *m->f * (size_t)(c - o)); }
        *(void **)&m->p = geo_realloc(m->p, sizeof *m->p * (size_t)c); GR(col) GR(jn) GR(wt)
        m->cv = c;
#undef GR
    }
    if (nt > m->ct) {
        int c = m->ct ? m->ct : 64, o = m->ct; while (c < nt) c = c > 300000000 ? nt : c * 2;
        *(void **)&m->t = geo_realloc(m->t, sizeof *m->t * (size_t)c); m->mat = (int *)geo_realloc(m->mat, sizeof(int) * (size_t)c); m->grp = (int *)geo_realloc(m->grp, sizeof(int) * (size_t)c);
#define GR(f) if (m->f) { *(void **)&m->f = geo_realloc(m->f, sizeof *m->f * 3 * (size_t)c); memset(m->f + 3 * (size_t)o, 0, sizeof *m->f * 3 * (size_t)(c - o)); }
        GR(uv) GR(nr) GR(tg)
#undef GR
        m->ct = c;
    }
}
GEO_API void geo_attr(GeoMesh *m, int fl) {
    geo_reserve(m, 1, 1);
#define GA(bit, f, n) if ((fl & bit) && !m->f) *(void **)&m->f = geo_zalloc(sizeof *m->f * (size_t)(n));
    GA(GEO_UV, uv, 3 * (size_t)m->ct) GA(GEO_NR, nr, 3 * (size_t)m->ct) GA(GEO_TG, tg, 3 * (size_t)m->ct) GA(GEO_COL, col, m->cv) GA(GEO_SKIN, jn, m->cv) GA(GEO_SKIN, wt, m->cv)
#undef GA
}
GEO_API void geo_drop(GeoMesh *m, int fl) {
#define GEO_GD(bit, f) if (fl & bit) { free(m->f); m->f = NULL; }
    GEO_GD(GEO_UV, uv) GEO_GD(GEO_NR, nr) GEO_GD(GEO_TG, tg) GEO_GD(GEO_COL, col) GEO_GD(GEO_SKIN, jn) GEO_GD(GEO_SKIN, wt)
#undef GEO_GD
}
static int geo_flags(const GeoMesh *m) { return (m->uv ? GEO_UV : 0) | (m->nr ? GEO_NR : 0) | (m->tg ? GEO_TG : 0) | (m->col ? GEO_COL : 0) | (m->jn ? GEO_SKIN : 0); }
GEO_API int geo_vert(GeoMesh *m, GV3 p) {
    if (m->nv == m->cv) geo_reserve(m, m->nv + 1, 0);
    if (m->col) m->col[m->nv][0] = m->col[m->nv][1] = m->col[m->nv][2] = m->col[m->nv][3] = 1;
    m->p[m->nv] = p; return m->nv++;
}
GEO_API int geo_tri(GeoMesh *m, int a, int b, int c, int mat) {
    if (m->nt == m->ct) geo_reserve(m, 0, m->nt + 1);
    m->t[m->nt][0] = a; m->t[m->nt][1] = b; m->t[m->nt][2] = c; m->mat[m->nt] = mat; m->grp[m->nt] = -1; return m->nt++;
}
GEO_API int geo_quad(GeoMesh *m, int a, int b, int c, int d, int mat) { int t = geo_tri(m, a, b, c, mat); geo_tri(m, a, c, d, mat); return t; }
static void geo_cp_vattr(GeoMesh *d, int i, const GeoMesh *s, int j) {
    if (d->col) { if (s->col) memcpy(d->col[i], s->col[j], 16); else d->col[i][0] = d->col[i][1] = d->col[i][2] = d->col[i][3] = 1; }
    if (d->jn && s->jn) { memcpy(d->jn[i], s->jn[j], 8); memcpy(d->wt[i], s->wt[j], 16); }
}
static void geo_cp_tattr(GeoMesh *d, int i, const GeoMesh *s, int j) {
    d->mat[i] = s->mat[j]; d->grp[i] = s->grp[j];
    if (d->uv && s->uv) memcpy(d->uv + 3 * (size_t)i, s->uv + 3 * (size_t)j, 24);
    if (d->nr && s->nr) memcpy(d->nr + 3 * (size_t)i, s->nr + 3 * (size_t)j, 36);
    if (d->tg && s->tg) memcpy(d->tg + 3 * (size_t)i, s->tg + 3 * (size_t)j, 48);
}
/* mistura de dois vertices (cor e pesos de osso, com os quatro maiores) */
static void geo_mix_vattr(GeoMesh *d, int i, const GeoMesh *s, const int *src, const double *w, int n) {
    if (d->col) { double c[4] = {0}; for (int a = 0; a < n; a++) for (int k = 0; k < 4; k++) c[k] += w[a] * (s->col ? s->col[src[a]][k] : 1); for (int k = 0; k < 4; k++) d->col[i][k] = (float)c[k]; }
    if (d->jn && s->jn) {
        int j[64], m = 0; double q[64];
        for (int a = 0; a < n; a++) for (int k = 0; k < 4; k++) {
            double x = w[a] * s->wt[src[a]][k]; if (x <= 0) continue;
            int o = 0; while (o < m && j[o] != s->jn[src[a]][k]) o++;
            if (o == m) { if (m == 64) continue; j[m] = s->jn[src[a]][k]; q[m++] = 0; }
            q[o] += x;
        }
        double sum = 0; int pick[4] = {0}; double pw[4] = {0};
        for (int k = 0; k < 4; k++) { int b = -1; for (int o = 0; o < m; o++) if (q[o] > 0 && (b < 0 || q[o] > q[b])) b = o; if (b < 0) break; pick[k] = j[b]; pw[k] = q[b]; sum += q[b]; q[b] = 0; }
        for (int k = 0; k < 4; k++) { d->jn[i][k] = (uint16_t)pick[k]; d->wt[i][k] = sum > 0 ? (float)(pw[k] / sum) : 0; }
    }
}
GEO_API void geo_append(GeoMesh *m, const GeoMesh *o, const GeoXf *xf) {
    GeoMesh *c = NULL; if (xf || o == m) { c = geo_copy(o); if (xf) geo_transform(c, *xf); o = c; }
    geo_reserve(m, m->nv + o->nv, m->nt + o->nt);
    int had = m->nv > 0 ? geo_flags(m) : 0, before = m->nv; geo_attr(m, geo_flags(o));
    if (m->col && !(had & GEO_COL)) for (int i = 0; i < before; i++) for (int k = 0; k < 4; k++) m->col[i][k] = 1;
    int bv = m->nv;
    for (int i = 0; i < o->nv; i++) geo_cp_vattr(m, geo_vert(m, o->p[i]), o, i);
    for (int i = 0; i < o->nt; i++) geo_cp_tattr(m, geo_tri(m, o->t[i][0] + bv, o->t[i][1] + bv, o->t[i][2] + bv, 0), o, i);
    geo_free(c);
}
GEO_API GeoMesh *geo_copy(const GeoMesh *m) {
    GeoMesh *c = geo_new(); geo_reserve(c, m->nv, m->nt); geo_attr(c, geo_flags(m));
    for (int i = 0; i < m->nv; i++) geo_cp_vattr(c, geo_vert(c, m->p[i]), m, i);
    for (int i = 0; i < m->nt; i++) geo_cp_tattr(c, geo_tri(c, m->t[i][0], m->t[i][1], m->t[i][2], 0), m, i);
    return c;
}

/* ---- transformacoes ---- */
GEO_API GeoXf geo_xf_id(void) { GeoXf x = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}}; return x; }
GEO_API GeoXf geo_xf_mul(GeoXf a, GeoXf b) {
    GeoXf r;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) { double s = j == 3 ? a.m[i * 4 + 3] : 0; for (int k = 0; k < 3; k++) s += a.m[i * 4 + k] * b.m[k * 4 + j]; r.m[i * 4 + j] = s; }
    return r;
}
GEO_API GeoXf geo_xf_trs(GV3 t, const double q[4], GV3 s) {
    double x = q ? q[0] : 0, y = q ? q[1] : 0, z = q ? q[2] : 0, w = q ? q[3] : 1;
    GeoXf r = {{(1 - 2 * (y * y + z * z)) * s.x, 2 * (x * y - z * w) * s.y, 2 * (x * z + y * w) * s.z, t.x,
                2 * (x * y + z * w) * s.x, (1 - 2 * (x * x + z * z)) * s.y, 2 * (y * z - x * w) * s.z, t.y,
                2 * (x * z - y * w) * s.x, 2 * (y * z + x * w) * s.y, (1 - 2 * (x * x + y * y)) * s.z, t.z}};
    return r;
}
GEO_API GeoXf geo_xf_axis(GV3 a, double rad) { a = gv_norm(a); double s = sin(rad / 2), q[4] = {a.x * s, a.y * s, a.z * s, cos(rad / 2)}; return geo_xf_trs(gv(0, 0, 0), q, gv(1, 1, 1)); }
static GV3 geo_xf_pt(const GeoXf *x, GV3 p) { const double *m = x->m; return gv(m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]); }
static GV3 geo_xf_dir(const GeoXf *x, GV3 p) { const double *m = x->m; return gv(m[0] * p.x + m[1] * p.y + m[2] * p.z, m[4] * p.x + m[5] * p.y + m[6] * p.z, m[8] * p.x + m[9] * p.y + m[10] * p.z); }
static double geo_xf_det(const GeoXf *x) { const double *m = x->m; return gv_dot(gv(m[0], m[4], m[8]), gv_cross(gv(m[1], m[5], m[9]), gv(m[2], m[6], m[10]))); }
GEO_API void geo_flip(GeoMesh *m) {
    for (int i = 0; i < m->nt; i++) {
        int x = m->t[i][1]; m->t[i][1] = m->t[i][2]; m->t[i][2] = x;
#define SW(f, n) if (m->f) { float b[4]; memcpy(b, m->f[3 * i + 1], n); memcpy(m->f[3 * i + 1], m->f[3 * i + 2], n); memcpy(m->f[3 * i + 2], b, n); }
        SW(uv, 8) SW(nr, 12) SW(tg, 16)
#undef SW
        for (int k = 0; k < 3; k++) { if (m->nr) for (int c = 0; c < 3; c++) m->nr[3 * i + k][c] = -m->nr[3 * i + k][c]; if (m->tg) m->tg[3 * i + k][3] = -m->tg[3 * i + k][3]; }
    }
}
GEO_API void geo_transform(GeoMesh *m, GeoXf x) {
    for (int i = 0; i < m->nv; i++) m->p[i] = geo_xf_pt(&x, m->p[i]);
    double det = geo_xf_det(&x); const double *a = x.m;
    if (m->nr) {                                    /* normal: matriz dos cofatores (inversa transposta sem dividir) */
        GV3 c0 = gv(a[0], a[4], a[8]), c1 = gv(a[1], a[5], a[9]), c2 = gv(a[2], a[6], a[10]), n0 = gv_cross(c1, c2), n1 = gv_cross(c2, c0), n2 = gv_cross(c0, c1);
        for (int i = 0; i < 3 * m->nt; i++) { float *n = m->nr[i]; GV3 r = gv_norm(gv_mul(gv_mad(gv_mad(gv_mul(n0, n[0]), n1, n[1]), n2, n[2]), det < 0 ? -1 : 1)); n[0] = (float)r.x; n[1] = (float)r.y; n[2] = (float)r.z; }
    }
    if (m->tg) for (int i = 0; i < 3 * m->nt; i++) { float *n = m->tg[i]; GV3 r = gv_norm(geo_xf_dir(&x, gv(n[0], n[1], n[2]))); n[0] = (float)r.x; n[1] = (float)r.y; n[2] = (float)r.z; if (det < 0) n[3] = -n[3]; }
    if (det < 0) {                                  /* espelho: troca o sentido, mantendo as normais ja certas */
        geo_flip(m);
        if (m->nr) for (int i = 0; i < 3 * m->nt; i++) for (int c = 0; c < 3; c++) m->nr[i][c] = -m->nr[i][c];
        if (m->tg) for (int i = 0; i < 3 * m->nt; i++) m->tg[i][3] = -m->tg[i][3];
    }
}

/* ---- medidas ---- */
GEO_API void geo_bounds(const GeoMesh *m, GV3 *lo, GV3 *hi) {
    *lo = gv(1e300, 1e300, 1e300); *hi = gv(-1e300, -1e300, -1e300);
    for (int i = 0; i < m->nv; i++) {
        GV3 p = m->p[i];
        if (p.x < lo->x) lo->x = p.x;
        if (p.y < lo->y) lo->y = p.y;
        if (p.z < lo->z) lo->z = p.z;
        if (p.x > hi->x) hi->x = p.x;
        if (p.y > hi->y) hi->y = p.y;
        if (p.z > hi->z) hi->z = p.z;
    }
    if (!m->nv) *lo = *hi = gv(0, 0, 0);
}
static double geo_diag(const GeoMesh *m) { GV3 a, b; geo_bounds(m, &a, &b); return gv_dist(a, b); }
static inline GV3 geo_tn(const GeoMesh *m, int t) { const int *v = m->t[t]; return gv_cross(gv_sub(m->p[v[1]], m->p[v[0]]), gv_sub(m->p[v[2]], m->p[v[0]])); }   /* normal com o dobro da area */
GEO_API double geo_volume(const GeoMesh *m) {
    double s = 0; if (!m->nv) return 0; GV3 o = m->p[0];
    for (int i = 0; i < m->nt; i++) s += gv_dot(gv_sub(m->p[m->t[i][0]], o), gv_cross(gv_sub(m->p[m->t[i][1]], o), gv_sub(m->p[m->t[i][2]], o)));
    return s / 6;
}
GEO_API double geo_area(const GeoMesh *m) { double s = 0; for (int i = 0; i < m->nt; i++) s += gv_len(geo_tn(m, i)); return s / 2; }

/* ---- edicao em massa ---- */
static void geo_mv_tri(GeoMesh *m, int d, int s) { if (d != s) { memcpy(m->t[d], m->t[s], sizeof m->t[0]); geo_cp_tattr(m, d, m, s); } }
static int geo_keep(GeoMesh *m, const uint8_t *keep) { int n = 0; for (int i = 0; i < m->nt; i++) if (keep[i]) geo_mv_tri(m, n++, i); int d = m->nt - n; m->nt = n; return d; }
GEO_API int geo_compact(GeoMesh *m) {
    int *r = GEO_NEW(int, m->nv), n = 0;
    for (int i = 0; i < m->nt; i++) for (int k = 0; k < 3; k++) r[m->t[i][k]] = 1;
    for (int i = 0; i < m->nv; i++) if (r[i]) { if (n != i) { m->p[n] = m->p[i]; geo_cp_vattr(m, n, m, i); } r[i] = n++; }
    for (int i = 0; i < m->nt; i++) for (int k = 0; k < 3; k++) m->t[i][k] = r[m->t[i][k]];
    int d = m->nv - n; m->nv = n; free(r); return d;
}
static int geo_drop_collapsed(GeoMesh *m) {
    uint8_t *k = GEO_NEW(uint8_t, m->nt); for (int i = 0; i < m->nt; i++) k[i] = m->t[i][0] != m->t[i][1] && m->t[i][1] != m->t[i][2] && m->t[i][2] != m->t[i][0];
    int d = geo_keep(m, k); free(k); return d;
}
static uint64_t geo_cell(int64_t x, int64_t y, int64_t z) { uint64_t h = geo_mix((uint64_t)x * 0x9E3779B97F4A7C15ull ^ geo_mix((uint64_t)y * 0xC2B2AE3D27D4EB4Full ^ geo_mix((uint64_t)z + 0x165667B19E3779F9ull))); return h == ~0ull ? 0 : h; }
GEO_API int geo_weld(GeoMesh *m, double eps) {
    if (!m->nv) return 0;
    GV3 lo, hi; geo_bounds(m, &lo, &hi);
    double cell = eps > 0 ? eps * 2 : 1; int *r = GEO_NEW(int, m->nv), *next = GEO_NEW(int, m->nv), gone = 0; GeoMap g; gm_init(&g, (size_t)m->nv);
    for (int i = 0; i < m->nv; i++) {
        GV3 p = m->p[i]; int hit = -1, nw;
        if (eps > 0) {
            int64_t c[3], d[3]; double q[3] = {(p.x - lo.x) / cell, (p.y - lo.y) / cell, (p.z - lo.z) / cell};
            for (int k = 0; k < 3; k++) { c[k] = (int64_t)floor(q[k]); d[k] = q[k] - (double)c[k] < 0.5 ? -1 : 1; }      /* raio = meia celula: 8 vizinhas bastam */
            for (int k = 0; k < 8 && hit < 0; k++) for (int j = gm_get(&g, geo_cell(c[0] + (k & 1 ? d[0] : 0), c[1] + (k & 2 ? d[1] : 0), c[2] + (k & 4 ? d[2] : 0))); j >= 0; j = next[j]) if (gv_dist(m->p[j], p) <= eps) { hit = j; break; }
            if (hit < 0) { int *s = gm_put(&g, geo_cell(c[0], c[1], c[2]), &nw); next[i] = *s; *s = i; }
        } else {
            int64_t b[3]; double q[3] = {p.x + 0.0, p.y + 0.0, p.z + 0.0}; for (int k = 0; k < 3; k++) { if (q[k] == 0) q[k] = 0; memcpy(&b[k], &q[k], 8); }
            int *s = gm_put(&g, geo_cell(b[0], b[1], b[2]), &nw);
            for (int j = *s; j >= 0; j = next[j]) if (m->p[j].x == p.x && m->p[j].y == p.y && m->p[j].z == p.z) { hit = j; break; }
            if (hit < 0) { next[i] = *s; *s = i; }
        }
        if (hit >= 0) { r[i] = hit; gone++; } else r[i] = i;
    }
    for (int i = 0; i < m->nt; i++) for (int k = 0; k < 3; k++) m->t[i][k] = r[m->t[i][k]];
    free(r); free(next); gm_free(&g);
    if (gone) { geo_drop_collapsed(m); geo_compact(m); }
    return gone;
}

/* ---- topologia ---- */
GEO_API int *geo_opposites(const GeoMesh *m) {
    int n = 3 * m->nt, *opp = GEO_NEW(int, n), *next = GEO_NEW(int, n); GeoMap g; gm_init(&g, (size_t)n / 2 + 1);
    for (int h = 0; h < n; h++) { int nw, *s = gm_put(&g, geo_ekey(m->t[h / 3][h % 3], m->t[h / 3][(h + 1) % 3]), &nw); next[h] = *s; *s = h; opp[h] = -3; }
    for (int h = 0; h < n; h++) if (opp[h] == -3) {
        int first = gm_get(&g, geo_ekey(m->t[h / 3][h % 3], m->t[h / 3][(h + 1) % 3])), c = 0; for (int e = first; e >= 0; e = next[e]) c++;
        int a = first, b = next[first];
        if (c == 1) opp[a] = -1;
        else if (c == 2 && m->t[a / 3][a % 3] != m->t[b / 3][b % 3]) { opp[a] = b; opp[b] = a; }
        else for (int e = first; e >= 0; e = next[e]) opp[e] = -2;
    }
    free(next); gm_free(&g); return opp;
}
static int geo_cmp3(const void *a, const void *b) { return memcmp(a, b, 12); }
GEO_API GeoCheck geo_check(const GeoMesh *m, int self) {
    GeoCheck c; memset(&c, 0, sizeof c); c.nt = m->nt; c.self_hits = -1;
    uint8_t *used = GEO_NEW(uint8_t, m->nv);
    for (int i = 0; i < m->nt; i++) for (int k = 0; k < 3; k++) { int v = m->t[i][k]; if (v < 0 || v >= m->nv) c.bad_index++; else if (!used[v]) { used[v] = 1; c.nv++; if (!geo_finite(m->p[v].x) || !geo_finite(m->p[v].y) || !geo_finite(m->p[v].z)) c.nonfinite++; } }
    free(used);
    if (c.bad_index || c.nonfinite || !m->nt) return c;
    int n = 3 * m->nt, *opp = geo_opposites(m), *next = GEO_NEW(int, n), *u = GEO_NEW(int, n), *vu = GEO_NEW(int, m->nv); GeoMap g; gm_init(&g, (size_t)n / 2 + 1);
    for (int h = 0; h < n; h++) { int nw, *s = gm_put(&g, geo_ekey(m->t[h / 3][h % 3], m->t[h / 3][(h + 1) % 3]), &nw); next[h] = *s; *s = h; u[h] = h; }
    for (size_t i = 0; i < g.cap; i++) if (g.k[i] != ~0ull) {
        int k = 0, bal = 0; for (int e = g.v[i]; e >= 0; e = next[e]) { k++; bal += m->t[e / 3][e % 3] < m->t[e / 3][(e + 1) % 3] ? 1 : -1; }
        c.edges++; if (k == 1) c.open_edges++; else if (k > 2) c.nonmanifold_edges++; else if (bal) c.flipped_edges++;
    }
    for (int i = 0; i < m->nv; i++) vu[i] = i;
    for (int h = 0; h < n; h++) {
        uf_join(vu, m->t[h / 3][0], m->t[h / 3][h % 3]);
        if (opp[h] >= 0) { int o = opp[h]; uf_join(u, h, o / 3 * 3 + (o + 1) % 3); uf_join(u, h / 3 * 3 + (h + 1) % 3, o); }      /* cantos do mesmo vertice nos dois lados */
    }
    uint8_t *seen = GEO_NEW(uint8_t, m->nv);
    for (int h = 0; h < n; h++) if (uf_find(u, h) == h) { int v = m->t[h / 3][h % 3]; if (seen[v] == 1) { c.nonmanifold_verts++; seen[v] = 2; } else if (!seen[v]) seen[v] = 1; }
    for (int i = 0; i < m->nv; i++) if (seen[i] && uf_find(vu, i) == i) c.components++;
    free(seen); free(vu); free(u); free(next); free(opp); gm_free(&g);
    int (*s)[3] = (int (*)[3])geo_zalloc(12 * (size_t)m->nt);
    for (int i = 0; i < m->nt; i++) {
        int a = m->t[i][0], b = m->t[i][1], d = m->t[i][2], x; GV3 e0 = gv_sub(m->p[b], m->p[a]), e1 = gv_sub(m->p[d], m->p[a]), e2 = gv_sub(m->p[d], m->p[b]);
        double l = fmax(gv_dot(e0, e0), fmax(gv_dot(e1, e1), gv_dot(e2, e2))), ar = gv_len(gv_cross(e0, e1));
        if (a == b || b == d || a == d || ar <= 1e-12 * l) c.degenerate++;
        c.area += ar / 2;
        if (a > b) { x = a; a = b; b = x; }
        if (b > d) { x = b; b = d; d = x; }
        if (a > b) { x = a; a = b; b = x; }
        s[i][0] = a; s[i][1] = b; s[i][2] = d;
    }
    qsort(s, (size_t)m->nt, 12, geo_cmp3);
    for (int i = 1; i < m->nt; i++) if (!memcmp(s[i], s[i - 1], 12)) c.duplicate++;
    free(s);
    c.volume = geo_volume(m); c.euler = c.nv - c.edges + c.nt;
    c.closed = !c.open_edges && !c.nonmanifold_edges && !c.nonmanifold_verts && !c.flipped_edges;
    if (self) c.self_hits = geo_self_hits(m, NULL, 0);
    return c;
}
