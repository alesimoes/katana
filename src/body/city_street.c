/* ---------- body/city_street.c: o que ha na rua ----------
 * Primeiro o que o mapa marca (postes, arvores, muros, portoes, sinais, bancos, pontos). Depois, com fill, o que ele costuma omitir: poste e fio a cada
 * quadra, placa de esquina, muro de frente e portao, arvore de calcada; sempre fora da pista, da travessia e das construcoes. Tudo e contado a parte. */
static struct { int lamps, poles, trees, signs, walls, gates, gl, gp, gt, gw, gg, signals, steps; float *occ; int nocc; long left; int fill; double veg, cars; int lod; int yellow, lefty; } g_cu;      /* g*: supostos; occ: x z r do que ja foi posto */
static int ci_free(double x, double z, double r) {      /* cabe um objeto de raio r aqui? */
    if (!ci_inbox(x, z, -r - 0.1) || ci_edge(x, z, NULL) < r || ci_f(g_cgr.fw, x, z) < 0.4) return 0;
    for (int i = 0; i < g_cu.nocc; i += 3) { const float *o = g_cu.occ + i; if (fabs(o[0] - x) < o[2] + r && hypot(o[0] - x, o[1] - z) < o[2] + r) return 0; }
    return 1;
}
static void ci_take(double x, double z, double r) { *WO_PUSH(g_cu.occ, g_cu.nocc) = (float)x; *WO_PUSH(g_cu.occ, g_cu.nocc) = (float)z; *WO_PUSH(g_cu.occ, g_cu.nocc) = (float)r; }
static int ci_offroad(double x, double z, double r) { return ci_f(g_cgr.fr, x, z) > r && ci_f(g_cgr.fp, x, z) > r; }
static int ci_atcross(double x, double z, double r) { for (int i = 0; i < g_cgr.ncr; i++) { const CiCr *c = &g_cgr.cr[i]; const double dx = x - c->x, dz = z - c->z, u = fabs(dx * c->ux + dz * c->uz), v = fabs(dx * c->uz - dz * c->ux); if (u < 2 + r && v < c->hw + 4) return 1; } return 0; }
static double ci_lowest(double x, double z, double r) { double y = ci_top(x, z); for (int k = 0; k < 4; k++) y = wo_min(y, ci_top(wo_clamp(x + (k & 1 ? r : -r), -g_cn.X / 2, g_cn.X / 2), wo_clamp(z + (k & 2 ? r : -r), -g_cn.Z / 2, g_cn.Z / 2))); return y; }
static double ci_toroad(double x, double z, int *st) {      /* giro que olha para a rua mais perto */
    double bd = 1e18, yaw = 0; if (st) *st = -1; CI_NEAR(&g_cn.sb, x, z, k) { const CiSg *s = &g_cn.sg[k]; if (g_cs[g_cn.st[s->st].cls].path) continue; double t; const double d = ci_seg2(x, z, (CiPt){s->x0, s->z0}, (CiPt){s->x1, s->z1}, &t); if (d < bd) { bd = d; yaw = atan2(wo_lerp(s->x0, s->x1, t) - x, wo_lerp(s->z0, s->z1, t) - z); if (st) *st = s->st; } } return yaw;
}
/* anda pela rua: ponto, sentido e distancia andada. side: deslocamento para a direita do sentido */
typedef struct { double x, z, ux, uz, s; } CiAt;
static CiAt ci_along(const CiSt *s, double at) { double a = 0; for (int k = 0; k + 1 < s->nv; k++) { const CiV *p = ST_V(s, k), *q = ST_V(s, k + 1); const double l = hypot(q->x - p->x, q->z - p->z); if (a + l >= at || k + 2 == s->nv) { const double t = l > 0 ? wo_clamp((at - a) / l, 0, 1) : 0; return (CiAt){wo_lerp(p->x, q->x, t), wo_lerp(p->z, q->z, t), (q->x - p->x) / wo_max(l, 1e-9), (q->z - p->z) / wo_max(l, 1e-9), at}; } a += l; } return (CiAt){0, 0, 1, 0, 0}; }
static CiPt ci_off(CiAt a, double right) { return (CiPt){a.x - a.uz * right, a.z + a.ux * right}; }

