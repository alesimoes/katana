/* ---------- body/city_roof.c: telhados por tipo ----------
 * Contorno de cantos retos: um telhado por retangulo, e os de um L se cruzam como na obra. Contorno torto: duas aguas recortadas nele.
 * Perto, as telhas uma a uma sao as de world_facade.c (wo_tiles), que pousam nas mesmas aguas. */
static double ci_parapet(const CiB *b) { return b->shape != CR_FLAT || b->kind == CB_CARPORT ? 0 : b->kind == CB_SHED ? 0.12 : b->kind == CB_HOUSE ? 0.5 : 0.9; }
typedef struct { WoF f; int m, mf; const double *col, *fcol; double x, z; } CiRf;
#define RP(x_, y_, z_) wo_at(R->f, x_, y_, z_)
/* perfil atraves da cumeeira, corrido ao longo dela (Z local): n pontos (x, h); e0 e1: beirais das duas pontas do perfil; g0 g1: beirais dos oitoes */
static void ci_extrude(const CiRf *R, const double (*p)[2], int n, double hl, double e0, double e1, double g0, double g1) {
    const double th = 0.1; double x[12], y[12]; for (int i = 0; i < n; i++) { x[i] = p[i][0]; y[i] = p[i][1]; }
    for (int s = -1; s <= 1; s += 2) for (int i = 1; i + 1 < n; i++) { if (s > 0) ci_tri3(R->mf, RP(x[0], y[0], hl), RP(x[i + 1], y[i + 1], hl), RP(x[i], y[i], hl), R->fcol); else ci_tri3(R->mf, RP(x[0], y[0], -hl), RP(x[i], y[i], -hl), RP(x[i + 1], y[i + 1], -hl), R->fcol); }      /* oitoes */
    { const double l = hypot(x[1] - x[0], y[1] - y[0]), k = hypot(x[n - 1] - x[n - 2], y[n - 1] - y[n - 2]); x[0] -= (x[1] - x[0]) / l * e0; y[0] -= (y[1] - y[0]) / l * e0; x[n - 1] += (x[n - 1] - x[n - 2]) / k * e1; y[n - 1] += (y[n - 1] - y[n - 2]) / k * e1; }
    const double z0 = -hl - g0, z1 = hl + g1;
    for (int i = 0; i + 1 < n; i++) {
        const double a = x[i], b = x[i + 1], c = y[i], d = y[i + 1]; if (hypot(b - a, d - c) < 1e-4) continue;
        ci_quad(R->m, RP(a, c + th, z1), RP(b, d + th, z1), RP(b, d + th, z0), RP(a, c + th, z0), R->col); ci_quad(R->m, RP(a, c, z0), RP(b, d, z0), RP(b, d, z1), RP(a, c, z1), R->col);
        ci_quad(R->m, RP(a, c, z1), RP(b, d, z1), RP(b, d + th, z1), RP(a, c + th, z1), R->col); ci_quad(R->m, RP(b, d, z0), RP(a, c, z0), RP(a, c + th, z0), RP(b, d + th, z0), R->col);
    }
    ci_quad(R->m, RP(x[0], y[0], z0), RP(x[0], y[0], z1), RP(x[0], y[0] + th, z1), RP(x[0], y[0] + th, z0), R->col); ci_quad(R->m, RP(x[n - 1], y[n - 1], z1), RP(x[n - 1], y[n - 1], z0), RP(x[n - 1], y[n - 1] + th, z0), RP(x[n - 1], y[n - 1] + th, z1), R->col);
}
static void ci_hip(const CiRf *R, double hx, double hz, double y, double rise, double ex, double ez, int point) {      /* quatro aguas; point: todas ate um vertice so */
    const double s = rise / wo_min(hx, hz), dy = wo_min(ex, ez) * s, X = hx + ex, Z = hz + ez, th = 0.14, a = y - dy, r = point ? 0 : wo_max(0, hz - hx), rx = point ? 0 : wo_max(0, hx - hz), t = y + rise + th;
    const WoV p[4] = {RP(-X, a + th, Z), RP(X, a + th, Z), RP(X, a + th, -Z), RP(-X, a + th, -Z)}, q[4] = {RP(-X, a, Z), RP(X, a, Z), RP(X, a, -Z), RP(-X, a, -Z)}, u = RP(-rx, t, r), v = RP(rx, t, r), w = RP(rx, t, -r), o = RP(-rx, t, -r);
    ci_quad(R->m, p[0], p[1], v, u, R->col); ci_quad(R->m, p[1], p[2], w, v, R->col); ci_quad(R->m, p[2], p[3], o, w, R->col); ci_quad(R->m, p[3], p[0], u, o, R->col); ci_quad(R->m, q[3], q[2], q[1], q[0], R->col);
    for (int i = 0; i < 4; i++) ci_quad(R->m, q[i], q[(i + 1) % 4], p[(i + 1) % 4], p[i], R->col);
}
static int ci_side_free(const CiB *b, double x, double z) { int who; const double d = ci_edge(x, z, &who); return !(d < 0 && who != b->bd); }
static void ci_flat(const CiB *b, int lod, int mr, const double *rc) {
    const CiPoly *q = b->q; int *ix; const int nt = ci_triangulate(q->p, q->rs, q->nr, &ix); const double y = b->floor + b->wall, h = ci_parapet(b), t = 0.14; const int mw = ci_mesh("walls", b->fmat, b->ftint, 1, b->cx, b->cz), mc = ci_mesh("roof", b->style == WY_MODERN ? WM_METAL : WM_CURB, 0, 1, b->cx, b->cz);
    for (int i = 0; i < nt; i++) { const CiPt a = q->p[ix[i * 3]], c = q->p[ix[i * 3 + 1]], e = q->p[ix[i * 3 + 2]]; ci_tri3(mr, wo_v(a.x, y, a.z), wo_v(e.x, y, e.z), wo_v(c.x, y, c.z), rc); if (b->minh > 0.1 || b->kind == CB_CARPORT) { const double yb = b->floor + (b->kind == CB_CARPORT ? b->wall - 0.35 : b->minh); ci_tri3(mw, wo_v(a.x, yb, a.z), wo_v(c.x, yb, c.z), wo_v(e.x, yb, e.z), b->ftint ? b->fcol : NULL); } }
    wo_free(ix); if (h <= 0) return;
    for (int k = 0; k < q->nr; k++) { const int s = q->rs[k], n = q->rs[k + 1] - s; for (int i = 0; i < n; i++) {
        CiPt in[2]; for (int e = 0; e < 2; e++) { const CiPt o = q->p[s + (i + e + n - 1) % n], p = q->p[s + (i + e) % n], g = q->p[s + (i + e + 1) % n]; const double l0 = hypot(p.x - o.x, p.z - o.z), l1 = hypot(g.x - p.x, g.z - p.z); double nx = (p.z - o.z) / l0 + (g.z - p.z) / l1, nz = -(p.x - o.x) / l0 - (g.x - p.x) / l1; const double m = hypot(nx, nz), c = wo_max(m / 2, 0.4); if (m < 1e-6) { in[e] = p; continue; } in[e] = (CiPt){p.x - nx / m * t / c, p.z - nz / m * t / c}; }
        const CiPt a = q->p[s + i], c = q->p[s + (i + 1) % n]; const double *fc = b->ftint ? b->fcol : NULL;
        ci_quad(mw, wo_v(in[0].x, y, in[0].z), wo_v(in[1].x, y, in[1].z), wo_v(in[1].x, y + h, in[1].z), wo_v(in[0].x, y + h, in[0].z), fc); ci_quad(mc, wo_v(a.x, y + h, a.z), wo_v(in[0].x, y + h, in[0].z), wo_v(in[1].x, y + h, in[1].z), wo_v(c.x, y + h, c.z), NULL);
    } }
    if (b->kind == CB_SHED || b->part || !lod) return;
    /* na laje: caixa d'agua, casa de maquinas, condensadoras, no ponto mais longe das bordas */
    double bx = b->cx, bz = b->cz, bd = 1e9; for (int i = 0; i < 81; i++) { const double x = wo_lerp(q->x0, q->x1, (i % 9 + 0.5) / 9), z = wo_lerp(q->z0, q->z1, (i / 9 + 0.5) / 9), d = ci_sdf(q, x, z); if (d < bd) { bd = d; bx = x; bz = z; } }
    if (bd > -1.7) return;
    const WoF o = wo_enter(bx, y, bz, atan2(b->box.ux, b->box.uz)); wo_entity();
    if (b->levels > 3 && bd < -2.6) { wo_b(-1.8, 1.8, 0, 2.5, -1.6, 1.6, b->fmat == WM_BRICK ? WM_BRICK : WM_PLASTER, WO_S); wo_b(-1.95, 1.95, 2.5, 2.62, -1.75, 1.75, WM_CONCRETE, WO_S); wo_cyl(0, 0, 2.62, 4.1, 0.95, 1.08, 16, WM_PLASTICB, WO_S); }
    else { wo_b(-0.8, 0.8, 0, 0.55, -0.8, 0.8, WM_CONCRETE, WO_S); wo_cyl(0, 0, 0.55, 1.65, 0.62, 1.1, 14, WM_PLASTICB, WO_S); wo_cyl(0, 0, 1.65, 1.78, 0.7, 0.6, 14, WM_PLASTICB, WO_S); }
    if (bd < -4) for (int i = 0; i < 3; i++) { wo_b(2.6, 3.4, 0.1, 0.8, -1.7 + i * 1.2, -0.9 + i * 1.2, WM_WHITE, WO_S); wo_b(2.7, 3.3, 0, 0.1, -1.6 + i * 1.2, -1.0 + i * 1.2, WM_METAL, WO_S); }
    wo_leave(o);
}
static void ci_roof(const CiB *b, int lod) {
    const CiPoly *q = b->q; const int mr = ci_mesh("roof", b->rmat, b->rtint, 1, b->cx, b->cz), mw = ci_mesh("walls", b->fmat, b->ftint, 1, b->cx, b->cz); const double *rc = b->rtint ? b->rcol : NULL, *fc = b->ftint ? b->fcol : NULL, top = b->floor + b->wall;
    g_cb.flat += b->shape == CR_FLAT; if (b->shape == CR_FLAT) { ci_flat(b, lod, mr, rc); return; }
    if (b->shape == CR_PYRAMID || b->shape == CR_DOME) {      /* o contorno encolhe ate o vertice */
        const int n = q->rs[1], K = b->shape == CR_DOME ? 8 : 1; for (int k = 0; k < K; k++) { const double a0 = 1.5707963 * k / K, a1 = 1.5707963 * (k + 1) / K, s0 = K > 1 ? cos(a0) : 1.04, s1 = K > 1 ? wo_max(0, cos(a1)) : 0, y0 = top + (K > 1 ? sin(a0) * b->rise : -0.02), y1 = top + (K > 1 ? sin(a1) : 1) * b->rise;
            for (int i = 0; i < n; i++) { const CiPt a = q->p[i], c = q->p[(i + 1) % n];
#define SC(p, s, y) wo_v(b->cx + (p.x - b->cx) * (s), y, b->cz + (p.z - b->cz) * (s))
                if (s1 < 1e-6) ci_tri3(mr, SC(c, s0, y0), SC(a, s0, y0), wo_v(b->cx, y1, b->cz), rc); else ci_quad(mr, SC(c, s0, y0), SC(a, s0, y0), SC(a, s1, y1), SC(c, s1, y1), rc);
#undef SC
            } }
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
        CiRf R = {wo_frame(g_wo_id, x, top, z, atan2(ux, uz)), mr, mw, rc, fc, b->cx, b->cz}; const double rise = b->nr == 1 ? b->rise : b->rise * wo_min(1, hv / wo_min(b->box.hv, 6)), ev0 = b->kind == CB_INDUSTRY ? 0.25 : 0.5; double ev[4];      /* beiral: -X, +X, -Z, +Z; nenhum onde a vizinha encosta */
        for (int s = 0; s < 4; s++) { int ok = 1; for (int k = -1; k <= 1; k++) { const WoV p = s < 2 ? wo_at(R.f, (s ? 1 : -1) * (hv + 0.55), 0, k * hu * 0.8) : wo_at(R.f, k * hv * 0.8, 0, (s == 3 ? 1 : -1) * (hu + 0.55)); ok &= ci_side_free(b, p.x, p.z); } ev[s] = ok ? ev0 : 0.02; }
        double p[12][2]; int n = 0;
#define PT(a, c) (p[n][0] = (a) * hv, p[n++][1] = (c) * rise)
        switch (b->shape) {
            case CR_HIPPED: ci_hip(&R, hv, hu, 0, rise, wo_min(ev[0], ev[1]), wo_min(ev[2], ev[3]), 0); continue;
            case CR_MANSARD: { const double in = wo_min(0.9, hv * 0.3), h = rise * 0.75; const CiRf *Q = &R; const double e = 0.12;
                for (int s = 0; s < 4; s++) { static const int c[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}}; const int *a = c[s], *d = c[(s + 1) % 4]; ci_quad(mr, wo_at(Q->f, a[0] * (hv + e), -0.02, a[1] * (hu + e)), wo_at(Q->f, d[0] * (hv + e), -0.02, d[1] * (hu + e)), wo_at(Q->f, d[0] * (hv - in), h, d[1] * (hu - in)), wo_at(Q->f, a[0] * (hv - in), h, a[1] * (hu - in)), rc); }
                ci_hip(&R, hv - in, hu - in, h - 0.14, rise - h, 0.05, 0.05, 0); } continue;
            case CR_SKILLION: PT(-1, 0); PT(1, 1); for (int s = -1; s <= 1; s += 2) { if (s > 0) ci_tri3(mw, wo_at(R.f, -hv, 0, hu), wo_at(R.f, hv, 0, hu), wo_at(R.f, hv, rise, hu), fc); else ci_tri3(mw, wo_at(R.f, hv, 0, -hu), wo_at(R.f, -hv, 0, -hu), wo_at(R.f, hv, rise, -hu), fc); } ci_quad(mw, wo_at(R.f, hv, 0, hu), wo_at(R.f, hv, 0, -hu), wo_at(R.f, hv, rise, -hu), wo_at(R.f, hv, rise, hu), fc); break;
            case CR_ROUND: for (int k = 0; k <= 10; k++) PT(-cos(3.14159265 * k / 10), sin(3.14159265 * k / 10)); break;
            case CR_GAMBREL: PT(-1, 0); PT(-0.62, 0.68); PT(0, 1); PT(0.62, 0.68); PT(1, 0); break;
            case CR_SALTBOX: PT(-1, 0); PT(0.35, 1); PT(1, 0.45); PT(1, 0); break;
            default: PT(-1, 0); PT(0, 1); PT(1, 0);
        }
#undef PT
        const int saltbox = b->shape == CR_SALTBOX; ci_extrude(&R, (const double (*)[2])p, n, hu, saltbox || b->shape == CR_ROUND ? 0.02 : ev[0], saltbox || b->shape == CR_ROUND ? 0.02 : ev[1], ev[2], ev[3]);
        if (lod > 1 && b->shape == CR_GABLED && b->nr == 1 && b->rmat == WM_ROOFTILE && fabs(rise - hv * 0.36) < 0.02 && ev[0] + ev[1] + ev[2] + ev[3] > 1.9 && hu < 14 && hu >= hv) {
            WoPlan P; memset(&P, 0, sizeof P); P.W = 2 * hv; P.D = 2 * hu; P.storeys = 0; P.H = 0; P.facade = b->fmat; WoRng q2 = wo_rng(b->seed, 70); const WoF o = g_sc.f; g_sc.f = R.f; g_wo_style = b->style; wo_tiles(&P, &q2); g_wo_style = 0; g_sc.f = o; }
    }
}
