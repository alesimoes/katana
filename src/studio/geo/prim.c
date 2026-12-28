/* ---------- studio/geo/prim.c: primitivas parametricas ---------- */
static int geo_pos(double a, double b, double c) { if (a > 0 && b > 0 && c > 0 && a < 1e6 && b < 1e6 && c < 1e6) return 1; return geo_fail("sizes must be greater than 0 and below 1000 km"); }
/* face de uma caixa: origem o, eixos u e v (u x v = para fora); coordenadas em cu/cv */
static void prim_face(GeoMesh *m, GV3 o, GV3 u, GV3 v, const double *cu, int nu, const double *cv, int nv) {
    int b = m->nv; double lu = gv_len(u), lv = gv_len(v);
    for (int j = 0; j <= nv; j++) for (int i = 0; i <= nu; i++) geo_vert(m, gv_mad(gv_mad(o, u, cu[i]), v, cv[j]));
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { int a = b + j * (nu + 1) + i; geo_quad_uv(m, a, a + 1, a + nu + 2, a + nu + 1, 0, cu[i] * lu, (1 - cv[j]) * lv, cu[i + 1] * lu, (1 - cv[j + 1]) * lv); }
}
static GeoMesh *prim_box6(double x, double y, double z, const double *cx, const double *cy, const double *cz, int nx, int ny, int nz) {
    GeoMesh *m = geo_new(); geo_attr(m, GEO_UV); double a = x / 2, c = z / 2; GV3 X = gv(x, 0, 0), Y = gv(0, y, 0), Z = gv(0, 0, z), nX = gv(-x, 0, 0), nZ = gv(0, 0, -z);
    prim_face(m, gv(-a, 0, c), X, Y, cx, nx, cy, ny); prim_face(m, gv(a, 0, -c), nX, Y, cx, nx, cy, ny);
    prim_face(m, gv(a, 0, c), nZ, Y, cz, nz, cy, ny); prim_face(m, gv(-a, 0, -c), Z, Y, cz, nz, cy, ny);
    prim_face(m, gv(-a, y, c), X, nZ, cx, nx, cz, nz); prim_face(m, gv(-a, 0, -c), X, Z, cx, nx, cz, nz);
    geo_weld(m, fmin(x, fmin(y, z)) * 1e-7); return m;
}
GEO_API GeoMesh *geo_box(double x, double y, double z, int div) {
    if (!geo_pos(x, y, z)) return NULL;
    div = div < 1 ? 1 : div > 1000 ? 1000 : div; double *c = GEO_NEW(double, div + 1); for (int i = 0; i <= div; i++) c[i] = i == div ? 1 : (double)i / div;
    GeoMesh *m = prim_box6(x, y, z, c, c, c, div, div, div); free(c); return m;
}
GEO_API GeoMesh *geo_round_box(double x, double y, double z, double r, int seg) {
    if (!geo_pos(x, y, z)) return NULL;
    double mn = fmin(x, fmin(y, z)) / 2; if (!(r > 0)) return geo_box(x, y, z, 1);
    if (r > mn) r = mn;
    seg = seg < 1 ? 1 : seg > 64 ? 64 : seg; int n = 2 * seg + 1; double *c = GEO_NEW(double, 3 * (n + 1)), d[3] = {x, y, z};
    /* a fracao da borda e simetrica, entao serve tambem para as faces percorridas ao contrario */
    for (int k = 0; k < 3; k++) for (int i = 0; i <= seg; i++) { double f = (1 - tan(GEO_PI / 4 * (seg - i) / seg)) * r / d[k]; c[k * (n + 1) + i] = f; c[k * (n + 1) + n - i] = 1 - f; }
    GeoMesh *m = prim_box6(x, y, z, c, c + n + 1, c + 2 * (n + 1), n, n, n); free(c);
    for (int i = 0; i < m->nv; i++) {
        GV3 p = m->p[i], q = gv(geo_clamp(p.x, -x / 2 + r, x / 2 - r), geo_clamp(p.y, r, y - r), geo_clamp(p.z, -z / 2 + r, z / 2 - r));
        m->p[i] = gv_mad(q, gv_norm(gv_sub(p, q)), r);
    }
    geo_weld(m, mn * 1e-7); return m;
}
GEO_API GeoMesh *geo_plane(double x, double z, int nx, int nz) {
    if (!geo_pos(x, z, 1)) return NULL;
    nx = nx < 1 ? 1 : nx; nz = nz < 1 ? 1 : nz; if ((double)nx * nz * 2 > GEO_MAXT) { geo_fail("too many divisions"); return NULL; }
    GeoMesh *m = geo_new(); geo_attr(m, GEO_UV); double *a = GEO_NEW(double, nx + 1), *b = GEO_NEW(double, nz + 1); for (int i = 0; i <= nx; i++) a[i] = (double)i / nx; for (int i = 0; i <= nz; i++) b[i] = (double)i / nz;
    prim_face(m, gv(-x / 2, 0, z / 2), gv(x, 0, 0), gv(0, 0, -z), a, nx, b, nz); free(a); free(b); return m;
}
static int prim_seg(int s, int def) { return s <= 0 ? def : s < 3 ? 3 : s > 4096 ? 4096 : s; }
GEO_API GeoMesh *geo_sphere(double r, int seg, int rings) {
    if (!geo_pos(r, 1, 1)) return NULL;
    seg = prim_seg(seg, 24); rings = rings < 2 ? (seg + 1) / 2 : rings > 4096 ? 4096 : rings; if (rings < 2) rings = 2;
    GV2 *p = GEO_NEW(GV2, rings + 1);
    for (int i = 0; i <= rings; i++) { double a = GEO_PI * i / rings; p[i].x = i == 0 || i == rings ? 0 : r * sin(a); p[i].y = -r * cos(a); }
    GeoMesh *m = geo_lathe(p, rings + 1, seg, 0); free(p); return m;
}
GEO_API GeoMesh *geo_icosphere(double r, int lv) {
    if (!geo_pos(r, 1, 1)) return NULL;
    if (lv < 0) lv = 0;
    if (lv > 9) { geo_fail("icosphere level above 9"); return NULL; }
    static const int8_t F[20][3] = {{0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},{3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
    const double t = (1 + sqrt(5)) / 2; const GV3 V[12] = {{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    GeoMesh *m = geo_new(); for (int i = 0; i < 12; i++) geo_vert(m, gv_mul(gv_norm(V[i]), r));
    for (int i = 0; i < 20; i++) geo_tri(m, F[i][0], F[i][1], F[i][2], 0);
    if (lv) { GeoMesh *s = m; for (int i = 0; i < lv; i++) { GeoMesh *n = geo_subdivide(s, 1, 0, 0); geo_free(s); s = n; for (int k = 0; k < s->nv; k++) s->p[k] = gv_mul(gv_norm(s->p[k]), r); } m = s; }
    geo_attr(m, GEO_UV); double tu = geo_tiles(2 * GEO_PI * r);
    for (int i = 0; i < m->nt; i++) {
        double u[3], v[3]; for (int k = 0; k < 3; k++) { GV3 p = m->p[m->t[i][k]]; u[k] = atan2(p.x, p.z) / (2 * GEO_PI) + 0.5; v[k] = acos(geo_clamp(p.y / r, -1, 1)) * r; if (hypot(p.x, p.z) < r * 1e-9) u[k] = -9; }
        for (int k = 0; k < 3; k++) if (u[k] == -9) { double a = u[(k + 1) % 3], b = u[(k + 2) % 3]; if (fabs(a - b) > 0.5) { if (a < b) a += 1; else b += 1; } u[k] = (a + b) / 2; }
        double mx = fmax(u[0], fmax(u[1], u[2])); for (int k = 0; k < 3; k++) if (mx - u[k] > 0.5) u[k] += 1;      /* emenda do meridiano */
        geo_uv3(m, i, u[0] * tu, v[0], u[1] * tu, v[1], u[2] * tu, v[2]);
    }
    return m;
}
GEO_API GeoMesh *geo_cone(double r0, double r1, double h, int seg) {
    if (r0 < 0 || r1 < 0 || !geo_pos(r0 + r1, h, 1)) { geo_fail("cone sizes must be positive"); return NULL; }
    GV2 p[4] = {{0, 0}, {r0, 0}, {r1, h}, {0, h}}; return geo_lathe(p, 4, prim_seg(seg, 24), 0);
}
GEO_API GeoMesh *geo_cylinder(double r, double h, int seg) { return geo_cone(r, r, h, seg); }
GEO_API GeoMesh *geo_capsule(double r, double h, int seg) {
    if (!geo_pos(r, h, 1)) return NULL;
    seg = prim_seg(seg, 24); if (h < 2 * r) h = 2 * r;
    int q = seg / 4 < 2 ? 2 : seg / 4; GV2 *p = GEO_NEW(GV2, 2 * q + 2);
    for (int i = 0; i <= q; i++) { double a = GEO_PI / 2 * i / q; p[i].x = i ? r * sin(a) : 0; p[i].y = r - r * cos(a); p[2 * q + 1 - i].x = p[i].x; p[2 * q + 1 - i].y = h - p[i].y; }
    GeoMesh *m = geo_lathe(p, 2 * q + 2, seg, 0); free(p); return m;
}
GEO_API GeoMesh *geo_torus(double R, double r, int seg, int sides) {
    if (!geo_pos(R, r, 1)) return NULL;
    if (r >= R) { geo_fail("the tube radius must be smaller than the ring radius"); return NULL; }
    seg = prim_seg(seg, 32); sides = prim_seg(sides, 12); GV2 *p = GEO_NEW(GV2, sides + 1);
    for (int i = 0; i <= sides; i++) { double a = 2 * GEO_PI * (i % sides) / sides; p[i].x = R + r * cos(a); p[i].y = r * sin(a); }
    GeoMesh *m = geo_lathe(p, sides + 1, seg, 0); free(p); return m;
}
GEO_API GeoMesh *geo_tube(double ro, double ri, double h, int seg) {
    if (!geo_pos(ro, ri, h)) return NULL;
    if (ri >= ro) { geo_fail("the inner radius must be smaller than the outer radius"); return NULL; }
    GV2 p[5] = {{ri, 0}, {ro, 0}, {ro, h}, {ri, h}, {ri, 0}}; return geo_lathe(p, 5, prim_seg(seg, 24), 0);
}
static GeoMesh *prim_profile(const GV2 *p, int n, double x) {      /* perfil em (z, y) esticado em X */
    GeoLoop l = {n, p}; GeoExtrude o; memset(&o, 0, sizeof o); o.depth = x; GeoMesh *m = geo_extrude(&l, 1, &o); if (!m) return NULL;
    GeoXf f = {{0, 0, -1, x / 2, 0, 1, 0, 0, 1, 0, 0, 0}}; geo_transform(m, f); return m;
}
GEO_API GeoMesh *geo_wedge(double x, double y, double z) { if (!geo_pos(x, y, z)) return NULL; GV2 p[3] = {{-z / 2, 0}, {z / 2, 0}, {-z / 2, y}}; return prim_profile(p, 3, x); }
GEO_API GeoMesh *geo_stairs(double x, double y, double z, int n) {      /* sobe para -Z */
    if (!geo_pos(x, y, z)) return NULL;
    n = n < 1 ? 1 : n > 2000 ? 2000 : n; GV2 *p = GEO_NEW(GV2, 2 * n + 2); int c = 0; p[c].x = -z / 2; p[c++].y = 0;
    for (int i = 0; i < n; i++) { double q = z / 2 - z * i / n; p[c].x = q; p[c++].y = y * i / n; p[c].x = q; p[c++].y = y * (i + 1) / n; }
    p[c].x = -z / 2; p[c++].y = y; GeoMesh *m = prim_profile(p, c, x); free(p); return m;
}
GEO_API GeoMesh *geo_heightfield(const float *h, int nx, int nz, double x, double z, double base) {
    if (nx < 2 || nz < 2 || !geo_pos(x, z, 1)) { geo_fail("the height field needs 2x2 samples or more"); return NULL; }
    if (((double)nx * nz + nx + nz) * 4 > GEO_MAXT) { geo_fail("too many samples"); return NULL; }
    for (int i = 0; i < nx * nz; i++) if (!geo_finite(h[i]) || h[i] <= base) { geo_fail("height sample %d is not above the base", i); return NULL; }
    GeoMesh *m = geo_new(); geo_attr(m, GEO_UV); int n = nx * nz;
#define HP(i, j) (-x / 2 + x * (i) / (nx - 1)), (-z / 2 + z * (j) / (nz - 1))
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { double q[2] = {HP(i, j)}; geo_vert(m, gv(q[0], h[j * nx + i], q[1])); }
    for (int j = 0; j + 1 < nz; j++) for (int i = 0; i + 1 < nx; i++) {
        int a = j * nx + i, b = a + nx, c = b + 1, d = a + 1; double q0[2] = {HP(i, j)}, q1[2] = {HP(i + 1, j + 1)};
        if (fabs((double)h[a] - h[c]) <= fabs((double)h[b] - h[d])) geo_quad_uv(m, a, b, c, d, 0, 0, 0, 0, 0); else geo_quad_uv(m, b, c, d, a, 0, 0, 0, 0, 0);      /* diagonal mais plana */
        for (int t = m->nt - 2; t < m->nt; t++) for (int k = 0; k < 3; k++) { int v = m->t[t][k]; m->uv[3 * t + k][0] = (float)(v == a || v == b ? q0[0] : q1[0]); m->uv[3 * t + k][1] = (float)(v == a || v == d ? q0[1] : q1[1]); }
    }
    /* contorno no sentido anti-horario visto de cima, paredes e fundo */
    GeoInts r = {0}; for (int j = 0; j < nz - 1; j++) gi_push(&r, j * nx);
    for (int i = 0; i < nx - 1; i++) gi_push(&r, (nz - 1) * nx + i);
    for (int j = nz - 1; j > 0; j--) gi_push(&r, j * nx + nx - 1);
    for (int i = nx - 1; i > 0; i--) gi_push(&r, i);
    int c = r.n, b0 = n; for (int i = 0; i < c; i++) { GV3 p = m->p[r.v[i]]; p.y = base; geo_vert(m, p); }
    double u = 0;
    for (int i = 0; i < c; i++) { int k = (i + 1) % c; double l = gv_dist(m->p[b0 + i], m->p[b0 + k]); int t = geo_quad(m, b0 + i, b0 + k, r.v[k], r.v[i], 0);
        double ha = base - m->p[r.v[i]].y, hb = base - m->p[r.v[k]].y; geo_uv3(m, t, u, 0, u + l, 0, u + l, hb); geo_uv3(m, t + 1, u, 0, u + l, hb, u, ha); u += l; }
    int cc = geo_vert(m, gv(0, base, 0)); for (int i = 0; i < c; i++) { int k = (i + 1) % c, t = geo_tri(m, cc, b0 + k, b0 + i, 0); GV3 p = m->p[b0 + k], q = m->p[b0 + i]; geo_uv3(m, t, 0, 0, p.x, -p.z, q.x, -q.z); }
    free(r.v); return m;
#undef HP
}
