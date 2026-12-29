/* ---------- body/world_era_core.c: outras epocas: a tabela de epocas, paredes, torres redondas, telhados e madeiramento ----------
 * Uma epoca e uma linha de g_era: materiais, medidas de costume e o que cada lote da vila recebe. O codigo de baixo nao sabe que epoca e.
 * Toda parede nasce no referencial da propria face: origem no meio da base, x ao longo dela, +Z para fora. Prefixos er_/Er/ER_. */
enum { EB_COTTAGE, EB_TOWNHOUSE, EB_TAVERN, EB_SMITHY, EB_CHURCH, EB_WINDMILL, EB_HALL, EB_KEEP, EB_STORE, EB_N };
typedef struct {
    const char *name, *folk;                       /* folk: como o jogo chama a gente do lugar */
    int stone, block, found, timber, board, floor, street, cone;      /* paredes de pedra, cantaria, alicerce, madeira, tabua, piso nobre, calcamento, cone das torres */
    int daub[3], roof_poor[2], roof_rich[2];       /* taipa; telhado das casas simples e das ricas */
    double wall_h, wall_t, merlon, gap;            /* muralha: altura do adarve, espessura; ameia e vao */
    double storey, pitch;                          /* pe-direito das casas e inclinacao do telhado (altura / meia largura) */
} ErAge;
static const ErAge g_era[] = {
    {"medieval", "villager", WM_RUBBLE, WM_ASHLAR, WM_RUBBLE, WM_TIMBER, WM_PLANK, WM_FLAG, WM_COBBLE, WM_SLATE, {WM_DAUB, WM_LIME, WM_DAUBO}, {WM_THATCH, WM_THATCH}, {WM_CLAYT, WM_SHINGLE}, 6.8, 2.2, 1.5, 0.75, 2.72, 1.12},
};
#define ER_AGES "medieval"
enum { ER_NAGE = sizeof g_era / sizeof g_era[0] };
static const ErAge *g_er = &g_era[0];

static void er_point(const char *name, double x, double y, double z) { WoNamed *n = WO_PUSH(g_sc.nm2, g_sc.nnm); snprintf(n->name, sizeof n->name, "%s", name); n->p = wo_at(g_sc.f, x, y, z); }
static void er_room(int type, double x0, double x1, double z0, double z1, double top) { WoRoom m = {.x0 = x0, .x1 = x1, .z0 = z0, .z1 = z1, .type = type}; wo_target(&m); wo_space(&m, top); }
/* referencial da face k (0 frente, 1 direita, 2 fundo, 3 esquerda) de um retangulo W x D */
static WoF er_face(int k, double W, double D, double y) { static const double yaw[4] = {0, 1.5707963267948966, 3.141592653589793, -1.5707963267948966}; return k & 1 ? wo_enter(k == 1 ? W / 2 : -W / 2, y, 0, yaw[k]) : wo_enter(0, y, k ? -D / 2 : D / 2, yaw[k]); }