/* ---- pintura: faixas de 1 m que seguem o relevo ---- */
static void ci_paint(const CiSt *s, double s0, double s1, double v0, double v1, int mat) {      /* de s0 a s1 ao longo, de v0 a v1 para a direita */
    const int n = (int)wo_max(1, ceil((s1 - s0) / 1.0)), nv = (int)wo_max(1, ceil((v1 - v0) / 1.0)); CiAt a = ci_along(s, s0); const double up = 0.014; const int br = s->bridge;
    for (int i = 0; i < n; i++) {
        const CiAt b = ci_along(s, wo_lerp(s0, s1, (double)(i + 1) / n));
        for (int j = 0; j < nv; j++) {
            const double va = wo_lerp(v0, v1, (double)j / nv), vb = wo_lerp(v0, v1, (double)(j + 1) / nv); const CiPt p[4] = {ci_off(a, va), ci_off(a, vb), ci_off(b, vb), ci_off(b, va)}; WoV q[4]; int in = 1;
            for (int k = 0; k < 4; k++) { in &= ci_inbox(p[k].x, p[k].z, 0) && (br || ci_f(g_cgr.fr, p[k].x, p[k].z) < 0.02); q[k] = wo_v(p[k].x, br ? 0 : wo_h(p[k].x, p[k].z) + up, p[k].z); }
            if (br) { double ya = 0, acc = 0; for (int e = 0; e < 2; e++) { const double at = e ? wo_lerp(s0, s1, (double)(i + 1) / n) : wo_lerp(s0, s1, (double)i / n); acc = 0; for (int k = 0; k + 1 < s->nv; k++) { const CiV *u = ST_V(s, k), *w = ST_V(s, k + 1); const double l = hypot(w->x - u->x, w->z - u->z); ya = w->y; if (acc + l >= at) { ya = wo_lerp(u->y, w->y, l > 0 ? (at - acc) / l : 0); break; } acc += l; } q[e ? 2 : 0].y = q[e ? 3 : 1].y = ya + 0.02 + up; } }
            if (in) ci_quad(ci_mesh("marks", mat, 0, 0, p[0].x, p[0].z), q[0], q[1], q[2], q[3], NULL);
        }
        a = b;
    }
}
static void ci_patch_road(const CiSt *s, double at, double len, double v, double hw, double k) {      /* asfalto refeito, mais escuro */
    const double c[3] = {k * 0.09, k * 0.09, k * 0.094}; for (double a = at; a < at + len - 0.05 && a < s->len - 1; a += 0.5) { const double b = wo_min(at + len, a + 0.5); const CiAt A = ci_along(s, a), Z = ci_along(s, b); const CiPt p[4] = {ci_off(A, v - hw), ci_off(A, v + hw), ci_off(Z, v + hw), ci_off(Z, v - hw)}; WoV q[4]; int in = 1; for (int i = 0; i < 4; i++) { in &= ci_inbox(p[i].x, p[i].z, -0.2) && ci_f(g_cgr.fr, p[i].x, p[i].z) < -0.4; q[i] = wo_v(p[i].x, wo_h(p[i].x, p[i].z) + 0.007, p[i].z); } if (in) ci_quad(ci_mesh("patches", WM_WHITE, 1, 0, p[0].x, p[0].z), q[0], q[1], q[2], q[3], c); }
}
static void ci_marks(void) {
    char *cut = wo_alloc((size_t)g_cn.nv + 1); for (int i = 0; i < g_cn.nst; i++) { const CiSt *s = &g_cn.st[i]; if (g_cs[s->cls].path || s->cls == CS_SERVICE) continue; for (int k = 0; k < s->nv; k++) { const int v = g_cn.vi[s->v0 + k]; cut[v] = (char)(cut[v] + (k && k + 1 < s->nv ? 2 : 1) > 100 ? 100 : cut[v] + (k && k + 1 < s->nv ? 2 : 1)); } }
    const int mid = g_cu.yellow ? WM_OCHRE : WM_PAINT;
    for (int i = 0; i < g_cn.nst; i++) {
        const CiSt *s = &g_cn.st[i]; if (g_cs[s->cls].path || s->cls >= CS_LIVING || s->mat != WM_ASPHALT || s->hw < 2.6 || s->round) continue;
        double *at = NULL, acc = 0; int n = 0; *WO_PUSH(at, n) = cut[g_cn.vi[s->v0]] > 2 ? 0 : -9; for (int k = 1; k + 1 < s->nv; k++) { acc += hypot(ST_V(s, k)->x - ST_V(s, k - 1)->x, ST_V(s, k)->z - ST_V(s, k - 1)->z); if (cut[g_cn.vi[s->v0 + k]] > 2) *WO_PUSH(at, n) = acc; } *WO_PUSH(at, n) = cut[g_cn.vi[s->v0 + s->nv - 1]] > 2 ? s->len : s->len + 9;
        for (int k = 0; k + 1 < n; k++) {      /* entre um cruzamento e outro, a 9 m deles */
            const double a = wo_max(0, at[k] + 9), b = wo_min(s->len, at[k + 1] - 9); if (b - a < 3) continue;
            if (!s->oneway) { if (s->cls <= CS_SECONDARY) { ci_paint(s, a, b, -0.17, -0.07, mid); ci_paint(s, a, b, 0.07, 0.17, mid); } else if (s->hw >= 3) for (double q = a; q + 2 <= b; q += 5) ci_paint(s, q, q + 2, -0.05, 0.05, mid); }
            const int per = s->oneway ? s->lanes : s->lanes / 2; const double W = (s->oneway ? 2 * s->hw : s->hw) / wo_max(1, per); if (per > 1 && W > 2.4) for (int l = 1; l < per; l++) for (int e = 0; e < (s->oneway ? 1 : 2); e++) { const double v = s->oneway ? -s->hw + l * W : (e ? 1 : -1) * l * W; for (double q = a; q + 2 <= b; q += 6) ci_paint(s, q, q + 2, v - 0.05, v + 0.05, WM_PAINT); }
            if (s->cls <= CS_SECONDARY) { ci_paint(s, a, b, -s->hw + 0.25, -s->hw + 0.35, WM_PAINT); ci_paint(s, a, b, s->hw - 0.35, s->hw - 0.25, WM_PAINT); }
        }
        wo_free(at);
    }
    for (int i = 0; i < g_cgr.ncr; i++) {      /* faixa de pedestre e linha de retencao */
        const CiCr *c = &g_cgr.cr[i]; if (!c->paint) continue;
        const CiSt *s = &g_cn.st[c->st]; double acc = 0, at = -1, bd = 1e18; for (int k = 0; k + 1 < s->nv; k++) { const CiV *a = ST_V(s, k), *b = ST_V(s, k + 1); double t; const double l = hypot(b->x - a->x, b->z - a->z), d = ci_seg2(c->x, c->z, (CiPt){a->x, a->z}, (CiPt){b->x, b->z}, &t); if (d < bd) { bd = d; at = acc + t * l; } acc += l; }
        for (double v = -s->hw + 0.25; v + 0.4 <= s->hw - 0.1; v += 0.8) ci_paint(s, wo_max(0, at - 1.5), wo_min(s->len, at + 1.5), v, v + 0.4, WM_PAINT);
        for (int e = -1; e <= 1; e += 2) { const double q = at + e * 3.2; if (q < 1 || q > s->len - 1 || (s->oneway && e == s->oneway)) continue; const double r = g_cu.lefty ? -1 : 1, v = s->oneway ? 0 : -e * r; ci_paint(s, q - 0.15, q + 0.15, s->oneway ? -s->hw + 0.2 : wo_min(0.2 * v, v * (s->hw - 0.2)), s->oneway ? s->hw - 0.2 : wo_max(0.2 * v, v * (s->hw - 0.2)), WM_PAINT); }
    }
    wo_free(cut);
    for (int i = 0; i < g_cn.nst && g_cu.lod; i++) {      /* remendos, trincas seladas e tampas de rede */
        const CiSt *s = &g_cn.st[i]; if (g_cs[s->cls].path || s->mat != WM_ASPHALT || s->bridge || s->len < 12) continue; WoRng r = wo_rng(g_cn.seed ^ (uint64_t)g_cm.wy[s->way].id, 150);
        for (double at = 4; at < s->len - 4; at += wo_r(&r, 5, 15)) { const double k = wo_u(&r), v = wo_r(&r, -0.8, 0.8) * s->hw; if (k < 0.45) ci_patch_road(s, at, wo_r(&r, 0.5, 2.4), v, wo_r(&r, 0.4, 1.1), wo_r(&r, 0.55, 0.8)); else if (k < 0.62) ci_patch_road(s, at, wo_r(&r, 5, 11), v, 0.3, 0.62); else if (k < 0.85) ci_patch_road(s, at, wo_r(&r, 1, 4), v, 0.02, 0.4);
            else { const CiPt p = ci_off(ci_along(s, at), v * 0.6); if (ci_inbox(p.x, p.z, -1) && ci_f(g_cgr.fr, p.x, p.z) < -0.6) { const WoV n = ci_nrm(p.x, p.z); wo_entity(); const WoV c = wo_v(p.x, wo_h(p.x, p.z), p.z); WoPart *q = wo_beam(WP_CYL, wo_add(c, wo_mul(n, -0.04)), wo_add(c, wo_mul(n, 0.012)), 0.31, 0, WM_GREY, WF_DECAL); q->seg = 32; q = wo_beam(WP_CYL, wo_add(c, wo_mul(n, -0.04)), wo_add(c, wo_mul(n, 0.016)), 0.27, 0, WM_RUST, WF_DECAL); q->seg = 32; } } }
    }
}

