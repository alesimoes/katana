/* ---------- body/world_plan.c: um andar, o telhado, a planta para a caixa pedida e a construcao inteira ----------
 * Usa as paredes, lajes e escadas de world_house.c e o arranjo dos comodos de world_rooms.c. */
static void wo_storey(const WoPlan *P, int f, int furnish, WoRng *r) {
    const double hx = P->W / 2 - WO_TE, hz = P->D / 2 - WO_TE, H = P->H, dw = WS(WS_DOOR_W), kd = dw + 0.12; const int last = f == P->storeys - 1;
    WoRoom R[24]; int nr = 0; WoOp ext[4][16], cor[2][16], own[4]; int next[4] = {0}, ncor[2] = {0}; double hole[3][4]; int nh = 0;
#define ROOM(a, b, c, d, t) (memset(&R[nr], 0, sizeof R[0]), R[nr].x0 = (a), R[nr].x1 = (b), R[nr].z0 = (c), R[nr].z1 = (d), R[nr].type = (t), nr++)
    const WoLevel *lv = &P->lv[f < P->nlv ? f : P->nlv - 1]; g_wo_nopn = 0; g_wo_dining = P->shared || P->shop; for (int s = 0; s < 2; s++) for (int i = 0; i < lv->n[s]; i++) g_wo_dining |= lv->type[s][i] == WR_DINING;
    ROOM(P->cx0, P->cx1, -hz, hz, WR_CORR);
    for (int sd = 0; sd < 2; sd++) for (int i = 0; i < lv->n[sd]; i++) {
        const int type = lv->type[sd][i], dir = sd ? 1 : -1; const double z0 = lv->z[sd][i], z1 = z0 + lv->len[sd][i], xk = sd ? P->cx1 + WO_TI : P->cx0 - WO_TI, xf = sd ? hx : -hx, xa = wo_min(xk, xf), xb = wo_max(xk, xf), V = xb - xa;
        const int open = i && ((type == WR_LIVING && lv->type[sd][i - 1] == WR_DINING) || (type == WR_DINING && lv->type[sd][i - 1] == WR_LIVING)); const double ow = wo_min(V - 1.4, 2.0);      /* estar e jantar se abrem um para o outro */
        if (i && !g_wo_shell) { WoOp q = {(xa + xb) / 2, ow, 0, 2.35, WO_VOID}; wo_wall(0, z0 - WO_TI / 2, xa, xb, WO_TI, H, 0, 0, &q, open); if (open) wo_room_keep(&R[nr - 1], (xa + xb) / 2 - ow / 2, (xa + xb) / 2 + ow / 2, z0 - WO_TI - 0.6, z0 - WO_TI); }
        if (type == WR_STAIR) {
            const double run = wo_stair_run(H), xs = xk + dir * (V - run - P->stairw); ROOM(xa, xb, z0, z1, WR_STAIR);
            cor[sd][ncor[sd]++] = (WoOp){(z0 + z1) / 2, z1 - z0, 0, H - WO_SLAB, WO_VOID}; wo_windows(P, &R[nr - 1], ext, next);
            if (g_wo_shell) continue;
            if (f) { double *h = hole[nh++]; h[0] = wo_min(xs, xf); h[1] = wo_max(xs, xf); h[2] = z0; h[3] = z1; }
            if (!last) wo_stair(xs, dir, z0, z1, xf, H, P->stairw);
            else {      /* andar de cima: guarda na beira do vao, no lado do lance que sobe */
                const int hd = g_wo_fine ? WF_HIDE : 0; if (hd) wo_stair_trim(xs, dir, z0, z1, xf, H, P->stairw, 0, 1);
                const double x0 = xs - dir * 0.03; wo_b(x0 - 0.02, x0 + 0.02, 0.95, WS(WS_GUARD_H), z0, z0 + P->stairw, WM_METAL, WO_S | hd); const int nb = 9;
                for (int q = 0; q < nb; q++) { const double z = z0 + 0.02 + (P->stairw - 0.04) * q / (nb - 1); wo_b(x0 - 0.01, x0 + 0.01, 0, 0.95, z - 0.01, z + 0.01, WM_METAL, WO_S | hd)->faces = WQ_ALL & ~(WQ_PY | WQ_NY); }
            }
        } else if (type == WR_ELEV) {
            const double c = xk + dir * 2.0, w0 = wo_min(xk, c), w1 = wo_max(xk, c); ROOM(w0, w1, z0, z1, WR_ELEV);
            cor[sd][ncor[sd]++] = wo_op_door((z0 + z1) / 2, 0.9, WO_LIFT);
            if (g_wo_shell) continue;
            wo_wall(1, c + dir * WO_TI / 2, z0, z1, WO_TI, H, 0, 0, NULL, 0);
            if (f) { double *h = hole[nh++]; h[0] = w0; h[1] = w1; h[2] = z0; h[3] = z1; }
            else { wo_b(w0 + 0.1, w1 - 0.1, 0, 0.02, z0 + 0.1, z1 - 0.1, WM_TILE, WO_S); wo_b(dir > 0 ? w1 - 0.14 : w0 + 0.1, dir > 0 ? w1 - 0.1 : w0 + 0.14, 0.02, 2.2, z0 + 0.1, z1 - 0.1, WM_CARB, WO_S); wo_b(w0 + 0.1, w1 - 0.1, 2.2, 2.26, z0 + 0.1, z1 - 0.1, WM_CARB, WO_S); }
        } else if (type == WR_UNIT) {      /* apartamento: sala com cozinha, banheiro junto ao corredor, quarto na fachada */
            const double Ll = (z1 - z0) * 0.56, zs = z0 + Ll, bd = 1.75, xb1 = xk + dir * bd, xw = xk + dir * (bd + WO_TI);
            ROOM(xa, xb, z0, zs, WR_LIVING); WoRoom *L = &R[nr - 1]; ROOM(wo_min(xk, xb1), wo_max(xk, xb1), zs + WO_TI, z1, WR_BATH); WoRoom *B = &R[nr - 1]; ROOM(wo_min(xw, xf), wo_max(xw, xf), zs + WO_TI, z1, WR_BED); WoRoom *Q = &R[nr - 1];
            const double pd = z0 + 0.15 + kd / 2, xbd = xk + dir * bd / 2, xqd = xw + dir * (0.12 + kd / 2);
            cor[sd][ncor[sd]++] = wo_op_door(pd, 0.9, WO_DOOR); own[0] = wo_op_door(xbd, dw, WO_DOOR); own[1] = wo_op_door(xqd, dw, WO_DOOR);
            wo_wall(0, zs + WO_TI / 2, xa, xb, WO_TI, H, 0, 0, own, 2); if (!g_wo_shell) wo_wall(1, xb1 + dir * WO_TI / 2, zs + WO_TI, z1, WO_TI, H, 0, 0, NULL, 0);
            wo_room_keep(L, wo_min(xk, xk + dir * 1.1), wo_max(xk, xk + dir * 1.1), pd - 0.6, pd + 0.6);
            for (int k = 0; k < 2; k++) { const double x = k ? xqd : xbd; wo_room_keep(L, x - 0.5, x + 0.5, zs - 1.0, zs); wo_room_keep(k ? Q : B, x - 0.48, x + 0.48, zs + WO_TI, zs + WO_TI + 0.95); }
            wo_windows(P, L, ext, next); wo_windows(P, Q, ext, next);
        } else {
            ROOM(xa, xb, z0, z1, type); WoRoom *m = &R[nr - 1]; const int front = fabs(z1 - hz) < 0.01;
            if ((type == WR_LIVING || type == WR_DINING) && !P->shared) { const double w = 1.5; cor[sd][ncor[sd]++] = (WoOp){z0 + 0.4 + w / 2, w, 0, 2.3, WO_VOID}; wo_room_keep(m, wo_min(xk, xk + dir * 0.8), wo_max(xk, xk + dir * 0.8), z0 + 0.3, z0 + 0.5 + w); }
            else if (type == WR_SHOP && front) {      /* loja: porta propria e vitrine na rua */
                const double pd = xk + dir * (0.25 + 0.5), v0 = wo_min(xk + dir * 1.45, xf - dir * 0.2), v1 = wo_max(xk + dir * 1.45, xf - dir * 0.2); ext[1][next[1]++] = wo_op_door(pd, 0.95, WO_ENTRY); if (v1 - v0 > 0.5) ext[1][next[1]++] = (WoOp){(v0 + v1) / 2, v1 - v0, 0.45, 2.3, WO_SHOPWIN};
                wo_room_keep(m, pd - 0.65, pd + 0.65, z1 - 1.3, z1); double *q = m->win[m->nwin++]; q[0] = 1; q[1] = v0; q[2] = v1; q[3] = 0.45;
            } else {
                const double pd = wo_chance(r, 0.5) || z1 - z0 < 1.9 ? z0 + 0.12 + kd / 2 : z1 - 0.12 - kd / 2; cor[sd][ncor[sd]++] = wo_op_door(pd, dw, WO_DOOR); wo_room_keep(m, wo_min(xk, xk + dir * 1.0), wo_max(xk, xk + dir * 1.0), pd - 0.5, pd + 0.5);
            }
            if (!(type == WR_SHOP && front)) wo_windows(P, m, ext, next);
            if (open) wo_room_keep(m, (xa + xb) / 2 - ow / 2, (xa + xb) / 2 + ow / 2, z0, z0 + 0.6);
        }
    }
    const double cc = (P->cx0 + P->cx1) / 2;
    if (!f) ext[1][next[1]++] = wo_op_door(cc, wo_min(P->cx1 - P->cx0 - 0.2, 1.0), WO_ENTRY); else ext[1][next[1]++] = (WoOp){cc, 0.8, 0.95, 2.14, WO_WIN};
    if (!f && P->backdoor) ext[0][next[0]++] = wo_op_door(cc, 0.9, WO_ENTRY); else ext[0][next[0]++] = (WoOp){cc, 0.8, 0.95, 2.14, WO_WIN};
    wo_wall(0, -P->D / 2 + WO_TE / 2, -P->W / 2, P->W / 2, WO_TE, H, -1, P->facade, ext[0], next[0]); wo_wall(0, P->D / 2 - WO_TE / 2, -P->W / 2, P->W / 2, WO_TE, H, 1, P->facade, ext[1], next[1]);
    wo_wall(1, -P->W / 2 + WO_TE / 2, -hz, hz, WO_TE, H, -1, P->facade, ext[2], next[2]); wo_wall(1, P->W / 2 - WO_TE / 2, -hz, hz, WO_TE, H, 1, P->facade, ext[3], next[3]);
    if (g_wo_shell) return;
    for (int sd = 0; sd < 2; sd++) if (lv->n[sd]) wo_wall(1, sd ? P->cx1 + WO_TI / 2 : P->cx0 - WO_TI / 2, -hz, hz, WO_TI, H, 0, 0, cor[sd], ncor[sd]);
    wo_slab(-P->W / 2, P->W / 2, -P->D / 2, P->D / 2, 0, f ? WO_SLAB : P->base, hole, nh, P->shared || P->shop ? WM_TILE : WM_WOODFLOOR, WM_CEIL, -1, WF_FLOOR | (f ? 0 : WF_FOUND));
    for (int i = 0; i < nr; i++) { wo_space(&R[i], H - WO_SLAB); if (R[i].type == WR_ELEV || R[i].type == WR_STAIR) continue;      /* a escada fica provada pelos comodos de cima */
        wo_target(&R[i]); }
    /* portas e passagens do corredor: a frente delas fica livre */
    for (int i = 0; i < g_wo_nopn; i++) { const WoOpn *o = &g_wo_opn[i]; if (o->type == WO_WIN || o->type == WO_SHOPWIN || o->sill > 0.2) continue; const double a = o->p - o->w / 2, b = o->p + o->w / 2;
        if (o->axis && (fabs(o->c - P->cx0 + WO_TI / 2) < 0.02 || fabs(o->c - P->cx1 - WO_TI / 2) < 0.02)) { const int l = o->c < P->cx0; wo_room_keep(&R[0], l ? P->cx0 : P->cx1 - 0.5, l ? P->cx0 + 0.5 : P->cx1, a, b); } else if (!o->axis && fabs(fabs(o->c) - hz) < WO_TE) wo_room_keep(&R[0], a, b, o->c > 0 ? hz - 1.1 : -hz, o->c > 0 ? hz : -hz + 1.1); }
    for (int i = 0; i < nr; i++) { if (R[i].type == WR_ELEV) continue; static WoLay L; memset(&L, 0, sizeof L); if (furnish && R[i].type != WR_STAIR) wo_furnish(&R[i], r, P->shared && R[i].type == WR_LIVING, &L); if (g_wo_fine && (R[i].type != WR_STAIR || last)) wo_finish(&R[i], H, &L, r); }
#undef ROOM
}
static void wo_facade(const WoPlan *P, WoRng *r);
static void wo_roof(const WoPlan *P, WoRng *r) {
    const double y = P->storeys * P->H, hw = P->W / 2, hd = P->D / 2;
    if (!g_wo_shell) { wo_slab(-hw, hw, -hd, hd, y, WO_SLAB, NULL, 0, WM_CONCRETE, WM_CEIL, -1, 0); }
    if (P->roof == 1) {      /* duas aguas: oitao cheio e as telhas por cima, com beiral */
        const int along = P->D >= P->W; const double half = along ? hw : hd, len = along ? hd : hw, rise = half * 0.36, eave = 0.5, a = atan2(rise, half), th = 0.05; const WoF o = wo_enter(0, y, 0, along ? 0 : 1.5707963267948966);
        WoPart *g = wo_part(WP_GABLE, 0, rise / 2, 0, half, rise / 2, len, P->facade, WO_S); g->faces &= ~WQ_NY;
        for (int k = -1; k <= 1; k += 2) { const double L = (half / cos(a) + eave) / 2, cx = k * (cos(a) * L), cy = rise - sin(a) * L; WoPart *t = wo_part(WP_BOX, cx + k * sin(a) * th, cy + cos(a) * th, 0, L, th, len + eave, WM_ROOFTILE, WO_S); wo_axes(t, wo_v(cos(a), -k * sin(a), 0), wo_v(k * sin(a), cos(a), 0), wo_v(0, 0, 1)); }
        wo_leave(o);
    } else {
        const double h = 0.9, t = 0.12; wo_b(-hw, hw, y, y + h, hd - t, hd, P->facade, WO_S); wo_b(-hw, hw, y, y + h, -hd, -hd + t, P->facade, WO_S); wo_b(-hw, -hw + t, y, y + h, -hd + t, hd - t, P->facade, WO_S); wo_b(hw - t, hw, y, y + h, -hd + t, hd - t, P->facade, WO_S);
        const double tx = wo_r(r, -0.4, 0.4) * hw, tz = -hd * 0.45; wo_b(tx - 0.8, tx + 0.8, y, y + 0.5, tz - 0.8, tz + 0.8, WM_CONCRETE, WO_S); wo_cyl(tx, tz, y + 0.5, y + 1.7, 0.72, 1.1, 10, WM_PLASTICB, WO_S);
        if (P->storeys > 3) { const double ex = -tx * 0.5 + (tx > 0 ? -hw * 0.45 : hw * 0.45); wo_b(ex - 1.3, ex + 1.3, y, y + 2.3, hd * 0.1 - 1.3, hd * 0.1 + 1.3, P->facade, WO_S); }
    }
}
/* profundidade de cada tipo de comodo ao longo do corredor: a menor que se usa e a maior que ainda parece um comodo de casa */
static const double g_wr_min[WR_N] = {[WR_LIVING] = 3.0, [WR_KITCHEN] = 2.2, [WR_BED] = 2.6, [WR_BATH] = 1.6, [WR_DINING] = 2.7, [WR_LAUNDRY] = 1.6, [WR_OFFICE] = 2.2, [WR_CLOSET] = 1.5, [WR_STORE] = 1.3, [WR_SHOP] = 3.0};
static const double g_wr_max[WR_N] = {[WR_LIVING] = 5.4, [WR_KITCHEN] = 4.2, [WR_BED] = 4.5, [WR_BATH] = 2.5, [WR_DINING] = 3.9, [WR_LAUNDRY] = 2.3, [WR_OFFICE] = 3.6, [WR_CLOSET] = 2.2, [WR_STORE] = 2.4, [WR_SHOP] = 99};
static double wo_room_grow(int t) { return wo_max(0.1, wo_min(g_wr_max[t], 9) - g_wr_min[t]); }
static int wo_has_room(const WoLevel *v, int t) { int k = 0; for (int s = 0; s < 2; s++) for (int i = 0; i < v->n[s]; i++) k += v->type[s][i] == t; return k; }
/* vaga funda demais para o tipo vira comodo mais complemento: a sala ganha jantar, a cozinha lavanderia, o quarto closet. O comodo
 * principal fica com a ponta que toca a fachada, onde estao as janelas */
