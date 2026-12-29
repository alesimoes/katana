/* ---------- body/world_items.c: moveis, loucas, eletros e objetos de dentro de casa ----------
 * Cada funcao desenha no referencial corrente: meio da largura em x = 0, costas em z = 0, frente em +Z, piso em y = 0; w e a largura pedida.
 * As formas saem de world_shape.c; a colisao de cada movel sao poucas caixas (wq_solid). Medidas de moveis reais, em metros. */
typedef struct { const char *name; double w, d, h, front; void (*draw)(WoRng *, double); } WoItem;      /* front: espaco livre a frente para usar */
static struct { int wood, wood2, sofa, cloth, cloth2, cab, metal, rug; } g_wp;      /* uma paleta por construcao: os comodos combinam */
static int g_wi_opt;      /* opcoes de quem pede: cozinha 1 pia, 2 armario de cima, 4 cooktop; box 1 vidro do lado -X, 2 do lado +X; mesa: cadeiras */
#define WO_FULL (g_wo_fine > 0)
static void wo_palette(WoRng *r) {
    static const int sofa[4] = {WM_SOFAG, WM_SOFAT, WM_LEATH, WM_SOFAG}, cl[4] = {WM_CLOTHR, WM_CLOTHM, WM_CLOTHN, WM_CLOTHR}, met[3] = {WM_BRASS, WM_BLACKM, WM_CHROME}; const int k = wo_i(r, 0, 3);
    g_wp.wood = wo_chance(r, 0.6) ? WM_OAK : WM_WALNUT; g_wp.wood2 = g_wp.wood == WM_OAK ? WM_WALNUT : WM_OAK; g_wp.sofa = sofa[k]; g_wp.cloth = sofa[k] == WM_LEATH ? WM_CLOTHN : cl[k]; g_wp.cloth2 = k == 1 ? WM_CLOTHR : WM_CLOTHM;
    g_wp.cab = wo_chance(r, 0.4) ? WM_LACQG : WM_LACQ; g_wp.metal = met[wo_i(r, 0, 2)]; g_wp.rug = wo_chance(r, 0.7) ? WM_RUGA : WM_RUGB;
}
/* ---- objetos pequenos: x, y, z do meio da base ---- */
static void wd_books(WoRng *r, double x0, double x1, double y, double z, double hmax, double depth) {      /* fileira em pe, lombada para +Z */
    static const int m[8] = {WM_CLOTHR, WM_CLOTHN, WM_PAPER, WM_CLOTHM, WM_SAGE, WM_BLACKP, WM_DUSK, WM_RUGA};
    for (double x = x0; x < x1 - 0.045;) { const double t = wo_r(r, 0.016, 0.044), h = hmax * wo_r(r, 0.68, 0.96), d = depth * wo_r(r, 0.75, 1); const int c = m[wo_i(r, 0, 7)], lean = wo_chance(r, 0.06) && x + t + 0.05 < x1; const WoTilt o = wq_push(x + t / 2 + (lean ? 0.02 : 0), y, z - depth, 0, 0, lean ? -8 : 0);
        wq_b(c, -t / 2, t / 2, 0, h, 0, d); if (g_wo_fine > 1) { wq_b(WM_PAPER, -t / 2 + 0.003, t / 2 - 0.003, h - 0.004, h + 0.0004, 0.002, d - 0.006); wq_b(wo_chance(r, 0.5) ? WM_BRASS : WM_PAPER, -t / 2 + 0.002, t / 2 - 0.002, h * 0.72, h * 0.8, d - 0.002, d + 0.0006); }
        wq_pop(o); x += t + 0.0015 + (lean ? 0.03 : 0); }
}
static void wd_stack(WoRng *r, double x, double y, double z, int n) {      /* livros deitados */
    static const int m[5] = {WM_CLOTHN, WM_PAPER, WM_CLOTHR, WM_SAGE, WM_CLOTHM};
    for (int i = 0; i < n; i++) { const double w = wo_r(r, 0.1, 0.13), d = wo_r(r, 0.075, 0.1), h = wo_r(r, 0.018, 0.034); const WoTilt o = wq_push(x, y, z, wo_r(r, -14, 14), 0, 0); wq_rbox(m[wo_i(r, 0, 4)], -w, w, 0, 0.003, -d, d, 0.001, 1); wq_b(WM_PAPER, -w + 0.004, w - 0.004, 0.003, h - 0.003, -d + 0.004, d - 0.004); wq_rbox(m[wo_i(r, 0, 4)], -w, w, h - 0.003, h, -d, d, 0.001, 1); wq_pop(o); y += h; }
}
static void wd_vase(WoRng *r, double x, double y, double z, double h, int stems) {
    static const int m[5] = {WM_CERAMIC, WM_POT, WM_BLACKP, WM_SAGE, WM_DUSK}; const double b = h * wo_r(r, 0.24, 0.36), k = wo_r(r, 0.35, 0.6);
    const double p[10][2] = {{0, y}, {b * 0.55, y}, {b * 0.85, y + h * 0.18}, {b, y + h * 0.4}, {b * 0.8, y + h * 0.68}, {b * k, y + h * 0.85}, {b * k * 1.15, y + h}, {b * k * 0.95, y + h}, {b * k * 0.8, y + h * 0.84}, {0, y + h * 0.8}}; wq_lathe(m[wo_i(r, 0, 4)], x, z, p, 10, 20);
    for (int i = 0; i < stems; i++) { const double a = wo_r(r, 0, 6.28), l = h * wo_r(r, 0.8, 1.5), s = h * wo_r(r, 0.2, 0.5); const WoV t = wo_v(x + cos(a) * s, y + h + l, z + sin(a) * s); wq_bend(WM_BARK, wo_v(x, y + h * 0.82, z), wo_v(x, y + h + l * 0.6, z), t, 0.002, 6, 5); for (int k2 = 0; k2 < 5; k2++) { const double q = 0.5 + k2 * 0.12; wq_puff(i & 1 ? WM_DRY : WM_LEAF2, wo_lerp(x, t.x, q * q), wo_lerp(y + h, t.y, q), wo_lerp(z, t.z, q * q), 0.012, 0.02, 0.012, 1, 1, 8, 5); } }
}
static void wd_bowl(double x, double y, double z, double r, int m, int fruit) {
    const double p[8][2] = {{0, y}, {r * 0.4, y}, {r * 0.45, y + 0.01}, {r * 0.85, y + r * 0.3}, {r, y + r * 0.55}, {r * 0.95, y + r * 0.55}, {r * 0.75, y + r * 0.28}, {0, y + 0.018}}; wq_lathe(m, x, z, p, 8, 24);
    if (fruit) for (int i = 0; i < 5; i++) wq_ball(i % 3 ? WM_CLOTHM : WM_RED, x + r * 0.42 * cos(i * 1.4), y + r * 0.48 + 0.02 * (i == 4), z + r * 0.42 * sin(i * 1.4), r * 0.27, 12);
}
static void wd_mug(double x, double y, double z, int m) { const double p[7][2] = {{0, y}, {0.034, y}, {0.039, y + 0.01}, {0.04, y + 0.09}, {0.036, y + 0.09}, {0.035, y + 0.012}, {0, y + 0.012}}; wq_lathe(m, x, z, p, 7, 16); wq_bend(m, wo_v(x + 0.038, y + 0.075, z), wo_v(x + 0.085, y + 0.045, z), wo_v(x + 0.038, y + 0.02, z), 0.005, 6, 6); }
/* abajur: base torneada, cupula e a lampada de verdade */
static void wd_lamp(WoRng *r, double x, double y, double z, double h, double cd) {
    const double c = h * 0.3, t = y + h, s = h * 0.36, lo = t - h * 0.42; const int m = wo_chance(r, 0.5) ? g_wp.metal : WM_CERAMIC;
    const double p[7][2] = {{0, y}, {c * 0.62, y}, {c * 0.6, y + 0.015}, {c * 0.2, y + 0.04}, {c * 0.42, y + h * 0.26}, {c * 0.12, y + h * 0.5}, {0.006, y + h * 0.6}}; wq_lathe(m, x, z, p, 7, 20);
    const double q[6][2] = {{s, lo}, {s * 0.72, t}, {s * 0.7, t}, {s * 0.98, lo + 0.002}, {s, lo}, {s, lo + 0.0005}}; wq_lathe(WM_SHADE, x, z, q, 4, 28); wq_ball(WM_BULB, x, lo + h * 0.16, z, 0.03, 10); wo_light(x, lo + h * 0.16, z, cd, 7);
}
static void wd_leaf(int m, WoV base, double yaw, double rise, double len, double wid, double droop) {      /* folha arqueada, dupla face pelo material */
    enum { U = 5, V = 9 }; WoV p[U * V]; const int nv = g_wo_fine > 1 ? V : 5; const double cy = cos(yaw), sy = sin(yaw);
    for (int j = 0; j < nv; j++) { const double t = (double)j / (nv - 1), a = len * t * cos(rise) + 0, y = len * t * sin(rise) - droop * t * t * len, w = wid * sin(3.05 * pow(t, 0.75) + 0.09) * (1 - 0.15 * t); for (int i = 0; i < U; i++) { const double s = (i - 2) / 2.0, k = fabs(s) * w * 0.35; p[j * U + i] = wo_v(base.x + cy * a - sy * s * w, base.y + y + k, base.z + sy * a + cy * s * w); } }
    wq_grid(m, p, U, nv, 0, 0);
}
static void wi_plant(WoRng *r, double w) {
    (void)w; const double h = wo_r(r, 0.3, 0.38), R = 0.17; const int kind = wo_i(r, 0, 2); wq_solid(-0.18, 0.18, 0, 1.1, 0.04, 0.4, WM_POT);
    const double p[9][2] = {{0, 0}, {R * 0.72, 0}, {R * 0.78, 0.01}, {R, h * 0.85}, {R * 1.06, h * 0.86}, {R * 1.06, h}, {R * 0.96, h}, {R * 0.9, h * 0.86}, {0, h * 0.85}}; wq_lathe(wo_chance(r, 0.5) ? WM_POT : WM_CERAMIC, 0, 0.22, p, 9, 28); wq_disc(WM_SOIL, 0, h * 0.84, 0.22, R * 0.94, 0.02, 16);
    const int n = g_wo_fine > 1 ? 26 : g_wo_fine ? 14 : 6;
    if (kind == 0) for (int i = 0; i < n; i++) wd_leaf(i & 1 ? WM_LEAF : WM_LEAF2, wo_v(0, h * 0.86, 0.22), i * 2.4, wo_r(r, 1.0, 1.45), wo_r(r, 0.45, 0.85), 0.045, wo_r(r, 0.15, 0.5));      /* espada larga */
    else {      /* tronco com folhas redondas em volta (ficus), ou hastes longas com folha na ponta */
        const int st = kind == 1 ? 1 : 6;
        for (int s = 0; s < st; s++) { const double a = s * 1.05, sp = kind == 1 ? 0.03 : wo_r(r, 0.12, 0.2), H = kind == 1 ? 1.35 : wo_r(r, 0.7, 1.2); const WoV t = wo_v(cos(a) * sp, H, 0.22 + sin(a) * sp); wq_bend(WM_BARK, wo_v(0, h * 0.84, 0.22), wo_v(0, H * 0.7, 0.22), t, kind == 1 ? 0.012 : 0.005, 8, 6);
            const int nl = kind == 1 ? n : 3; for (int i = 0; i < nl; i++) { const double q = kind == 1 ? 0.42 + 0.58 * i / nl : 0.9 + 0.05 * i; wd_leaf(i % 3 ? WM_LEAF : WM_LEAF2, wo_v(t.x * q, h + (H - h) * q, 0.22 + (t.z - 0.22) * q), i * 2.4 + s, wo_r(r, 0.2, 0.9), kind == 1 ? wo_r(r, 0.18, 0.28) : wo_r(r, 0.26, 0.36), kind == 1 ? 0.055 : 0.085, wo_r(r, 0.3, 0.7)); } }
    }
}
/* ---- marcenaria ---- */
static void wd_knob(double x, double y, double z) { const double r = 0.012; wq_bar(g_wp.metal, x, y, z, x, y, z + 0.014, 0.005, 0.005, 8); wq_puff(g_wp.metal, x, y, z + 0.021, r, r, r * 0.8, 1, 1, 12, 7); }
static void wd_pull(double x, double y, double z, double l, int vert) { const double a = vert ? 0 : l / 2, b = vert ? l / 2 : 0; if (!WO_FULL) return; wq_bar(g_wp.metal, x - a, y - b, z + 0.026, x + a, y + b, z + 0.026, 0.0055, 0.0055, 8); for (int k = -1; k <= 1; k += 2) wq_bar(g_wp.metal, x + k * a * 0.8, y + k * b * 0.8, z, x + k * a * 0.8, y + k * b * 0.8, z + 0.026, 0.0045, 0.0045, 6); }
/* frente de porta ou gaveta com quadro em volta e almofada rebaixada; h baixo: lisa */
static void wd_front(int m, double x0, double x1, double y0, double y1, double z, int shaker) {
    const double g = 0.0015, t = 0.019, f = 0.055; x0 += g; x1 -= g; y0 += g; y1 -= g;
    if (!shaker || !WO_FULL || y1 - y0 < 0.2 || x1 - x0 < 0.2) { wq_rbox(m, x0, x1, y0, y1, z, z + t, 0.002, 1); return; }
    wq_rbox(m, x0, x0 + f, y0, y1, z, z + t, 0.002, 1); wq_rbox(m, x1 - f, x1, y0, y1, z, z + t, 0.002, 1); wq_rbox(m, x0 + f, x1 - f, y0, y0 + f, z, z + t, 0.002, 1); wq_rbox(m, x0 + f, x1 - f, y1 - f, y1, z, z + t, 0.002, 1); wq_b(m, x0 + f, x1 - f, y0 + f, y1 - f, z, z + t - 0.009);
}
static void wd_legs4(int m, double hx, double z0, double z1, double h, double r0, double r1, double splay) { for (int i = 0; i < 4; i++) { const double x = i & 1 ? hx : -hx, z = i & 2 ? z1 : z0, sx = i & 1 ? splay : -splay, sz = i & 2 ? splay : -splay; wq_bar(m, x + sx, 0, z + sz, x, h, z, r0, r1, 10); } }
static void wi_night(WoRng *r, double w) {
    const double h = w / 2, d = 0.4, m = g_wp.wood; wq_solid(-h, h, 0, 0.55, 0, d, WM_WOOD); const int M = (int)m;
    wd_legs4(M, h - 0.04, 0.05, d - 0.05, 0.17, 0.009, 0.016, 0.012); wq_r(M, -h, h, 0.16, 0.182, 0, d); wq_r(M, -h, -h + 0.02, 0.182, 0.53, 0, d); wq_r(M, h - 0.02, h, 0.182, 0.53, 0, d); wq_rbox(M, -h - 0.006, h + 0.006, 0.53, 0.552, 0, d + 0.006, 0.006, 2); wq_b(M, -h + 0.02, h - 0.02, 0.182, 0.53, 0.004, d - 0.03);
    wd_front(M, -h + 0.02, h - 0.02, 0.184, 0.355, d - 0.03, 0); wd_front(M, -h + 0.02, h - 0.02, 0.357, 0.528, d - 0.03, 0); wd_knob(0, 0.27, d - 0.011); wd_knob(0, 0.443, d - 0.011);
    wd_lamp(r, -0.04, 0.552, 0.19, 0.44, 14); if (WO_FULL) { wd_stack(r, h - 0.13, 0.552, 0.25, 2); }
}
static void wi_wardrobe(WoRng *r, double w) {
    const double h = w / 2, d = 0.58, H = 2.25; const int m = wo_chance(r, 0.5) ? g_wp.wood : WM_LACQ, n = (int)(w / 0.52 + 0.5); wq_solid(-h, h, 0, H, 0, d, WM_WOOD);
    wq_b(m, -h + 0.01, h - 0.01, 0, 0.08, 0.01, d - 0.05); wq_r(m, -h, h, 0.08, H - 0.05, 0, d - 0.021); wq_rbox(m, -h - 0.015, h + 0.015, H - 0.05, H, 0, d + 0.015, 0.008, 2);
    for (int i = 0; i < n; i++) { const double a = -h + w * i / n, b = -h + w * (i + 1) / n; wd_front(m, a, b, 0.085, H - 0.055, d - 0.021, 1); if (n > 2 && i == n / 2 && (n & 1)) { wq_b(WM_MIRROR, a + 0.058, b - 0.058, 0.145, H - 0.115, d - 0.013, d - 0.0105); } wd_pull((i & 1) ? a + 0.03 : b - 0.03, 1.05, d - 0.002, 0.22, 1); }
}
static void wi_dresser(WoRng *r, double w) {
    const double h = w / 2, d = 0.45, H = 0.8; const int m = g_wp.wood; wq_solid(-h, h, 0, H, 0, d, WM_WOOD);
    wd_legs4(m, h - 0.06, 0.06, d - 0.06, 0.14, 0.011, 0.019, 0.015); wq_r(m, -h, h, 0.13, H - 0.024, 0, d - 0.02); wq_rbox(m, -h - 0.01, h + 0.01, H - 0.024, H, 0, d + 0.008, 0.007, 2);
    for (int j = 0; j < 3; j++) for (int i = 0; i < 2; i++) { const double a = i ? 0.004 : -h + 0.012, b = i ? h - 0.012 : -0.004, y0 = 0.142 + j * 0.21; wd_front(m, a, b, y0, y0 + 0.206, d - 0.02, 0); for (int k = -1; k <= 1; k += 2) wd_knob((a + b) / 2 + k * (b - a) * 0.27, y0 + 0.105, d - 0.001); }
    if (WO_FULL) { wd_vase(r, -h + 0.16, H, 0.2, 0.24, 5); wd_stack(r, h - 0.2, H, 0.22, 3); wd_bowl(h - 0.2, H + 0.085, 0.22, 0.06, WM_BRASS, 0);
        const double R = 0.36, cy = 1.45; const int M = g_wp.metal; const WoTilt o = wq_push(0, cy, 0, 0, 90, 0); { const double p[6][2] = {{R, 0.0}, {R + 0.02, 0.002}, {R + 0.02, 0.024}, {R + 0.008, 0.03}, {R, 0.022}, {R, 0.0}}; wq_lathe(M, 0, 0, p, 6, 48); wq_disc(WM_MIRROR, 0, 0.006, 0, R, 0.006, 48); } wq_pop(o); }
}
static void wi_sideboard(WoRng *r, double w) {
    const double h = w / 2, d = 0.44, H = 0.82; const int m = g_wp.wood, n = (int)(w / 0.42); wq_solid(-h, h, 0, H, 0, d, WM_WOOD);
    wd_legs4(g_wp.metal, h - 0.08, 0.06, d - 0.06, 0.18, 0.009, 0.012, 0.0); wq_r(m, -h, h, 0.17, H, 0, d - 0.018);
    for (int i = 0; i < n; i++) { const double a = -h + 0.018 + (w - 0.036) * i / n, b = -h + 0.018 + (w - 0.036) * (i + 1) / n; if (!WO_FULL) { wq_b(m, a + 0.002, b - 0.002, 0.19, H - 0.02, d - 0.018, d); continue; } for (double x = a + 0.004; x < b - 0.012; x += 0.021) wq_rbox(m, x, x + 0.016, 0.19, H - 0.02, d - 0.018, d - 0.002, 0.005, 1); }      /* frente canelada */
    if (WO_FULL) { wd_vase(r, -h + 0.2, H, 0.2, 0.32, 7); wd_bowl(h * 0.15, H, 0.22, 0.13, WM_CERAMIC, 0); wd_lamp(r, h - 0.2, H, 0.2, 0.5, 14); }
}
static void wi_console(WoRng *r, double w) {
    const double h = w / 2, d = 0.28, H = 0.8; const int m = g_wp.wood, k = g_wp.metal == WM_CHROME ? WM_BLACKM : g_wp.metal; wq_solid(-h, h, 0, H, 0, d, WM_WOOD);
    for (int i = 0; i < 4; i++) { const double x = i & 1 ? h - 0.012 : -h + 0.012, z = i & 2 ? d - 0.012 : 0.012; wq_b(k, x - 0.01, x + 0.01, 0, H - 0.03, z - 0.01, z + 0.01); }
    for (int i = 0; i < 2; i++) { const double x = i ? h - 0.012 : -h + 0.012; wq_b(k, x - 0.01, x + 0.01, 0.16, 0.18, 0.022, d - 0.022); } wq_rbox(m, -h, h, H - 0.03, H, 0, d, 0.005, 2); wq_r(m, -h + 0.022, h - 0.022, 0.18, 0.2, 0.004, d - 0.004);
    if (WO_FULL) { wd_lamp(r, -h + 0.15, H, 0.14, 0.42, 12); wd_bowl(h * 0.2, H, 0.14, 0.09, WM_BRASS, 0); wd_stack(r, h - 0.18, H, 0.14, 2); for (int i = 0; i < 2; i++) { const double x = i ? 0.2 : -0.18; wq_rbox(WM_RUGA, x - 0.15, x + 0.15, 0.2, 0.4, 0.03, d - 0.02, 0.03, 2); }
        const double y0 = 1.12, y1 = 1.92, a = 0.3; wq_frame(g_wp.metal, -a, a, y0, y1, 0.0, 0.025, 0.025); wq_b(WM_MIRROR, -a + 0.02, a - 0.02, y0 + 0.02, y1 - 0.02, 0.004, 0.01); }
}
/* ---- estofados ---- */
static void wd_seat(int m, double w, int seats, WoRng *r, double d) {      /* sofa e poltrona: base, assentos, encostos inclinados, bracos, pes */
    const double h = w / 2, arm = seats > 1 ? 0.17 : 0.13, in = w - 2 * arm, s = in / seats, H = 0.8;
    wd_legs4(g_wp.wood2, h - 0.09, 0.09, d - 0.09, 0.13, 0.012, 0.02, 0.015); wq_rbox(m, -h + 0.02, h - 0.02, 0.12, 0.29, 0.03, d - 0.03, 0.03, 3);
    for (int k = -1; k <= 1; k += 2) wq_rbox(m, k > 0 ? h - arm : -h, k > 0 ? h : -h + arm, 0.115, 0.6, 0.02, d - 0.01, 0.055, 4);
    { const WoTilt o = wq_push(0, 0.2, 0.0, 0, -7, 0); wq_rbox(m, -h + arm * 0.7, h - arm * 0.7, 0, H - 0.2, 0.075, 0.24, 0.06, 4); wq_pop(o); }
    for (int i = 0; i < seats; i++) {
        const double x = -in / 2 + s * (i + 0.5), cz = 0.2 + (d - 0.2) / 2; wq_puff(m, x, 0.365, cz + 0.015, s / 2 - 0.003, 0.085, (d - 0.21) / 2, 0.14, 0.32, 48, 14);
        const WoTilt o = wq_push(x, 0.43, 0.26, 0, -13, 0); wq_puff(m, 0, 0.215, 0.03, s / 2 - 0.006, 0.225, 0.095, 0.3, 0.5, 44, 18); wq_pop(o);
    }
    if (WO_FULL) for (int k = -1; k <= 1; k += 2) { if (seats == 1 && k < 0) break; const int c = k < 0 ? g_wp.cloth : g_wp.cloth2; const double q = seats == 1 ? 0 : k * (in / 2 - 0.2); const WoTilt o = wq_push(q, 0.46, 0.36, k * -14, -24, k * wo_r(r, 3, 10)); wq_puff(c, 0, 0.19, 0, 0.215, 0.2, 0.065, 0.42, 0.8, 36, 16); wq_pop(o); if (seats > 2) { const WoTilt o2 = wq_push(k * (in / 2 - 0.5), 0.46, 0.37, k * -5, -26, wo_r(r, -6, 6)); wq_puff(WM_SHEET, 0, 0.17, 0, 0.19, 0.175, 0.06, 0.42, 0.8, 36, 16); wq_pop(o2); } }
}
static void wd_cloth(int m, double x0, double x1, double z0, double z1, double top, double dropx, double dropz, uint64_t seed, double amp, int nx, int nz) {
    /* pano sobre uma caixa: cai dos dois lados em x e na frente em z, com pregas */
    if (!WO_FULL) { wq_b(m, x0 - 0.01, x1 + 0.01, top - 0.2, top, z0, z1 + 0.01); return; } if (g_wo_fine < 2) { nx = nx / 2 + 1; nz = nz / 2 + 1; }
    WoV *p = wo_alloc((size_t)nx * (size_t)nz * sizeof *p); const double W = x1 - x0, L = W + 2 * dropx, D = z1 - z0 + dropz, R = 0.05;
#define WD_FOLD(s, len, out, dn) do { const double e_ = (s) - (len); if (e_ <= -R) { out = (s); dn = 0; } else { const double a_ = wo_clamp((e_ + R) / (1.5708 * R), 0, 1) * 1.5708; out = (len) - R + R * sin(a_); dn = R * (1 - cos(a_)) + wo_max(0, e_ + R - 1.5708 * R); } } while (0)
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        const double s = L * i / (nx - 1) - L / 2, t = D * j / (nz - 1), as = fabs(s); double ox, dx, oz, dz; WD_FOLD(as, W / 2, ox, dx); WD_FOLD(t, z1 - z0, oz, dz);
        const double wx = wo_noise(seed, s * 5, t * 5) * amp + wo_noise(seed + 9, s * 13, t * 11) * amp * 0.35, hang = wo_max(dx, dz), wave = hang * 0.09 * sin((dx > dz ? t : s) * 24 + wo_noise(seed + 3, s * 3, t * 3) * 3); const double sg = s < 0 ? -1 : 1;
        p[j * nx + i] = wo_v((x0 + x1) / 2 + sg * (ox + (dx > dz ? wave + 0.012 * (dx > 0) : 0)), top - hang + (hang < 0.01 ? wx : 0), z0 + oz + (dz >= dx && dz > 0 ? wave + 0.012 : 0));
    }
