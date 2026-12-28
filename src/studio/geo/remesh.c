/* ---------- studio/geo/remesh.c: triangulos quase iguais, superficie de um campo, solido por voxels ---------- */
static void rm_corners(GSx *s, double deg) {          /* linha que dobra demais: o canto fica preso */
    const GeoMesh *m = s->m; double c = cos(deg * GEO_PI / 180);
    for (int v = 0; v < m->nv; v++) if (s->kind[v] == 1) {
        int st = ++s->stamp, n = 0, f, e[4]; GV3 d[2] = {{0, 0, 0}, {0, 0, 0}};
        for (int h = s->head[v]; h >= 0; h = s->next[h]) for (int k = 1; k < 3; k++) { int w = m->t[h / 3][(h % 3 + k) % 3]; if (s->mark[w] == st) continue; s->mark[w] = st; gsx_edge(s, v, w, &f, e); if (f && n < 2) d[n++] = gv_norm(gv_sub(m->p[w], m->p[v])); }
        if (n == 2 && gv_dot(d[0], d[1]) > -c) s->kind[v] = 2;
    }
}
static void rm_offer(GSx *s, int v, double lo) {
    int st = ++s->stamp; for (int h = s->head[v]; h >= 0; h = s->next[h]) for (int k = 1; k < 3; k++) { int w = s->m->t[h / 3][(h % 3 + k) % 3]; if (s->mark[w] == st) continue; s->mark[w] = st; double d = gv_dist(s->m->p[v], s->m->p[w]); if (d < lo) { SxItem x = {d, v < w ? v : w, v < w ? w : v, 0, 0}; x.eu = s->ver[x.u]; x.ev = s->ver[x.v]; gsx_push(s, x); } }
}
static void rm_flips(GeoMesh *m) {
    int n = 3 * m->nt, *opp = geo_opposites(m), *val = GEO_NEW(int, m->nv), nw; uint8_t *bd = GEO_NEW(uint8_t, m->nv); GeoMap g; gm_init(&g, (size_t)n / 2 + 1);
    for (int h = 0; h < n; h++) { int a = m->t[h / 3][h % 3], b = m->t[h / 3][(h + 1) % 3]; if (opp[h] < h) { val[a]++; val[b]++; *gm_put(&g, geo_ekey(a, b), &nw) = 1; } if (opp[h] < 0) bd[a] = bd[b] = 1; }
    for (int pass = 0; pass < 3; pass++) { int did = 0; for (int h = 0; h < n; h++) {
        int o = opp[h]; if (o < h) continue;
        int t = h / 3, k = h % 3, s = o / 3, j = o % 3, a = m->t[t][k], b = m->t[t][(k + 1) % 3], c = m->t[t][(k + 2) % 3], d = m->t[s][(j + 2) % 3]; if (c == d || m->mat[t] != m->mat[s]) continue;
        int ca = 3 * t + k, cb = 3 * t + (k + 1) % 3, oa = 3 * s + (j + 1) % 3, ob = 3 * s + j; if (!gsx_same(m, ca, oa) || !gsx_same(m, cb, ob)) continue;
#define DV(v, x) abs(val[v] + (x) - (bd[v] ? 4 : 6))
        int now = DV(a, 0) + DV(b, 0) + DV(c, 0) + DV(d, 0), then = DV(a, -1) + DV(b, -1) + DV(c, 1) + DV(d, 1);
#undef DV
        if (then >= now || val[a] <= 3 || val[b] <= 3 || gm_get(&g, geo_ekey(c, d)) == 1) continue;
        GV3 A = m->p[a], B = m->p[b], C = m->p[c], D = m->p[d], n0 = gv_norm(gv_cross(gv_sub(B, A), gv_sub(C, A))), n1 = gv_norm(gv_cross(gv_sub(A, B), gv_sub(D, B))), x0 = gv_cross(gv_sub(A, C), gv_sub(D, C)), x1 = gv_cross(gv_sub(B, D), gv_sub(C, D)), av = gv_norm(gv_add(n0, n1));
        double l = gv_dist(C, D); if (gv_dot(x0, av) < .8 * gv_len(x0) || gv_dot(x1, av) < .8 * gv_len(x1) || gv_len(x0) < .1 * l * l * .5 || gv_len(x1) < .1 * l * l * .5) continue;
        int bc = opp[cb], cc = opp[3 * t + (k + 2) % 3], ad = opp[oa], db = opp[3 * s + (j + 2) % 3]; float N[4][3]; int src[4] = {ca, cb, 3 * t + (k + 2) % 3, 3 * s + (j + 2) % 3}; for (int i = 0; i < 4; i++) memcpy(N[i], m->nr[src[i]], 12);
        int T[2][3] = {{c, a, d}, {d, b, c}}, I[2][3] = {{2, 0, 3}, {3, 1, 2}}, id[2] = {t, s}; for (int i = 0; i < 2; i++) for (int q = 0; q < 3; q++) { m->t[id[i]][q] = T[i][q]; memcpy(m->nr[3 * id[i] + q], N[I[i][q]], 12); }
#define LK(x, y) { opp[x] = y; if ((y) >= 0) opp[y] = x; }
        LK(3 * t, cc) LK(3 * t + 1, ad) LK(3 * t + 2, 3 * s + 2) LK(3 * s, db) LK(3 * s + 1, bc)
#undef LK
        val[a]--; val[b]--; val[c]++; val[d]++; *gm_put(&g, geo_ekey(a, b), &nw) = 0; *gm_put(&g, geo_ekey(c, d), &nw) = 1; did++;
    } if (!did) break; }
    free(opp); free(val); free(bd); gm_free(&g);
}
GEO_API GeoMesh *geo_remesh(const GeoMesh *in, double L, int iters, double deg) {
    if (!(L > 0)) { geo_fail("the edge length must be greater than 0"); return NULL; }
    if (geo_area(in) / (L * L) > GEO_MAXT / 4) { geo_fail("an edge of %.3g m would pass the triangle limit", L); return NULL; }
    if (iters <= 0) iters = 5;
    if (deg <= 0) deg = 40;
    GeoMesh *m = geo_copy(in); geo_drop(m, GEO_UV | GEO_NR | GEO_TG); GeoBvh *ref = geo_bvh(in); if (!ref) { geo_free(m); return NULL; }
    geo_normals(m, deg); GeoBvh *line = NULL;
    {   /* linhas vivas da original, como triangulos sem area */
        GSx *s = gsx_new(m); GeoMesh q; memset(&q, 0, sizeof q); q.p = m->p; q.nv = m->nv; q.t = (int (*)[3])geo_zalloc(36 * (size_t)m->nt);
        for (int h = 0; h < 3 * m->nt; h++) { int a = m->t[h / 3][h % 3], b = m->t[h / 3][(h + 1) % 3], f, c[4]; if (!s->kind[a] || !s->kind[b]) continue; int k = gsx_edge(s, a, b, &f, c); if (f && (a < b || k == 1)) { q.t[q.nt][0] = a; q.t[q.nt][1] = q.t[q.nt][2] = b; q.nt++; } }
        if (q.nt) line = geo_bvh(&q);
        free(q.t); gsx_free(s);
    }
    for (int it = 0; it < iters; it++) {
        int *opp = geo_opposites(m);
        for (int p = 0; p < 24; p++) { int did = 0; double lim = fmax(L * 4 / 3, geo_diag(m) / (1 << (p > 20 ? 20 : p))); if (lim < L * 1.4) lim = L * 4 / 3;      /* as mais longas primeiro */
            for (int h = 0; h < 3 * m->nt && m->nt < GEO_MAXT; h++) { int a = m->t[h / 3][h % 3], b = m->t[h / 3][(h + 1) % 3]; if (opp[h] > h || opp[h] == -2 || gv_dist(m->p[a], m->p[b]) <= lim) continue; geo_split_he(m, &opp, h, gv_lerp(m->p[a], m->p[b], .5), .5); did++; }
            if (!did && lim == L * 4 / 3) break; }
        free(opp); geo_normals(m, deg); GSx *s = gsx_new(m); rm_corners(s, deg);
        for (int v = 0; v < m->nv; v++) rm_offer(s, v, L * .8);
        while (s->hn) { SxItem x = gsx_pop(s); double d; if (x.eu != s->ver[x.u] || x.ev != s->ver[x.v]) continue;
            int u = x.u, v = x.v; if (s->kind[u] > s->kind[v]) { u = x.v; v = x.u; }
            if (!gsx_ok(s, u, v, .7, -1, L * 4 / 3, &d)) { if (s->kind[u] != s->kind[v]) continue; int w = u; u = v; v = w; if (!gsx_ok(s, u, v, .7, -1, L * 4 / 3, &d)) continue; }
            gsx_do(s, u, v, 0); rm_offer(s, v, L * .8); }
        gsx_free(s); rm_flips(m); geo_normals(m, deg); s = gsx_new(m); rm_corners(s, deg);
        for (int rep = 0; rep < 2; rep++) for (int v = 0; v < m->nv; v++) if (s->kind[v] < 2 && s->head[v] >= 0) {
            GV3 c = gv(0, 0, 0), nn = gv(0, 0, 0), p = m->p[v]; double w = 0; int st = ++s->stamp;
            for (int h = s->head[v]; h >= 0; h = s->next[h]) { nn = gv_add(nn, geo_tn(m, h / 3)); for (int k = 1; k < 3; k++) { int x = m->t[h / 3][(h % 3 + k) % 3], f = 1, e[4]; if (s->mark[x] == st) continue; s->mark[x] = st; if (s->kind[v] == 1) gsx_edge(s, v, x, &f, e); if (f) { c = gv_add(c, m->p[x]); w++; } } }
            if (w < 2) continue;
            c = gv_mul(c, 1 / w); GeoHit hit; if (s->kind[v] == 0) { nn = gv_norm(nn); GV3 d = gv_sub(c, p); c = gv_mad(gv_add(p, d), nn, -gv_dot(d, nn)); geo_nearest(ref, c, 0, &hit); } else { if (!line) continue; geo_nearest(line, c, 0, &hit); }
            int ok = 1; for (int h = s->head[v]; h >= 0 && ok; h = s->next[h]) { GV3 a = m->p[m->t[h / 3][(h % 3 + 1) % 3]], b = m->p[m->t[h / 3][(h % 3 + 2) % 3]], o = gv_norm(geo_tn(m, h / 3)), q = gv_cross(gv_sub(a, hit.p), gv_sub(b, hit.p)); if (gv_dot(q, o) < .5 * gv_len(q) || gv_len(q) < 1e-3 * L * L) ok = 0; }
            if (ok) m->p[v] = hit.p;
        }
        gsx_free(s);
    }
    geo_bvh_free(ref); geo_bvh_free(line); geo_drop(m, GEO_NR); return m;
}
/* ---- superficie de nivel zero: cada cubo em 6 tetraedros iguais, sem caso ambiguo; por isso sempre fecha ---- */
GEO_API GeoMesh *geo_from_field(GeoField f, void *user, GV3 lo, GV3 hi, double cell) {
    if (!(cell > 0) || !(hi.x > lo.x) || !(hi.y > lo.y) || !(hi.z > lo.z)) { geo_fail("the box and the cell must be greater than 0"); return NULL; }
    double dx = ceil((hi.x - lo.x) / cell) + 3, dy = ceil((hi.y - lo.y) / cell) + 3, dz = ceil((hi.z - lo.z) / cell) + 3; if (dx * dy * dz > 6e8 || dx > 100000 || dy > 100000 || dz > 100000) { geo_fail("the grid would have %.3g points: use a larger cell", dx * dy * dz); return NULL; }
    int nx = (int)dx, ny = (int)dy, nz = (int)dz; size_t sl = (size_t)nx * (size_t)ny; double *v0 = GEO_NEW(double, sl), *v1 = GEO_NEW(double, sl); GeoMesh *m = geo_new(); GeoMap g; gm_init(&g, 1024); GV3 o = gv(lo.x - cell, lo.y - cell, lo.z - cell);
    static const uint8_t K[6][4] = {{0, 1, 3, 7}, {0, 3, 2, 7}, {0, 2, 6, 7}, {0, 6, 4, 7}, {0, 4, 5, 7}, {0, 5, 1, 7}};
    for (int z = 0; z < nz; z++) {
        double *x = v0; v0 = v1; v1 = x;
        for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { double q = cell; if (z && z < nz - 1 && j && j < ny - 1 && i && i < nx - 1) { q = f(gv(o.x + i * cell, o.y + j * cell, o.z + z * cell), user); if (!geo_finite(q)) q = cell; } v1[(size_t)j * nx + i] = q == 0 ? 1e-300 : q; }
        if (!z) continue;
        for (int j = 0; j + 1 < ny; j++) for (int i = 0; i + 1 < nx; i++) {
            double c[8]; int in = 0; for (int k = 0; k < 8; k++) { c[k] = (k & 4 ? v1 : v0)[(size_t)(j + (k >> 1 & 1)) * nx + i + (k & 1)]; in += c[k] < 0; } if (!in || in == 8) continue;
            for (int t = 0; t < 6; t++) {
                int a[4], b[4], na = 0, nb = 0; for (int k = 0; k < 4; k++) if (c[K[t][k]] < 0) a[na++] = K[t][k]; else b[nb++] = K[t][k]; if (!na || !nb) continue;
                int e[4][2], ne = 0; if (na == 1) for (int k = 0; k < 3; k++) { e[ne][0] = a[0]; e[ne++][1] = b[k]; } else if (nb == 1) for (int k = 0; k < 3; k++) { e[ne][0] = a[k]; e[ne++][1] = b[0]; } else { const int q[4][2] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}}; for (int k = 0; k < 4; k++) { e[ne][0] = a[q[k][0]]; e[ne++][1] = b[q[k][1]]; } }
                int vi[4]; for (int k = 0; k < ne; k++) {
                    int p = e[k][0], q = e[k][1], l = p < q ? p : q, h = p < q ? q : p, nw; uint64_t id = (((uint64_t)(z - 1 + (l >> 2)) * ny + (uint64_t)(j + (l >> 1 & 1))) * nx + (uint64_t)(i + (l & 1))) * 8 + (uint64_t)(h ^ l); int *s = gm_put(&g, id, &nw);
                    if (nw) { GV3 P = gv(o.x + (i + (l & 1)) * cell, o.y + (j + (l >> 1 & 1)) * cell, o.z + (z - 1 + (l >> 2)) * cell), Q = gv(o.x + (i + (h & 1)) * cell, o.y + (j + (h >> 1 & 1)) * cell, o.z + (z - 1 + (h >> 2)) * cell); double fa = c[l], fb = c[h], ta = 0, tb = 1, r = .5;
                        for (int n = 0; n < 3; n++) { r = ta + (tb - ta) * geo_clamp(fa / (fa - fb), .02, .98); if (n == 2) break; double fr = f(gv_lerp(P, Q, r), user); if (!geo_finite(fr) || fabs(fr) < 1e-9 * cell) break; if ((fr < 0) == (fa < 0)) { ta = r; fa = fr; } else { tb = r; fb = fr; } }
                        *s = geo_vert(m, gv_lerp(P, Q, geo_clamp(r, .02, .98))); }
                    vi[k] = *s;
                }
                GV3 dir;      /* de dentro para fora, pelo tetraedro */
                {   GV3 ca = gv(0, 0, 0), cb = gv(0, 0, 0); for (int k = 0; k < na; k++) ca = gv_add(ca, gv(a[k] & 1, a[k] >> 1 & 1, a[k] >> 2)); for (int k = 0; k < nb; k++) cb = gv_add(cb, gv(b[k] & 1, b[k] >> 1 & 1, b[k] >> 2)); dir = gv_sub(gv_mul(cb, 1.0 / nb), gv_mul(ca, 1.0 / na)); }
                /* o sentido sai dos pontos medios das arestas do tetraedro: nao depende de onde a superficie corta */
                GV3 M[3]; for (int k = 0; k < 3; k++) M[k] = gv((e[k][0] & 1) + (e[k][1] & 1), (e[k][0] >> 1 & 1) + (e[k][1] >> 1 & 1), (e[k][0] >> 2) + (e[k][1] >> 2));
                int r = gv_dot(gv_cross(gv_sub(M[1], M[0]), gv_sub(M[2], M[0])), dir) < 0; if (m->nt > GEO_MAXT) break;
                geo_tri(m, vi[0], vi[r ? 2 : 1], vi[r ? 1 : 2], 0); if (ne == 4) geo_tri(m, vi[0], vi[r ? 3 : 2], vi[r ? 2 : 3], 0);
            }
        }
    }
    free(v0); free(v1); gm_free(&g); return m;
}
typedef struct { GeoBvh *b; double cell, off, d; GV3 last; int sign; } RmVox;
static double rm_vox(GV3 p, void *u) {
    RmVox *s = (RmVox *)u; double far = 2.5 * s->cell + fabs(s->off), d = geo_nearest(s->b, p, far, NULL); int isfar = d < 0; if (isfar) d = far;
    if (!(isfar && s->d >= far && gv_dist(p, s->last) <= s->cell * 1.001)) s->sign = geo_winding(s->b, p) > .5 ? -1 : 1;      /* longe da superficie o lado nao muda de um ponto ao vizinho */
    s->last = p; s->d = d; return s->sign * d - s->off;
}
GEO_API GeoMesh *geo_voxel(const GeoMesh *m, double cell, double off) {
    RmVox s; memset(&s, 0, sizeof s); if (!(cell > 0)) { geo_fail("the cell must be greater than 0"); return NULL; }
    s.b = geo_bvh(m); if (!s.b) return NULL;
    s.cell = cell; s.off = off; GV3 a, b; geo_bounds(m, &a, &b); double e = cell + fmax(0, off); GeoMesh *r = geo_from_field(rm_vox, &s, gv(a.x - e, a.y - e, a.z - e), gv(b.x + e, b.y + e, b.z + e), cell); geo_bvh_free(s.b);
    if (r && !r->nt) { geo_free(r); geo_fail("nothing left at a cell of %.3g m: use a smaller cell", cell); return NULL; }
    return r;
}
