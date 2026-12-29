/* ---------- body/world_rural.c: paisagem rural: estrada sobre o relevo, ponte, sede da fazenda, lavouras, cercas ---------- */
typedef struct { double x, z, y, s; int bridge; } WoRd;
static WoRd *g_rd; static int g_nrd;
static WoF g_yard; static double g_yard_hx, g_yard_hz;      /* patio ja nivelado: o corte das estradas nao entra nele */
#define WO_RW 2.5      /* meia largura da estrada de terra: 5 m para dois veiculos leves devagar */

static double wo_road_near(double x, double z, double *y) {
    double best = 1e18;
    for (int i = 0; i + 1 < g_nrd; i++) {
        const WoRd *a = &g_rd[i], *b = a + 1; const double dx = b->x - a->x, dz = b->z - a->z, l2 = dx * dx + dz * dz, t = l2 > 0 ? wo_clamp(((x - a->x) * dx + (z - a->z) * dz) / l2, 0, 1) : 0, d = hypot(a->x + dx * t - x, a->z + dz * t - z);
        if (d < best) { best = d; if (y) *y = wo_lerp(a->y, b->y, t); }
    }
    return best;
}
/* tracado de menor custo entre duas bordas (Dijkstra numa malha grossa): subir custa caro, andar junto da agua tambem, entao a travessia sai curta */
static void wo_road_path(double X, double Z, int side) {      /* side: a estrada passa por esse lado da cena, e o outro fica para o patio */
    const int n = 41, N = n * n; const double dx = X / (n - 1), dz = Z / (n - 1); double *c = wo_alloc((size_t)N * sizeof *c); int *from = wo_alloc((size_t)N * sizeof *from); char *done = wo_alloc((size_t)N);
#define PX(i) (-X / 2 + ((i) % n) * dx)
#define PZ(i) (-Z / 2 + ((i) / n) * dz)
    int s = -1, e = -1; double bs = 1e18, be = 1e18;
    for (int i = 4; i < n - 4; i++) { if (PX(i) * side < 0.08 * X || PX(i) * side > 0.34 * X) continue; const double a = wo_slope(PX(i), Z / 2 - 2) + fabs(PX(i)) / X * 0.2, b = wo_slope(PX(i), -Z / 2 + 2) + fabs(PX(i)) / X * 0.2; if (a < bs) { bs = a; s = (n - 1) * n + i; } if (b < be) { be = b; e = i; } }
    for (int i = 0; i < N; i++) { c[i] = 1e18; from[i] = -1; }
    c[s] = 0;
    for (;;) {
        int u = -1; for (int i = 0; i < N; i++) if (!done[i] && c[i] < 1e17 && (u < 0 || c[i] < c[u])) u = i;
        if (u < 0 || u == e) break;
        done[u] = 1;
        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
            const int x = u % n + a, z = u / n + b; if ((!a && !b) || x < 2 || x > n - 3 || z < 0 || z >= n) continue;
            const int v = z * n + x; const double L = hypot(a * dx, b * dz), g = fabs(wo_h(PX(v), PZ(v)) - wo_h(PX(u), PZ(u))) / L, w = g_sc.nr ? wo_river_near(PX(v), PZ(v), NULL) : 99;
            const double k = c[u] + L * (1 + (g / 0.11) * (g / 0.11) + wo_max(0, 0.05 * X - PX(v) * side) * 0.12 + (w < 8 ? 9 : 0)); if (k < c[v]) { c[v] = k; from[v] = u; }
        }
    }
    int path[512], np = 0; for (int v = e; v >= 0 && np < 512; v = from[v]) path[np++] = v;
    for (int i = 0; i < np / 2; i++) { const int t = path[i]; path[i] = path[np - 1 - i]; path[np - 1 - i] = t; }
    /* suaviza e reparte em passos de 1,5 m */
    double *sx = wo_alloc((size_t)np * sizeof *sx), *sz = wo_alloc((size_t)np * sizeof *sz);
    for (int i = 0; i < np; i++) { const int R = (int)wo_min(6, wo_min(i, np - 1 - i)); double a = 0, b = 0, w = 0; for (int j = i - R; j <= i + R; j++) { const double q = R + 1 - abs(i - j); a += q * PX(path[j]); b += q * PZ(path[j]); w += q; } sx[i] = a / w; sz[i] = b / w; }
    g_rd = NULL; g_nrd = 0; double S = 0, nextS = 0;
    for (int i = 0; i + 1 < np; i++) { const double L = hypot(sx[i + 1] - sx[i], sz[i + 1] - sz[i]); while (nextS <= S + L) { const double t = (nextS - S) / L; WoRd *p = WO_PUSH(g_rd, g_nrd); p->x = wo_lerp(sx[i], sx[i + 1], t); p->z = wo_lerp(sz[i], sz[i + 1], t); p->s = nextS; p->bridge = 0; nextS += 1.5; } S += L; }