/* ---- parede: ocupa z de -t a 0; vaos em ordem de p ---- */
enum { EO_DOOR = 1, EO_WIN, EO_VOID, EO_ARCH, EO_LANCET, EO_SLIT };
typedef struct { double p, w, sill, head; int type; } ErOp;
static int er_op_cmp(const void *a, const void *b) { const double d = ((const ErOp *)a)->p - ((const ErOp *)b)->p; return d < 0 ? -1 : d > 0; }
/* altura do arco no ponto s (-1..1) da largura w: ogiva (1) ou volta redonda (0) */
static double er_arc(double s, double w, int ogive) { s = fabs(s) > 1 ? 1 : fabs(s); if (!ogive) return w / 2 * sqrt(1 - s * s); const double R = w, x = s * w / 2 + (R - w / 2); return sqrt(wo_max(0, R * R - x * x)); }
/* tira o canto de cima do vao: aduelas em volta e enchimento entre o arco e a verga, nas duas faces e no intradorso */
static void er_arch_fill(double x, double w, double head, double t, int ogive, int mat, int ring) {
    const int n = 14; const double top = er_arc(0, w, ogive), y0 = head - top; WoV f[2][15], in[30];
    for (int i = 0; i <= n; i++) { const double s = -cos(3.141592653589793 * i / n); f[0][i] = wo_v(x + s * w / 2, y0 + er_arc(s, w, ogive), 0); f[1][i] = wo_v(x + s * w / 2, head + 0.002, 0); }
    for (int i = 0; i < n; i++) { wq_quad(mat, f[0][i], f[0][i + 1], f[1][i + 1], f[1][i]); WoV a = f[0][i], b = f[0][i + 1], c = f[1][i + 1], d = f[1][i]; a.z = b.z = c.z = d.z = -t; wq_quad(mat, b, a, d, c); }
    for (int i = 0; i <= n; i++) { in[i] = f[0][i]; in[i].z = -t; in[n + 1 + i] = f[0][i]; }
    { WoV g[30]; for (int i = 0; i <= n; i++) { g[i] = in[i]; g[n + 1 + i] = in[n + 1 + i]; } wq_grid(mat, g, n + 1, 2, 0, 0); }
    if (ring) for (int i = 0; i < 11; i++) {      /* aduelas: pedras em cunha, um pouco para fora da face */
        WoV q[4]; for (int k = 0; k < 4; k++) { const double s = -cos(3.141592653589793 * (i + (k == 1 || k == 2 ? 0.985 : 0.015)) / 11), r = k > 1 ? 0.24 : 0; const WoV u = wo_v(s * w / 2, er_arc(s, w, ogive), 0), o = wo_norm(wo_v(u.x, u.y + (ogive ? w * 0.12 : 0), 0)); q[k] = wo_v(x + u.x + o.x * r, y0 + u.y + o.y * r, 0.035); }
        wq_quad(g_er->block, q[0], q[1], q[2], q[3]); for (int k = 0; k < 4; k++) { WoV a = q[k], b = q[(k + 1) & 3], c = b, d = a; c.z = d.z = -0.02; wq_quad(g_er->block, b, a, d, c); }
    }
}
/* ombreiras de cantaria: pedras longas e curtas alternadas dos dois lados do vao */
static void er_jambs(double x, double w, double y0, double y1, WoRng *r) {
    for (int k = -1; k <= 1; k += 2) { int i = 0; for (double y = y0; y < y1 - 0.12; i++) { const double h = wo_min(wo_r(r, 0.26, 0.34), y1 - y), L = i & 1 ? 0.2 : 0.36; wq_rbox(g_er->block, k > 0 ? x + w / 2 - 0.012 : x - w / 2 - L, k > 0 ? x + w / 2 + L : x - w / 2 + 0.012, y + 0.005, y + h - 0.005, -0.1, 0.032, 0.012, 2); y += h; } }
}
static void er_frame_box(double x0, double x1, double y0, double y1, double t, double wd, int m) { wq_r(m, x0, x0 + wd, y0, y1, -t * 0.62, -t * 0.38); wq_r(m, x1 - wd, x1, y0, y1, -t * 0.62, -t * 0.38); wq_r(m, x0 + wd, x1 - wd, y0, y0 + wd, -t * 0.62, -t * 0.38); wq_r(m, x0 + wd, x1 - wd, y1 - wd, y1, -t * 0.62, -t * 0.38); }
/* vidro em losangos entre tiras de chumbo; pinta: 0 claro, 1 vitral */
static void er_leaded(double x0, double x1, double y0, double y1, double z, int ogive, int pinta, WoRng *r) {
    const double w = x1 - x0, xm = (x0 + x1) / 2, top = ogive >= 0 ? er_arc(0, w, ogive) : 0; const int nx = (int)wo_max(2, floor(w / 0.16)), ny = (int)wo_max(2, floor((y1 - y0) / 0.2));
    for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        double a = x0 + w * i / nx, b = x0 + w * (i + 1) / nx, c = y0 + (y1 - y0) * j / ny, d = y0 + (y1 - y0) * (j + 1) / ny; if (ogive >= 0) { const double la = y1 - top + er_arc((a - xm) / (w / 2), w, ogive), lb = y1 - top + er_arc((b - xm) / (w / 2), w, ogive); if (c >= wo_max(la, lb)) continue; d = wo_min(d, wo_max(la, lb)); }
        const int m = !pinta ? WM_LEAD : wo_chance(r, 0.34) ? WM_GLASSR : wo_chance(r, 0.5) ? WM_GLASSB : wo_chance(r, 0.3) ? WM_WAX : WM_LEAD; wq_quad(m, wo_v(a, c, z), wo_v(b, c, z), wo_v(b, d, z), wo_v(a, d, z)); wq_quad(m, wo_v(b, c, z - 0.006), wo_v(a, c, z - 0.006), wo_v(a, d, z - 0.006), wo_v(b, d, z - 0.006));
    }
    for (int i = 0; i <= nx; i++) { const double x = x0 + w * i / nx, h = ogive >= 0 ? y1 - top + er_arc((x - xm) / (w / 2), w, ogive) : y1; if (h > y0 + 0.02) wq_b(WM_IRON, x - 0.005, x + 0.005, y0, h, z - 0.012, z + 0.006); }
    for (int j = 0; j <= ny; j++) { const double y = y0 + (y1 - y0) * j / ny; double h = w / 2; if (ogive >= 0 && y > y1 - top) { h = 0; for (int k = 0; k < 40; k++) if (y1 - top + er_arc(k / 40.0, w, ogive) >= y) h = w / 2 * k / 40; } if (h > 0.03) wq_b(WM_IRON, xm - h, xm + h, y - 0.005, y + 0.005, z - 0.012, z + 0.006); }
}
/* L: comprimento, com os cantos (in: quanto cada ponta recua, para a parede vizinha passar); skin 0 lisa, 1 madeiramento com taipa, 2 pedra com ombreira de cantaria */
static void er_wall(double L, double in, double t, double y0, double y1, int out, int inner, ErOp *op, int n, int skin, WoRng *r) {
    const double a0 = -L / 2 + in, a1 = L / 2 - in; double u = a0; if (n > 1) qsort(op, (size_t)n, sizeof *op, er_op_cmp);
#define EW(u0, u1, v0, v1, fc) do { if ((u1) - (u0) > 0.004 && (v1) - (v0) > 0.004) { WoPart *p_ = wo_b(u0, u1, v0, v1, -t, 0, inner, WF_SOLID); p_->mat2 = (unsigned char)out; p_->mask2 = WQ_PZ; p_->faces = (unsigned char)(fc); } } while (0)
    for (int i = 0; i < n; i++) { WoOpen *o = WO_PUSH(g_sc.op, g_sc.nop); o->type = op[i].type == EO_DOOR ? WO_ENTRY : op[i].type == EO_VOID || op[i].type == EO_ARCH ? WO_VOID : WO_WIN; o->a = wo_at(g_sc.f, op[i].p - op[i].w / 2, op[i].sill, -t / 2); o->b = wo_at(g_sc.f, op[i].p + op[i].w / 2, op[i].head, -t / 2); }
    for (int i = 0; i <= n; i++) { const double e = i < n ? op[i].p - op[i].w / 2 : a1; EW(u, e, y0, y1, WQ_ALL & ~WQ_NY); if (i == n) break; const double b = op[i].p + op[i].w / 2; EW(e, b, op[i].head, y1, WQ_ALL & ~(WQ_PX | WQ_NX)); EW(e, b, y0, op[i].sill, WQ_ALL & ~(WQ_PX | WQ_NX | WQ_NY)); u = b; }
#undef EW
    for (int i = 0; i < n; i++) {
        const ErOp *o = &op[i]; const double x0 = o->p - o->w / 2, x1 = o->p + o->w / 2; const int stone = skin == 2; wq_begin();
        if (stone && o->type != EO_SLIT) er_jambs(o->p, o->w, o->sill, o->type == EO_ARCH || o->type == EO_LANCET ? o->head - er_arc(0, o->w, o->type == EO_LANCET) : o->head, r);
        if (stone && (o->type == EO_DOOR || o->type == EO_WIN)) wq_rbox(g_er->timber, x0 - 0.22, x1 + 0.22, o->head - 0.005, o->head + 0.2, -0.12, 0.03, 0.015, 2);      /* verga de carvalho */
        if (o->type == EO_ARCH) er_arch_fill(o->p, o->w, o->head, t, 0, stone ? g_er->block : out, stone);
        if (o->type == EO_LANCET) { er_arch_fill(o->p, o->w, o->head, t, 1, stone ? g_er->block : out, stone); er_leaded(x0, x1, o->sill, o->head, -t * 0.55, 1, 1, r); wq_rbox(g_er->block, x0 - 0.1, x1 + 0.1, o->sill - 0.12, o->sill + 0.01, -t, 0.07, 0.015, 2); }
        if (o->type == EO_WIN) {
            er_frame_box(x0, x1, o->sill, o->head, t, 0.06, g_er->timber); wq_r(g_er->timber, o->p - 0.03, o->p + 0.03, o->sill + 0.06, o->head - 0.06, -t * 0.62, -t * 0.38); er_leaded(x0 + 0.06, o->p - 0.03, o->sill + 0.06, o->head - 0.06, -t / 2, -1, 0, r); er_leaded(o->p + 0.03, x1 - 0.06, o->sill + 0.06, o->head - 0.06, -t / 2, -1, 0, r);
            wq_rbox(stone ? g_er->block : g_er->timber, x0 - 0.08, x1 + 0.08, o->sill - 0.09, o->sill + 0.004, -t * 0.4, 0.08, 0.012, 2);
            if (o->w < 1.3) for (int k = -1; k <= 1; k += 2) {      /* folhas de tabua abertas sobre a parede */
                const double w = o->w / 2, h = o->head - o->sill, ang = wo_r(r, 2, 16); const WoTilt q = wq_push(k > 0 ? x1 + 0.01 : x0 - 0.01, o->sill, 0.04, k * -ang, 0, 0); for (int b = 0; b < 3; b++) wq_rbox(g_er->board, k > 0 ? w * b / 3 + 0.003 : -w * (b + 1) / 3 + 0.003, k > 0 ? w * (b + 1) / 3 - 0.003 : -w * b / 3 - 0.003, 0.01, h - 0.01, 0, 0.024, 0.004, 1);
                for (int b = 0; b < 2; b++) { const double y = h * (b ? 0.8 : 0.2); wq_rbox(g_er->board, k > 0 ? 0.02 : -w + 0.02, k > 0 ? w - 0.02 : -0.02, y - 0.045, y + 0.045, 0.024, 0.044, 0.004, 1); wq_b(WM_IRON, k > 0 ? -0.02 : -w * 0.7, k > 0 ? w * 0.7 : 0.02, y - 0.012, y + 0.012, 0.044, 0.049); } wq_pop(q); }
        }
        if (o->type == EO_DOOR) {      /* batente, soleira e folha de tabuas */
            const double fr = 0.07; wq_end(); wo_b(x0, x0 + fr, o->sill, o->head, -t * 0.75, -0.02, g_er->timber, WF_SOLID); wo_b(x1 - fr, x1, o->sill, o->head, -t * 0.75, -0.02, g_er->timber, WF_SOLID); wo_b(x0 + fr, x1 - fr, o->head - fr, o->head, -t * 0.75, -0.02, g_er->timber, WF_SOLID);
            const double cw = o->w - 2 * fr, ch = o->head - fr - o->sill; WoPart *l = wo_b(x0 + fr + 0.004, x1 - fr - 0.004, o->sill + 0.008, o->head - fr - 0.005, -t * 0.4 - 0.024, -t * 0.4 + 0.024, g_er->board, WF_SOLID | WF_LEAF); l->k = wo_chance(r, 0.5) ? 1 : -1;
            const WoF f = wo_enter(0, o->sill, 0, 0); wo_door_note(o->p, -t / 2, 0, cw, ch, t, WD_ENTRY); wo_leave(f); wq_begin(); wq_rbox(g_er->block, x0 - 0.05, x1 + 0.05, o->sill - 0.1, o->sill + 0.004, -t - 0.02, 0.1, 0.012, 2);
        }
        wq_end();
    }
    if (skin == 1) {      /* carvalho aparente: soleira, frechal, esteios junto dos vaos e a cada passo, travessa e maos-francesas nos cantos */
        wq_begin(); const int m = g_er->timber; const double b = 0.17, z0 = -0.06, z1 = 0.034, H = y1 - y0; double px[40]; int np = 0;
#define TB(x0, x1, v0, v1) do { const double j_ = wo_r(r, -0.008, 0.008); wq_rbox(m, (x0) + j_, (x1) + j_, v0, v1, z0, z1 + wo_r(r, -0.006, 0.006), 0.014, 2); } while (0)
        TB(-L / 2 - 0.02, L / 2 + 0.02, y0, y0 + b); TB(-L / 2 - 0.02, L / 2 + 0.02, y1 - b, y1); px[np++] = -L / 2 + b / 2; px[np++] = L / 2 - b / 2;
        for (int i = 0; i < n; i++) { px[np++] = op[i].p - op[i].w / 2 - b / 2; px[np++] = op[i].p + op[i].w / 2 + b / 2; }
        for (int i = 1; i < np; i++) for (int j = i; j && px[j] < px[j - 1]; j--) { const double q = px[j]; px[j] = px[j - 1]; px[j - 1] = q; }
        const int base = np; for (int i = 0; i + 1 < base && np < 38; i++) { int hole = 0; for (int k = 0; k < n; k++) hole |= op[k].p > px[i] && op[k].p < px[i + 1]; const double d = px[i + 1] - px[i]; if (hole || d < 1.5) continue; const int c = (int)floor(d / 1.05); for (int k = 1; k < c && np < 38; k++) px[np++] = px[i] + d * k / c; }
        for (int i = 1; i < np; i++) for (int j = i; j && px[j] < px[j - 1]; j--) { const double q = px[j]; px[j] = px[j - 1]; px[j - 1] = q; }
        for (int i = 0; i < np; i++) if (!i || px[i] - px[i - 1] > b * 0.8) TB(px[i] - b / 2, px[i] + b / 2, y0 + b, y1 - b);
        for (int i = 0; i + 1 < np; i++) {
            const double a = px[i] + b / 2, c = px[i + 1] - b / 2, ym = y0 + H * 0.5; const ErOp *h = NULL; for (int k = 0; k < n; k++) if (op[k].p > a && op[k].p < c) h = &op[k]; if (c - a < 0.12) continue;
            if (h) { if (h->sill > y0 + b + 0.1) TB(a, c, h->sill - 0.1 - b * 0.7, h->sill - 0.1); if (h->head < y1 - b - 0.12) TB(a, c, h->head, h->head + b * 0.8); continue; }
            const int left = i == 0, right = i + 2 == np;
            if (left || right) { const WoV p = wo_v(left ? a - 0.02 : c + 0.02, y1 - b - 0.05, 0), q = wo_v(left ? c + 0.02 : a - 0.02, y0 + b + 0.05, 0); const double A = atan2(q.y - p.y, q.x - p.x) * 57.29577951308232, d = hypot(q.x - p.x, q.y - p.y); const WoTilt w = wq_push(p.x, p.y, 0, 0, 0, A); wq_rbox(m, 0, d, -b * 0.42, b * 0.42, z0, z1 - 0.008, 0.014, 2); wq_pop(w); }
            else TB(a, c, ym - b * 0.4, ym + b * 0.4);
        }
#undef TB
        wq_end();
    }
}
/* cunhais: pedras aparelhadas nos quatro cantos de um corpo W x D */
static void er_quoins(double W, double D, double y0, double y1, WoRng *r) {
    wq_begin(); for (int c = 0; c < 4; c++) { const double sx = c & 1 ? 1 : -1, sz = c & 2 ? 1 : -1; int i = 0; for (double y = y0; y < y1 - 0.1; i++) { const double h = wo_min(wo_r(r, 0.28, 0.38), y1 - y), a = i & 1 ? 0.5 : 0.28, b = i & 1 ? 0.28 : 0.5, x0 = sx * W / 2, z0 = sz * D / 2; wq_rbox(g_er->block, wo_min(x0 + sx * 0.03, x0 - sx * a), wo_max(x0 + sx * 0.03, x0 - sx * a), y + 0.005, y + h - 0.005, wo_min(z0 + sz * 0.03, z0 - sz * b), wo_max(z0 + sz * 0.03, z0 - sz * b), 0.015, 2); y += h; } }
    wq_end();
}