/* ---- postes, luz e fios ---- */
static void ci_pole(double x, double z, double yaw, int lamp) {      /* poste de concreto com cruzeta; yaw olha para a rua */
    const WoF o = wo_enter(x, ci_lowest(x, z, 0.15), z, yaw); wu_pole(8.4); wo_b(-0.05, 0.05, 7.05, 7.13, -0.45, 0.45, WM_WOOD, WO_S);
    for (int k = 0; k < 3; k++) wo_cyl(0, -0.6 + 0.6 * k, 7.82, 7.95, 0.045, 0.8, 8, WM_CERAMIC, WF_DECAL);
    if (lamp) { wo_beam(WP_CYL, wo_v(0, 6.3, 0.08), wo_v(0, 6.9, 1.5), 0.028, 0, WM_METAL, WO_S); wo_b(-0.12, 0.12, 6.86, 6.95, 1.4, 1.95, WM_METAL, WO_S); wo_b(-0.09, 0.09, 6.845, 6.86, 1.5, 1.9, WM_LAMP, WF_DECAL)->faces = WQ_NY; }
    if (wo_mix((uint64_t)(x * 10) * 31 + (uint64_t)(z * 10)) % 7 == 0) { wo_cyl(0.32, 0, 6.0, 6.95, 0.24, 1, 14, WM_GREY, WO_S); wo_b(0.05, 0.3, 6.3, 6.4, -0.04, 0.04, WM_METAL, WO_S); wo_b(0.05, 0.3, 6.7, 6.8, -0.04, 0.04, WM_METAL, WO_S); }      /* transformador */
    wo_leave(o); ci_take(x, z, 0.35);
}
static void ci_wires(CiPt a, double ya, CiPt b, double yb, double wa, double wb) {      /* tres fios na cruzeta e dois mais baixos; wa wb: giros dos postes */
    const double L = hypot(a.x - b.x, a.z - b.z); if (L > 70 || L < 2) return; const int n = g_cu.lod ? 14 : 4; wo_entity(); const double flip = cos(wa - wb) < 0 ? -1 : 1;
    for (int k = 0; k < 8; k++) { const double h = k < 3 ? 7.95 : k < 5 ? 7.05 - 0.28 * (k - 3) : 5.95 - 0.16 * (k - 5), o = k < 3 ? -0.6 + 0.6 * k : 0.12; wu_wire(wo_v(a.x + sin(wa) * o, ya + h, a.z + cos(wa) * o), wo_v(b.x + sin(wb) * o * flip, yb + h, b.z + cos(wb) * o * flip), L * 0.014 + (k > 4 ? 0.2 + 0.06 * k : k > 2 ? 0.12 : 0), n); }
}
static void ci_drop(CiPt p, double y, const CiB *b) {      /* ramal do poste ate a fachada */
    if (b->front < 0) return; const CiPt u = b->q->p[b->front], v = b->q->p[(b->front + 1) % b->q->rs[1]]; const double t = wo_clamp(((p.x - u.x) * (v.x - u.x) + (p.z - u.z) * (v.z - u.z)) / (pow(v.x - u.x, 2) + pow(v.z - u.z, 2)), 0.1, 0.9), x = wo_lerp(u.x, v.x, t), z = wo_lerp(u.z, v.z, t);
    if (hypot(x - p.x, z - p.z) > 26) return; wu_wire(wo_v(p.x, y + 6.95, p.z), wo_v(x, b->floor + wo_min(b->wall - 0.15, 5.6), z), 0.35, 5);
}
static void ci_power(void) {
    int *used = wo_alloc((size_t)(g_cm.nnd + 1) * sizeof *used);
    for (int i = 0; i < g_cn.npow; i++) {      /* linhas do mapa */
        const CiWay *w = &g_cm.wy[g_cn.pow[i]]; int n; CiPt *p = ci_line(w, &n); double *yw = wo_alloc((size_t)n * sizeof *yw); const int big = ci_is(w->t0, w->nt, "power", "line");
        for (int k = 0; k < n; k++) { const CiPt a = p[k ? k - 1 : 0], b = p[k + 1 < n ? k + 1 : k]; yw[k] = atan2(b.z - a.z, -(b.x - a.x)); if (cos(ci_toroad(p[k].x, p[k].z, NULL) - yw[k]) < 0) yw[k] += 3.14159265358979; }
        for (int k = 0; k < n; k++) {
            const int in = ci_inbox(p[k].x, p[k].z, -1); const int64_t nd = g_cm.ref[w->r0 + k]; if (!in) continue;
            const double y = ci_lowest(p[k].x, p[k].z, 0.15);
            if (!used[nd]) { used[nd] = 1; g_cu.poles++;
                if (big) { const WoF o = wo_enter(p[k].x, y - 0.3, p[k].z, yw[k]); wo_entity(); for (int s = 0; s < 4; s++) wo_beam(WP_BOX, wo_v(s & 1 ? 1.8 : -1.8, 0, s & 2 ? 1.8 : -1.8), wo_v(s & 1 ? 0.35 : -0.35, 20, s & 2 ? 0.35 : -0.35), 0.08, 0.08, WM_ZINC, WO_S); for (int q = 0; q < 6; q++) for (int s = 0; s < 4; s++) { const double r0 = 1.8 - 1.45 * q / 6, r1 = 1.8 - 1.45 * (q + 1) / 6, h0 = 20.0 * q / 6, h1 = 20.0 * (q + 1) / 6; const int ax = s & 1, sg = s & 2 ? 1 : -1; wo_beam(WP_BOX, ax ? wo_v(sg * r0, h0, -r0) : wo_v(-r0, h0, sg * r0), ax ? wo_v(sg * r1, h1, r1) : wo_v(r1, h1, sg * r1), 0.04, 0.04, WM_ZINC, WO_S); } for (int q = 0; q < 2; q++) wo_b(-0.1, 0.1, 15.5 + q * 4, 15.7 + q * 4, -4, 4, WM_ZINC, WO_S); wo_leave(o); ci_take(p[k].x, p[k].z, 2.2); }
                else ci_pole(p[k].x, p[k].z, yw[k], ci_offroad(p[k].x, p[k].z, 0.1)); }
            if (k + 1 < n && ci_inbox(p[k + 1].x, p[k + 1].z, -1)) { const double y1 = ci_lowest(p[k + 1].x, p[k + 1].z, 0.15); if (!big) ci_wires(p[k], y, p[k + 1], y1, yw[k], yw[k + 1]); else for (int q = 0; q < 6; q++) { const double o = q % 3 * 3.7 - 3.7, h = q < 3 ? 15.2 : 19.2; wu_wire(wo_v(p[k].x + sin(yw[k]) * o, y + h, p[k].z + cos(yw[k]) * o), wo_v(p[k + 1].x + sin(yw[k + 1]) * o, y1 + h, p[k + 1].z + cos(yw[k + 1]) * o), hypot(p[k].x - p[k + 1].x, p[k].z - p[k + 1].z) * 0.02, 8); } }
        }
        wo_free(p); wo_free(yw);
    }
    for (int i = 0; i < g_cm.nnd; i++) {      /* postes de luz soltos do mapa */
        const CiNode *n = &g_cm.nd[i]; if (!n->nt || used[i] || !(ci_is(n->t0, n->nt, "highway", "street_lamp") || ci_is(n->t0, n->nt, "power", "pole"))) continue;
        double x, z; ci_to_m(n->lat, n->lon, &x, &z); if (!ci_inbox(x, z, -1)) continue;
        if (ci_is(n->t0, n->nt, "power", "pole")) { ci_pole(x, z, ci_toroad(x, z, NULL), 1); g_cu.poles++; continue; }
        const WoF o = wo_enter(x, ci_lowest(x, z, 0.1), z, ci_toroad(x, z, NULL)); wu_lamp(wo_clamp(ci_len(ci_tag(n->t0, n->nt, "height"), 6), 3, 14), 1); wo_leave(o); ci_take(x, z, 0.3); g_cu.lamps++;
    }
    wo_free(used); if (!g_cu.fill || (!g_region->wires && g_cu.lamps > 3)) return;
    const int known = g_cu.nocc; 
    for (int i = 0; i < g_cn.nst; i++) {      /* supostos: ruas com calcada que nao tem poste do mapa por perto */
        const CiSt *s = &g_cn.st[i]; if (g_cs[s->cls].path || s->bridge || !s->curb || s->cls > CS_LIVING || s->len < 25) continue;
        const int sd = s->sw[1] >= s->sw[0] && s->sw[1] > 0.5 ? 1 : 0; if (s->sw[sd] < 0.5) continue;
        const int n = (int)(s->len / 31) + 1; const double step = s->len / n; CiPt last = {0}; double ly = 0, lw = 0; int have = 0;
        for (int k = 0; k < n; k++) {
            int ok = 0; for (int tr = 0; tr < 9 && !ok; tr++) {
                const CiAt a = ci_along(s, (k + 0.5) * step + (tr + 1) / 2 * (tr & 1 ? 2.2 : -2.2)); const CiPt p = ci_off(a, (sd ? 1 : -1) * (s->hw + 0.42)); if (!ci_offroad(p.x, p.z, 0.28) || ci_atcross(p.x, p.z, 0.4) || !ci_free(p.x, p.z, 0.45)) continue;
                int near = 0; for (int q = 0; q < known && !near; q += 3) near = hypot(g_cu.occ[q] - p.x, g_cu.occ[q + 1] - p.z) < 24;
                if (near) { have = 0; break; }
                const double yaw = atan2(a.x - p.x, a.z - p.z), y = ci_lowest(p.x, p.z, 0.15); ci_pole(p.x, p.z, yaw, 1); g_cu.gp++; ok = 1;
                if (have) ci_wires(last, ly, p, y, lw, yaw);
                for (int q = 0, d = 0; q < g_cb.n && d < 3; q++) { const CiB *b = &g_cb.b[q]; if (b->part || b->kind > CB_SHOP || hypot(b->cx - p.x, b->cz - p.z) > 24 || b->street != i) continue; ci_drop(p, y, b); d++; }
                last = p; ly = y; lw = yaw; have = 1;
            }
        }
    }
}

