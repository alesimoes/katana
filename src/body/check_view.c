/* ---------- body/check_view.c: prancha PNG sem placa e sem Blender: vistas, esqueleto e de perto de cada problema ---------- */
#define BV_S 2                      /* desenha no dobro e reduz: bordas lisas */
typedef struct { int w, h; uint8_t *rgb; float *z; } BvImg;
typedef struct { double c[3], r[3], u[3], f[3], k; int x, y, w, h; } BvCam;       /* centro, direita, cima, para a camera, pontos por metro, celula */
static void bv_px(BvImg *m, int x, int y, const uint8_t *c) { if (x >= 0 && y >= 0 && x < m->w && y < m->h) memcpy(m->rgb + 3 * ((size_t)y * m->w + x), c, 3); }
static void bv_proj(const BvCam *v, const double *p, double *o) { double d[3]; for (int c = 0; c < 3; c++) d[c] = p[c] - v->c[c]; o[0] = v->x + v->w / 2.0 + v->k * (d[0] * v->r[0] + d[1] * v->r[1] + d[2] * v->r[2]); o[1] = v->y + v->h / 2.0 - v->k * (d[0] * v->u[0] + d[1] * v->u[1] + d[2] * v->u[2]); o[2] = d[0] * v->f[0] + d[1] * v->f[1] + d[2] * v->f[2]; }
static void bv_line(BvImg *m, const BvCam *v, double x0, double y0, double x1, double y1, int t, const uint8_t *c) {
    const int n = (int)fmax(fabs(x1 - x0), fabs(y1 - y0)) + 1; if (n > 20000) return;
    for (int i = 0; i <= n; i++) { const int x = (int)(x0 + (x1 - x0) * i / n), y = (int)(y0 + (y1 - y0) * i / n); for (int a = -t; a <= t; a++) for (int b = -t; b <= t; b++) if (x + a >= v->x && x + a < v->x + v->w && y + b >= v->y && y + b < v->y + v->h) bv_px(m, x + a, y + b, c); }
}
static void bv_num(BvImg *m, const BvCam *v, int n, int x, int y, int s, const uint8_t *c) {      /* algarismos de 3x5 pontos */
    static const uint16_t g[10] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717 };
    char t[12]; snprintf(t, sizeof t, "%d", n);
    for (const char *p = t; *p; p++, x += 4 * s) for (int b = 0; b < 15; b++) if (g[*p - '0'] >> (14 - b) & 1) for (int i = 0; i < s; i++) for (int j = 0; j < s; j++) { const int X = x + b % 3 * s + i, Y = y + b / 3 * s + j; if (X >= v->x && X < v->x + v->w && Y >= v->y && Y < v->y + v->h) bv_px(m, X, Y, c); }
}
static void bv_cam(BvCam *v, double yaw, double pitch, const double *c, double k) {      /* yaw 0 = de frente (+z), 90 = do lado esquerdo do personagem (+x) */
    const double a = yaw / 57.29578, b = pitch / 57.29578; memcpy(v->c, c, 24); v->k = k;
    v->f[0] = sin(a) * cos(b); v->f[1] = sin(b); v->f[2] = cos(a) * cos(b); v->r[0] = cos(a); v->r[1] = 0; v->r[2] = -sin(a);
    v->u[0] = -sin(a) * sin(b); v->u[1] = cos(b); v->u[2] = -cos(a) * sin(b);
}
static void bv_draw(const Bck *C, BvImg *m, const BvCam *v, int ghost) {
    static const uint8_t pal[8][3] = { { 90, 130, 185 }, { 95, 150, 105 }, { 190, 150, 80 }, { 130, 110, 170 }, { 80, 150, 160 }, { 170, 105, 95 }, { 120, 125, 135 }, { 160, 160, 95 } }; int cl = 0;
    for (int i = 0; i < C->S.nm; i++) {
        const BckMesh *o = &C->S.m[i]; const uint8_t *base = o->kind == BK_BODY ? (const uint8_t[]){ 205, 172, 150 } : o->kind == BK_HAIR ? (const uint8_t[]){ 95, 75, 62 } : o->kind == BK_EYE ? (const uint8_t[]){ 235, 235, 235 } : pal[cl++ & 7];
        for (int t = 0; t < o->nt; t++) {
            double p[3][3], s[3][3], n[3]; bck_tri(o, t, p); if (bck_cross(p, n) <= 0) continue; for (int k = 0; k < 3; k++) bv_proj(v, p[k], s[k]);
            const double ar = (s[1][0] - s[0][0]) * (s[2][1] - s[0][1]) - (s[2][0] - s[0][0]) * (s[1][1] - s[0][1]); if (fabs(ar) < 1e-9) continue;
            const double fc = n[0] * v->f[0] + n[1] * v->f[1] + n[2] * v->f[2]; const int bk = fc < 0; const double lg = 0.45 + 0.55 * fabs(0.8 * fc + 0.35 * n[1] * (bk ? -1 : 1)); uint8_t c[3];
            for (int k = 0; k < 3; k++) { double x = bk && !o->two[t] ? (k == 1 ? 40 : 225) * (0.6 + 0.4 * lg) : base[k] * fmin(lg, 1.15) * (bk ? 0.6 : 1); if (ghost) x = 236 - (255 - x) * 0.35; c[k] = (uint8_t)fmax(0, fmin(255, x)); }
            const int x0 = (int)fmax(v->x, floor(fmin(s[0][0], fmin(s[1][0], s[2][0])))), x1 = (int)fmin(v->x + v->w - 1, ceil(fmax(s[0][0], fmax(s[1][0], s[2][0])))), y0 = (int)fmax(v->y, floor(fmin(s[0][1], fmin(s[1][1], s[2][1])))), y1 = (int)fmin(v->y + v->h - 1, ceil(fmax(s[0][1], fmax(s[1][1], s[2][1]))));
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
                const double X = x + 0.5, Y = y + 0.5, a = ((s[1][0] - X) * (s[2][1] - Y) - (s[2][0] - X) * (s[1][1] - Y)) / ar, b = ((s[2][0] - X) * (s[0][1] - Y) - (s[0][0] - X) * (s[2][1] - Y)) / ar, g = 1 - a - b; if (a < -1e-6 || b < -1e-6 || g < -1e-6) continue;
                const double z = a * s[0][2] + b * s[1][2] + g * s[2][2]; float *q = &m->z[(size_t)y * m->w + x]; if (z <= *q) continue; *q = (float)z; bv_px(m, x, y, c);
            }
        }
    }
}
static void bv_ground(const Bck *C, BvImg *m, const BvCam *v) { static const uint8_t g[3] = { 60, 150, 70 }; double p[3] = { v->c[0], 0, v->c[2] }, s[3]; bv_proj(v, p, s); bv_line(m, v, v->x + 4, s[1], v->x + v->w - 5, s[1], 1, g); (void)C; }
static void bv_marks(const Bck *C, BvImg *m, const BvCam *v, int only) {
    static const uint8_t red[3] = { 220, 20, 20 }; for (int i = 0; i < C->nf; i++) if (C->f[i].has && (only < 0 || i == only)) {
        double s[3]; bv_proj(v, C->f[i].p, s); const int x = (int)s[0], y = (int)s[1]; if (x < v->x || y < v->y || x >= v->x + v->w || y >= v->y + v->h) continue;
        if (only < 0 && s[2] < m->z[(size_t)y * m->w + x] - 0.04 * C->H) continue;      /* do outro lado */
        const int R = only < 0 ? 14 : 34; for (int a = 0; a < 360; a += 1) for (int t = 0; t < 4; t++) { const int X = (int)(x + (R + t) * cos(a / 57.3)), Y = (int)(y + (R + t) * sin(a / 57.3)); if (X >= v->x && X < v->x + v->w && Y >= v->y && Y < v->y + v->h) bv_px(m, X, Y, red); }
        bv_num(m, v, i + 1, x + R + 6, y - R - 4, only < 0 ? 5 : 8, red);
    }
}
static int bck_sheet(const Bck *C, const char *out, char *legend, size_t cap) {
    const int cw = 420 * BV_S, ch = (C->R.sp == BS_HUMAN ? 640 : 420) * BV_S, zh = 420 * BV_S; int zoom[4], nz = 0; const int rig = C->S.njoint > 0;
    for (int i = 0; i < C->nf && nz < 4; i++) if (C->f[i].has && C->f[i].sev != BF_NOTE) { int same = 0; for (int k = 0; k < nz; k++) same |= bck_dist(C->f[zoom[k]].p, C->f[i].p) < 0.05 * C->H; if (!same) zoom[nz++] = i; }
    BvImg m; m.w = cw * 4; m.h = ch + zh + (nz ? zh : 0); m.rgb = xalloc((size_t)m.w * m.h, 3); m.z = xalloc((size_t)m.w * m.h, sizeof(float)); memset(m.rgb, 236, (size_t)m.w * m.h * 3); for (size_t i = 0; i < (size_t)m.w * m.h; i++) m.z[i] = -1e30f;
    double c[3], d[3]; for (int k = 0; k < 3; k++) { c[k] = (C->lo[k] + C->hi[k]) / 2; d[k] = C->hi[k] - C->lo[k]; }
    if (C->lo[1] > 0) { d[1] = C->hi[1]; c[1] = d[1] / 2; }                 /* flutuando: o chao tambem aparece */
    const double wide = fmax(d[0], d[2]), kall = fmin(cw * 0.92 / fmax(wide, 1e-6), ch * 0.92 / fmax(d[1], 1e-6)); static const uint8_t bone[3] = { 20, 60, 200 }, jt[3] = { 230, 120, 0 }, gray[3] = { 170, 170, 170 };
    static const double yaw[8] = { 0, 90, 180, 35, 0, 90, 0, 35 };
    for (int i = 0; i < 8 + nz; i++) {
        BvCam v; v.x = i % 4 * cw; v.y = i < 4 ? 0 : i < 8 ? ch : ch + zh; v.w = cw; v.h = i < 4 ? ch : zh; double cc[3]; memcpy(cc, c, 24); double k = kall, y = i < 8 ? yaw[i] : 0, pt = i == 3 ? 8 : 0;
        if (i == 4 || i == 5) k = fmin(cw * 0.92 / fmax(wide, 1e-6), zh * 0.92 / fmax(d[1], 1e-6));
        if (i == 6 || i == 7) { const double *h = bck_P(C, BCR_HEAD, 0); const double top = C->floor + C->H; if (i == 6) { if (h && C->R.sp != BS_HUMAN) { memcpy(cc, h, 24); k = zh / (0.6 * C->H); y = 60; } else { cc[1] = top - 0.09 * C->H; k = zh / (0.24 * C->H); if (h) { cc[0] = h[0]; cc[2] = h[2]; } } } else { cc[1] = C->floor + 0.09 * C->H; k = zh / (C->R.sp == BS_HUMAN ? 0.36 * C->H : fmax(0.36 * C->H, wide * 0.9)); pt = 12; } }
        if (i >= 8) { const BckFind *f = &C->f[zoom[i - 8]]; memcpy(cc, f->p, 24); k = zh / (0.28 * C->H); double x = f->p[0] - c[0], z = f->p[2] - c[2]; const int b = bck_nearbone(C, f->p, NULL); if (b >= 0) { x = f->p[0] - (C->S.nd[b].pos[0] + C->S.nd[b].tail[0]) / 2; z = f->p[2] - (C->S.nd[b].pos[2] + C->S.nd[b].tail[2]) / 2; } y = atan2(x, z) * 57.29578; pt = 8; }
        bv_cam(&v, y, pt, cc, k); const int sk = rig && (i == 4 || i == 5); bv_draw(C, &m, &v, sk); if (i < 6) bv_ground(C, &m, &v);
        if (sk) for (int b = 0; b < C->S.nn; b++) if (C->S.nd[b].joint) { double s[3], e[3]; bv_proj(&v, C->S.nd[b].pos, s); bv_proj(&v, C->S.nd[b].tail, e); bv_line(&m, &v, s[0], s[1], e[0], e[1], 1, bone); bv_line(&m, &v, s[0] - 2, s[1], s[0] + 2, s[1], 2, jt); }
        if (i < 4) bv_marks(C, &m, &v, -1); else if (i >= 8) bv_marks(C, &m, &v, zoom[i - 8]);
        bv_line(&m, &v, v.x, v.y, v.x + v.w, v.y, 1, gray); bv_line(&m, &v, v.x, v.y, v.x, v.y + v.h, 1, gray);
    }
    const int W = m.w / BV_S, Hh = m.h / BV_S; uint8_t *o = xalloc((size_t)W * Hh, 4);
    for (int y = 0; y < Hh; y++) for (int x = 0; x < W; x++) for (int q = 0; q < 3; q++) { int s = 0; for (int a = 0; a < BV_S; a++) for (int b = 0; b < BV_S; b++) s += m.rgb[3 * ((size_t)(y * BV_S + a) * m.w + x * BV_S + b) + q]; o[4 * ((size_t)y * W + x) + q] = (uint8_t)(s / (BV_S * BV_S)); }
    for (size_t i = 0; i < (size_t)W * Hh; i++) o[4 * i + 3] = 255;
    const int ok = rgba_png_write(out, o, W, Hh); free(o); free(m.rgb); free(m.z);
    int l = snprintf(legend, cap, "row 1: front, left side, back, three-quarter; row 2: %s front, %s side, head, feet", rig ? "skeleton" : "whole", rig ? "skeleton" : "whole"); if (nz) { l += snprintf(legend + l, cap - (size_t)l, "; row 3: close-ups of problems"); for (int i = 0; i < nz; i++) l += snprintf(legend + l, cap - (size_t)l, " %d", zoom[i] + 1); }
    snprintf(legend + l, cap - (size_t)l, ". Magenta = face seen from behind (inverted or open); green line = ground");
    return ok;
}
