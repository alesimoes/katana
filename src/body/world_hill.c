/* ---------- body/world_hill.c: moradias densas e irregulares de encosta ----------
 * Os becos seguem curvas de nivel onduladas, um andar (2,80 m) acima do outro; as casas ocupam a faixa entre dois becos. O terreo abre para
 * o beco de baixo e o segundo piso para o de cima; escadarias ligam os becos. Subida para -Z, fachadas para +Z.
 * Uma caixa funda por trecho de beco e ao mesmo tempo o piso e o muro de arrimo da faixa de baixo. */
typedef struct { double pitch, w, w0, H, ph, X; uint64_t seed; double z0; int rows; } WoHill;
static double wo_hw(const WoHill *h, int k) { return k ? h->w : h->w0; }
static double wo_hz(const WoHill *h, int k, double x) { return h->z0 - k * h->pitch + 1.5 * sin(x * 0.075 + h->ph) + 0.7 * sin(x * 0.16 + h->ph * 2.1) + 0.45 * wo_noise(h->seed + 61, x * 0.05, k * 5.3); }      /* eixo do beco k */
static double wo_hdz(const WoHill *h, int k, double x) { return (wo_hz(h, k, x + 0.2) - wo_hz(h, k, x - 0.2)) / 0.4; }
static double wo_edge(const WoHill *h, int k, double x, int side) { const double d = wo_hdz(h, k, x); return wo_hz(h, k, x) + side * wo_hw(h, k) / 2 * sqrt(1 + d * d); }      /* side +1: beira de baixo */

