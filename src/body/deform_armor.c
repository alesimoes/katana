/* ---------- body/deform_armor.c: armadura de placas rigidas articuladas ----------
 * Cada placa e uma casca a uma folga da pele, rigida, presa a um osso (ou a meia rotacao entre dois, nas juntas). Em cada pose de cada
 * animacao a placa recebe o menor movimento rigido que tira a pele de dentro dela (ajuste de forma: Muller et al., "Meshless Deformations
 * Based on Shape Matching", 2005); o que ainda cortaria a pele ou uma placa de fora e aparado, como na armadura de verdade. */
typedef struct { const char *name; int ra; double t0, t1; int half; double fz, fx, open; int layer, both; } BdPlateCut;        /* half: gira metade da junta; fz/fx: lado para onde a placa olha; open: ate onde ela envolve (-1 = tudo) */
static const BdPlateCut g_bd_plate[] = {
    {"cuirass", BR_CHEST, 0.36, 0.97, 0, 0, 0, -1, 1, 0}, {"fauld", BR_HIPS, -0.02, 0.40, 0, 0, 0, -1, 0, 0}, {"helmet", BR_HEAD, 0, 9, 0, 0, 0, -1, 1, 0}, {"pauldron", BR_UPARM, -0.35, 0.40, 1, 0, 1, -0.15, 2, 1},
    {"rerebrace", BR_UPARM, 0.36, 0.86, 0, 0, 0, -1, 0, 1}, {"couter", BR_FOREARM, -0.25, 0.25, 1, -1, 0.3, -0.1, 1, 1}, {"vambrace", BR_FOREARM, 0.16, 0.92, 0, 0, 0, -1, 0, 1}, {"gauntlet", BR_HAND, 0.0, 0.62, 0, 0, 1, 0.0, 1, 1},
    {"cuisse", BR_THIGH, 0.22, 0.88, 0, 1, 0.35, -0.35, 0, 1}, {"poleyn", BR_SHIN, -0.16, 0.18, 1, 1, 0, -0.05, 1, 1}, {"greave", BR_SHIN, 0.14, 0.93, 0, 0, 0, -1, 0, 1}, {"sabaton", BR_FOOT, 0, 9, 0, 0, 0, 0.1, 0, 1}};
