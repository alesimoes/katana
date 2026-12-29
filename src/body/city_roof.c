/* ---------- body/city_roof.c: telhados por tipo ----------
 * Contorno de cantos retos: um telhado por retangulo, e os de um L se cruzam como na obra. Contorno torto: duas aguas recortadas nele.
 * Perto do centro cada agua leva telha por telha, cumeeira, testeira, calha com condutor e caibros aparentes no beiral. */
static double ci_parapet(const CiB *b) { return b->shape != CR_FLAT || b->kind == CB_CARPORT ? 0 : b->kind == CB_SHED ? 0.12 : b->kind == CB_HOUSE ? 0.5 : 0.9; }
typedef struct { WoF f; int m, mf; const double *col, *fcol; double x, z; const CiB *b; int fine; } CiRf;      /* fine: telha a telha, calha, testeira e caibros */
static void ci_arc(int m, WoV p0, WoV p1, WoV side, WoV up, double w, double h, const double *col) {      /* meia-cana de p0 (ponta de baixo, fechada) a p1 */
    enum { K = 5 }; WoMesh *q = &g_sc.m[m]; int v[2][K + 1]; const WoV d = wo_norm(wo_sub(p0, p1));
    for (int e = 0; e < 2; e++) for (int i = 0; i <= K; i++) { const double a = 3.14159265358979 * i / K, c = cos(a), s = sin(a); const WoV o = wo_add(wo_mul(side, c * w / 2), wo_mul(up, s * h)), n = wo_norm(wo_add(wo_mul(side, c * h), wo_mul(up, s * w / 2 + 1e-4))); v[e][i] = wo_vtx(q, wo_add(e ? p1 : p0, o), n, col); }
    const int flip = wo_dot(wo_cross(side, up), d) < 0; for (int i = 0; i < K; i++) { const int a = v[0][i], b = v[0][i + 1], c = v[1][i + 1], e = v[1][i]; if (flip) { wo_tri(q, a, b, c); wo_tri(q, a, c, e); } else { wo_tri(q, a, c, b); wo_tri(q, a, e, c); } }
    const double dark[3] = {col[0] * 0.35, col[1] * 0.35, col[2] * 0.35}; int o[K + 1]; for (int i = 0; i <= K; i++) { const double a = 3.14159265358979 * i / K; o[i] = wo_vtx(q, wo_add(p0, wo_add(wo_mul(side, cos(a) * w / 2), wo_mul(up, sin(a) * h))), d, dark); } for (int i = 1; i < K; i++) if (flip) wo_tri(q, o[0], o[i + 1], o[i]); else wo_tri(q, o[0], o[i], o[i + 1]);
}
static void ci_clay(const CiB *b, WoRng *r, double c[3]) { const float *t = g_region->clay; const double k = wo_r(r, 0.62, 1.2), y = wo_r(r, 0.9, 1.16); for (int i = 0; i < 3; i++) c[i] = wo_min(1, (b->rtint ? b->rcol[i] : t[i]) * k * (i ? y : 1)); }
static void ci_ridge(const CiRf *R, WoV a, WoV b) {      /* cumeeira ou espigao em pecas de 0,38 m */
    const WoV l = wo_sub(b, a); const double L = wo_len(l); if (L < 0.2) return; const WoV d = wo_mul(l, 1 / L), side = wo_norm(wo_cross(d, wo_v(0, 1, 0))), up = wo_cross(side, d); const int n = (int)ceil(L / 0.38), m = ci_mesh("tiles", WM_WHITE, 1, 0, R->x, R->z); WoRng r = wo_rng(R->b->seed, 71);
    for (int i = 0; i < n; i++) { double c[3]; ci_clay(R->b, &r, c); ci_arc(m, wo_add(wo_add(a, wo_mul(d, L * i / n)), wo_mul(up, 0.045)), wo_add(wo_add(a, wo_mul(d, wo_min(L, L * i / n + 0.42))), wo_mul(up, 0.025)), side, up, 0.26, 0.11, c); }
}
/* uma agua: beiral e0 -> e1 e o alto t0 -> t1 (iguais num triangulo) */
static void ci_slope(const CiRf *R, WoV e0, WoV e1, WoV t0, WoV t1) {
    const CiB *b = R->b; if (!R->fine) return;
    const double W = wo_len(wo_sub(e1, e0)); if (W < 0.5) return; const WoV u = wo_mul(wo_sub(e1, e0), 1 / W); WoV s = wo_sub(t0, e0); const double a0 = wo_dot(s, u); s = wo_sub(s, wo_mul(u, a0)); const double L = wo_len(s), a1 = wo_dot(wo_sub(t1, e0), u); if (L < 0.4) return; s = wo_mul(s, 1 / L); WoV n = wo_cross(u, s); if (n.y < 0) n = wo_mul(n, -1);
    if (b->rmat == WM_ZINC) {      /* telha metalica: frisos */
        wo_entity(); for (double x = 0.12; x < W; x += 0.42) { const double top = x < a0 ? L * x / a0 : x > a1 ? L * (W - x) / wo_max(1e-6, W - a1) : L; if (top < 0.3) continue; const WoV c = wo_add(e0, wo_add(wo_mul(u, x), wo_add(wo_mul(n, 0.012), wo_mul(s, top / 2)))); WoPart *q = wo_part(WP_BOX, 0, 0, 0, 0.018, 0.02, top / 2, WM_ZINC, WF_DECAL); q->c[0] = c.x; q->c[1] = c.y; q->c[2] = c.z; wo_axes(q, u, n, wo_cross(u, n)); }
        return;
    }
    if (b->rmat != WM_ROOFTILE && !(b->rtint && b->kind != CB_INDUSTRY)) return;
    const int m = ci_mesh("tiles", WM_WHITE, 1, 0, R->x, R->z), nc = (int)wo_max(1, floor(W / 0.215)); const double cw = W / nc; WoRng r = wo_rng(b->seed, 72 + (uint64_t)(int64_t)(e0.x * 8 + e0.z * 64));
    for (int c = 0; c < nc; c++) {
        const double x = (c + 0.5) * cw, top = x < a0 ? L * x / a0 : x > a1 ? L * (W - x) / wo_max(1e-6, W - a1) : L; const WoV p = wo_add(e0, wo_mul(u, x));
        const double st = R->fine > 1 ? 0.36 : 2.9;      /* longe: a onda da telha em pecas compridas */
        for (double q = -0.04; q < top - 0.05; q += st) { double k[3]; ci_clay(b, &r, k); const double hi = wo_min(top, q + st + 0.06); ci_arc(m, wo_add(p, wo_add(wo_mul(s, q), wo_mul(n, 0.024))), wo_add(p, wo_add(wo_mul(s, hi), wo_mul(n, 0.002))), u, n, cw, 0.062, k); }
    }
}
static void ci_eave(const CiRf *R, WoV a, WoV b, WoV in, double deep) {      /* testeira, calha com condutor e caibros aparentes. a b: borda de baixo do beiral; in: para a parede, seguindo a agua */
    const double L = wo_len(wo_sub(b, a)); if (!R->fine || L < 1) return; const WoV u = wo_mul(wo_sub(b, a), 1 / L); WoV o = wo_mul(in, -1); o.y = 0; o = wo_norm(o); wo_entity(); const int col = R->b->look == 1;
    wo_beam(WP_BOX, wo_add(a, wo_add(wo_mul(o, 0.014), wo_v(0, 0.02, 0))), wo_add(b, wo_add(wo_mul(o, 0.014), wo_v(0, 0.02, 0))), 0.012, col ? 0.05 : 0.085, col ? WM_DARKWOOD : WM_WHITE, WF_DECAL);
    if (!col && deep > 0.3) { const WoV k = wo_add(wo_mul(o, 0.095), wo_v(0, 0.055, 0)); WoPart *p = wo_beam(WP_CYL, wo_add(a, k), wo_add(b, k), 0.066, 0, WM_METAL, WF_DECAL); p->seg = 18; const WoV d0 = wo_add(wo_add(a, wo_mul(u, 0.35)), k), w = wo_add(d0, wo_mul(o, -deep - 0.02)); p = wo_beam(WP_CYL, d0, wo_v(w.x, w.y - 0.45, w.z), 0.035, 0, WM_METAL, WF_DECAL); p->seg = 14; const double gy = ci_inbox(w.x, w.z, 0) ? ci_top(w.x, w.z) : w.y - 1; if (gy < w.y - 1) { p = wo_beam(WP_CYL, wo_v(w.x, w.y - 0.44, w.z), wo_v(w.x, gy, w.z), 0.035, 0, WM_METAL, WF_DECAL); p->seg = 14; } }
    if (deep > 0.3) for (double x = 0.2; x < L - 0.1; x += col ? 0.42 : 0.6) { const WoV p = wo_add(wo_add(a, wo_mul(u, x)), wo_v(0, -0.045, 0)); wo_beam(WP_BOX, wo_add(p, wo_mul(in, 0.03)), wo_add(p, wo_mul(in, deep * 1.15)), 0.03, 0.045, WM_DARKWOOD, WF_DECAL); }
}
#define RP(x_, y_, z_) wo_at(R->f, x_, y_, z_)
/* perfil atraves da cumeeira, corrido ao longo dela (Z local): n pontos (x, h); e0 e1: beirais das duas pontas do perfil; g0 g1: beirais dos oitoes */
static void ci_extrude(const CiRf *R, const double (*p)[2], int n, double hl, double e0, double e1, double g0, double g1) {
    const double th = 0.1; double x[56], y[56]; const double re0 = e0, re1 = e1; const int smooth = n > 20; for (int i = 0; i < n; i++) { x[i] = p[i][0]; y[i] = p[i][1]; }
    for (int s = -1; s <= 1; s += 2) for (int i = 1; i + 1 < n; i++) { if (s > 0) ci_tri3(R->mf, RP(x[0], y[0], hl), RP(x[i + 1], y[i + 1], hl), RP(x[i], y[i], hl), R->fcol); else ci_tri3(R->mf, RP(x[0], y[0], -hl), RP(x[i], y[i], -hl), RP(x[i + 1], y[i + 1], -hl), R->fcol); }      /* oitoes */
    { const double l = hypot(x[1] - x[0], y[1] - y[0]), k = hypot(x[n - 1] - x[n - 2], y[n - 1] - y[n - 2]); x[0] -= (x[1] - x[0]) / l * e0; y[0] -= (y[1] - y[0]) / l * e0; x[n - 1] += (x[n - 1] - x[n - 2]) / k * e1; y[n - 1] += (y[n - 1] - y[n - 2]) / k * e1; }
    const double z0 = -hl - g0, z1 = hl + g1;
    for (int i = 0; i + 1 < n; i++) {
        const double a = x[i], b = x[i + 1], c = y[i], d = y[i + 1]; if (hypot(b - a, d - c) < 1e-4) continue;
        if (smooth) { WoV nr[2]; for (int e = 0; e < 2; e++) { const int j = i + e, p0 = j ? j - 1 : 0, p1 = j + 1 < n ? j + 1 : j; nr[e] = wo_norm(wo_sub(RP(-(y[p1] - y[p0]), x[p1] - x[p0], 0), RP(0, 0, 0))); } WoMesh *q = &g_sc.m[R->m]; const int v0 = wo_vtx(q, RP(a, c + th, z1), nr[0], R->col), v1 = wo_vtx(q, RP(b, d + th, z1), nr[1], R->col), v2 = wo_vtx(q, RP(b, d + th, z0), nr[1], R->col), v3 = wo_vtx(q, RP(a, c + th, z0), nr[0], R->col); wo_tri(q, v0, v1, v2); wo_tri(q, v0, v2, v3); }
        else ci_quad(R->m, RP(a, c + th, z1), RP(b, d + th, z1), RP(b, d + th, z0), RP(a, c + th, z0), R->col);
        if (!smooth && fabs(d - c) > 0.05 * (b - a) && b - a > 0.05) { if (d > c) ci_slope(R, RP(a, c + th, z0), RP(a, c + th, z1), RP(b, d + th, z0), RP(b, d + th, z1)); else ci_slope(R, RP(b, d + th, z1), RP(b, d + th, z0), RP(a, c + th, z1), RP(a, c + th, z0)); } ci_quad(R->m, RP(a, c, z0), RP(b, d, z0), RP(b, d, z1), RP(a, c, z1), R->col);
        ci_quad(R->m, RP(a, c, z1), RP(b, d, z1), RP(b, d + th, z1), RP(a, c + th, z1), R->col); ci_quad(R->m, RP(b, d, z0), RP(a, c, z0), RP(a, c + th, z0), RP(b, d + th, z0), R->col);
    }
    if (R->fine && !smooth) {
        if (y[1] > y[0]) ci_eave(R, RP(x[0], y[0], z0), RP(x[0], y[0], z1), wo_norm(wo_sub(RP(x[1], y[1], 0), RP(x[0], y[0], 0))), re0);
        if (y[n - 2] > y[n - 1]) ci_eave(R, RP(x[n - 1], y[n - 1], z1), RP(x[n - 1], y[n - 1], z0), wo_norm(wo_sub(RP(x[n - 2], y[n - 2], 0), RP(x[n - 1], y[n - 1], 0))), re1);
        if (R->b->rmat != WM_ZINC) for (int i = 1; i + 1 < n; i++) if (y[i] >= y[i - 1] && y[i] >= y[i + 1]) ci_ridge(R, RP(x[i], y[i] + th, z0), RP(x[i], y[i] + th, z1));
        for (int e = 0; e < 2; e++) for (int i = 0; i + 1 < n; i++) if ((e ? g1 : g0) > 0.1 && hypot(x[i + 1] - x[i], y[i + 1] - y[i]) > 0.1) { wo_entity(); wo_beam(WP_BOX, RP(x[i], y[i] + 0.03, e ? z1 + 0.012 : z0 - 0.012), RP(x[i + 1], y[i + 1] + 0.03, e ? z1 + 0.012 : z0 - 0.012), 0.012, 0.1, WM_WHITE, WF_DECAL); }      /* tabeira do oitao */
    }
    ci_quad(R->m, RP(x[0], y[0], z0), RP(x[0], y[0], z1), RP(x[0], y[0] + th, z1), RP(x[0], y[0] + th, z0), R->col); ci_quad(R->m, RP(x[n - 1], y[n - 1], z1), RP(x[n - 1], y[n - 1], z0), RP(x[n - 1], y[n - 1] + th, z0), RP(x[n - 1], y[n - 1] + th, z1), R->col);
}
static void ci_hip(const CiRf *R, double hx, double hz, double y, double rise, double ex, double ez, int point) {      /* quatro aguas; point: todas ate um vertice so */
    const double s = rise / wo_min(hx, hz), dy = wo_min(ex, ez) * s, X = hx + ex, Z = hz + ez, th = 0.14, a = y - dy, r = point ? 0 : wo_max(0, hz - hx), rx = point ? 0 : wo_max(0, hx - hz), t = y + rise + th;
    const WoV p[4] = {RP(-X, a + th, Z), RP(X, a + th, Z), RP(X, a + th, -Z), RP(-X, a + th, -Z)}, q[4] = {RP(-X, a, Z), RP(X, a, Z), RP(X, a, -Z), RP(-X, a, -Z)}, u = RP(-rx, t, r), v = RP(rx, t, r), w = RP(rx, t, -r), o = RP(-rx, t, -r);
    ci_quad(R->m, p[0], p[1], v, u, R->col); ci_quad(R->m, p[1], p[2], w, v, R->col); ci_quad(R->m, p[2], p[3], o, w, R->col); ci_quad(R->m, p[3], p[0], u, o, R->col); ci_quad(R->m, q[3], q[2], q[1], q[0], R->col);
    for (int i = 0; i < 4; i++) ci_quad(R->m, q[i], q[(i + 1) % 4], p[(i + 1) % 4], p[i], R->col);
    if (!R->fine) return;
    const WoV T[4][2] = {{u, v}, {v, w}, {w, o}, {o, u}}, in[4] = {RP(0, 0, -1), RP(-1, 0, 0), RP(0, 0, 1), RP(1, 0, 0)}, z = RP(0, 0, 0);
    for (int i = 0; i < 4; i++) { ci_slope(R, p[i], p[(i + 1) % 4], T[i][0], T[i][1]); if (ex > 0.2) { WoV d = wo_sub(in[i], z); d.y = s; ci_eave(R, q[i], q[(i + 1) % 4], wo_norm(d), i & 1 ? ex : ez); } if (R->b->rmat != WM_ZINC) ci_ridge(R, p[i], T[i][0]); }
    if (R->b->rmat != WM_ZINC && wo_len(wo_sub(w, u)) > 0.3) ci_ridge(R, u, w);
}
static int ci_side_free(const CiB *b, double x, double z) { int who; const double d = ci_edge(x, z, &who); return !(d < 0 && who != b->bd); }
static void ci_flat(const CiB *b, int lod, int mr, const double *rc) {
    const CiPoly *q = b->q; int *ix; const int nt = ci_triangulate(q->p, q->rs, q->nr, &ix); const double y = b->floor + b->wall, h = ci_parapet(b), t = 0.14; const int mw = ci_mesh("walls", b->fmat, b->ftint, 1, b->cx, b->cz), mc = ci_mesh("roof", b->style == WY_MODERN ? WM_METAL : WM_CURB, 0, 1, b->cx, b->cz);
    for (int i = 0; i < nt; i++) { const CiPt a = q->p[ix[i * 3]], c = q->p[ix[i * 3 + 1]], e = q->p[ix[i * 3 + 2]]; ci_tri3(mr, wo_v(a.x, y, a.z), wo_v(e.x, y, e.z), wo_v(c.x, y, c.z), rc); if (b->minh > 0.1 || b->kind == CB_CARPORT) { const double yb = b->floor + (b->kind == CB_CARPORT ? b->wall - 0.35 : b->minh); ci_tri3(mw, wo_v(a.x, yb, a.z), wo_v(c.x, yb, c.z), wo_v(e.x, yb, e.z), b->ftint ? b->fcol : NULL); } }
    wo_free(ix); if (h <= 0) return;
    for (int k = 0; k < q->nr; k++) { const int s = q->rs[k], n = q->rs[k + 1] - s; for (int i = 0; i < n; i++) {
        CiPt in[2]; for (int e = 0; e < 2; e++) { const CiPt o = q->p[s + (i + e + n - 1) % n], p = q->p[s + (i + e) % n], g = q->p[s + (i + e + 1) % n]; const double l0 = hypot(p.x - o.x, p.z - o.z), l1 = hypot(g.x - p.x, g.z - p.z); double nx = (p.z - o.z) / l0 + (g.z - p.z) / l1, nz = -(p.x - o.x) / l0 - (g.x - p.x) / l1; const double m = hypot(nx, nz), c = wo_max(m / 2, 0.4); if (m < 1e-6) { in[e] = p; continue; } in[e] = (CiPt){p.x - nx / m * t / c, p.z - nz / m * t / c}; }
        const CiPt a = q->p[s + i], c = q->p[s + (i + 1) % n]; const double *fc = b->ftint ? b->fcol : NULL;
        if (lod > 1 && b->kind != CB_SHED) { const double l = hypot(c.x - a.x, c.z - a.z), ux = (c.x - a.x) / l, uz = (c.z - a.z) / l; wo_entity(); wo_beam(WP_BOX, wo_v(a.x - uz * t / 2 - ux * 0.04, y + h + 0.03, a.z + ux * t / 2 - uz * 0.04), wo_v(c.x - uz * t / 2 + ux * 0.04, y + h + 0.03, c.z + ux * t / 2 + uz * 0.04), t / 2 + 0.045, 0.03, b->style == WY_MODERN ? WM_METAL : WM_CURB, WF_DECAL); }
        ci_quad(mw, wo_v(in[0].x, y, in[0].z), wo_v(in[1].x, y, in[1].z), wo_v(in[1].x, y + h, in[1].z), wo_v(in[0].x, y + h, in[0].z), fc); ci_quad(mc, wo_v(a.x, y + h, a.z), wo_v(in[0].x, y + h, in[0].z), wo_v(in[1].x, y + h, in[1].z), wo_v(c.x, y + h, c.z), NULL);
    } }
    if (b->kind == CB_SHED || b->part || !lod) return;
    /* na laje: caixa d'agua, casa de maquinas, condensadoras, no ponto mais longe das bordas */
    double bx = b->cx, bz = b->cz, bd = 1e9; for (int i = 0; i < 81; i++) { const double x = wo_lerp(q->x0, q->x1, (i % 9 + 0.5) / 9), z = wo_lerp(q->z0, q->z1, (i / 9 + 0.5) / 9), d = ci_sdf(q, x, z); if (d < bd) { bd = d; bx = x; bz = z; } }
    if (bd > -1.7) return;
    const WoF o = wo_enter(bx, y, bz, atan2(b->box.ux, b->box.uz)); wo_entity();
    if (b->levels > 3 && bd < -2.6) { wo_b(-1.8, 1.8, 0, 2.5, -1.6, 1.6, b->fmat == WM_BRICK ? WM_BRICK : WM_PLASTER, WO_S); wo_b(-1.95, 1.95, 2.5, 2.62, -1.75, 1.75, WM_CONCRETE, WO_S); if (g_region->tank && b->levels < 6) wo_cyl(0, 0, 2.62, 4.1, 0.95, 1.08, 16, WM_PLASTICB, WO_S); else if (b->levels > 5) { wo_b(-1.3, 1.1, 2.62, 4.4, -1.2, 1.2, WM_PLASTER, WO_S); wo_b(-1.4, 1.2, 4.4, 4.5, -1.3, 1.3, WM_CONCRETE, WO_S); } }      /* predio alto: o reservatorio fica dentro da alvenaria */
    else if (g_region->tank) { wo_b(-0.8, 0.8, 0, 0.55, -0.8, 0.8, WM_CONCRETE, WO_S); wo_cyl(0, 0, 0.55, 1.65, 0.62, 1.1, 14, WM_PLASTICB, WO_S); wo_cyl(0, 0, 1.65, 1.78, 0.7, 0.6, 14, WM_PLASTICB, WO_S); }
    if (bd < -4) for (int i = 0; i < 3; i++) { wo_b(2.6, 3.4, 0.1, 0.8, -1.7 + i * 1.2, -0.9 + i * 1.2, WM_WHITE, WO_S); wo_b(2.7, 3.3, 0, 0.1, -1.6 + i * 1.2, -1.0 + i * 1.2, WM_METAL, WO_S); }
    wo_leave(o);
}
static void ci_roof(const CiB *b, int lod) {
    const CiPoly *q = b->q; const int mr = ci_mesh("roof", b->rmat, b->rtint, 1, b->cx, b->cz), mw = ci_mesh("walls", b->fmat, b->ftint, 1, b->cx, b->cz); const double *rc = b->rtint ? b->rcol : NULL, *fc = b->ftint ? b->fcol : NULL, top = b->floor + b->wall;
    g_cb.flat += b->shape == CR_FLAT; if (b->shape == CR_FLAT) { ci_flat(b, lod, mr, rc); return; }
    if (b->shape == CR_PYRAMID || b->shape == CR_DOME) {
        const int n = q->rs[1]; const CiRf R = {g_wo_id, mr, mw, rc, fc, b->cx, b->cz, b, lod > 1 ? 1 + g_cb.close : 0};
        if (b->shape == CR_PYRAMID) { const WoV t = wo_v(b->cx, top + b->rise, b->cz); for (int i = 0; i < n; i++) { const CiPt a = q->p[i], c = q->p[(i + 1) % n]; const double k = 1.06; const WoV e0 = wo_v(b->cx + (c.x - b->cx) * k, top - 0.02, b->cz + (c.z - b->cz) * k), e1 = wo_v(b->cx + (a.x - b->cx) * k, top - 0.02, b->cz + (a.z - b->cz) * k); ci_tri3(mr, e0, e1, t, rc); ci_tri3(mr, e1, e0, wo_v(b->cx, top - 0.02, b->cz), rc); ci_slope(&R, e0, e1, t, t); if (R.fine && n < 9 && b->rmat != WM_ZINC) ci_ridge(&R, e0, t); } }
        else {      /* cupula: 96 gomos por 24 aneis, normais lisas; a planta passa do contorno a um circulo enquanto sobe */
            enum { N = 96, K = 24 }; double ra[N], mean = 0, dev = 0; for (int i = 0; i < N; i++) { const double c = cos(6.283185307179586 * i / N), s = sin(6.283185307179586 * i / N); ra[i] = 0.1; for (int j = 0; j < n; j++) { const CiPt a = q->p[j], d = q->p[(j + 1) % n]; const double ax = a.x - b->cx, az = a.z - b->cz, dx = d.x - a.x, dz = d.z - a.z, D = c * dz - s * dx; if (fabs(D) < 1e-9) continue; const double t = (ax * dz - az * dx) / D, w = (ax * s - az * c) / D; if (t > ra[i] && w >= -1e-6 && w <= 1 + 1e-6) ra[i] = t; } mean += ra[i] / N; } for (int i = 0; i < N; i++) dev = wo_max(dev, fabs(ra[i] / mean - 1));
            WoMesh *m = &g_sc.m[mr]; int id[2][N + 1];
            for (int k = 0; k <= K; k++) { const double a = 1.5707963267948966 * k / K, sn = sin(a), cs = wo_max(1e-3, cos(a)); for (int i = 0; i <= N; i++) { const int j = i % N; const double r0 = dev < 0.12 ? wo_lerp(ra[j], mean, wo_smooth(0, 0.5, sn)) : ra[j], c = cos(6.283185307179586 * j / N), s = sin(6.283185307179586 * j / N); id[1][i] = wo_vtx(m, wo_v(b->cx + c * r0 * cs * 1.015, top + sn * b->rise, b->cz + s * r0 * cs * 1.015), wo_norm(wo_v(c * cs / mean, sn / b->rise, s * cs / mean)), rc); }
                if (k) for (int i = 0; i < N; i++) { wo_tri(m, id[0][i + 1], id[0][i], id[1][i]); if (k < K) wo_tri(m, id[0][i + 1], id[1][i], id[1][i + 1]); }
                memcpy(id[0], id[1], sizeof id[0]); }
            if (lod > 1) { wo_entity(); const WoF o = wo_enter(b->cx, top + b->rise, b->cz, 0); const double u = wo_min(1, mean / 5); wo_cyl(0, 0, -0.1, 0.18 * u, 0.6 * u, 0.9, 32, WM_CURB, WF_DECAL); wo_cyl(0, 0, 0.18 * u, 0.9 * u, 0.32 * u, 1, 32, WM_CURB, WF_DECAL); wo_cyl(0, 0, 0.9 * u, 1.3 * u, 0.42 * u, 0.05, 32, b->rmat, WF_DECAL); wo_leave(o); }      /* lanternim */
        }
        if (b->minh > 0.1) { int *ix; const int nt = ci_triangulate(q->p, q->rs, q->nr, &ix); for (int i = 0; i < nt; i++) { const CiPt a = q->p[ix[i * 3]], c = q->p[ix[i * 3 + 1]], e = q->p[ix[i * 3 + 2]]; const double y = b->floor + b->minh; ci_tri3(mw, wo_v(a.x, y, a.z), wo_v(c.x, y, c.z), wo_v(e.x, y, e.z), fc); } wo_free(ix); }
        return;
    }
    if (!b->nr) {      /* contorno torto: aguas de altura rise (1 - |v| / hv) recortadas nele */
        int *ix; const int nt = ci_triangulate(q->p, q->rs, q->nr, &ix); const int sk = b->shape == CR_SKILLION; const CiBox *B = &b->box;
#define VV(p) (-((p).x - B->x) * B->uz + ((p).z - B->z) * B->ux)
#define HH(v) (top + b->rise * (sk ? 0.5 * (1 + (v) / B->hv) : 1 - fabs(v) / B->hv))
        for (int i = 0; i < nt; i++) {
            CiFp all = {3, {0, 1, 0}, {0, 0, 1}}, h[2]; CiPt p[3]; double v[3], x[3], z[3]; for (int k = 0; k < 3; k++) { p[k] = q->p[ix[i * 3 + k]]; v[k] = VV(p[k]); x[k] = p[k].x; z[k] = p[k].z; }
            if (sk) { h[0] = all; h[1].n = 0; } else ci_split(&all, v, 0, &h[0], &h[1]);
            for (int e = 0; e < 2; e++) for (int k = 2; k < h[e].n; k++) { const int w[3] = {0, k, k - 1}; WoV o[3]; for (int c = 0; c < 3; c++) o[c] = wo_v(ci_fv(&h[e], w[c], x), HH(ci_fv(&h[e], w[c], v)) + 0.03, ci_fv(&h[e], w[c], z)); ci_tri3(mr, o[0], o[1], o[2], rc); }
        }
        for (int k = 0; k < q->nr; k++) for (int i = q->rs[k], e = q->rs[k + 1]; i < e; i++) {      /* a parede sobe ate o telhado */
            const CiPt a = q->p[i], c = q->p[i + 1 < e ? i + 1 : q->rs[k]]; const double va = VV(a), vc = VV(c); CiPt m[3] = {a, c, c}; int n = 2; if (!sk && va * vc < -1e-6) { const double t = va / (va - vc); m[1] = (CiPt){wo_lerp(a.x, c.x, t), wo_lerp(a.z, c.z, t)}; m[2] = c; n = 3; }
            for (int j = 0; j + 1 < n; j++) { const WoV u0 = wo_v(m[j + 1].x, top, m[j + 1].z), u1 = wo_v(m[j].x, top, m[j].z); const double h1 = HH(VV(m[j + 1])) + 0.03 - top, h0 = HH(VV(m[j])) + 0.03 - top; ci_quad(mw, u0, u1, wo_add(u1, wo_v(0, h0, 0)), wo_add(u0, wo_v(0, h1, 0)), fc); }
        }
        wo_free(ix); return;
#undef VV
#undef HH
    }
    const int across = ci_is(q->t0, q->nt, "roof:orientation", "across");
    for (int i = 0; i < b->nr; i++) {
        const double *r = b->rect[i]; double hu = (r[1] - r[0]) / 2, hv = (r[3] - r[2]) / 2; const double cu = (r[0] + r[1]) / 2, cv = (r[2] + r[3]) / 2, x = b->box.x + cu * b->box.ux - cv * b->box.uz, z = b->box.z + cu * b->box.uz + cv * b->box.ux; double ux = b->box.ux, uz = b->box.uz;
        if ((hv > hu) != (across && b->nr == 1)) { const double t = hu; hu = hv; hv = t; const double k = ux; ux = -uz; uz = k; }      /* a cumeeira segue o lado comprido */
        CiRf R = {wo_frame(g_wo_id, x, top, z, atan2(ux, uz)), mr, mw, rc, fc, b->cx, b->cz, b, lod > 1 ? 1 + g_cb.close : 0}; const double rise = b->nr == 1 ? b->rise : b->rise * wo_min(1, hv / wo_min(b->box.hv, 6)), ev0 = b->kind == CB_INDUSTRY ? 0.25 : 0.5; double ev[4];      /* beiral: -X, +X, -Z, +Z; nenhum onde a vizinha encosta */
        for (int s = 0; s < 4; s++) { int ok = 1; for (int k = -1; k <= 1; k++) { const WoV p = s < 2 ? wo_at(R.f, (s ? 1 : -1) * (hv + 0.55), 0, k * hu * 0.8) : wo_at(R.f, k * hv * 0.8, 0, (s == 3 ? 1 : -1) * (hu + 0.55)); ok &= ci_side_free(b, p.x, p.z); } ev[s] = ok ? ev0 : 0.02; }
        double p[56][2]; int n = 0;
#define PT(a, c) (p[n][0] = (a) * hv, p[n++][1] = (c) * rise)
        switch (b->shape) {
            case CR_HIPPED: ci_hip(&R, hv, hu, 0, rise, wo_min(ev[0], ev[1]), wo_min(ev[2], ev[3]), 0); continue;
            case CR_MANSARD: { const double in = wo_min(0.9, hv * 0.3), h = rise * 0.75; const CiRf *Q = &R; const double e = 0.12;
                for (int s = 0; s < 4; s++) { static const int c[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}}; const int *a = c[s], *d = c[(s + 1) % 4]; ci_quad(mr, wo_at(Q->f, a[0] * (hv + e), -0.02, a[1] * (hu + e)), wo_at(Q->f, d[0] * (hv + e), -0.02, d[1] * (hu + e)), wo_at(Q->f, d[0] * (hv - in), h, d[1] * (hu - in)), wo_at(Q->f, a[0] * (hv - in), h, a[1] * (hu - in)), rc); ci_slope(Q, wo_at(Q->f, a[0] * (hv + e), -0.02, a[1] * (hu + e)), wo_at(Q->f, d[0] * (hv + e), -0.02, d[1] * (hu + e)), wo_at(Q->f, a[0] * (hv - in), h, a[1] * (hu - in)), wo_at(Q->f, d[0] * (hv - in), h, d[1] * (hu - in))); }
                ci_hip(&R, hv - in, hu - in, h - 0.14, rise - h, 0.05, 0.05, 0); } continue;
            case CR_SKILLION: PT(-1, 0); PT(1, 1); for (int s = -1; s <= 1; s += 2) { if (s > 0) ci_tri3(mw, wo_at(R.f, -hv, 0, hu), wo_at(R.f, hv, 0, hu), wo_at(R.f, hv, rise, hu), fc); else ci_tri3(mw, wo_at(R.f, hv, 0, -hu), wo_at(R.f, -hv, 0, -hu), wo_at(R.f, hv, rise, -hu), fc); } ci_quad(mw, wo_at(R.f, hv, 0, hu), wo_at(R.f, hv, 0, -hu), wo_at(R.f, hv, rise, -hu), wo_at(R.f, hv, rise, hu), fc); break;
            case CR_ROUND: for (int k = 0; k <= 48; k++) PT(-cos(3.14159265 * k / 48), sin(3.14159265 * k / 48)); break;
            case CR_GAMBREL: PT(-1, 0); PT(-0.62, 0.68); PT(0, 1); PT(0.62, 0.68); PT(1, 0); break;
            case CR_SALTBOX: PT(-1, 0); PT(0.35, 1); PT(1, 0.45); PT(1, 0); break;
            default: PT(-1, 0); PT(0, 1); PT(1, 0);
        }
#undef PT
        const int saltbox = b->shape == CR_SALTBOX; ci_extrude(&R, (const double (*)[2])p, n, hu, saltbox || b->shape == CR_ROUND ? 0.02 : ev[0], saltbox || b->shape == CR_ROUND ? 0.02 : ev[1], ev[2], ev[3]);
    }
}
