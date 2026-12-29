/* ---------- body/city_local.c: a fachada do lugar ----------
 * As partes de cada feicao vem da linha do pais em city_region.c. Antiga (parede caiada, moldura e folhas coloridas, janela de guilhotina, cimalha, barrado), comum (cores, grade, varanda, portao de chapa),
 * atual (laje, brise, vidro) e comercio (letreiro, toldo, porta de aco). A cor, o nome e a altura do mapa valem mais. */
enum { CK_NONE, CK_COLONIAL, CK_POPULAR, CK_MODERN };
static void ci_hex(uint32_t v, double c[3]) { for (int i = 0; i < 3; i++) c[i] = wo_min(0.9, ci_srgb((v >> (16 - 8 * i) & 255) / 255.0)); }
static void ci_look(CiB *b, WoRng *r) {      /* antes da altura e do telhado */
    const char *t = ci_tag(b->q->t0, b->q->nt, "katana:look"); b->look = CK_NONE; ci_age(b->cx, b->cz, &b->old, &b->now); if (b->part || b->minh > 0.1 || b->kind == CB_INDUSTRY || b->kind == CB_SHED || b->kind == CB_CARPORT) return;
    const int e = ci_heir(b->q->t0, b->q->nt), high = b->levels > (g_region->levels < 3 ? 3 : 7); double k = wo_u(r), old = b->old; if (e > 0 && g_region->old > 0) old = 1; else if (e < 0 || high || (b->q->id < 0 && b->q->id > -CI_FOOT)) old = 0;      /* a suposta ja traz a feicao na etiqueta */
    if (b->kind == CB_CHURCH) { b->look = old > 0.2 ? CK_COLONIAL : CK_NONE; if (old > 0.2) b->old = 1; return; }
    if ((t && !strcmp(t, "colonial")) || k < old) b->look = CK_COLONIAL;
    else b->look = b->kind == CB_APT || b->kind == CB_OFFICE || b->kind == CB_CIVIC || high || e < 0 || wo_u(r) < g_region->modern + (1 - g_region->modern) * 0.6 * b->now ? CK_MODERN : CK_POPULAR;
    if (b->look == CK_COLONIAL && b->levels < 4) b->lh = 3.7; else if (b->look == CK_COLONIAL) b->lh = 3.3;
}
static int ci_photo_color(const CiPoly *q, double cx, double cz, WoRng *r, double c[3]);
static void ci_look_color(CiB *b, WoRng *r) { const int ph = ci_photo_color(b->q, b->cx, b->cz, r, b->fcol); if (!ph && b->look) ci_hex(g_rg_wall[g_region->wall[b->look == CK_POPULAR && wo_u(r) < b->now ? 2 : b->look - 1]][wo_i(r, 0, 15)], b->fcol); if (ph || b->look) { b->fmat = WM_WHITE; b->ftint = 1; } }
static void ci_box(const CiWl *W, int m, double u0, double u1, double y0, double y1, double d0, double d1, const double *c) {
    if (u1 - u0 < 1e-3 || y1 - y0 < 1e-3) return;
    ci_quad(m, WPT(u0, y0, d1), WPT(u1, y0, d1), WPT(u1, y1, d1), WPT(u0, y1, d1), c); ci_quad(m, WPT(u1, y0, d1), WPT(u1, y0, d0), WPT(u1, y1, d0), WPT(u1, y1, d1), c); ci_quad(m, WPT(u0, y0, d0), WPT(u0, y0, d1), WPT(u0, y1, d1), WPT(u0, y1, d0), c);
    ci_quad(m, WPT(u0, y1, d1), WPT(u1, y1, d1), WPT(u1, y1, d0), WPT(u0, y1, d0), c); ci_quad(m, WPT(u0, y0, d0), WPT(u1, y0, d0), WPT(u1, y0, d1), WPT(u0, y0, d1), c);
}
static void ci_strip(const CiWl *W, int m, const CiOp *op, int n, double y0, double y1, double d, const double *c) {      /* faixa que salta os vaos */
    double u = -W->L / 2 - (d > 0.05 ? 0 : 0); for (;;) { double a = W->L / 2, b = a; for (int i = 0; i < n; i++) { const double l = op[i].u - op[i].w / 2 - 0.01, h = op[i].u + op[i].w / 2 + 0.01; if (op[i].lo < y1 && op[i].hi > y0 && h > u && l < a) { a = l; b = h; } } ci_box(W, m, u, a, y0, y1, 0, d, c); if (b >= W->L / 2) break; u = b; }
}
static int ci_clear(const CiOp *op, int n, double u0, double u1, double y0, double y1, int me) { for (int i = 0; i < n; i++) if (i != me && op[i].u + op[i].w / 2 > u0 && op[i].u - op[i].w / 2 < u1 && op[i].hi > y0 && op[i].lo < y1) return 0; return 1; }
static void ci_bars(double a, double e, double lo, double hi, double d, double gap) {      /* grade de ferro */
    for (double u = a + gap / 2; u < e; u += gap) wo_b(u - 0.007, u + 0.007, lo, hi, d - 0.007, d + 0.007, WM_METAL, WF_DECAL)->faces = WQ_ALL & ~(WQ_NY | WQ_PY); for (int k = 0; k < 3; k++) { const double y = wo_lerp(lo + 0.06, hi - 0.06, k / 2.0); wo_b(a, e, y - 0.012, y + 0.012, d - 0.005, d + 0.012, WM_METAL, WF_DECAL); }
}
static void ci_stacks(const CiB *b, const CiWl *W, const double *wc) {      /* torre: colunas de sacadas, laje, guarda-corpo de vidro ou chapa, e a divisao entre elas */
    const double L = W->L, base = b->minh > 0.1 ? b->minh + 1.4 : 0; const int n = (int)wo_clamp(L / 9, 1, 4), glass = b->seed >> 9 & 1, m = ci_mesh("trim", WM_WHITE, 1, 1, W->x, W->z); const double w = wo_min(4.6, L / n - 2.2), d = 1.15, *c = b->seed >> 10 & 1 ? wc : b->fcol; if (w < 2 || (L < 11 && (b->seed >> 11 & 1))) return;
    for (int k = 0; k < n; k++) { const double u = -L / 2 + (k + 0.5) * L / n; for (int f = 1; f < b->levels; f++) {
        const double y = f * b->lh; if (y < base) continue;
        ci_box(W, m, u - w / 2, u + w / 2, y - 0.16, y + 0.02, 0, d, c); if (glass) { wo_b(u - w / 2 + 0.03, u + w / 2 - 0.03, y + 0.06, y + 1.02, d - 0.05, d - 0.035, WM_GLASS, WF_DECAL); wo_b(u - w / 2, u + w / 2, y + 1.02, y + 1.06, d - 0.07, d - 0.02, WM_METAL, WF_DECAL); } else ci_box(W, m, u - w / 2, u + w / 2, y + 0.02, y + 0.98, d - 0.1, d, c);
        for (int e = 0; e < 2; e++) ci_box(W, m, e ? u + w / 2 - 0.1 : u - w / 2, e ? u + w / 2 : u - w / 2 + 0.1, y + 0.02, y + (glass ? b->lh - 0.16 : 0.98), 0, d - (glass ? 0 : 0.1), c); } }
}
static void ci_local(const CiB *b, const CiWl *W, const CiOp *op, int n, double lo, double blind, int front, WoRng *r) {
    const double L = W->L, top = b->wall; const int col = b->look == CK_COLONIAL, mod = b->look == CK_MODERN; WoRng s = wo_rng(b->seed, 140); double tc[3], wc[3] = {0.8, 0.79, 0.75}, dk[3]; ci_hex(g_rg_trim[g_region->trim][wo_i(&s, 0, 7)], tc); for (int i = 0; i < 3; i++) dk[i] = b->fcol[i] * 0.42; const int m = ci_mesh("trim", WM_WHITE, 1, 1, W->x, W->z); const int grate = wo_chance(&s, g_region->grate), dado = wo_i(&s, 0, 3);
    const double y0 = wo_max(lo, -2.5); const WoF was = g_sc.f; g_sc.f = W->f; if (blind > top - 0.3) { g_sc.f = was; return; }
    if (col) { ci_strip(W, m, op, n, y0, 0.75, 0.03, tc); if (blind < 0.5) { ci_box(W, m, -L / 2, -L / 2 + 0.24, 0.75, top - 0.34, 0, 0.045, tc); ci_box(W, m, L / 2 - 0.24, L / 2, 0.75, top - 0.34, 0, 0.045, tc); } for (int k = 0; k < 4; k++) ci_box(W, m, -L / 2, L / 2, top - 0.34 + k * 0.085, top - 0.255 + k * 0.085, 0, 0.05 + 0.065 * k, k == 3 ? tc : wc); }
    else if (!mod && dado) ci_strip(W, m, op, n, y0, dado == 1 ? 1.05 : 0.45, 0.018, dado == 2 ? tc : dk); else ci_strip(W, ci_mesh("trim", WM_CONCRETE, 0, 1, W->x, W->z), op, n, y0, 0.16, 0.02, NULL);
    if (!col && b->shape == CR_FLAT && front && !mod) { ci_box(W, m, -L / 2, L / 2, top - 0.05, top + 0.09, 0, 0.09, wc); if (b->seed & 8) for (int k = 0; k < 3; k++) ci_box(W, m, -L / 2 + 0.4 + k * 0.2, L / 2 - 0.4 - k * 0.2, top + 0.2 + k * 0.07, top + 0.235 + k * 0.07, 0, 0.03, tc); }
    for (int f = 1; f < b->levels && f < 40; f++) ci_box(W, m, -L / 2, L / 2, f * b->lh - 0.14, f * b->lh - 0.02, 0, 0.045, col ? tc : mod ? dk : wc);
    for (int i = 0; i < n; i++) {
        const CiOp *o = &op[i]; const double a = o->u - o->w / 2, e = o->u + o->w / 2; const int win = o->type == WO_WIN, door = o->type == WO_ENTRY; const double *fc = col ? tc : wc;
        if (col && (win || door)) {      /* moldura, verga em arco abatido, folhas de madeira, caixilho quadriculado */
            ci_box(W, m, a - 0.15, a, o->lo - (win ? 0.13 : 0), o->hi, 0, 0.055, tc); ci_box(W, m, e, e + 0.15, o->lo - (win ? 0.13 : 0), o->hi, 0, 0.055, tc); if (win) ci_box(W, m, a, e, o->lo - 0.13, o->lo, 0, 0.09, tc);
            enum { K = 12 }; for (int k = 0; k < K; k++) { const double t0 = -1 + 2.0 * k / K, t1 = -1 + 2.0 * (k + 1) / K, h = o->w / 2 + 0.15, ya = o->hi + 0.13 + 0.12 * (1 - t0 * t0), yb = o->hi + 0.13 + 0.12 * (1 - t1 * t1), ua = o->u + t0 * h, ub = o->u + t1 * h; ci_quad(m, WPT(ua, o->hi, 0.055), WPT(ub, o->hi, 0.055), WPT(ub, yb, 0.055), WPT(ua, ya, 0.055), tc); ci_quad(m, WPT(ua, ya, 0.055), WPT(ub, yb, 0.055), WPT(ub, yb, 0), WPT(ua, ya, 0), tc); ci_quad(m, WPT(ua, o->hi, 0), WPT(ub, o->hi, 0), WPT(ub, o->hi, 0.055), WPT(ua, o->hi, 0.055), tc); }
            if (win) { for (int k = 1; k < 6; k++) wo_b(a + 0.05, e - 0.05, wo_lerp(o->lo, o->hi, k / 6.0) - (k == 3 ? 0.025 : 0.01), wo_lerp(o->lo, o->hi, k / 6.0) + (k == 3 ? 0.025 : 0.01), -0.13, -0.105, WM_WHITE, WF_DECAL); for (int k = 1; k < 4; k++) { const double u = wo_lerp(a, e, k / 4.0); wo_b(u - 0.01, u + 0.01, o->lo + 0.05, o->hi - 0.05, -0.13, -0.11, WM_WHITE, WF_DECAL); }
                const double w = o->w / 2; for (int k = 0; k < 2; k++) { const double u0 = k ? e + 0.16 : a - 0.16 - w, u1 = u0 + w; if (u0 < -L / 2 + 0.05 || u1 > L / 2 - 0.05 || !ci_clear(op, n, u0 - 0.17, u1 + 0.17, o->lo, o->hi, i)) continue; ci_box(W, m, u0, u1, o->lo, o->hi, 0.03, 0.065, tc); for (int q = 0; q < 2; q++) { const double c0 = wo_lerp(o->lo, o->hi, q * 0.5) + 0.09, c1 = wo_lerp(o->lo, o->hi, q * 0.5 + 0.5) - 0.09; ci_box(W, m, u0 + 0.07, u1 - 0.07, c0, c1, 0.065, 0.08, tc); } } }
            else { const int nb = 6; for (int k = 0; k < nb; k++) ci_box(W, m, wo_lerp(a, e, (double)k / nb) + 0.008, wo_lerp(a, e, (k + 1.0) / nb) - 0.008, o->lo + 0.02, o->hi, -0.11, -0.075, tc); wo_b(o->u + 0.1, o->u + 0.14, o->lo + 1, o->lo + 1.14, -0.08, -0.03, WM_METAL, WF_DECAL); }
        } else if (win) {
            ci_box(W, ci_mesh("trim", WM_CURB, 0, 1, W->x, W->z), a - 0.06, e + 0.06, o->lo - 0.045, o->lo, -0.1, 0.05, NULL); if (!mod) { ci_box(W, m, a - 0.09, a, o->lo - 0.045, o->hi + 0.09, 0, 0.022, fc); ci_box(W, m, e, e + 0.09, o->lo - 0.045, o->hi + 0.09, 0, 0.022, fc); ci_box(W, m, a, e, o->hi, o->hi + 0.09, 0, 0.022, fc); }
            if (grate && !mod && o->lo < b->lh && o->lo > -0.5) ci_bars(a + 0.02, e - 0.02, o->lo + 0.02, o->hi - 0.02, -0.03, 0.12);
            const int fl = (int)floor(o->lo / b->lh + 0.05); if (front && fl > 0 && o->lo - fl * b->lh > 0.3 && wo_chance(r, 0.1)) { wo_b(o->u - 0.4, o->u + 0.4, o->lo - 0.75, o->lo - 0.2, 0.08, 0.36, WM_CERAMIC, WF_DECAL); for (int v = 0; v < 6; v++) wo_b(o->u - 0.34, o->u + 0.14, o->lo - 0.7 + v * 0.08, o->lo - 0.675 + v * 0.08, 0.36, 0.367, WM_METAL, WF_DECAL); }
        } else if (door) {      /* portao de ferro em frente a porta */
            ci_box(W, m, a - 0.1, a, o->lo, o->hi + 0.1, 0, 0.03, fc); ci_box(W, m, e, e + 0.1, o->lo, o->hi + 0.1, 0, 0.03, fc); ci_box(W, m, a, e, o->hi, o->hi + 0.1, 0, 0.03, fc); if (grate && b->kind == CB_HOUSE) ci_bars(a + 0.02, e - 0.02, o->lo + 0.03, o->hi - 0.02, -0.04, 0.1);
            if (wo_chance(r, 0.5)) { double z0 = o->hi + 0.22; ci_box(W, ci_mesh("trim", WM_CONCRETE, 0, 1, W->x, W->z), a - 0.3, e + 0.3, z0, z0 + 0.09, 0, 0.6, NULL); }
        } else if (o->type == CO_GARAGE) {      /* portao de chapa dobrada, pintado */
            double gc[3]; static const uint32_t G[6] = {0x8f9499, 0x5c6166, 0xe6e4de, 0x6b4a35, 0x2e4a3d, 0x9aa7ad}; ci_hex(G[wo_i(&s, 0, 5)], gc); const int k1 = (int)((e - a) / 0.11); for (int k = 0; k < k1; k++) ci_box(W, m, wo_lerp(a, e, (double)k / k1), wo_lerp(a, e, (k + 0.62) / k1), o->lo + 0.05, o->hi - 0.05, -0.1, k % 2 ? -0.055 : -0.07, gc); ci_box(W, m, a, e, o->lo + 1.02, o->lo + 1.1, -0.09, -0.045, gc); ci_box(W, m, a, e, o->hi - 0.08, o->hi, -0.09, -0.03, gc);
        } else if (o->type == WO_SHOPWIN) {      /* porta de aco: uma parte aberta, com a mercadoria no fundo; outra fechada */
            const int shut = wo_chance(r, 0.35); const double yb = shut ? o->lo + 0.02 : o->hi - 0.3; const int q = (int)((o->hi - yb) / 0.085) + 1; double gc[3] = {0.42, 0.43, 0.44}; for (int k = 0; k < q; k++) ci_box(W, m, a, e, wo_lerp(yb, o->hi, (double)k / q), wo_lerp(yb, o->hi, (k + 0.75) / q), -0.08, -0.05, gc);
        }
    }
    if (mod && b->kind == CB_APT && b->levels > 4 && L > 7 && blind < 3) ci_stacks(b, W, wc);
    if (front && b->levels > 1 && b->levels < 5 && !col && b->kind != CB_CIVIC && L > 5 && (b->seed >> 5 & 255) < 255 * g_region->balcony) {      /* sacada na frente, com guarda-corpo */
        const double w = wo_min(L * 0.5, 4.2), u = (b->seed >> 7 & 1 ? 1 : -1) * (L / 2 - w / 2 - 0.35), d = 0.85; const int glass = mod || (b->seed >> 9 & 3) == 0;
        for (int f = 1; f < b->levels; f++) { const double y = f * b->lh; ci_box(W, m, u - w / 2, u + w / 2, y - 0.15, y + 0.03, 0, d, b->fcol); if (glass) { wo_b(u - w / 2 + 0.03, u + w / 2 - 0.03, y + 0.08, y + 0.98, d - 0.05, d - 0.038, WM_GLASS, WF_DECAL); for (int k = 0; k < 2; k++) { const double x = u + (k ? 1 : -1) * (w / 2 - 0.045); wo_b(x - 0.006, x + 0.006, y + 0.08, y + 0.98, 0.02, d - 0.05, WM_GLASS, WF_DECAL); } }
            else { ci_bars(u - w / 2 + 0.03, u + w / 2 - 0.03, y + 0.05, y + 1.02, d - 0.05, 0.11); for (int k = 0; k < 2; k++) for (double q = 0.1; q < d - 0.08; q += 0.11) { const double x = u + (k ? 1 : -1) * (w / 2 - 0.045); wo_b(x - 0.007, x + 0.007, y + 0.05, y + 1.02, q - 0.007, q + 0.007, WM_METAL, WF_DECAL); } }
            wo_b(u - w / 2, u + w / 2, y + 0.99, y + 1.04, d - 0.08, d - 0.02, WM_METAL, WF_DECAL); for (int k = 0; k < 2; k++) { const double x = u + (k ? 1 : -1) * (w / 2 - 0.045); wo_b(x - 0.03, x + 0.03, y + 0.99, y + 1.04, 0, d - 0.02, WM_METAL, WF_DECAL); } }
    }
    if (front && b->kind == CB_SHOP && !col && (b->seed >> 11 & 255) < 255 * g_region->awning) {      /* toldo listrado */
        const double y = wo_min(2.9, b->lh - 0.2), d = 1.15; double tw[3] = {0.78, 0.77, 0.72}; const int k1 = (int)wo_max(2, (L - 0.6) / 0.28); for (int k = 0; k < k1; k++) { const double a = wo_lerp(-L / 2 + 0.3, L / 2 - 0.3, (double)k / k1), e = wo_lerp(-L / 2 + 0.3, L / 2 - 0.3, (k + 1.0) / k1); const double *c = k & 1 ? tw : tc; ci_quad(m, WPT(a, y - 0.42, d), WPT(e, y - 0.42, d), WPT(e, y, 0.13), WPT(a, y, 0.13), c); ci_quad(m, WPT(a, y - 0.02, 0.13), WPT(e, y - 0.02, 0.13), WPT(e, y - 0.44, d), WPT(a, y - 0.44, d), c); ci_quad(m, WPT(a, y - 0.62, d + 0.003), WPT(e, y - 0.62, d + 0.003), WPT(e, y - 0.42, d + 0.003), WPT(a, y - 0.42, d + 0.003), c); ci_quad(m, WPT(e, y - 0.62, d), WPT(a, y - 0.62, d), WPT(a, y - 0.42, d), WPT(e, y - 0.42, d), c); }
        for (int k = 0; k < 2; k++) { const double x = (k ? 1 : -1) * (L / 2 - 0.35); wo_beam(WP_CYL, wo_v(x, y - 0.05, 0.1), wo_v(x, y - 0.45, d), 0.015, 0, WM_METAL, WF_DECAL); }
    }
    if (front && L > 4 && g_region->wires) {      /* padrao de luz com eletroduto, e a queda de agua do telhado */
        for (int k = 0; k < 12; k++) { const double u = -L / 2 + 0.45 + (L - 0.9) * ((k * 5 + (int)(b->seed >> 13 & 7)) % 12) / 11; if (!ci_clear(op, n, u - 0.35, u + 0.35, 0.9, top, -1)) continue; wo_b(u - 0.17, u + 0.17, 1.15, 1.62, 0, 0.12, WM_GREY, WF_DECAL); wo_b(u - 0.1, u + 0.1, 1.36, 1.54, 0.12, 0.128, WM_GLASS, WF_DECAL); WoPart *p = wo_beam(WP_CYL, wo_v(u, 1.62, 0.05), wo_v(u, wo_min(top - 0.4, 5.4), 0.05), 0.02, 0, WM_GREY, WF_DECAL); (void)p; break; }
    }
    g_sc.f = was;
}
