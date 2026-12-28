/* ---------- body/world_house.c: construcoes com interior ----------
 * Toda planta e um corredor ao longo da profundidade com vagas (comodos, escada, elevador, apartamentos) dos dois lados. A escada em U
 * ocupa a mesma vaga em todos os andares e abre para o corredor, entao todo comodo tem caminho ate a rua por construcao.
 * Referencial: origem no centro da planta, y = 0 no piso do terreo, fachada principal em +Z. */
enum { WR_CORR, WR_LIVING, WR_KITCHEN, WR_BED, WR_BATH, WR_STAIR, WR_ELEV, WR_UNIT, WR_SHOP, WR_OFFICE, WR_STORE, WR_N };
static const char *const g_wr_name[WR_N] = {"corridor", "living", "kitchen", "bedroom", "bathroom", "stair", "elevator", "unit", "shop", "office", "storage"};
enum { WD_ROOM, WD_ENTRY, WD_ELEV, WD_BARN };
enum { WO_DOOR = 1, WO_WIN, WO_VOID, WO_SHOPWIN, WO_ENTRY, WO_LIFT };
typedef struct { double p, w, sill, head; int type; } WoOp;
#define WO_TE 0.20      /* parede externa */
#define WO_TI 0.12      /* parede interna */
#define WO_SLAB 0.15
typedef struct { double x0, x1, z0, z1; int type; double keep[8][4]; int nkeep; double win[4][4]; int nwin; double wall[2][4]; int nwall; } WoRoom;      /* win: lado, inicio, fim, peitoril */
typedef struct { double len; int ground, upper; } WoSlot;
typedef struct {
    double W, D, H, cx0, cx1, lz[2][5]; WoSlot s[2][4]; int n[2], storeys, roof, facade, sides, shared, shop, backdoor, custom, ft[4][2][4]; double stairw, base;
} WoPlan;      /* sides: 1 se as laterais podem ter janelas */
static int g_wo_shell;      /* 1: so a casca (parede cheia, vaos desenhados por fora) */
/* estilo da fachada (so em construcao pedida sozinha; 0 = caixa simples das cidades) e os vaos externos anotados para o acabamento */
enum { WY_PLAIN, WY_MODERN, WY_CLASSIC, WY_BRICK };
typedef struct { int face, type; double u, w, sill, head, y; } WoFop;      /* face: 0 fundo, 1 frente, 2 esquerda, 3 direita */
static int g_wo_style, g_wo_nfo; static double g_wo_fy; static WoFop g_wo_fo[256];
static int g_wo_roofask, g_wo_paintask;      /* pedido: 0 livre, 1 plano, 2 inclinado; material da parede + 1 */
typedef struct { int storeys, n[4], type[4][12]; } WoRooms;      /* "rooms" do pedido; a ultima lista vale para os andares acima */
static WoRooms g_wo_rooms;

