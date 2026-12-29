/* ---------- studio/hard/part.c: pecas soltas ---------- */
static GeoXf hs_xf(GV3 o, GV3 X, GV3 Y, GV3 Z) { GeoXf r = {{X.x, Y.x, Z.x, o.x, X.y, Y.y, Z.y, o.y, X.z, Y.z, Z.z, o.z}}; return r; }
static GeoXf hs_at_xf(double x, double y, double z) { return hs_xf(gv(x, y, z), gv(1, 0, 0), gv(0, 1, 0), gv(0, 0, 1)); }
/* eixo Z da peca apontado para `z`, com `up` para cima */
static GeoXf hs_aim(GV3 o, GV3 z, GV3 up) { const GV3 Z = gv_norm(z); GV3 X = gv_cross(up, Z); X = gv_len(X) < 1e-6 ? gv_perp(Z) : gv_norm(X); return hs_xf(o, X, gv_cross(Z, X), Z); }
/* poe uma malha do nucleo de geometria (e a solta) na peca, com normais pelo angulo */
HS_API void hs_put(HsSurf *out, GeoMesh *m, GeoXf xf, int mat, double crease) {
    if (!m) return; geo_transform(m, xf); if (!m->nr) geo_normals(m, crease);
    for (int t = 0; t < m->nt; t++) { int v[3]; for (int k = 0; k < 3; k++) v[k] = hs_v(out, m->p[m->t[t][k]], gv(m->nr[3 * t + k][0], m->nr[3 * t + k][1], m->nr[3 * t + k][2]), 0, 0); hs_t(out, v[0], v[1], v[2], mat < 0 ? m->mat[t] : mat, 0); }
    geo_free(m);
}
/* caixa com arestas chanfradas (seg 1) ou redondas, centrada */
HS_API void hs_box(HsSurf *out, GeoXf xf, double x, double y, double z, double r, int seg, int mat) { r = fmin(r, .49 * fmin(x, fmin(y, z))); GeoMesh *m = seg > 0 && r > 0 ? geo_round_box(x, y, z, r, seg) : geo_box(x, y, z, 1); if (!m) return; GV3 lo, hi; geo_bounds(m, &lo, &hi); geo_transform(m, hs_at_xf(0, -(lo.y + hi.y) / 2, 0)); hs_put(out, m, xf, mat, seg > 1 ? 50 : 30); }
/* chapa recortada: contorno em XY, espessura em Z a partir de 0, borda chanfrada */
HS_API void hs_plate(HsSurf *out, GeoXf xf, const HsPoly *g, int ng, double depth, double bevel, int steps, int mat) { GeoLoop l[16]; for (int i = 0; i < ng && i < 16; i++) { l[i].n = g[i].n; l[i].p = g[i].p; } GeoExtrude o; memset(&o, 0, sizeof o); o.depth = depth; o.bevel = bevel; o.bevel_steps = steps; GeoMesh *m = geo_extrude(l, ng, &o); if (!m && bevel > 0) { o.bevel = 0; m = geo_extrude(l, ng, &o); } hs_put(out, m, xf, mat, 40); }
/* perfil (raio, altura) girado em volta do eixo Y local; aberto, sem tampas: quem quer fechar leva o perfil ate o eixo. crease em graus */
HS_API void hs_lathe(HsSurf *out, GeoXf xf, const GV2 *p, int n, int seg, int mat, double crease) {
    HsSurf s = hs_new(); GV3 X = gv(xf.m[0], xf.m[4], xf.m[8]), Y = gv(xf.m[1], xf.m[5], xf.m[9]), Z = gv(xf.m[2], xf.m[6], xf.m[10]), O = gv(xf.m[3], xf.m[7], xf.m[11]); const double cc = cos(crease * GEO_PI / 180);
    GV2 *nn = GEO_NEW(GV2, 2 * n); for (int i = 0; i + 1 < n; i++) { const double dx = p[i + 1].x - p[i].x, dy = p[i + 1].y - p[i].y, l = fmax(1e-12, hypot(dx, dy)); nn[i] = hs2(dy / l, -dx / l); }
    for (int i = 0; i + 1 < n; i++) {
        GV2 a = nn[i], b = nn[i]; if (i && nn[i - 1].x * a.x + nn[i - 1].y * a.y > cc) a = hs2(a.x + nn[i - 1].x, a.y + nn[i - 1].y); if (i + 2 < n && nn[i + 1].x * b.x + nn[i + 1].y * b.y > cc) b = hs2(b.x + nn[i + 1].x, b.y + nn[i + 1].y); const int v0 = s.nv;
        for (int k = 0; k <= seg; k++) { const double t = 2 * GEO_PI * (k % seg) / seg, c = cos(t), d = sin(t); const GV3 R = gv_add(gv_mul(X, d), gv_mul(Z, c)); for (int e = 0; e < 2; e++) { const GV2 q = p[i + e], m = e ? b : a; hs_v(&s, gv_mad(gv_mad(O, R, q.x), Y, q.y), gv_norm(gv_mad(gv_mul(R, m.x), Y, m.y)), 0, 0); } }
        for (int k = 0; k < seg; k++) { const int v = v0 + 2 * k; if (p[i].x < 1e-9) hs_t(&s, v, v + 3, v + 1, mat, 0); else if (p[i + 1].x < 1e-9) hs_t(&s, v, v + 2, v + 1, mat, 0); else hs_quad(&s, v, v + 2, v + 3, v + 1, mat, 0); }
    }
    hs_add(out, &s); hs_free(&s); free(nn);
}
HS_API void hs_cyl(HsSurf *out, GV3 o, GV3 axis, double r, double h, double bev, int seg, int mat) { const GV2 p[6] = {{0, 0}, {r - bev, 0}, {r, bev}, {r, h - bev}, {r - bev, h}, {0, h}}; const GV3 Y = gv_norm(axis), X = gv_perp(Y); hs_lathe(out, hs_xf(o, X, Y, gv_cross(X, Y)), p, 6, seg, mat, 40); }
/* secoes de canto macio ao longo de um caminho: bancos, painel, retrovisor, macanetas. e: 2 = elipse, maior = mais quadrado */
typedef struct { GV3 c, u, v; double w, h, e; } HsRib;
HS_API void hs_ribs(HsSurf *out, const HsRib *r, int n, int per, int mat, double crease) {
    GV3 *p = GEO_NEW(GV3, (size_t)n * per); for (int i = 0; i < n; i++) for (int k = 0; k < per; k++) { const double t = 2 * GEO_PI * (k + .5) / per, c = cos(t), s = sin(t), q = pow(pow(fabs(c), r[i].e) + pow(fabs(s), r[i].e), -1 / r[i].e); p[i * per + k] = gv_mad(gv_mad(r[i].c, r[i].u, r[i].w * c * q), r[i].v, r[i].h * s * q); }
    GeoMesh *m = geo_loft(p, n, per, 1, 1); free(p); hs_put(out, m, geo_xf_id(), mat, crease);
}
HS_API void hs_wire(HsSurf *out, const GV3 *path, int n, double r, int sides, int closed, int mat) { GV2 c[24]; for (int i = 0; i < sides && i < 24; i++) c[i] = hs2(r * cos(2 * GEO_PI * i / sides), r * sin(2 * GEO_PI * i / sides)); hs_put(out, geo_sweep(c, sides, path, n, NULL, NULL, closed), geo_xf_id(), mat, 60); }
HS_API void hs_turned(HsSurf *out, const HsSurf *s, GeoXf xf) { const int b = out->nv; hs_add(out, s); for (int i = b; i < out->nv; i++) { GV3 p = out->p[i], n = out->n[i]; const double *m = xf.m; out->p[i] = gv(m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]); out->n[i] = gv_norm(gv(m[0] * n.x + m[1] * n.y + m[2] * n.z, m[4] * n.x + m[5] * n.y + m[6] * n.z, m[8] * n.x + m[9] * n.y + m[10] * n.z)); out->h[i] = out->n[i]; out->q[i] = out->p[i]; } }
/* faixa ao longo de um contorno desenhado de lado (arco de roda, soleira): perfil (para fora do contorno, para fora da carroceria); base(z, y) da o x */
typedef double (*HsBase)(void *user, double z, double y);
HS_API void hs_band(HsSurf *out, const GV2 *path, int n, const GV2 *prof, int np, HsBase base, void *user, int mat, double crease) {
    GeoMesh *m = geo_new(); for (int i = 0; i < n; i++) {
        const GV2 a = path[i ? i - 1 : 0], b = path[i], c = path[i + 1 < n ? i + 1 : n - 1]; double x1 = b.x - a.x, y1 = b.y - a.y, x2 = c.x - b.x, y2 = c.y - b.y; if (!i) { x1 = x2; y1 = y2; } if (i == n - 1) { x2 = x1; y2 = y1; } const double l1 = fmax(1e-9, hypot(x1, y1)), l2 = fmax(1e-9, hypot(x2, y2)); double nx = y1 / l1 + y2 / l2, ny = -x1 / l1 - x2 / l2; const double l = fmax(1e-9, hypot(nx, ny)); nx /= l; ny /= l; const double k = 1 / fmax(.5, nx * y1 / l1 - ny * x1 / l1);
        for (int j = 0; j < np; j++) { const double z = b.x + nx * prof[j].x * k, y = b.y + ny * prof[j].x * k; geo_vert(m, gv(base(user, b.x + nx * k * fmax(0, prof[j].x), b.y + ny * k * fmax(0, prof[j].x)) + prof[j].y, y, z)); }
    }
    for (int i = 0; i + 1 < n; i++) for (int j = 0; j + 1 < np; j++) geo_quad(m, i * np + j, i * np + j + 1, (i + 1) * np + j + 1, (i + 1) * np + j, 0);
    hs_put(out, m, geo_xf_id(), mat, crease);
}
