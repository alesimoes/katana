/* ---------- body/deform_wear.c: pecas de roupa cortadas da propria forma do corpo ----------
 * Blusa e calca saem da superficie a uma folga da pele, cortada por planos ao longo dos ossos: servem em qualquer corpo com esqueleto.
 * Saia e capa sao aneis em volta do contorno do corpo. O caimento vem da simulacao (deform_cloth.c), nao do molde. */
typedef struct { const char *name; int type; double low, high, sleeve, off; const char *fabric; } BdCut;       /* type 0 tronco, 1 pernas, 2 saia, 3 capa, 4 bota, 5 luva; low/high: fracao do tronco; sleeve: 1 = cotovelo ou joelho, 2 = punho ou tornozelo */
static const BdCut g_bd_cut[] = {
    {"shirt", 0, -0.08, 0.10, 1.90, 0.020, "cotton"}, {"tshirt", 0, -0.08, 0.10, 0.55, 0.022, "cotton"}, {"tank", 0, -0.08, -0.05, 0.02, 0.014, "cotton"}, {"jacket", 0, -0.06, 0.20, 1.92, 0.032, "wool"}, {"vest", 0, 0.05, -0.05, 0.02, 0.020, "leather"},
    {"pants", 1, 0.20, 0, 1.92, 0.016, "denim"}, {"shorts", 1, 0.20, 0, 0.70, 0.020, "cotton"}, {"skirt", 2, 0.22, 0, 1.00, 0.25, "wool"}, {"robe", 2, 0.24, 0, 1.85, 0.16, "linen"}, {"cape", 3, 0, 0, 1.70, 0.10, "velvet"}, {"boots", 4, 0, 0, 0.62, 0.010, "leather"}, {"gloves", 5, 0, 0, 0.80, 0.006, "leather"}};
