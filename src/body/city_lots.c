/* ---------- body/city_lots.c: o que o mapa ainda nao tem ----------
 * Muita cidade tem as ruas no mapa e quase nenhuma casa. Onde a frente da rua esta vazia, este arquivo divide a quadra em lotes e poe em cada um o
 * contorno de uma construcao, no alinhamento da calcada e encostada na vizinha. O contorno entra na mesma lista das construcoes do mapa, com
 * etiquetas, e segue o mesmo caminho delas; o numero negativo diz que foi suposto. O comercio e os servicos marcados so com um ponto no mapa
 * (nome e tipo) ficam com o lote mais perto, e o nome vai para o letreiro. */
typedef struct { double x, z; int node, used, type; const char *name; } CiPoi;      /* type: 0 comercio, 1 servico publico, 2 igreja, 3 hotel */
static struct { CiPoi *p; int n; CiSg *gap; int ngap, made, skipped; } g_cp2;
static int ci_poi_type(int t0, int nt) {
#define IS(k, v) ci_is(t0, nt, k, v)
    if (IS("amenity", "place_of_worship")) return 2;
    if (IS("tourism", "hotel|hostel|guest_house|motel")) return 3;
    if (IS("amenity", "school|kindergarten|college|university|hospital|clinic|townhall|police|library|courthouse|community_centre|post_office|theatre|fire_station|social_facility") || IS("tourism", "museum|gallery") || IS("office", "government")) return 1;
    if (IS("shop", "*") || IS("amenity", "restaurant|cafe|bar|pub|fast_food|bank|pharmacy|ice_cream|dentist|doctors|veterinary|fuel|cinema|nightclub|marketplace|driving_school|car_wash|car_rental") || IS("office", "*") || IS("craft", "*") || IS("healthcare", "*") || IS("leisure", "fitness_centre")) return 0;
#undef IS
    return -1;
}
static void ci_pois(void) {
    memset(&g_cp2, 0, sizeof g_cp2); 
    for (int i = 0; i < g_cm.nnd; i++) { const CiNode *n = &g_cm.nd[i]; if (!n->nt) continue; const int k = ci_poi_type(n->t0, n->nt); const char *nm = ci_tag(n->t0, n->nt, "name"); if (k < 0 || !nm) continue; double x, z; ci_to_m(n->lat, n->lon, &x, &z); if (ci_inbox(x, z, 0)) *WO_PUSH(g_cp2.p, g_cp2.n) = (CiPoi){x, z, i, 0, k, nm}; }
}
static double ci_quad_seg(const CiPt *q, CiPt a, CiPt b) {      /* distancia do quadrilatero ao segmento; 0 se tocam */
    double d = 1e18, t, u; if (ci_in_ring(q, 4, a.x, a.z) || ci_in_ring(q, 4, b.x, b.z)) return 0;
    for (int i = 0; i < 4; i++) { const CiPt c = q[i], e = q[(i + 1) & 3]; if (ci_cross(c, e, a, b, &t, &u)) return 0; d = wo_min(d, ci_seg2(c.x, c.z, a, b, NULL)); d = wo_min(d, wo_min(ci_seg2(a.x, a.z, c, e, NULL), ci_seg2(b.x, b.z, c, e, NULL))); }
    return sqrt(d);
}
typedef struct { CiPt a, b; double need; int st; } CiKeep;      /* corredor livre: rua com calcada, trilho, corrego */
static CiKeep *g_ci_keep; static int g_ci_nkeep;
static int ci_quad_poly(const CiPt *q, const CiPoly *P, double x0, double x1, double z0, double z1) {      /* sobreposicao, com folga de 4 cm */
    if (x1 < P->x0 || x0 > P->x1 || z1 < P->z0 || z0 > P->z1) return 0;
    CiPt s[4]; double cx = 0, cz = 0, t, u; for (int i = 0; i < 4; i++) { cx += q[i].x / 4; cz += q[i].z / 4; } for (int i = 0; i < 4; i++) { const double l = hypot(q[i].x - cx, q[i].z - cz), k = 1 - 0.06 / wo_max(l, 1); s[i] = (CiPt){cx + (q[i].x - cx) * k, cz + (q[i].z - cz) * k}; if (ci_in(P, s[i].x, s[i].z)) return 1; }
    if (ci_in(P, cx, cz)) return 1;
    for (int k = 0; k < P->nr; k++) for (int a = P->rs[k], n = P->rs[k + 1], i = a, j = n - 1; i < n; j = i++) { if (ci_in_ring(s, 4, P->p[i].x, P->p[i].z)) return 1; for (int e = 0; e < 4; e++) if (ci_cross(s[e], s[(e + 1) & 3], P->p[j], P->p[i], &t, &u)) return 1; }
    return 0;
}
static int ci_lot_ok(const CiPt *q, int own, double front) {
    double x0 = 1e18, x1 = -1e18, z0 = 1e18, z1 = -1e18, lo = 1e18, hi = -1e18; for (int i = 0; i < 4; i++) { x0 = wo_min(x0, q[i].x); x1 = wo_max(x1, q[i].x); z0 = wo_min(z0, q[i].z); z1 = wo_max(z1, q[i].z); const double h = ci_nat(q[i].x, q[i].z); lo = wo_min(lo, h); hi = wo_max(hi, h); }
    if (x0 < -g_cn.X / 2 + 0.6 || x1 > g_cn.X / 2 - 0.6 || z0 < -g_cn.Z / 2 + 0.6 || z1 > g_cn.Z / 2 - 0.6 || hi - lo > 7) return 0;
    for (int i = 0; i < g_ci_nkeep; i++) { const CiKeep *k = &g_ci_keep[i]; const double m = k->need; if (wo_max(k->a.x, k->b.x) < x0 - m || wo_min(k->a.x, k->b.x) > x1 + m || wo_max(k->a.z, k->b.z) < z0 - m || wo_min(k->a.z, k->b.z) > z1 + m) continue; if (ci_quad_seg(q, k->a, k->b) < (k->st == own ? front - 0.02 : m)) return 0; }
    for (int i = 0; i < g_cn.nbd; i++) if (ci_quad_poly(q, &g_cn.bd[i], x0, x1, z0, z1)) return 0;
    for (int i = 0; i < g_cn.nwa; i++) if (ci_quad_poly(q, &g_cn.wa[i].q, x0 - 3, x1 + 3, z0 - 3, z1 + 3)) return 0;
    for (int i = 0; i < g_cn.nld; i++) { const CiLand *l = &g_cn.ld[i]; if (l->built && !ci_is(l->q.t0, l->q.nt, "amenity", "*")) continue; if (ci_quad_poly(q, &l->q, x0, x1, z0, z1)) return 0; }
    return 1;
}
static void ci_put_tag(const char *k, const char *v) { const uint32_t a = ci_str(k, strlen(k)), b = ci_str(v, strlen(v)); *WO_PUSH(g_cm.tg, g_cm.ntg) = (CiTag){a, b}; }
static int ci_infill(void) {
    static const char *const T[4] = {"retail", "public", "church", "hotel"}; ci_pois(); g_ci_keep = NULL; g_ci_nkeep = 0; const int was = g_cn.nbd;
    char *live = wo_alloc((size_t)g_cn.nst + 1);      /* rua de cidade: residencial, ou perto de duas delas */
    for (int i = 0; i < g_cn.nst; i++) {
        CiSt *s = &g_cn.st[i]; const CiWay *w = &g_cm.wy[s->way]; const char *hw = ci_tag(w->t0, w->nt, "highway"); if (s->bridge || s->cls > CS_PED || s->cls == CS_SERVICE || s->cls == CS_TRACK || s->cls == CS_MOTOR || s->round || (hw && strstr(hw, "_link"))) continue;
        if (s->cls == CS_RES || s->cls == CS_LIVING) live[i] = 1; else { const CiV *m = ST_V(s, s->nv / 2); int near = 0; for (int j = 0; j < g_cn.nst && near < 2; j++) { const CiSt *o = &g_cn.st[j]; if (o->cls != CS_RES && o->cls != CS_LIVING) continue; for (int k = 0; k < o->nv; k++) if (hypot(ST_V(o, k)->x - m->x, ST_V(o, k)->z - m->z) < 95) { near++; break; } } live[i] = near >= 2; }
        if (live[i] && s->cls != CS_PED && s->mat != WM_DIRTROAD) for (int e = 0; e < 2; e++) if (s->sw[e] < 0.5) { s->sw[e] = wo_max(1.2, g_cs[s->cls].sw * 0.85); s->curb = 1; }
    }
    for (int i = 0; i < g_cn.nst; i++) { const CiSt *s = &g_cn.st[i]; for (int k = 0; k + 1 < s->nv; k++) *WO_PUSH(g_ci_keep, g_ci_nkeep) = (CiKeep){{ST_V(s, k)->x, ST_V(s, k)->z}, {ST_V(s, k + 1)->x, ST_V(s, k + 1)->z}, s->hw + (s->cls == CS_RAIL ? 5 : s->cls == CS_MOTOR ? 5 : wo_max(0.3, wo_max(s->sw[0], s->sw[1]) + 0.1)) + (s->bridge ? 2 : 0), i}; }
    for (int i = 0; i < g_cm.nwy; i++) { const CiWay *w = &g_cm.wy[i]; if (!ci_is(w->t0, w->nt, "waterway", "river|stream|canal|drain|ditch")) continue; int n; CiPt *p = ci_line(w, &n); const double m = ci_is(w->t0, w->nt, "waterway", "river|canal") ? 9 : 3.5; for (int k = 0; k + 1 < n; k++) if (ci_inbox(p[k].x, p[k].z, 60)) *WO_PUSH(g_ci_keep, g_ci_nkeep) = (CiKeep){p[k], p[k + 1], m, -1}; wo_free(p); }
    ci_blocks(); const int sky = g_csh.v != NULL;
    double lv[256]; int nl = 0; for (int i = 0; i < was && nl < 256; i++) { const double L = ci_len(ci_tag(g_cn.bd[i].t0, g_cn.bd[i].nt, "building:levels"), 0); if (L >= 1) lv[nl++] = L; } qsort(lv, (size_t)nl, sizeof *lv, ci_dcmp); const double tall = nl > 5 ? lv[nl / 2] : g_region->levels;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < g_cn.nst; i++) {      /* as ruas mais largas primeiro: a esquina e delas */
        const CiSt *s = &g_cn.st[i]; if (!live[i] || (s->cls <= CS_TERTIARY || s->cls == CS_PED) != !pass) continue;
        for (int sd = 0; sd < 2; sd++) {
            const double sg = sd ? 1 : -1, line = s->hw + s->sw[sd] + 0.16; int seen = 0, tot = 0, unit = 0; for (double a = 3; a < s->len; a += 4) { const CiPt p = ci_off(ci_along(s, a), sg * (line + 5)); if (!ci_inbox(p.x, p.z, 0)) continue; tot++; int on = 0; for (int k = 0; k < was && !on; k++) { const CiPoly *P = &g_cn.bd[k]; if (p.x > P->x0 - 6 && p.x < P->x1 + 6 && p.z > P->z0 - 6 && p.z < P->z1 + 6) on = ci_sdf(P, p.x, p.z) < 5; } seen += on; }
            if (!tot || (seen * 2 > tot && !sky)) { g_cp2.skipped += tot > 0; continue; }      /* este lado ja foi desenhado no mapa: o vao que sobra e vao mesmo */
            WoRng r = wo_rng(g_cn.seed ^ (uint64_t)(g_cm.wy[s->way].id * 2 + sd), 120); double at = 0.5, free0 = -1;
            while (at < s->len - 3) {
                int poi = -1; double pd = 1e18; { const CiAt c = ci_along(s, at + 4); const CiPt f = ci_off(c, sg * line); for (int k = 0; k < g_cp2.n; k++) if (!g_cp2.p[k].used && g_cp2.p[k].node >= 0) { const double dx = g_cp2.p[k].x - f.x, dz = g_cp2.p[k].z - f.z, al = dx * c.ux + dz * c.uz, ac = sg * (dz * c.ux - dx * c.uz); if (fabs(al) < 7 && ac > -4 && ac < 16 && fabs(al) < pd) { pd = fabs(al); poi = k; } } }
                const int busy = s->cls <= CS_TERTIARY || s->cls == CS_PED, pt = poi >= 0 ? g_cp2.p[poi].type : -1; const double c0 = wo_u(&r); double old, now; { const CiAt c = ci_along(s, at); const CiPt f = ci_off(c, sg * line); ci_age(f.x, f.z, &old, &now); } const int col = wo_chance(&r, old), apt = poi < 0 && tall > 3.4 && c0 < 0.6, shop = pt == 0 || (poi < 0 && !apt && c0 > (busy ? 0.5 : 0.93));
                double w = pt == 2 ? wo_r(&r, 11, 15) : pt == 1 || pt == 3 ? wo_r(&r, 12, 20) : apt ? wo_r(&r, 13, 20) : col ? wo_r(&r, g_region->w0 * 1.3, g_region->w1 * 1.25) : shop ? wo_r(&r, 6.5, 12) : wo_r(&r, g_region->w0, g_region->w1); double dep = pt >= 1 ? wo_r(&r, 14, 20) : apt ? wo_r(&r, 14, 18) : col ? wo_r(&r, 8, 10.5) : wo_r(&r, g_region->d0, g_region->d1); if (dep < w && !shop && !apt) dep = wo_max(dep, w * 0.8);
                const double back = !shop && poi < 0 && !col && !busy && wo_chance(&r, 0.16) ? wo_r(&r, 2.6, 4) : 0; int done = 0;
                for (int tr = 0; tr < 9 && !done; tr++) {
                    static const double wk[3] = {1, 0.75, 0.55}, dk[3] = {1, 0.75, 0.5}; const double W = wo_max(4.4, w * wk[tr / 3]), D = wo_max(5, dep * dk[tr % 3]); if (at + W > s->len) continue;
                    const CiPt a = ci_off(ci_along(s, at), sg * line), b = ci_off(ci_along(s, at + W), sg * line); const double L = hypot(b.x - a.x, b.z - a.z); if (L < 4) continue; const double ux = (b.x - a.x) / L, uz = (b.z - a.z) / L, nx = -uz * sg, nz = ux * sg;
                    for (double o = back; o < back + 1.1 && !done; o += 0.12) {
                        const CiPt q[4] = {{a.x + nx * o, a.z + nz * o}, {b.x + nx * o, b.z + nz * o}, {b.x + nx * (o + D), b.z + nz * (o + D)}, {a.x + nx * (o + D), a.z + nz * (o + D)}}; if (!ci_lot_ok(q, i, line)) { if (tr % 3 == 2 && o - back < 0.9) continue; if (o - back > 0.3) break; continue; }
                        double sh = 0; const double on = sky ? ci_hi_quad(q, &sh) : -1; if (on >= 0 && on < 0.5) { if (tr % 3 == 2) continue; break; }      /* visto do alto, o lote esta vazio */
                        const int t0 = g_cm.ntg; char num[24]; const int levels = on >= 0 ? (int)wo_clamp(floor((sh - (col ? 1.2 : 0.6)) / 3 + 0.5), 1, 40) : pt == 2 ? 1 : pt == 1 ? 2 : apt ? (int)wo_clamp(tall + wo_i(&r, -1, 3), 3, 24) : tall > 1.9 ? (int)wo_clamp(floor(tall + wo_r(&r, -0.6, 1)), 1, 6) : col ? (wo_chance(&r, 0.3) ? 2 : 1) : busy ? (wo_chance(&r, 0.6) ? 2 : wo_i(&r, 1, 3)) : wo_chance(&r, tall - 1) ? 2 : 1;
                        ci_put_tag("building", poi >= 0 ? T[pt] : (on >= 0 ? levels > 3 : apt) ? "apartments" : shop ? "retail" : "house"); snprintf(num, sizeof num, "%d", levels); ci_put_tag("building:levels", num); if (on >= 0) ci_put_tag("katana:sky", "1"); if (col && poi < 1 && levels < 4) ci_put_tag("katana:look", "colonial"); if (poi >= 0) { ci_put_tag("name", g_cp2.p[poi].name); g_cp2.p[poi].used = 1; }
                        snprintf(num, sizeof num, "%d", (int)(at + W / 2) / 2 * 2 + sd + 10); ci_put_tag("addr:housenumber", num); CiRing R = {0}; CiPt *cp = wo_alloc(4 * sizeof *cp); memcpy(cp, q, sizeof q); R.p = cp; R.n = 4; const int n0 = g_cn.nbd; ci_poly_add(&g_cn.bd, &g_cn.nbd, &R, 1, -(int64_t)(++g_cp2.made), 0, t0, g_cm.ntg - t0); if (g_cn.nbd == n0) { g_cp2.made--; break; }
                        if (free0 >= 0 && at - free0 > 0.6) { const CiPt g0 = ci_off(ci_along(s, free0), sg * line); *WO_PUSH(g_cp2.gap, g_cp2.ngap) = (CiSg){.x0 = g0.x, .z0 = g0.z, .x1 = a.x, .z1 = a.z, .st = i, .hw = line, .cut = sd, .y0 = free0, .y1 = at}; }
                        free0 = -1; done = 1; unit++; at += W; }
                }
                if (!done) { if (free0 < 0 && unit) free0 = at; at += 0.6; }
            }
        }
    }
    wo_free(live); return g_cn.nbd > was;
}
/* muro no alinhamento onde sobrou vao entre duas construcoes supostas */
static void ci_gap_walls(void) {
    for (int i = 0; i < g_cp2.ngap; i++) { const CiSg *g = &g_cp2.gap[i]; const CiSt *s = &g_cn.st[g->st]; if (g->y1 - g->y0 > 14) continue; WoRng r = wo_rng(g_cn.seed, 130 + (uint64_t)i); const double h = wo_r(&r, 2, 2.6); const int mat = wo_chance(&r, 0.4) ? WM_BLOCK : wo_chance(&r, 0.5) ? WM_CONCRETE : g_wo_paint[wo_i(&r, 0, 6)]; CiPt a = {g->x0, g->z0}; for (double q = g->y0; q < g->y1 - 1e-6;) { q = wo_min(g->y1, q + 2); const CiPt b = ci_off(ci_along(s, q), (g->cut ? 1 : -1) * g->hw); ci_barrier(a, b, CF_WALL, h, mat); a = b; } g_cu.gw++; }
}
/* nome do ponto de comercio na construcao do mapa que nao tem nome */
static void ci_names(void) {
    for (int i = 0; i < g_cp2.n; i++) { CiPoi *p = &g_cp2.p[i]; if (p->used) continue; int who; const double d = ci_edge(p->x, p->z, &who); if (who < 0 || d > 7) continue; for (int k = 0; k < g_cb.n; k++) { CiB *b = &g_cb.b[k]; if (b->bd != who || b->part || b->name) continue; b->name = p->name; if (p->type == 0 && (b->kind == CB_HOUSE || b->kind == CB_APT) && b->q->id >= 0) b->kind = b->kind == CB_HOUSE ? CB_SHOP : CB_APT; p->used = 1; break; } }
}
/* destinos com nome: pracas e servicos primeiro, depois ruas e comercio; no chao, onde se fica de pe */
static void ci_put_str(WoStr *s, const char *v);
static void ci_spots(WoStr *o, double low) {
    typedef struct { const char *n; double x, z; int rank; } Sp; Sp *s = NULL; int n = 0;
    for (int i = 0; i < g_cn.nld; i++) { const CiPoly *q = &g_cn.ld[i].q; const char *nm = ci_tag(q->t0, q->nt, "name"); if (nm && ci_inbox((q->x0 + q->x1) / 2, (q->z0 + q->z1) / 2, 0)) *WO_PUSH(s, n) = (Sp){nm, (q->x0 + q->x1) / 2, (q->z0 + q->z1) / 2, 0}; }
    for (int i = 0; i < g_cb.n; i++) { const CiB *b = &g_cb.b[i]; if (b->name && b->front >= 0) { const CiPt u = b->q->p[b->front], v = b->q->p[(b->front + 1) % b->q->rs[1]]; const double L = hypot(v.x - u.x, v.z - u.z); *WO_PUSH(s, n) = (Sp){b->name, (u.x + v.x) / 2 + (v.z - u.z) / L * 1.2, (u.z + v.z) / 2 - (v.x - u.x) / L * 1.2, b->kind == CB_CHURCH || b->kind == CB_CIVIC ? 1 : 3}; } }
    for (int i = 0; i < g_cp2.n; i++) *WO_PUSH(s, n) = (Sp){g_cp2.p[i].name, g_cp2.p[i].x, g_cp2.p[i].z, g_cp2.p[i].type == 1 || g_cp2.p[i].type == 2 ? 1 : 3};
    for (int i = 0; i < g_cn.nst; i++) { const CiSt *t = &g_cn.st[i]; if (!t->name || t->bridge) continue; for (int k = 0; k < 9; k++) { const double f = 0.5 + (k & 1 ? 1 : -1) * (k + 1) / 2 * 0.11; const CiPt p = ci_off(ci_along(t, t->len * f), t->hw + 0.9); if (ci_inbox(p.x, p.z, -1)) { *WO_PUSH(s, n) = (Sp){t->name, p.x, p.z, 2}; break; } } }
    wo_sf(o, "\"spots\":{"); int out = 0; for (int rk = 0; rk < 4; rk++) for (int i = 0; i < n && out < 240; i++) {
        if (s[i].rank != rk) continue;
        int dup = 0; for (int k = 0; k < n && !dup; k++) dup = k != i && s[k].rank < 0 && !strcmp(s[k].n, s[i].n);
        if (dup) continue;
        for (int k = 0; k < 500; k++) { const double d = 0.45 * sqrt(k), x = s[i].x + d * cos(k * 2.399963), z = s[i].z + d * sin(k * 2.399963); if (!ci_inbox(x, z, -1.5) || ci_f(g_cgr.fr, x, z) < 0.35 || ci_edge(x, z, NULL) < 0.4 || ci_f(g_cgr.fw, x, z) < 1 || !ci_free(x, z, 0.35)) continue; if (out++) wo_sf(o, ","); ci_put_str(o, s[i].n); wo_sf(o, ":[%.2f,%.2f,%.2f]", x, ci_top(x, z) - low, z); s[i].rank = -1; break; }
    }
    wo_sf(o, "},"); wo_free(s);
}
