/* ---------- body/world_house.c: construcoes com interior ----------
 * Toda planta e um corredor ao longo da profundidade com vagas (comodos, escada, elevador, apartamentos) dos dois lados. A escada em U
 * ocupa a mesma vaga em todos os andares e abre para o corredor, entao todo comodo tem caminho ate a rua por construcao.
 * Referencial: origem no centro da planta, y = 0 no piso do terreo, fachada principal em +Z. */
enum { WR_CORR, WR_LIVING, WR_KITCHEN, WR_BED, WR_BATH, WR_STAIR, WR_ELEV, WR_UNIT, WR_SHOP, WR_OFFICE, WR_STORE, WR_DINING, WR_LAUNDRY, WR_CLOSET, WR_COMMON, WR_FORGE, WR_NAVE, WR_MILL, WR_HALL, WR_CHAMBER, WR_GUARD, WR_WALK, WR_YARD, WR_N };
static const char *const g_wr_name[WR_N] = {"corridor", "living", "kitchen", "bedroom", "bathroom", "stair", "elevator", "unit", "shop", "office", "storage", "dining", "laundry", "closet", "common room", "forge", "nave", "mill", "great hall", "chamber", "guard room", "wall walk", "courtyard"};
enum { WD_ROOM, WD_ENTRY, WD_ELEV, WD_BARN };
enum { WO_DOOR = 1, WO_WIN, WO_VOID, WO_SHOPWIN, WO_ENTRY, WO_LIFT };
typedef struct { double p, w, sill, head; int type; } WoOp;
#define WO_TE 0.20      /* parede externa */
#define WO_TI 0.12      /* parede interna */
#define WO_SLAB 0.15
typedef struct { double x0, x1, z0, z1; int type; double keep[12][4]; int nkeep; double win[4][4]; int nwin; double wall[2][4]; int nwall; } WoRoom;      /* win: lado, inicio, fim, peitoril */
typedef struct { double len; int ground, upper; } WoSlot;
typedef struct { int n[2], type[2][7]; double len[2][7], z[2][7]; } WoLevel;      /* os comodos de um andar: coluna da esquerda e da direita do corredor, do fundo para a frente */
typedef struct {
    double W, D, H, cx0, cx1; WoLevel lv[4]; int nlv, storeys, roof, facade, sides, shared, shop, backdoor; double stairw, base;
} WoPlan;      /* sides: 1 se as laterais podem ter janelas */
static int g_wo_shell;      /* 1: so a casca (parede cheia, vaos desenhados por fora) */
/* estilo da fachada (so em construcao pedida sozinha; 0 = caixa simples das cidades) e os vaos externos anotados para o acabamento */
enum { WY_PLAIN, WY_MODERN, WY_CLASSIC, WY_BRICK };
typedef struct { int face, type; double u, w, sill, head, y; } WoFop;      /* face: 0 fundo, 1 frente, 2 esquerda, 3 direita */
static int g_wo_style, g_wo_nfo; static double g_wo_fy; static WoFop g_wo_fo[256];
static int g_wo_roofask, g_wo_paintask;      /* pedido: 0 livre, 1 plano, 2 inclinado; material da parede + 1 */
typedef struct { int storeys, n[4], type[4][12]; } WoRooms;      /* "rooms" do pedido; a ultima lista vale para os andares acima */
static WoRooms g_wo_rooms;
typedef struct { int axis, type; double c, t, p, w, sill, head; } WoOpn;      /* vaos do andar corrente, para rodape, azulejo, quadro e tapete saberem onde ha porta e janela */
static WoOpn g_wo_opn[160]; static int g_wo_nopn, g_wo_dining, g_wo_accent;      /* ha sala de jantar no andar; cor da parede de destaque */