#define BD_NCUT ((int)(sizeof g_bd_cut / sizeof *g_bd_cut))
typedef struct {
    const BdCut *c; const BdFabric *f; double rgb[3]; int own_rgb; double sleeve, off; int first, tuck;       /* first: primeiro vertice na simulacao, -1 = nao simula */
    BdMesh *m; int *jt; double *w; char *pin;
} BdPiece;
static double bd_torso_t(const BdRig *r, BdV p, double *len) {
    const BdV a = r->limb[BR_HIPS][0].a, b = r->limb[BR_NECK][0].seen ? r->limb[BR_NECK][0].a : r->limb[BR_CHEST][0].seen ? r->limb[BR_CHEST][0].b : r->limb[BR_HIPS][0].b, d = bv_sub(b, a); *len = bv_len(d); return bv_dot(bv_sub(p, a), d) / (*len * *len + 1e-12);
}
static int bd_hit_role(const BdRig *r, const BdHit *h) { const int *t = r->m->t + 3 * h->tri; return r->vr[t[h->b[0] >= h->b[1] && h->b[0] >= h->b[2] ? 0 : h->b[1] >= h->b[2] ? 1 : 2]]; }
static double bd_neck_out(const BdLimb *n, BdV p) { const BdV ax = bv_norm(bv_sub(n->b, n->a)), o = bv_sub(p, n->a); return bv_len(bv_mad(o, ax, -bv_dot(o, ax))) - 1.45 * n->r; }
/* > 0 dentro da peca, em metros ate a barra; p: ponto perto da pele; vr: papel do ponto da pele mais proximo */
static double bd_wear_s(const BdRig *r, const BdPiece *q, BdV p, int vr) {
    const int ro = vr / 2, sd = vr & 1; double L; const double t = bd_torso_t(r, p, &L); const BdCut *c = q->c; const BdLimb *l = &r->limb[ro][sd];
    if (c->type == 0) {
        if (ro == BR_HEAD || ro == BR_HAND || ro == BR_SHIN || ro == BR_FOOT || ro == BR_TAIL || ro == BR_NONE) return -0.2;
        const double ll = bv_dist(l->a, l->b); if (ro == BR_UPARM) return (q->sleeve - bd_limb_t(l, p, NULL)) * ll; if (ro == BR_FOREARM) return (q->sleeve - 1 - bd_limb_t(l, p, NULL)) * ll;
        const BdLimb *n = &r->limb[BR_NECK][0]; const double hem = (t - c->low) * L, col = n->seen ? fmax((c->high - bd_limb_t(n, p, NULL)) * bv_dist(n->a, n->b), bd_neck_out(n, p)) : 1; return hem < col ? hem : col;      /* gola: abaixo da base do pescoco, ou longe do eixo dele (ombros) */
    }
    if (c->type == 1) {
        if (ro == BR_THIGH || ro == BR_SHIN) { const double ll = bv_dist(l->a, l->b), k = (q->sleeve - (ro == BR_SHIN) - bd_limb_t(l, p, NULL)) * ll, w = (c->low - t) * L; return ro == BR_SHIN || k < w ? k : w; }
        if (ro == BR_HIPS || ro == BR_SPINE || ro == BR_CHEST) return (c->low - t) * L;
        return -0.2;
    }
    if (c->type == 4 || c->type == 5) { const int a = c->type == 4 ? BR_SHIN : BR_FOREARM, b = c->type == 4 ? BR_FOOT : BR_HAND; if (ro == b) return 0.2; if (ro == a) return (bd_limb_t(l, p, NULL) - q->sleeve) * bv_dist(l->a, l->b); }
    return -0.2;
}
typedef struct { const BdBvh *b; double off; } BdOff;
static double bd_off_f(void *u, BdV p) { const BdOff *o = u; BdHit h; return bd_nearest(o->b, p, 10, &h) ? h.d - o->off : 10; }
static BdMesh *bd_wear_offset(const BdRig *r, const BdBvh *b, BdPiece *q, double cell) {
    BdOff o = {b, q->off}; BdV lo = bv(1e9, 1e9, 1e9), hi = bv(-1e9, -1e9, -1e9); int any = 0;
    for (int v = 0; v < r->m->n; v++) if (bd_wear_s(r, q, r->m->p[v], r->vr[v]) > -0.03) { lo = bd_vmin(lo, r->m->p[v]); hi = bd_vmax(hi, r->m->p[v]); any = 1; }
    if (!any) bd_fail("remove this piece: it needs a body with those limbs", "\"wear\": %s does not fit this body", q->c->name);
    const double g = q->off + 2 * cell; BdMesh *m = bd_isosurface(bd_off_f, &o, bv_sub(lo, bv(g, g, g)), bv_add(hi, bv(g, g, g)), cell); double *s = BD_NEW(double, m->n);
    for (int v = 0; v < m->n; v++) { BdHit h; s[v] = bd_nearest(b, m->p[v], 1, &h) ? bd_wear_s(r, q, m->p[v], bd_hit_role(r, &h)) : -1; }
    if (q->c->type == 4 || q->c->type == 5) {                               /* um par: cada lado e cortado sozinho */
        BdMesh *two = BD_NEW(BdMesh, 1); for (int sd = 0; sd < 2; sd++) {
            BdMesh c = *m; c.p = BD_NEW(BdV, m->n); memcpy(c.p, m->p, sizeof(BdV) * (size_t)m->n); double *z = BD_NEW(double, m->n); int ok = 0; for (int v = 0; v < m->n; v++) { z[v] = (m->p[v].x < 0) == sd ? s[v] : -0.2; ok |= z[v] > 0; } if (!ok) continue;
            BdMesh *k = bd_clip(&c, z, cell, q->c->name); two->p = bd_realloc(two->p, sizeof(BdV) * (size_t)(two->n + k->n)); two->t = bd_realloc(two->t, sizeof(int) * 3 * (size_t)(two->nt + k->nt)); memcpy(two->p + two->n, k->p, sizeof(BdV) * (size_t)k->n); for (int i = 0; i < 3 * k->nt; i++) two->t[3 * two->nt + i] = k->t[i] + two->n; two->n += k->n; two->nt += k->nt;
        }
        return two;
    }
    BdMesh *k = bd_clip(m, s, cell, q->c->name); q->pin = BD_NEW(char, k->n); bd_adjacency(k);
    if (q->c->type == 1) for (int i = 0; i < 3 * k->nt; i++) if (k->adj[i] < 0) for (int e = 0; e < 2; e++) { const int v = k->t[e ? (i % 3 == 2 ? i - 2 : i + 1) : i]; double L; const double t = bd_torso_t(r, k->p[v], &L); if (fabs(t - q->c->low) * L < 0.02 || (q->tuck && t < 0)) q->pin[v] = 1; }        /* cintura presa; barra presa dentro da bota */
    return k;
}
/* apoio do corpo na direcao d, entre as alturas y0 e y1, sem bracos nem cabeca */
static double bd_support(const BdRig *r, BdV c, BdV d, double y0, double y1, int cape) { double b = 0; for (int v = 0; v < r->m->n; v++) { const int ro = r->vr[v] / 2; if (r->m->p[v].y < y0 || r->m->p[v].y > y1 || ro == BR_UPARM || ro == BR_FOREARM || ro == BR_HAND || ro == BR_HEAD || (cape && ro == BR_FOOT)) continue; const double x = bv_dot(bv_sub(r->m->p[v], c), d); if (x > b) b = x; } return b; }
static BdMesh *bd_wear_rings(const BdRig *r, BdPiece *q, double cell, double under) {
    const int cape = q->c->type == 3; const BdLimb *th = &r->limb[BR_THIGH][0], *sh = &r->limb[BR_SHIN][0], *ar = &r->limb[BR_UPARM][0]; double L; if (!th->seen || !sh->seen || !ar->seen) bd_fail("remove this piece: it needs an upright body with legs", "\"wear\": %s does not fit this body", q->c->name);
    const BdV h = r->limb[BR_HIPS][0].a, nk = r->limb[BR_NECK][0].a; bd_torso_t(r, h, &L); if (fabs(nk.y - h.y) < 0.6 * L) bd_fail("remove this piece: it needs an upright body with legs", "\"wear\": %s does not fit this body", q->c->name);
    const double y0 = cape ? ar->a.y + 0.2 * ar->r : h.y + q->c->low * (nk.y - h.y), y1 = q->sleeve <= 1 ? th->a.y + (sh->a.y - th->a.y) * q->sleeve : sh->a.y + (sh->b.y - sh->a.y) * (q->sleeve - 1); const BdV c = bv(0, 0, cape ? ar->a.z : h.z);
    const double arc = cape ? 140 * BD_PI / 180 : 2 * BD_PI; const int rows = (int)ceil((y0 - y1) / cell); int cols = 0; BdMesh *m = BD_NEW(BdMesh, 1); double *R = NULL; if (rows < 2) bd_fail("use \"length\":1", "\"wear\": %s has no length", q->c->name);
    for (int j = 0; j <= rows; j++) {
        const double y = y0 + (y1 - y0) * j / rows;
        if (!j) { cols = (int)ceil(arc * (0.16 + (cape ? 0.10 : 0.05)) * r->height / 1.75 / cell); if (cols < 8) cols = 8; R = BD_NEW(double, cols + 1); m->p = BD_NEW(BdV, (rows + 1) * (cols + 1)); q->pin = BD_NEW(char, (rows + 1) * (cols + 1)); }
        for (int i = 0; i < cols + cape; i++) {
            const double a = arc * i / cols + (cape ? 110 * BD_PI / 180 : 0); const BdV d = bv(sin(a), 0, cos(a)); const double b = bd_support(r, c, d, y - 0.6 * cell, y + 0.6 * cell, cape) + (j || cape ? 0.015 + under : 0.007);      /* angulo 180 = costas */
            R[i] = j ? (b > R[i] ? b : R[i]) + q->off * (y0 - y1) / rows : b; if (!j) q->pin[m->n] = 1; m->p[m->n++] = bv(c.x + d.x * R[i], y, c.z + d.z * R[i]);
        }
    }
    const int w = cols + cape; m->t = BD_NEW(int, 6 * rows * cols);
    for (int j = 0; j < rows; j++) for (int i = 0; i < cols; i++) { const int a = j * w + i, b = j * w + (i + 1) % w, e = a + w, f = b + w; const int k[2][6] = {{a, e, f, a, f, b}, {a, e, b, b, e, f}}; memcpy(m->t + 3 * m->nt, k[(i + j) & 1], sizeof k[0]); m->nt += 2; }
    return m;
}
/* pesos da peca: os do ponto da pele mais proximo, alisados pela malha; ficam os 4 maiores */
static void bd_transfer(const BdRig *r, const BdBvh *b, const BdMesh *m, int smooth, int **ojt, double **ow) {
    double *W = BD_NEW(double, m->n * r->nj), *T = BD_NEW(double, m->n * r->nj); const BdNbr nb = bd_neighbors(m); int *jt = BD_NEW(int, m->n * BD_K); double *w = BD_NEW(double, m->n * BD_K); const size_t row = sizeof(double) * (size_t)r->nj;
    for (int v = 0; v < m->n; v++) { BdHit h; if (!bd_nearest(b, m->p[v], 10, &h)) continue; for (int c = 0; c < 3; c++) { const int s = r->m->t[3 * h.tri + c]; for (int k = 0; k < BD_K; k++) W[v * r->nj + r->m->jt[s * BD_K + k]] += h.b[c] * r->m->w[s * BD_K + k]; } }
    for (int it = 0; it < smooth; it++) { for (int v = 0; v < m->n; v++) { double *t = T + v * r->nj; memcpy(t, W + v * r->nj, row); const int n = nb.off[v + 1] - nb.off[v]; for (int k = nb.off[v]; k < nb.off[v + 1]; k++) for (int j = 0; j < r->nj; j++) t[j] += W[nb.v[k] * r->nj + j]; for (int j = 0; j < r->nj; j++) t[j] /= n + 1; } double *x = W; W = T; T = x; }
    for (int v = 0; v < m->n; v++) { double *t = W + v * r->nj, s = 0; for (int k = 0; k < 4; k++) { int a = 0; for (int j = 1; j < r->nj; j++) if (t[j] > t[a]) a = j; if (t[a] < 1e-4) break; jt[v * BD_K + k] = a; w[v * BD_K + k] = t[a]; s += t[a]; t[a] = 0; } if (s <= 0) w[v * BD_K] = s = 1; for (int k = 0; k < 4; k++) w[v * BD_K + k] /= s; }
    bd_free(W); bd_free(T); bd_free(nb.off); bd_free(nb.v); *ojt = jt; *ow = w;
}
