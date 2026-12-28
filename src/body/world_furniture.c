/* ---------- body/world_furniture.c: moveis de casa e mobiliario urbano ----------
 * Cada funcao desenha no referencial corrente: origem no centro da base, costas em -Z, frente em +Z. */
typedef struct { const char *name; double w, d, h, front; void (*draw)(WoRng *); } WoItem;      /* front: espaco livre a frente para usar */
#define WO_S WF_SOLID
static void wi_bed(WoRng *r) { const double w = 0.7; wo_b(-w, w, 0, 0.3, -0.98, 0.98, WM_DARKWOOD, WO_S); wo_b(-w + 0.02, w - 0.02, 0.3, 0.5, -0.93, 0.96, WM_LINEN, WO_S); wo_b(-w, w, 0.3, 1.0, -0.98, -0.93, WM_DARKWOOD, WO_S);
    wo_b(-w + 0.01, w - 0.01, 0.5, 0.53, -0.4, 0.97, wo_chance(r, 0.5) ? WM_FABRIC : WM_BLUEW, WO_S); wo_b(-0.5, 0.5, 0.5, 0.6, -0.9, -0.52, WM_WHITE, WO_S); }
static void wi_night(WoRng *r) { (void)r; wo_b(-0.22, 0.22, 0, 0.5, -0.2, 0.2, WM_WOOD, WO_S); }
static void wi_wardrobe(WoRng *r) { (void)r; wo_b(-0.75, 0.75, 0, 2.1, -0.29, 0.27, WM_WOOD, WO_S); wo_b(-0.73, -0.01, 0.05, 2.06, 0.27, 0.29, WM_DARKWOOD, WO_S); wo_b(0.01, 0.73, 0.05, 2.06, 0.27, 0.29, WM_DARKWOOD, WO_S); }
static void wi_sofa(WoRng *r) { const int m = wo_chance(r, 0.5) ? WM_FABRIC : WM_ROSE; wo_b(-0.95, 0.95, 0, 0.45, -0.42, 0.42, m, WO_S); wo_b(-0.95, 0.95, 0.45, 0.85, -0.42, -0.2, m, WO_S); wo_b(-0.95, -0.77, 0.45, 0.62, -0.2, 0.42, m, WO_S); wo_b(0.77, 0.95, 0.45, 0.62, -0.2, 0.42, m, WO_S); }
static void wi_tv(WoRng *r) { (void)r; wo_b(-0.7, 0.7, 0, 0.5, -0.2, 0.2, WM_DARKWOOD, WO_S); wo_b(-0.15, 0.15, 0.5, 0.56, -0.08, 0.08, WM_METAL, WO_S); wo_b(-0.55, 0.55, 0.56, 1.2, -0.03, 0.02, WM_METAL, WO_S); }
static void wo_legs(double hx, double hz, double h, double t, int mat) { for (int i = 0; i < 4; i++) { const double x = (i & 1 ? 1 : -1) * (hx - t), z = (i & 2 ? 1 : -1) * (hz - t); wo_b(x - t, x + t, 0, h, z - t, z + t, mat, WO_S)->faces = WQ_ALL & ~(WQ_PY | WQ_NY); } }
static void wi_table(WoRng *r) { (void)r; const double h = WS(WS_TABLE); wo_legs(0.55, 0.35, h - 0.04, 0.03, WM_WOOD); wo_b(-0.55, 0.55, h - 0.04, h, -0.35, 0.35, WM_WOOD, WO_S);
    for (int k = -1; k <= 1; k += 2) { const WoF o = wo_enter(k * 0.3, 0, 0.42, 3.14159265); wo_legs(0.2, 0.2, 0.42, 0.02, WM_DARKWOOD); wo_b(-0.2, 0.2, 0.42, WS(WS_SEAT), -0.2, 0.2, WM_DARKWOOD, WO_S); wo_b(-0.2, 0.2, WS(WS_SEAT), 0.88, -0.2, -0.17, WM_DARKWOOD, WO_S); wo_leave(o); } }
