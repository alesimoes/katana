/* ---------- body/world_city.c: quarteiroes, ruas, calcadas, lotes e mobiliario urbano ----------
 * Cidade plana: rua em y = 0,10; calcada e lotes em y = 0,25. Cada lado de quadra usa um referencial com +Z para a rua e z = 0 na guia. */
typedef struct { int inside, tower, furnish, lod; double veg; long tris; } WoCfg;      /* inside: quantas construcoes tem interior; tower: predios tambem; tris: teto pedido */
static WoCfg g_cfg;
#define WO_STREET_Y 0.10
#define WO_SW 3.0         /* calcada: 0,15 de guia, 0,80 de servico, 1,70 livre, 0,35 junto ao lote */
#define WO_RAMP 1.8       /* 0,15 / 1,8 = 8,33% */
static int wo_inside(int tower) { return (!tower || g_cfg.tower) && g_sc.enterable < g_cfg.inside ? (g_cfg.furnish ? 2 : 1) : 0; }

/* conferencia de caminho: do ponto de partida (referencial corrente) ate os comodos registrados desde t0 */
static void wo_nav(double x0, double x1, double z0, double z1, WoV start, int t0, const char *what) {
    if (g_sc.nt == t0) return;
    const WoF f = g_sc.f; WoNav *n = WO_PUSH(g_sc.nav, g_sc.nnav); n->x0 = n->z0 = 1e9; n->x1 = n->z1 = -1e9;
    for (int i = 0; i < 4; i++) { const WoV p = wo_at(f, i & 1 ? x1 : x0, 0, i & 2 ? z1 : z0); n->x0 = wo_min(n->x0, p.x); n->x1 = wo_max(n->x1, p.x); n->z0 = wo_min(n->z0, p.z); n->z1 = wo_max(n->z1, p.z); }
    n->start = wo_at(f, start.x, start.y, start.z); n->t0 = t0; n->t1 = g_sc.nt; n->what = what;
}
/* lado da quadra: guia, faixa de servico, rampas e o que fica nela. len: sem os cantos; ramps: posicoes ao longo de X */
static void wo_side(double len, const double *ramp, int nramp, int role, WoRng *r) {
    const double t = WO_SLAB + 0.05, a = -len / 2; double u = a; const int G = WO_S | WF_GROUND; wo_entity();
    wo_b(a, -a, -t, 0, -WO_SW, -WO_RAMP, WM_PAVER, G)->faces = WQ_PY;
    for (int i = 0; i <= nramp; i++) {
        const double e = i < nramp ? ramp[i] - 0.75 : -a; WoPart *p = wo_b(u, e, -t, 0, -WO_RAMP, -0.15, WM_PAVER, G); p->faces = WQ_PY; if (i) p->faces |= WQ_NX;
        if (i < nramp) p->faces |= WQ_PX;
        p = wo_b(u, e, -t, 0, -0.15, 0, WM_CURB, G); p->faces = WQ_PY | WQ_PZ | WQ_PX | WQ_NX;
        if (i == nramp) break;
        p = wo_part(WP_WEDGE, ramp[i], -0.075, -WO_RAMP / 2, 0.75, 0.075, WO_RAMP / 2, WM_CONCRETE, G); wo_axes(p, wo_v(-1, 0, 0), wo_v(0, 1, 0), wo_v(0, 0, -1)); p->faces &= ~WQ_NY; u = ramp[i] + 0.75;
    }
    { WoBand *b = WO_PUSH(g_sc.b, g_sc.nb); b->f = wo_frame(g_sc.f, 0, 0, -2.0, 0); b->hx = len / 2; b->hz = 0.7; }
    /* mobiliario: um item a cada passo na faixa de servico, longe das rampas. role: 0 arvores e postes de luz, 1 postes de fiacao, 2 com ponto de onibus */
    const double zs = -0.55; const int n = (int)(len / 4.5); WoV prev[3]; int hasprev = 0;
    for (int i = 0; i < n; i++) {
        const double x = a + (i + 0.5) * len / n; int near = 0; for (int k = 0; k < nramp; k++) near |= fabs(x - ramp[k]) < 2.6;
        if (near) continue;
        const WoF o = wo_enter(x, 0, zs, 0);
        if (role == 1 && (i % 5 == 1 || i == n - 2)) {
            wu_pole(8.2); const int e = g_sc.ent; WoV q[3]; wo_leave(o); for (int k = 0; k < 3; k++) q[k] = wo_v(x, 7.62, zs - 0.6 + 0.6 * k);
            if (hasprev) for (int k = 0; k < 3; k++) wu_wire(prev[k], q[k], 0.45, g_cfg.lod ? 6 : 3);
            memcpy(prev, q, sizeof q); hasprev = 1; g_sc.ent = e; continue;
        }
        if (role == 2 && i == n / 2) wu_busstop();
        else if (role != 1 && i % 6 == 0) wu_lamp(6.0, 1);
        else if (i % 3 == 2) { if (role == 1) wu_bin(); else { WoRng q = wo_rng(wo_rand(r), 3); wo_b(-0.38, 0.38, 0, 0.006, -0.38, 0.38, WM_SOIL, WF_DECAL)->faces = WQ_PY; wo_plant(WT_STREET, wo_r(&q, 5.2, 6.4), &q, g_cfg.lod); } }
        else { const double k = wo_u(r); if (k < 0.18) { const WoF b = wo_enter(0, 0, 0.05, 3.141592653589793); wu_bench(); wo_leave(b); } else if (k < 0.3) wu_bin(); else if (k < 0.36) wu_hydrant(); else if (k < 0.45) wu_sign(); }
        wo_leave(o);
    }
}
static void wo_lot_walls(double w, double d, double gate, int front, WoRng *r) {
    const int m = wo_chance(r, 0.5) ? WM_BRICK : g_wo_paint[wo_i(r, 0, 6)]; const double t = 0.12, h = wo_r(r, 1.7, 2.1), hf = wo_r(r, 0.7, 1.1), x = w / 2 - 0.01; wo_entity();
    wo_b(-x, -x + t, 0, h, -d + 0.01, -0.1, m, WO_S); wo_b(x - t, x, 0, h, -d + 0.01, -0.1, m, WO_S); wo_b(-x + t, x - t, 0, h, -d + 0.01, -d + 0.01 + t, m, WO_S);
    if (front) { wo_b(-x + t, gate - 0.65, 0, hf, -0.1 - t, -0.1, m, WO_S); wo_b(gate + 0.65, x - t, 0, hf, -0.1 - t, -0.1, m, WO_S); }
}
/* lote no referencial corrente: frente em z = 0, fundo em z = -d */
static void wo_lot(double w, double d, int kind, int storeys, WoRng *r) {
    WoPlan P; const int t0 = g_sc.nt; int ok = 0; double W, D, set, floor;
    const int green = kind == 0 || kind == 3; wo_entity(); wo_b(-w / 2, w / 2, -WO_SLAB - 0.05, 0, -d, 0, green ? WM_GRASS : WM_CONCRETE, WO_S | WF_GROUND)->faces = WQ_PY;
    if (kind == 1) { W = wo_min(w - 3.2, 17); set = 3.0; D = wo_min(d - set - 1.5, 17.5); floor = 0.02; ok = wo_plan(&P, 1, W, D, storeys, r); if (!ok) { kind = 2; storeys = 2; } }
    if (kind == 2) { W = w - 0.12; set = 0.15; D = wo_min(d - 2.5, wo_r(r, 10, 13.5)); floor = 0.02; for (; !ok && storeys; storeys--) ok = wo_plan(&P, 2, W, D, storeys, r); if (!ok) kind = 0; }
    if (!ok && kind == 0) { W = wo_min(w - 2.4, wo_r(r, 7.8, 10.5)); set = wo_r(r, 3.4, 4.6); D = wo_min(d - set - 2.0, wo_r(r, 8.2, 11.5)); floor = WS(WS_CURB); for (storeys = storeys > 2 ? 2 : storeys; !ok && storeys; storeys--) ok = wo_plan(&P, 0, W, D, storeys, r); }
    if (!ok) {      /* lote pequeno demais para uma planta: jardim com uma arvore */
        const WoF o = wo_enter(0, 0, -d / 2, 0); wo_plant(WT_SHRUB, 1.4, r, g_cfg.lod); wo_leave(o); return;
    }
    const double gx = (P.cx0 + P.cx1) / 2; int in = wo_inside(P.storeys > 3); const WoF o = wo_enter(0, floor, -set - D / 2, 0);
    wo_build(&P, in, r); wo_leave(o);
    if (kind == 0) { wo_b(gx - 0.6, gx + 0.6, 0, 0.01, -set, 0, WM_CONCRETE, WF_DECAL)->faces = WQ_PY; }
    if (kind != 2) wo_lot_walls(w, d, gx, 1, r);
    if (green && d - set - D > 3.2 && w > 7) { WoRng q = wo_rng(wo_rand(r), 8); const WoF b = wo_enter(-w / 2 + 2.2, 0, -d + 1.55, 0); wo_plant(WT_SHRUB, 1.6, &q, g_cfg.lod); wo_leave(b); }
    if (in) wo_nav(-w / 2, w / 2, -d, 2.6, wo_v(gx, 0, 0.9), t0, kind == 0 ? "house" : kind == 1 ? "apartments" : "shops");
}
static void wo_park(double w, double d, WoRng *r) {      /* origem no centro; caminhos em cruz, bancos e arvores */
    wo_entity(); wo_b(-w / 2, w / 2, -WO_SLAB, 0, -d / 2, d / 2, WM_GRASS, WO_S | WF_GROUND)->faces = WQ_PY;
    wo_b(-w / 2, w / 2, 0, 0.01, -1.2, 1.2, WM_PAVER, WF_DECAL)->faces = WQ_PY; wo_b(-1.2, 1.2, 0, 0.012, -d / 2, d / 2, WM_PAVER, WF_DECAL)->faces = WQ_PY; wo_cyl(0, 0, 0, 0.014, 4, 1, 16, WM_PAVER, WF_DECAL)->faces = WQ_PY;
    wo_entity(); wo_cyl(0, 0, 0, 0.45, 1.6, 1, 12, WM_CURB, WO_S); wo_cyl(0, 0, 0.45, 0.46, 1.4, 1, 12, WM_WATER, WF_DECAL)->faces = WQ_PY; wo_cyl(0, 0, 0.45, 1.3, 0.16, 0.7, 8, WM_CURB, WO_S);
    for (int i = 0; i < 4; i++) { const WoF o = wo_enter(i & 1 ? 3.2 : -3.2, 0, i & 2 ? 1.75 : -1.75, i & 2 ? 3.141592653589793 : 0); wu_bench(); wo_leave(o); }
    const int nx = (int)(w / 8), nz = (int)(d / 8);
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        WoRng q = wo_rng(wo_rand(r), 9); const double x = -w / 2 + (i + 0.5) * w / nx + wo_r(&q, -0.8, 0.8), z = -d / 2 + (j + 0.5) * d / nz + wo_r(&q, -0.8, 0.8); if (fabs(x) < 4.2 && fabs(z) < 5.2) continue;
        if (fabs(x) < 2 || fabs(z) < 2 || fabs(x) > w / 2 - 2.6 || fabs(z) > d / 2 - 2.6 || !wo_chance(&q, 0.55 + g_cfg.veg * 0.4)) continue;
        const WoF o = wo_enter(x, 0, z, 0); const int tree = wo_chance(&q, 0.78); wo_plant(tree ? WT_STREET : WT_SHRUB, tree ? wo_r(&q, 5.4, 6.8) : wo_r(&q, 0.9, 1.6), &q, g_cfg.lod); wo_leave(o);
    }
}
static void wo_city(double X, double Z, int storeys, uint64_t seed) {
    const double lane = WS(WS_LANE), park = 2.1, w = 2 * lane + park; const int nx = (int)wo_max(1, floor((X - w) / (52 + w) + 0.5)), nz = (int)wo_max(1, floor((Z - w) / (46 + w) + 0.5)); WoRng r = wo_rng(seed, 21);
    const double bx = (X - (nx + 1) * w) / nx, bz = (Z - (nz + 1) * w) / nz, y = WO_STREET_Y;
    wo_entity(); { WoPart *p = wo_b(-X / 2, X / 2, 0, y, -Z / 2, Z / 2, WM_ASPHALT, WO_S | WF_GROUND); p->faces &= ~WQ_NY; }
#define BX(i) (-X / 2 + w + (i) * (bx + w))
#define BZ(j) (-Z / 2 + w + (j) * (bz + w))
    /* pintura: eixo tracejado e faixas de pedestre so onde ha quadra dos dois lados */
    for (int i = 0; i <= nx; i++) for (int j = 0; j < nz; j++) {
        const double xs = BX(i) - w, xc = i ? xs + park + lane : xs + w / 2; const int cr = i > 0 && i < nx; for (double z = BZ(j) + (cr ? 7.5 : 1); z + 2 < BZ(j) + bz - (cr ? 7.5 : 1); z += 6) wo_b(xc - 0.06, xc + 0.06, y, y + 0.004, z, z + 2, WM_PAINT, WF_DECAL)->faces = WQ_PY;
        if (cr) for (int e = 0; e < 2; e++) { const double z = e ? BZ(j) + bz - 5 : BZ(j) + 5; for (double x = xs + 0.3; x + 0.4 < xs + w; x += 0.85) wo_b(x, x + 0.4, y, y + 0.004, z - 1.5, z + 1.5, WM_PAINT, WF_DECAL)->faces = WQ_PY; }
    }
    for (int j = 0; j <= nz; j++) for (int i = 0; i < nx; i++) {
        const double zs = BZ(j) - w, zc = j ? zs + park + lane : zs + w / 2; const int cr = j > 0 && j < nz; for (double x = BX(i) + (cr ? 7.5 : 1); x + 2 < BX(i) + bx - (cr ? 7.5 : 1); x += 6) wo_b(x, x + 2, y, y + 0.004, zc - 0.06, zc + 0.06, WM_PAINT, WF_DECAL)->faces = WQ_PY;
        if (cr) for (int e = 0; e < 2; e++) { const double x = e ? BX(i) + bx - 5 : BX(i) + 5; for (double z = zs + 0.3; z + 0.4 < zs + w; z += 0.85) wo_b(x - 1.5, x + 1.5, y, y + 0.004, z, z + 0.4, WM_PAINT, WF_DECAL)->faces = WQ_PY; }
    }
    const int parkb = nx * nz >= 3 ? wo_i(&r, 0, nx * nz - 1) : -1;
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        const double cx = BX(i) + bx / 2, cz = BZ(j) + bz / 2; const WoF o = wo_enter(cx, y + WS(WS_CURB), cz, 0); WoRng b = wo_rng(seed, 100 + (uint64_t)j * 64 + (uint64_t)i);
        const int cross[4] = {j < nz - 1, i < nx - 1, j > 0, i > 0};      /* +Z, +X, -Z, -X */
        for (int s = 0; s < 4; s++) {
            const double hz = s % 2 ? bx / 2 : bz / 2, len = (s % 2 ? bz : bx) - 2 * WO_SW, yaw = s * 1.5707963267948966; const WoF q = wo_enter(s == 1 ? hz : s == 3 ? -hz : 0, 0, s == 0 ? hz : s == 2 ? -hz : 0, yaw);
            const double at = (s % 2 ? bz : bx) / 2 - 5, ramp[2] = {-at, at}; wo_side(len, ramp, cross[s] ? 2 : 0, s == 2 ? 1 : s == 0 && (i + j) % 2 == 0 ? 2 : 0, &b);
            WoPart *k = wo_part(WP_QUARTER, len / 2 + WO_SW / 2, -0.1, -WO_SW / 2, WO_SW / 2, 0.1, WO_SW / 2, WM_PAVER, WO_S | WF_GROUND); k->seg = 6;
            if (s < 2) for (double x = -len / 2 + 6; x + 6 < len / 2 - 5; x += 5.6) if (wo_chance(&b, 0.5)) { const WoF c = wo_enter(x + 2.5, -WS(WS_CURB), 1.15, wo_chance(&b, 0.8) ? 0 : 3.141592653589793); wu_car(&b, g_cfg.lod); wo_leave(c); }
            wo_leave(q);
        }
        const double iw = bx - 2 * WO_SW, id = bz - 2 * WO_SW;
        if (j * nx + i == parkb) { wo_park(iw, id, &b); wo_leave(o); continue; }
        const int along = iw >= id, rows = (along ? id : iw) >= 30 ? 2 : 1; const double L = along ? iw : id, dep = (along ? id : iw) / rows;
        const double far = hypot(cx / X, cz / Z) * 2; const int center = nx * nz > 1 && far < 0.75;
        for (int s = 0; s < rows; s++) {
            const double yaw = (along ? 0 : 1.5707963267948966) + s * 3.141592653589793; double u = -L / 2;
            while (u < L / 2 - 0.01) {
                int kind; const double k = wo_u(&b); kind = dep >= 19.5 && k < (center ? 0.35 : 0.2) ? 1 : k < (center ? 0.85 : 0.5) ? 2 : 0;
                double lw = kind == 1 ? wo_r(&b, 17.5, 20.5) : kind == 2 ? wo_r(&b, 8.6, 11.5) : wo_r(&b, 10.5, 13.5); const double left = L / 2 - u; int st = kind == 1 ? wo_i(&b, 3, center ? 8 : 5) : wo_i(&b, 1, 2); if (storeys && kind) st = (int)wo_max(kind == 1 ? 2 : 1, wo_min(storeys, kind == 1 ? 12 : 3));
                if (lw > left) { lw = left; if (kind == 1 && lw < 16) { kind = 2; st = 2; } } else if (left - lw < 8.6) lw = kind == 1 || left < 14 ? left : left / 2;
                if (kind != 1 && lw > 15) lw /= 2;
                const double m = u + lw / 2, front = rows == 2 ? dep : dep / 2; const WoF q = wo_enter(0, 0, 0, yaw); wo_enter(m, 0, front, 0); wo_lot(lw, dep, kind, st, &b); wo_leave(q); u += lw;
            }
        }
        wo_leave(o);
    }
    g_sc.spawn = wo_at(g_sc.f, BX(0) + bx / 2, y + WS(WS_CURB), BZ(0) + bz - 2.0);
#undef BX
#undef BZ
}