/* ---- placas ---- */
static void ci_plate(WoF f, double y, const char *name, double x, double z) {      /* placa azul com o nome da rua dos dois lados; a face do f e +Z */
    const double h = 0.1, w = wo_clamp(ci_text_width(name, h) + 0.12, 0.45, 1.3); const WoF was = g_sc.f; g_sc.f = f; wo_b(0.02, 0.02 + w, y, y + 0.24, -0.012, 0.012, WM_BLUEW, WO_S); g_sc.f = was;
    ci_sign_text(name, f, 0.02 + w / 2, y + 0.07, 0.0135, h, w - 0.06, WM_WHITE, x, z); const WoF b = wo_frame(f, 0, 0, 0, 3.14159265358979); ci_sign_text(name, b, -0.02 - w / 2, y + 0.07, 0.0135, h, w - 0.06, WM_WHITE, x, z);
}
static void ci_corner_signs(void) {
    CiPt *done = NULL; int nd = 0;
    for (int i = 0; i < g_cn.nst; i++) for (int e = 0; e < 1 || e < g_cn.st[i].nv; e++) {
        const CiSt *s = &g_cn.st[i]; if (!s->name || g_cs[s->cls].path || s->bridge) break;
        const int vi = g_cn.vi[s->v0 + e]; const CiV *v = &g_cn.v[vi]; if (v->deg < 2 || v->node < 0 || !ci_inbox(v->x, v->z, -6)) continue;
        const CiSt *o = NULL; int oe = 0; for (int j = 0; j < g_cn.nst && !o; j++) { const CiSt *q = &g_cn.st[j]; if (j == i || !q->name || g_cs[q->cls].path || q->bridge || !strcmp(q->name, s->name)) continue; for (int k = 0; k < q->nv; k++) if (g_cn.vi[q->v0 + k] == vi) { o = q; oe = k; break; } }
        if (!o) continue;
        int dup = 0; for (int k = 0; k < nd; k++) dup |= hypot(done[k].x - v->x, done[k].z - v->z) < 14; if (dup) continue;
        *WO_PUSH(done, nd) = (CiPt){v->x, v->z}; const CiV *a = ST_V(s, e ? e - 1 : 0), *b = ST_V(s, e + 1 < s->nv ? e + 1 : e), *c = ST_V(o, oe ? oe - 1 : 0), *d = ST_V(o, oe + 1 < o->nv ? oe + 1 : oe); int ok = 0;
        for (double r = 4; r < 15 && !ok; r += 0.5) for (int k = 0; k < 24 && !ok; k++) {      /* o ponto livre de calcada mais perto da esquina */
            const double an = 6.2831853 * (k + 0.5) / 24, x = v->x + cos(an) * r, z = v->z + sin(an) * r; if (!ci_inbox(x, z, -1)) continue;
            const double fr = ci_f(g_cgr.fr, x, z); if (fr < 0.4 || fr > 1.1 || !ci_free(x, z, 0.3) || ci_atcross(x, z, 0)) continue;
            const WoF f = wo_enter(x, ci_lowest(x, z, 0.1), z, 0); wo_entity(); wo_cyl(0, 0, -0.2, 2.95, 0.03, 1, 10, WM_METAL, WO_S); wo_leave(f); ok = 1; g_cu.signs++; ci_take(x, z, 0.25);
            const double y0 = ci_lowest(x, z, 0.1), yb = atan2(d->z - c->z, d->x - c->x), ya = atan2(b->z - a->z, b->x - a->x); ci_plate(wo_frame(g_wo_id, x, y0, z, -ya), 2.65, s->name, x, z); ci_plate(wo_frame(g_wo_id, x, y0, z, -yb), 2.38, o->name, x, z);
        }
    }
    wo_free(done);
}
static void ci_node_things(void) {      /* sinais, pare, pontos, bancos, lixeiras, hidrantes, arvores, balizadores: os pontos do mapa */
    for (int i = 0; i < g_cm.nnd; i++) {
        const CiNode *n = &g_cm.nd[i]; if (!n->nt) continue;
        double x, z; const double qx = (n->lon - g_cp.lon0) * CI_RAD * g_cp.k * g_cn.cosr, qz = -(n->lat - g_cp.lat0) * CI_RAD * g_cp.k; if (fabs(qx) > g_cn.X / 2 + 30 || fabs(qz) > g_cn.Z / 2 + 30) continue;
        ci_to_m(n->lat, n->lon, &x, &z); if (!ci_inbox(x, z, -1.5)) continue;
#define IS(k, v) ci_is(n->t0, n->nt, k, v)
        WoRng r = wo_rng(g_cn.seed ^ (uint64_t)n->id, 80); int st; const double yaw = ci_toroad(x, z, &st);
        if (IS("highway", "traffic_signals|stop|give_way")) {
            const int kind = IS("highway", "traffic_signals") ? 0 : IS("highway", "stop") ? 1 : 2;
            for (int j = 0; j < g_cn.nst; j++) { const CiSt *s = &g_cn.st[j]; if (g_cs[s->cls].path || s->bridge) continue; int at = -1; for (int k = 0; k < s->nv; k++) if (ST_V(s, k)->node == i) at = k; if (at < 0) continue;
                const int inter = ST_V(s, at)->deg > 2 || ((at == 0 || at == s->nv - 1) && ST_V(s, at)->deg > 1); double acc = 0; for (int k = 1; k <= at; k++) acc += hypot(ST_V(s, k)->x - ST_V(s, k - 1)->x, ST_V(s, k)->z - ST_V(s, k - 1)->z);
                for (int dir = -1; dir <= 1; dir += 2) {      /* dir: sentido de quem chega. No cruzamento, um poste por chegada, 8 m antes; no meio da rua, no proprio ponto */
                    if (s->oneway && dir != s->oneway) continue;
                    const char *dn = ci_tag(n->t0, n->nt, kind ? "direction" : "traffic_signals:direction"); if (dn && !inter && ((dir > 0) != !strcmp(dn, "forward")) && strcmp(dn, "both")) continue;
                    if (!dn && !inter && !s->oneway && (at > s->nv / 2) != (dir > 0)) continue;
                    double p = inter ? acc - dir * 8 : acc; for (int t = 0; t < 12 && inter; t++) { const CiPt q = ci_off(ci_along(s, wo_clamp(p, 0, s->len)), (g_cu.lefty ? -1 : 1) * dir * (s->hw + 0.5)); if (ci_f(g_cgr.fr, q.x, q.z) > 0.25 && ci_f(g_cgr.fr, q.x, q.z) < 0.8) break; p -= dir; }      /* mais para tras enquanto a curva da esquina ainda e pista */
                    if (p < 0 || p > s->len) continue;
                    const CiAt a = ci_along(s, p); const double rt = (g_cu.lefty ? -1 : 1) * dir * (s->hw + 0.5); const CiPt q = ci_off(a, rt); if (!ci_inbox(q.x, q.z, -1) || !ci_free(q.x, q.z, 0.2)) continue;
                    const WoF o = wo_enter(q.x, ci_lowest(q.x, q.z, 0.1), q.z, atan2(-dir * a.ux, -dir * a.uz)); wo_entity(); const double arm = g_cu.lefty ? -1 : 1;      /* +Z local olha para quem chega; a rua fica do lado +X */
                    if (!kind) { wo_cyl(0, 0, -0.2, 5.6, 0.075, 0.8, 12, WM_METAL, WO_S); wo_beam(WP_CYL, wo_v(0, 5.4, 0), wo_v(-arm * wo_min(3.6, s->hw + 0.4), 5.6, 0), 0.05, 0, WM_METAL, WO_S); for (int h = 0; h < 2; h++) { const double cx = h ? -arm * wo_min(3.4, s->hw + 0.2) : 0, y = h ? 4.75 : 2.6, zc = h ? 0 : 0.14; wo_b(cx - 0.16, cx + 0.16, y, y + 0.9, zc - 0.11, zc + 0.08, WM_RUBBER, WO_S); for (int c = 0; c < 3; c++) { WoPart *l = wo_part(WP_CYL, cx, y + 0.75 - 0.29 * c, zc + 0.09, 0.1, 0.012, 0.1, c == 0 ? WM_RED : c == 1 ? WM_OCHRE : WM_PLASTICG, WF_DECAL); wo_axes(l, wo_v(1, 0, 0), wo_v(0, 0, 1), wo_v(0, -1, 0)); l->seg = 14; } } g_cu.signals++; }
                    else { wo_cyl(0, 0, -0.2, 2.55, 0.03, 1, 10, WM_METAL, WO_S); WoPart *l = wo_part(WP_CYL, 0, 2.3, 0.045, 0.38, 0.01, 0.38, WM_WHITE, WO_S); wo_axes(l, wo_v(1, 0, 0), wo_v(0, 0, 1), wo_v(0, -1, 0)); l->seg = kind == 1 ? 8 : 3; WoPart *m = wo_part(WP_CYL, 0, 2.3, 0.056, kind == 1 ? 0.34 : 0.25, 0.006, kind == 1 ? 0.34 : 0.25, kind == 1 ? WM_RED : WM_WHITE, WF_DECAL); wo_axes(m, wo_v(1, 0, 0), wo_v(0, 0, 1), wo_v(0, -1, 0)); m->seg = l->seg; if (kind == 2) l->mat = l->mat2 = WM_RED; const WoF f = g_sc.f; if (kind == 1) ci_sign_text(g_cu.yellow == 2 ? "PARE" : "STOP", f, 0, 2.2, 0.0635, 0.2, 0.52, WM_WHITE, q.x, q.z); g_cu.signs++; }
                    wo_leave(o); ci_take(q.x, q.z, 0.3);
                }
            }
            continue;
        }
        double Y = 0; int kind = -1; if (IS("natural", "tree")) kind = 0; else if (IS("amenity", "bench")) kind = 1; else if (IS("amenity", "waste_basket|recycling")) kind = 2; else if (IS("emergency", "fire_hydrant")) kind = 3; else if (IS("highway", "bus_stop") || (IS("public_transport", "platform") && !IS("railway", "*"))) kind = 4; else if (IS("barrier", "bollard|block")) kind = 5; else if (IS("amenity", "fountain")) kind = 6; else if (IS("man_made", "water_tower")) kind = 7; else continue;
        if (kind == 4 && st >= 0) { const CiSt *s = &g_cn.st[st]; const double fr = ci_f(g_cgr.fr, x, z); if (fr < 1.0) { const double go = 1.05 - fr; const double cy = cos(yaw), sy = sin(yaw); x -= sy * go; z -= cy * go; (void)s; if (ci_f(g_cgr.fr, x, z) < 0.6) continue; } }      /* ponto marcado na pista vai para a calcada */
        if (!ci_inbox(x, z, -1.5) || !ci_free(x, z, kind == 5 ? 0.1 : 0.25) || (kind != 5 && ci_f(g_cgr.fr, x, z) < 0.15)) continue;
        Y = ci_lowest(x, z, 0.3); const WoF o = wo_enter(x, Y, z, yaw);
        switch (kind) {
            case 0: { const char *lt = ci_tag(n->t0, n->nt, "leaf_type"), *ge = ci_tag(n->t0, n->nt, "genus"); const double h = ci_len(ci_tag(n->t0, n->nt, "height"), 0), H = h > 1.5 && h < 60 ? h : wo_r(&r, 5.5, 8.5); const int palm = (ge && strcasestr(ge, "palm")) || (lt && !strcmp(lt, "palm")) || (ci_tag(n->t0, n->nt, "species") && strcasestr(ci_tag(n->t0, n->nt, "species"), "roystonea")); wo_plant(palm ? WT_PALM : lt && !strcmp(lt, "needleleaved") ? WT_PINE : ci_f(g_cgr.fs, x, z) < 1 ? WT_STREET : WT_BROAD, H, &r, g_cu.lod); g_cu.trees++; ci_take(x, z, 0.5); } break;
            case 1: { const double dr = ci_len(ci_tag(n->t0, n->nt, "direction"), -1); if (dr >= 0) { wo_leave(o); wo_enter(x, Y, z, 3.14159265358979 - dr * CI_RAD); } wu_bench(); ci_take(x, z, 0.9); } break;
            case 2: wu_bin(); ci_take(x, z, 0.3); break;
            case 3: wu_hydrant(); ci_take(x, z, 0.3); break;
            case 4: if (IS("shelter", "no") || ci_f(g_cgr.fs, x, z) > -0.3) { wu_sign(); ci_take(x, z, 0.3); } else { wu_busstop(); ci_take(x, z, 1.4); } break;
            case 5: wo_entity(); wo_cyl(0, 0, -0.1, 0.85, 0.09, 1, 12, WM_CONCRETE, WO_S); break;
            case 6: wo_entity(); wo_cyl(0, 0, -0.1, 0.5, 2.2, 1, 24, WM_CURB, WO_S); wo_cyl(0, 0, 0.5, 0.51, 1.95, 1, 24, WM_WATER, WF_DECAL)->faces = WQ_PY; wo_cyl(0, 0, 0.5, 1.6, 0.2, 0.7, 12, WM_CURB, WO_S); wo_cyl(0, 0, 1.6, 1.75, 0.35, 2.2, 16, WM_CURB, WO_S); ci_take(x, z, 2.4); break;
            default: wo_entity(); for (int k = 0; k < 6; k++) wo_cyl(2.6 * cos(k * 1.0472), 2.6 * sin(k * 1.0472), -0.3, 17, 0.2, 1, 10, WM_CONCRETE, WO_S); wo_cyl(0, 0, 17, 23, 3.6, 1, 28, WM_CONCRETE, WO_S); ci_take(x, z, 3.2);
        }
        wo_leave(o);
#undef IS
    }
}