static void wi_counter(WoRng *r) { (void)r; wo_b(-0.9, 0.9, 0, 0.87, -0.3, 0.27, WM_WHITE, WO_S); wo_b(-0.92, 0.92, 0.87, 0.9, -0.3, 0.3, WM_CURB, WO_S); wo_b(-0.6, -0.1, 0.9, 0.903, -0.18, 0.18, WM_CARB, WF_DECAL)->faces = WQ_PY; wo_cyl(-0.35, -0.24, 0.9, 1.15, 0.015, 1, 5, WM_CARB, WO_S); }
static void wi_stove(WoRng *r) { (void)r; wo_b(-0.28, 0.28, 0, 0.9, -0.3, 0.3, WM_CARB, WO_S); wo_b(-0.26, 0.26, 0.9, 0.915, -0.27, 0.27, WM_METAL, WO_S); wo_b(-0.22, 0.22, 0.25, 0.65, 0.3, 0.31, WM_METAL, WF_DECAL)->faces = WQ_PZ; }
static void wi_fridge(WoRng *r) { (void)r; wo_b(-0.33, 0.33, 0, 1.75, -0.33, 0.31, WM_WHITE, WO_S); wo_b(0.24, 0.27, 0.7, 1.2, 0.31, 0.33, WM_METAL, WO_S); }
static void wi_toilet(WoRng *r) { (void)r; wo_b(-0.19, 0.19, 0, 0.78, -0.33, -0.15, WM_CERAMIC, WO_S); wo_cyl(0, 0.08, 0, 0.42, 0.14, 1.35, 8, WM_CERAMIC, WO_S); }
static void wi_basin(WoRng *r) { (void)r; wo_b(-0.08, 0.08, 0, 0.72, -0.18, 0.0, WM_CERAMIC, WO_S); wo_b(-0.25, 0.25, 0.72, 0.86, -0.2, 0.2, WM_CERAMIC, WO_S); wo_cyl(0, -0.15, 0.86, 1.0, 0.012, 1, 5, WM_CARB, WO_S); }
static void wi_shower(WoRng *r) { (void)r; wo_b(-0.4, 0.4, 0, 0.05, -0.4, 0.4, WM_CERAMIC, WO_S); wo_b(-0.4, -0.385, 0.05, 1.9, -0.4, 0.4, WM_GLASS, WO_S); wo_cyl(0, -0.37, 0.05, 2.05, 0.012, 1, 5, WM_CARB, WO_S); wo_beam(WP_CYL, wo_v(0, 2.04, -0.37), wo_v(0, 2.0, -0.12), 0.012, 0, WM_CARB, WO_S); }
static void wi_shelf(WoRng *r) { (void)r; wo_b(-0.5, 0.5, 0, 1.8, -0.2, -0.17, WM_METAL, WO_S); for (int i = 0; i < 4; i++) { const double y = 0.1 + 0.45 * i; wo_b(-0.5, 0.5, y, y + 0.03, -0.17, 0.2, WM_METAL, WO_S); wo_b(-0.45 + 0.1 * (i % 2), 0.4, y + 0.03, y + 0.3, -0.12, 0.14, i % 3 == 0 ? WM_OCHRE : i % 3 == 1 ? WM_BLUEW : WM_ROSE, WO_S); } }
static void wi_till(WoRng *r) { (void)r; wo_b(-0.8, 0.8, 0, 0.95, -0.3, 0.3, WM_WOOD, WO_S); wo_b(0.3, 0.65, 0.95, 1.2, -0.15, 0.15, WM_METAL, WO_S); }
static void wi_desk(WoRng *r) { (void)r; const double h = WS(WS_TABLE); wo_b(-0.6, -0.57, 0, h - 0.03, -0.33, 0.3, WM_WOOD, WO_S); wo_b(0.57, 0.6, 0, h - 0.03, -0.33, 0.3, WM_WOOD, WO_S); wo_b(-0.6, 0.6, h - 0.03, h, -0.33, 0.33, WM_WOOD, WO_S); wo_b(-0.25, 0.25, h, h + 0.35, -0.25, -0.2, WM_METAL, WO_S);
    const WoF o = wo_enter(0, 0, 0.5, 3.14159265); wo_legs(0.21, 0.21, 0.42, 0.02, WM_METAL); wo_b(-0.21, 0.21, 0.42, WS(WS_SEAT), -0.21, 0.21, WM_FABRIC, WO_S); wo_b(-0.21, 0.21, WS(WS_SEAT), 0.9, -0.21, -0.17, WM_FABRIC, WO_S); wo_leave(o); }
enum { WI_BED, WI_NIGHT, WI_WARD, WI_SOFA, WI_TV, WI_TABLE, WI_COUNTER, WI_STOVE, WI_FRIDGE, WI_TOILET, WI_BASIN, WI_SHOWER, WI_SHELF, WI_TILL, WI_DESK, WI_N };
static const WoItem g_wi[WI_N] = {      /* a caixa cobre tambem as cadeiras: d conta para os dois lados a partir da parede */
    {"bed", 1.4, 1.96, 1.0, 0.5, wi_bed}, {"nightstand", 0.44, 0.4, 0.5, 0.1, wi_night}, {"wardrobe", 1.5, 0.58, 2.1, 0.55, wi_wardrobe}, {"sofa", 1.9, 0.84, 0.85, 0.5, wi_sofa}, {"tv_stand", 1.4, 0.4, 1.2, 0.5, wi_tv},
    {"table", 1.1, 0.98, 0.75, 0.4, wi_table}, {"counter", 1.84, 0.6, 1.15, 0.6, wi_counter}, {"stove", 0.56, 0.62, 0.92, 0.6, wi_stove}, {"fridge", 0.66, 0.66, 1.75, 0.6, wi_fridge}, {"toilet", 0.4, 0.66, 0.78, 0.4, wi_toilet},
    {"basin", 0.5, 0.4, 1.0, 0.4, wi_basin}, {"shower", 0.8, 0.8, 2.05, 0.3, wi_shower}, {"shelf", 1.0, 0.4, 1.8, 0.7, wi_shelf}, {"till", 1.6, 0.6, 1.2, 0.6, wi_till}, {"desk", 1.2, 1.06, 1.1, 0.3, wi_desk},
};
/* distancia da origem as costas do movel, para encosta-lo na parede */
static double wo_item_back(int k) { return k == WI_BED ? 0.98 : k == WI_NIGHT ? 0.2 : k == WI_WARD ? 0.29 : k == WI_SOFA ? 0.42 : k == WI_TV ? 0.2 : k == WI_TABLE ? 0.35 : k == WI_COUNTER || k == WI_STOVE || k == WI_TILL ? 0.3 : k == WI_FRIDGE || k == WI_TOILET || k == WI_DESK ? 0.33 : k == WI_SHOWER ? 0.4 : 0.2; }

/* ---- rua ---- */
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