/* ---- parede redonda: aneis de segmentos; o vao apaga os segmentos que cobre. Angulo a partir de +Z para +X ---- */
typedef struct { double a, w, sill, head; int type; } ErArc;
static void er_drum(double R, double t, double y0, double y1, int N, const ErArc *op, int nop, int out, int inner, int batter) {
    wq_begin(); const double st = 6.283185307179586 / N; const int per = (int)wo_max(1, floor(6.283185307179586 * R / 2 + 0.5));
#define EP(a, rad, y) wo_v(sin(a) * (rad), y, cos(a) * (rad))
#define EV(m, a, rad, y, sg) (g_wquv[0] = (float)((a) / 6.283185307179586 * per * 2), g_wquv[1] = (float)-(y), wq_v(m, EP(a, rad, y), wo_v((sg) * sin(a), 0, (sg) * cos(a))))
    for (int i = 0; i < N; i++) {
        const double a = i * st, b = a + st, c = (a + b) / 2; double cut[8][2]; int nc = 0; for (int k = 0; k < nop; k++) { const double d = remainder(c - op[k].a, 6.283185307179586); if (fabs(d) * (R - t / 2) < op[k].w / 2) { cut[nc][0] = op[k].sill; cut[nc++][1] = op[k].head; } }
        for (int p = 1; p < nc; p++) for (int q = p; q && cut[q][0] < cut[q - 1][0]; q--) { const double x = cut[q][0], y = cut[q][1]; cut[q][0] = cut[q - 1][0]; cut[q][1] = cut[q - 1][1]; cut[q - 1][0] = x; cut[q - 1][1] = y; }
        double lo = y0; for (int k = 0; k <= nc; k++) {
            const double hi = k < nc ? cut[k][0] : y1; if (hi - lo > 0.01) {
                const double hw = R * tan(st / 2); WoPart *p = wo_part(WP_BOX, sin(c) * (R - t / 2), (lo + hi) / 2, cos(c) * (R - t / 2), hw, (hi - lo) / 2, t / 2, out, WF_SOLID | WF_HIDE); wo_axes(p, wo_v(cos(c), 0, -sin(c)), wo_v(0, 1, 0), wo_v(sin(c), 0, cos(c)));
                const double r0 = R + (batter && lo < y0 + 0.01 ? 0.45 : 0), ym = r0 > R ? wo_min(hi, lo + 2.4) : lo;
                if (r0 > R) { const int v = EV(out, a, r0, lo, 1); EV(out, b, r0, lo, 1); EV(out, b, R, ym, 1); EV(out, a, R, ym, 1); wq_t(out, v, v + 1, v + 2); wq_t(out, v, v + 2, v + 3); }
                { const int v = EV(out, a, R, ym, 1); EV(out, b, R, ym, 1); EV(out, b, R, hi, 1); EV(out, a, R, hi, 1); wq_t(out, v, v + 1, v + 2); wq_t(out, v, v + 2, v + 3); }
                { const int v = EV(inner, b, R - t, lo, -1); EV(inner, a, R - t, lo, -1); EV(inner, a, R - t, hi, -1); EV(inner, b, R - t, hi, -1); wq_t(inner, v, v + 1, v + 2); wq_t(inner, v, v + 2, v + 3); }
                wq_quad(out, EP(a, R, hi), EP(b, R, hi), EP(b, R - t, hi), EP(a, R - t, hi)); if (lo > y0 + 0.01) wq_quad(out, EP(b, R, lo), EP(a, R, lo), EP(a, R - t, lo), EP(b, R - t, lo));
            }
            if (k < nc) { lo = cut[k][1]; for (int s = 0; s < 2; s++) { const double e = s ? b : a, m = s ? c + st : c - st; int open = 0; for (int q = 0; q < nop; q++) open |= op[q].sill == cut[k][0] && op[q].head == cut[k][1] && fabs(remainder(m - op[q].a, 6.283185307179586)) * (R - t / 2) < op[q].w / 2; if (open) continue;      /* ombreira */
                if (s) wq_quad(out, EP(e, R - t, cut[k][0]), EP(e, R, cut[k][0]), EP(e, R, cut[k][1]), EP(e, R - t, cut[k][1])); else wq_quad(out, EP(e, R, cut[k][0]), EP(e, R - t, cut[k][0]), EP(e, R - t, cut[k][1]), EP(e, R, cut[k][1])); } }
        }
    }
#undef EV
#undef EP
    wq_end();
}
/* coroa de torre: cachorros, cinta, parapeito e ameias em volta */
static void er_drum_crown(double R, double y, int N, double t) {
    const int b = g_er->block; const double st = 6.283185307179586 / N; wq_begin(); { const double pr[6][2] = {{R, y - 0.5}, {R + 0.1, y - 0.42}, {R + 0.1, y - 0.3}, {R, y - 0.24}, {R, y - 0.2}, {R - 0.01, y - 0.2}}; wq_lathe(b, 0, 0, pr, 6, N); }
    for (int i = 0; i < N; i++) { const WoTilt q = wq_push(0, 0, 0, (i + 0.5) * st * 57.29577951308232, 0, 0); wq_rbox(b, -0.11, 0.11, y - 0.22, y - 0.02, R - 0.05, R + 0.22, 0.03, 2); wq_pop(q); } wq_end();
    const ErArc none = {0, 0, 0, 0, 0}; er_drum(R + 0.26, t, y, y + 0.95, N, &none, 0, b, b, 0);
    for (int i = 0; i < N; i += 1) { if (i % 3 == 2) continue; const double c = (i + 0.5) * st, hw = (R + 0.26) * tan(st / 2); WoPart *p = wo_part(WP_BOX, sin(c) * (R + 0.26 - t / 2), y + 1.35, cos(c) * (R + 0.26 - t / 2), hw, 0.4, t / 2, b, WF_SOLID); wo_axes(p, wo_v(cos(c), 0, -sin(c)), wo_v(0, 1, 0), wo_v(sin(c), 0, cos(c))); p->faces &= ~WQ_NY; p = wo_part(WP_BOX, sin(c) * (R + 0.26 - t / 2), y + 1.78, cos(c) * (R + 0.26 - t / 2), hw + 0.02, 0.045, t / 2 + 0.05, b, WF_DECAL); wo_axes(p, wo_v(cos(c), 0, -sin(c)), wo_v(0, 1, 0), wo_v(sin(c), 0, cos(c))); }
}
/* parapeito reto com ameias, de x0 a x1, face de fora em z = 0 */
static void er_battlement(double x0, double x1, double y, double t, WoRng *r) {
    const int b = g_er->block; const double L = x1 - x0, m = g_er->merlon, g = g_er->gap; wo_b(x0, x1, y, y + 0.95, -t, 0, b, WF_SOLID)->faces &= ~WQ_NY; const int n = (int)wo_max(1, floor((L + g) / (m + g))); const double k = L / (n * (m + g) - g);
    for (int i = 0; i < n; i++) { const double a = x0 + i * (m + g) * k, e = a + m * k; wo_b(a, e, y + 0.95, y + 1.85, -t, 0, b, WF_SOLID)->faces &= ~WQ_NY; wq_begin(); wq_rbox(b, a - 0.03, e + 0.03, y + 1.84, y + 1.96, -t - 0.05, 0.05, 0.03, 2); if (i % 2) { wq_b(WM_CHAR, (a + e) / 2 - 0.035, (a + e) / 2 + 0.035, y + 0.5, y + 1.5, -0.1, 0.003); } wq_end(); }
    wq_begin(); wq_rbox(b, x0, x1, y - 0.3, y - 0.14, -0.05, 0.09, 0.03, 2); for (double x = x0 + 0.3; x < x1 - 0.2; x += 0.72) wq_rbox(b, x - 0.11, x + 0.11, y - 0.15, y + 0.06, -0.05, 0.14 + wo_r(r, 0, 0.02), 0.03, 2); wq_end();
}

