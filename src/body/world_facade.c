/* ---------- body/world_facade.c: acabamento da fachada de uma construcao sozinha, por estilo ----------
 * So acrescenta pecas por fora, na mesma construcao: a planta, as portas e a conferencia nao mudam. O que e fino (molduras, pingadeiras,
 * venezianas) e WF_DECAL: aparece, mas nao colide. O que se toca (degrau, pilar, laje da marquise, chamine) e solido.
 * Vaos externos vem de g_wo_fo, anotados por wo_wall. Face: 0 fundo (-Z), 1 frente (+Z), 2 esquerda (-X), 3 direita (+X). */

/* caixa encostada na face: u ao longo da parede, y altura, d0..d1 para fora do reboco */
static WoPart *wo_fb(const WoPlan *P, int face, double u0, double u1, double y0, double y1, double d0, double d1, int mat, int flags) {
    const double o = face < 2 ? P->D / 2 : P->W / 2, s = face == 0 || face == 2 ? -1 : 1, a = wo_min(s * (o + d0), s * (o + d1)), b = wo_max(s * (o + d0), s * (o + d1));
    return face < 2 ? wo_b(u0, u1, y0, y1, a, b, mat, flags) : wo_b(a, b, y0, y1, u0, u1, mat, flags);
}
#define FD(face, u0, u1, y0, y1, d, mat) wo_fb(P, face, u0, u1, y0, y1, 0, d, mat, WF_DECAL)
/* faixa em volta da construcao; salta as portas que cruzam a altura dela. Os cantos saem da frente e do fundo */
static void wo_band(const WoPlan *P, double y0, double y1, double d, int mat) {
    for (int face = 0; face < 4; face++) {
        const double h = (face < 2 ? P->W : P->D) / 2 + (face < 2 ? d : 0); double u = -h;
        for (;;) {      /* a porta mais a esquerda depois de u */
            double a = h, b = h;
            for (int i = 0; i < g_wo_nfo; i++) { const WoFop *o = &g_wo_fo[i]; const double oa = o->u - o->w / 2 - 0.01, ob = o->u + o->w / 2 + 0.01;
                if (o->face == face && o->y + o->head > y0 && o->y + o->sill < y1 && ob > u && oa < a) { a = oa; b = ob; } }
            if (a - u > 0.02) FD(face, u, wo_min(a, h), y0, y1, d, mat);
            if (b >= h) break;
            u = b;
        }
    }
}
static void wo_surround(const WoPlan *P, const WoFop *o, int trim) {
    const int f = o->face, win = o->type == WO_WIN || o->type == WO_SHOPWIN; const double a = o->u - o->w / 2, b = o->u + o->w / 2, lo = o->y + o->sill, hi = o->y + o->head;
    if (g_wo_style == WY_CLASSIC) {
        FD(f, a - 0.1, a, lo, hi, 0.035, trim); FD(f, b, b + 0.1, lo, hi, 0.035, trim); FD(f, a - 0.14, b + 0.14, hi, hi + 0.12, 0.05, trim); FD(f, a - 0.18, b + 0.18, hi + 0.12, hi + 0.16, 0.09, trim);
        FD(f, o->u - 0.07, o->u + 0.07, hi - 0.01, hi + 0.15, 0.1, trim);      /* fecho */
        if (win) { FD(f, a - 0.14, b + 0.14, lo - 0.06, lo, 0.1, trim); FD(f, a - 0.08, a, lo - 0.16, lo - 0.06, 0.06, trim); FD(f, b, b + 0.08, lo - 0.16, lo - 0.06, 0.06, trim); }
    } else if (g_wo_style == WY_MODERN) {      /* caixa saliente e fina em volta do vao */
        const int m = WM_GREY;
        FD(f, a - 0.07, a, lo, hi, 0.14, m); FD(f, b, b + 0.07, lo, hi, 0.14, m); FD(f, a - 0.07, b + 0.07, hi, hi + 0.07, 0.14, m); if (win) FD(f, a - 0.07, b + 0.07, lo - 0.07, lo, 0.14, m);
    } else {      /* tijolo: verga em soldado e peitoril de pedra */
        const int n = (int)((o->w + 0.2) / 0.075);
        for (int i = 0; i < n; i++) { const double u = a - 0.1 + (o->w + 0.2) * i / n; FD(f, u, u + (o->w + 0.2) / n - 0.012, hi, hi + 0.22, i & 1 ? 0.018 : 0.028, WM_BRICK); }
        FD(f, a - 0.14, b + 0.14, hi + 0.22, hi + 0.27, 0.05, WM_CURB); if (win) FD(f, a - 0.1, b + 0.1, lo - 0.09, lo, 0.09, WM_CURB);
    }
}
/* venezianas abertas dos dois lados da janela, com palhetas; so onde cabem sem passar do canto nem de outro vao */
static void wo_shutters(const WoPlan *P, const WoFop *o, int mat) {
    const int f = o->face; const double half = (f < 2 ? P->W : P->D) / 2, w = wo_min(0.45, o->w / 2);
    for (int k = -1; k <= 1; k += 2) {
        const double u0 = o->u + k * (o->w / 2 + 0.11), u1 = u0 + k * w, a = wo_min(u0, u1), b = wo_max(u0, u1); int bad = a < -half + 0.25 || b > half - 0.25;
        for (int i = 0; i < g_wo_nfo && !bad; i++) { const WoFop *q = &g_wo_fo[i]; bad = q != o && q->face == f && fabs(q->y - o->y) < 0.1 && q->u - q->w / 2 - 0.1 < b && q->u + q->w / 2 + 0.1 > a; }
        if (bad) continue;
        const double lo = o->y + o->sill, hi = o->y + o->head;
        FD(f, a, a + 0.05, lo, hi, 0.05, mat); FD(f, b - 0.05, b, lo, hi, 0.05, mat); FD(f, a + 0.05, b - 0.05, lo, lo + 0.06, 0.05, mat); FD(f, a + 0.05, b - 0.05, hi - 0.06, hi, 0.05, mat);
        FD(f, a + 0.05, b - 0.05, lo + 0.06, hi - 0.06, 0.012, mat);
        for (double y = lo + 0.09; y < hi - 0.1; y += 0.085) FD(f, a + 0.05, b - 0.05, y, y + 0.045, 0.034, mat);
    }
}
/* guarda-corpo de vidro em frente a uma janela do piso ao teto de um andar de cima */
static void wo_juliet(const WoPlan *P, const WoFop *o) {
    const int f = o->face; const double a = o->u - o->w / 2 - 0.05, b = o->u + o->w / 2 + 0.05, y = o->y, top = y + WS(WS_GUARD_H) + 0.04;
    wo_fb(P, f, a, b, y - 0.12, y + 0.02, 0, 0.22, WM_GREY, WF_DECAL); wo_fb(P, f, a, b, top - 0.04, top, 0.15, 0.2, WM_METAL, WF_DECAL);
    wo_fb(P, f, a + 0.04, b - 0.04, y + 0.08, top - 0.05, 0.17, 0.182, WM_GLASS, WF_DECAL);
    for (int i = 0; i <= 2; i++) { const double u = a + 0.01 + (b - a - 0.05) * i / 2; wo_fb(P, f, u, u + 0.03, y + 0.02, top - 0.04, 0.16, 0.19, WM_METAL, WF_DECAL); }
}
static void wo_lamp_at(const WoPlan *P, int face, double u, double y) {
    FD(face, u - 0.05, u + 0.05, y - 0.02, y + 0.16, 0.03, WM_METAL); wo_fb(P, face, u - 0.06, u + 0.06, y, y + 0.14, 0.04, 0.15, WM_LAMP, WF_DECAL); wo_fb(P, face, u - 0.08, u + 0.08, y + 0.14, y + 0.17, 0.02, 0.17, WM_METAL, WF_DECAL);
}
/* entrada: patamar e degrau, moldura, cobertura e lampada */
static void wo_entry(const WoPlan *P, const WoFop *o, int trim) {
    const int f = o->face; const double a = o->u - o->w / 2, b = o->u + o->w / 2, hi = o->y + o->head, base = -P->base, front = f == 1;
    const double deep = front ? 0.9 : 0.6, side = front ? 0.35 : 0.15;
    wo_fb(P, f, a - side, b + side, base, -0.001, 0, deep, WM_CURB, WO_S | WF_FOUND); wo_fb(P, f, a - side, b + side, base, base / 2, deep, deep + 0.3, WM_CURB, WO_S | WF_FOUND);
    wo_lamp_at(P, f, b + 0.28, o->y + 1.75);
    if (!front) { wo_fb(P, f, a - 0.15, b + 0.15, hi + 0.18, hi + 0.24, 0, 0.45, WM_GREY, WF_DECAL); return; }
    if (g_wo_style == WY_CLASSIC) {      /* portico: duas colunas, entablamento e frontao */
        const double z = deep - 0.14, y = hi + 0.2;
        for (int k = 0; k < 2; k++) { const double u = k ? b + side - 0.12 : a - side + 0.12; wo_fb(P, f, u - 0.1, u + 0.1, 0, 0.12, z - 0.1, z + 0.1, trim, WO_S); wo_cyl(u, P->D / 2 + z, 0.12, y - 0.1, 0.07, 0.85, 14, trim, WO_S); wo_fb(P, f, u - 0.1, u + 0.1, y - 0.1, y, z - 0.1, z + 0.1, trim, WO_S); }
        wo_fb(P, f, a - side, b + side, y, y + 0.18, 0, deep, trim, WO_S); wo_fb(P, f, a - side - 0.06, b + side + 0.06, y + 0.18, y + 0.23, 0, deep + 0.06, trim, WF_DECAL);
        WoPart *g = wo_part(WP_GABLE, o->u, y + 0.23 + 0.2, P->D / 2 + deep / 2, (b - a) / 2 + side, 0.2, deep / 2, trim, WF_DECAL); g->faces &= (unsigned char)~WQ_NY;
        const double half = (b - a) / 2 + side + 0.06, ang = atan2(0.4, half), L = sqrt(half * half + 0.16) / 2;
        for (int k = -1; k <= 1; k += 2) { WoPart *t = wo_part(WP_BOX, o->u + k * half / 2, y + 0.23 + 0.2 + 0.03, P->D / 2 + deep / 2, L, 0.025, deep / 2 + 0.05, WM_ROOFTILE, WF_DECAL); wo_axes(t, wo_v(cos(ang), -k * sin(ang), 0), wo_v(k * sin(ang), cos(ang), 0), wo_v(0, 0, 1)); }
    } else if (g_wo_style == WY_MODERN) {
        wo_fb(P, f, a - 0.5, b + 0.5, hi + 0.2, hi + 0.34, 0, 1.0, WM_CONCRETE, WO_S); wo_fb(P, f, a - 0.52, b + 0.52, hi + 0.34, hi + 0.37, 0, 1.02, WM_METAL, WF_DECAL);
        for (int k = 0; k < 4; k++) wo_fb(P, f, a - 0.34 + (b - a + 0.6) * k / 3, a - 0.26 + (b - a + 0.6) * k / 3, hi + 0.185, hi + 0.2, 0.5, 0.58, WM_LAMP, WF_DECAL);      /* luzes embutidas */
    } else {      /* toldo de chapa sobre maos-francesas */
        wo_fb(P, f, a - 0.3, b + 0.3, hi + 0.3, hi + 0.36, 0, 0.8, WM_METAL, WO_S); wo_fb(P, f, a - 0.3, b + 0.3, hi + 0.22, hi + 0.3, 0.76, 0.8, WM_METAL, WF_DECAL);
        for (int k = 0; k < 2; k++) { const double u = k ? b + 0.22 : a - 0.22; wo_beam(WP_BOX, wo_v(u, hi - 0.2, P->D / 2 + 0.02), wo_v(u, hi + 0.29, P->D / 2 + 0.6), 0.02, 0.02, WM_METAL, WF_DECAL); }
    }
}
/* canos de descida nos cantos, com bracadeiras */
static void wo_pipes(const WoPlan *P, double top) {
    for (int k = -1; k <= 1; k += 2) { const double x = k * (P->W / 2 + 0.07), z = -P->D / 2 + 0.35; wo_cyl(x, z, -P->base, top, 0.045, 1, 10, WM_METAL, WF_DECAL); for (double y = 0.6; y < top - 0.2; y += 1.4) wo_b(x - 0.06, x + 0.06, y, y + 0.04, z - 0.06, z + 0.06, WM_METAL, WF_DECAL); }
}
/* telhado de duas aguas: fiadas de telha sobrepostas, cumeeira, testeiras, calhas e chamine. A geometria repete a de wo_roof */
static void wo_tiles(const WoPlan *P, WoRng *r) {
    const double y = P->storeys * P->H, hw = P->W / 2, hd = P->D / 2; const int along = P->D >= P->W; const double half = along ? hw : hd, len = along ? hd : hw, rise = half * 0.36, eave = 0.5, a = atan2(rise, half), th = 0.05;
    const WoF o = wo_enter(0, y, 0, along ? 0 : 1.5707963267948966); const double S = half / cos(a) + eave, zl = len + eave;
    for (int k = -1; k <= 1; k += 2) {
        const double nx = k * sin(a), ny = cos(a);      /* normal da agua */
        const int rows = (int)(S / 0.3) + 1; const double step = S / rows, a2 = a - 0.07;
        for (int i = 0; i < rows; i++) {
            const double s = (i + 0.5) * step, off = 2 * th + 0.012, cx = k * cos(a) * s + nx * off, cy = rise - sin(a) * s + ny * off;
            for (double z = -zl + 0.11; z < zl - 0.05; z += 0.22) { WoPart *t = wo_part(WP_BOX, cx, cy, z, step / 2 + 0.025, 0.014, 0.096, WM_ROOFTILE, WF_DECAL); wo_axes(t, wo_v(cos(a2), -k * sin(a2), 0), wo_v(k * sin(a2), cos(a2), 0), wo_v(0, 0, 1)); }
        }
        const double ex = k * cos(a) * S, ey = rise - sin(a) * S;
        wo_b(ex - 0.03, ex + 0.03, ey - 0.09, ey + 0.09, -zl - 0.02, zl + 0.02, WM_WHITE, WF_DECAL);      /* testeira */
        wo_b(wo_min(ex + k * 0.02, ex + k * 0.13), wo_max(ex + k * 0.02, ex + k * 0.13), ey - 0.08, ey + 0.02, -zl - 0.02, zl + 0.02, WM_METAL, WF_DECAL);      /* calha */
        for (int e = -1; e <= 1; e += 2) { WoPart *t = wo_part(WP_BOX, k * cos(a) * S / 2 + nx * th, rise - sin(a) * S / 2 + ny * th, e * (zl + 0.02), S / 2, 0.09, 0.025, WM_WHITE, WF_DECAL); wo_axes(t, wo_v(cos(a), -k * sin(a), 0), wo_v(k * sin(a), cos(a), 0), wo_v(0, 0, 1)); }
    }
    wo_beam(WP_CYL, wo_v(0, rise + 2 * th / cos(a) + 0.02, -zl), wo_v(0, rise + 2 * th / cos(a) + 0.02, zl), 0.075, 0.075, WM_ROOFTILE, WF_DECAL);
    const double cx = -half * 0.45, cz = wo_r(r, -0.4, 0.4) * len, base = rise - 0.45 * rise, top = rise + 0.7;
    wo_b(cx - 0.28, cx + 0.28, base + 2 * th, top, cz - 0.22, cz + 0.22, WM_BRICK, WO_S); wo_b(cx - 0.34, cx + 0.34, top, top + 0.08, cz - 0.28, cz + 0.28, WM_CURB, WO_S);
    for (int k = -1; k <= 1; k += 2) wo_cyl(cx + k * 0.12, cz, top + 0.08, top + 0.3, 0.07, 0.85, 10, WM_BLOCK, WF_DECAL);
    wo_leave(o);
}
static void wo_facade(const WoPlan *P, WoRng *r) {
    const double top = P->storeys * P->H, hw = P->W / 2, hd = P->D / 2; const int st = g_wo_style, trim = P->facade == WM_WHITE || st == WY_BRICK ? WM_CURB : WM_WHITE, n = g_wo_nfo;
    /* embasamento */
    wo_band(P, -P->base, st == WY_MODERN ? 0.12 : 0.42, 0.045, st == WY_MODERN ? WM_GREY : st == WY_BRICK ? WM_CONCRETE : WM_CURB); if (st != WY_MODERN) wo_band(P, 0.42, 0.48, 0.07, WM_CURB);
    int wood = 0;
    for (int i = 0; i < n; i++) {
        const WoFop *o = &g_wo_fo[i];
        wo_surround(P, o, trim);
        if (st == WY_CLASSIC && o->type == WO_WIN && o->w > 0.75 && o->sill < 1.2) wo_shutters(P, o, P->facade == WM_ROSE ? WM_BARN : WM_PLASTICG);
        if (st == WY_MODERN && o->type == WO_WIN && o->sill < 0.3 && o->y > 1) wo_juliet(P, o);
        if (o->type == WO_ENTRY && o->y < 0.1) wo_entry(P, o, trim);
        if (o->type == WO_ENTRY && o->face == 1 && o->y < 0.1 && !wood) wood = i + 1;
    }
    /* faixas entre os andares e cornija no alto */
    for (int f = 1; f < P->storeys; f++) { if (st == WY_MODERN) wo_band(P, f * P->H - 0.17, f * P->H + 0.01, 0.06, WM_GREY); else { wo_band(P, f * P->H - 0.15, f * P->H - 0.03, 0.05, trim); wo_band(P, f * P->H - 0.03, f * P->H + 0.03, 0.09, trim); } }
    if (st == WY_CLASSIC) { wo_band(P, top - 0.22, top - 0.14, 0.05, trim); wo_band(P, top - 0.14, top - 0.06, 0.1, trim); wo_band(P, top - 0.06, top, 0.16, trim); }
    else if (st == WY_BRICK) { wo_band(P, top - 0.24, top - 0.18, 0.035, WM_BRICK); for (int face = 0; face < 4; face++) for (double u = -(face < 2 ? hw : hd) + 0.05; u < (face < 2 ? hw : hd) - 0.1; u += 0.2) FD(face, u, u + 0.1, top - 0.18, top - 0.09, 0.075, WM_BRICK); wo_band(P, top - 0.09, top, 0.1, WM_CURB); }
    /* cantos: cunhais no classico, pilastras no tijolo */
    for (int k = 0; k < 4; k++) {
        const int fx = k & 1 ? 1 : 0, sx = k & 2 ? 1 : -1;      /* frente/fundo e o lado do canto */
        if (st == WY_CLASSIC) { int q = 0; for (double y = 0.49; y + 0.25 < top - 0.22; y += 0.3, q++) { const double L = q & 1 ? 0.28 : 0.44, S = q & 1 ? 0.44 : 0.28;
                FD(fx, sx < 0 ? -hw : hw - L, sx < 0 ? -hw + L : hw, y, y + 0.27, 0.035, trim); FD(sx < 0 ? 2 : 3, fx ? hd - S : -hd, fx ? hd : -hd + S, y, y + 0.27, 0.035, trim); } }
        else if (st == WY_BRICK) { FD(fx, sx < 0 ? -hw - 0.05 : hw - 0.3, sx < 0 ? -hw + 0.3 : hw + 0.05, 0.48, top - 0.24, 0.05, WM_BRICK); FD(sx < 0 ? 2 : 3, fx ? hd - 0.3 : -hd, fx ? hd : -hd + 0.3, 0.48, top - 0.24, 0.05, WM_BRICK); }
    }
    /* moderno: painel de ripas de madeira do chao ao alto, ao lado da entrada, sem cobrir vaos */
    if (st == WY_MODERN && wood) {
        const WoFop *e = &g_wo_fo[wood - 1];
        for (int k = -1; k <= 1; k += 2) for (double d = e->w / 2 + 0.1; d < e->w / 2 + 1.3; d += 0.11) {
            const double u = e->u + k * d; if (u - 0.03 < -hw + 0.02 || u + 0.03 > hw - 0.02) continue;
            double y = 0.12;
            while (y < top - 0.02) {      /* o proximo vao acima de y nesta coluna */
                double a = top, b = top;
                for (int i = 0; i < n; i++) { const WoFop *o = &g_wo_fo[i]; const double lo = o->y + o->sill - 0.09, hi = o->y + o->head + (o->type == WO_ENTRY ? 0.4 : 0.09); if (o->face == 1 && fabs(o->u - u) < o->w / 2 + 0.11 && hi > y && lo < a) { a = lo; b = hi; } }
                if (a - y > 0.05) FD(1, u - 0.03, u + 0.03, y, wo_min(a, top), 0.05, WM_WOODFLOOR);
                y = b;
            }
        }
    }
    if (P->roof == 1) { wo_tiles(P, r); wo_pipes(P, top - 0.05); }
    else {      /* rufo sobre a platibanda, ar-condicionado e claraboia na cobertura */
        const double h = top + 0.9, m = 0.05, t = 0.12; const int cop = st == WY_MODERN ? WM_METAL : trim;
        wo_b(-hw - m, hw + m, h, h + 0.06, hd - t - m, hd + m, cop, WF_DECAL); wo_b(-hw - m, hw + m, h, h + 0.06, -hd - m, -hd + t + m, cop, WF_DECAL); wo_b(-hw - m, -hw + t + m, h, h + 0.06, -hd + t + m, hd - t - m, cop, WF_DECAL); wo_b(hw - t - m, hw + m, h, h + 0.06, -hd + t + m, hd - t - m, cop, WF_DECAL);
        wo_pipes(P, h - 0.1);
    }
    /* condensadora de ar na lateral */
    { const double u = -hd * 0.35, y = 0.62; wo_fb(P, 3, u - 0.4, u + 0.4, y, y + 0.55, 0.06, 0.36, WM_WHITE, WF_DECAL); for (int i = 0; i < 6; i++) wo_fb(P, 3, u - 0.3, u + 0.12, y + 0.08 + i * 0.075, y + 0.11 + i * 0.075, 0.36, 0.368, WM_METAL, WF_DECAL); FD(3, u - 0.3, u - 0.24, y - 0.05, y, 0.3, WM_METAL); FD(3, u + 0.24, u + 0.3, y - 0.05, y, 0.3, WM_METAL); }
}
#undef FD