#define BD_NPLATE ((int)(sizeof g_bd_plate / sizeof *g_bd_plate))
typedef struct { const BdPlateCut *c; int side, j, jp; BdV piv; BdMesh *mid; char *cut; int nt0; BdM *fr; BdMesh *sh; int *src; BdBvh *sb; } BdPlate;       /* fr: transformacao por quadro; sh: casca com espessura; src: triangulo do meio de cada triangulo dela */
static double bd_plate_s(const BdRig *r, const BdPlateCut *c, int sd, BdV p, int vr) {
    const int ro = vr / 2; if (c->both && ro != BR_CHEST && ro != BR_CLAV && (vr & 1) != sd) return -0.2;
    if (c->ra == BR_CHEST || c->ra == BR_HIPS) { if (ro == BR_UPARM || ro == BR_FOREARM || ro == BR_HAND || ro == BR_HEAD || ro == BR_SHIN || ro == BR_FOOT || ro == BR_TAIL || ro == BR_NONE) return -0.2; double L; const double t = bd_torso_t(r, p, &L), a = (t - c->t0) * L, b = (c->t1 - t) * L; double e = 0.2; if (c->ra == BR_CHEST) for (int s = 0; s < 2; s++) { const BdLimb *u = &r->limb[BR_UPARM][s]; if (u->seen) { const double x = bv_dist(p, u->a) - 1.6 * u->r; if (x < e) e = x; } } return a < b ? a < e ? a : e : b < e ? b : e; }       /* cava em volta do ombro */
    const BdLimb *l = &r->limb[c->ra][sd]; const double len = bv_dist(l->a, l->b);
    if (c->ra == BR_HEAD) { if (ro != BR_HEAD) return ro == BR_NECK ? -0.02 : -0.2; const double R = 0.5 * (r->top.y - l->a.y); const BdV o = bv(l->a.x, l->a.y + R, 0.5 * (l->a.z + l->b.z)), d = bv_sub(p, o); const double low = p.y - (l->a.y + 0.10 * R), face = d.z > 0 ? sqrt(pow(d.x / 0.62, 2) + pow((d.y + 0.35 * R) / 1.0, 2)) - 0.72 * R : 0.2; return low < face ? low : face; }        /* abertura do rosto */
    const int near = ro == c->ra || (c->t0 < 0 && (c->ra == BR_UPARM ? ro == BR_CLAV || ro == BR_CHEST : c->ra == BR_FOREARM ? ro == BR_UPARM : ro == BR_THIGH)); if (!near) return -0.2;
    const BdV ax = bv_norm(bv_sub(l->b, l->a)); const double t = bd_limb_t(l, p, NULL); double a = (t - c->t0) * len, b = (c->t1 - t) * len, s = a < b ? a : b;
    if (c->open > -1) { BdV d = c->ra == BR_FOOT ? bv(0, 1, 0) : bv(c->fx * (sd ? -1 : 1), c->ra == BR_UPARM ? 0.8 : c->ra == BR_HAND ? 0.6 : 0, c->fz); d = bv_norm(bv_mad(d, ax, -bv_dot(d, ax))); BdV o = bv_sub(p, l->a); o = bv_mad(o, ax, -bv_dot(o, ax)); const double w = bv_dot(o, d) - c->open * l->r; if (w < s) s = w; }
    return s;
}
static BdMesh *bd_plate_shell(const BdPlate *p, double th, int **src) {      /* face de fora, face de dentro e a beirada */
    const BdMesh *m = p->mid; BdMesh *r = BD_NEW(BdMesh, 1); BdMesh k = {0}; k.n = m->n; k.p = m->p; k.t = BD_NEW(int, 3 * m->nt); int *id = BD_NEW(int, m->nt); for (int i = 0; i < m->nt; i++) if (!p->cut[i]) { memcpy(k.t + 3 * k.nt, m->t + 3 * i, sizeof(int) * 3); id[k.nt++] = i; }
    bd_adjacency(&k); r->n = 2 * m->n; r->p = BD_NEW(BdV, r->n); r->t = BD_NEW(int, 3 * (2 * k.nt + 6 * k.nt)); *src = BD_NEW(int, 8 * k.nt); for (int v = 0; v < m->n; v++) { r->p[v] = bv_mad(m->p[v], m->vn[v], th); r->p[m->n + v] = m->p[v]; }
    #define BD_T3(a, b, c, q) do { r->t[3 * r->nt] = a; r->t[3 * r->nt + 1] = b; r->t[3 * r->nt + 2] = c; (*src)[r->nt++] = q; } while (0)
    for (int i = 0; i < k.nt; i++) { const int *t = k.t + 3 * i; BD_T3(t[0], t[1], t[2], id[i]); BD_T3(m->n + t[0], m->n + t[2], m->n + t[1], id[i]); for (int e = 0; e < 3; e++) if (k.adj[3 * i + e] < 0) { const int a = t[e], b = t[(e + 1) % 3]; BD_T3(b, a, m->n + a, id[i]); BD_T3(b, m->n + a, m->n + b, id[i]); } }
    bd_free(k.t); bd_free(k.adj); bd_free(id); return r;
}
static BdM bd_half(const BdRig *r, const BdPlate *p) { if (!p->c->half || p->jp < 0) return r->jm[p->j]; const BdQ q = bq_slerp(r->jq[p->jp], r->jq[p->j], 0.5); const BdV c = bm_pt(&r->jm[p->j], p->piv); return bm_trs(bv_sub(c, bq_rot(q, p->piv)), q, bv(1, 1, 1)); }
/* menor movimento rigido que afasta a placa da pele: media dos empurroes e o giro que melhor os reproduz */
static BdM bd_plate_solve(const BdPlate *p, BdM m, const BdBvh *b, double gap) {
    BdV c = bv(0, 0, 0); for (int v = 0; v < p->mid->n; v++) c = bv_add(c, bv_mul(p->mid->p[v], 1.0 / p->mid->n)); double mt = 0, mr = 0; double *far = BD_NEW(double, p->mid->n), moved = 0;
    for (int it = 0; it < 14; it++) {
        BdV F = bv(0, 0, 0), T = F; double I = 1e-12, W = 0, big = 0; const BdV cw = bm_pt(&m, c);
        for (int v = 0; v < p->mid->n; v++) { const BdV x = bm_pt(&m, p->mid->p[v]), a = bv_sub(x, cw); I += bv_dot(a, a) / p->mid->n; if (far[v] > moved) continue; BdHit h; if (!bd_nearest(b, x, 0.08, &h)) { far[v] = moved + 0.08 - gap; continue; } if (h.d >= gap) { far[v] = moved + h.d - gap; continue; } const double e = gap - h.d; F = bv_mad(F, h.n, e); T = bv_mad(T, bv_cross(a, h.n), e); W += 1; if (e > big) big = e; }
        if (big < 0.0003) break; const BdV dt = bv_mul(F, 1.4 / W), dr = bv_mul(T, 1.0 / (W * I)); const double lt = bv_len(dt), lr = bv_len(dr); if (mt + lt > 0.05 || mr + lr > 0.35) break; mt += lt; mr += lr; moved += lt + lr * 3 * sqrt(I);
        const BdQ q = bq_axis(dr, lr); const BdM R = bm_trs(bv_add(bv_sub(cw, bq_rot(q, cw)), dt), q, bv(1, 1, 1)); m = bm_mul(&R, &m);
    }
    bd_free(far); return m;
}
static BdPlate *bd_plate_new(const BdRig *r, const BdBvh *b, const BdPlateCut *c, int sd, double off, double cell) {
    BdPlate *p = BD_NEW(BdPlate, 1); p->c = c; p->side = sd; p->j = bd_limb_joint(r, c->ra, sd); p->jp = r->jpar[p->j]; p->piv = bd_joint_bind(r, p->j); BdOff o = {b, off + 0.009 * c->layer}; BdV lo = bv(1e9, 1e9, 1e9), hi = bv(-1e9, -1e9, -1e9); int any = 0;
    if (c->ra == BR_CHEST) for (int j = 0; j < r->nj; j++) if (r->role[j] == BR_CHEST) p->j = j;
    for (int v = 0; v < r->m->n; v++) if (bd_plate_s(r, c, sd, r->m->p[v], r->vr[v]) > -0.03) { lo = bd_vmin(lo, r->m->p[v]); hi = bd_vmax(hi, r->m->p[v]); any = 1; } if (!any) return NULL;
    const double g = o.off + 2 * cell; BdMesh *m = bd_isosurface(bd_off_f, &o, bv_sub(lo, bv(g, g, g)), bv_add(hi, bv(g, g, g)), cell); double *s = BD_NEW(double, m->n); int in = 0; for (int v = 0; v < m->n; v++) { BdHit h; s[v] = bd_nearest(b, m->p[v], 1, &h) ? bd_plate_s(r, c, sd, m->p[v], bd_hit_role(r, &h)) : -1; in += s[v] > 0; } if (in < 6) return NULL;
    m = bd_clip(m, s, cell, c->name); const BdNbr nb = bd_neighbors(m); bd_adjacency(m); char *ed = BD_NEW(char, m->n); for (int i = 0; i < 3 * m->nt; i++) if (m->adj[i] < 0) ed[m->t[i]] = ed[m->t[i % 3 == 2 ? i - 2 : i + 1]] = 1;
    for (int it = 0; it < 12; it++) for (int v = 0; v < m->n; v++) { BdV a = bv(0, 0, 0); int n = 0; for (int k = nb.off[v]; k < nb.off[v + 1]; k++) if (!ed[v] || ed[nb.v[k]]) { a = bv_add(a, m->p[nb.v[k]]); n++; } if (!n) continue; BdV x = bv_lerp(m->p[v], bv_mul(a, 1.0 / n), 0.5); BdHit h; if (bd_nearest(b, x, 1, &h) && h.d < o.off) x = bv_mad(x, h.n, o.off - h.d); m->p[v] = x; }        /* chapa lisa: some o relevo do corpo, sem perder a folga */
    bd_mesh_update(m); p->mid = m; p->nt0 = m->nt; p->cut = BD_NEW(char, m->nt); return p;
}
