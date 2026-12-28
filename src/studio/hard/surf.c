/* ---------- studio/hard/surf.c: superficie-mae ----------
 * Malha densa com normal por vertice (tirada da forma inteira antes de qualquer corte, para o reflexo atravessar as frestas sem quebra).
 * st: coordenadas de desenho (st[0] = caminho na horizontal desde o meio da frente, st[1] = idem desde o meio de tras). h e q: normal e ponto da
 * superficie-mae de onde o vertice veio; e deles que saem a folha de UV e a pintura, mesmo nas bordas dobradas. */
typedef struct { int nv, nt, cv, ct; GV3 *p, *n, *h, *q; float (*st)[2], (*uv)[2]; int (*t)[3]; int *mat; uint8_t *tag; } HsSurf;
HS_API HsSurf hs_new(void) { HsSurf s; memset(&s, 0, sizeof s); return s; }
HS_API void hs_free(HsSurf *s) { free(s->p); free(s->n); free(s->h); free(s->q); free(s->st); free(s->uv); free(s->t); free(s->mat); free(s->tag); memset(s, 0, sizeof *s); }
#define HS_GROW(a, c) (a) = geo_realloc((a), sizeof *(a) * (size_t)(c))
static int hs_v(HsSurf *s, GV3 p, GV3 n, double s0, double s1) {
    if (s->nv == s->cv) { s->cv = s->cv ? 2 * s->cv : 256; HS_GROW(s->p, s->cv); HS_GROW(s->n, s->cv); HS_GROW(s->h, s->cv); HS_GROW(s->q, s->cv); HS_GROW(s->st, s->cv); HS_GROW(s->uv, s->cv); }
    const int i = s->nv++; s->p[i] = s->q[i] = p; s->n[i] = s->h[i] = n; s->st[i][0] = (float)s0; s->st[i][1] = (float)s1; s->uv[i][0] = s->uv[i][1] = 0; return i;
}
static int hs_t(HsSurf *s, int a, int b, int c, int mat, int tag) { if (a == b || b == c || a == c) return -1; if (s->nt == s->ct) { s->ct = s->ct ? 2 * s->ct : 256; HS_GROW(s->t, s->ct); HS_GROW(s->mat, s->ct); HS_GROW(s->tag, s->ct); } const int i = s->nt++; s->t[i][0] = a; s->t[i][1] = b; s->t[i][2] = c; s->mat[i] = mat; s->tag[i] = (uint8_t)tag; return i; }
static void hs_quad(HsSurf *s, int a, int b, int c, int d, int mat, int tag) {      /* corta pela diagonal menor */
    if (gv_dist(s->p[a], s->p[c]) <= gv_dist(s->p[b], s->p[d])) { hs_t(s, a, b, c, mat, tag); hs_t(s, a, c, d, mat, tag); } else { hs_t(s, a, b, d, mat, tag); hs_t(s, b, c, d, mat, tag); }
}
HS_API void hs_add(HsSurf *d, const HsSurf *s) { const int b = d->nv; for (int i = 0; i < s->nv; i++) { hs_v(d, s->p[i], s->n[i], s->st[i][0], s->st[i][1]); d->h[b + i] = s->h[i]; d->q[b + i] = s->q[i]; memcpy(d->uv[b + i], s->uv[i], sizeof *s->uv); } for (int i = 0; i < s->nt; i++) hs_t(d, s->t[i][0] + b, s->t[i][1] + b, s->t[i][2] + b, s->mat[i], s->tag[i]); }
HS_API HsSurf hs_copy(const HsSurf *s) { HsSurf d = hs_new(); hs_add(&d, s); return d; }
static GV3 hs_flipx(GV3 a) { return gv(-a.x, a.y, a.z); }
HS_API HsSurf hs_mirror(const HsSurf *s) { HsSurf d = hs_copy(s); for (int i = 0; i < d.nv; i++) { d.p[i] = hs_flipx(d.p[i]); d.n[i] = hs_flipx(d.n[i]); d.h[i] = hs_flipx(d.h[i]); d.q[i] = hs_flipx(d.q[i]); } for (int i = 0; i < d.nt; i++) { const int a = d.t[i][1]; d.t[i][1] = d.t[i][2]; d.t[i][2] = a; } return d; }
static void hs_compact(HsSurf *s) {
    int *m = GEO_NEW(int, s->nv + 1), n = 0; for (int i = 0; i < s->nt; i++) for (int k = 0; k < 3; k++) m[s->t[i][k]] = 1;
    for (int i = 0; i < s->nv; i++) if (m[i]) { s->p[n] = s->p[i]; s->n[n] = s->n[i]; s->h[n] = s->h[i]; s->q[n] = s->q[i]; memcpy(s->st[n], s->st[i], sizeof *s->st); memcpy(s->uv[n], s->uv[i], sizeof *s->uv); m[i] = n++; } for (int i = 0; i < s->nt; i++) for (int k = 0; k < 3; k++) s->t[i][k] = m[s->t[i][k]]; s->nv = n; free(m);
}
static uint64_t hs_cellkey(GV3 p, double e) { const int64_t x = llround(p.x / e), y = llround(p.y / e), z = llround(p.z / e); return (uint64_t)(x & 0x1fffff) << 42 | (uint64_t)(y & 0x1fffff) << 21 | (uint64_t)(z & 0x1fffff); }
HS_API void hs_weld(HsSurf *s) {      /* funde o que cai no mesmo decimo de milimetro */
    GeoMap g; gm_init(&g, (size_t)s->nv + 1); int *m = GEO_NEW(int, s->nv + 1), nw; for (int i = 0; i < s->nv; i++) { int *v = gm_put(&g, hs_cellkey(s->p[i], 1e-4), &nw); if (nw) *v = i; m[i] = *v; } gm_free(&g);
    int k = 0; for (int i = 0; i < s->nt; i++) { const int a = m[s->t[i][0]], b = m[s->t[i][1]], c = m[s->t[i][2]]; if (a == b || b == c || a == c) continue; s->t[k][0] = a; s->t[k][1] = b; s->t[k][2] = c; s->mat[k] = s->mat[i]; s->tag[k++] = s->tag[i]; } s->nt = k; free(m); hs_compact(s);
}
HS_API void hs_normals(HsSurf *s) {      /* peso pela area e pelo angulo: face plana grande ao lado de um vinco estreito continua plana */
    for (int i = 0; i < s->nv; i++) s->n[i] = gv(0, 0, 0);
    for (int i = 0; i < s->nt; i++) { const int *t = s->t[i]; const GV3 c = gv_cross(gv_sub(s->p[t[1]], s->p[t[0]]), gv_sub(s->p[t[2]], s->p[t[0]])); for (int k = 0; k < 3; k++) s->n[t[k]] = gv_mad(s->n[t[k]], c, geo_angle(gv_sub(s->p[t[(k + 1) % 3]], s->p[t[k]]), gv_sub(s->p[t[(k + 2) % 3]], s->p[t[k]]))); }
    for (int i = 0; i < s->nv; i++) { if (fabs(s->p[i].x) < 1e-6) s->n[i].x = 0; s->n[i] = gv_norm(s->n[i]); if (gv_len(s->n[i]) < .5) s->n[i] = gv(0, 1, 0); s->h[i] = s->n[i]; }
}