/* casa entre a e b (X do mundo) na faixa k */
static double g_hut_x0, g_hut_x1;      /* onde o fundo da ultima construcao encosta no beco de cima (a guarda cobre o resto) */
static void wo_hut(const WoHill *h, int k, double a, double b, int storeys, WoRng *r) {
    const double xm = (a + b) / 2, sl = (wo_hdz(h, k, xm) + wo_hdz(h, k + 1, xm)) / 2, yaw = -atan(sl), c = cos(yaw), s = sin(yaw), zm = (wo_edge(h, k, xm, -1) + wo_edge(h, k + 1, xm, 1)) / 2, w0 = (b - a) * c - 0.05;
    double zf = 1e9, zb = -1e9;      /* frente e fundo no referencial da casa, encostados nos becos sem invadi-los */
    for (int i = 0; i <= 20; i++) { const double x = a - 0.4 + (b - a + 0.8) * i / 20, dx = x - xm; zf = wo_min(zf, s * dx + c * (wo_edge(h, k, x, -1) - zm)); zb = wo_max(zb, s * dx + c * (wo_edge(h, k + 1, x, 1) - zm)); }
    zf -= 0.03; zb += 0.03; const double D = zf - zb, H = h->H; if (D < 3.6) return;
    const double ya = -atan((wo_hdz(h, k, a) + wo_hdz(h, k + 1, a)) / 2), yb = -atan((wo_hdz(h, k, b) + wo_hdz(h, k + 1, b)) / 2), w = w0 - D / 2 * (fabs(ya - yaw) + fabs(yb - yaw)); if (w < 2.7) return;      /* vizinhos em angulo: a divisa inclina no meio termo */
    { const double x0 = xm + s * zb; g_hut_x0 = x0 - w / 2 * c; g_hut_x1 = x0 + w / 2 * c; }
    const int in = wo_inside(0); const double zc = (zf + zb) / 2; const WoF o = wo_enter(xm + s * zc, k * H + 0.02, zm + c * zc, yaw);
    const double hx = w / 2 - 0.15, hz = D / 2 - 0.15, te = 0.15, sw = 2 * WS(WS_HOMESTAIR_W) + 0.1, run = wo_stair_run(H), sl2 = run + WS(WS_HOMESTAIR_W); const int fac = wo_chance(r, 0.55) ? WM_BLOCK : g_wo_paint[wo_i(r, 0, 5)];
    const int stair = w >= 4.5 && 2 * hz >= sl2 + 0.95; if (!stair && storeys > 2) storeys = 2;
    const int e = wo_entity(); g_wo_shell = !in; g_sc.buildings++; g_sc.enterable += in > 0; g_sc.storeys += storeys; const double top = storeys * H, dw = WS(WS_DOOR_W);
    if (!in) { WoPart *p = wo_b(-w / 2, w / 2, -0.3, top, -D / 2, D / 2, fac, WO_S | WF_FOUND); p->mat2 = WM_CONCRETE; p->mask2 = WQ_PY; p->faces &= ~WQ_NY; }
    for (int f = 0; f < storeys; f++) {
        const WoF q = wo_enter(0, f * H, 0, 0); WoOp fr[4], bk[4], one[1]; int nf = 0, nb = 0; const int st = stair && storeys > 2 && f; double hole[1][4] = {{-hx, -hx + sw, hz - sl2, hz}}; const double dx = hx - 0.1 - 0.45;
        const double fx0 = st ? -hx + 0.2 : -hx, fw = wo_min(1.2, w - 2.4);
        if (!f) { fr[nf++] = wo_op_door(dx, 0.85, WO_ENTRY); if (fw > 0.5) fr[nf++] = (WoOp){-hx + 0.35 + fw / 2, fw, 0.95, 2.1, WO_WIN}; }
        else { fr[nf++] = (WoOp){st ? -hx + sw / 2 : hx - 1.0, 0.9, st ? 1.95 : 0.95, st ? 2.5 : 2.1, WO_WIN}; if (st && w > 5) fr[nf++] = (WoOp){hx - 0.8, 0.5, 1.5, 2.1, WO_WIN}; }
        (void)fx0;
        if (f == 1) { bk[nb++] = wo_op_door(dx, 0.85, WO_ENTRY); if (w > 3.6) bk[nb++] = (WoOp){-hx + 0.9, 0.8, 1.0, 2.1, WO_WIN}; }
        else if (f > 1) bk[nb++] = (WoOp){0, 1.0, 0.95, 2.1, WO_WIN};
        wo_wall(0, D / 2 - te / 2, -w / 2, w / 2, te, H, 1, fac, fr, nf); wo_wall(0, -D / 2 + te / 2, -w / 2, w / 2, te, H, -1, fac, bk, nb); wo_wall(1, -w / 2 + te / 2, -hz, hz, te, H, -1, fac, NULL, 0); wo_wall(1, w / 2 - te / 2, -hz, hz, te, H, 1, fac, NULL, 0);
        if (in) {
            WoRoom M, B; memset(&M, 0, sizeof M); memset(&B, 0, sizeof B); M.x0 = -hx; M.x1 = hx; M.z0 = -hz; M.z1 = hz; M.type = f == 0 ? WR_LIVING : WR_BED; B.type = WR_BATH;
            wo_slab(-w / 2, w / 2, -D / 2, D / 2, 0, f ? WO_SLAB : 0.3, hole, st && f > 1, f ? WM_CONCRETE : WM_TILE, WM_CONCRETE, -1, WF_FLOOR | (f ? 0 : WF_FOUND));
            /* banheiro no canto: atras a esquerda no terreo, na frente nos outros */
            const double bw = 1.32, bd = 1.62, ti = 0.1; const int bath = st ? 2 * hx - sw - 0.1 >= bw : 2 * hx > 2.75; const double bx0 = st ? hx - bw : -hx, bx1 = bx0 + bw;
            if (bath) {
                B.x0 = bx0; B.x1 = bx1; const double wx = st ? bx0 - ti / 2 : bx1 + ti / 2, x0 = st ? bx0 - ti : bx0, x1 = st ? bx1 : bx1 + ti; one[0] = wo_op_door((bx0 + bx1) / 2, dw, WO_DOOR);
                if (!f) { B.z0 = -hz; B.z1 = -hz + bd; wo_wall(0, B.z1 + ti / 2, x0, x1, ti, H, 0, 0, one, 1); wo_room_keep(&M, x0, x1, -hz, B.z1 + ti + 0.95); wo_room_wall(&M, x0, x1, -hz, B.z1 + ti); wo_room_keep(&B, bx0 + 0.2, bx1 - 0.2, B.z1 - 0.85, B.z1); wo_wall(1, wx, -hz, B.z1, ti, H, 0, 0, NULL, 0); }
                else { B.z0 = hz - bd; B.z1 = hz; wo_wall(0, B.z0 - ti / 2, x0, x1, ti, H, 0, 0, one, 1); wo_room_keep(&M, x0, x1, B.z0 - ti - 0.95, hz); wo_room_wall(&M, x0, x1, B.z0 - ti, hz); wo_room_keep(&B, bx0 + 0.2, bx1 - 0.2, B.z0, B.z0 + 0.85); wo_wall(1, wx, B.z0, hz, ti, H, 0, 0, NULL, 0); }
                wo_target(&B);
            }
            if (st) {
                const double cy = -1.5707963267948966; wo_room_keep(&M, -hx, -hx + sw + 0.1, hz - sl2 - 1.0, hz); wo_room_wall(&M, -hx, -hx + sw, hz - sl2, hz); const WoF v = wo_enter(-hx + sw / 2, 0, hz - sl2, cy);      /* X local da escada = +Z da casa */
                if (f < storeys - 1) wo_stair(0, 1, -sw / 2, sw / 2, sl2, H, WS(WS_HOMESTAIR_W));
                else { wo_b(-0.05, -0.01, 0.95, WS(WS_GUARD_H), -sw / 2, -sw / 2 + 0.95, WM_METAL, WO_S); for (int i = 0; i < 8; i++) { const double z = -sw / 2 + 0.02 + 0.13 * i; wo_b(-0.04, -0.02, 0, 0.95, z - 0.01, z + 0.01, WM_METAL, WO_S); } }
                if (f > 1) { wo_b(0, sl2 - 0.005, 0.95, WS(WS_GUARD_H), sw / 2 * -1 - 0.05, -sw / 2 - 0.01, WM_METAL, WO_S); for (int i = 0; i < 15; i++) { const double x = 0.05 + i * (sl2 - 0.1) / 14; wo_b(x - 0.01, x + 0.01, 0, 0.95, -sw / 2 - 0.04, -sw / 2 - 0.02, WM_METAL, WO_S); } }
                wo_leave(v);
            }
            if (f < 2) { const double z = f ? -hz : hz; wo_room_keep(&M, dx - 0.55, dx + 0.55, wo_min(z, z + (f ? 1.2 : -1.2)), wo_max(z, z + (f ? 1.2 : -1.2))); }
            for (int i = 0; i < nf + nb; i++) { const WoOp *p = i < nf ? &fr[i] : &bk[i - nf]; if (p->type != WO_WIN || M.nwin > 3) continue; double *q2 = M.win[M.nwin++]; q2[0] = i < nf; q2[1] = p->p - p->w / 2; q2[2] = p->p + p->w / 2; q2[3] = p->sill; }
            wo_target(&M); if (g_cfg.furnish) { WoRng q3 = wo_rng(wo_rand(r), 4); static WoLay L; if (bath) wo_furnish(&B, &q3, 0, &L); wo_furnish(&M, &q3, !f, &L); }
        }
        wo_leave(q);
    }
    /* cobertura: laje a espera de mais um andar (ferros), telhado de zinco ou caixa d'agua */
    if (in) wo_slab(-w / 2, w / 2, -D / 2, D / 2, top, WO_SLAB, NULL, 0, WM_CONCRETE, WM_CONCRETE, -1, 0);
    { const double t = 0.1, g = storeys == 1 ? WS(WS_GUARD_H) : wo_chance(r, 0.6) ? 1.05 : 0.25; wo_b(-w / 2, w / 2, top, top + g, D / 2 - t, D / 2, fac, WO_S); wo_b(-w / 2, w / 2, top, top + g, -D / 2, -D / 2 + t, fac, WO_S); wo_b(-w / 2, -w / 2 + t, top, top + g, -D / 2 + t, D / 2 - t, fac, WO_S); wo_b(w / 2 - t, w / 2, top, top + g, -D / 2 + t, D / 2 - t, fac, WO_S);
      const double k = wo_u(r);
      if (k < 0.4) for (int i = 0; i < 4; i++) for (int j = 0; j < 2; j++) { const double x = (i & 1 ? 1 : -1) * (w / 2 - 0.05) , z = (i & 2 ? 1 : -1) * (D / 2 - 0.05 - 0.0 * j); wo_b(x - 0.008 + 0.03 * j * (i & 1 ? -1 : 1), x + 0.008 + 0.03 * j * (i & 1 ? -1 : 1), top + g, top + g + 0.55 + 0.1 * j, z - 0.008, z + 0.008, WM_RUST, 0)->faces &= ~WQ_NY; }
      else if (k < 0.62 && storeys > 1) { for (int i = 0; i < 4; i++) { const double x = (i & 1 ? 1 : -1) * (w / 2 - 0.2), z = (i & 2 ? 1 : -1) * (D / 2 - 0.2); wo_b(x - 0.04, x + 0.04, top, top + (i & 2 ? 2.15 : 2.45), z - 0.04, z + 0.04, WM_WOOD, WO_S); } wo_beam(WP_BOX, wo_v(0, top + 2.5, -D / 2 - 0.05), wo_v(0, top + 2.15, D / 2 + 0.05), w / 2, 0.02, WM_ZINC, WO_S); }
      if (k >= 0.62 || k < 0.3) { const double x = wo_r(r, -0.5, 0.5) * (w - 2.2); wo_b(x - 0.6, x + 0.6, top, top + 0.35, -D / 2 + 0.25, -D / 2 + 1.45, WM_BLOCK, WO_S); wo_cyl(x, -D / 2 + 0.85, top + 0.35, top + 1.25, 0.5, 1.12, 9, WM_PLASTICB, WO_S); } }
    g_wo_shell = 0; g_sc.ent = e;
    wo_entity(); wo_b(-w / 2 + 0.05, w / 2 - 0.05, -0.42, -0.012, D / 2 + 0.005, D / 2 + 0.45, WM_CONCRETE, WO_S | WF_GROUND)->faces &= ~WQ_NY;      /* soleiras ate o beco */
    if (storeys > 0) wo_b(-w / 2 + 0.05, w / 2 - 0.05, H - 0.4, H - 0.012, -D / 2 - 0.45, -D / 2 - 0.005, WM_CONCRETE, WO_S | WF_GROUND);
    wo_leave(o);
}
/* escadaria publica entre o beco k e o k + 1, centrada em x */
static void wo_steps(const WoHill *h, int k, double x, double w) {
    const double yaw = -atan((wo_hdz(h, k, x) + wo_hdz(h, k + 1, x)) / 2), H = h->H; const int n = (int)(H / WS(WS_RISER) + 0.5); const double r = H / n, t = WS(WS_TREAD), len = (n - 1) * t, half = (wo_edge(h, k, x, -1) - wo_edge(h, k + 1, x, 1)) / 2 * cos(yaw), xt = x - sin(yaw) * half, zb = wo_edge(h, k + 1, xt, 1), zf = wo_edge(h, k, x + sin(yaw) * half, -1);      /* gira em torno do meio da faixa, como as casas */
    g_hut_x0 = xt - w / 2 * cos(yaw); g_hut_x1 = xt + w / 2 * cos(yaw); const WoF o = wo_enter(xt, k * H, zb, yaw); wo_entity(); const int G = WO_S | WF_GROUND;
    for (int i = 1; i < n; i++) { const double z1 = len - (i - 1) * t, z0 = i == n - 1 ? -0.35 : z1 - t; WoPart *p = wo_b(-w / 2, w / 2, -0.3, i * r, z0, z1, WM_CONCRETE, G | WF_STEP); p->faces &= ~WQ_NY; }
    wo_b(-w / 2, w / 2, -0.4, 0, len, (zf - zb) / cos(yaw) + 0.5, WM_CONCRETE, G)->faces &= ~WQ_NY;
    const double hr = WS(WS_HANDRAIL), xr = -w / 2 + 0.05; for (int i = 0; i < 4; i++) { const int q = i == 3 ? n - 1 : 1 + i * (n - 2) / 3; const double z = len - (q - 0.5) * t; wo_b(xr - 0.018, xr + 0.018, q * r, q * r + hr + 0.5 * r, z - 0.018, z + 0.018, WM_METAL, WO_S); }
    wo_beam(WP_BOX, wo_v(xr, r + hr, len), wo_v(xr, n * r + hr, 0), 0.022, 0.022, WM_METAL, WO_S); wo_leave(o);
}
static void wo_guard(const WoHill *h, int k, double a, double b) {      /* guarda-corpo na beira de baixo do beco k */
    const int n = (int)ceil((b - a) / 1.6); const double y = k * h->H, g = WS(WS_GUARD_H); wo_entity(); WoV p = {0, 0, 0};
    for (int i = 0; i <= n; i++) { const double x = a + (b - a) * i / n; const WoV q = wo_v(x, y, wo_edge(h, k, x, 1) - 0.09); wo_b(q.x - 0.025, q.x + 0.025, y - 0.02, y + g - 0.03, q.z - 0.025, q.z + 0.025, WM_METAL, WO_S)->flags |= WF_FOUND;
        if (i) for (int j = 1; j <= 4; j++) wo_beam(WP_BOX, wo_v(p.x, y + g * j / 4 - 0.02, p.z), wo_v(q.x, y + g * j / 4 - 0.02, q.z), 0.015, 0.02, WM_METAL, WO_S); p = q; }
}
static void wo_hillside(double X, double Z, int storeys, uint64_t seed) {
    WoRng r = wo_rng(seed, 31); WoHill h = {.pitch = 7.7, .w = WS(WS_ALLEY), .w0 = 3.6, .H = 2.8, .ph = wo_r(&r, 0, 6.28), .X = X, .seed = seed}; const double low = 7.0;
    h.rows = (int)wo_max(1, floor((Z - low - 9) / h.pitch)); h.z0 = Z / 2 - low; const double cell = wo_clamp(sqrt(X * Z * 2 / wo_max(1200, (double)g_cfg.tris * 0.12)), 1.0, 2.4);
    wo_grid(X, Z, cell); const WoTer *t = &g_sc.ter; const double xe = X / 2;
    for (int j = 0; j < t->nz; j++) for (int i = 0; i < t->nx; i++) {
        const double x = t->ox + i * t->cell, z = t->oz + j * t->cell; int k = 0; while (k <= h.rows && z < wo_edge(&h, k, x, 1) - 1.35 * t->cell) k++;
        double y = (k - 1) * h.H - (k > h.rows ? 0.15 : 0.7); if (!k) y = -0.15 - 0.02 * wo_max(0, z - wo_edge(&h, 0, x, 1));
        if (k > h.rows) { const double d = wo_max(0, wo_edge(&h, h.rows, x, -1) - z); y += wo_smooth(0.5, 4, d) * (d * 0.42 + 0.5 * wo_noise(seed + 9, x * 0.12, z * 0.12)); }
        *wo_node(i, j) = y;
    }
    for (int k = 0; k <= h.rows; k++) {      /* becos: caixas de 2 m que se encostam; a do primeiro e a rua de baixo */
        const int n = (int)(X / 2.4), t0 = g_sc.nt; (void)t0; wo_entity(); const double hw = wo_hw(&h, k) / 2, y = k * h.H;
        for (int i = 0; i < n; i++) {
            const double a = -xe + X * i / n, b = -xe + X * (i + 1) / n, za = wo_hz(&h, k, a), zb = wo_hz(&h, k, b), yaw = -atan2(zb - za, b - a), L = hypot(b - a, zb - za) / 2 + (i && i < n - 1 ? 0.12 : 0.0), th = k ? h.H + 0.9 : 1.0;
            const WoF o = wo_enter((a + b) / 2, y, (za + zb) / 2, yaw); WoPart *p = wo_b(-L, L, -th, 0, -hw, hw, k ? WM_CONCRETE : WM_ASPHALT, WO_S | WF_GROUND); p->faces = WQ_ALL & ~WQ_NY; p->mat2 = WM_BLOCK; p->mask2 = k ? WQ_PZ : 0; if (i) p->faces &= ~WQ_NX; if (i < n - 1) p->faces &= ~WQ_PX;
            if (i % 4 == 2) { WoRoom m = {.x0 = -0.6, .x1 = 0.6, .z0 = -0.6, .z1 = 0.6, .type = WR_CORR}; wo_target(&m); }
            wo_leave(o);
            if (k < h.rows) {      /* chao da faixa: placa exata entre este beco e o muro do proximo (a malha do relevo fica por baixo) */
                const double xm = (a + b) / 2, sl = (wo_hdz(&h, k, xm) + wo_hdz(&h, k + 1, xm)) / 2, yw = -atan(sl), z0 = wo_edge(&h, k + 1, xm, 1), z1 = wo_edge(&h, k, xm, -1); const WoF q = wo_enter(xm, y, (z0 + z1) / 2, yw);
                wo_b(-(b - a) / 2 / cos(yw) - (i && i < n - 1 ? 0.25 : 0), (b - a) / 2 / cos(yw) + (i && i < n - 1 ? 0.25 : 0), -0.9, -0.15, -(z1 - z0) / 2 * cos(yw) - 0.3, (z1 - z0) / 2 * cos(yw) + 0.3, WM_SOIL, WO_S | WF_GROUND)->faces = WQ_PY | (i ? 0 : WQ_NX) | (i < n - 1 ? 0 : WQ_PX); wo_leave(q);
            }
        }
    }
    for (int k = 0; k < h.rows; k++) {
        double st[4]; int ns = 0; const double sw = 1.5, gap = sw + 0.3; const int want = X > 44 && k % 2 == 0 ? 2 : 1;
        for (int i = 0; i < want; i++) st[ns++] = -xe + X * (want == 2 ? 0.27 + 0.46 * i : k % 2 ? 0.5 : 0.3) + wo_r(&r, -2, 2);
        double x = -xe + 1.2, open = -xe; int q = 0;
        for (;;) {
            const double lim = q < ns ? st[q] - gap / 2 : xe - 1.2; double w = wo_r(&r, 3.3, 5.8); if (x + w > lim || lim - x - w < 3.3) w = lim - x > 6.4 ? (lim - x) / 2 : lim - x;
            if (lim - x >= 2.9) {
                const int was = g_sc.buildings; int sty = storeys ? storeys : 1 + (wo_chance(&r, 0.85)) + (wo_chance(&r, 0.45)) + (wo_chance(&r, 0.2)); const int void_lot = wo_chance(&r, 0.05);
                if (!void_lot) wo_hut(&h, k, x, x + w, (int)wo_min(sty, 5), &r);
                if (g_sc.buildings > was) { if (g_hut_x0 - open > 0.25) wo_guard(&h, k + 1, open + 0.04, g_hut_x0 - 0.04); open = g_hut_x1; }
                x += w + (wo_chance(&r, 0.3) ? wo_r(&r, 0.05, 0.25) : 0.02); continue;
            }
            if (q == ns) break;
            wo_steps(&h, k, st[q], sw); if (g_hut_x0 - open > 0.25) wo_guard(&h, k + 1, open + 0.04, g_hut_x0 - 0.04); open = g_hut_x1; x = st[q] + gap / 2; q++;
        }
        if (xe - open > 0.3) wo_guard(&h, k + 1, open + 0.02, xe - 0.05);
    }
    for (int i = 0; i < (int)(X / 18); i++) { const double x = -xe + 9 + 18 * i; const WoF o = wo_enter(x, 0, wo_edge(&h, 0, x, 1) - 0.4, 1.5707963267948966); wu_pole(8.2); const int e = g_sc.ent; wo_leave(o); if (i) { const double x0 = x - 18; for (int c = -1; c <= 1; c++) wu_wire(wo_v(x0 , 7.62, wo_edge(&h, 0, x0, 1) - 0.4), wo_v(x, 7.62, wo_edge(&h, 0, x, 1) - 0.4), 0.35 + 0.12 * c, 5); } g_sc.ent = e; }
    g_sc.spawn = wo_v(0, 0, wo_hz(&h, 0, 0)); { const WoV s = g_sc.spawn; wo_nav(-xe + 0.4, xe - 0.4, -Z / 2, Z / 2, s, 0, "hillside"); }
    wo_occ_begin(X, Z); for (int i = 0; i < g_occ.n * g_occ.m; i++) { const double x = g_occ.ox + i % g_occ.n, z = g_occ.oz + i / g_occ.n; g_occ.b[i] = z > wo_edge(&h, h.rows, x, -1) - 1.2 && z < wo_edge(&h, 0, x, 1) + 1.0; }
    wo_terrain_mesh(seed, NULL); wo_scatter(X, Z, 0.4 + 0.6 * g_cfg.veg, g_cfg.lod, seed, g_cfg.tris - wo_count_tris() - 60);
}
