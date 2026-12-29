/* ---------- body/world_rooms.c: arranjo dos moveis por tipo de comodo, acabamento e luz ----------
 * O arranjo escolhe lugares em papel (retangulo do movel e o espaco de uso na frente dele) e so desenha no fim. Um lugar vale quando nao
 * encosta na frente das portas, nao tapa janela nem cortina, e ainda se anda de uma porta a outra e ate a frente de cada movel. */
typedef struct { int item, side, opt; double u, w, gap; } WoPut;
typedef struct { WoRoom *m; WoRng *r; double got[32][4], use[32][4]; WoPut p[32]; int n; WoPut rug[4]; int nrug; double cur[4][4]; int ncur; } WoLay;
enum { WL_CORNER = 1, WL_MID = 2, WL_NOWIN = 4, WL_FARDOOR = 8, WL_WIN = 16, WL_LONG = 32 };
static double wl_len(const WoRoom *m, int side) { return side < 2 ? m->x1 - m->x0 : m->z1 - m->z0; }
static double wl_dep(const WoRoom *m, int side) { return side < 2 ? m->z1 - m->z0 : m->x1 - m->x0; }
static double wl_u0(const WoRoom *m, int side) { return side < 2 ? m->x0 : m->z0; }
static const int g_wl_opp[4] = {1, 0, 3, 2}, g_wl_sgn[4] = {1, -1, -1, 1};      /* sgn: +x do movel no sentido de u */
static void wl_rect(const WoRoom *m, int side, double u, double w, double g0, double g1, double *a) {      /* faixa u +- w/2, de g0 a g1 da parede */
    if (side < 2) { a[0] = u - w / 2; a[1] = u + w / 2; a[2] = side ? m->z1 - g1 : m->z0 + g0; a[3] = side ? m->z1 - g0 : m->z0 + g1; } else { a[2] = u - w / 2; a[3] = u + w / 2; a[0] = side == 3 ? m->x1 - g1 : m->x0 + g0; a[1] = side == 3 ? m->x1 - g0 : m->x0 + g1; }
}
/* anda-se da primeira porta a todas as outras e a frente de cada movel? Malha de 0,1 m; moveis e paredes crescem 0,24 m na casa sozinha e 0,3 nas de encosta e cidade, que giram com a rua */
static int wl_walk(const WoLay *L) {
    const WoRoom *m = L->m; if (!m->nkeep) return 1;
    enum { S = 160 }; static unsigned char c[S * S]; static short q[S * S][2]; const double g = 0.1, r = g_wo_fine ? 0.24 : 0.3; const int nx = (int)((m->x1 - m->x0) / g) + 1, nz = (int)((m->z1 - m->z0) / g) + 1; if (nx > S || nz > S) return 1;
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        const double x = m->x0 + i * g, z = m->z0 + j * g, p[4] = {x, x, z, z}; int b = x < m->x0 + r || x > m->x1 - r || z < m->z0 + r || z > m->z1 - r;
        for (int k = 0; k < L->n && !b; k++) b = wo_rect_hit(p, L->got[k], r);
        for (int k = 0; k < m->nwall && !b; k++) b = wo_rect_hit(p, m->wall[k], r);
        c[j * S + i] = (unsigned char)b;
    }
    int h = 0, t = 0;
    for (int k = 0; k < m->nkeep + L->n; k++) {
        const int door = k < m->nkeep; const double *a = door ? m->keep[k] : L->use[k - m->nkeep]; int all = 0, in = 0; if (!door && (a[1] - a[0] < 0.15 || a[3] - a[2] < 0.15)) continue; const double e = door ? 0 : 0.12;
        for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { const double x = m->x0 + i * g, z = m->z0 + j * g; if (x < a[0] - e || x > a[1] + e || z < a[2] - e || z > a[3] + e) continue; if (c[j * S + i] == 1) continue; if (!k && !t) { c[j * S + i] = 2; q[t][0] = (short)i; q[t++][1] = (short)j; } all++; in += c[j * S + i] == 2; }
        if (!k) { for (; h < t; h++) for (int d = 0; d < 4; d++) { const int i = q[h][0] + (d == 0) - (d == 1), j = q[h][1] + (d == 2) - (d == 3); if (i < 0 || j < 0 || i >= nx || j >= nz || c[j * S + i]) continue; c[j * S + i] = 2; q[t][0] = (short)i; q[t++][1] = (short)j; } if (!t) return !L->n; continue; }
        if (door ? in * 5 < all * 2 : !in) return 0;
    }
    return t > 20 || !L->n;
}
/* reserva um lugar; pad: folga lateral; join: pode encostar no movel anterior. Devolve 1 se vale */
static int wl_push(WoLay *L, int item, int side, double u, double w, double gap, double pad, int opt, int join, int walk) {
    const WoRoom *m = L->m; const WoItem *it = &g_wi[item]; if (L->n >= 32) return 0; if (w <= 0) w = it->w;
    double a[4], b[4], full[4]; const double y = opt & 2 && item == WI_COUNTER ? 2.25 : g_wo_fine && (item == WI_DRESSER || item == WI_BASIN || item == WI_CONSOLE) ? 1.95 : it->h, d = it->d, W = w + pad; wl_rect(m, side, u, W, gap, gap + d, a); wl_rect(m, side, u, w, gap + d, gap + d + it->front, b); wl_rect(m, side, u, W, gap, gap + d + wo_min(it->front, 0.3), full);
    if (full[0] < m->x0 + 0.002 || full[1] > m->x1 - 0.002 || full[2] < m->z0 + 0.002 || full[3] > m->z1 - 0.002) return 0;
    for (int i = 0; i < m->nkeep; i++) if (wo_rect_hit(a, m->keep[i], 0)) return 0;
    for (int i = 0; i < m->nwall; i++) if (wo_rect_hit(a, m->wall[i], 0.02)) return 0;
    for (int i = 0; i < L->ncur; i++) if (wo_rect_hit(a, L->cur[i], 0)) return 0;
    for (int i = 0; i < L->n; i++) if (wo_rect_hit(a, L->got[i], join ? -0.004 : 0.02) || (!join && (wo_rect_hit(b, L->got[i], 0) || wo_rect_hit(a, L->use[i], 0)))) return 0;
    if (gap < 0.5) for (int i = 0; i < m->nwin; i++) if ((int)m->win[i][0] == side && y > m->win[i][3] - 0.02 && u - w / 2 < m->win[i][2] + 0.07 && u + w / 2 > m->win[i][1] - 0.07) return 0;
    memcpy(L->got[L->n], a, sizeof a); memcpy(L->use[L->n], b, sizeof b); L->p[L->n++] = (WoPut){item, side, opt, u, w, gap};
    if (walk && !wl_walk(L)) { L->n--; return 0; }
    return 1;
}
/* melhor lugar encostado numa parede, conforme a preferencia */
static int wl_best(WoLay *L, int item, double w, double pad, int pref, int opt) {
    const WoRoom *m = L->m; if (w <= 0) w = g_wi[item].w; typedef struct { double s, u, g; int side; } C; C c[400]; int n = 0; const double low = L->ncur ? 0.16 : 0.025;
    for (int side = 0; side < 4; side++) {
        const double len = wl_len(m, side), u0 = wl_u0(m, side), room = len - w - pad - 0.05; if (room < 0) continue; int win = 0; for (int i = 0; i < m->nwin; i++) win |= (int)m->win[i][0] == side;
        const int k = (int)(room / 0.1) + 1; for (int i = 0; i <= k && n < 400; i++) {
            const double u = u0 + 0.025 + (w + pad) / 2 + room * i / k, mid = fabs(u - u0 - len / 2) / len, edge = wo_min(u - u0, u0 + len - u) - (w + pad) / 2; double s = wo_u(L->r) * 0.12;
            if (pref & WL_CORNER) s -= edge * 1.5; if (pref & WL_MID) s -= mid * 2; if (pref & WL_NOWIN) s -= win * 0.8; if (pref & WL_LONG) s += len * 0.3;
            if (pref & WL_WIN) for (int q = 0; q < m->nwin; q++) if ((int)m->win[q][0] == side) s += 1.5 - fabs(u - (m->win[q][1] + m->win[q][2]) / 2);
            if ((pref & WL_FARDOOR) && m->nkeep) { double a[4]; wl_rect(m, side, u, w, 0, 0.5, a); s += 0.35 * hypot((a[0] + a[1] - m->keep[0][0] - m->keep[0][1]) / 2, (a[2] + a[3] - m->keep[0][2] - m->keep[0][3]) / 2); }
            double cu[4], a[4]; int over = 0; wl_rect(m, side, u, w + pad, 0, 0.1, a); for (int q = 0; q < L->ncur; q++) { memcpy(cu, L->cur[q], sizeof cu); over |= wo_rect_hit(a, cu, 0); }
            c[n++] = (C){s, u, over ? low : 0.025, side};
        }
    }
    for (int t = 0; t < 70 && t < n; t++) { int b = t; for (int i = t + 1; i < n; i++) if (c[i].s > c[b].s) b = i; const C x = c[b]; c[b] = c[t]; c[t] = x; if (wl_push(L, item, x.side, x.u, w, x.g, pad, opt, 0, 1)) return 1; }
    return 0;
}
static void wl_rug(WoLay *L, int side, double u, double w, double g0, double d) {      /* encolhe para sobrar uma faixa de piso ate a parede */
    if (L->nrug >= 4 || !g_wo_fine) return;
    const WoRoom *m = L->m; const double u0 = wl_u0(m, side) + 0.12, u1 = u0 + wl_len(m, side) - 0.24, D = wl_dep(m, side) - 0.14; w = wo_min(w, 2 * wo_min(u - u0, u1 - u)); g0 = wo_max(g0, 0.03); d = wo_min(d, D - g0); if (w < 0.55 || d < 0.45) return;
    double a[4]; wl_rect(m, side, u, w, g0, g0 + d, a); for (int i = 0; i < m->nwall; i++) if (wo_rect_hit(a, m->wall[i], 0.02)) return;
    for (int i = 0; i < L->nrug; i++) { double b[4]; const WoPut *p = &L->rug[i]; wl_rect(m, p->side, p->u, p->w, p->gap, p->gap + p->opt / 100.0, b); if (wo_rect_hit(a, b, 0.05)) return; }
    for (int i = 0; i < L->n; i++) if (w < 1 && wo_rect_hit(a, L->got[i], 0)) return;      /* tapetinho nao entra embaixo de movel */
    L->rug[L->nrug++] = (WoPut){WI_RUG, side, (int)(d * 100 + 0.5), u, w, g0};
}
static WoF wl_enter(const WoRoom *m, int side, double u, double gap) { static const double yaw[4] = {0, 3.141592653589793, 1.5707963267948966, -1.5707963267948966}; return side == 0 ? wo_enter(u, 0, m->z0 + gap, yaw[0]) : side == 1 ? wo_enter(u, 0, m->z1 - gap, yaw[1]) : side == 2 ? wo_enter(m->x0 + gap, 0, u, yaw[2]) : wo_enter(m->x1 - gap, 0, u, yaw[3]); }
static void wl_draw(WoLay *L) {
    for (int i = 0; i < L->nrug + L->n; i++) {
        const WoPut *p = i < L->nrug ? &L->rug[i] : &L->p[i - L->nrug]; const WoItem *it = &g_wi[p->item]; const WoF o = wl_enter(L->m, p->side, p->u, p->gap); const int was = g_sc.ent, p0 = g_sc.np; const double d = p->item == WI_RUG ? p->opt / 100.0 : it->d;
        wo_entity(); g_wi_opt = p->opt; wq_begin(); it->draw(L->r, p->w); wq_end(); g_sc.ent = was; const WoF c = wo_enter(0, 0, d / 2, 0); wo_spot(WG_ITEM + p->item, p0, p->w, it->h, d, -1); wo_leave(c); wo_leave(o);
    }
}
/* ---- os arranjos ---- */
static int wl_living(WoLay *L, int small) {
    const WoRoom *m = L->m; double best = -1e9; int bs = -1; double bu = 0, bw = 0, bt = 0, bg = 0; const int n0 = L->n;
    for (int s = 0; s < 4; s++) for (int q = 0; q < 3; q++) for (double u = wl_u0(m, s) + 0.75; u <= wl_u0(m, s) + wl_len(m, s) - 0.75; u += 0.1) {
        static const double SW[3] = {2.3, 1.9, 1.7}, TW[3] = {1.9, 1.6, 1.4}; const double D = wl_dep(m, s), free_ = D - 0.42 - 0.94; if (free_ < 1.3) break; const int o = g_wl_opp[s];
        for (int fl = 0; fl < 3; fl++) {      /* sofa na parede, a frente da cortina, ou solto na sala */
            const double g = fl == 0 ? 0.03 : fl == 1 ? 0.17 : free_ - 2.5; if (fl == 2 && g < 0.75) break; const double dist = free_ - g; if (dist > 3.9 || dist < 1.2) continue;
            const double score = -0.55 * q - 0.6 * (fl == 2) - 0.1 * (fl == 1) - 0.5 * fabs(dist - 2.6) - 0.5 * fabs(u - wl_u0(m, s) - wl_len(m, s) / 2); if (score <= best) continue;
            if (wl_push(L, WI_TV, s, u, TW[q], 0.03, 0, 0, 0, 0) && wl_push(L, WI_SOFA, o, u, SW[q], g, 0, 0, 0, 1)) { best = score; bs = s; bu = u; bw = SW[q]; bt = TW[q]; bg = g; }
            L->n = n0;
        }
    }
    if (bs < 0) { wl_best(L, WI_SOFA, 1.7, 0, WL_MID, 0); return 0; }
    const int o = g_wl_opp[bs]; wl_push(L, WI_TV, bs, bu, bt, 0.03, 0, 0, 0, 0); wl_push(L, WI_SOFA, o, bu, bw, bg, 0, 0, 0, 0); const double dist = wl_dep(m, bs) - 0.42 - 0.94 - bg, front = bg + 0.94;
    if (dist > 1.65) { wl_push(L, WI_COFFEE, o, bu, bw > 2 ? 1.1 : 0.9, front + 0.42, 0, 0, 0, 1); wl_rug(L, o, bu, bw + 0.35, front - 0.3, wo_min(1.9, dist - 0.1)); }
    if (small) return 1;
    const int k0 = wo_chance(L->r, 0.5) ? 1 : -1; for (int k = 0; k < 2; k++) wl_push(L, k ? WI_FLOORLAMP : WI_SIDE, o, bu + (k ? -k0 : k0) * (bw / 2 + 0.27), 0, bg, 0, 0, 1, 1);
    if (dist > 1.9) for (int k = -1; k <= 1; k += 2) {      /* poltronas dos lados da mesa de centro, de frente uma para a outra */
        const int p = bs < 2 ? (k < 0 ? 2 : 3) : (k < 0 ? 0 : 1); const double c = bu + k * (0.55 + 0.38), back = k < 0 ? c - 0.84 - wl_u0(m, bs) : wl_u0(m, bs) + wl_len(m, bs) - c - 0.84, z = front + 0.42 + 0.3, v = o == 0 || o == 2 ? wl_u0(m, p) + z : wl_u0(m, p) + wl_len(m, p) - z; if (back > 0.02) wl_push(L, WI_ARMCHAIR, p, v, 0, back, 0, 0, 0, 1);
    }
    return 1;
}
static void wl_extra(WoLay *L, int n) { for (int i = 0; i < n; i++) wl_best(L, WI_PLANT, 0, 0, WL_CORNER, 0); }
static void wl_bedroom(WoLay *L) {
    const WoRoom *m = L->m; double best = -1e9, bu = 0, bw = 0; int bs = -1; const int n0 = L->n; static const double W[3] = {1.6, 1.4, 0.95};
    for (int q = 0; q < 3 && bs < 0; q++) for (int s = 0; s < 4; s++) { int win = 0; for (int i = 0; i < m->nwin; i++) win |= (int)m->win[i][0] == s; for (double u = wl_u0(m, s) + 0.05 + W[q] / 2; u <= wl_u0(m, s) + wl_len(m, s) - W[q] / 2 - 0.05; u += 0.1) {
        const double score = -fabs(u - wl_u0(m, s) - wl_len(m, s) / 2) * 0.8 - win * 0.5 + wl_dep(m, s) * 0.1; if (score <= best) continue;
        if (wl_push(L, WI_BED, s, u, W[q], 0.02, q < 2 ? 0.8 : 0, 0, 0, 1)) { best = score; bs = s; bu = u; bw = W[q]; } L->n = n0; } }
    if (bs >= 0) { wl_push(L, WI_BED, bs, bu, bw, 0.02, 0, 0, 0, 0); for (int k = -1; k <= 1; k += 2) wl_push(L, WI_NIGHT, bs, bu + k * (bw / 2 + 0.27), 0, 0.02, 0, 0, 1, 1); wl_rug(L, bs, bu, bw + 1.0, 0.8, 1.7); }
    for (double w = 2.6; w > 0.95; w -= 0.4) if (wl_best(L, WI_WARD, w, 0, WL_CORNER | WL_NOWIN, 0)) break;
    if (!wl_best(L, WI_DRESSER, 0, 0, WL_MID | WL_NOWIN, 0)) wl_best(L, WI_DESK, 1.2, 0, WL_WIN, 0);
    if ((m->x1 - m->x0) * (m->z1 - m->z0) > 14) wl_best(L, WI_ARMCHAIR, 0, 0, WL_WIN | WL_CORNER, 0);
    wl_extra(L, 1);
}
/* bancada numa parede so: geladeira, bancada, fogao, bancada com pia; a pia procura a janela */
static int wl_run(WoLay *L, int side, double at, int dir, double wa, double wb, int fridge) {
    const WoRoom *m = L->m; double u = at; const struct { int item; double w; int opt; } S[4] = {{WI_FRIDGE, 0.72, 0}, {WI_COUNTER, wa, 2}, {WI_STOVE, 0.6, 0}, {WI_COUNTER, wb, 3}};
    for (int i = fridge ? 0 : 1; i < 4; i++) { if (S[i].w <= 0) continue; const double c = u + dir * S[i].w / 2; if (!wl_push(L, S[i].item, side, c, S[i].w, 0.025, 0, S[i].opt, 1, 0) && !(S[i].item == WI_COUNTER && wl_push(L, S[i].item, side, c, S[i].w, 0.025, 0, S[i].opt & 1, 1, 0))) return 0; u += dir * S[i].w; }
    (void)m; return wl_walk(L);
}
static int wl_kitchen(WoLay *L, int small, int table) {
    const WoRoom *m = L->m; const int n0 = L->n; double best = -1e9, ba = 0, A = 0, B = 0; int bs = -1, bd = 1, bf = 1; static const double WA[4] = {0, 0.5, 0.9, 1.2}, WB[6] = {0.6, 0.9, 1.2, 1.5, 1.8, 2.2};
    for (int s = 0; s < 4; s++) for (int d = -1; d <= 1; d += 2) for (double off = 0.03; off < wl_len(m, s) - 1.5; off += 0.15) for (int i = small ? 1 : 0; i < (small ? 2 : 4); i++) for (int j = 0; j < (small ? 3 : 6); j++) {
        const double u0 = wl_u0(m, s), len = 0.72 + WA[i] + 0.6 + WB[j], at = d > 0 ? u0 + off : u0 + wl_len(m, s) - off; if (off + len > wl_len(m, s) - 0.02) break; const double sink = at + d * (len - WB[j] / 2);
        double sc = wo_min(len, small ? 2.4 : 4.4) + (WA[i] > 0.4) * 0.5 - off * 0.6; for (int k = 0; k < m->nwin; k++) if ((int)m->win[k][0] == s) sc += 1 - wo_min(1, fabs(sink - (m->win[k][1] + m->win[k][2]) / 2)); if (sc <= best) continue;
        if (wl_run(L, s, at, d, WA[i], WB[j], 1)) { best = sc; bs = s; ba = at; bd = d; A = WA[i]; B = WB[j]; bf = 1; } L->n = n0;
    }
    if (bs < 0) { wl_best(L, WI_COUNTER, 1.2, 0, WL_CORNER, 1); wl_best(L, WI_STOVE, 0, 0, WL_NOWIN, 0); wl_best(L, WI_FRIDGE, 0, 0, WL_CORNER, 0); return 0; }
    wl_run(L, bs, ba, bd, A, B, bf); if (small) return 1;
    const double mid = ba + bd * (0.72 + A + 0.6 + B) / 2, dep = wl_dep(m, bs); int ok = 0;
    if (!table) for (double w = 2.0; w > 1.1 && !ok; w -= 0.2) for (int t = 0; t < 9 && !ok; t++) ok = wl_push(L, WI_ISLAND, bs, wo_clamp(mid + (t + 1) / 2 * (t & 1 ? 0.15 : -0.15), wl_u0(m, bs) + w / 2 + 0.1, wl_u0(m, bs) + wl_len(m, bs) - w / 2 - 0.1), w, wo_max(0.66 + 0.95, wo_min(0.66 + 1.1, dep - 1.2 - 0.75)), 0, 0, 0, 1);
    if (!ok) for (double w = table ? 1.6 : 1.2; w > 0.85 && !ok; w -= 0.2) for (int e = 0; e < 2 && !ok; e++) { const int s = e ? (bs + 2) % 4 : bs; const double D = wl_dep(m, s); for (int t = 0; t < 12 && !ok; t++) { const double g = wo_clamp((D - 1.74) / 2 + (t % 4) * 0.2 * (e ? 0 : 1), 0.05, wo_max(0.05, D - 1.8)); ok = wl_push(L, WI_TABLE, s, wl_u0(m, s) + wl_len(m, s) / 2 + (t / 4 - 1) * 0.35, w, g, 0, 0, 0, 1); } }
    if (wl_len(m, bs) * dep > 13) wl_best(L, WI_SIDEBOARD, 1.2, 0, WL_MID | WL_NOWIN, 0);
    wl_extra(L, 1); return 1;
}
static void wl_bathroom(WoLay *L) {
    const WoRoom *m = L->m; const double A = (m->x1 - m->x0) * (m->z1 - m->z0); const int n0 = L->n;
    for (int t = A > 5.5 ? 0 : 1; t < 4; t++) {      /* com banheira; sem; box menor; o essencial */
        L->n = n0; const double sw = t < 2 ? 1.2 : 0.9; int ok = 1; if (t < 3) ok = wl_best(L, WI_SHOWER, sw, 0, WL_CORNER | WL_NOWIN | WL_FARDOOR, 0);
        if (ok && L->n > n0) { WoPut *p = &L->p[L->n - 1]; const double u0 = wl_u0(m, p->side), a = p->u - sw / 2 - u0, b = u0 + wl_len(m, p->side) - p->u - sw / 2; int o = 0; if (a > 0.06) o |= g_wl_sgn[p->side] > 0 ? 1 : 2; if (b > 0.06) o |= g_wl_sgn[p->side] > 0 ? 2 : 1; p->opt = o; }
        if (ok && !t) ok = wl_best(L, WI_BATHTUB, 0, 0, WL_CORNER | WL_FARDOOR, 0);
        if (ok) ok = wl_best(L, WI_BASIN, A > 8 ? 1.3 : A > 4 ? 0.9 : 0.6, A > 4 ? 0.5 : 0.1, WL_MID | WL_NOWIN, 0) || wl_best(L, WI_BASIN, 0.6, 0.06, WL_NOWIN, 0);
        if (ok) ok = wl_best(L, WI_TOILET, 0, t < 3 ? 0.4 : 0.1, WL_CORNER, 0); if (ok) break;
    }
    if (A > 9) { wl_best(L, WI_PLANT, 0, 0, WL_WIN | WL_CORNER, 0); wl_best(L, WI_SHELF, 0.8, 0, WL_CORNER | WL_NOWIN, 0); }
    if (L->n == n0) { wl_best(L, WI_TOILET, 0, 0, 0, 0); wl_best(L, WI_BASIN, 0.5, 0, 0, 0); }
    for (int i = n0; i < L->n; i++) if (L->p[i].item == WI_BASIN || L->p[i].item == WI_BATHTUB) wl_rug(L, L->p[i].side, L->p[i].u, 0.8, L->p[i].gap + g_wi[L->p[i].item].d + 0.08, 0.5);
}
static void wl_dining(WoLay *L) {
    const WoRoom *m = L->m; const int s = m->x1 - m->x0 > m->z1 - m->z0 ? 0 : 2; int ok = 0; for (double w = 2.2; w > 0.85 && !ok; w -= 0.2) for (int e = 0; e < 2 && !ok; e++) for (int t = 0; t < 15 && !ok; t++) { const int q = e ? (s + 2) % 4 : s; const double D = wl_dep(m, q), U = wl_len(m, q); if (w > U - 1.1) continue; ok = wl_push(L, WI_TABLE, q, wl_u0(m, q) + U / 2 + (t % 5 - 2) * 0.12, w, wo_max(0.05, (D - 1.74) / 2 + (t / 5 - 1) * 0.15), 0, 0, 0, 1); if (ok) wl_rug(L, q, L->p[L->n - 1].u, w + 0.8, L->p[L->n - 1].gap - 0.12, 1.98); }
    if (!wl_best(L, WI_SIDEBOARD, 1.6, 0, WL_MID | WL_NOWIN, 0)) wl_best(L, WI_SIDEBOARD, 1.1, 0, WL_MID, 0);
    wl_extra(L, 2);
}
static void wl_laundry(WoLay *L) {
    const WoRoom *m = L->m; const int n0 = L->n; int ok = 0;
    for (double wb = 1.5; wb > 0.5 && !ok; wb -= 0.3) for (int s = 0; s < 4 && !ok; s++) for (int d = -1; d <= 1 && !ok; d += 2) for (double off = 0.04; off + 1.24 + wb < wl_len(m, s) && !ok; off += 0.12) { double u = d > 0 ? wl_u0(m, s) + off : wl_u0(m, s) + wl_len(m, s) - off; ok = wl_push(L, WI_WASHER, s, u + d * 0.3, 0.6, 0.03, 0, 0, 1, 0) && wl_push(L, WI_DRYER, s, u + d * 0.91, 0.6, 0.03, 0, 0, 1, 0) && (wl_push(L, WI_COUNTER, s, u + d * (1.215 + wb / 2), wb, 0.025, 0, 3, 1, 0) || wl_push(L, WI_COUNTER, s, u + d * (1.215 + wb / 2), wb, 0.025, 0, 1, 1, 0)) && wl_walk(L); if (!ok) L->n = n0; }
    if (!ok) { wl_best(L, WI_WASHER, 0, 0, WL_CORNER, 0); wl_best(L, WI_DRYER, 0, 0, WL_CORNER, 0); } wl_best(L, WI_SHELF, 0.9, 0, WL_CORNER | WL_NOWIN, 0);
}
static void wo_furnish(WoRoom *m, WoRng *r, int studio, WoLay *L) {
    memset(L, 0, sizeof *L); L->m = m; L->r = r;
    if (g_wo_fine && (m->type == WR_LIVING || m->type == WR_BED || m->type == WR_DINING || m->type == WR_OFFICE)) for (int i = 0; i < m->nwin; i++) if (m->win[i][3] < 1.2) wl_rect(m, (int)m->win[i][0], (m->win[i][1] + m->win[i][2]) / 2, m->win[i][2] - m->win[i][1] + 0.62, 0, 0.14, L->cur[L->ncur++]);
    switch (m->type) {
        case WR_LIVING: if (studio) { wl_kitchen(L, 1, 0); wl_living(L, 1); wl_best(L, WI_TABLE, 1.0, 0, 0, 0); } else { wl_living(L, 0); wl_best(L, WI_BOOKCASE, 0, 0, WL_CORNER | WL_NOWIN, 0); if ((m->x1 - m->x0) * (m->z1 - m->z0) > 20) wl_best(L, WI_BOOKCASE, 0, 0, WL_NOWIN, 0); wl_extra(L, 2); } break;
        case WR_KITCHEN: wl_kitchen(L, 0, !g_wo_dining); break;
        case WR_BED: wl_bedroom(L); break;
        case WR_BATH: wl_bathroom(L); break;
        case WR_DINING: wl_dining(L); break;
        case WR_LAUNDRY: wl_laundry(L); break;
        case WR_OFFICE: wl_best(L, WI_DESK, 0, 0, WL_WIN | WL_FARDOOR, 0); for (int i = 0; i < 2; i++) wl_best(L, WI_BOOKCASE, 0, 0, WL_NOWIN | WL_CORNER, 0); wl_best(L, WI_ARMCHAIR, 0, 0, WL_CORNER, 0); wl_best(L, WI_SIDEBOARD, 1.1, 0, WL_MID, 0); wl_extra(L, 1); break;
        case WR_CLOSET: for (int i = 0; i < 3; i++) for (double w = 3.4; w > 0.8; w -= 0.4) if (wl_best(L, WI_RACK, w, 0, WL_LONG | WL_NOWIN | WL_CORNER, 0)) break; wl_best(L, WI_DRESSER, 0.9, 0, WL_MID, 0); break;
        case WR_STORE: for (int i = 0; i < 4; i++) for (double w = 1.8; w > 0.7; w -= 0.4) if (wl_best(L, WI_SHELF, w, 0, WL_LONG | WL_NOWIN | WL_CORNER, 0)) break; break;
        case WR_SHOP: wl_best(L, WI_TILL, 0, 0, WL_FARDOOR, 0); for (int i = 0; i < 6; i++) wl_best(L, WI_SHELF, 1.2, 0, WL_LONG | WL_NOWIN, 0); wl_extra(L, 1); break;
        case WR_CORR: if (g_wo_fine) { wl_best(L, WI_CONSOLE, 0, 0, WL_MID | WL_NOWIN, 0); } break;
        default: break;
    }
    wl_draw(L);
}

