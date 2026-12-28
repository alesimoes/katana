/* ---------- studio/geo/poly.c: poligonos com furos, extrusao, torno, varredura ---------- */
typedef struct { int64_t (*q)[2]; } GeoP2;
static int gp2_orient(void *c, int a, int b, int d) { int64_t (*q)[2] = ((GeoP2 *)c)->q; int64_t r = (q[b][0] - q[a][0]) * (q[d][1] - q[a][1]) - (q[b][1] - q[a][1]) * (q[d][0] - q[a][0]); return (r > 0) - (r < 0); }
GEO_API int geo_triangulate(const GeoLoop *L, int nl, int (**out)[3], int *nout) {
    int n = 0; *out = NULL; *nout = 0; for (int i = 0; i < nl; i++) { if (L[i].n < 3) return geo_fail("contour %d has fewer than 3 points", i); n += L[i].n; }
    double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300}; GV2 *xy = GEO_NEW(GV2, n + 3); int c = 0;
    for (int i = 0; i < nl; i++) for (int k = 0; k < L[i].n; k++) {
        GV2 p = L[i].p[k]; if (!geo_finite(p.x) || !geo_finite(p.y)) { free(xy); return geo_fail("contour %d has a coordinate that is not a number", i); }
        xy[c++] = p; lo[0] = fmin(lo[0], p.x); hi[0] = fmax(hi[0], p.x); lo[1] = fmin(lo[1], p.y); hi[1] = fmax(hi[1], p.y);
    }
    double ext = fmax(hi[0] - lo[0], hi[1] - lo[1]); if (ext <= 0) { free(xy); return geo_fail("the contour has no area"); }
    GeoP2 g; g.q = (int64_t (*)[2])geo_zalloc(16 * (size_t)(n + 3)); int *id = GEO_NEW(int, n); GeoMap m; gm_init(&m, (size_t)n); const double S = 16777216.0 / ext;
    for (int i = 0; i < n; i++) {
        g.q[i][0] = llround((xy[i].x - lo[0]) * S); g.q[i][1] = llround((xy[i].y - lo[1]) * S); xy[i].x = (double)g.q[i][0]; xy[i].y = (double)g.q[i][1];
        int nw, *s = gm_put(&m, (uint64_t)g.q[i][0] << 32 | (uint64_t)g.q[i][1], &nw); if (nw) *s = i; id[i] = *s;
    }
    gm_free(&m);
    const int64_t B = 1 << 27, sup[3][2] = {{-B, -B}, {B, -B}, {0, B}}; for (int k = 0; k < 3; k++) { g.q[n + k][0] = sup[k][0]; g.q[n + k][1] = sup[k][1]; xy[n + k].x = (double)sup[k][0]; xy[n + k].y = (double)sup[k][1]; }
    GeoCdt d; memset(&d, 0, sizeof d); d.vt = GEO_NEW(int, n + 3); d.orient = gp2_orient; d.ctx = &g; d.xy = xy; cdt_new(&d, n, n + 1, n + 2);
    for (int i = 0; i < n; i++) if (id[i] == i) cdt_insert(&d, i);
    for (int i = 0, b = 0; i < nl && !d.crossed; b += L[i++].n) for (int k = 0; k < L[i].n && !d.crossed; k++) cdt_constrain(&d, id[b + k], id[b + (k + 1) % L[i].n]);
    int ok = !d.crossed;
    if (ok) {
        cdt_polish(&d);
        int8_t *in = GEO_NEW(int8_t, d.n); memset(in, -1, (size_t)d.n); GeoInts st = {0}; in[d.vt[n]] = 0; gi_push(&st, d.vt[n]);
        while (st.n) { int t = st.v[--st.n]; for (int k = 0; k < 3; k++) { int o = d.nb[t][k]; if (o >= 0 && in[o] < 0) { in[o] = (int8_t)(in[t] ^ (d.con[t][k] & 1)); gi_push(&st, o); } } }
        *out = (int (*)[3])geo_zalloc(12 * (size_t)d.n); for (int t = 0; t < d.n; t++) if (in[t] == 1) memcpy((*out)[(*nout)++], d.v[t], 12);
        free(st.v); free(in);
    }
    cdt_free(&d); free(g.q); free(id); free(xy);
    if (!ok) return geo_fail("the contours cross each other or themselves");
    if (!*nout) { free(*out); *out = NULL; return geo_fail("the contour has no area"); }
    return 1;
}
static double gl_area(const GV2 *p, int n) { double a = 0; for (int i = 0, j = n - 1; i < n; j = i++) a += p[j].x * p[i].y - p[i].x * p[j].y; return a / 2; }
/* limpa pontos seguidos iguais e poe o contorno no sentido pedido */
static int gl_clean(const GeoLoop *l, int ccw, GV2 *o) {
    int n = 0; for (int i = 0; i < l->n; i++) if (!n || hypot(l->p[i].x - o[n - 1].x, l->p[i].y - o[n - 1].y) > 1e-9) o[n++] = l->p[i];
    while (n > 1 && hypot(o[0].x - o[n - 1].x, o[0].y - o[n - 1].y) <= 1e-9) n--;
    if (n >= 3 && (gl_area(o, n) > 0) != ccw) for (int i = 0, j = n - 1; i < j; i++, j--) { GV2 x = o[i]; o[i] = o[j]; o[j] = x; }
    return n;
}
static void gl_inset(const GV2 *p, int n, double w, GV2 *o) {      /* para dentro do solido (esquerda do sentido de percurso) */
    for (int i = 0; i < n; i++) {
        GV2 a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n]; double l1 = hypot(b.x - a.x, b.y - a.y), l2 = hypot(c.x - b.x, c.y - b.y);
        double x1 = -(b.y - a.y) / l1, y1 = (b.x - a.x) / l1, x2 = -(c.y - b.y) / l2, y2 = (c.x - b.x) / l2, k = fmax(0.15, 1 + x1 * x2 + y1 * y2);
        o[i].x = b.x + (x1 + x2) / k * w; o[i].y = b.y + (y1 + y2) / k * w;
    }
}
static void geo_uv3(GeoMesh *m, int t, double u0, double v0, double u1, double v1, double u2, double v2) { float (*u)[2] = m->uv + 3 * (size_t)t; u[0][0] = (float)u0; u[0][1] = (float)v0; u[1][0] = (float)u1; u[1][1] = (float)v1; u[2][0] = (float)u2; u[2][1] = (float)v2; }
static void geo_quad_uv(GeoMesh *m, int a, int b, int c, int d, int mat, double u0, double v0, double u1, double v1) {      /* a (u0,v0) b (u1,v0) c (u1,v1) d (u0,v1) */
    int t = geo_quad(m, a, b, c, d, mat); if (m->uv) { geo_uv3(m, t, u0, v0, u1, v0, u1, v1); geo_uv3(m, t + 1, u0, v0, u1, v1, u0, v1); }
}
/* UV das primitivas: 1 unidade = 1 metro; em volta de um eixo, um numero inteiro de repeticoes para nao haver emenda */
static double geo_tiles(double len) { double t = floor(len + 0.5); return t < 1 ? 1 : t; }