/* ---- muros, cercas e portoes ---- */
enum { CF_WALL, CF_FENCE, CF_HEDGE, CF_RAIL };
static int ci_seg_ok(double x, double z) { return ci_inbox(x, z, -0.2) && ci_f(g_cgr.fr, x, z) > 0.2 && ci_edge(x, z, NULL) > 0.02 && ci_f(g_cgr.fw, x, z) > 0.3; }
static void ci_barrier(CiPt a, CiPt b, int kind, double h, int mat) {      /* um trecho, em lances de ate 2 m que descem em degraus com o terreno */
    const double L = hypot(b.x - a.x, b.z - a.z); if (L < 0.08) return; const int n = (int)ceil(L / 2 - 1e-9); const double yaw = atan2(-(b.z - a.z), b.x - a.x);
    for (int i = 0; i < n; i++) {
        const double t0 = (double)i / n, t1 = (double)(i + 1) / n, x0 = wo_lerp(a.x, b.x, t0), z0 = wo_lerp(a.z, b.z, t0), x1 = wo_lerp(a.x, b.x, t1), z1 = wo_lerp(a.z, b.z, t1), mx = (x0 + x1) / 2, mz = (z0 + z1) / 2, w = L / n / 2; if (!ci_seg_ok(x0, z0) || !ci_seg_ok(x1, z1) || !ci_seg_ok(mx, mz)) continue;
        const double ya = ci_top(x0, z0), yb = ci_top(x1, z1), y = wo_max(ya, yb), lo = wo_min(ya, yb) - y - 0.35; const WoF o = wo_enter(mx, y, mz, yaw); wo_entity();
        if (kind == CF_WALL) { WoPart *p = wo_b(-w, w, lo, h, -0.075, 0.075, mat, WO_S); p->faces &= ~WQ_NY; wo_b(-w, w, h, h + 0.06, -0.11, 0.11, WM_CURB, WO_S); }
        else if (kind == CF_HEDGE) wo_b(-w - 0.02, w + 0.02, lo, h, -0.35, 0.35, WM_LEAF, WO_S);
        else if (kind == CF_RAIL) { wo_b(-0.06, 0.06, lo, 0.75, -0.05, 0.05, WM_ZINC, WO_S); wo_b(-w, w, 0.45, 0.75, 0.05, 0.09, WM_ZINC, WO_S); }
        else { wo_b(-w - 0.03, -w + 0.03, lo, h, -0.03, 0.03, WM_METAL, WO_S); wo_b(-w, w, h - 0.1, h - 0.06, -0.015, 0.015, WM_METAL, WO_S); wo_b(-w, w, 0.12, 0.16, -0.015, 0.015, WM_METAL, WO_S); if (g_cu.lod) for (double u = -w + 0.13; u < w - 0.04; u += 0.13) wo_b(u - 0.008, u + 0.008, 0.1, h, -0.008, 0.008, WM_METAL, WF_DECAL)->faces = WQ_ALL & ~(WQ_NY | WQ_PY); }
        wo_leave(o);
    }
    if (kind == CF_WALL) g_cu.walls++;
}
static void ci_gate(CiPt a, CiPt b, double h, int wide) {      /* portao entre dois pontos: pilares e folha de chapa ou de grade */
    const double L = hypot(b.x - a.x, b.z - a.z); if (L < 0.6) return; const double mx = (a.x + b.x) / 2, mz = (a.z + b.z) / 2; if (!ci_seg_ok(mx, mz)) return;
    const double y = wo_max(ci_top(a.x, a.z), wo_max(ci_top(b.x, b.z), ci_top(mx, mz))); const WoF o = wo_enter(mx, y, mz, atan2(-(b.z - a.z), b.x - a.x)); wo_entity(); const double w = L / 2;
    for (int s = -1; s <= 1; s += 2) { wo_b(s * w - 0.13, s * w + 0.13, -0.6, h + 0.1, -0.13, 0.13, WM_CONCRETE, WO_S); wo_b(s * w - 0.17, s * w + 0.17, h + 0.1, h + 0.17, -0.17, 0.17, WM_CURB, WO_S); }
    wo_b(-w + 0.13, w - 0.13, h - 0.1, h - 0.04, -0.02, 0.02, WM_METAL, WO_S); wo_b(-w + 0.13, w - 0.13, 0.04, 0.1, -0.02, 0.02, WM_METAL, WO_S);
    if (wide) { wo_b(-w + 0.13, w - 0.13, 0.1, h - 0.1, -0.012, 0.012, WM_ZINC, WO_S); if (g_cu.lod) for (double u = -w + 0.25; u < w - 0.15; u += 0.22) wo_b(u - 0.02, u + 0.02, 0.1, h - 0.1, -0.02, 0.02, WM_ZINC, WF_DECAL); }
    else for (double u = -w + 0.2; u < w - 0.14; u += 0.11) wo_b(u - 0.01, u + 0.01, 0.1, h - 0.1, -0.01, 0.01, WM_METAL, WO_S);
    wo_leave(o);
}
static void ci_barriers(void) {
    for (int i = 0; i < g_cn.nbar; i++) {
        const CiWay *w = &g_cm.wy[g_cn.bar[i]];
#define IS(k, v) ci_is(w->t0, w->nt, k, v)
        const int kind = IS("barrier", "wall|city_wall|retaining_wall") ? CF_WALL : IS("barrier", "fence|railing|handrail") ? CF_FENCE : IS("barrier", "hedge") ? CF_HEDGE : IS("barrier", "guard_rail") ? CF_RAIL : -1; if (kind < 0) continue;
        const double h = wo_clamp(ci_len(ci_tag(w->t0, w->nt, "height"), kind == CF_WALL ? 2.0 : kind == CF_FENCE ? 1.8 : 1.3), 0.3, 12); const int mat = IS("material", "brick") || IS("wall", "brick") ? WM_BRICK : IS("material", "stone|concrete") ? WM_CONCRETE : WM_PLASTER; int n; CiPt *p = ci_line(w, &n);
        for (int k = 0; k + 1 < n; k++) {      /* o portao marcado num no abre o vao dele */
            double cut[2] = {0, 0}; const double L = hypot(p[k + 1].x - p[k].x, p[k + 1].z - p[k].z); for (int e = 0; e < 2; e++) { const CiNode *d = &g_cm.nd[g_cm.ref[w->r0 + k + e]]; if (ci_is(d->t0, d->nt, "barrier", "gate|lift_gate|swing_gate|entrance|kissing_gate") || ci_is(d->t0, d->nt, "entrance", "*")) cut[e] = wo_min(ci_len(ci_tag(d->t0, d->nt, "width"), 3) / 2, L * 0.45); }
            const CiPt a = {wo_lerp(p[k].x, p[k + 1].x, cut[0] / wo_max(L, 1e-6)), wo_lerp(p[k].z, p[k + 1].z, cut[0] / wo_max(L, 1e-6))}, b = {wo_lerp(p[k + 1].x, p[k].x, cut[1] / wo_max(L, 1e-6)), wo_lerp(p[k + 1].z, p[k].z, cut[1] / wo_max(L, 1e-6))}; ci_barrier(a, b, kind, h, mat);
            if (cut[1] > 0) { const int nx = k + 2 < n ? k + 2 : ci_closed(w) ? 1 : -1; const double M = nx >= 0 ? hypot(p[nx].x - p[k + 1].x, p[nx].z - p[k + 1].z) : 1; const CiPt c = nx >= 0 ? (CiPt){wo_lerp(p[k + 1].x, p[nx].x, wo_min(0.45, cut[1] / M)), wo_lerp(p[k + 1].z, p[nx].z, wo_min(0.45, cut[1] / M))} : p[k + 1]; ci_gate(b, c, wo_min(h, 2.2), 1); g_cu.gates++; }
        }
        wo_free(p);
#undef IS
    }
}
/* lotes supostos: muro na linha da calcada em frente as casas recuadas, com portao de carro e de pedestre, e muros de divisa */
static void ci_lots(void) {
    typedef struct { int b; double s, off, hw; } Lot; Lot *l = wo_alloc((size_t)(g_cb.n + 1) * sizeof *l);
    for (int i = 0; i < g_cn.nst; i++) {
        const CiSt *s = &g_cn.st[i]; if (!s->curb || s->bridge || g_cs[s->cls].path) continue;
        for (int sd = 0; sd < 2; sd++) {
            int n = 0; if (s->sw[sd] < 0.5) continue; const double sg = sd ? 1 : -1, line = s->hw + s->sw[sd] + 0.12;
            for (int q = 0; q < g_cb.n; q++) {      /* casas deste lado, pela posicao ao longo da rua */
                const CiB *b = &g_cb.b[q]; if (b->street != i || b->kind != CB_HOUSE || b->part) continue;
                const CiPt u = b->q->p[b->front], v = b->q->p[(b->front + 1) % b->q->rs[1]]; const double mx = (u.x + v.x) / 2, mz = (u.z + v.z) / 2; double acc = 0, bd = 1e18, at = 0, off = 0;
                for (int k = 0; k + 1 < s->nv; k++) { const CiV *a = ST_V(s, k), *c = ST_V(s, k + 1); double t; const double L = hypot(c->x - a->x, c->z - a->z), d = ci_seg2(mx, mz, (CiPt){a->x, a->z}, (CiPt){c->x, c->z}, &t); if (d < bd) { bd = d; at = acc + t * L; off = ((c->x - a->x) * (mz - a->z) - (c->z - a->z) * (mx - a->x)) / wo_max(L, 1e-9); } acc += L; }
                if (off * sg <= 0) continue;
                const CiAt a = ci_along(s, at); double h = 0; for (int k = 0; k < b->q->rs[1]; k++) h = wo_max(h, fabs((b->q->p[k].x - a.x) * a.ux + (b->q->p[k].z - a.z) * a.uz)); l[n++] = (Lot){q, at, fabs(off), h};
            }
            for (int k = 1; k < n; k++) for (int j = k; j && l[j].s < l[j - 1].s; j--) { const Lot t = l[j]; l[j] = l[j - 1]; l[j - 1] = t; }
            for (int k = 0; k < n; k++) {
                const CiB *b = &g_cb.b[l[k].b]; WoRng r = wo_rng(b->seed, 90); if (l[k].off < line + 1.6) continue;      /* fachada na calcada: sem muro */
                double a0 = l[k].s - l[k].hw - 2.2, a1 = l[k].s + l[k].hw + 2.2; if (k && l[k].s - l[k].hw - l[k - 1].s - l[k - 1].hw < 12) a0 = (l[k].s - l[k].hw + l[k - 1].s + l[k - 1].hw) / 2; if (k + 1 < n && l[k + 1].s - l[k + 1].hw - l[k].s - l[k].hw < 12) a1 = (l[k + 1].s - l[k + 1].hw + l[k].s + l[k].hw) / 2;
                a0 = wo_max(a0, 0.5); a1 = wo_min(a1, s->len - 0.5); if (a1 - a0 < 5) continue;
                const int fence = wo_chance(&r, 0.3), mat = wo_chance(&r, 0.25) ? WM_BRICK : wo_chance(&r, 0.5) ? WM_PLASTER : g_wo_paint[wo_i(&r, 0, 6)]; const double h = fence ? 1.7 : wo_r(&r, 1.6, 2.3), car = wo_chance(&r, 0.5) ? a0 + 0.9 : a1 - 4.0, ped = car < l[k].s ? wo_min(car + 3.1 + 1.0, a1 - 1.4) : wo_max(car - 2.0, a0 + 0.4); CiPt last = ci_off(ci_along(s, a0), sg * line); double at = a0;
                const double ev[5] = {wo_min(car, ped), wo_min(car, ped) + (car < ped ? 3.1 : 1.0), wo_max(car, ped), wo_max(car, ped) + (car < ped ? 1.0 : 3.1), a1};
                for (int e = 0; e < 5; e++) { const int gate = e == 1 || e == 3; const double to = wo_min(ev[e], a1); if (to <= at) continue; if (gate) { const CiPt p = ci_off(ci_along(s, to), sg * line); ci_gate(last, p, h, to - at > 2); g_cu.gg++; last = p; at = to; } else while (at < to - 1e-6) { const double nx = wo_min(to, at + 2); const CiPt p = ci_off(ci_along(s, nx), sg * line); ci_barrier(last, p, fence ? CF_FENCE : CF_WALL, h, mat); last = p; at = nx; } }
                g_cu.gw++; double deep = 0; { const CiAt c = ci_along(s, l[k].s); for (int q = 0; q < b->q->rs[1]; q++) deep = wo_max(deep, sg * (-(b->q->p[q].x - c.x) * c.uz + (b->q->p[q].z - c.z) * c.ux)); } deep = wo_min(deep + 2.5, line + 32);
                for (int e = 0; e < 2; e++) {      /* divisas: a do lado do vizinho seguinte so e feita uma vez */
                    if (e == 0 && k && l[k].s - l[k].hw - l[k - 1].s - l[k - 1].hw < 12 && l[k - 1].off >= line + 1.6) continue;
                    const CiAt c = ci_along(s, e ? a1 : a0); for (double d = line; d < deep; d += 2) { const CiPt p = ci_off(c, sg * d), q = ci_off(c, sg * wo_min(deep, d + 2)); if (ci_edge(p.x, p.z, NULL) < 0.25 || ci_edge(q.x, q.z, NULL) < 0.25 || !ci_offroad(q.x, q.z, 0.4) || ci_landat(q.x, q.z) >= 0) { if (ci_landat(q.x, q.z) >= 0 && !g_cn.ld[ci_landat(q.x, q.z)].built) break; if (ci_edge(p.x, p.z, NULL) < 0.25 || ci_edge(q.x, q.z, NULL) < 0.25) continue; } if (ci_f(g_cgr.fs, q.x, q.z) < 0.1 && d > line) break; ci_barrier(p, q, CF_WALL, wo_max(h, 1.8), mat == WM_BRICK ? WM_BRICK : WM_PLASTER); }
                }
            }
        }
    }
    wo_free(l);
}