static void wo_split(WoLevel *v) {
    for (int s = 0; s < 2; s++) for (int i = 0; i < v->n[s]; i++) {
        const int t = v->type[s][i]; if (t == WR_STAIR || t == WR_ELEV || t == WR_UNIT || t == WR_SHOP) continue; int up = i > 0;      /* os complementos entram antes (lado do fundo), ou depois se a vaga e a do fundo */
        for (int k = 0; v->n[s] < 7 && k < 3; k++) {
            const double L = v->len[s][i]; if (L <= g_wr_max[t] + 0.25) break;
            static const int more[WR_N][5] = {[WR_LIVING] = {WR_DINING, WR_OFFICE, WR_STORE}, [WR_KITCHEN] = {WR_LAUNDRY, WR_STORE, WR_DINING}, [WR_BED] = {WR_CLOSET, WR_BATH, WR_OFFICE, WR_STORE}, [WR_BATH] = {WR_LAUNDRY, WR_CLOSET, WR_STORE}, [WR_DINING] = {WR_STORE}, [WR_OFFICE] = {WR_STORE, WR_BATH}, [WR_STORE] = {WR_LAUNDRY, WR_OFFICE}, [WR_LAUNDRY] = {WR_STORE}, [WR_CLOSET] = {WR_STORE}};
            int c = 0; double lc = 0; for (int q = 0; q < 5 && more[t][q] && !c; q++) { const int m = more[t][q], have = wo_has_room(v, m), lim = m == WR_CLOSET ? wo_has_room(v, WR_BED) : m == WR_BATH ? 2 : 1; if (have >= lim) continue; const double x = wo_clamp(L - WO_TI - g_wr_max[t], g_wr_min[m] + 0.2, g_wr_max[m]); if (L - WO_TI - x >= g_wr_min[t] + 0.4) { c = m; lc = x; } }
            if (!c) break;
            const int at = up ? i : i + 1; for (int q = v->n[s]; q > at; q--) { v->type[s][q] = v->type[s][q - 1]; v->len[s][q] = v->len[s][q - 1]; } v->n[s]++; if (up) i++;
            v->type[s][at] = c; v->len[s][at] = lc; v->len[s][i] = L - WO_TI - lc;
        }
        if (!up) while (i + 1 < v->n[s] && v->type[s][i + 1] != WR_STAIR && v->len[s][i + 1] <= g_wr_max[v->type[s][i + 1]] + 0.25) i++;
    }
}
/* planta para a caixa pedida; 0 se nao cabe. kind: 0 casa, 1 predio de apartamentos, 2 comercio */
static int wo_plan(WoPlan *P, int kind, double W, double D, int storeys, WoRng *r) {
    memset(P, 0, sizeof *P); WoSlot sl[2][4]; int sn[2] = {0, 0}; P->W = W; P->D = D; P->storeys = storeys; P->H = kind == 2 ? 3.15 : 2.8; P->facade = g_wo_paint[wo_i(r, 0, 7)]; if (g_wo_style) { static const int pal[4][3] = {{0}, {WM_WHITE, WM_WHITE, WM_GREY}, {WM_CREAM, WM_OCHRE, WM_ROSE}, {WM_BRICK, WM_BRICK, WM_BRICK}}; P->facade = pal[g_wo_style][wo_i(r, 0, 2)]; } if (g_wo_paintask) P->facade = g_wo_paintask - 1; P->sides = kind != 2; P->shared = kind == 1; P->shop = kind == 2; P->backdoor = kind != 1; P->base = WO_SLAB;
    P->roof = kind == 0 && wo_chance(r, 0.8); if (kind == 0 && g_wo_style) P->roof = g_wo_style == WY_CLASSIC ? 1 : g_wo_style == WY_MODERN ? 0 : wo_chance(r, 0.5); if (g_wo_roofask) P->roof = g_wo_roofask == 2; P->stairw = kind == 0 ? WS(WS_HOMESTAIR_W) : WS(WS_STAIR_W); const double cw = kind == 1 ? 1.5 : WS(WS_CORRIDOR), T = D - 2 * WO_TE, sw = 2 * P->stairw + 0.1, need = wo_stair_run(P->H) + P->stairw + 0.02;
    if (g_wo_rooms.storeys && kind != 1) {      /* comodos pedidos: duas colunas ao lado do corredor; a escada fica no fundo da direita */
        const double both = W - 2 * WO_TE - cw - 2 * WO_TI, right = wo_max(storeys > 1 ? need : 2.6, both * 0.46), left = both - right; if (left < 2.6) return 0;
        P->cx0 = -W / 2 + WO_TE + left + WO_TI; P->cx1 = P->cx0 + cw; const int stair = storeys > 1; if (storeys > 4) return 0; P->nlv = storeys;
        for (int f = 0; f < storeys; f++) {      /* cada andar tem as suas paredes; so a escada repete o lugar */
            const int q = f < g_wo_rooms.storeys ? f : g_wo_rooms.storeys - 1, m = g_wo_rooms.n[q]; WoLevel *v = &P->lv[f]; int type[2][5], cnt[2] = {0, 0}; const double L[2] = {T, T - (stair ? sw + WO_TI : 0)}; double used[2] = {0, 0};
            for (int i = 0; i < m; i++) {      /* cada comodo vai para a coluna onde sobra mais folga; a sala comeca pela esquerda */
                const int t = g_wo_rooms.type[q][i]; const double mn = g_wr_min[t]; int c = L[0] - used[0] >= L[1] - used[1] ? 0 : 1; if (used[c] + mn > L[c] || cnt[c] == 5) c = !c;
                if (used[c] + mn + (cnt[c] ? WO_TI : 0) > L[c] + 1e-9 || cnt[c] == 5) return 0;
                used[c] += mn + (cnt[c] ? WO_TI : 0); type[c][cnt[c]++] = t;
            }
            for (int c = 0; c < 2; c++) {
                if (!cnt[c]) { if (L[c] < 1.6) return 0; type[c][cnt[c]++] = c || wo_has_room(v, WR_OFFICE) ? WR_STORE : WR_OFFICE; }      /* coluna que o pedido deixou vazia */
                double ex = 0, sum = 0; for (int i = 0; i < cnt[c]; i++) { ex += wo_room_grow(type[c][i]); sum += g_wr_min[type[c][i]]; } const double rest = L[c] - sum - (cnt[c] - 1) * WO_TI;
                int k = 0; if (c && stair) { v->type[c][k] = WR_STAIR; v->len[c][k++] = sw; }
                for (int i = cnt[c] - 1; i >= 0; i--) { v->type[c][k] = type[c][i]; v->len[c][k++] = g_wr_min[type[c][i]] + rest * wo_room_grow(type[c][i]) / ex; }      /* o primeiro da lista fica na frente */
                v->n[c] = k;
            }
        }
    } else if (kind == 1) {
        const double V = (W - 2 * WO_TE - cw - 2 * WO_TI) / 2, U = (T - sw - 2 * WO_TI) / 2; if (V < 4.6 || U < 5.6) return 0;
        P->cx0 = -cw / 2; P->cx1 = cw / 2; const WoSlot u = {U, WR_UNIT, WR_UNIT};
        for (int s = 0; s < 2; s++) { sn[s] = 3; sl[s][0] = sl[s][2] = u; }
        sl[0][1] = (WoSlot){sw, WR_STAIR, WR_STAIR}; sl[1][1] = (WoSlot){sw, WR_ELEV, WR_ELEV};
    } else {
        const double both = W - 2 * WO_TE - cw - 2 * WO_TI, right = wo_max(need, both * 0.46), left = both - right; if (T < 7.4) return 0;
        const int A = kind == 2 ? WR_SHOP : WR_LIVING, B = kind == 2 ? WR_STORE : WR_KITCHEN, C = kind == 2 ? WR_OFFICE : WR_BED;
        if (left < 2.8) {      /* lote estreito: comodos de um lado so, terreo */
            const double V = W - 2 * WO_TE - cw - WO_TI; if (V < 2.6 || storeys > 1 || T < 8.4) return 0;
            P->cx0 = -W / 2 + WO_TE + V + WO_TI; P->cx1 = P->cx0 + cw; const double bt = 1.7, rest = T - bt - 2 * WO_TI; sn[0] = 3;
            sl[0][0] = (WoSlot){rest * 0.46, kind == 2 ? WR_STORE : WR_BED, WR_BED}; sl[0][1] = (WoSlot){bt, WR_BATH, WR_BATH}; sl[0][2] = (WoSlot){rest * 0.54, A, A};
        } else {
            P->cx0 = -W / 2 + WO_TE + left + WO_TI; P->cx1 = P->cx0 + cw;
            if (T > 9.6) { const double rest = T - 2 * WO_TI, k = 2.7; sn[0] = 3; sl[0][0] = (WoSlot){(rest - k) * 0.44, C, C}; sl[0][1] = (WoSlot){k, B, C}; sl[0][2] = (WoSlot){(rest - k) * 0.56, A, kind == 2 ? WR_OFFICE : WR_LIVING}; }
            else { sn[0] = 2; sl[0][0] = (WoSlot){(T - WO_TI) * 0.42, B, C}; sl[0][1] = (WoSlot){(T - WO_TI) * 0.58, A, kind == 2 ? WR_OFFICE : WR_BED}; }
            if (storeys > 1) { const double rest = T - sw - 2 * WO_TI, b = wo_clamp(rest * 0.36, 1.7, 2.4); if (rest - b < 2.4) return 0; sn[1] = 3; sl[1][0] = (WoSlot){b, WR_BATH, WR_BATH}; sl[1][1] = (WoSlot){sw, WR_STAIR, WR_STAIR}; sl[1][2] = (WoSlot){rest - b, kind == 2 && rest - b > 3 ? WR_SHOP : C, C}; }
            else { const double rest = T - 2 * WO_TI, b = 1.8; sn[1] = 3; sl[1][0] = (WoSlot){(rest - b) / 2, C, C}; sl[1][1] = (WoSlot){b, WR_BATH, WR_BATH}; sl[1][2] = (WoSlot){(rest - b) / 2, C, C}; }
        }
    }
    if (!P->nlv) { P->nlv = storeys > 1 ? 2 : 1; for (int f = 0; f < P->nlv; f++) for (int c = 0; c < 2; c++) { P->lv[f].n[c] = sn[c]; for (int i = 0; i < sn[c]; i++) { P->lv[f].type[c][i] = f ? sl[c][i].upper : sl[c][i].ground; P->lv[f].len[c][i] = sl[c][i].len; } } }
    for (int f = 0; f < P->nlv; f++) { WoLevel *v = &P->lv[f]; if (kind != 1) wo_split(v); for (int c = 0; c < 2; c++) { double z = -D / 2 + WO_TE; for (int i = 0; i < v->n[c]; i++) { v->z[c][i] = z; z += v->len[c][i] + WO_TI; } } }
    return 1;
}
/* levanta a construcao no referencial corrente (y = 0 no piso). inside: 0 casca, 1 com interior, 2 interior mobiliado */
static int wo_build(const WoPlan *P, int inside, WoRng *r) {
    const int kind = P->shared ? WG_APT : P->shop ? WG_SHOP : WG_HOUSE, p0 = g_sc.np; g_wo_nfo = 0; if (wo_has(kind)) inside = 0;      /* modelo do usuario: fica a caixa que bate */
    { static const int ac[4] = {WM_SAGE, WM_DUSK, WM_CLAY, WM_SAGE}; WoRng q = wo_rng(r->s ^ 77, 5); wo_palette(&q); g_wo_accent = ac[wo_i(&q, 0, 3)]; }      /* paleta do interior, sem gastar o sorteio da casa */
    const int e = wo_entity(); g_wo_shell = !inside; g_sc.buildings++; g_sc.enterable += inside > 0; g_sc.storeys += P->storeys;
    if (!inside) { WoPart *b = wo_b(-P->W / 2, P->W / 2, -P->base, P->storeys * P->H, -P->D / 2, P->D / 2, P->facade, WO_S | WF_FOUND); b->mat2 = WM_CONCRETE; b->mask2 = WQ_PY; b->faces &= ~WQ_NY; }
    for (int f = 0; f < P->storeys; f++) { const WoF o = wo_enter(0, f * P->H, 0, 0); WoRng q = *r; g_wo_fy = f * P->H; wo_storey(P, f, inside > 1, &q); wo_leave(o); wo_rand(r); }
    wo_roof(P, r); if (g_wo_style && inside) wo_facade(P, r); g_wo_shell = 0; g_sc.ent = e; wo_spot(kind, p0, P->W, P->storeys * P->H + (P->roof ? 0.25 * P->W : 0.9), P->D, 1); return e;
}