/* ======== acabamento: so nas construcoes com detalhe ======== */
static WoV wf_p(const WoRoom *m, int s, double u, double y, double d) { return s == 0 ? wo_v(u, y, m->z0 + d) : s == 1 ? wo_v(u, y, m->z1 - d) : s == 2 ? wo_v(m->x0 + d, y, u) : wo_v(m->x1 - d, y, u); }
static WoV wf_in(int s) { return s == 0 ? wo_v(0, 0, 1) : s == 1 ? wo_v(0, 0, -1) : s == 2 ? wo_v(1, 0, 0) : wo_v(-1, 0, 0); }
/* vaos que cruzam a faixa y0..y1 numa parede do comodo: inicio, fim, peitoril, verga */
static int wf_holes(const WoRoom *m, int s, double y0, double y1, double pad, double (*h)[4]) {
    const double at = s == 0 ? m->z0 : s == 1 ? m->z1 : s == 2 ? m->x0 : m->x1, a = wl_u0(m, s), b = a + wl_len(m, s); int n = 0;
    for (int i = 0; i < g_wo_nopn && n < 12; i++) { const WoOpn *o = &g_wo_opn[i]; if (o->axis != (s > 1) || fabs(o->c - at) > o->t / 2 + 0.02 || o->sill >= y1 || o->head <= y0 || o->p + o->w / 2 < a || o->p - o->w / 2 > b) continue;
        double q[4] = {o->p - o->w / 2 - pad, o->p + o->w / 2 + pad, o->sill, o->head}; int k = n++; while (k && h[k - 1][0] > q[0]) { memcpy(h[k], h[k - 1], sizeof q); k--; } memcpy(h[k], q, sizeof q); }
    return n;
}
static int wf_spans(const WoRoom *m, int s, double y0, double y1, double pad, double (*sp)[2]) {
    double h[12][4]; const int k = wf_holes(m, s, y0, y1, pad, h); double u = wl_u0(m, s); const double e = u + wl_len(m, s); int n = 0;
    for (int i = 0; i <= k; i++) { const double a = i < k ? h[i][0] : e; if (a - u > 0.03) { sp[n][0] = u; sp[n++][1] = a; } if (i < k) u = wo_max(u, h[i][1]); }
    return n;
}
/* retangulos de parede livres entre y0 e y1, em volta de portas e janelas */
static int wf_rects(const WoRoom *m, int s, double y0, double y1, double pad, double (*q)[4]) {
    double h[12][4]; const int k = wf_holes(m, s, y0, y1, pad, h); double u = wl_u0(m, s); const double e = u + wl_len(m, s); int n = 0;
#define RC(a, b, c, d) do { if ((b) - (a) > 0.005 && (d) - (c) > 0.005 && n < 40) { q[n][0] = a; q[n][1] = b; q[n][2] = c; q[n++][3] = d; } } while (0)
    for (int i = 0; i < k; i++) { const double a = wo_max(h[i][0], u), b = wo_min(h[i][1], e); RC(u, a, y0, y1); if (b > a) { RC(a, b, y0, h[i][2] > 0 ? h[i][2] - pad : 0); RC(a, b, h[i][3] + pad, y1); } u = wo_max(u, b); }
    RC(u, e, y0, y1);
#undef RC
    return n;
}
static void wf_mold(const WoRoom *m, int s, double a, double b, double y, const double (*pr)[2], int n, double down, int mat) {
    const double u0 = wl_u0(m, s), u1 = u0 + wl_len(m, s); const WoV in = wf_in(s); wq_extr(mat, wf_p(m, s, a, y, 0), wf_p(m, s, b, y, 0), in, wo_v(0, 1, 0), pr, n, a < u0 + 0.004, b > u1 - 0.004, wo_add(in, wo_v(0, down, 0)));
    for (int e = 0; e < 2; e++) if (e ? b <= u1 - 0.004 : a >= u0 + 0.004) { const double u = e ? b : a; const WoV c = wf_p(m, s, u, y, 0), t = wf_p(m, s, u + (e ? 1 : -1), y, 0), nn = wo_sub(t, c); for (int i = 0; i + 1 < n; i++) { const WoV p = wf_p(m, s, u, y + pr[i][1], pr[i][0]), q = wf_p(m, s, u, y + pr[i + 1][1], pr[i + 1][0]), z0 = wf_p(m, s, u, y + pr[i][1], 0), z1 = wf_p(m, s, u, y + pr[i + 1][1], 0); if (wo_dot(wo_cross(wo_sub(p, z0), wo_sub(z1, z0)), nn) > 0) wq_quad(mat, z0, p, q, z1); else wq_quad(mat, z1, q, p, z0); } }
}
static void wf_cover(const WoRoom *m, int s, double y0, double y1, int mat, double d) { double q[40][4]; const int n = wf_rects(m, s, y0, y1, 0.0, q); for (int i = 0; i < n; i++) { const WoV a = wf_p(m, s, q[i][0], q[i][2], d), b = wf_p(m, s, q[i][1], q[i][2], d), c = wf_p(m, s, q[i][1], q[i][3], d), e = wf_p(m, s, q[i][0], q[i][3], d); if (wo_dot(wo_cross(wo_sub(b, a), wo_sub(e, a)), wf_in(s)) > 0) wq_quad(mat, a, b, c, e); else wq_quad(mat, e, c, b, a); } }
static void wf_walltiles(const WoRoom *m, int s, double y1, double tw, double th, int mat) {      /* azulejo de verdade: cada peca com a borda chanfrada sobre o rejunte */
    wf_cover(m, s, 0, y1, WM_GROUT, 0.003); double q[40][4]; const int n = wf_rects(m, s, 0, y1, 0.0, q); const double u0 = wl_u0(m, s), g = 0.0012, d0 = 0.003, d1 = 0.009, bv = 0.0022; const WoV in = wf_in(s);
    for (int k = 0; k < n; k++) for (int j = (int)(q[k][2] / th); j * th < q[k][3] - 0.004; j++) for (int i = (int)((q[k][0] - u0) / tw); u0 + i * tw < q[k][1] - 0.004; i++) {
        const double a = wo_max(u0 + i * tw, q[k][0]) + g, b = wo_min(u0 + (i + 1) * tw, q[k][1]) - g, c = wo_max(j * th, q[k][2]) + g, e = wo_min((j + 1) * th, q[k][3]) - g; if (b - a < 0.008 || e - c < 0.008) continue;
        WoV o[4] = {wf_p(m, s, a, c, d0), wf_p(m, s, b, c, d0), wf_p(m, s, b, e, d0), wf_p(m, s, a, e, d0)}, f[4] = {wf_p(m, s, a + bv, c + bv, d1), wf_p(m, s, b - bv, c + bv, d1), wf_p(m, s, b - bv, e - bv, d1), wf_p(m, s, a + bv, e - bv, d1)}; const int pos = wo_dot(wo_cross(wo_sub(o[1], o[0]), wo_sub(o[3], o[0])), in) > 0;
        if (pos) wq_quad(mat, f[0], f[1], f[2], f[3]); else wq_quad(mat, f[3], f[2], f[1], f[0]); for (int z = 0; z < 4; z++) { const int y = (z + 1) & 3; if (pos) wq_quad(mat, o[z], o[y], f[y], f[z]); else wq_quad(mat, f[z], f[y], o[y], o[z]); }
    }
}
static void wf_floortiles(const WoRoom *m, double sz, int mat) {
    const double L = m->x1 - m->x0, D = m->z1 - m->z0, y0 = 0.001, y1 = 0.006, g = 0.0015, bv = 0.002; wq_quad(WM_GROUT, wo_v(m->x0, 0.003, m->z1), wo_v(m->x1, 0.003, m->z1), wo_v(m->x1, 0.003, m->z0), wo_v(m->x0, 0.003, m->z0));
    const int nx = (int)ceil(L / sz), nz = (int)ceil(D / sz); const double ox = m->x0 - (nx * sz - L) / 2, oz = m->z0 - (nz * sz - D) / 2;
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { const double a = wo_max(ox + i * sz, m->x0) + g, b = wo_min(ox + (i + 1) * sz, m->x1) - g, c = wo_max(oz + j * sz, m->z0) + g, d = wo_min(oz + (j + 1) * sz, m->z1) - g; if (b - a < 0.01 || d - c < 0.01) continue;
        const WoV o[4] = {{a, y0, d}, {b, y0, d}, {b, y0, c}, {a, y0, c}}, f[4] = {{a + bv, y1, d - bv}, {b - bv, y1, d - bv}, {b - bv, y1, c + bv}, {a + bv, y1, c + bv}}; wq_quad(mat, f[0], f[1], f[2], f[3]); for (int z = 0; z < 4; z++) wq_quad(mat, o[z], o[(z + 1) & 3], f[(z + 1) & 3], f[z]); }
}
/* ---- luminarias: x, z do meio, C: altura do teto ---- */
static void wf_down(double x, double z, double C, double cd) { const WoTilt o = wq_push(x, C, z, 0, 180, 0); const double p[6][2] = {{0.055, -0.002}, {0.055, 0.004}, {0.046, 0.008}, {0.036, 0.003}, {0.034, 0.001}, {0.034, 0.0005}}; wq_lathe(WM_TRIM, 0, 0, p, 6, 28); wq_disc(WM_BULB, 0, -0.001, 0, 0.034, 0.002, 20); wq_pop(o); wo_light(x, C - 0.06, z, cd, 7); }
static void wf_drum(double x, double z, double C) { const double p[6][2] = {{0.0, C - 0.11}, {0.2, C - 0.11}, {0.215, C - 0.1}, {0.215, C - 0.02}, {0.2, C - 0.02}, {0.2, C}}; wq_lathe(WM_SHADE, x, z, p, 5, 40); wq_disc(g_wp.metal, x, C - 0.02, z, 0.13, 0.02, 32); wq_lathe(g_wp.metal, x, z, (const double[4][2]){{0.214, C - 0.03}, {0.219, C - 0.026}, {0.219, C - 0.012}, {0.214, C - 0.008}}, 4, 40); wo_light(x, C - 0.26, z, 62, 9); }
static void wf_pendant(double x, double z, double C, double y, int kind, double cd) {
    wq_disc(g_wp.metal, x, C - 0.022, z, 0.05, 0.022, 24); wq_bar(WM_BLACKP, x, y + 0.2, z, x, C - 0.02, z, 0.0025, 0.0025, 6);
    if (kind == 0) { const double p[9][2] = {{0.185, y}, {0.18, y + 0.05}, {0.15, y + 0.11}, {0.09, y + 0.155}, {0.03, y + 0.18}, {0.022, y + 0.23}, {0, y + 0.235}, {0, y + 0.235}, {0, 0}}; wq_lathe(g_wp.metal == WM_CHROME ? WM_LACQG : WM_BLACKM, x, z, p, 7, 40); const double q[6][2] = {{0, y + 0.172}, {0.085, y + 0.148}, {0.145, y + 0.105}, {0.176, y + 0.048}, {0.181, y}, {0.185, y}}; WoCut c[6]; for (int i = 0; i < 6; i++) c[i] = (WoCut){q[i][1], x, z, q[i][0], q[i][0], 1}; wq_loft(WM_BRASS, c, 6, 40); }
    else { wq_puff(WM_SHADE, x, y + 0.095, z, 0.118, 0.105, 0.118, 1, 1, 40, 22); wq_disc(g_wp.metal, x, y + 0.195, z, 0.036, 0.03, 20); }
    wq_ball(WM_BULB, x, y + 0.08, z, 0.032, 12); wo_light(x, y - 0.03, z, cd, 8);
}
static void wf_chandelier(double x, double z, double C) {      /* seis bracos com globos */
    const double y = C - 0.42; const int m = g_wp.metal; wq_disc(m, x, C - 0.025, z, 0.06, 0.025, 28); wq_bar(m, x, y, z, x, C - 0.02, z, 0.007, 0.007, 10); wq_ball(m, x, y, z, 0.03, 16);
    for (int i = 0; i < 6; i++) { const double a = i * 1.0472 + 0.3, X = x + 0.33 * cos(a), Z = z + 0.33 * sin(a); wq_bend(m, wo_v(x, y, z), wo_v(x + 0.24 * cos(a), y - 0.1, z + 0.24 * sin(a)), wo_v(X, y + 0.05, Z), 0.006, 10, 8); wq_disc(m, X, y + 0.05, Z, 0.022, 0.018, 16); wq_ball(WM_SHADE, X, y + 0.115, Z, 0.055, 20); }
    for (int i = 0; i < 6; i += 2) wo_light(x + 0.33 * cos(i * 1.0472 + 0.3), y + 0.115, z + 0.33 * sin(i * 1.0472 + 0.3), 32, 10);
}
static void wf_curtain(const WoRoom *m, const double *w, WoRng *r) {      /* varao e dois panos com pregas, do varao ao piso */
    const int s = (int)w[0]; const double a = w[1] - 0.28, b = w[2] + 0.28, y = 2.32, d = 0.085; const WoV A = wf_p(m, s, a - 0.03, y, d), B = wf_p(m, s, b + 0.03, y, d); wq_bar(g_wp.metal, A.x, A.y, A.z, B.x, B.y, B.z, 0.011, 0.011, 12); wq_ball(g_wp.metal, A.x, A.y, A.z, 0.02, 12); wq_ball(g_wp.metal, B.x, B.y, B.z, 0.02, 12);
    for (int k = 0; k < 2; k++) { const WoV p = wf_p(m, s, k ? b - 0.02 : a + 0.02, y, 0), q = wf_p(m, s, k ? b - 0.02 : a + 0.02, y, d); wq_bar(g_wp.metal, p.x, p.y, p.z, q.x, q.y, q.z, 0.008, 0.008, 8); }
    for (int k = 0; k < 2; k++) { const double wd = 0.36, u0 = k ? b - wd : a; const int nu = g_wo_fine > 1 ? 61 : 31, nv = 9; WoV *p = wo_alloc((size_t)(nu * nv) * sizeof *p); const double ph = wo_u(r) * 6;
        for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { const double t = (double)i / (nu - 1), v = (double)j / (nv - 1), am = 0.018 + 0.016 * v, f = sin(t * 6.2832 * 6 + ph + 0.4 * sin(v * 3 + i * 0.1)); p[j * nu + i] = wf_p(m, s, u0 + wd * t + 0.006 * cos(t * 75 + ph) * v, y - 0.012 - v * (y - 0.024), d + am * f * (1 + 0.25 * sin(t * 17 + ph))); }
        wq_grid(WM_CURT, p, nu, nv, 0, 1); wo_free(p); }
}
static void wf_art(const WoRoom *m, int s, double u, double y, double w, double h, WoRng *r) {      /* quadro: moldura, passe-partout e uma composicao em camadas */
    static const int C[7] = {WM_CLOTHR, WM_CLOTHM, WM_CLOTHN, WM_SAGE, WM_DUSK, WM_CLAY, WM_RUGB}; const WoF o = wl_enter(m, s, u, 0); const double a = w / 2, e = 0.022; const int fr = wo_chance(r, 0.5) ? g_wp.wood : wo_chance(r, 0.5) ? WM_BLACKM : WM_BRASS, k = wo_i(r, 0, 2), c0 = wo_i(r, 0, 6);
    wq_frame(fr, -a, a, y, y + h, 0.001, e, 0.024); wq_b(WM_PAPER, -a + 0.01, a - 0.01, y + 0.01, y + h - 0.01, 0.001, 0.009); const double mx = a - e - w * 0.1, y0 = y + e + h * 0.09, y1 = y + h - e - h * 0.09, H = y1 - y0; wq_b(WM_RUGA, -mx, mx, y0, y1, 0.009, 0.0095);
#define ART(m_, x0, x1, ya, yb, z) wq_quad(m_, wo_v(x0, ya, z), wo_v(x1, ya, z), wo_v(x1, yb, z), wo_v(x0, yb, z))
    if (k == 0) { double q = y0; for (int i = 0; i < 3; i++) { const double n = i == 2 ? y1 : q + H * wo_r(r, 0.2, 0.42); ART(C[(c0 + i * 2) % 7], -mx * 0.9, mx * 0.9, q + 0.012, n - 0.006, 0.0102); q = n; } }
    else if (k == 1) for (int i = 0; i < 4; i++) { const double R = wo_min(mx, H / 2) * wo_r(r, 0.25, 0.62), x = wo_r(r, -1, 1) * (mx - R), yy = wo_r(r, y0 + R, y1 - R), z = 0.0100 + i * 0.0004; const int N = 40, half = i & 1, c = C[(c0 + i) % 7], v = wq_v(c, wo_v(x, yy, z), wo_v(0, 0, 1)); for (int j = 0; j <= N; j++) { const double t = (half ? 3.14159265 : 6.2831853) * j / N; wq_v(c, wo_v(x + R * cos(t), yy + R * sin(t), z), wo_v(0, 0, 1)); } for (int j = 0; j < N; j++) wq_t(c, v, v + 1 + j, v + 2 + j); }
    else for (int i = 0; i < 4; i++) { const double b = y1 - H * (0.35 + 0.17 * i), p1 = wo_r(r, 0, 6), z = 0.01 + i * 0.0004; const int c = C[(c0 + i * 3) % 7]; for (int j = 0; j < 20; j++) { const double t0 = j / 20.0, t1 = (j + 1) / 20.0; wq_quad(c, wo_v(-mx + 2 * mx * t0, y0, z), wo_v(-mx + 2 * mx * t1, y0, z), wo_v(-mx + 2 * mx * t1, b + H * 0.07 * sin(t1 * 5 + p1), z), wo_v(-mx + 2 * mx * t0, b + H * 0.07 * sin(t0 * 5 + p1), z)); } }
#undef ART
    wo_leave(o);
}
/* degraus de madeira, espelho branco, balaustres e corrimao; as medidas repetem as de wo_stair */
static void wo_stair_trim(double xs, int dir, double z0, double z1, double xend, double H, double wf, int up, int top) {
    const int n = (int)(H / WS(WS_RISER) + 0.5), nf = n / 2; const double r = H / n, t = WS(WS_TREAD), run = (nf - 1) * t, hr = WS(WS_HANDRAIL); const int w = g_wp.wood, m = g_wp.metal == WM_CHROME ? WM_BLACKM : g_wp.metal; wq_begin();
#define SB(mt, a, b, y0, y1, za, zb, rr) wq_rbox(mt, dir > 0 ? xs + (a) : xs - (b), dir > 0 ? xs + (b) : xs - (a), y0, y1, za, zb, rr, 2)
    if (up) {
        for (int i = 1; i < nf; i++) { SB(w, (i - 1) * t - 0.022, i * t + 0.002, i * r - 0.03, i * r + 0.003, z0 + 0.004, z0 + wf + 0.02, 0.01); SB(w, run - i * t - 0.002, run - (i - 1) * t + 0.022, (nf + i) * r - 0.03, (nf + i) * r + 0.003, z1 - wf - 0.02, z1 - 0.004, 0.01); }
        SB(w, run - 0.022, fabs(xend - xs) - 0.004, nf * r - 0.03, nf * r + 0.003, z0 + 0.004, z1 - 0.004, 0.01);
        for (int k = 0; k < 2; k++) {
            const double z = k ? z1 - wf + 0.03 : z0 + wf - 0.03; for (int i = 1; i < nf; i++) for (int e = 0; e < 2; e++) { const double cx = (i - (e ? 0.25 : 0.75)) * t, y = k ? (2 * nf - i) * r : i * r, yr = (k ? 2 * nf - cx / t : 1 + cx / t) * r + hr - 0.02; wq_bar(m, xs + dir * cx, y, z, xs + dir * cx, yr, z, 0.0075, 0.0075, 8); }
            const double ya = (k ? 2 * nf : 1) * r + hr, yb = (k ? nf + 1 : nf) * r + hr; WoV q[2] = {{xs + dir * 0.0, ya, z}, {xs + dir * run, yb, z}}; wq_tube(w, q, 2, 0.024, 0.024, 16);
            wq_rbox(w, xs + dir * (run + 0.03) - 0.035, xs + dir * (run + 0.03) + 0.035, nf * r, nf * r + hr + 0.12, z - 0.035, z + 0.035, 0.006, 2); if (!k) { wq_rbox(w, xs - dir * 0.03 - 0.042, xs - dir * 0.03 + 0.042, 0, hr + r + 0.12, z - 0.042, z + 0.042, 0.007, 2); wq_ball(w, xs - dir * 0.03, hr + r + 0.155, z, 0.045, 20); }
        }
        { const double z = (z0 + z1) / 2, x = xs + dir * (run + 0.03); wq_bar(w, x, (nf + 0.5) * r + hr, z0 + wf - 0.03, x, (nf + 0.5) * r + hr, z1 - wf + 0.03, 0.024, 0.024, 14); (void)z; }
    }
    if (top) { const double x = xs - dir * 0.03, g = WS(WS_GUARD_H); wq_rbox(w, x - 0.03, x + 0.03, g - 0.045, g, z0 + 0.01, z0 + wf + 0.03, 0.014, 3); wq_rbox(w, x - 0.04, x + 0.04, 0, g + 0.06, z0 + wf - 0.02, z0 + wf + 0.06, 0.006, 2); wq_ball(w, x, g + 0.095, z0 + wf + 0.02, 0.042, 20); for (double z = z0 + 0.06; z < z0 + wf - 0.04; z += 0.105) wq_bar(m, x, 0, z, x, g - 0.03, z, 0.0075, 0.0075, 8); }
#undef SB
    wq_end();
}
static void wo_finish(const WoRoom *m, double H, const WoLay *L, WoRng *r) {
    const double C = H - WO_SLAB, lx = m->x1 - m->x0, lz = m->z1 - m->z0, cx = (m->x0 + m->x1) / 2, cz = (m->z0 + m->z1) / 2; const int t = m->type, wet = t == WR_BATH, tile = wet || t == WR_KITCHEN || t == WR_LAUNDRY, modern = g_wo_style == WY_MODERN, stair = t == WR_STAIR; double sp[14][2]; wq_begin();
    static const double base[6][2] = {{0.016, 0}, {0.016, 0.088}, {0.0125, 0.096}, {0.008, 0.1}, {0.0065, 0.113}, {0, 0.116}}, flat[4][2] = {{0.012, 0}, {0.012, 0.078}, {0.01, 0.08}, {0, 0.08}}, crown[9][2] = {{0, -0.105}, {0.012, -0.105}, {0.015, -0.09}, {0.024, -0.066}, {0.042, -0.042}, {0.066, -0.026}, {0.08, -0.02}, {0.086, -0.012}, {0.086, 0}}, cove[6][2] = {{0, -0.05}, {0.018, -0.05}, {0.018, -0.022}, {0.048, -0.022}, {0.048, 0}, {0.048, 0}}, rail[6][2] = {{0, -0.03}, {0.01, -0.028}, {0.022, -0.008}, {0.022, 0.004}, {0.012, 0.012}, {0, 0.014}};
    if (tile) wf_floortiles(m, 0.6, WM_FTILE);
    int focus = -1; for (int i = 0; i < L->n; i++) if (L->p[i].item == WI_BED || L->p[i].item == WI_TV) focus = L->p[i].side;
    if (focus >= 0 && t != WR_CORR) wf_cover(m, focus, 0, C, g_wo_accent, 0.002);
    for (int s = 0; s < 4; s++) {
        if (wet) wf_walltiles(m, s, 2.16, 0.3, 0.09, WM_WTILE);
        else if (!stair) { const int n = wf_spans(m, s, 0, 0.12, 0.062, sp); for (int i = 0; i < n; i++) if (modern) wf_mold(m, s, sp[i][0], sp[i][1], 0, flat, 4, 1, WM_TRIM); else wf_mold(m, s, sp[i][0], sp[i][1], 0, base, 6, 1, WM_TRIM); }
        { const int n = wf_spans(m, s, C - 0.2, C, 0, sp); for (int i = 0; i < n; i++) if (modern) wf_mold(m, s, sp[i][0], sp[i][1], C, cove, 5, -1, WM_TRIM); else wf_mold(m, s, sp[i][0], sp[i][1], C, crown, 9, -1, WM_TRIM); }
        if (!modern && (t == WR_CORR || t == WR_DINING)) {      /* meia parede com almofadas */
            const int n = wf_spans(m, s, 0, 0.93, 0.065, sp); for (int i = 0; i < n; i++) { const double a = sp[i][0], b = sp[i][1]; wf_mold(m, s, a, b, 0.92, rail, 6, 1, WM_TRIM); { const WoV p0 = wf_p(m, s, a, 0.1, 0.0015), p1 = wf_p(m, s, b, 0.1, 0.0015), p2 = wf_p(m, s, b, 0.9, 0.0015), p3 = wf_p(m, s, a, 0.9, 0.0015); if (wo_dot(wo_cross(wo_sub(p1, p0), wo_sub(p3, p0)), wf_in(s)) > 0) wq_quad(WM_TRIM, p0, p1, p2, p3); else wq_quad(WM_TRIM, p3, p2, p1, p0); }
                const int k = (int)wo_max(1, floor((b - a) / 0.75)); for (int j = 0; j < k && b - a > 0.3; j++) { const double x0 = a + (b - a) * j / k + 0.07, x1 = a + (b - a) * (j + 1) / k - 0.07; if (x1 - x0 < 0.12) continue; const WoF o = wl_enter(m, s, (x0 + x1) / 2, 0); const double hw = (x1 - x0) / 2; wq_frame(WM_TRIM, -hw, hw, 0.2, 0.8, 0.0015, 0.028, 0.012); wo_leave(o); } }
        }
        if (!stair) for (int i = 0; i < g_wo_nopn; i++) {      /* interruptor ao lado de cada porta */
            const WoOpn *o = &g_wo_opn[i]; const double at = s == 0 ? m->z0 : s == 1 ? m->z1 : s == 2 ? m->x0 : m->x1; if (o->axis != (s > 1) || fabs(o->c - at) > o->t / 2 + 0.02 || (o->type != WO_DOOR && o->type != WO_ENTRY)) continue; const double u = o->p + o->w / 2 + 0.17; if (o->p < wl_u0(m, s) || u + 0.06 > wl_u0(m, s) + wl_len(m, s)) continue;
            const WoF f = wl_enter(m, s, u, wet ? 0.009 : 0); wq_rbox(WM_TRIM, -0.04, 0.04, 1.06, 1.18, 0, 0.008, 0.003, 1); wq_rbox(WM_LACQ, -0.016, 0.016, 1.09, 1.15, 0.007, 0.0115, 0.002, 1); wo_leave(f);
        }
    }
    for (int i = 0; i < L->ncur && i < m->nwin; i++) wf_curtain(m, m->win[i], r);
    /* luz: ponto principal pelo uso do comodo */
    double tx = cx, tz = cz; int over = 0; for (int i = 0; i < L->n; i++) if (L->p[i].item == WI_TABLE || L->p[i].item == WI_ISLAND || (L->p[i].item == WI_COFFEE && !over)) { tx = (L->got[i][0] + L->got[i][1]) / 2; tz = (L->got[i][2] + L->got[i][3]) / 2; over = L->p[i].item == WI_COFFEE ? 1 : 2 + (L->p[i].item == WI_ISLAND) + (L->got[i][1] - L->got[i][0] > L->got[i][3] - L->got[i][2] ? 10 : 0); }
    if (t == WR_LIVING) { if (over >= 2) { wf_pendant(tx, tz, C, 1.75, 0, 40); wf_drum(cx, cz, C); } else wf_chandelier(tx, tz, C); }
    else if (t == WR_DINING) { const int k = wo_i(r, 0, 1); for (int i = -1; i <= 1; i++) wf_pendant(tx + (over > 9 ? i * 0.5 : 0), tz + (over > 9 ? 0 : i * 0.5), C, 1.62, k, 30); }
    else if (t == WR_KITCHEN || t == WR_LAUNDRY || t == WR_CORR || t == WR_BATH || t == WR_STORE || t == WR_SHOP) {
        if (over >= 2 && t == WR_KITCHEN) for (int i = -1; i <= 1; i += 2) wf_pendant(tx + (over > 9 ? i * 0.4 : 0), tz + (over > 9 ? 0 : i * 0.4), C, 1.68, 0, 26);
        const double p = t == WR_CORR ? 2.3 : 1.9; const int nx = (int)wo_max(1, lx / p + 0.35), nz = (int)wo_max(1, lz / p + 0.35); for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) wf_down(m->x0 + lx * (i + 0.5) / nx, m->z0 + lz * (j + 0.5) / nz, C, 30);
    } else if (stair) wf_pendant(cx, cz, C, C - 0.42, 1, 50); else wf_drum(cx, cz, C);
    /* quadros: acima do que esta encostado na parede, e nos panos de parede vazios */
    if (!tile && t != WR_CLOSET && t != WR_STORE && t != WR_SHOP) {
        for (int i = 0; i < L->n; i++) { const WoPut *p = &L->p[i]; if (p->gap > 0.2 || (p->item != WI_SOFA && p->item != WI_BED && p->item != WI_SIDEBOARD && p->item != WI_DESK)) continue; double h[12][4]; const double w = p->w * 0.8; if (wf_holes(m, p->side, 1.0, 2.2, 0.08, h)) { int bad = 0; const int k = wf_holes(m, p->side, 1.0, 2.2, 0.08, h); for (int q = 0; q < k; q++) bad |= h[q][0] < p->u + w / 2 && h[q][1] > p->u - w / 2; if (bad) continue; }
            const double y = p->item == WI_SIDEBOARD || p->item == WI_DESK ? 1.42 : 1.32; if (wo_chance(r, 0.5)) wf_art(m, p->side, p->u, y, wo_min(1.25, w), 0.72, r); else for (int k = -1; k <= 1; k++) wf_art(m, p->side, p->u + k * w / 3, y + 0.03, w / 3 - 0.05, wo_min(0.66, (w / 3 - 0.05) * 1.35), r); }
        int left = t == WR_CORR ? 5 : stair ? 1 : 2; for (int s = 0; s < 4 && left; s++) { const int n = wf_spans(m, s, 1.0, 2.2, 0.12, sp); for (int i = 0; i < n && left; i++) { if (sp[i][1] - sp[i][0] < 0.95) continue; const double u = (sp[i][0] + sp[i][1]) / 2; double a[4]; wl_rect(m, s, u, 0.6, 0, 0.35, a); int bad = 0; for (int q = 0; q < L->n; q++) { const int it = L->p[q].item; bad |= (g_wi[it].h > 1.15 || it == WI_SOFA || it == WI_SIDEBOARD || it == WI_BED || it == WI_DRESSER || it == WI_CONSOLE || it == WI_DESK) && wo_rect_hit(a, L->got[q], 0.1); } for (int q = 0; q < L->ncur; q++) bad |= wo_rect_hit(a, L->cur[q], 0); if (bad) continue; wf_art(m, s, u, stair ? 1.75 : 1.3, 0.52, 0.7, r); left--; } }
    }
    if (t == WR_CORR && lz > 3) { g_wi_opt = (int)(wo_min(lz - 1.6, 5.2) * 100); const WoF o = wo_enter(cx, 0, cz - g_wi_opt / 200.0, 0); wi_rug(r, 0.72); wo_leave(o); }
    wq_end();
}