#undef PX
#undef PZ
}
/* greide: acompanha o terreno, passa por cima da agua em ponte plana e nunca excede a rampa maxima (so levantando aterro) */
static void wo_road_grade(int check_river) {
    const double cell = g_sc.ter.cell, g = WS(WS_ROAD_GRADE); double *y = wo_alloc((size_t)g_nrd * sizeof *y);
    for (int i = 0; i < g_nrd; i++) y[i] = wo_h(g_rd[i].x, g_rd[i].z);
    for (int i = 0; i < g_nrd; i++) { double a = 0; int k = 0; for (int j = i - 5; j <= i + 5; j++) if (j >= 0 && j < g_nrd) { a += y[j]; k++; } g_rd[i].y = a / k; }
    if (check_river && g_sc.nr) for (int i = 0; i < g_nrd;) {
        WoRiv q; const double lim = 1.2 + 1.3 * cell + (g_wo_uv ? 2.4 : 0); if (wo_river_near(g_rd[i].x, g_rd[i].z, &q) > lim) { i++; continue; }
        int a = i, b = i; double lv = q.level; while (b + 1 < g_nrd && wo_river_near(g_rd[b + 1].x, g_rd[b + 1].z, &q) <= lim) { b++; lv = wo_max(lv, q.level); }
        a = a > 0 ? a - 1 : 0; b = b < g_nrd - 1 ? b + 1 : b; const double top = wo_max(lv + 1.7, wo_max(g_rd[a].y, g_rd[b].y));
        for (int j = a; j <= b; j++) { const double t = (double)(j - a) / (b - a); g_rd[j].bridge = 1; g_rd[j].y = top; if (j > a && j < b) { g_rd[j].x = wo_lerp(g_rd[a].x, g_rd[b].x, t); g_rd[j].z = wo_lerp(g_rd[a].z, g_rd[b].z, t); } }
        i = b + 1;
    }
    for (int i = 1; i < g_nrd; i++) g_rd[i].y = wo_max(g_rd[i].y, g_rd[i - 1].y - g * hypot(g_rd[i].x - g_rd[i - 1].x, g_rd[i].z - g_rd[i - 1].z) * (g_rd[i].bridge && g_rd[i - 1].bridge ? 0 : 1));
    for (int i = g_nrd - 2; i >= 0; i--) g_rd[i].y = wo_max(g_rd[i].y, g_rd[i + 1].y - g * hypot(g_rd[i].x - g_rd[i + 1].x, g_rd[i].z - g_rd[i + 1].z) * (g_rd[i].bridge && g_rd[i + 1].bridge ? 0 : 1));
}
/* corta e aterra o relevo no corredor da estrada; sob a ponte so rebaixa o que alcancaria o tabuleiro */
static void wo_road_carve(double hw, double margin, const WoRd *skip, int nskip) {
    const WoTer *t = &g_sc.ter; const double in = hw + 1.45 * t->cell; const WoRd *own = g_rd; const int nown = g_nrd;
    for (int j = 0; j < t->nz; j++) for (int i = 0; i < t->nx; i++) {
        const double x = t->ox + i * t->cell, z = t->oz + j * t->cell; double y = 0; const double d = wo_road_near(x, z, &y); if (d > in + margin) continue;
        if (g_yard_hx > 0 && fabs(g_yard.c * (x - g_yard.x) - g_yard.s * (z - g_yard.z)) < g_yard_hx + 0.3 && fabs(g_yard.s * (x - g_yard.x) + g_yard.c * (z - g_yard.z)) < g_yard_hz + 0.3) continue;
        if (skip) { g_rd = (WoRd *)skip; g_nrd = nskip; const double o = wo_road_near(x, z, NULL); g_rd = (WoRd *)own; g_nrd = nown; if (o < WO_RW + 1.45 * t->cell) continue; }
        double *h = wo_node(i, j); const double wet = g_sc.nr ? wo_river_near(x, z, NULL) : 99;
        if (wet < 1.0 + 0.6 * t->cell) { if (d < in) *h = wo_min(*h, y - 0.75); continue; }
        *h = wo_lerp(y - 0.1, *h, wo_smooth(0, margin, d - in));
    }
}
static void wo_road_mesh(double hw, const char *name) {
    const int mi = g_sc.nm; wo_mesh(name, WM_DIRTROAD, 0, 1); int prev = -1;
    for (int i = 0; i < g_nrd; i++) {
        const int in = g_rd[i].bridge && i && i < g_nrd - 1 && g_rd[i - 1].bridge && g_rd[i + 1].bridge; if (in) { prev = -1; continue; }
        const WoRd *a = &g_rd[i ? i - 1 : 0], *b = &g_rd[i < g_nrd - 1 ? i + 1 : i], *p = &g_rd[i]; const WoV u = wo_norm(wo_v(b->x - a->x, b->y - a->y, b->z - a->z)), sd = wo_norm(wo_v(u.z, 0, -u.x)), n = wo_cross(u, sd); WoMesh *m = &g_sc.m[mi];
        const int v = wo_vtx(m, wo_v(p->x + sd.x * hw, p->y, p->z + sd.z * hw), n, NULL); wo_vtx(m, wo_v(p->x - sd.x * hw, p->y, p->z - sd.z * hw), n, NULL);
        if (prev >= 0) { wo_tri_up(m, prev, prev + 1, v); wo_tri_up(m, prev + 1, v + 1, v); }
        prev = v;
    }
}
static void wo_bridges(void) {
    for (int i = 0; i < g_nrd; i++) if (g_rd[i].bridge) {
        int b = i; while (b + 1 < g_nrd && g_rd[b + 1].bridge) b++;
        const WoRd *p = &g_rd[i], *q = &g_rd[b]; const double L = hypot(q->x - p->x, q->z - p->z), mx = (p->x + q->x) / 2, mz = (p->z + q->z) / 2; const WoF o = wo_enter(mx, p->y, mz, atan2(q->x - p->x, q->z - p->z)); const double h = L / 2; wo_entity();
        wo_b(-WO_RW - 0.3, WO_RW + 0.3, -0.5, 0, -h, h, WM_CONCRETE, WO_S | WF_FLOOR); for (int k = -1; k <= 1; k += 2) { wo_b(k * (WO_RW + 0.2) - 0.1, k * (WO_RW + 0.2) + 0.1, 0, WS(WS_GUARD_H), -h, h, WM_CONCRETE, WO_S); wo_b(-WO_RW - 0.3, WO_RW + 0.3, -2.6, -0.5, k * (h - 0.4) - 0.4, k * (h - 0.4) + 0.4, WM_CONCRETE, WO_S); }
        for (double z = -h + 7; L > 13 && z < h - 5; z += 7) { const WoV w = wo_at(g_sc.f, 0, 0, z); const double y = wo_h(w.x, w.z) - p->y - 0.6; for (int k = -1; k <= 1; k += 2) wo_cyl(k * 1.7, z, y, -0.5, 0.32, 1, 8, WM_CONCRETE, WO_S); }
        wo_leave(o); i = b;
    }
}
/* cerca de mourao e reguas entre dois pontos do referencial corrente, acompanhando o relevo se follow */
static void wo_fence(double x0, double z0, double x1, double z1, int follow, int rails) {
    const double L = hypot(x1 - x0, z1 - z0); const int n = (int)wo_max(1, ceil(L / 2.6)); WoV p = {0, 0, 0};
    for (int i = 0; i <= n; i++) {
        const double x = wo_lerp(x0, x1, (double)i / n), z = wo_lerp(z0, z1, (double)i / n); double y = 0; if (follow) { const WoV w = wo_at(g_sc.f, x, 0, z); y = wo_h(w.x, w.z) - g_sc.f.y; }
        wo_b(x - 0.06, x + 0.06, y - 0.35, y + 1.25, z - 0.06, z + 0.06, WM_WOOD, WO_S)->faces &= ~WQ_NY; const WoV q = wo_v(x, y, z);
        if (i) for (int k = 0; k < rails; k++) { const double h = 1.12 - 0.36 * k; wo_beam(WP_BOX, wo_v(p.x, p.y + h, p.z), wo_v(q.x, q.y + h, q.z), 0.018, 0.055, WM_WOOD, WO_S)->faces = WQ_ALL & ~(WQ_PZ | WQ_NZ); }
        p = q;
    }
}
static void wo_barn(WoRng *r) {      /* celeiro 9 x 13 m; portao de 3,2 x 3,3 m na frente */
    const double w = 9, d = 13, H = 4.15, t = 0.15; const int e = wo_entity(), p0 = g_sc.np; g_sc.buildings++;
    if (wo_has(WG_BARN)) { wo_b(-w / 2, w / 2, -0.3, 6.5, -d / 2, d / 2, WM_BARN, WO_S | WF_FOUND); wo_spot(WG_BARN, p0, w, 6.5, d, 1); return; }
    wo_spot(WG_BARN, p0, w, 6.5, d, -1);
    g_sc.enterable++; g_sc.storeys++;
    wo_b(-w / 2, w / 2, -0.3, 0, -d / 2, d / 2, WM_CONCRETE, WO_S | WF_FLOOR | WF_FOUND)->faces &= ~WQ_NY; WoOp op[3] = {{0, 3.2, 0, 3.3, WO_VOID}}, sd[3];
    wo_wall(0, d / 2 - t / 2, -w / 2, w / 2, t, H, 1, WM_BARN, op, 1); wo_wall(0, -d / 2 + t / 2, -w / 2, w / 2, t, H, -1, WM_BARN, NULL, 0);
    for (int k = -1; k <= 1; k += 2) { for (int i = 0; i < 3; i++) sd[i] = (WoOp){-4 + 4 * i, 1.0, 1.8, 2.8, WO_WIN}; wo_wall(1, k * (w / 2 - t / 2), -d / 2 + t, d / 2 - t, t, H, k, WM_BARN, sd, 3); }
    { const double y = H - WO_SLAB, half = w / 2, rise = 2.6, a = atan2(rise, half), th = 0.05, L = (half / cos(a) + 0.4) / 2; wo_slab(-w / 2, w / 2, -d / 2, d / 2, y + 0.1, 0.1, NULL, 0, WM_WOOD, WM_WOOD, -1, 0); wo_part(WP_GABLE, 0, y + 0.1 + rise / 2, 0, half, rise / 2, d / 2, WM_BARN, WO_S)->faces &= ~WQ_NY;
      for (int k = -1; k <= 1; k += 2) { WoPart *p = wo_part(WP_BOX, k * (cos(a) * L + sin(a) * th), y + 0.1 + rise - sin(a) * L + cos(a) * th, 0, L, th, d / 2 + 0.4, WM_ZINC, WO_S); wo_axes(p, wo_v(cos(a), -k * sin(a), 0), wo_v(k * sin(a), cos(a), 0), wo_v(0, 0, 1)); } }
    { WoRoom m = {.x0 = -w / 2 + t, .x1 = w / 2 - t, .z0 = -d / 2 + t, .z1 = d / 2 - t, .type = WR_STORE}; wo_target(&m); wo_space(&m, H - WO_SLAB); }
    for (int k = -1; k <= 1; k += 2) wo_b(k * 1.7 + (k > 0 ? 0 : -1.6), k * 1.7 + (k > 0 ? 1.6 : 0), 0.05, 3.25, d / 2 + 0.005, d / 2 + 0.065, WM_WOOD, WO_S);      /* folhas de correr, abertas */
    for (int i = 0; i < 6; i++) { const double x = (i < 3 ? -1 : 1) * 3.4, z = -5.2 + 1.5 * (i % 3), y = 0; wo_entity(); wo_beam(WP_CYL, wo_v(x - 0.6, y + 0.65, z), wo_v(x + 0.6, y + 0.65, z), 0.65, 0, WM_HAY, WO_S)->seg = 10; }
    (void)r; g_sc.ent = e;
}
static void wo_farmyard(double hx, double hz, WoRng *r) {      /* origem no centro do patio; porteira em +Z */
    const int t0 = g_sc.nt; WoPlan P; int ok = 0; for (int k = 0; k < 6 && !ok; k++) ok = wo_plan(&P, 0, wo_r(r, 8.6, 10.2), wo_r(r, 9, 11), 1, r); if (!ok) { g_sc.bad = "the farmhouse did not fit"; return; }
    P.roof = 1; P.base = 0.3; P.facade = wo_chance(r, 0.5) ? WM_WHITE : WM_CREAM; const double gx = (P.cx0 + P.cx1) / 2, hxz = -hz + 1.6 + P.D / 2; const WoF a = wo_enter(-hx + 1.8 + P.W / 2, WS(WS_CURB), hxz, 0); wo_build(&P, g_cfg.furnish ? 2 : 1, r); wo_leave(a);
    wo_entity(); wo_b(-hx + 1.8 + P.W / 2 + gx - 0.7, -hx + 1.8 + P.W / 2 + gx + 0.7, -0.3, 0.01, hxz + P.D / 2 + 0.01, hxz + P.D / 2 + 1.2, WM_CONCRETE, WO_S | WF_GROUND);
    const WoF b = wo_enter(hx - 6.4, 0.06, -hz + 8.6, 0); wo_barn(r); wo_leave(b);
    { const double sx = 0.6, sz = -hz + 3.2; wo_entity(); wo_cyl(sx, sz, -0.3, 7.5, 1.6, 1, 14, WM_ZINC, WO_S)->faces = 0; wo_cyl(sx, sz, 7.5, 8.7, 1.68, 0.12, 14, WM_ZINC, WO_S); }      /* silo */
    { const WoF o = wo_enter(-hx + 3.0, -0.3, hz - 4.2, 0); wo_entity(); wo_legs(0.9, 0.9, 4.0, 0.08, WM_WOOD); wo_b(-1, 1, 4.0, 4.1, -1, 1, WM_WOOD, WO_S); wo_cyl(0, 0, 4.1, 5.6, 0.85, 1.05, 12, WM_PLASTICB, WO_S); wo_leave(o); }      /* caixa d'agua elevada */
    { const WoF o = wo_enter(hx - 3.4, 0, hz - 3.6, 0); wo_plant(WT_BROAD, 6.5, r, g_cfg.lod); wo_leave(o); }
    wo_entity(); wo_fence(-hx, hz, -2.2, hz, 0, 3); wo_fence(2.2, hz, hx, hz, 0, 3); wo_fence(-hx, -hz, hx, -hz, 0, 3); wo_fence(-hx, -hz + 0.2, -hx, hz - 0.2, 0, 3); wo_fence(hx, -hz + 0.2, hx, hz - 0.2, 0, 3);
    wo_nav(-hx, hx, -hz, hz + 2.5, wo_v(0, 0, hz + 1.2), t0, "farm");
}
/* lavoura em fileiras coladas no relevo. type: 0 milho, 1 soja, 2 cafe, 3 pasto com fardos */
static long wo_field(double cx, double cz, double yaw, double hx, double hz, int type, WoRng *r, double *tint) {
    const WoTer *t = &g_sc.ter; const double c = cos(yaw), s = sin(yaw); const long was = wo_count_tris(); static const double soil[3] = {0.17, 0.09, 0.045}, straw[3] = {0.3, 0.3, 0.09};
    for (int j = 0; j < t->nz; j++) for (int i = 0; i < t->nx; i++) { const double x = t->ox + i * t->cell - cx, z = t->oz + j * t->cell - cz; if (fabs(c * x - s * z) < hx && fabs(s * x + c * z) < hz) { double *q = tint + ((size_t)j * t->nx + i) * 4; for (int k = 0; k < 3; k++) q[k] = type == 3 ? straw[k] : soil[k]; q[3] = 0.9; } }
    const WoF o = wo_enter(cx, 0, cz, yaw), f = g_sc.f;
    if (type == 3) {
        wo_entity(); wo_fence(-hx, hz, hx, hz, 1, 2); wo_fence(-hx, -hz, hx, -hz, 1, 2); wo_fence(-hx, -hz + 0.2, -hx, hz - 0.2, 1, 2); wo_fence(hx, -hz + 0.2, hx, hz - 0.2, 1, 2);
        for (int i = 0; i < 5; i++) { const double x = wo_r(r, -hx + 2, hx - 2), z = -hz + (i + 0.5) * 2 * hz / 5; const WoV w = wo_at(f, x, 0, z); wo_entity(); wo_beam(WP_CYL, wo_v(x - 0.6, wo_h(w.x, w.z) + 0.55, z), wo_v(x + 0.6, wo_h(w.x, w.z) + 0.55, z), 0.65, 0, WM_HAY, WO_S)->seg = 10; }
        wo_leave(o); return wo_count_tris() - was;
    }
    const double row = type == 0 ? 1.6 : type == 1 ? 1.2 : 3.0, step = type == 0 ? 0.9 : g_cfg.lod ? 1.5 : 2.5, h = type == 0 ? 2.1 : type == 1 ? 0.75 : 1.7, hw = type == 0 ? 0.35 : type == 1 ? 0.35 : 0.75; const int mi = g_sc.nm; wo_mesh(type ? "crop" : "maize", type ? WM_CROP : WM_MAIZE, 0, 0);
    for (double x = -hx + row / 2; x < hx; x += row) {
        int prev = -1; const int nz = (int)(2 * hz / step);
        for (int i = 0; i <= nz; i++) {
            const double z = -hz + 2 * hz * i / nz, k = 1 + wo_r(r, -0.16, 0.16); WoMesh *m = &g_sc.m[mi]; const WoV w = wo_at(f, x, 0, z); const double y = wo_h(w.x, w.z) - 0.03; const WoV sd = wo_v(f.c, 0, -f.s), fw = wo_v(f.s, 0, f.c);
            if (type == 0) {      /* milho: duas laminas cruzadas por touceira */
                for (int q = 0; q < 2; q++) { const double a = wo_r(r, 0, 3.14); const WoV u = wo_v(cos(a) * hw, 0, sin(a) * hw), n = wo_norm(wo_v(-sin(a), 0.6, cos(a))); const int v = wo_vtx(m, wo_v(w.x, y, w.z), n, NULL); wo_vtx(m, wo_v(w.x + u.x, y + h * 0.62 * k, w.z + u.z), n, NULL); wo_vtx(m, wo_v(w.x, y + h * k, w.z), n, NULL); wo_vtx(m, wo_v(w.x - u.x, y + h * 0.5 * k, w.z - u.z), n, NULL); wo_tri(m, v, v + 1, v + 2); wo_tri(m, v, v + 2, v + 3); }
                continue;
            }
            /* leira: secao em tres pontos com altura irregular, fechada nas pontas */
            const double e = i == 0 || i == nz ? 0.35 : 1, W = hw * k * e, T = h * k * e; const WoV L = wo_norm(wo_v(sd.x * T, W, sd.z * T)), R = wo_norm(wo_v(-sd.x * T, W, -sd.z * T));
            const int v = wo_vtx(m, wo_v(w.x + sd.x * W, y, w.z + sd.z * W), L, NULL); wo_vtx(m, wo_v(w.x, y + T, w.z), wo_v(0, 1, 0), NULL); wo_vtx(m, wo_v(w.x - sd.x * W, y, w.z - sd.z * W), R, NULL); (void)fw;
            if (prev >= 0) { wo_tri(m, prev, prev + 1, v); wo_tri(m, prev + 1, v + 1, v); wo_tri(m, prev + 1, prev + 2, v + 1); wo_tri(m, prev + 2, v + 2, v + 1); }
            if (i == 0) wo_tri(m, v, v + 2, v + 1);
            if (i == nz) wo_tri(m, v, v + 1, v + 2);
            prev = v;
        }
    }
    wo_leave(o); return wo_count_tris() - was;
}
static double wo_flat(double cx, double cz, double yaw, double hx, double hz, double *mean) {      /* desnivel dentro do retangulo; mean: altura media */
    double lo = 1e9, hi = -1e9, s = 0; const double c = cos(yaw), sn = sin(yaw);
    for (int i = 0; i < 49; i++) { const double u = (i % 7 - 3) / 3.0 * hx, v = (i / 7 - 3) / 3.0 * hz, y = wo_h(cx + c * u + sn * v, cz - sn * u + c * v); lo = wo_min(lo, y); hi = wo_max(hi, y); s += y; }
    *mean = s / 49; return hi - lo;
}
static int wo_clear(double cx, double cz, double yaw, double hx, double hz, double water, double road) {      /* longe da agua, da estrada e do que ja existe */
    const double c = cos(yaw), s = sin(yaw);
    for (int i = 0; i < 81; i++) { const double u = (i % 9 - 4) / 4.0 * hx, v = (i / 9 - 4) / 4.0 * hz, x = cx + c * u + s * v, z = cz - s * u + c * v; if (!wo_occ_free(x, z, 1.2) || (g_sc.nr && wo_river_near(x, z, NULL) < water) || wo_road_near(x, z, NULL) < road) return 0; }
    return 1;
}
/* paisagem com o que o pedido quiser: farm 1 poe estrada, sede e lavouras */
static void wo_rural(double X, double Z, double relief, int river, int farm, uint64_t seed) {
    WoRng r = wo_rng(seed, 41); const double cell = wo_clamp(sqrt(X * Z * 2 / wo_max(1500, (double)g_cfg.tris * (farm ? 0.24 : 0.5))), g_cfg.tris >= 1000000 ? 0.4 : 0.8, 12);
    wo_landscape(X, Z, cell, relief, river, farm, seed); wo_occ_begin(X, Z); g_nrd = 0; g_rd = NULL; g_yard_hx = 0; const WoTer *t = &g_sc.ter; double *tint = wo_alloc((size_t)t->nx * t->nz * 4 * sizeof *tint);
    if (farm) {
        const double hx = 15.5, hz = 13.5; wo_road_path(X, Z, wo_chance(&r, 0.5) ? 1 : -1); wo_road_grade(1); wo_road_carve(WO_RW, 6, NULL, 0); const WoRd *mrd = g_rd; const int mn = g_nrd;
        double best = 1e18, bx = 0, bz = 0, byaw = 0, by = 0; int at = -1;
        for (int i = 0; i < 700; i++) {      /* patio: ao lado da estrada, com a porteira virada para ela */
            const int k = wo_i(&r, 4, g_nrd - 5); const WoV u = wo_norm(wo_v(g_rd[k + 1].x - g_rd[k - 1].x, 0, g_rd[k + 1].z - g_rd[k - 1].z)); const double sd = wo_chance(&r, 0.5) ? 1 : -1, off = hz + wo_r(&r, 7 + 2.2 * cell, 18 + 2.2 * cell), slack = 0.1 * (off - hz - 5.5 - 1.45 * cell), nx = u.z * sd, nz = -u.x * sd, cx = g_rd[k].x + nx * off, cz = g_rd[k].z + nz * off, yaw = atan2(-nx, -nz); double m;
            if (g_rd[k].bridge || !wo_clear(cx, cz, yaw, hx + 2.5, hz + 2.5, 4, WO_RW + 1.6 * cell + 1)) continue;
            const double q = wo_flat(cx, cz, yaw, hx, hz, &m) + 1.5 * fabs(m - g_rd[k].y) / (off - hz); if (q < best) { best = q; bx = cx; bz = cz; byaw = yaw; by = wo_clamp(m, g_rd[k].y - slack, g_rd[k].y + slack); at = k; }
        }
        if (at < 0) { g_sc.bad = "no room for the farmyard (it needs 38 x 32 m of dry ground beside the road)"; return; }
        g_yard = (WoF){bx, 0, bz, byaw, cos(byaw), sin(byaw)}; g_yard_hx = hx; g_yard_hz = hz;
        wo_level(bx, bz, byaw, hx + 1.5 * cell, hz + 1.5 * cell, by - 0.02, 7); wo_road_carve(WO_RW, 4, NULL, 0);
        /* acesso da porteira ate a estrada */
        const double gx = bx + sin(byaw) * (hz - 1.0), gz = bz + cos(byaw) * (hz - 1.0), dx = mrd[at].x - gx, dz = mrd[at].z - gz, L = hypot(dx, dz); const int n = (int)ceil(L / 1.5); g_rd = NULL; g_nrd = 0;
        for (int i = 0; i <= n; i++) { WoRd *p = WO_PUSH(g_rd, g_nrd); const double q = (double)i / n, k = wo_clamp((q * L - 1.6) / wo_max(1, L - 1.6 - WO_RW - 1.45 * cell - 0.5), 0, 1); p->x = gx + dx * q; p->z = gz + dz * q; p->y = wo_lerp(by + 0.02, mrd[at].y - 0.012, k); p->bridge = 0; p->s = q * L; }
        const WoRd *drd = g_rd; const int dn = g_nrd; wo_road_carve(1.7, 3, mrd, mn); wo_road_mesh(1.7, "driveway"); for (int i = 0; i < dn; i++) wo_occ_rect(drd[i].x, drd[i].z, 0, 2.6, 2.6);
        g_rd = (WoRd *)mrd; g_nrd = mn; wo_road_mesh(WO_RW, "road"); wo_bridges(); for (int i = 0; i < mn; i++) wo_occ_rect(mrd[i].x, mrd[i].z, 0, WO_RW + 1, WO_RW + 1);
        const WoF o = wo_enter(bx, by, bz, byaw); wo_farmyard(hx, hz, &r); wo_leave(o); wo_occ_rect(bx, bz, byaw, hx + 1, hz + 1); g_sc.spawn = wo_v(gx + dx / L * 3, wo_h(gx + dx / L * 3, gz + dz / L * 3) + 0.1, gz + dz / L * 3);
        long budget = (long)(g_cfg.tris * 0.27); int placed = 0; const int want = (int)wo_clamp(X * Z / 3500, 2, 9);
        for (int i = 0; i < 1500 && placed < want; i++) {
            const double fx = wo_r(&r, 9, 17), fz = wo_r(&r, 10, 20), cx = wo_r(&r, -X / 2 + 10, X / 2 - 10), cz = wo_r(&r, -Z / 2 + 10, Z / 2 - 10), yaw = byaw + wo_i(&r, 0, 1) * 1.5707963267948966; double m; const double drop = wo_flat(cx, cz, yaw, fx, fz, &m);
            if (drop > 0.2 * 2 * wo_max(fx, fz) || !wo_clear(cx, cz, yaw, fx + 1, fz + 1, 3, WO_RW + 2)) continue;
            const int type = placed == 0 ? 3 : (placed - 1) % 3; const long est = type == 3 ? 1100 : type == 0 ? (long)(4 * fx * fz * 4 / 1.44) : (long)(4 * fx * fz * 4 / (type == 1 ? 1.8 : 4.5)); if (est > budget) { if (type != 3) { placed += budget < 900 ? 99 : 0; continue; } }
            budget -= wo_field(cx, cz, yaw, fx, fz, type, &r, tint); wo_occ_rect(cx, cz, yaw, fx + 0.6, fz + 0.6); placed++;
        }
    } else { g_sc.spawn = wo_v(0, 0, 0); double b = 1e9; for (int i = 0; i < 200; i++) { const double x = wo_r(&r, -X / 2, X / 2) * 0.6, z = wo_r(&r, -Z / 2, Z / 2) * 0.6, q = wo_slope(x, z) + (g_sc.nr && wo_river_near(x, z, NULL) < 4 ? 9 : 0); if (q < b) { b = q; g_sc.spawn = wo_v(x, wo_h(x, z), z); } } wo_occ_rect(g_sc.spawn.x, g_sc.spawn.z, 0, 1.5, 1.5); }
    wo_terrain_mesh(seed, tint); wo_water_mesh(); wo_scatter(X, Z, g_cfg.veg, g_cfg.lod, seed, g_cfg.tris - wo_count_tris() - 60);
}
