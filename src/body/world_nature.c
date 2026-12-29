/* ---------- body/world_nature.c: arvores, arbustos, pedras e a distribuicao delas ----------
 * O tronco e a unica parte que colide; os galhos ligam cada massa de folhas ao tronco (nada solto no ar). */
enum { WT_BROAD, WT_PINE, WT_PALM, WT_SHRUB, WT_ROCK, WT_STREET };
/* planta com altura H no referencial corrente (origem no chao); lod: 0 longe, 1 perto. Devolve o raio ocupado */
static double wo_plant1(int type, double H, WoRng *r, int lod) {
    const int leaf = wo_chance(r, 0.7) ? WM_LEAF : WM_LEAF2; wo_entity(); g_sc.plants++;
    if (type == WT_ROCK) {
        const double a = H * wo_r(r, 0.7, 1.2), b = H * wo_r(r, 0.7, 1.2);
        WoPart *p = wo_part(WP_BLOB, 0, H * 0.3, 0, a, H * 0.6, b, WM_ROCK, WF_SOLID | WF_FOOT); p->seg = 0; p->k = 0.3; return wo_max(a, b);
    }
    if (type == WT_SHRUB) {
        wo_cyl(0, 0, -0.15, H * 0.45, 0.04 + H * 0.015, 0.6, 5, WM_BARK, 0)->faces = 0; const int n = lod ? 3 : 1; double R = 0;
        for (int i = 0; i < n; i++) {
            const double a = wo_r(r, 0, 6.28), d = n > 1 ? H * 0.22 : 0, q = H * wo_r(r, 0.36, 0.46);
            WoPart *p = wo_part(WP_BLOB, cos(a) * d, H * wo_r(r, 0.45, 0.58), sin(a) * d, q, H * 0.4, q, leaf, WF_SOFT); p->seg = 0; p->k = 0.22; R = wo_max(R, d + q);
        }
        return R;
    }
    if (type == WT_PINE) {
        const double tr = 0.05 + H * 0.014; wo_cyl(0, 0, -0.3, H * 0.9, tr, 0.25, lod ? 7 : 5, WM_BARK, WF_SOLID)->faces = 0;
        const int n = lod ? 4 : 2; const double R = H * wo_r(r, 0.17, 0.22);
        for (int i = 0; i < n; i++) {
            const double t = (double)i / n, y0 = H * (0.2 + 0.72 * t), y1 = wo_min(H, y0 + H * (n == 2 ? 0.55 : 0.36));
            WoPart *p = wo_cyl(0, 0, y0, y1, R * (1 - 0.72 * t), 0, lod ? 8 : 6, WM_PINE, WF_SOFT); p->faces = WQ_NY; p->seed ^= 1;
        }
        return R;
    }
    if (type == WT_PALM) {
        const double lean = wo_r(r, 0, 0.12) * H, a = wo_r(r, 0, 6.28), tr = 0.13 + H * 0.006; WoV p0 = wo_v(0, -0.3, 0); const int ns = lod ? 4 : 2;
        for (int i = 1; i <= ns; i++) { const double t = (double)i / ns; const WoV p1 = wo_v(cos(a) * lean * t * t, H * 0.86 * t, sin(a) * lean * t * t); WoPart *p = wo_beam(WP_CYL, p0, p1, tr * (1.15 - 0.4 * t), 0, WM_BARK, WF_SOLID); p->faces = 0; p->k = 0.94; p0 = p1; }
        const int nf = lod ? 11 : 7; const double L = H * 0.17 + 0.7;
        for (int i = 0; i < nf; i++) {
            const double b = 6.2832 * i / nf + wo_r(r, -0.15, 0.15), up = i % 2 ? 0.35 : -0.1; const WoV d = wo_norm(wo_v(cos(b), up, sin(b)));
            WoPart *p = wo_part(WP_LEAFQUAD, p0.x + d.x * L, p0.y + d.y * L, p0.z + d.z * L, 0.28 + H * 0.012, 0.16 * L, L, WM_PALM, WF_SOFT); const WoV sd = wo_norm(wo_cross(wo_v(0, 1, 0), d)); wo_axes(p, sd, wo_cross(d, sd), d);
        }
        return 2 * L + lean;
    }
    /* folhosa: tronco, galhos que sobem, uma massa de folhas na ponta de cada galho e uma no centro */
    const int street = type == WT_STREET; const double tr = street ? 0.08 + H * 0.006 : 0.07 + H * 0.022, fork = H * (street ? 0.52 : wo_r(r, 0.3, 0.42)), R = street ? wo_min(1.75, H * 0.28) : H * wo_r(r, 0.26, 0.34);
    wo_cyl(0, 0, street ? 0 : -0.3, fork, tr, 0.72, lod ? 8 : 5, WM_BARK, WF_SOLID)->faces = 0;
    const int n = lod ? wo_i(r, 4, 5) : 2; const double a0 = wo_r(r, 0, 6.28), crown = H - fork;
    for (int i = 0; i < n; i++) {
        const double a = a0 + 6.2832 * i / n + wo_r(r, -0.25, 0.25), d = R * 0.5, y = fork + crown * wo_r(r, 0.34, 0.5), q = R * wo_r(r, 0.44, 0.5);
        const WoV tip = wo_v(cos(a) * d, y, sin(a) * d);
        WoPart *b = wo_beam(WP_CYL, wo_v(0, fork - tr, 0), tip, tr * 0.5, 0, WM_BARK, 0); b->faces = 0; b->k = 0.5; b->seg = 4;
        WoPart *p = wo_part(WP_BLOB, tip.x, y, tip.z, q, crown * 0.27, q, leaf, WF_SOFT); p->seg = lod > 1; p->k = 0.2;
    }
    { WoPart *b = wo_cyl(0, 0, fork - 0.05, fork + crown * 0.62, tr * 0.7, 0.4, 5, WM_BARK, 0); b->faces = 0; WoPart *p = wo_part(WP_BLOB, 0, fork + crown * 0.68, 0, R * 0.66, crown * 0.32, R * 0.66, leaf, WF_SOFT); p->seg = lod > 0; p->k = 0.18; }
    return R;
}