/* ---- plantas, carros, degraus, trilhos ---- */
static int ci_plant_at(double x, double z, int type, double H, WoRng *r) {
    if (g_cu.left < 300) return 0;
    const int was = g_sc.np; const WoF o = wo_enter(x, ci_lowest(x, z, 0.2) - 0.02, z, wo_r(r, 0, 6.28)); wo_plant(type, H, r, g_cu.lod); wo_leave(o); for (int i = was; i < g_sc.np; i++) g_cu.left -= wo_part_tris(&g_sc.p[i]);
    ci_take(x, z, type == WT_SHRUB ? 0.5 : 0.9); return 1;
}
static void ci_plants(void) {
    for (int i = 0; i < g_cn.nrow; i++) { int n; CiPt *p = ci_line(&g_cm.wy[g_cn.row[i]], &n); double go = 0; for (int k = 0; k + 1 < n; k++) { const double L = hypot(p[k + 1].x - p[k].x, p[k + 1].z - p[k].z); for (; go < L; go += 7) { const double x = wo_lerp(p[k].x, p[k + 1].x, go / L), z = wo_lerp(p[k].z, p[k + 1].z, go / L); WoRng r = wo_rng(g_cn.seed ^ (uint64_t)(i * 977 + k), 95 + (uint64_t)go); if (ci_free(x, z, 0.6) && ci_offroad(x, z, 0.3) && ci_plant_at(x, z, WT_BROAD, wo_r(&r, 6, 9), &r)) g_cu.trees++; } go -= L; } wo_free(p); }
    for (int q = 0; q < g_cn.nld; q++) {      /* parque, mata e pomar: a densidade do tipo, em malha com deslocamento */
        const CiLand *l = &g_cn.ld[q]; if (l->built || (l->wood <= 0 && l->bush <= 0)) continue;
        for (int pass = 0; pass < 2; pass++) {
            const double den = (pass ? l->bush : l->wood) * g_cu.veg; if (den <= 0.01) continue; const double st = 10 / sqrt(den); WoRng r = wo_rng(g_cn.seed ^ (uint64_t)l->q.id, 96 + (uint64_t)pass); const double x0 = wo_max(l->q.x0, -g_cn.X / 2), x1 = wo_min(l->q.x1, g_cn.X / 2), z0 = wo_max(l->q.z0, -g_cn.Z / 2), z1 = wo_min(l->q.z1, g_cn.Z / 2);
            for (double z = z0; z < z1; z += st) for (double x = x0; x < x1; x += st) { const double px = x + wo_r(&r, 0.1, 0.9) * st, pz = z + wo_r(&r, 0.1, 0.9) * st; WoRng rr = wo_rng(wo_rand(&r), 1); if (ci_landat(px, pz) != q || !ci_in(&l->q, px, pz) || !ci_free(px, pz, pass ? 0.6 : 1.3) || !ci_offroad(px, pz, pass ? 0.6 : 1.0)) continue; const double k = wo_u(&rr); if (ci_plant_at(px, pz, pass ? WT_SHRUB : l->kind == CL_WOOD && k < 0.2 ? WT_PINE : k > 0.93 && l->kind != CL_WOOD ? WT_PALM : WT_BROAD, pass ? wo_r(&rr, 0.7, 1.7) : wo_r(&rr, 5.5, 10.5), &rr)) g_cu.gt++; }
        }
    }
    if (!g_cu.fill) return;
    for (int i = 0; i < g_cn.nst; i++) {      /* arvore de calcada onde ha largura */
        const CiSt *s = &g_cn.st[i]; if (g_cs[s->cls].path || s->bridge || !s->curb) continue;
        for (int sd = 0; sd < 2; sd++) { if (s->sw[sd] < 1.9) continue; WoRng r = wo_rng(g_cn.seed ^ (uint64_t)(i * 2 + sd), 97); for (double at = 6; at < s->len - 5; at += 11) { WoRng q = wo_rng(wo_rand(&r), 2); if (!wo_chance(&q, 0.5 * g_cu.veg)) continue; const CiPt p = ci_off(ci_along(s, at + wo_r(&q, -2, 2)), (sd ? 1 : -1) * (s->hw + 0.55)); if (!ci_inbox(p.x, p.z, -3) || !ci_offroad(p.x, p.z, 0.35) || !ci_free(p.x, p.z, 0.9) || ci_atcross(p.x, p.z, 1.2)) continue; ci_quad(ci_mesh("ground", WM_SOIL, 0, 0, p.x, p.z), wo_v(p.x - 0.4, ci_top(p.x - 0.4, p.z + 0.4) + 0.01, p.z + 0.4), wo_v(p.x + 0.4, ci_top(p.x + 0.4, p.z + 0.4) + 0.01, p.z + 0.4), wo_v(p.x + 0.4, ci_top(p.x + 0.4, p.z - 0.4) + 0.01, p.z - 0.4), wo_v(p.x - 0.4, ci_top(p.x - 0.4, p.z - 0.4) + 0.01, p.z - 0.4), NULL); if (ci_plant_at(p.x, p.z, WT_STREET, wo_r(&q, 4.8, 6.6), &q)) g_cu.gt++; } }
    }
    /* quintais: um arbusto ou arvore atras das casas */
    for (int i = 0; i < g_cb.n; i++) { const CiB *b = &g_cb.b[i]; if (b->kind != CB_HOUSE || b->part || b->front < 0) continue; WoRng r = wo_rng(b->seed, 98); if (!wo_chance(&r, 0.7 * g_cu.veg)) continue; const CiPt u = b->q->p[b->front], v = b->q->p[(b->front + 1) % b->q->rs[1]]; const double L = hypot(v.x - u.x, v.z - u.z), nx = (v.z - u.z) / L, nz = -(v.x - u.x) / L, back = b->box.hu + b->box.hv + 1.5; const double x = b->cx - nx * back + wo_r(&r, -2, 2), z = b->cz - nz * back + wo_r(&r, -2, 2); if (!ci_free(x, z, 1.6) || !ci_offroad(x, z, 1.4) || ci_f(g_cgr.fs, x, z) < 0.6) continue; const int tree = wo_chance(&r, 0.45); if (ci_plant_at(x, z, tree ? WT_BROAD : WT_SHRUB, tree ? wo_r(&r, 4, 6.5) : wo_r(&r, 1, 1.8), &r)) g_cu.gt++; }
}
static void ci_cars(void) {
    if (g_cu.cars <= 0) return;
    for (int i = 0; i < g_cn.nst; i++) { const CiSt *s = &g_cn.st[i]; if (s->cls < CS_TERTIARY || s->cls > CS_LIVING || s->bridge || !s->curb || s->hw < 2.9) continue; WoRng r = wo_rng(g_cn.seed ^ (uint64_t)i, 99);
        for (int sd = 0; sd < 2; sd++) for (double at = 10; at < s->len - 10; at += 6.2) { WoRng q = wo_rng(wo_rand(&r), 3); if (!wo_chance(&q, g_cu.cars)) continue; const CiAt a = ci_along(s, at); const CiPt p = ci_off(a, (sd ? 1 : -1) * (s->hw - 1.08)); double far = 1e9; for (int k = 0; k < g_cgr.ncr; k++) far = wo_min(far, hypot(g_cgr.cr[k].x - p.x, g_cgr.cr[k].z - p.z)); if (far < 8 || !ci_free(p.x, p.z, 1) || !ci_inbox(p.x, p.z, -4) || ci_f(g_cgr.fr, p.x, p.z) < -1.4) continue;
            const double go = (sd ? 1 : -1) * (g_cu.lefty ? -1 : 1) * (s->oneway ? (sd ? 1 : -1) * (g_cu.lefty ? -1 : 1) * s->oneway : 1), dy = wo_h(p.x + a.ux * 1.3, p.z + a.uz * 1.3) - wo_h(p.x - a.ux * 1.3, p.z - a.uz * 1.3); (void)dy; const WoF o = wo_enter(p.x, wo_h(p.x, p.z), p.z, atan2(-go * a.uz, go * a.ux)); wu_car(&q, g_cu.lod); wo_leave(o); ci_take(p.x, p.z, 1.6); } }
}
static void ci_steps_rails(void) {
    for (int i = 0; i < g_cn.nst; i++) {
        const CiSt *s = &g_cn.st[i]; if (s->bridge) continue;
        if (s->cls == CS_STEPS) {      /* degraus de verdade sobre a rampa: espelho por volta de 0,17 */
            const CiV *a = ST_V(s, 0), *b = ST_V(s, s->nv - 1); if (fabs(b->y - a->y) < 0.35) continue;
            for (double at = 0.15; at < s->len; ) { const CiAt p = ci_along(s, at), q = ci_along(s, wo_min(s->len, at + 0.3)); if (!ci_inbox(p.x, p.z, -1) || !ci_inbox(q.x, q.z, -1)) { at += 0.3; continue; }
                double y0 = wo_h(p.x, p.z), len = 0.3; while (len < 3 && at + len < s->len && ci_inbox(ci_along(s, at + len).x, ci_along(s, at + len).z, -1) && fabs(wo_h(ci_along(s, at + len).x, ci_along(s, at + len).z) - y0) < 0.165) len += 0.05;
                const CiAt e = ci_along(s, wo_min(s->len, at + len)), m = ci_along(s, wo_min(s->len, at + len / 2)); const double y1 = wo_h(e.x, e.z), y = wo_max(y0, y1); const WoF o = wo_enter(m.x, y, m.z, atan2(m.ux, m.uz)); wo_entity(); if (ci_f(g_cgr.fr, m.x, m.z) > 0) wo_b(-s->hw, s->hw, -0.6, 0.02 + ci_f(g_cgr.cb, m.x, m.z), -len / 2, len / 2, WM_CONCRETE, WO_S); wo_leave(o); g_cu.steps++; at += len; }
            for (int e = -1; e <= 1; e += 2) for (double at = 0; at + 2 <= s->len; at += 2) { const CiPt p = ci_off(ci_along(s, at), e * (s->hw - 0.06)), q = ci_off(ci_along(s, at + 2), e * (s->hw - 0.06)); if (!ci_inbox(p.x, p.z, -1) || !ci_inbox(q.x, q.z, -1) || ci_f(g_cgr.fr, p.x, p.z) < 0.2 || ci_f(g_cgr.fr, q.x, q.z) < 0.2) continue; const double ya = ci_top(p.x, p.z) + 0.15, yb = ci_top(q.x, q.z) + 0.15; wo_entity(); wo_beam(WP_CYL, wo_v(p.x, ya + 0.92, p.z), wo_v(q.x, yb + 0.92, q.z), 0.022, 0, WM_METAL, WO_S); wo_beam(WP_CYL, wo_v(p.x, ya - 0.2, p.z), wo_v(p.x, ya + 0.92, p.z), 0.02, 0, WM_METAL, WO_S); wo_beam(WP_CYL, wo_v(q.x, yb - 0.2, q.z), wo_v(q.x, yb + 0.92, q.z), 0.02, 0, WM_METAL, WO_S); }
        } else if (s->cls == CS_RAIL) {
            const int tram = ci_is(g_cm.wy[s->way].t0, g_cm.wy[s->way].nt, "railway", "tram"); wo_entity();
            for (int e = -1; e <= 1; e += 2) for (double at = 0; at < s->len; at += 2) { const CiPt p = ci_off(ci_along(s, at), e * 0.75), q = ci_off(ci_along(s, wo_min(s->len, at + 2)), e * 0.75); if (!ci_inbox(p.x, p.z, 0) || !ci_inbox(q.x, q.z, 0) || hypot(p.x - q.x, p.z - q.z) < 0.05) continue; const double up = tram ? 0.0 : 0.2; wo_beam(WP_BOX, wo_v(p.x, ci_top(p.x, p.z) + up, p.z), wo_v(q.x, ci_top(q.x, q.z) + up, q.z), 0.036, tram ? 0.03 : 0.08, WM_RUST, WO_S); }
            if (!tram && g_cu.lod) for (double at = 0.3; at < s->len; at += 0.65) { const CiAt p = ci_along(s, at); if (!ci_inbox(p.x, p.z, -1.4)) continue; const WoF o = wo_enter(p.x, ci_lowest(p.x, p.z, 0.4), p.z, atan2(p.ux, p.uz)); wo_b(-1.25, 1.25, -0.05, 0.12, -0.11, 0.11, WM_CONCRETE, WO_S); wo_leave(o); }
        }
    }
}
static void ci_gap_walls(void);
static void ci_details(void) {
    g_cu.nocc = 0; ci_marks(); ci_steps_rails(); ci_bridges(); ci_barriers(); ci_power(); ci_node_things(); if (g_cu.fill) { ci_corner_signs(); ci_lots(); ci_gap_walls(); } ci_cars(); ci_plants();
    if (g_cu.lod) for (int i = 0; i < g_sc.np; i++) { WoPart *p = &g_sc.p[i]; if (p->shape != WP_CYL || p->mat == WM_WIRE || p->k <= 0.001 || (p->h[1] < 0.02 && (p->seg == 8 || p->seg == 3)) || (p->flags & WF_HIDE)) continue; const double r = wo_max(p->h[0], p->h[2]); const int n = r > 0.25 ? 32 : r > 0.09 ? 24 : r > 0.03 ? 16 : 10; if (p->seg < n) p->seg = (unsigned char)n; }      /* nada redondo com lados a vista; as placas de 8 e 3 lados ficam */
}