/* ---- corte: curva desenhada numa vista (de lado, de cima, de frente, ou ao longo do caminho em volta) ---- */
enum { HS_SIDE, HS_TOP, HS_FRONT, HS_FROMF, HS_FROMR };      /* (z, y); (|x|, z); (|x|, y); (st0, y); (st1, y) */
typedef struct { int view, keep; const HsPoly *g; double gap; } HsCut;      /* keep 1: fica o de dentro; -1: o de fora; gap: metade da fresta (negativo: passa da linha) */
static double hs_cut_raw(const HsCut *c, GV3 p, const double st[2]) {
    double x, y; switch (c->view) { case HS_SIDE: x = p.z; y = p.y; break; case HS_TOP: x = fabs(p.x); y = p.z; break; case HS_FRONT: x = fabs(p.x); y = p.y; break; case HS_FROMF: x = st[0]; y = p.y; break; default: x = st[1]; y = p.y; } return c->keep * hs_poly_sd(c->g, x, y);
}
static double hs_cut_move(const HsCut *c, GV3 p, GV3 n, const double st[2], GV3 d) { const GV3 S = gv_mul(gv_norm(gv_cross(gv(0, 1, 0), n)), p.x < 0 ? -1 : 1); const double k = gv_dot(S, d), s2[2] = {st[0] + k, st[1] - k}; return hs_cut_raw(c, gv_add(p, d), s2); }
/* gradiente no plano da superficie: direcao em que se sai do painel; devolve o tamanho (1 = a vista olha de frente) */
static double hs_cut_grad(const HsCut *c, GV3 p, GV3 n, const double st[2], GV3 *g) { const GV3 a = gv_perp(n), b = gv_cross(n, a); const double e = 2e-4, x = (hs_cut_move(c, p, n, st, gv_mul(a, e)) - hs_cut_move(c, p, n, st, gv_mul(a, -e))) / (2 * e), y = (hs_cut_move(c, p, n, st, gv_mul(b, e)) - hs_cut_move(c, p, n, st, gv_mul(b, -e))) / (2 * e), l = hypot(x, y); *g = l > 1e-9 ? gv_mad(gv_mul(a, x / l), b, y / l) : a; return l; }
static double hs_cut_at(const HsCut *c, GV3 p, GV3 n, const double st[2], double off) { const double r = hs_cut_raw(c, p, st); if (fabs(r) > .06) return r + off; GV3 g; const double l = hs_cut_grad(c, p, n, st, &g); return r / geo_clamp(l, .5, 1) + off; }