static double wo_plant(int type, double H, WoRng *r, int lod) {
    static const int kind[] = {WG_TREE, WG_PINE, WG_PALM, WG_SHRUB, WG_ROCK, WG_TREE}; const int p0 = g_sc.np; const double R = wo_plant1(type, H, r, lod); wo_spot(kind[type], p0, 2 * R, type == WT_ROCK ? H * 0.9 : H, 2 * R, -1); return R;
}

/* mascara do que ja esta ocupado, em celulas de 1 m */
typedef struct { int n, m; double ox, oz; unsigned char *b; } WoOcc;
static WoOcc g_occ;
static void wo_occ_begin(double X, double Z) { g_occ.n = (int)ceil(X) + 1; g_occ.m = (int)ceil(Z) + 1; g_occ.ox = -X / 2; g_occ.oz = -Z / 2; g_occ.b = wo_alloc((size_t)g_occ.n * g_occ.m); }
static void wo_occ_rect(double cx, double cz, double yaw, double hx, double hz) {
    const double c = cos(yaw), s = sin(yaw), R = hypot(hx, hz) + 1;
    for (int j = (int)wo_max(0, cz - R - g_occ.oz); j < g_occ.m && j <= cz + R - g_occ.oz; j++) for (int i = (int)wo_max(0, cx - R - g_occ.ox); i < g_occ.n && i <= cx + R - g_occ.ox; i++) {
        const double x = g_occ.ox + i - cx, z = g_occ.oz + j - cz;
        if (fabs(c * x - s * z) <= hx + 0.7 && fabs(s * x + c * z) <= hz + 0.7) g_occ.b[(size_t)j * g_occ.n + i] = 1;
    }
}
static int wo_occ_free(double x, double z, double R) {
    if (x - R < g_occ.ox || z - R < g_occ.oz || x + R > -g_occ.ox || z + R > -g_occ.oz) return 0;
    for (int j = (int)floor(z - R - g_occ.oz); j <= (int)ceil(z + R - g_occ.oz); j++) for (int i = (int)floor(x - R - g_occ.ox); i <= (int)ceil(x + R - g_occ.ox); i++)
        if (i >= 0 && j >= 0 && i < g_occ.n && j < g_occ.m && g_occ.b[(size_t)j * g_occ.n + i] && hypot(g_occ.ox + i - x, g_occ.oz + j - z) <= R + 0.7) return 0;
    return 1;
}
/* mata: sorteio em malha com deslocamento; a chance vem de um ruido (bosques e clareiras), da inclinacao e da agua por perto */
static void wo_scatter(double X, double Z, double density, int lod, uint64_t seed, long tri_left) {
    WoRng r = wo_rng(seed, 5); const double step = lod ? 5.5 : 8; const int nx = (int)(X / step), nz = (int)(Z / step), N = nx * nz; int *ord = wo_alloc((size_t)(N + 1) * sizeof *ord);
    for (int i = 0; i < N; i++) ord[i] = i;
    for (int i = N - 1; i > 0; i--) { const int j = wo_i(&r, 0, i), t = ord[i]; ord[i] = ord[j]; ord[j] = t; }      /* ordem embaralhada: se o teto cortar, corta por igual */
    for (int q = 0; q < N; q++) {
        const double x = -X / 2 + (ord[q] % nx + wo_r(&r, 0.2, 0.8)) * step, z = -Z / 2 + (ord[q] / nx + wo_r(&r, 0.2, 0.8)) * step, sl = wo_slope(x, z);
        const double wood = wo_smooth(-0.15, 0.3, wo_fbm(seed + 51, x * 0.018, z * 0.018, 3)), wet = g_sc.nr ? wo_river_near(x, z, NULL) : 99;
        double p = density * (0.12 + 0.95 * wood + (wet < 14 ? 0.35 : 0)); const double roll = wo_u(&r), kind = wo_u(&r); const uint64_t sub = wo_rand(&r);
        if (wet < 1.2 || roll > p) continue;
        WoRng rr = wo_rng(sub, 6); int type; double H;
        if (sl > 0.62) { type = WT_ROCK; H = wo_r(&rr, 0.4, 1.3); }
        else if (kind < 0.2) { type = WT_SHRUB; H = wo_r(&rr, 0.8, 1.9); }
        else if (kind < 0.27) { type = WT_ROCK; H = wo_r(&rr, 0.3, 0.9); }
        else if (kind < 0.36 && wet < 40 && !g_wo_uv) { type = WT_PALM; H = wo_r(&rr, 6, 10); }
        else if (kind < 0.52 || sl > 0.45) { type = WT_PINE; H = wo_r(&rr, 6, 13); }
        else { type = WT_BROAD; H = wo_r(&rr, 5, 11); }
        const double R = type == WT_PALM ? H * 0.34 + 1.4 + H * 0.12 : type == WT_BROAD ? H * 0.34 : type == WT_PINE ? H * 0.22 : H * 1.2;
        if (!wo_occ_free(x, z, R)) continue;
        const long cost = type == WT_ROCK ? 20 : type == WT_SHRUB ? 70 : type == WT_BROAD ? (lod > 1 ? 640 : lod ? 280 : 100) : lod ? 110 : 80;
        if (tri_left < cost) break;
        double base = wo_h(x, z); for (int k = 0; k < 4; k++) base = wo_min(base, wo_h(x + (k < 2 ? 1 : -1) * 0.25, z + (k % 2 ? 1 : -1) * 0.25));
        if (type == WT_ROCK) base -= wo_max(0, sl * 0.7 - 0.2) * H;
        const int was = g_sc.np; const WoF old = wo_enter(x, base, z, wo_r(&rr, 0, 6.28));
        wo_plant(type, H, &rr, lod); wo_leave(old); wo_occ_rect(x, z, 0, type == WT_ROCK ? 0.5 : R * 0.55, type == WT_ROCK ? 0.5 : R * 0.55);
        for (int i = was; i < g_sc.np; i++) tri_left -= wo_part_tris(&g_sc.p[i]);
    }
}
