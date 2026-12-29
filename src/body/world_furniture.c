/* ---------- body/world_furniture.c: mobiliario urbano ----------
 * Cada funcao desenha no referencial corrente: origem no centro da base, costas em -Z, frente em +Z. */
#define WO_S WF_SOLID
static void wo_legs(double hx, double hz, double h, double t, int mat) { for (int i = 0; i < 4; i++) { const double x = (i & 1 ? 1 : -1) * (hx - t), z = (i & 2 ? 1 : -1) * (hz - t); wo_b(x - t, x + t, 0, h, z - t, z + t, mat, WO_S)->faces = WQ_ALL & ~(WQ_PY | WQ_NY); } }
static void wu_lamp1(double H, int side) {      /* poste com braco para a rua (+Z) */
    wo_entity(); wo_cyl(0, 0, 0, H, 0.075, 0.6, 6, WM_METAL, WO_S)->faces = 0; wo_beam(WP_CYL, wo_v(0, H - 0.05, 0), wo_v(0, H + 0.25, side * 1.5), 0.03, 0, WM_METAL, 0)->faces = 0;
    wo_b(-0.13, 0.13, H + 0.2, H + 0.3, side * 1.5 - 0.3, side * 1.5 + 0.3, WM_METAL, 0); wo_b(-0.1, 0.1, H + 0.185, H + 0.2, side * 1.5 - 0.25, side * 1.5 + 0.25, WM_LAMP, WF_DECAL)->faces = WQ_NY; }
static void wu_bench1(void) { wo_entity(); const double s = WS(WS_SEAT); for (int k = -1; k <= 1; k += 2) wo_b(k * 0.7 - 0.04, k * 0.7 + 0.04, 0, s - 0.05, -0.2, 0.2, WM_CONCRETE, WO_S); wo_b(-0.9, 0.9, s - 0.05, s, -0.22, 0.22, WM_WOOD, WO_S); wo_beam(WP_BOX, wo_v(-0.9, s + 0.25, -0.26), wo_v(0.9, s + 0.25, -0.26), 0.02, 0.17, WM_WOOD, WO_S); for (int k = -1; k <= 1; k += 2) wo_b(k * 0.7 - 0.03, k * 0.7 + 0.03, s - 0.05, s + 0.38, -0.25, -0.21, WM_METAL, WO_S); }
static void wu_bin1(void) { wo_entity(); wo_cyl(0, 0, 0, 0.85, 0.2, 1.15, 8, WM_PLASTICG, WO_S); }
static void wu_hydrant1(void) { wo_entity(); wo_cyl(0, 0, 0, 0.6, 0.1, 1, 8, WM_RED, WO_S); wo_cyl(0, 0, 0.6, 0.72, 0.12, 0.4, 8, WM_RED, WO_S); wo_b(-0.17, 0.17, 0.38, 0.48, -0.05, 0.05, WM_RED, WO_S); }
static void wu_sign1(void) { wo_entity(); wo_cyl(0, 0, 0, 2.6, 0.03, 1, 6, WM_METAL, WO_S); wo_b(-0.3, 0.3, 2.2, 2.55, 0.03, 0.05, WM_BLUEW, WO_S); }
static void wu_busstop1(void) {      /* abrigo: cobertura a 2,4 m, banco encostado no fundo */
    wo_entity(); for (int k = -1; k <= 1; k += 2) wo_b(k * 1.45 - 0.04, k * 1.45 + 0.04, 0, 2.4, -0.36, -0.28, WM_METAL, WO_S);
    wo_b(-1.6, 1.6, 2.4, 2.48, -0.38, 0.38, WM_METAL, WO_S); wo_b(-1.41, 1.41, 0.3, 2.1, -0.33, -0.31, WM_GLASS, WO_S); wo_b(-1.41, 1.41, WS(WS_SEAT) - 0.05, WS(WS_SEAT), -0.31, 0.05, WM_WOOD, WO_S); for (int k = -1; k <= 1; k += 2) wo_b(k * 0.9 - 0.03, k * 0.9 + 0.03, 0, WS(WS_SEAT) - 0.05, -0.2, -0.05, WM_METAL, WO_S); }