static void wo_door_note(double x, double z, double yaw, double w, double h, double t, int kind) {
    WoDoor *d = WO_PUSH(g_sc.d, g_sc.nd); d->f = wo_frame(g_sc.f, x, 0, z, yaw); d->w = w; d->h = h; d->t = t; d->kind = kind; d->ent = g_sc.ent;
}
static int wo_op_cmp(const void *a, const void *b) { const double d = ((const WoOp *)a)->p - ((const WoOp *)b)->p; return d < 0 ? -1 : d > 0; }
/* parede com vaos. axis 0: corre em X na posicao z = c; axis 1: corre em Z em x = c. out: lado de fora (+1, -1) ou 0 se interna */
static void wo_wall(int axis, double c, double a0, double a1, double t, double H, int out, int facade, WoOp *op, int n) {
    const double y1 = H - WO_SLAB; const int inner = WM_WALLIN, side = axis ? (out > 0 ? WQ_PX : WQ_NX) : (out > 0 ? WQ_PZ : WQ_NZ);
#define WB(u0, u1, v0, v1) (axis ? wo_b(c - t / 2, c + t / 2, v0, v1, u0, u1, inner, WO_S) : wo_b(u0, u1, v0, v1, c - t / 2, c + t / 2, inner, WO_S))
#define WX(u0, u1, v0, v1, d0, d1, m, fl) (axis ? wo_b(c + (d0), c + (d1), v0, v1, u0, u1, m, fl) : wo_b(u0, u1, v0, v1, c + (d0), c + (d1), m, fl))
    const int nof = axis ? WQ_PZ | WQ_NZ : WQ_PX | WQ_NX;
    if (n > 1) qsort(op, (size_t)n, sizeof *op, wo_op_cmp);
    for (int i = 0; i < n && g_wo_nopn < 160; i++) g_wo_opn[g_wo_nopn++] = (WoOpn){axis, op[i].type, c, t, op[i].p, op[i].w, op[i].sill, op[i].head};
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
        if (e - u > 0.005) { p = WB(u, e, 0, y1); p->faces = WQ_ALL & ~(WQ_PY | WQ_NY); p->mat2 = (unsigned char)facade; p->mask2 = out ? (unsigned char)side : 0; if (!i && i == n) p->faces &= (unsigned char)~nof; }
        if (i == n) break;
        const WoOp *o = &op[i]; const double b = o->p + o->w / 2; u = b;
        if (o->head < y1 - 0.005) { p = WB(e, b, o->head, y1); p->faces = (unsigned char)(WQ_ALL & ~(WQ_PY | nof)); p->mat2 = (unsigned char)facade; p->mask2 = out ? (unsigned char)side : 0; }
        if (o->sill > 0.005) { p = WB(e, b, 0, o->sill); p->faces = (unsigned char)(WQ_ALL & ~(WQ_NY | nof)); p->mat2 = (unsigned char)facade; p->mask2 = out ? (unsigned char)side : 0; }
        if (o->type == WO_VOID && !(g_wo_fine && o->head < y1 - 0.1)) continue;
        const double fr = 0.04, d = t / 2 + 0.01; const int tw = g_wo_fine ? WM_TRIM : WM_WHITE, door = o->type == WO_DOOR || o->type == WO_ENTRY || o->type == WO_LIFT, fm = door ? (o->type == WO_LIFT ? WM_CARB : g_wo_style ? tw : WM_WOOD) : g_wo_style == WY_MODERN || g_wo_style == WY_BRICK ? WM_METAL : tw;
        if (o->type == WO_VOID) {      /* passagem sem porta: forro e guarnicao dos dois lados */
            WX(e - 0.002, e + 0.012, 0, o->head, -d, d, WM_TRIM, WF_DECAL); WX(b - 0.012, b + 0.002, 0, o->head, -d, d, WM_TRIM, WF_DECAL); WX(e, b, o->head - 0.012, o->head + 0.002, -d, d, WM_TRIM, WF_DECAL);
            for (int k = -1; k <= 1; k += 2) { const double z0 = k > 0 ? t / 2 : -t / 2 - 0.018, z1 = k > 0 ? t / 2 + 0.018 : -t / 2; WX(e - 0.065, e + 0.004, 0, o->head + 0.065, z0, z1, WM_TRIM, WF_DECAL); WX(b - 0.004, b + 0.065, 0, o->head + 0.065, z0, z1, WM_TRIM, WF_DECAL); WX(e + 0.004, b - 0.004, o->head - 0.004, o->head + 0.065, z0, z1, WM_TRIM, WF_DECAL); }
        } else if (door) {
            WX(e, e + fr, 0, o->head, -d, d, fm, WO_S)->faces &= ~WQ_NY; WX(b - fr, b, 0, o->head, -d, d, fm, WO_S)->faces &= ~WQ_NY; WX(e + fr, b - fr, o->head - fr, o->head, -d, d, fm, WO_S);
            const double cw = o->w - 2 * fr, ch = o->head - fr; const int hinge = wo_mix((uint64_t)g_sc.np + g_sc.seed) & 1 ? 1 : -1;
            WoPart *l = WX(e + fr + 0.003, b - fr - 0.003, 0.006, ch - 0.004, -0.0175, 0.0175, o->type == WO_LIFT ? WM_CARB : o->type == WO_ENTRY ? (g_wo_style == WY_CLASSIC ? WM_BARN : WM_DARKWOOD) : g_wo_style == WY_CLASSIC ? tw : g_wo_fine ? WM_OAK : WM_WOOD, WO_S | WF_LEAF); l->k = hinge;
            if (g_wo_style) for (int k = -1; k <= 1; k += 2) if (k != out) { const double z0 = k > 0 ? t / 2 : -t / 2 - 0.016, z1 = k > 0 ? t / 2 + 0.016 : -t / 2; WX(e - 0.06, e, 0, o->head + 0.06, z0, z1, tw, WF_DECAL); WX(b, b + 0.06, 0, o->head + 0.06, z0, z1, tw, WF_DECAL); WX(e, b, o->head, o->head + 0.06, z0, z1, tw, WF_DECAL); }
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
static void wo_stair_trim(double xs, int dir, double z0, double z1, double xend, double H, double wf, int up, int top);
static void wo_stair(double xs, int dir, double z0, double z1, double xend, double H, double wf) {
    const int n = (int)(H / WS(WS_RISER) + 0.5), nf = n / 2; const double r = H / n, t = WS(WS_TREAD), run = (nf - 1) * t, hr = WS(WS_HANDRAIL); const int m = g_wo_fine ? WM_TRIM : WM_CONCRETE, h = g_wo_fine ? WF_HIDE : 0;
#define SX(a, b, y0, y1, za, zb, mt, fl) wo_b(dir > 0 ? xs + (a) : xs - (b), dir > 0 ? xs + (b) : xs - (a), y0, y1, za, zb, mt, fl)
    for (int i = 1; i < nf; i++) { SX((i - 1) * t, i * t, wo_max(0, i * r - r - 0.12), i * r, z0, z0 + wf, m, WO_S | WF_STEP); SX(run - i * t, run - (i - 1) * t, (nf + i) * r - r - 0.12, (nf + i) * r, z1 - wf, z1, m, WO_S | WF_STEP); }
    SX(run, fabs(xend - xs), nf * r - 0.15, nf * r, z0, z1, m, WO_S | WF_STEP);
    for (int k = 0; k < 2; k++) {      /* corrimao do lado do vao */
        const double z = k ? z1 - wf + 0.03 : z0 + wf - 0.03, xa = xs + dir * 0.02, xb = xs + dir * (run - 0.02), ya = (k ? 2 * nf : 1) * r + hr, yb = (k ? nf + 1 : nf) * r + hr, s = (yb - ya) / run;
        wo_beam(WP_BOX, wo_v(xa, ya + s * 0.02, z), wo_v(xb, yb - s * 0.02, z), 0.02, 0.02, WM_METAL, WO_S | h);
        for (int q = 0; q < 3; q++) { const int i = q == 0 ? 1 : q == 1 ? nf / 2 : nf - 1; const double cx = (i - 0.5) * t, top = k ? (2 * nf - i) * r : i * r; SX(cx - 0.012, cx + 0.012, top, top + hr + 0.5 * r, z - 0.012, z + 0.012, WM_METAL, WO_S | h)->faces = WQ_ALL & ~(WQ_PY | WQ_NY); }
    }
    if (g_wo_fine) wo_stair_trim(xs, dir, z0, z1, xend, H, wf, 1, 0);
}
static void wo_room_keep(WoRoom *m, double x0, double x1, double z0, double z1) { if (m->nkeep < 12) { double *k = m->keep[m->nkeep++]; k[0] = x0; k[1] = x1; k[2] = z0; k[3] = z1; } }
static void wo_room_wall(WoRoom *m, double x0, double x1, double z0, double z1) { if (m->nwall < 2) { double *k = m->wall[m->nwall++]; k[0] = x0; k[1] = x1; k[2] = z0; k[3] = z1; } }
static int wo_rect_hit(const double *a, const double *b, double gap) { return a[0] < b[1] + gap && b[0] < a[1] + gap && a[2] < b[3] + gap && b[2] < a[3] + gap; }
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
        const int bath = m->type == WR_BATH || m->type == WR_CLOSET || m->type == WR_STORE || m->type == WR_LAUNDRY; const double w = bath ? 0.6 : wo_min(L - 0.7, m->type == WR_LIVING ? 1.8 : 1.4); if (w < 0.5) continue;
        const double sill = bath ? 1.5 : m->type == WR_STAIR ? 1.3 : g_wo_style == WY_MODERN && s == 1 && (g_wo_fy > 1 || m->type == WR_LIVING) ? 0.12 : 0.95, p = (a + b) / 2; if (n[s] >= 15) continue;
        op[s][n[s]++] = (WoOp){p, w, sill, 2.14, WO_WIN};
        if (m->nwin < 4) { double *q = m->win[m->nwin++]; q[0] = s; q[1] = p - w / 2; q[2] = p + w / 2; q[3] = sill; }
    }
}
