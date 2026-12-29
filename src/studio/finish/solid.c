/* ---------- studio/finish/solid.c: colisao: um ou varios cascos convexos ----------
 * O casco usa so os pontos extremos em direcoes fixas, entao tem poucas faces. Forma concava e dividida por planos: em cada passo vale o corte que mais
 * tira volume vazio. */
#define SMF_DIRS 60
/* casco de n pontos (n <= SMF_DIRS + 6), por insercao; NULL se for chato */
static GeoMesh *smf_hull_of(const GV3 *p, int n, double eps) {
    int a = 0, b = -1, c = -1, d = -1; double m = eps; for (int i = 1; i < n; i++) { const double x = gv_dist(p[a], p[i]); if (x > m) { m = x; b = i; } } if (b < 0) return NULL;
    m = eps; const GV3 e = gv_norm(gv_sub(p[b], p[a])); for (int i = 0; i < n; i++) { const GV3 q = gv_sub(p[i], p[a]); const double x = gv_len(gv_mad(q, e, -gv_dot(q, e))); if (x > m) { m = x; c = i; } } if (c < 0) return NULL;
    m = eps; const GV3 f = gv_norm(gv_cross(gv_sub(p[b], p[a]), gv_sub(p[c], p[a]))); double sd = 0; for (int i = 0; i < n; i++) { const double x = gv_dot(gv_sub(p[i], p[a]), f); if (fabs(x) > m) { m = fabs(x); d = i; sd = x; } } if (d < 0) return NULL;
    if (sd > 0) { const int x = b; b = c; c = x; }      /* d fica atras de abc */
    const int cap = 8 * n + 64; int (*F)[3] = (int (*)[3])geo_zalloc(12 * (size_t)(8 * n + 64)), nf = 0; const int S[4][3] = {{a, b, c}, {a, d, b}, {b, d, c}, {c, d, a}}; for (int i = 0; i < 4; i++) memcpy(F[nf++], S[i], 12); uint8_t *see = GEO_NEW(uint8_t, 8 * n + 64);
    for (int i = 0; i < n; i++) {
        if (i == a || i == b || i == c || i == d) continue; int top = -1; double hi = eps * .1; for (int k = 0; k < nf; k++) { const GV3 q = gv_norm(gv_cross(gv_sub(p[F[k][1]], p[F[k][0]]), gv_sub(p[F[k][2]], p[F[k][0]]))); const double x = gv_dot(gv_sub(p[i], p[F[k][0]]), q); see[k] = x > eps * .1; if (x > hi) { hi = x; top = k; } } if (top < 0) continue;
        see[top] = 2; for (int grew = 1; grew;) { grew = 0; for (int k = 0; k < nf; k++) if (see[k] == 1) for (int j = 0; j < nf && see[k] == 1; j++) if (see[j] == 2) for (int e2 = 0; e2 < 9; e2++) if (F[j][e2 / 3] == F[k][(e2 % 3 + 1) % 3] && F[j][(e2 / 3 + 1) % 3] == F[k][e2 % 3]) { see[k] = 2; grew = 1; break; } }      /* so a mancha ligada a face mais exposta: o arredondamento nao abre furos */
        int (*E)[2] = (int (*)[2])geo_zalloc(8 * (size_t)(3 * nf)), ne = 0, gone = 0; for (int k = 0; k < nf; k++) if (see[k] == 2) { gone++; for (int e2 = 0; e2 < 3; e2++) { const int u = F[k][e2], v = F[k][(e2 + 1) % 3]; int in = 0; for (int j = 0; j < nf && !in; j++) if (see[j] == 2 && j != k) for (int g = 0; g < 3; g++) in |= F[j][g] == v && F[j][(g + 1) % 3] == u; if (!in) { E[ne][0] = u; E[ne++][1] = v; } } }
        if (nf - gone + ne > cap) { free(E); continue; } int k = 0; for (int j = 0; j < nf; j++) if (see[j] != 2) { if (k != j) memcpy(F[k], F[j], 12); k++; } nf = k; for (int j = 0; j < ne; j++) { F[nf][0] = E[j][0]; F[nf][1] = E[j][1]; F[nf++][2] = i; } free(E);
    }
    GeoMesh *h = geo_new(); for (int i = 0; i < n; i++) geo_vert(h, p[i]); for (int i = 0; i < nf; i++) geo_tri(h, F[i][0], F[i][1], F[i][2], 0); geo_compact(h); free(F); free(see); return h;
}
static GeoMesh *smf_hull(const GV3 *p, int n, double D) {
    if (n < 1) return NULL; GV3 q[SMF_DIRS + 6]; int nq = 0; GV3 lo = p[0], hi = p[0]; for (int i = 1; i < n; i++) { lo = gv(fmin(lo.x, p[i].x), fmin(lo.y, p[i].y), fmin(lo.z, p[i].z)); hi = gv(fmax(hi.x, p[i].x), fmax(hi.y, p[i].y), fmax(hi.z, p[i].z)); }
    for (int d = 0; d < SMF_DIRS + 6; d++) {
        GV3 w; if (d < 6) w = gv(d / 2 == 0 ? 1 - 2 * (d & 1) : 0, d / 2 == 1 ? 1 - 2 * (d & 1) : 0, d / 2 == 2 ? 1 - 2 * (d & 1) : 0); else { const double y = 1 - 2 * (d - 5.5) / SMF_DIRS, r = sqrt(1 - y * y), a = d * 2.399963229728653; w = gv(r * cos(a), y, r * sin(a)); }
        int b = 0; double m = -1e300; for (int i = 0; i < n; i++) { const double x = gv_dot(p[i], w); if (x > m) { m = x; b = i; } } int dup = 0; for (int i = 0; i < nq; i++) dup |= gv_dist(q[i], p[b]) < 1e-3 * D; if (!dup) q[nq++] = p[b];
    }
    GeoMesh *h = smf_hull_of(q, nq, 2e-3 * D); if (h && geo_volume(h) > 0) return h; if (h) geo_free(h);
    const double t = 4e-3 * D; GV3 s = gv_sub(hi, lo); const GV3 c = gv_lerp(lo, hi, .5); s = gv(fmax(s.x, t), fmax(s.y, t), fmax(s.z, t)); h = geo_box(s.x, s.y, s.z, 1); geo_drop(h, GEO_UV | GEO_NR | GEO_TG); GeoXf x = geo_xf_id(); x.m[3] = c.x; x.m[7] = c.y - s.y / 2; x.m[11] = c.z; geo_transform(h, x); return h;      /* chapa: caixa fina */
}
/* pontos da malha dentro da caixa, com os triangulos cortados nela */
static int smf_clip(const GeoMesh *m, const int *tri, int nt, GV3 lo, GV3 hi, GV3 **out, int *cap) {
    int n = 0; const double L[6] = {lo.x, lo.y, lo.z, -hi.x, -hi.y, -hi.z};
    for (int i = 0; i < nt; i++) {
        GV3 a[12], b[12]; int k = 3; for (int e = 0; e < 3; e++) a[e] = m->p[m->t[tri[i]][e]];
        for (int s = 0; s < 6 && k; s++) { int o = 0; for (int e = 0; e < k; e++) { const GV3 u = a[e], v = a[(e + 1) % k]; const double x = (s < 3 ? gv_get(u, s) : -gv_get(u, s - 3)) - L[s], y = (s < 3 ? gv_get(v, s) : -gv_get(v, s - 3)) - L[s]; if (x >= 0) b[o++] = u; if ((x < 0) != (y < 0)) b[o++] = gv_lerp(u, v, x / (x - y)); } memcpy(a, b, sizeof(GV3) * (size_t)o); k = o; }
        if (n + k > *cap) { *cap = (n + k) * 2 + 256; *out = (GV3 *)geo_realloc(*out, sizeof(GV3) * (size_t)*cap); } for (int e = 0; e < k; e++) (*out)[n++] = a[e];
    }
    return n;
}
typedef struct { GV3 lo, hi; GeoMesh *h, *ha, *hb; double v, gain; GV3 alo, ahi, blo, bhi; } SmfLeaf;
typedef struct { const GeoMesh *m; const int *tri; int nt; double D; } SmfCol;
static GeoMesh *smf_leaf_hull(const SmfCol *c, GV3 *lo, GV3 *hi) {      /* a caixa encolhe para o que ha dentro */
    GV3 *p = NULL; int cap = 0; const int n = smf_clip(c->m, c->tri, c->nt, *lo, *hi, &p, &cap); if (n < 3) { free(p); return NULL; } *lo = *hi = p[0]; for (int i = 1; i < n; i++) { *lo = gv(fmin(lo->x, p[i].x), fmin(lo->y, p[i].y), fmin(lo->z, p[i].z)); *hi = gv(fmax(hi->x, p[i].x), fmax(hi->y, p[i].y), fmax(hi->z, p[i].z)); }
    GeoMesh *h = smf_hull(p, n, c->D); free(p); return h;
}
typedef struct { const SmfCol *c; const SmfLeaf *l; GeoMesh *a[33], *b[33]; GV3 bx[33][4]; } SmfTry;
static void smf_try(void *q, int i) {
    SmfTry *t = q; const int ax = i / 11; const double f = (i % 11 + 1) / 12.0, lo = gv_get(t->l->lo, ax), hi = gv_get(t->l->hi, ax), x = lo + f * (hi - lo); GV3 *b = t->bx[i]; b[0] = b[2] = t->l->lo; b[1] = b[3] = t->l->hi; if (hi - lo < .02 * t->c->D) return;
    double *u = &b[1].x, *v = &b[2].x; u[ax] = x; v[ax] = x; t->a[i] = smf_leaf_hull(t->c, &b[0], &b[1]); t->b[i] = smf_leaf_hull(t->c, &b[2], &b[3]);
}
static void smf_split_leaf(const SmfCol *c, SmfLeaf *l) {      /* melhor corte dos 33 */
    SmfTry t; memset(&t, 0, sizeof t); t.c = c; t.l = l; smf_each(33, smf_try, &t); int b = -1; double g = 0; for (int i = 0; i < 33; i++) { if (!t.a[i] && !t.b[i]) continue; const double x = l->v - (t.a[i] ? geo_volume(t.a[i]) : 0) - (t.b[i] ? geo_volume(t.b[i]) : 0); if (t.a[i] && t.b[i] && x > g) { g = x; b = i; } }
    l->gain = g; for (int i = 0; i < 33; i++) if (i == b) { l->ha = t.a[i]; l->hb = t.b[i]; l->alo = t.bx[i][0]; l->ahi = t.bx[i][1]; l->blo = t.bx[i][2]; l->bhi = t.bx[i][3]; } else { if (t.a[i]) geo_free(t.a[i]); if (t.b[i]) geo_free(t.b[i]); }
}
/* cascos dos triangulos marcados; devolve quantos (<= max) em out */
static int smf_solids(const GeoMesh *m, const int *tri, int nt, int max, GeoMesh **out) {
    if (nt < 1 || max < 1) return 0; GV3 lo = m->p[m->t[tri[0]][0]], hi = lo; for (int i = 0; i < nt; i++) for (int k = 0; k < 3; k++) { const GV3 p = m->p[m->t[tri[i]][k]]; lo = gv(fmin(lo.x, p.x), fmin(lo.y, p.y), fmin(lo.z, p.z)); hi = gv(fmax(hi.x, p.x), fmax(hi.y, p.y), fmax(hi.z, p.z)); }
    const SmfCol c = {m, tri, nt, gv_dist(lo, hi)}; SmfLeaf *l = GEO_NEW(SmfLeaf, max + 1); int n = 1; l[0].lo = lo; l[0].hi = hi; l[0].h = smf_leaf_hull(&c, &l[0].lo, &l[0].hi); if (!l[0].h) { free(l); return 0; } const double V = l[0].v = geo_volume(l[0].h); if (max > 1) smf_split_leaf(&c, &l[0]);
    while (n < max) {
        int b = 0; for (int i = 1; i < n; i++) if (l[i].gain > l[b].gain) b = i; if (l[b].gain < .025 * V) break; SmfLeaf x = l[b], a = {0}, d = {0}; geo_free(x.h); a.h = x.ha; a.lo = x.alo; a.hi = x.ahi; a.v = geo_volume(a.h); d.h = x.hb; d.lo = x.blo; d.hi = x.bhi; d.v = geo_volume(d.h); l[b] = a; l[n++] = d; if (n < max) { smf_split_leaf(&c, &l[b]); smf_split_leaf(&c, &l[n - 1]); }
    }
    for (int i = 0; i < n; i++) { out[i] = l[i].h; if (l[i].ha) geo_free(l[i].ha); if (l[i].hb) geo_free(l[i].hb); } free(l); return n;
}
static GeoMesh *smf_wheel_solid(double r, double w) {      /* prisma deitado em X, centrado */
    GeoMesh *h = geo_new(); enum { N = 16 }; for (int e = 0; e < 2; e++) for (int i = 0; i < N; i++) { const double a = 2 * GEO_PI * i / N; geo_vert(h, gv(e ? w / 2 : -w / 2, r * sin(a), r * cos(a))); }
    for (int i = 0; i < N; i++) { const int j = (i + 1) % N; geo_tri(h, i, j, N + j, 0); geo_tri(h, i, N + j, N + i, 0); if (i > 1) { geo_tri(h, 0, i, i - 1, 0); geo_tri(h, N, N + i - 1, N + i, 0); } } if (geo_volume(h) < 0) geo_flip(h); return h;
}