static void wo_door_note(double x, double z, double yaw, double w, double h, double t, int kind) {
    WoDoor *d = WO_PUSH(g_sc.d, g_sc.nd); d->f = wo_frame(g_sc.f, x, 0, z, yaw); d->w = w; d->h = h; d->t = t; d->kind = kind; d->ent = g_sc.ent;
}
static int wo_op_cmp(const void *a, const void *b) { const double d = ((const WoOp *)a)->p - ((const WoOp *)b)->p; return d < 0 ? -1 : d > 0; }
/* parede com vaos. axis 0: corre em X na posicao z = c; axis 1: corre em Z em x = c. out: lado de fora (+1, -1) ou 0 se interna */
static void wo_wall(int axis, double c, double a0, double a1, double t, double H, int out, int facade, WoOp *op, int n) {
    const double y1 = H - WO_SLAB; const int inner = WM_PLASTER, side = axis ? (out > 0 ? WQ_PX : WQ_NX) : (out > 0 ? WQ_PZ : WQ_NZ);
#define WB(u0, u1, v0, v1) (axis ? wo_b(c - t / 2, c + t / 2, v0, v1, u0, u1, inner, WO_S) : wo_b(u0, u1, v0, v1, c - t / 2, c + t / 2, inner, WO_S))
#define WX(u0, u1, v0, v1, d0, d1, m, fl) (axis ? wo_b(c + (d0), c + (d1), v0, v1, u0, u1, m, fl) : wo_b(u0, u1, v0, v1, c + (d0), c + (d1), m, fl))
    const int nof = axis ? WQ_PZ | WQ_NZ : WQ_PX | WQ_NX;
    if (n > 1) qsort(op, (size_t)n, sizeof *op, wo_op_cmp);
    if (g_wo_style && out && !g_wo_shell) for (int i = 0; i < n && g_wo_nfo < 256; i++) if (op[i].type != WO_VOID) g_wo_fo[g_wo_nfo++] = (WoFop){axis ? (out > 0 ? 3 : 2) : (out > 0 ? 1 : 0), op[i].type, op[i].p, op[i].w, op[i].sill, op[i].head, g_wo_fy};
    if (g_wo_shell) {
        if (!out) return;
        const double f = out * t / 2;
        for (int i = 0; i < n; i++) {
            const int door = op[i].type == WO_ENTRY; const double o1 = f + out * 0.012, lo = wo_min(f - out * 0.01, o1), hi = wo_max(f - out * 0.01, o1);
            WX(op[i].p - op[i].w / 2, op[i].p + op[i].w / 2, op[i].sill, op[i].head, lo, hi, door ? WM_DARKWOOD : WM_GLASS, WF_DECAL)->faces = (unsigned char)side;
        }
        return;
    }
    for (int i = 0; i < n; i++) { const double u0 = op[i].p - op[i].w / 2, u1 = op[i].p + op[i].w / 2; WoOpen *o = WO_PUSH(g_sc.op, g_sc.nop); o->type = op[i].type; o->a = wo_at(g_sc.f, axis ? c : u0, op[i].sill, axis ? u0 : c); o->b = wo_at(g_sc.f, axis ? c : u1, op[i].head, axis ? u1 : c); }
    double u = a0;
    for (int i = 0; i <= n; i++) {
        const double e = i < n ? op[i].p - op[i].w / 2 : a1; WoPart *p;
        if (g_wo_style && e - u > 0.06) for (int k = -1; k <= 1; k += 2) if (k != out) WX(u + 0.02, e - 0.02, 0, 0.08, k > 0 ? t / 2 : -t / 2 - 0.012, k > 0 ? t / 2 + 0.012 : -t / 2, WM_WHITE, WF_DECAL);
        if (e - u > 0.005) { p = WB(u, e, 0, y1); p->faces = WQ_ALL & ~(WQ_PY | WQ_NY); p->mat2 = (unsigned char)facade; p->mask2 = out ? (unsigned char)side : 0; if (!i && i == n) p->faces &= (unsigned char)~nof; }
        if (i == n) break;
        const WoOp *o = &op[i]; const double b = o->p + o->w / 2; u = b;
        if (o->head < y1 - 0.005) { p = WB(e, b, o->head, y1); p->faces = (unsigned char)(WQ_ALL & ~(WQ_PY | nof)); p->mat2 = (unsigned char)facade; p->mask2 = out ? (unsigned char)side : 0; }
        if (o->sill > 0.005) { p = WB(e, b, 0, o->sill); p->faces = (unsigned char)(WQ_ALL & ~(WQ_NY | nof)); p->mat2 = (unsigned char)facade; p->mask2 = out ? (unsigned char)side : 0; }
        if (o->type == WO_VOID) continue;
        const double fr = 0.04, d = t / 2 + 0.01; const int door = o->type == WO_DOOR || o->type == WO_ENTRY || o->type == WO_LIFT, fm = door ? (o->type == WO_LIFT ? WM_CARB : g_wo_style ? WM_WHITE : WM_WOOD) : g_wo_style == WY_MODERN || g_wo_style == WY_BRICK ? WM_METAL : WM_WHITE;
        if (door) {
            WX(e, e + fr, 0, o->head, -d, d, fm, WO_S)->faces &= ~WQ_NY; WX(b - fr, b, 0, o->head, -d, d, fm, WO_S)->faces &= ~WQ_NY; WX(e + fr, b - fr, o->head - fr, o->head, -d, d, fm, WO_S);
            const double cw = o->w - 2 * fr, ch = o->head - fr; const int hinge = wo_mix((uint64_t)g_sc.np + g_sc.seed) & 1 ? 1 : -1;
            WoPart *l = WX(e + fr + 0.003, b - fr - 0.003, 0.006, ch - 0.004, -0.0175, 0.0175, o->type == WO_LIFT ? WM_CARB : o->type == WO_ENTRY ? (g_wo_style == WY_CLASSIC ? WM_BARN : WM_DARKWOOD) : g_wo_style == WY_CLASSIC ? WM_WHITE : WM_WOOD, WO_S | WF_LEAF); l->k = hinge;
            if (g_wo_style) for (int k = -1; k <= 1; k += 2) if (k != out) { const double z0 = k > 0 ? t / 2 : -t / 2 - 0.016, z1 = k > 0 ? t / 2 + 0.016 : -t / 2; WX(e - 0.06, e, 0, o->head + 0.06, z0, z1, WM_WHITE, WF_DECAL); WX(b, b + 0.06, 0, o->head + 0.06, z0, z1, WM_WHITE, WF_DECAL); WX(e, b, o->head, o->head + 0.06, z0, z1, WM_WHITE, WF_DECAL); }
            wo_door_note(axis ? c : o->p, axis ? o->p : c, axis ? 1.5707963267948966 : 0, cw, ch, t, o->type == WO_ENTRY ? WD_ENTRY : o->type == WO_LIFT ? WD_ELEV : WD_ROOM);
        } else {
            WX(e, b, o->sill, o->sill + fr, -d, d, fm, WO_S); WX(e, b, o->head - fr, o->head, -d, d, fm, WO_S);
            WX(e, e + fr, o->sill + fr, o->head - fr, -d, d, fm, WO_S)->faces &= ~(WQ_PY | WQ_NY); WX(b - fr, b, o->sill + fr, o->head - fr, -d, d, fm, WO_S)->faces &= ~(WQ_PY | WQ_NY);
            WX(e + fr, b - fr, o->sill + fr, o->head - fr, -0.004, 0.004, WM_GLASS, WO_S)->faces = (unsigned char)(WQ_ALL & ~(WQ_PY | WQ_NY | nof));
            if (g_wo_style && o->w > 0.7) {      /* montante e travessa; na loja, um montante a cada metro */
                const int nv = o->type == WO_SHOPWIN ? (int)(o->w / 1.0) : 1; for (int q = 1; q <= nv; q++) { const double m = e + o->w * q / (nv + 1); WX(m - 0.018, m + 0.018, o->sill + fr, o->head - fr, -0.025, 0.025, fm, WF_DECAL); }
                if (g_wo_style != WY_MODERN) WX(e + fr, b - fr, o->head - 0.42, o->head - 0.39, -0.025, 0.025, fm, WF_DECAL);
            }
        }
    }
#undef WB
#undef WX
}
/* laje: retangulo menos furos, em caixas */
static void wo_slab(double x0, double x1, double z0, double z1, double y1, double t, double hole[][4], int nh, int top, int under, int edge, int flags) {
    double zc[12] = {z0, z1}; int n = 2;
    for (int i = 0; i < nh; i++) { zc[n++] = hole[i][2]; zc[n++] = hole[i][3]; }
    for (int i = 1; i < n; i++) for (int j = i; j && zc[j] < zc[j - 1]; j--) { const double q = zc[j]; zc[j] = zc[j - 1]; zc[j - 1] = q; }
    for (int i = 0; i + 1 < n; i++) {
        if (zc[i + 1] - zc[i] < 0.001) continue;
        const double zm = (zc[i] + zc[i + 1]) / 2; double u = x0;
        while (u < x1 - 0.001) {
            double e = x1, nu = x1; for (int k = 0; k < nh; k++) if (hole[k][2] < zm && hole[k][3] > zm) { if (hole[k][0] <= u + 1e-6 && hole[k][1] > u) { e = u; nu = hole[k][1]; break; } if (hole[k][0] > u && hole[k][0] < e) { e = hole[k][0]; nu = hole[k][1]; } }
            if (e - u > 0.001) { WoPart *p = wo_b(u, e, y1 - t, y1, zc[i], zc[i + 1], under, WO_S | flags); p->mat2 = (unsigned char)top; p->mask2 = WQ_PY; if (edge >= 0) p->mat = (unsigned char)edge; if (flags & WF_FOUND) p->faces &= ~WQ_NY; }
            u = nu;
        }
    }
}
/* escada em U na vaga z0..z1; xs: borda do piso, dir: sentido do corredor para a fachada */
static double wo_stair_run(double H) { return ((int)(H / WS(WS_RISER) + 0.5) / 2 - 1) * WS(WS_TREAD); }
static void wo_stair(double xs, int dir, double z0, double z1, double xend, double H, double wf) {
    const int n = (int)(H / WS(WS_RISER) + 0.5), nf = n / 2; const double r = H / n, t = WS(WS_TREAD), run = (nf - 1) * t, hr = WS(WS_HANDRAIL); const int m = WM_CONCRETE;
#define SX(a, b, y0, y1, za, zb, mt, fl) wo_b(dir > 0 ? xs + (a) : xs - (b), dir > 0 ? xs + (b) : xs - (a), y0, y1, za, zb, mt, fl)
    for (int i = 1; i < nf; i++) { SX((i - 1) * t, i * t, wo_max(0, i * r - r - 0.12), i * r, z0, z0 + wf, m, WO_S | WF_STEP); SX(run - i * t, run - (i - 1) * t, (nf + i) * r - r - 0.12, (nf + i) * r, z1 - wf, z1, m, WO_S | WF_STEP); }
    SX(run, fabs(xend - xs), nf * r - 0.15, nf * r, z0, z1, m, WO_S | WF_STEP);
    for (int k = 0; k < 2; k++) {      /* corrimao do lado do vao */
        const double z = k ? z1 - wf + 0.03 : z0 + wf - 0.03, xa = xs + dir * 0.02, xb = xs + dir * (run - 0.02), ya = (k ? 2 * nf : 1) * r + hr, yb = (k ? nf + 1 : nf) * r + hr, s = (yb - ya) / run;
        wo_beam(WP_BOX, wo_v(xa, ya + s * 0.02, z), wo_v(xb, yb - s * 0.02, z), 0.02, 0.02, WM_METAL, WO_S);
        for (int q = 0; q < 3; q++) { const int i = q == 0 ? 1 : q == 1 ? nf / 2 : nf - 1; const double cx = (i - 0.5) * t, top = k ? (2 * nf - i) * r : i * r; SX(cx - 0.012, cx + 0.012, top, top + hr + 0.5 * r, z - 0.012, z + 0.012, WM_METAL, WO_S)->faces = WQ_ALL & ~(WQ_PY | WQ_NY); }
    }
}
static void wo_room_keep(WoRoom *m, double x0, double x1, double z0, double z1) { if (m->nkeep < 8) { double *k = m->keep[m->nkeep++]; k[0] = x0; k[1] = x1; k[2] = z0; k[3] = z1; } }
static void wo_room_wall(WoRoom *m, double x0, double x1, double z0, double z1) { if (m->nwall < 2) { double *k = m->wall[m->nwall++]; k[0] = x0; k[1] = x1; k[2] = z0; k[3] = z1; } }
static int wo_rect_hit(const double *a, const double *b, double gap) { return a[0] < b[1] + gap && b[0] < a[1] + gap && a[2] < b[3] + gap && b[2] < a[3] + gap; }
/* com os moveis got[0..n) e mais o a, ainda se anda de uma porta a outra do comodo? Malha de 0,1 m; os moveis e as paredes crescem meia pessoa */
static int wo_room_open(const WoRoom *m, double got[][4], int n, const double *a) {
    if (m->nkeep < 2) return 1;
    enum { S = 128 }; static unsigned char c[S * S]; static short q[S * S][2]; const double g = 0.1, r = 0.25; const int nx = (int)((m->x1 - m->x0) / g) + 1, nz = (int)((m->z1 - m->z0) / g) + 1; if (nx > S || nz > S) return 1;
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        const double x = m->x0 + i * g, z = m->z0 + j * g, p[4] = {x, x, z, z}; int b = x < m->x0 + 0.2 || x > m->x1 - 0.2 || z < m->z0 + 0.2 || z > m->z1 - 0.2 || wo_rect_hit(p, a, r);
        for (int k = 0; k < n && !b; k++) b = wo_rect_hit(p, got[k], r);
        for (int k = 0; k < m->nwall && !b; k++) b = wo_rect_hit(p, m->wall[k], 0.2);
        c[j * S + i] = (unsigned char)b;
    }
    int h = 0, t = 0;
    for (int k = 0; k < m->nkeep; k++) {
        int all = 0, in = 0;
        for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { const double x = m->x0 + i * g, z = m->z0 + j * g; if (c[j * S + i] == 1 || x < m->keep[k][0] || x > m->keep[k][1] || z < m->keep[k][2] || z > m->keep[k][3]) continue; if (!t) { c[j * S + i] = 2; q[t][0] = (short)i; q[t++][1] = (short)j; } all++; in += c[j * S + i] == 2; }
        if (!k) { for (; h < t; h++) for (int d = 0; d < 4; d++) { const int i = q[h][0] + (d == 0) - (d == 1), j = q[h][1] + (d == 2) - (d == 3); if (i < 0 || j < 0 || i >= nx || j >= nz || c[j * S + i]) continue; c[j * S + i] = 2; q[t][0] = (short)i; q[t++][1] = (short)j; } if (!t) return 1; continue; }
        if (in * 5 < all * 2) return 0;
    }
    return 1;
}
/* encosta um movel numa parede do comodo sem fechar porta, janela baixa nem o espaco de uso dos outros */
static int wo_place(WoRoom *m, int item, WoRng *r, double got[][4], double use[][4], int *n) {
    const WoItem *it = &g_wi[item];
    for (int tr = 0; tr < 40; tr++) {
        const int side = wo_i(r, 0, 3); const double L = side < 2 ? m->x1 - m->x0 : m->z1 - m->z0, dep = side < 2 ? m->z1 - m->z0 : m->x1 - m->x0, g = 0.025;
        if (L < it->w + 2 * g || dep < it->d + it->front + g) continue;
        const double u0 = side < 2 ? m->x0 : m->z0; double u = u0 + g + it->w / 2 + (L - it->w - 2 * g) * (tr % 3 == 0 ? 0 : tr % 3 == 1 ? 1 : wo_u(r));
        double a[4], b[4];      /* a: movel; b: espaco de uso */
        const double w = it->w / 2, d = it->d;
        if (side == 0) { a[0] = u - w; a[1] = u + w; a[2] = m->z0 + g; a[3] = a[2] + d; b[0] = a[0]; b[1] = a[1]; b[2] = a[3]; b[3] = a[3] + it->front; }
        else if (side == 1) { a[0] = u - w; a[1] = u + w; a[3] = m->z1 - g; a[2] = a[3] - d; b[0] = a[0]; b[1] = a[1]; b[3] = a[2]; b[2] = a[2] - it->front; }
        else if (side == 2) { a[2] = u - w; a[3] = u + w; a[0] = m->x0 + g; a[1] = a[0] + d; b[2] = a[2]; b[3] = a[3]; b[0] = a[1]; b[1] = a[1] + it->front; }
        else { a[2] = u - w; a[3] = u + w; a[1] = m->x1 - g; a[0] = a[1] - d; b[2] = a[2]; b[3] = a[3]; b[1] = a[0]; b[0] = a[0] - it->front; }
        int bad = 0;
        for (int i = 0; i < m->nkeep && !bad; i++) bad = wo_rect_hit(a, m->keep[i], 0);
        for (int i = 0; i < *n && !bad; i++) bad = wo_rect_hit(a, got[i], 0.03) || wo_rect_hit(b, got[i], 0) || wo_rect_hit(a, use[i], 0);
        for (int i = 0; i < m->nwin && !bad; i++) if ((int)m->win[i][0] == side && it->h > m->win[i][3] - 0.02 && u - w < m->win[i][2] && u + w > m->win[i][1]) bad = 1;
        if (bad || *n >= 12 || !wo_room_open(m, got, *n, a)) continue;
        memcpy(got[*n], a, sizeof a); memcpy(use[(*n)++], b, sizeof b);
        const double k = g + wo_item_back(item); static const double yaw[4] = {0, 3.141592653589793, 1.5707963267948966, -1.5707963267948966};
        const WoF o = side == 0 ? wo_enter(u, 0, m->z0 + k, yaw[0]) : side == 1 ? wo_enter(u, 0, m->z1 - k, yaw[1]) : side == 2 ? wo_enter(m->x0 + k, 0, u, yaw[2]) : wo_enter(m->x1 - k, 0, u, yaw[3]);
        const int was = g_sc.ent, p0 = g_sc.np; wo_entity(); it->draw(r); g_sc.ent = was; const WoF c = wo_enter(0, 0, it->d / 2 - wo_item_back(item), 0); wo_spot(WG_ITEM + item, p0, it->w, it->h, it->d, -1); wo_leave(c); wo_leave(o); return 1;
    }
    return 0;
}
static void wo_furnish(WoRoom *m, WoRng *r, int studio) {
    static const int lists[WR_N][7] = {[WR_LIVING] = {WI_SOFA, WI_TV, WI_TABLE, -1}, [WR_KITCHEN] = {WI_COUNTER, WI_STOVE, WI_FRIDGE, WI_TABLE, -1}, [WR_BED] = {WI_BED, WI_WARD, WI_NIGHT, WI_DESK, -1},
        [WR_BATH] = {WI_TOILET, WI_BASIN, WI_SHOWER, -1}, [WR_SHOP] = {WI_TILL, WI_SHELF, WI_SHELF, WI_SHELF, WI_SHELF, -1}, [WR_OFFICE] = {WI_DESK, WI_SHELF, WI_DESK, -1}, [WR_STORE] = {WI_SHELF, WI_SHELF, WI_SHELF, -1},
        [WR_CORR] = {-1}, [WR_STAIR] = {-1}, [WR_ELEV] = {-1}, [WR_UNIT] = {-1}};
    double got[12][4], use[12][4]; int n = 0;
    if (studio) { wo_place(m, WI_COUNTER, r, got, use, &n); wo_place(m, WI_FRIDGE, r, got, use, &n); }
    for (const int *k = lists[m->type]; *k >= 0; k++) wo_place(m, *k, r, got, use, &n);
}
static void wo_target(const WoRoom *m) {      /* registra o comodo para a conferencia de caminho */
    const WoF f = g_sc.f; const WoV a = wo_at(f, m->x0, 0, m->z0), b = wo_at(f, m->x1, 0, m->z1); WoTarget *t = WO_PUSH(g_sc.t, g_sc.nt);
    const WoV c = wo_at(f, m->x0, 0, m->z1), d = wo_at(f, m->x1, 0, m->z0);
    t->x0 = wo_min(wo_min(a.x, b.x), wo_min(c.x, d.x)); t->x1 = wo_max(wo_max(a.x, b.x), wo_max(c.x, d.x)); t->z0 = wo_min(wo_min(a.z, b.z), wo_min(c.z, d.z)); t->z1 = wo_max(wo_max(a.z, b.z), wo_max(c.z, d.z)); t->y = a.y;
    t->f = f; t->lx0 = m->x0; t->lx1 = m->x1; t->lz0 = m->z0; t->lz1 = m->z1; t->type = m->type; t->ent = g_sc.ent;
}
static void wo_space(const WoRoom *m, double top) {      /* anota o volume do comodo, no mundo */
    WoSpace *s = WO_PUSH(g_sc.sp, g_sc.nsp); s->x0 = s->z0 = 1e9; s->x1 = s->z1 = -1e9; s->type = m->type; s->y0 = g_sc.f.y; s->y1 = g_sc.f.y + top;
    for (int i = 0; i < 4; i++) { const WoV v = wo_at(g_sc.f, i & 1 ? m->x1 : m->x0, 0, i & 2 ? m->z1 : m->z0); s->x0 = wo_min(s->x0, v.x); s->x1 = wo_max(s->x1, v.x); s->z0 = wo_min(s->z0, v.z); s->z1 = wo_max(s->z1, v.z); }
}
static WoOp wo_op_door(double p, double w, int type) { WoOp o = {p, w + 0.08, 0, WS(WS_DOOR_H) + 0.04, type}; return o; }
/* janelas do comodo em cada parede externa que ele toca. wall: 0 fundo, 1 frente, 2 esquerda, 3 direita */
static void wo_windows(const WoPlan *P, WoRoom *m, WoOp op[4][16], int *n) {
    const double hx = P->W / 2 - WO_TE, hz = P->D / 2 - WO_TE; const int touch[4] = {fabs(m->z0 + hz) < 0.01, fabs(m->z1 - hz) < 0.01, P->sides && fabs(m->x0 + hx) < 0.01, P->sides && fabs(m->x1 - hx) < 0.01};
    for (int s = 0; s < 4; s++) {
        if (!touch[s] || m->type == WR_ELEV) continue;
        const double a = s < 2 ? m->x0 : m->z0, b = s < 2 ? m->x1 : m->z1, L = b - a; if (L < 1.0) continue;
        const int bath = m->type == WR_BATH; const double w = bath ? 0.6 : wo_min(L - 0.7, m->type == WR_LIVING ? 1.8 : 1.4); if (w < 0.5) continue;
        const double sill = bath ? 1.5 : m->type == WR_STAIR ? 1.3 : g_wo_style == WY_MODERN && s == 1 && (g_wo_fy > 1 || m->type == WR_LIVING) ? 0.12 : 0.95, p = (a + b) / 2; if (n[s] >= 15) continue;
        op[s][n[s]++] = (WoOp){p, w, sill, 2.14, WO_WIN};
        if (m->nwin < 4) { double *q = m->win[m->nwin++]; q[0] = s; q[1] = p - w / 2; q[2] = p + w / 2; q[3] = sill; }
    }
}
static void wo_storey(const WoPlan *P, int f, int furnish, WoRng *r) {
    const double hx = P->W / 2 - WO_TE, hz = P->D / 2 - WO_TE, H = P->H, dw = WS(WS_DOOR_W), kd = dw + 0.12; const int last = f == P->storeys - 1;
    WoRoom R[24]; int nr = 0; WoOp ext[4][16], cor[2][16], own[4]; int next[4] = {0}, ncor[2] = {0}; double hole[3][4]; int nh = 0;
#define ROOM(a, b, c, d, t) (memset(&R[nr], 0, sizeof R[0]), R[nr].x0 = (a), R[nr].x1 = (b), R[nr].z0 = (c), R[nr].z1 = (d), R[nr].type = (t), nr++)
    ROOM(P->cx0, P->cx1, -hz, hz, WR_CORR);
    for (int sd = 0; sd < 2; sd++) for (int i = 0; i < P->n[sd]; i++) {
        const int type = P->custom ? P->ft[f][sd][i] : f ? P->s[sd][i].upper : P->s[sd][i].ground, dir = sd ? 1 : -1; const double z0 = P->lz[sd][i], z1 = z0 + P->s[sd][i].len, xk = sd ? P->cx1 + WO_TI : P->cx0 - WO_TI, xf = sd ? hx : -hx, xa = wo_min(xk, xf), xb = wo_max(xk, xf), V = xb - xa;
        if (i && !g_wo_shell) wo_wall(0, z0 - WO_TI / 2, xa, xb, WO_TI, H, 0, 0, NULL, 0);
        if (type == WR_STAIR) {
            const double run = wo_stair_run(H), xs = xk + dir * (V - run - P->stairw); ROOM(xa, xb, z0, z1, WR_STAIR);
            cor[sd][ncor[sd]++] = (WoOp){(z0 + z1) / 2, z1 - z0, 0, H - WO_SLAB, WO_VOID}; wo_windows(P, &R[nr - 1], ext, next);
            if (g_wo_shell) continue;
            if (f) { double *h = hole[nh++]; h[0] = wo_min(xs, xf); h[1] = wo_max(xs, xf); h[2] = z0; h[3] = z1; }
            if (!last) wo_stair(xs, dir, z0, z1, xf, H, P->stairw);
            else {      /* andar de cima: guarda na beira do vao, no lado do lance que sobe */
                const double x0 = xs - dir * 0.03; wo_b(x0 - 0.02, x0 + 0.02, 0.95, WS(WS_GUARD_H), z0, z0 + P->stairw, WM_METAL, WO_S); const int nb = 9;
                for (int q = 0; q < nb; q++) { const double z = z0 + 0.02 + (P->stairw - 0.04) * q / (nb - 1); wo_b(x0 - 0.01, x0 + 0.01, 0, 0.95, z - 0.01, z + 0.01, WM_METAL, WO_S)->faces = WQ_ALL & ~(WQ_PY | WQ_NY); }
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
            if (type == WR_LIVING && !P->shared) { const double w = 1.5; cor[sd][ncor[sd]++] = (WoOp){z0 + 0.4 + w / 2, w, 0, 2.3, WO_VOID}; wo_room_keep(m, wo_min(xk, xk + dir * 0.8), wo_max(xk, xk + dir * 0.8), z0 + 0.3, z0 + 0.5 + w); }
            else if (type == WR_SHOP && front) {      /* loja: porta propria e vitrine na rua */
                const double pd = xk + dir * (0.25 + 0.5), v0 = wo_min(xk + dir * 1.45, xf - dir * 0.2), v1 = wo_max(xk + dir * 1.45, xf - dir * 0.2); ext[1][next[1]++] = wo_op_door(pd, 0.95, WO_ENTRY); if (v1 - v0 > 0.5) ext[1][next[1]++] = (WoOp){(v0 + v1) / 2, v1 - v0, 0.45, 2.3, WO_SHOPWIN};
                wo_room_keep(m, pd - 0.65, pd + 0.65, z1 - 1.3, z1); double *q = m->win[m->nwin++]; q[0] = 1; q[1] = v0; q[2] = v1; q[3] = 0.45;
            } else {
                const double pd = wo_chance(r, 0.5) || z1 - z0 < 1.9 ? z0 + 0.12 + kd / 2 : z1 - 0.12 - kd / 2; cor[sd][ncor[sd]++] = wo_op_door(pd, dw, WO_DOOR); wo_room_keep(m, wo_min(xk, xk + dir * 1.0), wo_max(xk, xk + dir * 1.0), pd - 0.5, pd + 0.5);
            }
            if (!(type == WR_SHOP && front)) wo_windows(P, m, ext, next);
        }
    }
    const double cc = (P->cx0 + P->cx1) / 2;
    if (!f) ext[1][next[1]++] = wo_op_door(cc, wo_min(P->cx1 - P->cx0 - 0.2, 1.0), WO_ENTRY); else ext[1][next[1]++] = (WoOp){cc, 0.8, 0.95, 2.14, WO_WIN};
    if (!f && P->backdoor) ext[0][next[0]++] = wo_op_door(cc, 0.9, WO_ENTRY); else ext[0][next[0]++] = (WoOp){cc, 0.8, 0.95, 2.14, WO_WIN};
    wo_wall(0, -P->D / 2 + WO_TE / 2, -P->W / 2, P->W / 2, WO_TE, H, -1, P->facade, ext[0], next[0]); wo_wall(0, P->D / 2 - WO_TE / 2, -P->W / 2, P->W / 2, WO_TE, H, 1, P->facade, ext[1], next[1]);
    wo_wall(1, -P->W / 2 + WO_TE / 2, -hz, hz, WO_TE, H, -1, P->facade, ext[2], next[2]); wo_wall(1, P->W / 2 - WO_TE / 2, -hz, hz, WO_TE, H, 1, P->facade, ext[3], next[3]);
    if (g_wo_shell) return;
    for (int sd = 0; sd < 2; sd++) if (P->n[sd]) wo_wall(1, sd ? P->cx1 + WO_TI / 2 : P->cx0 - WO_TI / 2, -hz, hz, WO_TI, H, 0, 0, cor[sd], ncor[sd]);
    wo_slab(-P->W / 2, P->W / 2, -P->D / 2, P->D / 2, 0, f ? WO_SLAB : P->base, hole, nh, P->shared || P->shop ? WM_TILE : WM_WOODFLOOR, WM_PLASTER, -1, WF_FLOOR | (f ? 0 : WF_FOUND));
    for (int i = 0; i < nr; i++) { wo_space(&R[i], H - WO_SLAB); if (R[i].type == WR_ELEV || R[i].type == WR_STAIR) continue;      /* a escada fica provada pelos comodos de cima */
        wo_target(&R[i]); if (furnish) wo_furnish(&R[i], r, P->shared && R[i].type == WR_LIVING); }
#undef ROOM
}
static void wo_facade(const WoPlan *P, WoRng *r);
static void wo_roof(const WoPlan *P, WoRng *r) {
    const double y = P->storeys * P->H, hw = P->W / 2, hd = P->D / 2;
    if (!g_wo_shell) { wo_slab(-hw, hw, -hd, hd, y, WO_SLAB, NULL, 0, WM_CONCRETE, WM_PLASTER, -1, 0); }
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
static double wo_room_min(int t) { return t == WR_BATH ? 1.6 : t == WR_LIVING ? 3.0 : t == WR_KITCHEN ? 2.2 : t == WR_STORE ? 1.2 : 2.3; }
static double wo_room_grow(int t) { return t == WR_BATH || t == WR_STORE ? 0.15 : t == WR_LIVING ? 1.6 : t == WR_KITCHEN ? 0.8 : 1; }
/* planta para a caixa pedida; 0 se nao cabe. kind: 0 casa, 1 predio de apartamentos, 2 comercio */
static int wo_plan(WoPlan *P, int kind, double W, double D, int storeys, WoRng *r) {
    memset(P, 0, sizeof *P); P->W = W; P->D = D; P->storeys = storeys; P->H = kind == 2 ? 3.15 : 2.8; P->facade = g_wo_paint[wo_i(r, 0, 7)]; if (g_wo_style) { static const int pal[4][3] = {{0}, {WM_WHITE, WM_WHITE, WM_GREY}, {WM_CREAM, WM_OCHRE, WM_ROSE}, {WM_BRICK, WM_BRICK, WM_BRICK}}; P->facade = pal[g_wo_style][wo_i(r, 0, 2)]; } if (g_wo_paintask) P->facade = g_wo_paintask - 1; P->sides = kind != 2; P->shared = kind == 1; P->shop = kind == 2; P->backdoor = kind != 1; P->base = WO_SLAB;
    P->roof = kind == 0 && wo_chance(r, 0.8); if (kind == 0 && g_wo_style) P->roof = g_wo_style == WY_CLASSIC ? 1 : g_wo_style == WY_MODERN ? 0 : wo_chance(r, 0.5); if (g_wo_roofask) P->roof = g_wo_roofask == 2; P->stairw = kind == 0 ? WS(WS_HOMESTAIR_W) : WS(WS_STAIR_W); const double cw = kind == 1 ? 1.5 : WS(WS_CORRIDOR), T = D - 2 * WO_TE, sw = 2 * P->stairw + 0.1, need = wo_stair_run(P->H) + P->stairw + 0.02;
    if (g_wo_rooms.storeys && kind != 1) {      /* comodos pedidos: duas colunas ao lado do corredor; a escada fica no fundo da direita */
        const double both = W - 2 * WO_TE - cw - 2 * WO_TI, right = wo_max(storeys > 1 ? need : 2.6, both * 0.46), left = both - right; if (left < 2.6) return 0;
        P->cx0 = -W / 2 + WO_TE + left + WO_TI; P->cx1 = P->cx0 + cw; double len[2][4]; int type[4][2][4], cnt[4][2];
        const int stair = storeys > 1; if (storeys > 4) return 0;
        for (int f = 0; f < storeys; f++) {
            const int q = f < g_wo_rooms.storeys ? f : g_wo_rooms.storeys - 1, m = g_wo_rooms.n[q];
            const double L[2] = {T, T - (stair ? sw + WO_TI : 0)}; double used[2] = {0, 0}; cnt[f][0] = cnt[f][1] = 0;
            for (int i = 0; i < m; i++) {      /* cada comodo vai para a coluna onde sobra mais folga; a sala comeca pela esquerda */
                const int t = g_wo_rooms.type[q][i]; const double mn = wo_room_min(t);
                int c = L[0] - used[0] >= L[1] - used[1] ? 0 : 1; if (used[c] + mn > L[c] || cnt[f][c] == (c && stair ? 3 : 4)) c = !c;
                if (used[c] + mn + (cnt[f][c] ? WO_TI : 0) > L[c] + 1e-9 || cnt[f][c] == (c && stair ? 3 : 4)) return 0;
                used[c] += mn + (cnt[f][c] ? WO_TI : 0); type[f][c][cnt[f][c]++] = t;
            }
            if (!cnt[f][0] || (!stair && !cnt[f][1])) return 0;
        }
        for (int f = 1; f < storeys; f++) if (cnt[f][0] != cnt[0][0] || cnt[f][1] != cnt[0][1]) return 0;      /* as paredes se repetem de um andar para o outro */
        for (int c = 0; c < 2; c++) {
            const int m = cnt[0][c]; const double L = T - (c && stair ? sw + WO_TI : 0) - (m - 1) * WO_TI; double mn = 0, ex = 0;
            for (int i = 0; i < m; i++) { len[c][i] = 0; for (int f = 0; f < storeys; f++) len[c][i] = wo_max(len[c][i], wo_room_min(type[f][c][i])); mn += len[c][i]; ex += wo_room_grow(type[0][c][i]); }
            if (mn > L + 1e-9 || (m && ex <= 0 && L - mn > 1.5)) return 0;
            for (int i = 0; i < m && ex > 0; i++) len[c][i] += (L - mn) * wo_room_grow(type[0][c][i]) / ex;
            if (m && ex <= 0) len[c][0] += L - mn;
            int k = 0; if (c && stair) { for (int f = 0; f < storeys; f++) P->ft[f][c][0] = WR_STAIR; P->s[c][k++] = (WoSlot){sw, WR_STAIR, WR_STAIR}; }
            for (int i = m - 1; i >= 0; i--) { for (int f = 0; f < storeys; f++) P->ft[f][c][k] = type[f][c][i]; P->s[c][k++] = (WoSlot){len[c][i], type[0][c][i], type[0][c][i]}; }      /* o primeiro da lista fica na frente */
            P->n[c] = k;
        }
        P->custom = 1;
    } else if (kind == 1) {
        const double V = (W - 2 * WO_TE - cw - 2 * WO_TI) / 2, U = (T - sw - 2 * WO_TI) / 2; if (V < 4.6 || U < 5.6) return 0;
        P->cx0 = -cw / 2; P->cx1 = cw / 2; const WoSlot u = {U, WR_UNIT, WR_UNIT};
        for (int s = 0; s < 2; s++) { P->n[s] = 3; P->s[s][0] = P->s[s][2] = u; }
        P->s[0][1] = (WoSlot){sw, WR_STAIR, WR_STAIR}; P->s[1][1] = (WoSlot){sw, WR_ELEV, WR_ELEV};
    } else {
        const double both = W - 2 * WO_TE - cw - 2 * WO_TI, right = wo_max(need, both * 0.46), left = both - right; if (T < 7.4) return 0;
        const int A = kind == 2 ? WR_SHOP : WR_LIVING, B = kind == 2 ? WR_STORE : WR_KITCHEN, C = kind == 2 ? WR_OFFICE : WR_BED;
        if (left < 2.8) {      /* lote estreito: comodos de um lado so, terreo */
            const double V = W - 2 * WO_TE - cw - WO_TI; if (V < 2.6 || storeys > 1 || T < 8.4) return 0;
            P->cx0 = -W / 2 + WO_TE + V + WO_TI; P->cx1 = P->cx0 + cw; const double bt = 1.7, rest = T - bt - 2 * WO_TI; P->n[0] = 3;
            P->s[0][0] = (WoSlot){rest * 0.46, kind == 2 ? WR_STORE : WR_BED, WR_BED}; P->s[0][1] = (WoSlot){bt, WR_BATH, WR_BATH}; P->s[0][2] = (WoSlot){rest * 0.54, A, A};
        } else {
            P->cx0 = -W / 2 + WO_TE + left + WO_TI; P->cx1 = P->cx0 + cw;
            if (T > 9.6) { const double rest = T - 2 * WO_TI, k = 2.7; P->n[0] = 3; P->s[0][0] = (WoSlot){(rest - k) * 0.44, C, C}; P->s[0][1] = (WoSlot){k, B, C}; P->s[0][2] = (WoSlot){(rest - k) * 0.56, A, kind == 2 ? WR_OFFICE : WR_LIVING}; }
            else { P->n[0] = 2; P->s[0][0] = (WoSlot){(T - WO_TI) * 0.42, B, C}; P->s[0][1] = (WoSlot){(T - WO_TI) * 0.58, A, kind == 2 ? WR_OFFICE : WR_BED}; }
            if (storeys > 1) { const double rest = T - sw - 2 * WO_TI, b = wo_clamp(rest * 0.36, 1.7, 2.4); if (rest - b < 2.4) return 0; P->n[1] = 3; P->s[1][0] = (WoSlot){b, WR_BATH, WR_BATH}; P->s[1][1] = (WoSlot){sw, WR_STAIR, WR_STAIR}; P->s[1][2] = (WoSlot){rest - b, kind == 2 && rest - b > 3 ? WR_SHOP : C, C}; }
            else { const double rest = T - 2 * WO_TI, b = 1.8; P->n[1] = 3; P->s[1][0] = (WoSlot){(rest - b) / 2, C, C}; P->s[1][1] = (WoSlot){b, WR_BATH, WR_BATH}; P->s[1][2] = (WoSlot){(rest - b) / 2, C, C}; }
        }
    }
    for (int s = 0; s < 2; s++) { double z = -D / 2 + WO_TE; for (int i = 0; i < P->n[s]; i++) { P->lz[s][i] = z; z += P->s[s][i].len + WO_TI; } }
    return 1;
}
/* levanta a construcao no referencial corrente (y = 0 no piso). inside: 0 casca, 1 com interior, 2 interior mobiliado */
static int wo_build(const WoPlan *P, int inside, WoRng *r) {
    const int kind = P->shared ? WG_APT : P->shop ? WG_SHOP : WG_HOUSE, p0 = g_sc.np; g_wo_nfo = 0; if (wo_has(kind)) inside = 0;      /* modelo do usuario: fica a caixa que bate */
    const int e = wo_entity(); g_wo_shell = !inside; g_sc.buildings++; g_sc.enterable += inside > 0; g_sc.storeys += P->storeys;
    if (!inside) { WoPart *b = wo_b(-P->W / 2, P->W / 2, -P->base, P->storeys * P->H, -P->D / 2, P->D / 2, P->facade, WO_S | WF_FOUND); b->mat2 = WM_CONCRETE; b->mask2 = WQ_PY; b->faces &= ~WQ_NY; }
    for (int f = 0; f < P->storeys; f++) { const WoF o = wo_enter(0, f * P->H, 0, 0); WoRng q = *r; g_wo_fy = f * P->H; wo_storey(P, f, inside > 1, &q); wo_leave(o); wo_rand(r); }
    wo_roof(P, r); if (g_wo_style && inside) wo_facade(P, r); g_wo_shell = 0; g_sc.ent = e; wo_spot(kind, p0, P->W, P->storeys * P->H + (P->roof ? 0.25 * P->W : 0.9), P->D, 1); return e;
}