/* ---- telhado de duas aguas, cumeeira em X. y: altura do frechal; rise: ate a cumeeira; ov: beiral; ov2: avanco na empena ---- */
static void er_roof(double L, double S, double y, double rise, double ov, double ov2, int mat, uint64_t seed, WoRng *r) {
    const double h = S / 2, a = atan2(rise, h), ca = cos(a), sa = sin(a), run = h + ov, y0 = y - ov * tan(a), len = run / ca; const int thatch = mat == WM_THATCH; const double hl = L / 2 + ov2;
    for (int k = -1; k <= 1; k += 2) { WoPart *p = wo_part(WP_BOX, 0, (y0 + y + rise) / 2 + 0.06, k * run / 2, hl, 0.05, len / 2, mat, WF_SOLID | WF_HIDE); wo_axes(p, wo_v(1, 0, 0), wo_v(0, ca, k * sa), wo_v(0, -k * sa, ca)); (void)p; }
    wq_begin();
    if (thatch) {      /* manto grosso: perfil fechado e arredondado, com ondulacao; cumeeira em sobrecapa recortada */
        const double th = 0.34; enum { NV = 27 }; const int nu = (int)wo_clamp(2 * hl / 0.22, 8, 80) + 1; WoV *g = wo_alloc((size_t)nu * NV * sizeof *g); g_wq_down = 0;
        for (int side = -1; side <= 1; side += 2) {
            const int half = NV; for (int i = 0; i < nu; i++) {
                const double x = -hl + 2 * hl * i / (nu - 1), edge = wo_min(1, wo_min(i, nu - 1 - i) / 2.0), tk = th * (0.72 + 0.28 * sqrt(edge)), sag = 0.10 * (1 - pow(x / hl, 2)) * wo_min(1, L / 8);
                for (int j = 0; j < half; j++) {
                    double s, u; if (j < 5) { s = 0; u = j / 5.0; } else { s = pow((j - 5) / (double)(half - 6), 0.92); u = 1; }      /* j 0..4: corte do beiral, de baixo para cima */
                    const double nse = 0.05 * wo_noise(seed + 5 + (uint64_t)side, x * 0.8, s * len * 0.8) + 0.018 * wo_noise(seed + 9 + (uint64_t)side, x * 3.7, s * len * 2.2); double d = u * tk + (u >= 1 ? nse : nse * u); const double round_ = j < 5 ? 0.16 * sin(3.14159 * u * 0.5) : 0.16 * (1 - wo_smooth(0, 0.07, s));
                    double zz = run * (1 - s) + sa * d + (j < 5 ? 0.07 * (1 - u) * -1 : 0), yy = y0 + s * (rise + ov * tan(a)) + ca * d - (j < 5 ? 0 : round_ * 0.35) - sag * s * s; const double capz = 0.38; if (zz < capz && s > 0.6) { const double q = 1 - zz / capz; yy -= 0.13 * q * q; } if (j == half - 1) zz = 0;
                    g[(size_t)j * nu + i] = wo_v(side > 0 ? x : -x, yy, side * zz);
                }
            }
            wq_grid(mat, g, nu, NV, 0, 0);
            for (int e = -1; e <= 1; e += 2) {      /* corte da empena */
                const int col = (e * side > 0) ? nu - 1 : 0; WoV q[NV * 2]; for (int j = 0; j < NV; j++) { const WoV o = g[(size_t)j * nu + col]; const double z = fabs(o.z), s = wo_clamp(1 - z / run, 0, 1); q[j] = wo_v(e * hl - e * 0.03, y0 + s * (rise + ov * tan(a)), side * run * (1 - s)); q[NV + j] = o; }
                if (e * side > 0) wq_grid(mat, q, NV, 2, 0, 0); else { for (int j = 0; j < NV / 2; j++) for (int b = 0; b < 2; b++) { const WoV o = q[b * NV + j]; q[b * NV + j] = q[b * NV + NV - 1 - j]; q[b * NV + NV - 1 - j] = o; } wq_grid(mat, q, NV, 2, 0, 0); }
            }
            const WoV A = {-hl, y0, side * run}, B = {hl, y0, side * run}, C = {hl, y + rise, 0}, D = {-hl, y + rise, 0}; if (side > 0) wq_quad(mat, B, A, D, C); else wq_quad(mat, A, B, C, D);
        }
        { const int cn = nu * 2 - 1; enum { CV = 9 }; WoV *c = wo_alloc((size_t)cn * CV * sizeof *c); for (int i = 0; i < cn; i++) { const double x = (-hl - 0.03) + 2 * (hl + 0.03) * i / (cn - 1), sag = 0.10 * (1 - pow(x / hl, 2)) * wo_min(1, L / 8), sc = 0.62 + 0.13 * fabs(sin(x * 3.1)); for (int j = 0; j < CV; j++) { const double q = (j - (CV - 1) / 2) / ((CV - 1) / 2.0), z = q * sc, d = th * 0.98 + (fabs(q) > 0.95 ? -0.02 : 0.075); c[(size_t)j * cn + i] = wo_v(x, y + rise + d / ca * 0.98 - fabs(z) * tan(a) - sag - (fabs(z) < 0.3 ? 0.11 * pow(1 - fabs(z) / 0.3, 2) : 0) + 0.02, z); } }
          for (int j = 0; j < CV / 2; j++) for (int i = 0; i < cn; i++) { const WoV o = c[(size_t)j * cn + i]; c[(size_t)j * cn + i] = c[(size_t)(CV - 1 - j) * cn + i]; c[(size_t)(CV - 1 - j) * cn + i] = o; } wq_grid(mat, c, cn, CV, 0, 1);
          for (int k = -1; k <= 1; k += 2) { WoV p[33]; const int m = (int)wo_min(32, cn - 1); for (int i = 0; i <= m; i++) { const double x = -hl + 2 * hl * i / m, sag = 0.10 * (1 - pow(x / hl, 2)) * wo_min(1, L / 8), z = 0.43; p[i] = wo_v(x, y + rise + (th * 0.98 + 0.085) / ca * 0.98 - z * tan(a) - sag + 0.03, k * z); } wq_tube(WM_WICKER, p, m + 1, 0.013, 0.013, 5); } wo_free(c); }
        wo_free(g);
    } else {      /* fiadas: cada uma levanta sobre a de baixo; a textura tem 8 fiadas por 1,28 m */
        const double ex = 0.16, lift = mat == WM_CLAYT ? 0.026 : mat == WM_SLATE ? 0.014 : 0.02, th = 0.07; const int nc = (int)ceil(len / ex), nu = (int)wo_clamp(2 * hl / 0.64, 2, 40) + 1;
        for (int side = -1; side <= 1; side += 2) for (int c = 0; c < nc; c++) {
            const double s0 = c * ex, s1 = wo_min(len, s0 + ex); int prev = -1;
            for (int i = 0; i < nu; i++) {
                const double x = -hl + 2 * hl * i / (nu - 1), w = 0.012 * wo_noise(seed + 3, x * 1.3 + c * 7.7, c * 0.37) + 0.05 * wo_noise(seed + 4, x * 0.22, s0 * 0.25); double d0 = th + lift + w, d1 = th + w; const double z0 = run - s0 * ca, z1 = run - s1 * ca, yy0 = y0 + s0 * sa, yy1 = y0 + s1 * sa, X = side > 0 ? x : -x; const WoV n = wo_v(0, ca, side * sa), f = wo_v(0, -sa, side * ca);
                g_wquv[0] = (float)X; g_wquv[1] = (float)(-s0 + 1e-3); const int v = wq_v(mat, wo_v(X, yy0 + ca * d0, side * (z0 + sa * d0)), n); g_wquv[1] = (float)(-s1); wq_v(mat, wo_v(X, yy1 + ca * d1, side * (z1 + sa * d1)), n); g_wquv[1] = (float)(-s0 + 0.01); wq_v(mat, wo_v(X, yy0 + ca * (d0 - lift - 0.012), side * (z0 + sa * (d0 - lift - 0.012))), f); g_wquv[1] = (float)(-s0 - 0.015); wq_v(mat, wo_v(X, yy0 + ca * d0, side * (z0 + sa * d0)), f);
                if (prev >= 0) { wq_t(mat, prev, v, v + 1); wq_t(mat, prev, v + 1, prev + 1); wq_t(mat, prev + 2, v + 2, v + 3); wq_t(mat, prev + 2, v + 3, prev + 3); } prev = v;
            }
        }
        for (int side = -1; side <= 1; side += 2) { const WoV A = {-hl, y0 + ca * 0.03, side * (run + sa * 0.03)}, B = {hl, y0 + ca * 0.03, side * (run + sa * 0.03)}, C = {hl, y + rise + 0.03, 0}, D = {-hl, y + rise + 0.03, 0}; if (side > 0) wq_quad(g_er->board, B, A, D, C); else wq_quad(g_er->board, A, B, C, D);
            for (int e = -1; e <= 1; e += 2) { const WoTilt q = wq_push(e * hl, y0, side * run, 0, side * a * 57.29577951308232, 0); wq_rbox(g_er->timber, e > 0 ? -0.035 : -0.025, e > 0 ? 0.025 : 0.035, -0.12, 0.085, side > 0 ? -len - 0.02 : 0, side > 0 ? 0 : len + 0.02, 0.008, 1); wq_pop(q); } }
        for (double x = -hl; x < hl - 0.05; x += 0.42) { const double e = wo_min(hl, x + 0.44), yy = y + rise + 0.07 / ca + lift; const double w = wo_r(r, -0.008, 0.008); WoV g[14]; for (int k = 0; k < 7; k++) { const double q = 3.141592653589793 * k / 6, z = -0.13 * cos(q), v = 0.10 * sin(q) - 0.09; g[k] = wo_v(x, yy + v + w, -z); g[7 + k] = wo_v(e, yy + v + w + 0.012, -z); } wq_grid(mat == WM_SHINGLE ? g_er->board : mat, g, 7, 2, 0, 1); }
    }
    wq_end();
}
/* empena: triangulo de parede nas pontas; o madeiramento acompanha se skin = 1 */
static void er_gable(double L, double S, double y, double rise, double t, int out, int inner, int skin, WoRng *r) {
    for (int e = -1; e <= 1; e += 2) {
        const WoF f = wo_enter(e * L / 2, y, 0, e * 1.5707963267948966); WoPart *p = wo_part(WP_GABLE, 0, rise / 2, -t / 2, S / 2, rise / 2, t / 2, out, WF_SOLID); p->faces &= ~WQ_NY; (void)inner; wq_begin();
        if (skin == 1) { const int m = g_er->timber; const double b = 0.16, z0 = -0.05, z1 = 0.03, h = S / 2, a = atan2(rise, h);
            wq_rbox(m, -b / 2, b / 2, b, rise - 0.25, z0, z1, 0.014, 2); { const double yc = rise * 0.45, w = h * (1 - 0.45) - 0.08; wq_rbox(m, -w, w, yc - b / 2, yc + b / 2, z0, z1 + 0.004, 0.014, 2); }
            for (int k = -1; k <= 1; k += 2) { const WoTilt q = wq_push(k * h, 0, 0, 0, 0, k > 0 ? 180 - a * 57.29577951308232 : a * 57.29577951308232); if (k < 0) wq_rbox(m, 0.1, h / cos(a) - 0.05, -b, -0.01, z0, z1, 0.014, 2); else wq_rbox(m, 0.1, h / cos(a) - 0.05, 0.01, b, z0, z1, 0.014, 2); wq_pop(q); const double xp = k * h * 0.5; wq_rbox(m, xp - b / 2, xp + b / 2, b * 0.4, rise * 0.45 - b / 2, z0, z1, 0.014, 2); }
        } else if (rise > 2.4) { wq_b(WM_CHAR, -0.09, 0.09, rise * 0.42, rise * 0.42 + 0.6, -0.02, 0.004); wq_rbox(g_er->block, -0.2, 0.2, rise * 0.42 - 0.12, rise * 0.42, -0.04, 0.05, 0.01, 1); wq_rbox(g_er->block, -0.22, 0.22, rise * 0.42 + 0.6, rise * 0.42 + 0.76, -0.04, 0.04, 0.01, 1); }
        (void)r; wq_end(); wo_leave(f);
    }
}
/* tesouras aparentes por dentro: linha, pendural, escoras e tercas. fancy: arcos de carvalho (salao, igreja) */
static void er_trusses(double L, double S, double y, double rise, double step, int fancy) {
    const int m = g_er->timber, n = (int)wo_max(1, floor(L / step + 0.5)); const double h = S / 2, a = atan2(rise, h), len = h / cos(a); wq_begin();
    for (int i = 0; i <= n; i++) {
        const double x = -L / 2 + 0.12 + (L - 0.24) * i / n, b = fancy ? 0.13 : 0.08; if ((i == 0 || i == n) && !fancy) continue;
        wq_rbox(m, x - b, x + b, y - 0.02, y + 0.24, -h, h, 0.02, 2); wq_rbox(m, x - b * 0.8, x + b * 0.8, y + 0.24, y + rise - 0.2, -b * 0.8, b * 0.8, 0.02, 2);
        for (int k = -1; k <= 1; k += 2) { WoTilt q = wq_push(x, y, k * h, 0, k * a * 57.29577951308232, 0); wq_rbox(m, -b, b, -0.24, -0.03, k > 0 ? -len : 0, k > 0 ? 0 : len, 0.02, 2); wq_pop(q); wq_bar(m, x, y + 0.2, k * 0.05, x, y + rise * 0.52, k * h * 0.47, b * 0.75, b * 0.75, 6);
            if (fancy) wq_bend(m, wo_v(x, y - 1.7, k * (h - 0.12)), wo_v(x, y - 0.15, k * (h - 0.2)), wo_v(x, y - 0.03, k * (h - 1.75)), 0.11, 10, 8); }
    }
    for (int k = -1; k <= 1; k += 2) for (int q = 0; q < 2; q++) { const double s = q ? 0.68 : 0.34, z = k * h * (1 - s), yy = y + rise * s; wq_rbox(m, -L / 2 + 0.02, L / 2 - 0.02, yy - 0.2, yy - 0.05, z - 0.07, z + 0.07, 0.015, 1); }
    wq_end();
}
/* chamine de pedra: do piso ate acima da cumeeira */
static void er_chimney(double x, double z, double w, double d, double y0, double y1, int mat, WoRng *r) {
    wo_b(x - w / 2, x + w / 2, y0, y1, z - d / 2, z + d / 2, mat, WF_SOLID)->faces &= ~(WQ_NY | WQ_PY); wq_begin(); wq_rbox(g_er->block, x - w / 2 - 0.07, x + w / 2 + 0.07, y1 - 0.3, y1 - 0.12, z - d / 2 - 0.07, z + d / 2 + 0.07, 0.02, 2); wq_rbox(g_er->block, x - w / 2 - 0.03, x + w / 2 + 0.03, y1 - 0.13, y1 + 0.03, z - d / 2 - 0.03, z + d / 2 + 0.03, 0.02, 2); wq_b(WM_CHAR, x - w / 2 + 0.12, x + w / 2 - 0.12, y1, y1 + 0.035, z - d / 2 + 0.12, z + d / 2 - 0.12);
    { const double pr[5][2] = {{0.09, y1 + 0.03}, {0.13, y1 + 0.04}, {0.105, y1 + 0.32}, {0.12, y1 + 0.38}, {0.09, y1 + 0.38}}; wq_lathe(WM_EARTHEN, x, z, pr, 5, 14); } (void)r; wq_end();
}
/* escada reta encostada na parede do fundo (z0..z0+w), subindo de x0 na direcao dir ate a altura H; degraus de tabua sobre duas vigas, ou de pedra cheia */
static double er_steps(double H) { return floor(H / 0.17 + 0.5); }
static void er_flight(double x0, int dir, double z0, double w, double H, int stone, int rail) {
    const int n = (int)er_steps(H); const double r = H / n, t = 0.28; const int m = stone ? g_er->block : g_er->board;
    for (int i = 1; i < n; i++) { const double a = x0 + dir * (i - 1) * t, b = x0 + dir * i * t, top = i * r; WoPart *p = wo_b(wo_min(a, b), wo_max(a, b), stone ? -0.3 : wo_max(0, top - 0.05), top, z0, z0 + w, m, WF_SOLID | WF_STEP); if (stone) p->faces &= ~WQ_NY; }
    wq_begin(); const double L = (n - 1) * t, X = x0 + dir * L; if (!stone) for (int k = 0; k < 2; k++) { const double z = k ? z0 + w - 0.03 : z0 + 0.03; const double A = atan2(H - r, L) * 57.29577951308232; const WoTilt q = wq_push(x0, 0, z, 0, 0, dir > 0 ? A : -A); const double d = hypot(H - r, L); wq_rbox(g_er->timber, dir > 0 ? 0 : -d, dir > 0 ? d : 0, -0.12, 0.09, -0.03, 0.03, 0.006, 1); wq_pop(q); }
    if (rail) for (int k = 0; k < 2; k++) { if (!(rail >> k & 1)) continue; const double z = k ? z0 + w - 0.04 : z0 + 0.04; wq_bar(g_er->timber, x0, r + 0.95, z, X, H + 0.95, z, 0.032, 0.032, 8); for (int i = 0; i <= n - 1; i += 4) wq_bar(g_er->timber, x0 + dir * (i + 0.5) * t, (i + 1) * r - 0.05, z, x0 + dir * (i + 0.5) * t, (i + 1) * r + 0.99, z, 0.028, 0.024, 6); }
    wq_end();
}