GEO_API GeoMesh *geo_extrude(const GeoLoop *L, int nl, const GeoExtrude *opt) {
    GeoExtrude o; if (opt) o = *opt; else memset(&o, 0, sizeof o);
    if (nl < 1) { geo_fail("no contour"); return NULL; }
    if (!(o.depth > 0)) { geo_fail("depth must be greater than 0"); return NULL; }
    if (o.scale == 0) o.scale = 1;
    if (o.scale < 0 || o.bevel < 0) { geo_fail("scale and bevel cannot be negative"); return NULL; }
    if (o.bevel * 2 >= o.depth) o.bevel = o.depth * 0.499;
    int bs = o.bevel > 0 ? (o.bevel_steps > 0 ? o.bevel_steps : 1) : 0, st = o.steps > 0 ? o.steps : (o.twist != 0 ? 1 + (int)(fabs(o.twist) / 0.17) : 1);
    if (bs > 64 || st > 4096) { geo_fail("too many steps"); return NULL; }
    int tot = 0; for (int i = 0; i < nl; i++) tot += L[i].n;
    GV2 *base = GEO_NEW(GV2, tot), *cur = GEO_NEW(GV2, tot); int *ln = GEO_NEW(int, nl), n = 0;
    for (int i = 0; i < nl; i++) { ln[i] = gl_clean(&L[i], i == 0, base + n); if (ln[i] < 3) { free(base); free(cur); free(ln); geo_fail("contour %d has fewer than 3 distinct points", i); return NULL; } n += ln[i]; }
    int rows = st + 1 + 2 * bs; GeoMesh *m = geo_new(); geo_attr(m, GEO_UV); GeoLoop *cl = GEO_NEW(GeoLoop, nl); int fail = 0; double *vz = GEO_NEW(double, rows);
    for (int r = 0; r < rows && !fail; r++) {
        double in = 0, z;
        if (r < bs) { double a = GEO_PI / 2 * r / bs; in = o.bevel * (1 - sin(a)); z = o.bevel * (1 - cos(a)); }
        else if (r >= rows - bs) { double a = GEO_PI / 2 * (rows - 1 - r) / bs; in = o.bevel * (1 - sin(a)); z = o.depth - o.bevel * (1 - cos(a)); }
        else z = o.bevel + (o.depth - 2 * o.bevel) * (r - bs) / st;
        vz[r] = z; double f = z / o.depth, s = 1 + (o.scale - 1) * f, ca = cos(o.twist * f) * s, sa = sin(o.twist * f) * s;
        for (int i = 0, b = 0; i < nl; b += ln[i++]) { gl_inset(base + b, ln[i], in, cur + b); cl[i].n = ln[i]; cl[i].p = cur + b; }
        for (int i = 0; i < n; i++) geo_vert(m, gv(cur[i].x * ca - cur[i].y * sa, cur[i].x * sa + cur[i].y * ca, z));
        if (r == 0 || r == rows - 1) {
            int (*tr)[3], nt; if (!geo_triangulate(cl, nl, &tr, &nt)) { fail = 1; if (o.bevel > 0) geo_fail("the bevel of %.4g m does not fit the contour, or the contour crosses itself", o.bevel); break; }
            int vb = r * n, e = n + 2 * (nl - 1) - 2; if (nt != e) { fail = 1; free(tr); geo_fail("a hole touches or leaves the outer contour, or two points coincide"); break; }
            for (int i = 0; i < nt; i++) {
                int *a = tr[i], t = r ? geo_tri(m, vb + a[0], vb + a[1], vb + a[2], o.cap_mat) : geo_tri(m, vb + a[0], vb + a[2], vb + a[1], o.cap_mat);
                for (int k = 0; k < 3; k++) { GV3 p = m->p[m->t[t][k]]; m->uv[3 * t + k][0] = (float)(r ? p.x : -p.x); m->uv[3 * t + k][1] = (float)-p.y; }
            }
            free(tr);
        }
    }
    for (int r = 0; r + 1 < rows && !fail; r++) for (int i = 0, b = 0; i < nl; b += ln[i++]) {
        double u = 0, per = 0; for (int k = 0; k < ln[i]; k++) per += hypot(base[b + (k + 1) % ln[i]].x - base[b + k].x, base[b + (k + 1) % ln[i]].y - base[b + k].y);
        double sc = geo_tiles(per) / per;
        for (int k = 0; k < ln[i]; k++) {
            int k1 = (k + 1) % ln[i]; double l = hypot(base[b + k1].x - base[b + k].x, base[b + k1].y - base[b + k].y) * sc;
            geo_quad_uv(m, r * n + b + k, r * n + b + k1, (r + 1) * n + b + k1, (r + 1) * n + b + k, o.side_mat, u, -vz[r], u + l, -vz[r + 1]); u += l;
        }
    }
    free(base); free(cur); free(ln); free(cl); free(vz);
    if (fail) { geo_free(m); return NULL; }
    return m;
}
GEO_API GeoMesh *geo_lathe(const GV2 *in, int n0, int seg, double ang) {
    int full = ang <= 0 || ang >= 2 * GEO_PI - 1e-9; if (full) ang = 2 * GEO_PI;
    if (seg < 3 && full) seg = 3;
    if (seg < 1) seg = 1;
    if (n0 < 2 || seg > 65536) { geo_fail("the profile needs 2 points or more"); return NULL; }
    GV2 *p = GEO_NEW(GV2, n0 + 3); int n = 0, loop = 0;
    for (int i = 0; i < n0; i++) { if (in[i].x < -1e-9) { free(p); geo_fail("profile point %d has a negative radius", i); return NULL; } GV2 q = in[i]; if (q.x < 1e-9) q.x = 0; if (!n || hypot(q.x - p[n - 1].x, q.y - p[n - 1].y) > 1e-9) p[n++] = q; }
    if (n > 3 && hypot(p[0].x - p[n - 1].x, p[0].y - p[n - 1].y) <= 1e-9) { n--; loop = 1; }
    if (!loop) {                                    /* fecha no eixo */
        if (p[0].x > 0) { memmove(p + 1, p, sizeof(GV2) * (size_t)n); p[0].x = 0; p[0].y = p[1].y; n++; }
        if (p[n - 1].x > 0) { p[n].x = 0; p[n].y = p[n - 1].y; n++; }
    }
    double maxr = 0; for (int i = 0; i < n; i++) { maxr = fmax(maxr, p[i].x); if (p[i].x == 0 && (loop || (i > 0 && i < n - 1))) { free(p); geo_fail("profile point %d touches the axis in the middle of the profile", i); return NULL; } }
    if (gl_area(p, n) < 0) for (int i = 0, j = n - 1; i < j; i++, j--) { GV2 x = p[i]; p[i] = p[j]; p[j] = x; }      /* anti-horario em (raio, altura) = de baixo para cima por fora */
    int cols = full ? seg : seg + 1, *id = GEO_NEW(int, (size_t)n * (size_t)cols); GeoMesh *m = geo_new(); geo_attr(m, GEO_UV);
    for (int i = 0; i < n; i++) for (int s = 0; s < cols; s++) {
        double a = ang * s / seg; id[i * cols + s] = p[i].x == 0 && s ? id[i * cols] : geo_vert(m, gv(p[i].x * sin(a), p[i].y, p[i].x * cos(a)));
    }
    double v = 0, tu = full ? geo_tiles(ang * maxr) : ang * maxr;
    for (int i = 0; i < (loop ? n : n - 1); i++) {
        int j = (i + 1) % n; double dv = hypot(p[j].x - p[i].x, p[j].y - p[i].y); int axis = p[i].x == 0 && p[j].x == 0;
        for (int s = 0; s < seg && !axis; s++) {
            int s1 = (s + 1) % cols, a = id[i * cols + s], b = id[i * cols + s1], c = id[j * cols + s1], d = id[j * cols + s]; double u0 = tu * s / seg, u1 = tu * (s + 1) / seg;
            if (a == b) { int t = geo_tri(m, a, c, d, 0); geo_uv3(m, t, (u0 + u1) / 2, -v, u1, -v - dv, u0, -v - dv); }
            else if (c == d) { int t = geo_tri(m, a, b, c, 0); geo_uv3(m, t, u0, -v, u1, -v, (u0 + u1) / 2, -v - dv); }
            else geo_quad_uv(m, a, b, c, d, 0, u0, -v, u1, -v - dv);
        }
        v += dv;
    }
    if (!full) {
        GeoLoop l = {n, p}; int (*tr)[3], nt; if (!geo_triangulate(&l, 1, &tr, &nt)) { free(p); free(id); geo_free(m); return NULL; }
        for (int e = 0; e < 2; e++) for (int i = 0; i < nt; i++) {
            int *a = tr[i], s = e ? seg : 0, x = e ? 1 : 2, y = e ? 2 : 1, t = geo_tri(m, id[a[0] * cols + s], id[a[y] * cols + s], id[a[x] * cols + s], 0);
            geo_uv3(m, t, p[a[0]].x, -p[a[0]].y, p[a[y]].x, -p[a[y]].y, p[a[x]].x, -p[a[x]].y);
        }
        free(tr);
    }
    free(p); free(id); geo_compact(m); if (geo_volume(m) < 0) geo_flip(m);
    return m;
}
/* tampa um anel: projeta no plano medio; se nao der, leque pelo centro */
static void geo_cap(GeoMesh *m, const int *ring, int n, int rev) {
    GV3 c = gv(0, 0, 0), nn = gv(0, 0, 0); for (int i = 0; i < n; i++) c = gv_add(c, m->p[ring[i]]);
    c = gv_mul(c, 1.0 / n); for (int i = 0; i < n; i++) nn = gv_add(nn, gv_cross(gv_sub(m->p[ring[i]], c), gv_sub(m->p[ring[(i + 1) % n]], c)));
    nn = gv_norm(nn); GV3 ex = gv_perp(nn), ey = gv_cross(nn, ex); GV2 *q = GEO_NEW(GV2, n);
    for (int i = 0; i < n; i++) { GV3 d = gv_sub(m->p[ring[i]], c); q[i].x = gv_dot(d, ex); q[i].y = gv_dot(d, ey); }
    GeoLoop l = {n, q}; int (*tr)[3] = NULL, nt = 0;
    if (geo_triangulate(&l, 1, &tr, &nt) && nt == n - 2) for (int i = 0; i < nt; i++) {
        int a = tr[i][0], b = tr[i][rev ? 2 : 1], d = tr[i][rev ? 1 : 2], t = geo_tri(m, ring[a], ring[b], ring[d], 0); if (m->uv) geo_uv3(m, t, q[a].x, -q[a].y, q[b].x, -q[b].y, q[d].x, -q[d].y);
    } else {
        int v = geo_vert(m, c); for (int i = 0; i < n; i++) { int a = rev ? (i + 1) % n : i, b = rev ? i : (i + 1) % n, t = geo_tri(m, v, ring[a], ring[b], 0); if (m->uv) geo_uv3(m, t, 0, 0, q[a].x, -q[a].y, q[b].x, -q[b].y); }
    }
    free(tr); free(q);
}
static GeoMesh *geo_rings(const GV3 *r, int nr, int per, int closed, int cap0, int cap1) {
    if (nr < 2 || per < 3) { geo_fail("needs 2 rings of 3 points or more"); return NULL; }
    GeoMesh *m = geo_new(); geo_attr(m, GEO_UV); for (int i = 0; i < nr * per; i++) geo_vert(m, r[i]);
    double maxp = 0, *len = GEO_NEW(double, per + 1), v = 0;
    for (int i = 0; i < nr; i++) { double s = 0; for (int k = 0; k < per; k++) s += gv_dist(r[i * per + k], r[i * per + (k + 1) % per]); if (s > maxp) { maxp = s; double a = 0; for (int k = 0; k < per; k++) { len[k] = a; a += gv_dist(r[i * per + k], r[i * per + (k + 1) % per]); } len[per] = a; } }
    double su = maxp > 0 ? geo_tiles(maxp) / maxp : 1;
    for (int i = 0; i < (closed ? nr : nr - 1); i++) {
        int j = (i + 1) % nr; double dv = 0; for (int k = 0; k < per; k++) dv += gv_dist(r[i * per + k], r[j * per + k]) / per;
        for (int k = 0; k < per; k++) { int k1 = (k + 1) % per; geo_quad_uv(m, i * per + k, i * per + k1, j * per + k1, j * per + k, 0, len[k] * su, -v, len[k + 1] * su, -v - dv); }
        v += dv;
    }
    free(len);
    if (!closed) { int *q = GEO_NEW(int, per); if (cap0) { for (int k = 0; k < per; k++) q[k] = k; geo_cap(m, q, per, 1); } if (cap1) { for (int k = 0; k < per; k++) q[k] = (nr - 1) * per + k; geo_cap(m, q, per, 0); } free(q); }
    if ((closed || (cap0 && cap1)) && geo_volume(m) < 0) geo_flip(m);
    return m;
}
GEO_API GeoMesh *geo_loft(const GV3 *rings, int nr, int per, int c0, int c1) { return geo_rings(rings, nr, per, 0, c0, c1); }
GEO_API GeoMesh *geo_sweep(const GV2 *sec, int ns, const GV3 *path0, int np0, const double *scale0, const double *twist0, int closed) {
    if (ns < 3 || np0 < 2 || (closed && np0 < 3)) { geo_fail("the sweep needs a section of 3 points and a path of 2 (3 when closed)"); return NULL; }
    GV3 *path = GEO_NEW(GV3, np0), *T = GEO_NEW(GV3, np0), *N = GEO_NEW(GV3, np0), *r; double *sc = GEO_NEW(double, np0), *tw = GEO_NEW(double, np0); int np = 0;
    for (int i = 0; i < np0; i++) if (!np || gv_dist(path0[i], path[np - 1]) > 1e-9) { sc[np] = scale0 ? scale0[i] : 1; tw[np] = twist0 ? twist0[i] : 0; path[np++] = path0[i]; }
    if (closed && np > 1 && gv_dist(path[0], path[np - 1]) <= 1e-9) np--;
    if (np < (closed ? 3 : 2)) { free(path); free(T); free(N); free(sc); free(tw); geo_fail("the path has no length"); return NULL; }
    for (int i = 0; i < np; i++) {
        int a = closed ? (i + np - 1) % np : i ? i - 1 : 0, b = closed ? (i + 1) % np : i + 1 < np ? i + 1 : i; GV3 d1 = gv_norm(gv_sub(path[i], path[a])), d2 = gv_norm(gv_sub(path[b], path[i]));
        T[i] = gv_norm(gv_add(d1, d2)); if (gv_len(T[i]) < 0.5) T[i] = gv_len(d2) > 0.5 ? d2 : d1;
    }
    N[0] = gv_perp(T[0]);
    for (int i = 1; i <= np; i++) {                  /* transporte paralelo: reflexao dupla */
        int j = i % np; if (i == np && !closed) break;
        GV3 v1 = gv_sub(path[j], path[i - 1]); double c1 = gv_dot(v1, v1); GV3 rl = gv_mad(N[i - 1], v1, -2 / c1 * gv_dot(v1, N[i - 1])), tl = gv_mad(T[i - 1], v1, -2 / c1 * gv_dot(v1, T[i - 1])), v2 = gv_sub(T[j], tl);
        double c2 = gv_dot(v2, v2); GV3 nn = c2 > 1e-18 ? gv_mad(rl, v2, -2 / c2 * gv_dot(v2, rl)) : rl; nn = gv_norm(gv_mad(nn, T[j], -gv_dot(nn, T[j])));
        if (i < np) N[j] = nn;
        else { double e = atan2(gv_dot(gv_cross(nn, N[0]), T[0]), gv_dot(nn, N[0])); for (int k = 1; k < np; k++) tw[k] += e * k / np; }      /* emenda: distribui a sobra */
    }
    r = GEO_NEW(GV3, (size_t)np * (size_t)ns); double sg = gl_area(sec, ns) < 0 ? -1 : 1;
    for (int i = 0; i < np; i++) {
        GV3 B = gv_cross(T[i], N[i]); double c = cos(tw[i]) * sc[i], s = sin(tw[i]) * sc[i];
        double k = 1; if (closed || (i && i < np - 1)) { GV3 d = gv_norm(gv_sub(path[i], path[(i + np - 1) % np])); k = 1 / fmax(0.35, gv_dot(d, T[i])); }      /* quina: alarga no plano da dobra */
        GV3 bend = gv(0, 0, 0); if (k > 1.0001) { GV3 d = gv_norm(gv_sub(path[i], path[(i + np - 1) % np])); bend = gv_norm(gv_mad(d, T[i], -gv_dot(d, T[i]))); }
        for (int j = 0; j < ns; j++) { GV2 q = sec[sg > 0 ? j : ns - 1 - j]; GV3 o = gv_mad(gv_mul(N[i], q.x * c - q.y * s), B, q.x * s + q.y * c); o = gv_mad(o, bend, (k - 1) * gv_dot(o, bend)); r[i * ns + j] = gv_add(path[i], o); }
    }
    GeoMesh *m = geo_rings(r, np, ns, closed, 1, 1); free(r); free(path); free(T); free(N); free(sc); free(tw); return m;
}