static void wu_car1(WoRng *r, int lod) {      /* 4,3 x 1,76 x 1,46 m; comprimento em X */
    static const int paint[5] = {WM_CARA, WM_CARB, WM_CARC, WM_WHITE, WM_METAL}; const int m = paint[wo_i(r, 0, 4)]; wo_entity();
    wo_b(-2.15, 2.15, 0.25, 0.85, -0.86, 0.86, m, WO_S); WoPart *c = wo_b(-1.35, 0.85, 0.85, 1.4, -0.72, 0.72, WM_GLASS, WO_S); c->mat = WM_METAL; wo_b(-1.05, 0.5, 1.4, 1.46, -0.7, 0.7, m, WO_S);
    for (int i = 0; i < 4; i++) { const double x = (i & 1 ? 1.3 : -1.3), z = (i & 2 ? 1 : -1) * 0.77; wo_beam(WP_CYL, wo_v(x, 0.31, z - 0.11), wo_v(x, 0.31, z + 0.11), 0.31, 0, WM_RUBBER, WO_S)->seg = (unsigned char)(lod ? 10 : 6); }
    for (int k = -1; k <= 1; k += 2) { wo_b(2.14, 2.16, 0.55, 0.7, k * 0.62 - 0.16, k * 0.62 + 0.16, WM_LAMP, WF_DECAL)->faces = WQ_PX; wo_b(-2.16, -2.14, 0.55, 0.7, k * 0.62 - 0.16, k * 0.62 + 0.16, WM_RED, WF_DECAL)->faces = WQ_NX; } }
static void wu_pole(double H) { wo_entity(); wo_cyl(0, 0, 0, H, 0.13, 0.7, 7, WM_CONCRETE, WO_S)->faces = WQ_PY; wo_b(-0.06, 0.06, H - 0.7, H - 0.58, -0.8, 0.8, WM_WOOD, WO_S); }
/* fio entre dois pontos, com barriga (parabola, aproximacao da catenaria esticada) */
static void wu_wire(WoV a, WoV b, double sag, int n) { WoV p = a; for (int i = 1; i <= n; i++) { const double t = (double)i / n; WoV q = wo_v(wo_lerp(a.x, b.x, t), wo_lerp(a.y, b.y, t) - 4 * sag * t * (1 - t), wo_lerp(a.z, b.z, t)); wo_beam(WP_BOX, p, q, 0.012, 0.012, WM_WIRE, 0)->faces = WQ_ALL & ~(WQ_PZ | WQ_NZ); p = q; } }
/* a forma gerada e o lugar dela na cena */
static void wu_lamp(double H, int side) { const int p0 = g_sc.np; wu_lamp1(H, side); wo_spot(WG_LAMP, p0, 0.4, H + 0.3, 3, -1); }
static void wu_bench(void) { const int p0 = g_sc.np; wu_bench1(); wo_spot(WG_BENCH, p0, 1.8, 0.85, 0.6, -1); }
static void wu_bin(void) { const int p0 = g_sc.np; wu_bin1(); wo_spot(WG_BIN, p0, 0.5, 0.9, 0.5, -1); }
static void wu_hydrant(void) { const int p0 = g_sc.np; wu_hydrant1(); wo_spot(WG_HYDRANT, p0, 0.35, 0.75, 0.35, -1); }
static void wu_sign(void) { const int p0 = g_sc.np; wu_sign1(); wo_spot(WG_SIGN, p0, 0.6, 2.6, 0.1, -1); }
static void wu_busstop(void) { const int p0 = g_sc.np; wu_busstop1(); wo_spot(WG_BUS, p0, 3.2, 2.48, 0.8, -1); }
static void wu_car(WoRng *r, int lod) { const int p0 = g_sc.np; wu_car1(r, lod); wo_spot(WG_CAR, p0, 4.5, 1.5, 1.8, -1); }