#undef WD_FOLD
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx / 2; i++) { const WoV t = p[j * nx + i]; p[j * nx + i] = p[j * nx + nx - 1 - i]; p[j * nx + nx - 1 - i] = t; }      /* linha crescente em -x: a normal da grade fica para cima */
    wq_grid(m, p, nx, nz, 0, 1); wo_free(p);
}
static void wi_bed(WoRng *r, double w) {
    const double h = w / 2, d = 2.12; const int up = wo_chance(r, 0.6), fr = up ? g_wp.sofa : g_wp.wood; const uint64_t sd = wo_rand(r); wq_solid(-h, h, 0, 0.56, 0.0, d, WM_LINEN); wq_solid(-h, h, 0.56, 1.12, 0, 0.09, WM_WOOD);
    wd_legs4(g_wp.wood2, h - 0.09, 0.12, d - 0.1, 0.15, 0.016, 0.024, 0.01);
    if (up) { const int n = (int)(w / 0.2); for (int i = 0; i < n; i++) wq_puff(fr, -h + w * (i + 0.5) / n, 0.66, 0.055, w / n / 2 + 0.001, 0.46, 0.045, 0.35, 0.18, 20, 16); wq_b(fr, -h + 0.01, h - 0.01, 0.16, 1.1, 0.004, 0.05); }
    else { wq_rbox(fr, -h, h, 0.14, 1.12, 0.005, 0.045, 0.012, 2); for (int i = 0; i < 2 && WO_FULL; i++) wq_frame(fr, i ? 0.02 : -h + 0.05, i ? h - 0.05 : -0.02, 0.62, 1.06, 0.045, 0.03, 0.014); }
    wq_rbox(fr, -h, h, 0.14, 0.31, 0.06, d, 0.02, 3); wq_puff(WM_SHEET, 0, 0.415, 0.08 + (d - 0.11) / 2, h - 0.025, 0.125, (d - 0.12) / 2, 0.1, 0.2, 44, 14);
    const double top = 0.565; wd_cloth(WM_SHEET, -h - 0.028, h + 0.028, 0.62, d + 0.02, top, 0.31, 0.3, sd, 0.011, 46, 40); if (WO_FULL) { wd_cloth(WM_CURT, -h - 0.036, h + 0.036, 0.6, 0.86, top + 0.022, 0.24, 0, sd + 1, 0.006, 40, 8); wd_cloth(g_wp.cloth, -h - 0.046, h + 0.046, d - 0.72, d - 0.28, top + 0.02, 0.26, 0, sd + 2, 0.008, 44, 14); }
    for (int k = -1; k <= 1; k += 2) { if (w < 1.2 && k > 0) break; const double x = w < 1.2 ? 0 : k * h * 0.49; { const WoTilt o = wq_push(x, 0.53, 0.42, 0, -58, 0); wq_puff(WM_SHEET, 0, 0.1, 0, wo_min(0.34, h * 0.46), 0.22, 0.075, 0.4, 0.75, 40, 16); wq_pop(o); } if (WO_FULL) { const WoTilt o = wq_push(x, 0.56, 0.23, 0, -20, 0); wq_puff(k < 0 ? g_wp.cloth : g_wp.cloth, 0, 0.2, 0, wo_min(0.31, h * 0.43), 0.22, 0.07, 0.4, 0.75, 40, 16); wq_pop(o); } }
    if (WO_FULL) { const WoTilt o = wq_push(0, 0.6, 0.54, 0, -38, 0); wq_puff(g_wp.cloth2, 0, 0.12, 0, 0.25, 0.14, 0.06, 0.4, 0.8, 36, 16); wq_pop(o); }
}
static void wi_sofa(WoRng *r, double w) { wq_solid(-w / 2, w / 2, 0, 0.45, 0, 0.94, WM_FABRIC); wq_solid(-w / 2, w / 2, 0.45, 0.8, 0, 0.26, WM_FABRIC); wd_seat(g_wp.sofa, w, w > 1.95 ? 3 : 2, r, 0.94); }
static void wi_armchair(WoRng *r, double w) { wq_solid(-w / 2, w / 2, 0, 0.45, 0, 0.84, WM_FABRIC); wq_solid(-w / 2, w / 2, 0.45, 0.8, 0, 0.26, WM_FABRIC); wd_seat(g_wp.sofa == WM_SOFAG ? g_wp.cloth : WM_SOFAG, w, 1, r, 0.84); }
static void wd_chair(int m, int seat) {      /* cadeira de jantar: pes conicos, assento estofado, encosto curvo. Origem no meio do assento, encosto em -Z */
    const double s = WS(WS_SEAT); if (!WO_FULL) { wd_legs4(m, 0.18, -0.18, 0.18, s - 0.04, 0.012, 0.015, 0.01); wq_b(seat, -0.21, 0.21, s - 0.04, s, -0.21, 0.21); wq_b(m, -0.2, 0.2, 0.6, 0.84, -0.22, -0.2); return; }
    wd_legs4(m, 0.17, -0.16, 0.17, s - 0.05, 0.0095, 0.016, 0.03); wq_rbox(m, -0.2, 0.2, s - 0.065, s - 0.04, -0.19, 0.2, 0.008, 2); wq_puff(seat, 0, s - 0.018, 0.005, 0.225, 0.03, 0.215, 0.3, 0.55, 36, 10);
    for (int k = -1; k <= 1; k += 2) wq_bend(m, wo_v(k * 0.17, s - 0.06, -0.165), wo_v(k * 0.185, s + 0.2, -0.19), wo_v(k * 0.19, 0.84, -0.25), 0.0115, 8, 8);
    for (int side = 0; side < 2; side++) { enum { U = 11, V = 4 }; WoV p[U * V]; for (int j = 0; j < V; j++) for (int i = 0; i < U; i++) { const double u = (i / (double)(U - 1) * 2 - 1) * (side ? -1 : 1), y = 0.66 + 0.19 * j / (V - 1); p[j * U + i] = wo_v(u * 0.205, y - 0.02 * u * u * (j == V - 1), -0.262 + 0.045 * u * u - (y - 0.75) * 0.13 + (side ? -0.009 : 0.009)); } wq_grid(m, p, U, V, 0, 0); }
    { WoV e[11]; for (int i = 0; i < 11; i++) { const double u = i / 5.0 - 1; e[i] = wo_v(u * 0.205, 0.85 - 0.02 * u * u, -0.275 + 0.045 * u * u); } wq_tube(m, e, 11, 0.0095, 0.0095, 8); }
}
static void wi_table(WoRng *r, double w) {      /* mesa posta com cadeiras: a caixa cobre as cadeiras tambem (d = 0,9 + 2 x 0,42) */
    const double H = WS(WS_TABLE), D = 0.9, cz = 0.87, h = w / 2; const int m = g_wp.wood, n = w > 1.95 ? 3 : w > 1.25 ? 2 : 1, wood = wo_chance(r, 0.5) ? g_wp.wood : WM_BLACKM, seat = g_wp.sofa == WM_LEATH ? WM_LEATH : WM_SOFAG;
    wq_solid(-h, h, H - 0.06, H, cz - D / 2, cz + D / 2, WM_WOOD); wq_solid(-h + 0.06, h - 0.06, 0, H - 0.06, cz - 0.3, cz + 0.3, WM_WOOD);
    wq_rbox(m, -h, h, H - 0.034, H, cz - D / 2, cz + D / 2, 0.012, 3); wq_b(m, -h + 0.12, h - 0.12, H - 0.1, H - 0.034, cz - D / 2 + 0.1, cz - D / 2 + 0.12); wq_b(m, -h + 0.12, h - 0.12, H - 0.1, H - 0.034, cz + D / 2 - 0.12, cz + D / 2 - 0.1); wd_legs4(m, h - 0.13, cz - D / 2 + 0.11, cz + D / 2 - 0.11, H - 0.034, 0.017, 0.032, 0.03);
    for (int k = -1; k <= 1; k += 2) for (int i = 0; i < n; i++) {
        const double x = n == 1 ? 0 : -h + 0.36 + (w - 0.72) * i / (n - 1), z = cz + k * (D / 2 + 0.17); const WoTilt o = wq_push(x, 0, z, k > 0 ? 180 : 0, 0, 0); wd_chair(wood, seat); wq_pop(o); wq_solid(x - 0.21, x + 0.21, 0, 0.45, z - 0.21, z + 0.21, WM_WOOD); wq_solid(x - 0.2, x + 0.2, 0.45, 0.85, k > 0 ? z + 0.17 : z - 0.24, k > 0 ? z + 0.24 : z - 0.17, WM_WOOD);
        if (g_wo_fine > 1) { const double pz = cz + k * 0.27; wq_rbox(WM_RUGA, x - 0.21, x + 0.21, H, H + 0.003, pz - 0.15, pz + 0.15, 0.001, 1); { const double y = H + 0.003, p[7][2] = {{0, y}, {0.08, y}, {0.13, y + 0.014}, {0.134, y + 0.017}, {0.128, y + 0.018}, {0.082, y + 0.006}, {0, y + 0.006}}; wq_lathe(WM_CERAMIC, x, pz, p, 7, 32); }
            for (int q = -1; q <= 1; q += 2) wq_rbox(WM_STEEL, x + q * 0.165 - 0.006, x + q * 0.165 + 0.006, H + 0.003, H + 0.006, pz - 0.09, pz + 0.09, 0.001, 1); { const double gx = x + 0.15, gz = pz - k * 0.13, p[6][2] = {{0, H}, {0.03, H}, {0.034, H + 0.1}, {0.031, H + 0.1}, {0.028, H + 0.012}, {0, H + 0.012}}; wq_lathe(WM_GLASS, gx, gz, p, 6, 16); } }
    }
    if (WO_FULL) { wq_rbox(WM_RUGA, -h * 0.6, h * 0.6, H, H + 0.003, cz - 0.08, cz + 0.08, 0.001, 1); wd_vase(r, 0, H + 0.003, cz, 0.24, 9); if (w > 1.5) wd_bowl(0.33, H + 0.003, cz, 0.12, g_wp.wood2, 1); }
}
static void wi_coffee(WoRng *r, double w) {
    const double h = w / 2, d = 0.6, H = 0.4; wq_solid(-h, h, 0, H, 0, d, WM_WOOD);
    if (wo_chance(r, 0.5)) { wq_rbox(g_wp.wood, -h, h, H - 0.04, H, 0, d, 0.018, 3); wq_rbox(g_wp.wood, -h + 0.08, h - 0.08, 0.13, 0.15, 0.06, d - 0.06, 0.006, 2); wd_legs4(g_wp.wood, h - 0.08, 0.08, d - 0.08, H - 0.04, 0.013, 0.021, 0.025); if (WO_FULL) wd_stack(r, h * 0.3, 0.15, d / 2, 3); }
    else { WoCut c[6] = {{H - 0.03, 0, d / 2, h * 0.97, d / 2 * 0.97, 0.6}, {H - 0.025, 0, d / 2, h, d / 2, 0.6}, {H - 0.004, 0, d / 2, h, d / 2, 0.6}, {H, 0, d / 2, h - 0.006, d / 2 - 0.006, 0.6}, {H, 0, d / 2, 0, 0, 0.6}}; WoCut b = {H - 0.03, 0, d / 2, 0, 0, 0.6}; WoCut a[6] = {b, c[0], c[1], c[2], c[3], c[4]}; wq_loft(WM_STONE, a, 6, 48); for (int k = -1; k <= 1; k += 2) { WoCut q[4] = {{0, k * h * 0.5, d / 2, 0, 0, 0.8}, {0, k * h * 0.5, d / 2, 0.13, 0.17, 0.8}, {H - 0.03, k * h * 0.5, d / 2, 0.11, 0.15, 0.8}, {H - 0.03, k * h * 0.5, d / 2, 0, 0, 0.8}}; wq_loft(g_wp.wood2, q, 4, 28); } }
    if (WO_FULL) { wq_rbox(g_wp.wood2, -h * 0.62, -h * 0.02, H, H + 0.012, d * 0.28, d * 0.75, 0.005, 2); wd_vase(r, -h * 0.45, H + 0.012, d * 0.5, 0.15, 4); wd_mug(-h * 0.16, H + 0.012, d * 0.45, WM_CERAMIC); wd_stack(r, h * 0.42, H, d * 0.5, 2); }
}
static void wi_side(WoRng *r, double w) { const double R = w / 2, H = 0.52, z = R; wq_solid(-R, R, 0, H, 0, 2 * R, WM_WOOD); wq_disc(g_wp.wood, 0, H - 0.024, z, R, 0.024, 36); wq_bar(g_wp.metal, 0, 0.01, z, 0, H - 0.024, z, 0.013, 0.013, 12); wq_disc(g_wp.metal, 0, 0, z, R * 0.7, 0.014, 32); if (WO_FULL) { wd_mug(-R * 0.45, H, z + 0.05, WM_CERAMIC); wd_lamp(r, R * 0.15, H, z - 0.02, 0.46, 14); } }
static void wi_floorlamp(WoRng *r, double w) {
    (void)w; const double z = 0.2; wq_solid(-0.14, 0.14, 0, 1.6, 0.06, 0.34, WM_METAL); const int m = g_wp.metal;
    if (wo_chance(r, 0.5)) for (int i = 0; i < 3; i++) { const double a = i * 2.0944 + 0.5; wq_bar(g_wp.wood, 0.2 * cos(a), 0, z + 0.18 * sin(a), 0, 1.22, z, 0.01, 0.014, 10); } else { wq_disc(m, 0, 0, z, 0.15, 0.022, 32); wq_bar(m, 0, 0.02, z, 0, 1.25, z, 0.0095, 0.0095, 10); }
    const double q[4][2] = {{0.21, 1.2}, {0.16, 1.5}, {0.157, 1.5}, {0.207, 1.202}}; wq_lathe(WM_SHADE, 0, z, q, 4, 32); wq_ball(WM_BULB, 0, 1.34, z, 0.035, 10); wo_light(0, 1.34, z, 28, 8);
}
static void wi_tv(WoRng *r, double w) {
    const double h = w / 2, d = 0.42, H = 0.48; const int m = g_wp.wood, n = 4; wq_solid(-h, h, 0, H, 0, d, WM_WOOD); wq_solid(-0.66, 0.66, H, 1.36, 0.0, 0.12, WM_METAL);
    wd_legs4(g_wp.wood2, h - 0.12, 0.08, d - 0.08, 0.13, 0.011, 0.018, 0.02); wq_r(m, -h, h, 0.125, H, 0, d - 0.018); for (int i = 0; i < n; i++) { const double a = -h + 0.018 + (w - 0.036) * i / n, b = a + (w - 0.036) / n; if (i == 1 || i == 2) { wq_b(WM_BLACKP, a + 0.004, b - 0.004, 0.145, H - 0.02, d - 0.018, d - 0.016); if (WO_FULL) for (double x = a + 0.01; x < b - 0.012; x += 0.026) wq_rbox(m, x, x + 0.014, 0.145, H - 0.02, d - 0.016, d - 0.002, 0.004, 1); } else { wd_front(m, a, b, 0.143, H - 0.018, d - 0.018, 0); wd_pull((a + b) / 2, H - 0.07, d, 0.14, 0); } }
    const double tw = 0.665, y0 = H + 0.075, y1 = y0 + 0.765, z = 0.1; wq_rbox(WM_BLACKP, -tw, tw, y0, y1, z - 0.035, z, 0.006, 2); wq_b(WM_SCREEN, -tw + 0.008, tw - 0.008, y0 + 0.014, y1 - 0.008, z, z + 0.0015); for (int k = -1; k <= 1; k += 2) { wq_bar(WM_BLACKM, k * 0.42, y0 + 0.01, z - 0.02, k * 0.47, H + 0.004, z + 0.12, 0.007, 0.007, 8); wq_bar(WM_BLACKM, k * 0.42, y0 + 0.01, z - 0.02, k * 0.47, H + 0.004, z - 0.085, 0.007, 0.007, 8); }
    if (WO_FULL) { wq_rbox(WM_BLACKP, -0.45, 0.45, H, H + 0.055, 0.25, 0.33, 0.015, 3); wd_vase(r, -h + 0.13, H, 0.2, 0.26, 3); wd_stack(r, h - 0.15, H, 0.2, 3); }
}
static void wi_bookcase(WoRng *r, double w) {
    const double h = w / 2, d = 0.32, H = 2.05, t = 0.022; const int m = g_wp.wood, n = 5; wq_solid(-h, h, 0, H, 0, d, WM_WOOD);
    wq_r(m, -h, -h + t, 0, H, 0, d); wq_r(m, h - t, h, 0, H, 0, d); wq_b(m, -h + t, h - t, 0.06, H, 0, 0.008); wq_r(m, -h + t, h - t, H - t, H, 0.008, d); wq_r(m, -h + t, h - t, 0, 0.08, 0.02, d - 0.02);
    for (int i = 0; i < n; i++) {
        const double y = 0.08 + (H - 0.1) * i / n, top = (H - 0.1) / n - t; wq_r(m, -h + t, h - t, y, y + t, 0.008, d - 0.004); if (!WO_FULL) { wq_b(i & 1 ? WM_CLOTHN : WM_CLOTHR, -h + 0.06, h - 0.1, y + t, y + t + 0.24, 0.06, d - 0.06); continue; }
        const int k = (i + wo_i(r, 0, 1)) % 4; const double a = -h + t + 0.006, b = h - t - 0.006, mid = wo_lerp(a, b, wo_r(r, 0.4, 0.62));
        if (k == 0) wd_books(r, a, b, y + t, d - 0.05, top * 0.9, 0.2); else if (k == 1) { wd_books(r, a, mid, y + t, d - 0.05, top * 0.9, 0.2); wd_vase(r, (mid + b) / 2, y + t, d / 2, top * 0.62, 0); } else if (k == 2) { wd_stack(r, (a + mid) / 2, y + t, d / 2, 4); wd_books(r, mid, b, y + t, d - 0.05, top * 0.9, 0.2); }
        else { wq_rbox(WM_RUGA, a + 0.02, mid - 0.02, y + t, y + t + top * 0.6, 0.04, d - 0.03, 0.02, 2); wd_bowl((mid + b) / 2, y + t, d / 2, 0.08, WM_CERAMIC, 0); }
    }
}
/* ---- cozinha e lavanderia ---- */
static void wd_tap(int m, double x, double y, double z, double h, double reach) { wq_disc(m, x, y, z, 0.026, 0.008, 20); WoV q[14]; q[0] = wo_v(x, y, z); for (int i = 0; i < 12; i++) { const double a = 3.14159 * i / 11; q[i + 1] = wo_v(x, y + h - reach / 2 + reach / 2 * sin(a), z + reach / 2 * (1 - cos(a))); } q[13] = wo_v(x, y + h - reach / 2 - 0.05, z + reach); if (WO_FULL) wq_tube(m, q, 14, 0.011, 0.01, 10); else wq_bar(m, x, y, z, x, y + h, z, 0.012, 0.012, 5); wq_bar(m, x + 0.012, y + 0.05, z, x + 0.075, y + 0.075, z, 0.006, 0.005, 8); }
/* bojo embutido: a bancada fica com o furo, feita de quatro faixas */
static void wd_top(int m, double x0, double x1, double y0, double y1, double d, double sx, int sink) {
    if (!sink) { wq_rbox(m, x0, x1, y0, y1, 0, d, 0.003, 1); return; }
    const double a = sx - 0.27, b = sx + 0.27, c = 0.1, e = 0.49; wq_b(m, x0, a, y0, y1, 0, d); wq_b(m, b, x1, y0, y1, 0, d); wq_b(m, a, b, y0, y1, 0, c); wq_b(m, a, b, y0, y1, e, d);
    const double Y = y1 - 0.002, hx = 0.27, hz = (e - c) / 2, cz = (c + e) / 2; const WoCut q[6] = {{Y - 0.03, sx, cz, hx + 0.002, hz + 0.002, 0.12}, {Y, sx, cz, hx + 0.002, hz + 0.002, 0.12}, {Y, sx, cz, hx - 0.008, hz - 0.008, 0.14}, {Y - 0.16, sx, cz, hx - 0.02, hz - 0.02, 0.2}, {Y - 0.185, sx, cz, hx - 0.05, hz - 0.05, 0.3}, {Y - 0.188, sx, cz, 0, 0, 0.3}}; wq_loft(WM_STEEL, q, 6, 40); wq_disc(WM_CHROME, sx, Y - 0.188, cz, 0.04, 0.004, 20); wd_tap(g_wp.metal, sx, y1, 0.055, 0.34, 0.2);
}
static void wi_counter(WoRng *r, double w) {
    const double h = w / 2, d = 0.62, H = 0.9; const int m = g_wp.cab, sink = g_wi_opt & 1, up = g_wi_opt & 2, n = (int)wo_max(1, w / 0.5 + 0.35); const double sx = sink ? (n > 1 ? -h + w / n * (n / 2) + (n & 1 ? w / n / 2 : 0) : 0) : 0; wq_solid(-h, h, 0, H, 0, d, WM_WOOD); if (up) wq_solid(-h, h, 1.45, 2.2, -0.025, 0.36, WM_WOOD);
    wq_b(WM_BLACKP, -h + 0.002, h - 0.002, 0, 0.1, 0.02, d - 0.09); wq_b(m, -h, h, 0.1, H - (sink ? 0.23 : 0.03), 0.0, d - 0.045); if (sink) wq_b(m, -h, h, H - 0.23, H - 0.03, d - 0.06, d - 0.045); if (sink) for (int k = -1; k <= 1; k += 2) wq_b(m, k * h - (k > 0 ? 0.018 : 0), k * h + (k > 0 ? 0 : 0.018), H - 0.23, H - 0.03, 0, d - 0.06);
    for (int i = 0; i < n; i++) { const double a = -h + w * i / n, b = a + w / n, z = d - 0.045; if (i % 3 == 1 && !(sink && fabs((a + b) / 2 - sx) < 0.3)) for (int j = 0; j < 3; j++) { const double y0 = 0.105 + (j ? 0.31 + (j - 1) * 0.24 : 0), y1 = j == 0 ? 0.415 : j == 1 ? 0.655 : 0.865; wd_front(m, a, b, y0, y1, z, y1 - y0 > 0.2); wd_pull((a + b) / 2, y1 - 0.045, z + 0.019, 0.16, 0); } else { wd_front(m, a, b, 0.105, 0.865, z, 1); wd_pull(i & 1 ? a + 0.03 : b - 0.03, 0.72, z + 0.019, 0.16, 1); } }
    wd_top(WM_STONE, -h, h, H - 0.03, H, d, sx, sink && w > 0.56);
    if (WO_FULL) {      /* azulejo ate o armario; utensilios */
        const double top = up ? 1.45 : 1.02, tw = 0.15, th = 0.075; wq_b(WM_GROUT, -h, h, H, top, -0.02, 0.003); int row = 0; for (double y = H + 0.002; y + 0.02 < top; y += th, row++) for (double x = -h - (row & 1 ? tw / 2 : 0); x < h - 0.001; x += tw) { const double a = wo_max(x, -h) + 0.0012, b = wo_min(x + tw, h) - 0.0012, c = wo_min(y + th, top) - 0.0024; if (b - a > 0.01) wq_rbox(WM_WTILE, a, b, y, c, 0.002, 0.0085, 0.002, 1); }
        double x = sink ? sx + 0.42 : -h * 0.5; if (x + 0.1 > h) x = -h + 0.16; if (!sink || fabs(x - sx) > 0.36) { const int k = wo_i(r, 0, 2); if (k == 0) { wq_rbox(g_wp.wood, x - 0.12, x + 0.12, H, H + 0.34, 0.03, 0.05, 0.01, 2); const double p[7][2] = {{0, H}, {0.05, H}, {0.055, H + 0.02}, {0.055, H + 0.15}, {0.05, H + 0.15}, {0.048, H + 0.02}, {0, H + 0.02}}; wq_lathe(WM_CERAMIC, x + 0.05, 0.16, p, 7, 20); for (int q = 0; q < 5; q++) wq_bar(q & 1 ? WM_OAK : WM_STEEL, x + 0.05, H + 0.05, 0.16, x + 0.05 + 0.05 * cos(q * 1.3), H + 0.29, 0.16 + 0.05 * sin(q * 1.3), 0.004, 0.007, 6); } else if (k == 1) wd_bowl(x, H, 0.3, 0.14, g_wp.wood, 1); else { wd_vase(r, x, H, 0.2, 0.2, 8); } }
    }
    if (up) { const double y0 = 1.45, y1 = 2.2, z = 0.34; wq_r(m, -h, h, y0, y1, 0, z - 0.001); for (int i = 0; i < n; i++) { const double a = -h + w * i / n, b = a + w / n; wd_front(m, a, b, y0, y1, z, 1); wd_pull(i & 1 ? a + 0.03 : b - 0.03, y0 + 0.14, z + 0.019, 0.14, 1); } if (WO_FULL) { wq_rbox(m, -h, h, y1, y1 + 0.05, 0, z + 0.035, 0.012, 2); wq_b(WM_BULB, -h + 0.05, h - 0.05, y0 - 0.008, y0, 0.26, 0.275); wo_light(0, y0 - 0.05, 0.27, 9, 4); } }
}
static void wi_stove(WoRng *r, double w) {      /* fogao de piso com forno, e coifa acima */
    const double h = w / 2, d = 0.62, H = 0.9; wq_solid(-h, h, 0, H + 0.03, 0, d, WM_METAL); wq_solid(-h, h, 1.62, 1.8, -0.025, 0.45, WM_METAL); wq_b(WM_BLACKP, -h + 0.01, h - 0.01, 0, 0.09, 0.02, d - 0.09); wq_r(WM_STEEL, -h + 0.001, h - 0.001, 0.09, H, 0, d - 0.03);
    wq_rbox(WM_STEEL, -h + 0.005, h - 0.005, 0.27, 0.77, d - 0.03, d, 0.006, 2); wq_b(WM_SCREEN, -h + 0.06, h - 0.06, 0.34, 0.65, d, d + 0.0015); wq_rbox(WM_STEEL, -h + 0.005, h - 0.005, 0.1, 0.262, d - 0.03, d, 0.006, 2); wq_bar(WM_CHROME, -h + 0.05, 0.72, d + 0.035, h - 0.05, 0.72, d + 0.035, 0.009, 0.009, 10); for (int k = -1; k <= 1; k += 2) wq_bar(WM_CHROME, k * (h - 0.08), 0.72, d - 0.002, k * (h - 0.08), 0.72, d + 0.035, 0.006, 0.006, 8);
    for (int i = 0; i < 5 && WO_FULL; i++) wq_bar(WM_BLACKP, -h + 0.09 + (w - 0.18) * i / 4, 0.83, d - 0.03, -h + 0.09 + (w - 0.18) * i / 4, 0.83, d + 0.004, 0.02, 0.017, 16);
    wq_rbox(WM_SCREEN, -h + 0.004, h - 0.004, H, H + 0.008, 0.02, d - 0.02, 0.003, 1);
    for (int i = 0; i < 4 && WO_FULL; i++) { const double x = i & 1 ? h * 0.5 : -h * 0.5, z = i & 2 ? 0.44 : 0.18, y = H + 0.008, b = i == 2 ? 0.05 : 0.038; const double p[5][2] = {{0, y}, {b, y}, {b, y + 0.012}, {b * 0.7, y + 0.016}, {0, y + 0.016}}; wq_lathe(WM_BLACKM, x, z, p, 5, 20); for (int k = 0; k < 4; k++) { const double a = k * 1.5708 + 0.785; wq_bar(WM_BLACKM, x + 0.02 * cos(a), y + 0.028, z + 0.02 * sin(a), x + 0.1 * cos(a), y + 0.028, z + 0.1 * sin(a), 0.005, 0.005, 6); wq_bar(WM_BLACKM, x + 0.098 * cos(a), y, z + 0.098 * sin(a), x + 0.098 * cos(a), y + 0.03, z + 0.098 * sin(a), 0.005, 0.005, 6); } }
    if (WO_FULL) { const double x = -h * 0.5, z = 0.18, y = H + 0.041, R = 0.095; const double p[8][2] = {{0, y}, {R * 0.95, y}, {R, y + 0.01}, {R, y + 0.12}, {R + 0.006, y + 0.122}, {R * 0.6, y + 0.142}, {0.01, y + 0.148}, {0, y + 0.148}}; wq_lathe(wo_chance(r, 0.5) ? WM_RED : WM_STEEL, x, z, p, 8, 32); wq_ball(WM_BLACKP, x, y + 0.158, z, 0.014, 10); for (int k = -1; k <= 1; k += 2) wq_bend(WM_BLACKP, wo_v(x + k * R, y + 0.1, z - 0.03), wo_v(x + k * (R + 0.05), y + 0.1, z), wo_v(x + k * R, y + 0.1, z + 0.03), 0.006, 6, 6);
        wq_b(WM_GROUT, -h, h, H, 1.62, -0.02, 0.003); int row = 0; for (double yy = H + 0.002; yy + 0.02 < 1.62; yy += 0.075, row++) for (double q = -h - (row & 1 ? 0.075 : 0); q < h - 0.001; q += 0.15) { const double a = wo_max(q, -h) + 0.0012, b = wo_min(q + 0.15, h) - 0.0012; if (b - a > 0.01) wq_rbox(WM_WTILE, a, b, yy, wo_min(yy + 0.075, 1.62) - 0.0024, 0.002, 0.0085, 0.002, 1); } }
    wq_r(WM_STEEL, -h, h, 1.62, 1.69, 0, 0.45); { const WoCut c[4] = {{1.69, 0, 0.225, h, 0.225, 0.06}, {1.86, 0, 0.14, 0.14, 0.14, 0.06}, {2.64, 0, 0.14, 0.14, 0.14, 0.06}, {2.64, 0, 0.14, 0, 0, 0.06}}; wq_loft(WM_STEEL, c, 4, 32); } wq_b(WM_BULB, -0.1, 0.1, 1.616, 1.62, 0.2, 0.24); if (WO_FULL) wo_light(0, 1.57, 0.22, 9, 4);
}
static void wi_fridge(WoRng *r, double w) {
    const double h = w / 2, d = 0.7, H = 1.88; const int m = wo_chance(r, 0.7) ? WM_STEEL : WM_LACQ; wq_solid(-h, h, 0, H, 0, d, WM_METAL); wq_b(WM_BLACKP, -h + 0.02, h - 0.02, 0, 0.04, 0.03, d - 0.08); wq_rbox(m, -h, h, 0.03, H, 0, d - 0.07, 0.012, 3);
    wq_rbox(m, -h + 0.002, h - 0.002, 0.045, 0.66, d - 0.064, d - 0.004, 0.014, 3); wq_rbox(m, -h + 0.002, h - 0.002, 0.668, H - 0.004, d - 0.064, d - 0.004, 0.014, 3); wq_b(WM_BLACKP, -h + 0.006, h - 0.006, 0.05, H - 0.01, d - 0.071, d - 0.063);
    for (int i = 0; i < 2; i++) { const double y0 = i ? 0.74 : 0.36, y1 = i ? 1.34 : 0.6; wq_bar(WM_CHROME, h - 0.05, y0, d + 0.034, h - 0.05, y1, d + 0.034, 0.01, 0.01, 12); wq_bar(WM_CHROME, h - 0.05, y0 + 0.04, d - 0.006, h - 0.05, y0 + 0.04, d + 0.034, 0.007, 0.007, 8); wq_bar(WM_CHROME, h - 0.05, y1 - 0.04, d - 0.006, h - 0.05, y1 - 0.04, d + 0.034, 0.007, 0.007, 8); }
    if (WO_FULL) { wq_b(WM_PAPER, -0.16, -0.03, 1.3, 1.46, d - 0.004, d - 0.003); wq_b(WM_CLOTHM, 0.0, 0.08, 1.42, 1.5, d - 0.004, d - 0.003); }
}
static void wi_island(WoRng *r, double w) {      /* ilha com tampo saliente e banquetas do lado da frente */
    const double h = w / 2, d = 0.95, H = 0.92; wq_solid(-h, h, 0, H, 0, 0.65, WM_WOOD); wq_solid(-h, h, H - 0.05, H, 0.65, d, WM_WOOD); const int m = g_wp.cab, n = (int)(w / 0.55), ns = (int)(w / 0.62);
    wq_b(WM_BLACKP, -h + 0.05, h - 0.05, 0, 0.1, 0.05, 0.6); wq_r(m, -h + 0.02, h - 0.02, 0.1, H - 0.04, 0.04, 0.62); wq_rbox(WM_STONE, -h, h, H - 0.04, H, 0, d, 0.004, 1); { const WoTilt o = wq_push(0, 0, 0.04, 180, 0, 0); for (int i = 0; i < n; i++) { const double a = -h + 0.02 + (w - 0.04) * i / n, b = a + (w - 0.04) / n; wd_front(m, a, b, 0.105, 0.87, 0, 1); wd_pull(i & 1 ? a + 0.03 : b - 0.03, 0.74, 0.019, 0.16, 1); } wq_pop(o); }
    for (int i = 0; i < ns; i++) { const double x = -h + w * (i + 0.5) / ns, z = d + 0.02, y = 0.66; wq_solid(x - 0.17, x + 0.17, 0, y, z - 0.17, z + 0.17, WM_WOOD); const WoTilt o = wq_push(x, 0, z, 0, 0, 0); wd_legs4(WM_BLACKM, 0.12, -0.12, 0.12, y - 0.03, 0.009, 0.011, 0.05); for (int k = 0; k < 4; k++) { const double a = k * 1.5708, b = a + 1.5708, R = 0.21; wq_bar(WM_BLACKM, R * cos(a + 0.785), 0.24, R * sin(a + 0.785), R * cos(b + 0.785), 0.24, R * sin(b + 0.785), 0.006, 0.006, 6); } wq_puff(g_wp.sofa == WM_LEATH ? WM_LEATH : g_wp.wood, 0, y, 0, 0.18, 0.035, 0.18, 0.8, 0.5, 32, 10); wq_pop(o); }
    if (WO_FULL) { wd_bowl(-h * 0.35, H, 0.4, 0.15, g_wp.wood2, 1); wd_vase(r, h * 0.45, H, 0.35, 0.26, 9); }
}
static void wd_drum(double w, int dry) {
    const double h = w / 2, d = 0.62, H = 0.86, z = d - 0.02; wq_solid(-h, h, 0, H, 0, d, WM_METAL); wq_rbox(WM_LACQ, -h, h, 0.02, H, 0, z, 0.014, 3); wq_b(WM_BLACKP, -h + 0.03, h - 0.03, 0, 0.02, 0.04, d - 0.06); const WoTilt o = wq_push(0, 0.42, z, 0, 90, 0); { const double p[8][2] = {{0.2, -0.004}, {0.215, 0}, {0.215, 0.018}, {0.2, 0.03}, {0.165, 0.032}, {0.155, 0.024}, {0.15, 0.004}, {0.15, -0.002}}; wq_lathe(dry ? WM_LACQ : WM_CHROME, 0, 0, p, 8, 44); const double g[5][2] = {{0.156, 0.022}, {0.14, 0.03}, {0.09, 0.042}, {0.04, 0.047}, {0, 0.048}}; wq_lathe(WM_SCREEN, 0, 0, g, 5, 36); } wq_pop(o);
    wq_b(WM_SCREEN, 0.02, h - 0.05, H - 0.12, H - 0.05, z, z + 0.002); wq_bar(WM_CHROME, -0.09, H - 0.085, z, -0.09, H - 0.085, z + 0.022, 0.026, 0.024, 24); wq_rbox(WM_LACQ, -h + 0.02, -0.14, H - 0.125, H - 0.045, z, z + 0.006, 0.002, 1);
}
static void wi_washer(WoRng *r, double w) { wd_drum(w, 0); if (WO_FULL) { wq_rbox(WM_RUGA, -0.2, 0.2, 0.86, 1.06, 0.12, 0.44, 0.03, 3); for (int i = 0; i < 3; i++) wq_puff(i == 1 ? g_wp.cloth : WM_SHEET, -0.1 + 0.1 * i, 1.06, 0.28, 0.09, 0.05, 0.12, 0.5, 0.7, 20, 10); } (void)r; }
static void wi_dryer(WoRng *r, double w) { wd_drum(w, 1); if (WO_FULL) { static const int c[3] = {WM_SHEET, WM_CLOTHN, WM_SHEET}; for (int i = 0; i < 3; i++) wq_rbox(c[i], -0.16, 0.16, 0.862 + i * 0.045, 0.905 + i * 0.045, 0.16, 0.42, 0.018, 3); const double p[6][2] = {{0, 0.86}, {0.04, 0.86}, {0.04, 1.04}, {0.018, 1.07}, {0.018, 1.1}, {0, 1.1}}; wq_lathe(WM_PLASTICB, 0.22, 0.2, p, 6, 18); } (void)r; }
/* ---- banheiro ---- */
static void wi_toilet(WoRng *r, double w) {
    (void)r; (void)w; const int c = WM_CERAMIC; wq_solid(-0.19, 0.19, 0, 0.8, 0, 0.2, WM_CERAMIC); wq_solid(-0.18, 0.18, 0, 0.43, 0.2, 0.68, WM_CERAMIC); if (!WO_FULL) { wq_b(c, -0.19, 0.19, 0.38, 0.8, 0, 0.19); wq_disc(c, 0, 0, 0.43, 0.17, 0.42, 8); return; }
    const WoCut b[12] = {{0, 0, 0.37, 0, 0, 0.8}, {0, 0, 0.37, 0.125, 0.25, 0.75}, {0.03, 0, 0.37, 0.122, 0.248, 0.75}, {0.16, 0, 0.38, 0.125, 0.25, 0.8}, {0.29, 0, 0.405, 0.16, 0.265, 0.85}, {0.37, 0, 0.42, 0.182, 0.258, 0.9}, {0.395, 0, 0.42, 0.184, 0.26, 0.9}, {0.4, 0, 0.42, 0.178, 0.254, 0.9}, {0.4, 0, 0.44, 0.13, 0.185, 0.95}, {0.34, 0, 0.45, 0.115, 0.165, 0.95}, {0.24, 0, 0.45, 0.06, 0.09, 1}, {0.22, 0, 0.45, 0, 0, 1}}; wq_loft(c, b, 12, 40);
    { const WoCut s[6] = {{0.4, 0, 0.425, 0.18, 0.25, 0.9}, {0.405, 0, 0.425, 0.186, 0.256, 0.9}, {0.418, 0, 0.425, 0.186, 0.256, 0.9}, {0.424, 0, 0.425, 0.18, 0.25, 0.9}, {0.443, 0, 0.42, 0.17, 0.238, 0.9}, {0.446, 0, 0.42, 0, 0, 0.9}}; wq_loft(WM_LACQ, s, 6, 40); wq_rbox(WM_LACQ, -0.1, 0.1, 0.405, 0.435, 0.175, 0.21, 0.01, 2); }
    wq_rbox(c, -0.17, 0.17, 0.02, 0.4, 0.02, 0.24, 0.04, 3); wq_rbox(c, -0.19, 0.19, 0.39, 0.76, 0.0, 0.175, 0.03, 4); wq_rbox(c, -0.198, 0.198, 0.76, 0.795, 0, 0.185, 0.012, 3); wq_disc(WM_CHROME, 0, 0.795, 0.09, 0.024, 0.005, 24);
    { const double x = 0.36, y = 0.72; wq_bar(WM_CHROME, x, y + 0.02, 0, x, y + 0.02, 0.05, 0.007, 0.007, 8); wq_bar(WM_CHROME, x - 0.06, y + 0.02, 0.05, x + 0.07, y + 0.02, 0.05, 0.006, 0.006, 8); wq_bar(WM_PAPER, x - 0.05, y + 0.015, 0.058, x + 0.05, y + 0.015, 0.058, 0.05, 0.05, 24); }
}
static void wi_basin(WoRng *r, double w) {      /* gabinete com cuba de apoio, torneira, espelho com luz */
    const double h = w / 2, d = 0.48, H = 0.8; const int m = g_wp.wood, two = w > 1.25; wq_solid(-h, h, 0, H + 0.04, 0, d, WM_WOOD); wq_r(m, -h, h, 0.26, H, 0, d - 0.02); wq_rbox(WM_STONE, -h - 0.006, h + 0.006, H, H + 0.032, 0, d + 0.006, 0.004, 1);
    for (int i = 0; i < (w > 0.7 ? 2 : 1); i++) { const double a = w > 0.7 && i ? 0 : -h, b = w > 0.7 && !i ? 0 : h; for (int j = 0; j < 2; j++) { wd_front(m, a, b, 0.262 + j * 0.268, 0.262 + (j + 1) * 0.268, d - 0.02, 0); wd_pull((a + b) / 2, 0.262 + (j + 1) * 0.268 - 0.05, d, 0.16, 0); } }
    if (!WO_FULL) { wq_b(WM_CERAMIC, -0.2, 0.2, H, H + 0.13, 0.08, 0.42); return; }
    for (int k = 0; k < (two ? 2 : 1); k++) { const double x = two ? (k ? h * 0.5 : -h * 0.5) : 0, y = H + 0.032, z = 0.27; const WoCut b[9] = {{y, x, z, 0, 0, 0.9}, {y, x, z, 0.13, 0.1, 0.85}, {y + 0.02, x, z, 0.165, 0.13, 0.8}, {y + 0.115, x, z, 0.2, 0.158, 0.75}, {y + 0.12, x, z, 0.196, 0.154, 0.75}, {y + 0.114, x, z, 0.19, 0.148, 0.75}, {y + 0.04, x, z, 0.155, 0.12, 0.8}, {y + 0.018, x, z, 0.09, 0.07, 0.9}, {y + 0.016, x, z, 0, 0, 0.9}}; wq_loft(WM_CERAMIC, b, 9, 44); wq_disc(WM_CHROME, x, y + 0.016, z, 0.022, 0.004, 18); wd_tap(g_wp.metal, x, y, 0.065, 0.3, 0.15); }
    { const double x = h - 0.09, y = H + 0.032; const double p[7][2] = {{0, y}, {0.032, y}, {0.032, y + 0.1}, {0.014, y + 0.12}, {0.012, y + 0.14}, {0, y + 0.14}, {0, y + 0.14}}; wq_lathe(WM_SAGE, x, 0.14, p, 6, 18); wq_bar(WM_BLACKP, x, y + 0.13, 0.14, x, y + 0.165, 0.14, 0.004, 0.004, 6); wq_bar(WM_BLACKP, x, y + 0.165, 0.135, x, y + 0.16, 0.18, 0.005, 0.004, 6); }
    { const double a = h - 0.04, y0 = 1.12, y1 = 1.92; wq_frame(g_wp.metal, -a, a, y0, y1, 0.0, 0.018, 0.028); wq_b(WM_MIRROR, -a + 0.014, a - 0.014, y0 + 0.014, y1 - 0.014, 0.004, 0.012); wq_rbox(g_wp.metal, -0.06, 0.06, 1.99, 2.05, 0, 0.02, 0.004, 1); wq_bar(g_wp.metal, 0, 2.02, 0.015, 0, 2.02, 0.07, 0.007, 0.007, 8); wq_bar(WM_BULB, -a * 0.75, 2.02, 0.085, a * 0.75, 2.02, 0.085, 0.017, 0.017, 14); wo_light(0, 2.0, 0.2, 26, 5); }
    { const double x = -h - 0.17, y = 1.15; wq_bar(g_wp.metal, x, y, 0, x, y, 0.05, 0.006, 0.006, 8); wq_bar(g_wp.metal, x - 0.12, y, 0.055, x + 0.12, y, 0.055, 0.006, 0.006, 8); WoV p[13 * 7]; for (int j = 0; j < 7; j++) for (int i = 0; i < 13; i++) { const double u = i / 12.0 * 2 - 1, v = j / 6.0; p[j * 13 + i] = wo_v(x + u * 0.1 * (1 + 0.06 * v), y + 0.008 - 0.46 * v, 0.066 + 0.006 * sin(u * 9) * v); } wq_grid(g_wp.cloth, p, 13, 7, 0, 1); } (void)r;
}
static void wi_shower(WoRng *r, double w) {
    const double h = w / 2, d = 0.95, H = 2.0; (void)r; wq_solid(-h, h, 0, 0.05, 0, d, WM_CERAMIC); wq_solid(-h, h * 0.15, 0.05, H, d - 0.03, d, WM_GLASS); wq_rbox(WM_CERAMIC, -h, h, 0, 0.05, 0, d, 0.012, 2); wq_b(WM_STEEL, -0.3, 0.3, 0.05, 0.0515, 0.06, 0.12);
    wq_b(WM_GLASS, -h, h * 0.15, 0.05, H, d - 0.02, d - 0.012); wq_b(WM_GLASS, h * 0.15 + 0.004, h - 0.01, 0.065, H, d - 0.036, d - 0.028); wq_b(g_wp.metal, -h, h, H, H + 0.03, d - 0.04, d - 0.008); wq_bar(g_wp.metal, h * 0.3, 0.8, d - 0.006, h * 0.3, 1.2, d - 0.006, 0.008, 0.008, 10); for (int k = 0; k < 2; k++) wq_bar(g_wp.metal, h * 0.3, 0.85 + k * 0.3, d - 0.032, h * 0.3, 0.85 + k * 0.3, d - 0.006, 0.006, 0.006, 6);
    for (int s = 0; s < 2; s++) if (g_wi_opt >> s & 1) { const double x = s ? h : -h; wq_solid(s ? x - 0.03 : x, s ? x : x + 0.03, 0.05, H, 0, d - 0.03, WM_GLASS); wq_b(WM_GLASS, s ? x - 0.02 : x + 0.012, s ? x - 0.012 : x + 0.02, 0.05, H, 0, d - 0.02); wq_b(g_wp.metal, s ? x - 0.03 : x, s ? x : x + 0.03, H, H + 0.03, 0, d - 0.008); wq_b(g_wp.metal, s ? x - 0.026 : x + 0.006, s ? x - 0.006 : x + 0.026, 0.05, H, 0, 0.012); }
    if (!WO_FULL) { wq_bar(WM_CARB, 0, 0.05, 0.03, 0, 2.05, 0.03, 0.012, 0.012, 5); return; }
    const int m = g_wp.metal; wq_bend(m, wo_v(0, 0.95, 0.06), wo_v(0, 2.3, 0.05), wo_v(0, 2.18, 0.36), 0.0105, 14, 10); { const double p[6][2] = {{0, 2.13}, {0.11, 2.13}, {0.115, 2.14}, {0.1, 2.15}, {0.02, 2.165}, {0.012, 2.19}}; wq_lathe(m, 0, 0.36, p, 6, 36); } wq_bar(m, -0.13, 1.05, 0.055, 0.13, 1.05, 0.055, 0.022, 0.022, 18); for (int k = -1; k <= 1; k += 2) { wq_bar(m, k * 0.07, 1.05, 0, k * 0.07, 1.05, 0.05, 0.02, 0.014, 14); wq_bar(m, k * 0.13, 1.05, 0.055, k * 0.17, 1.05, 0.055, 0.026, 0.026, 18); }
    wq_b(m, h - 0.32, h - 0.08, 1.2, 1.208, 0, 0.11); for (int i = 0; i < 3; i++) { const double y = 1.208, x = h - 0.27 + i * 0.07, p[5][2] = {{0, y}, {0.024, y}, {0.024, y + 0.15}, {0.012, y + 0.17}, {0, y + 0.17}}; wq_lathe(i == 1 ? WM_DUSK : i ? WM_LACQ : WM_CLOTHM, x, 0.055, p, 5, 14); }
}
static void wi_bathtub(WoRng *r, double w) {
    const double h = w / 2, d = 0.76, z = d / 2, H = 0.58; (void)r; wq_solid(-h, h, 0, H, 0, d, WM_CERAMIC); if (!WO_FULL) { wq_b(WM_CERAMIC, -h, h, 0, H, 0, d); return; }
    const WoCut c[12] = {{0, 0, z, 0, 0, 0.7}, {0, 0, z, h * 0.8, z * 0.74, 0.7}, {0.03, 0, z, h * 0.83, z * 0.78, 0.7}, {0.3, 0, z, h * 0.92, z * 0.9, 0.68}, {H - 0.04, 0, z, h * 0.985, z * 0.98, 0.65}, {H - 0.012, 0, z, h, z, 0.65}, {H, 0, z, h - 0.012, z - 0.012, 0.65}, {H - 0.01, 0, z, h - 0.04, z - 0.04, 0.65}, {H - 0.08, 0, z, h - 0.065, z - 0.06, 0.66}, {0.24, 0, z, h * 0.84, z * 0.78, 0.7}, {0.14, 0, z, h * 0.72, z * 0.6, 0.75}, {0.13, 0, z, 0, 0, 0.75}}; wq_loft(WM_CERAMIC, c, 12, 64); wq_disc(WM_CHROME, h * 0.55, 0.131, z, 0.03, 0.004, 20);
    wq_bar(g_wp.metal, h * 0.45, 0.78, 0.0, h * 0.45, 0.78, 0.17, 0.016, 0.014, 14); for (int k = -1; k <= 1; k += 2) { wq_bar(g_wp.metal, h * 0.45 + k * 0.09, 0.78, 0, h * 0.45 + k * 0.09, 0.78, 0.055, 0.016, 0.022, 16); } wq_rbox(g_wp.wood, -h * 0.35, -h * 0.13, H, H + 0.018, -0.0, d, 0.006, 2); { const double x = -h * 0.24, y = H + 0.018; const double p[6][2] = {{0, y}, {0.035, y}, {0.035, y + 0.08}, {0.031, y + 0.08}, {0.03, y + 0.06}, {0, y + 0.06}}; wq_lathe(WM_CERAMIC, x, 0.2, p, 6, 18); wq_rbox(g_wp.cloth, x - 0.08, x + 0.08, y, y + 0.05, 0.42, 0.62, 0.02, 3); }
}
/* ---- trabalho e guarda ---- */
static void wi_desk(WoRng *r, double w) {
    const double h = w / 2, d = 0.65, H = WS(WS_TABLE); const int m = g_wp.wood; wq_solid(-h, h, H - 0.04, H, 0, d, WM_WOOD); wq_solid(-h, -h + 0.42, 0, H - 0.04, 0, d - 0.06, WM_WOOD); wq_solid(h - 0.04, h, 0, H - 0.04, 0, d, WM_WOOD);
    wq_rbox(m, -h, h, H - 0.028, H, 0, d, 0.006, 2); wq_r(m, -h + 0.02, -h + 0.42, 0.06, H - 0.028, 0.03, d - 0.08); for (int j = 0; j < 3; j++) { wd_front(m, -h + 0.02, -h + 0.42, 0.065 + j * 0.218, 0.065 + (j + 1) * 0.218, d - 0.08, 0); wd_pull(-h + 0.22, 0.065 + (j + 1) * 0.218 - 0.06, d - 0.061, 0.13, 0); }
    for (int k = 0; k < 2; k++) wq_bar(WM_BLACKM, h - 0.04, 0, k ? d - 0.05 : 0.05, h - 0.06, H - 0.028, k ? d - 0.07 : 0.07, 0.01, 0.014, 10); for (int k = 0; k < 4; k++) wq_b(WM_BLACKP, k & 1 ? -h + 0.38 : -h + 0.03, k & 1 ? -h + 0.41 : -h + 0.06, 0, 0.06, k & 2 ? d - 0.13 : 0.04, k & 2 ? d - 0.1 : 0.07);
    const double x = 0.12; wq_solid(x - 0.3, x + 0.3, H, H + 0.48, 0.1, 0.2, WM_METAL); wq_rbox(WM_BLACKP, x - 0.31, x + 0.31, H + 0.12, H + 0.48, 0.13, 0.15, 0.006, 2); wq_b(WM_SCREEN, x - 0.302, x + 0.302, H + 0.13, H + 0.472, 0.15, 0.1515); wq_b(WM_BLACKM, x - 0.025, x + 0.025, H + 0.005, H + 0.3, 0.1, 0.13); wq_rbox(WM_BLACKM, x - 0.12, x + 0.12, H, H + 0.01, 0.06, 0.24, 0.004, 1);
    if (WO_FULL) { wq_rbox(WM_LACQ, x - 0.21, x + 0.21, H, H + 0.012, 0.34, 0.46, 0.004, 1); for (int j = 0; j < 4; j++) for (int i = 0; i < 14 && g_wo_fine > 1; i++) wq_rbox(WM_BLACKP, x - 0.205 + i * 0.0293, x - 0.205 + i * 0.0293 + 0.025, H + 0.011, H + 0.017, 0.347 + j * 0.0275, 0.347 + j * 0.0275 + 0.0235, 0.002, 1); wq_puff(WM_LACQ, x + 0.29, H + 0.012, 0.4, 0.03, 0.016, 0.05, 0.8, 0.8, 16, 8); wd_lamp(r, -h + 0.17, H, 0.17, 0.42, 14); wd_mug(-h + 0.4, H, 0.42, WM_CLOTHR); wd_stack(r, h - 0.17, H, 0.3, 3); }
    /* cadeira de escritorio, virada para a mesa */
    const double cz = d + 0.22; wq_solid(0.12 - 0.24, 0.12 + 0.24, 0, 0.48, cz - 0.22, cz + 0.24, WM_FABRIC); const WoTilt o = wq_push(0.12, 0, cz, 180 + (WO_FULL ? wo_r(r, -25, 25) : 0), 0, 0); if (!WO_FULL) { wq_b(WM_FABRIC, -0.22, 0.22, 0.4, 0.46, -0.22, 0.22); wq_b(WM_FABRIC, -0.2, 0.2, 0.5, 0.95, -0.24, -0.2); wq_bar(WM_BLACKM, 0, 0, 0, 0, 0.4, 0, 0.03, 0.03, 6); }
    else { for (int i = 0; i < 5; i++) { const double a = i * 1.2566, cx = 0.27 * cos(a), c2 = 0.27 * sin(a); wq_bar(WM_BLACKM, 0, 0.1, 0, cx, 0.065, c2, 0.02, 0.012, 8); wq_ball(WM_BLACKP, cx, 0.028, c2, 0.028, 12); wq_bar(WM_BLACKM, cx, 0.03, c2, cx, 0.066, c2, 0.007, 0.007, 6); } wq_bar(WM_CHROME, 0, 0.09, 0, 0, 0.41, 0, 0.02, 0.014, 14); wq_rbox(WM_BLACKP, -0.12, 0.12, 0.4, 0.425, -0.12, 0.12, 0.008, 2); wq_puff(WM_SOFAG, 0, 0.46, 0.01, 0.245, 0.042, 0.235, 0.35, 0.55, 36, 12); wq_bend(WM_BLACKM, wo_v(0, 0.41, -0.1), wo_v(0, 0.41, -0.32), wo_v(0, 0.66, -0.27), 0.014, 8, 8); const WoTilt q = wq_push(0, 0.56, -0.24, 0, -8, 0); wq_puff(WM_SOFAG, 0, 0.24, 0, 0.22, 0.26, 0.035, 0.4, 0.45, 36, 16); wq_pop(q); for (int k = -1; k <= 1; k += 2) { wq_bend(WM_BLACKM, wo_v(k * 0.2, 0.43, 0), wo_v(k * 0.31, 0.45, 0), wo_v(k * 0.29, 0.66, 0), 0.01, 8, 8); wq_rbox(WM_BLACKP, k * 0.29 - 0.03, k * 0.29 + 0.03, 0.655, 0.68, -0.1, 0.12, 0.01, 2); } }
    wq_pop(o);
}
static void wd_garment(WoRng *r, double x, double y, double z) {      /* roupa no cabide */
    static const int m[7] = {WM_CLOTHN, WM_SHEET, WM_CLOTHR, WM_RUGB, WM_SOFAG, WM_CLOTHM, WM_DUSK}; const double l = wo_r(r, 0.62, 1.0), t = wo_r(r, 0.012, 0.022), k = wo_r(r, 0.9, 1.05); const WoTilt o = wq_push(x, y, z, wo_r(r, -7, 7), 0, 0);
    wq_bend(WM_CHROME, wo_v(0, -0.05, 0), wo_v(0, 0.07, 0.02), wo_v(0, 0.012, -0.022), 0.002, 8, 5); const WoCut c[7] = {{-l, 0, 0, 0, 0, 0.8}, {-l, 0, 0, t, 0.2 * k, 0.7}, {-l * 0.5, 0, 0, t * 1.15, 0.19 * k, 0.7}, {-0.17, 0, 0, t, 0.2 * k, 0.7}, {-0.1, 0, 0, t * 0.9, 0.17 * k, 0.8}, {-0.055, 0, 0, t * 0.8, 0.07, 1}, {-0.05, 0, 0, 0, 0, 1}}; wq_loft(m[wo_i(r, 0, 6)], c, 7, 24); wq_pop(o);
}
static void wi_rack(WoRng *r, double w) {      /* closet aberto: roupas penduradas, gaveteiro, sapatos e caixas */
    const double h = w / 2, d = 0.55, H = 2.2, t = 0.02; const int m = g_wp.wood == WM_OAK ? WM_OAK : WM_LACQ, n = (int)wo_max(1, w / 0.85 + 0.3); wq_solid(-h, h, 0, H, 0, d, WM_WOOD); wq_b(m, -h, h, 0, H, 0, 0.01); wq_r(m, -h, h, 0, 0.07, 0.01, d - 0.03); wq_r(m, -h, h, H - t, H, 0.01, d);
    for (int i = 0; i <= n; i++) { const double x = -h + (w - t) * i / n; wq_r(m, x, x + t, 0.07, H - t, 0.01, d); }
    for (int i = 0; i < n; i++) {
        const double a = -h + (w - t) * i / n + t, b = -h + (w - t) * (i + 1) / n; wq_r(m, a, b, 1.86, 1.86 + t, 0.01, d); wq_r(m, a, b, 0.07, 0.07 + t, 0.01, d - 0.01);
        if (i % 2) { for (int j = 0; j < 4; j++) { wd_front(m, a, b, 0.09 + j * 0.2, 0.29 + j * 0.2, d - 0.03, 0); wd_pull((a + b) / 2, 0.24 + j * 0.2, d - 0.011, 0.14, 0); } wq_r(m, a, b, 0.89, 0.91, 0.01, d); for (int j = 0; j < 2; j++) { const double y = 1.22 + j * 0.32; wq_r(m, a, b, y, y + t, 0.01, d - 0.02); } if (WO_FULL) for (int j = 0; j < 3; j++) { const double y = j ? 0.92 + j * 0.32 : 0.91; for (int q = 0; q < 2; q++) for (int e = 0; e < 4; e++) wq_rbox(wo_chance(r, 0.5) ? WM_SHEET : wo_chance(r, 0.5) ? g_wp.cloth : WM_SOFAG, wo_lerp(a, b, 0.07 + q * 0.47), wo_lerp(a, b, 0.46 + q * 0.47), y + e * 0.042, y + e * 0.042 + 0.039, 0.1, 0.45, 0.016, 2); } }
        else { wq_bar(WM_CHROME, a, 1.74, 0.29, b, 1.74, 0.29, 0.0125, 0.0125, 12); if (WO_FULL) { for (double x = a + 0.06; x < b - 0.05; x += wo_r(r, 0.04, 0.075)) wd_garment(r, x, 1.75, 0.29); for (double x = a + 0.13; x < b - 0.1; x += 0.27) for (int k = -1; k <= 1; k += 2) { const WoCut c[6] = {{0.09, x + k * 0.05, 0.33, 0, 0, 0.8}, {0.09, x + k * 0.05, 0.33, 0.042, 0.14, 0.8}, {0.115, x + k * 0.05, 0.33, 0.04, 0.135, 0.8}, {0.15, x + k * 0.05, 0.28, 0.034, 0.08, 0.85}, {0.18, x + k * 0.05, 0.25, 0.03, 0.045, 0.9}, {0.17, x + k * 0.05, 0.25, 0, 0, 0.9}}; wq_loft(x > (a + b) / 2 ? WM_LEATH : WM_BLACKP, c, 6, 20); } } else wq_b(WM_CLOTHN, a + 0.05, b - 0.05, 0.9, 1.7, 0.1, 0.48); }
        if (WO_FULL) for (int q = 0; q < 2; q++) wq_rbox(q ? WM_RUGA : g_wp.cloth, wo_lerp(a, b, 0.06 + q * 0.47), wo_lerp(a, b, 0.47 + q * 0.47), 1.88, 2.08, 0.06, 0.46, 0.015, 2);
    }
}
static void wi_shelf(WoRng *r, double w) {      /* estante aberta de despensa ou loja */
    const double h = w / 2, d = 0.42, H = 1.85; wq_solid(-h, h, 0, H, 0, d, WM_METAL); for (int i = 0; i < 4; i++) { const double x = i & 1 ? h - 0.015 : -h + 0.015, z = i & 2 ? d - 0.015 : 0.015; wq_b(WM_BLACKM, x - 0.014, x + 0.014, 0, H, z - 0.014, z + 0.014); } if (WO_FULL) wq_b(WM_LACQ, -h + 0.03, h - 0.03, 0.1, H, 0.002, 0.008);
    for (int i = 0; i < 5; i++) { const double y = 0.1 + 0.42 * i; if (y > H) break; wq_r(g_wp.wood, -h + 0.002, h - 0.002, y, y + 0.025, 0.002, d - 0.002); if (i == 4) break; const double Y = y + 0.025; if (!WO_FULL) { wq_b(i & 1 ? WM_BLUEW : WM_OCHRE, -h + 0.05, h - 0.1, Y, Y + 0.28, 0.06, 0.34); continue; }
        static const int c[6] = {WM_CLOTHR, WM_CLOTHM, WM_SAGE, WM_PAPER, WM_DUSK, WM_CLOTHN}; const int k = (i + wo_i(r, 0, 2)) % 3; double x = -h + 0.05;
        while (x < h - 0.12) { if (k == 0) { const double bw = wo_min(wo_r(r, 0.24, 0.36), h - 0.05 - x); wq_rbox(wo_chance(r, 0.6) ? WM_RUGA : WM_OAK, x, x + bw, Y, Y + wo_r(r, 0.17, 0.28), 0.04, 0.38, 0.012, 2); x += bw + 0.03; } else if (k == 1) { const double R = wo_r(r, 0.036, 0.05), H1 = wo_r(r, 0.13, 0.22); const int q = c[wo_i(r, 0, 5)]; for (int z = 0; z < 2; z++) { const double p[8][2] = {{0, Y}, {R, Y}, {R, Y + H1 * 0.85}, {R * 0.8, Y + H1 * 0.92}, {R * 0.84, Y + H1 * 0.92}, {R * 0.84, Y + H1}, {0, Y + H1}, {0, Y + H1}}; wq_lathe(q, x + R, 0.12 + z * 0.17, p, 7, 16); } x += 2 * R + 0.02; } else { const double bw = wo_r(r, 0.07, 0.12); wq_rbox(c[wo_i(r, 0, 5)], x, x + bw, Y, Y + wo_r(r, 0.18, 0.3), 0.1, 0.36, 0.003, 1); x += bw + 0.006; } } }
}
static void wi_till(WoRng *r, double w) { const double h = w / 2, d = 0.6; wq_solid(-h, h, 0, 0.95, 0, d, WM_WOOD); wq_b(WM_BLACKP, -h + 0.03, h - 0.03, 0, 0.08, 0.03, d - 0.05); wq_r(g_wp.wood, -h, h, 0.08, 0.91, 0.02, d - 0.02); wq_rbox(WM_STONE, -h - 0.01, h + 0.01, 0.91, 0.95, 0, d, 0.004, 1); if (WO_FULL) for (double x = -h + 0.01; x < h - 0.03; x += 0.045) wq_rbox(g_wp.wood, x, x + 0.034, 0.08, 0.9, d - 0.02, d - 0.004, 0.006, 1); const WoTilt o = wq_push(h * 0.5, 0.95, 0.26, 180, -18, 0); wq_rbox(WM_BLACKP, -0.17, 0.17, 0.08, 0.32, -0.01, 0.01, 0.005, 2); wq_b(WM_SCREEN, -0.16, 0.16, 0.09, 0.31, 0.01, 0.0115); wq_pop(o); wq_rbox(WM_BLACKP, h * 0.5 - 0.09, h * 0.5 + 0.09, 0.95, 1.06, 0.2, 0.34, 0.02, 3); if (WO_FULL) wd_vase(r, -h * 0.6, 0.95, 0.3, 0.2, 6); }
static void wi_rug(WoRng *r, double w) {      /* tapete: w x (g_wi_opt cm); felpa com borda e listras */
    const double h = w / 2, d = g_wi_opt / 100.0; const int m = g_wp.rug, k = wo_i(r, 0, 2), c = m == WM_RUGA ? WM_RUGB : WM_RUGA; wq_rbox(m, -h, h, 0.0005, 0.011, 0, d, 0.005, 2); if (!WO_FULL) return;
    const double y0 = 0.009, y1 = 0.0122; if (k != 1) { const double e = 0.08, t = 0.03; wq_b(c, -h + e, h - e, y0, y1, e, e + t); wq_b(c, -h + e, h - e, y0, y1, d - e - t, d - e); wq_b(c, -h + e, -h + e + t, y0, y1, e + t, d - e - t); wq_b(c, h - e - t, h - e, y0, y1, e + t, d - e - t); }
    if (k == 1) { const int n = (int)(d / 0.24); for (int i = 0; i < n; i++) wq_b(i % 3 == 1 ? g_wp.cloth : c, -h + 0.03, h - 0.03, y0, y1, d * (i + 0.5) / n - 0.012, d * (i + 0.5) / n + 0.012); } else if (k == 2) { const int nx = (int)(w / 0.42), nz = (int)(d / 0.42); for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { const double x = -h + 0.14 + (w - 0.28) * (i + 0.5) / nx, z = 0.14 + (d - 0.28) * (j + 0.5) / nz, s = 0.09; wq_quad(c, wo_v(x - s, y1, z), wo_v(x, y1, z + s), wo_v(x + s, y1, z), wo_v(x, y1, z - s)); } }
    if (g_wo_fine > 1) for (double x = -h + 0.01; x < h - 0.005; x += 0.022) for (int e = 0; e < 2; e++) { const double z = e ? d : 0; wq_b(WM_RUGA, x, x + 0.007, 0.0005, 0.005, e ? z - 0.002 : z - 0.045, e ? z + 0.045 : z + 0.002); }
}
enum { WI_BED, WI_NIGHT, WI_WARD, WI_SOFA, WI_TV, WI_TABLE, WI_COUNTER, WI_STOVE, WI_FRIDGE, WI_TOILET, WI_BASIN, WI_SHOWER, WI_SHELF, WI_TILL, WI_DESK, WI_ARMCHAIR, WI_COFFEE, WI_BOOKCASE, WI_DRESSER, WI_BATHTUB, WI_ISLAND, WI_SIDEBOARD, WI_WASHER, WI_DRYER, WI_RACK, WI_SIDE, WI_FLOORLAMP, WI_PLANT, WI_RUG, WI_CONSOLE, WI_N };
static const WoItem g_wi[WG_N - WG_ITEM] = {
    {"bed", 1.6, 2.12, 1.12, 0.6, wi_bed}, {"nightstand", 0.46, 0.4, 0.55, 0.1, wi_night}, {"wardrobe", 1.6, 0.6, 2.25, 0.6, wi_wardrobe}, {"sofa", 2.2, 0.94, 0.8, 0.4, wi_sofa}, {"tv_stand", 1.7, 0.42, 1.36, 0.5, wi_tv},
    {"table", 1.6, 1.74, 0.85, 0.2, wi_table}, {"counter", 1.2, 0.64, 0.9, 0.7, wi_counter}, {"stove", 0.6, 0.66, 0.93, 0.7, wi_stove}, {"fridge", 0.7, 0.74, 1.88, 0.7, wi_fridge}, {"toilet", 0.4, 0.68, 0.8, 0.5, wi_toilet},
    {"basin", 0.9, 0.49, 0.9, 0.55, wi_basin}, {"shower", 1.2, 0.95, 2.03, 0.4, wi_shower}, {"shelf", 1.0, 0.42, 1.85, 0.6, wi_shelf}, {"till", 1.6, 0.6, 1.2, 0.6, wi_till}, {"desk", 1.4, 1.12, 1.23, 0.3, wi_desk},
    {"armchair", 0.82, 0.84, 0.8, 0.3, wi_armchair}, {"coffee_table", 1.1, 0.6, 0.4, 0.1, wi_coffee}, {"bookcase", 0.95, 0.32, 2.05, 0.5, wi_bookcase}, {"dresser", 1.2, 0.46, 0.8, 0.6, wi_dresser}, {"bathtub", 1.65, 0.76, 0.58, 0.45, wi_bathtub},
    {"island", 1.6, 1.2, 0.92, 0.2, wi_island}, {"sideboard", 1.5, 0.44, 0.82, 0.5, wi_sideboard}, {"washer", 0.6, 0.66, 0.86, 0.7, wi_washer}, {"dryer", 0.6, 0.66, 0.86, 0.7, wi_dryer}, {"clothes_rack", 1.7, 0.55, 2.2, 0.6, wi_rack},
    {"side_table", 0.44, 0.44, 0.52, 0, wi_side}, {"floor_lamp", 0.42, 0.42, 1.5, 0, wi_floorlamp}, {"plant", 0.4, 0.42, 1.3, 0, wi_plant}, {"rug", 2, 1.4, 0.012, 0, wi_rug}, {"console", 1.0, 0.28, 0.8, 0, wi_console}, {"unused", 1, 1, 1, 0, NULL}, {"unused", 1, 1, 1, 0, NULL},
};