typedef struct { const HsSurf *s; const HsCut *c; double off; } HsEv;
static void hs_lerpv(const HsSurf *s, int a, int b, double t, GV3 *p, GV3 *n, double st[2]) { *p = gv_lerp(s->p[a], s->p[b], t); *n = gv_norm(gv_lerp(s->n[a], s->n[b], t)); for (int k = 0; k < 2; k++) st[k] = hs_mix(s->st[a][k], s->st[b][k], t); }
static double hs_ev(const HsSurf *s, const HsCut *c, double off, int a, int b, double t) { GV3 p, n; double st[2]; hs_lerpv(s, a, b, t, &p, &n, st); return hs_cut_at(c, p, n, st, off); }
static uint64_t hs_ekey(int a, int b) { return a < b ? (uint64_t)a << 32 | (uint32_t)b : (uint64_t)b << 32 | (uint32_t)a; }
static int hs_vmid(HsSurf *s, int a, int b, double t) { GV3 p, n; double st[2]; hs_lerpv(s, a, b, t, &p, &n, st); const GV3 h = gv_norm(gv_lerp(s->h[a], s->h[b], t)), q = gv_lerp(s->q[a], s->q[b], t); const int v = hs_v(s, p, n, st[0], st[1]); s->h[v] = h; s->q[v] = q; return v; }
/* divide arestas onde o corte faz curva dentro do triangulo: cantos e arcos ficam lisos sem adensar o resto */
static void hs_refine(HsSurf *s, const HsCut *c, double off, double tol, double minlen) {
    double *v = NULL; int nv = 0;
    for (int pass = 0; pass < 9; pass++) {
        v = geo_realloc(v, sizeof *v * (size_t)(s->nv + 1)); for (int i = nv; i < s->nv; i++) { const double st[2] = {s->st[i][0], s->st[i][1]}; v[i] = hs_cut_at(c, s->p[i], s->n[i], st, off); } nv = s->nv;
        GeoMap g; gm_init(&g, 1024); int n = 0, nw; const int nt = s->nt;
        for (int i = 0; i < nt; i++) {
            const int *t = s->t[i]; double L = 0; for (int k = 0; k < 3; k++) L = fmax(L, gv_dist(s->p[t[k]], s->p[t[(k + 1) % 3]])); if (L < minlen || fmin(fabs(v[t[0]]), fmin(fabs(v[t[1]]), fabs(v[t[2]]))) > L) continue;
            for (int k = 0; k < 3; k++) { const int a = t[k], b = t[(k + 1) % 3]; const double l = gv_dist(s->p[a], s->p[b]); if (l < minlen || l < .4 * L) continue; const double m = hs_ev(s, c, off, a, b, .5); if (fabs(m) > .75 * l || fabs(m - (v[a] + v[b]) / 2) < tol) continue; int *e = gm_put(&g, hs_ekey(a, b), &nw); if (nw) { *e = -1; n++; } }
        }
        if (!n) { gm_free(&g); break; }
        for (int i = 0; i < nt; i++) {
            const int t[3] = {s->t[i][0], s->t[i][1], s->t[i][2]}; int m[3], k = 0; for (int e = 0; e < 3; e++) { const uint64_t key = hs_ekey(t[e], t[(e + 1) % 3]); m[e] = -1; size_t w = geo_mix(key) & (g.cap - 1); while (g.k[w] != ~0ull && g.k[w] != key) w = (w + 1) & (g.cap - 1); if (g.k[w] == key) { if (g.v[w] < 0) g.v[w] = hs_vmid(s, t[e], t[(e + 1) % 3], .5); m[e] = g.v[w]; k++; } }
            if (!k) continue; const int M = s->mat[i], T = s->tag[i];
#define HS_SET(a, b, c) do { s->t[i][0] = a; s->t[i][1] = b; s->t[i][2] = c; } while (0)
            if (k == 3) { HS_SET(m[0], m[1], m[2]); hs_t(s, t[0], m[0], m[2], M, T); hs_t(s, m[0], t[1], m[1], M, T); hs_t(s, m[2], m[1], t[2], M, T); }
            else if (k == 1) { int e = m[0] >= 0 ? 0 : m[1] >= 0 ? 1 : 2; const int a = t[e], b = t[(e + 1) % 3], d = t[(e + 2) % 3]; HS_SET(a, m[e], d); hs_t(s, m[e], b, d, M, T); }
            else { int e = m[0] < 0 ? 0 : m[1] < 0 ? 1 : 2; const int a = t[e], b = t[(e + 1) % 3], d = t[(e + 2) % 3], x = m[(e + 1) % 3], y = m[(e + 2) % 3]; HS_SET(x, d, y); if (gv_dist(s->p[a], s->p[x]) < gv_dist(s->p[b], s->p[y])) { hs_t(s, a, b, x, M, T); hs_t(s, a, x, y, M, T); } else { hs_t(s, a, b, y, M, T); hs_t(s, b, x, y, M, T); } }
        }
        gm_free(&g);
    }
    free(v);
}
/* fica com o lado negativo do corte; a borda nova cai exatamente na curva */
HS_API void hs_clip(HsSurf *s, const HsCut *c, double off, double tol) {
    if (!s->nt) return; hs_refine(s, c, off, tol, 4 * tol + .003); const int nv0 = s->nv, nt0 = s->nt; double *v = GEO_NEW(double, nv0 + 1);
    for (int i = 0; i < nv0; i++) { const double st[2] = {s->st[i][0], s->st[i][1]}; v[i] = hs_cut_at(c, s->p[i], s->n[i], st, off); if (fabs(v[i]) < 2e-5) v[i] = 0; }
    GeoMap g; gm_init(&g, 1024); HsSurf o = *s; o.t = NULL; o.mat = NULL; o.tag = NULL; o.nt = o.ct = 0;
    for (int i = 0; i < nt0; i++) {
        const int *t = s->t[i]; int poly[4], n = 0; if (v[t[0]] > 0 && v[t[1]] > 0 && v[t[2]] > 0) continue; if (v[t[0]] <= 0 && v[t[1]] <= 0 && v[t[2]] <= 0) { hs_t(&o, t[0], t[1], t[2], s->mat[i], s->tag[i]); continue; }
        for (int k = 0; k < 3; k++) {
            const int a = t[k], b = t[(k + 1) % 3]; if (v[a] <= 0) poly[n++] = a; if ((v[a] < 0 && v[b] > 0) || (v[a] > 0 && v[b] < 0)) {
                int nw, *e = gm_put(&g, hs_ekey(a, b), &nw), id = nw ? -1 : *e;
                if (nw) { int A = a < b ? a : b, B = a < b ? b : a; double lo = 0, hi = 1, fl = v[A], fh = v[B], x = .5; for (int it = 0; it < 12; it++) { x = lo + (hi - lo) * geo_clamp(fl / (fl - fh), .05, .95); const double f = hs_ev(&o, c, off, A, B, x); if (fabs(f) < 1e-6) break; if ((f < 0) == (fl < 0)) { lo = x; fl = f; } else { hi = x; fh = f; } } id = hs_vmid(&o, A, B, x); *gm_put(&g, hs_ekey(a, b), &nw) = id; }
                poly[n++] = id;
            }
        }
        for (int k = 2; k < n; k++) hs_t(&o, poly[0], poly[k - 1], poly[k], s->mat[i], s->tag[i]);
    }
    gm_free(&g); free(v); free(s->t); free(s->mat); free(s->tag); *s = o; hs_compact(s);
}
HS_API void hs_keep_tag(HsSurf *s, unsigned mask) { int k = 0; for (int i = 0; i < s->nt; i++) if (mask >> s->tag[i] & 1) { memcpy(s->t[k], s->t[i], sizeof *s->t); s->mat[k] = s->mat[i]; s->tag[k++] = s->tag[i]; } s->nt = k; hs_compact(s); }
HS_API void hs_keep_side(HsSurf *s, int sg) { int k = 0; for (int i = 0; i < s->nt; i++) if ((s->p[s->t[i][0]].x + s->p[s->t[i][1]].x + s->p[s->t[i][2]].x) * sg > 0) { memcpy(s->t[k], s->t[i], sizeof *s->t); s->mat[k] = s->mat[i]; s->tag[k++] = s->tag[i]; } s->nt = k; hs_compact(s); }
HS_API GeoMesh *hs_geo(const HsSurf *s) { GeoMesh *m = geo_new(); geo_attr(m, GEO_NR | GEO_UV); for (int i = 0; i < s->nv; i++) geo_vert(m, s->p[i]); for (int i = 0; i < s->nt; i++) { const int t = geo_tri(m, s->t[i][0], s->t[i][1], s->t[i][2], s->mat[i]); for (int k = 0; k < 3; k++) { const GV3 n = s->n[s->t[i][k]]; m->nr[3 * t + k][0] = (float)n.x; m->nr[3 * t + k][1] = (float)n.y; m->nr[3 * t + k][2] = (float)n.z; memcpy(m->uv[3 * t + k], s->uv[s->t[i][k]], 8); } } return m; }
