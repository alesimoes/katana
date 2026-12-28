/* ---------- body/deform_soft.c: musculo e gordura por cima do skinning ----------
 * Musculo em fuso de volume constante entre a origem e a insercao: Scheepers, Parent, Carlson e May, "Anatomy-Based Modeling of the
 * Human Musculature" (1997); Wilhelms e Van Gelder, "Anatomically Based Modeling" (1997). Encurtou, engrossa: r = r0 sqrt(L0 / L).
 * Gordura: camada elastica presa ao que esta embaixo. Uma camada de espessura t, densidade rho e cisalhamento G balanca com
 * w = sqrt(G / rho) / t e cede rho g t^2 / G de lado; a solucao do oscilador amortecido e a exata, por trecho de forca constante.
 * Os musculos vem de extras.body.muscles e a gordura de _FAT (docs/body/rig.md); sem eles, das tabelas pequenas daqui. */
#define BD_FAT_RHO 920.0       /* kg/m3 */
#define BD_FAT_G   1000.0      /* Pa: tecido adiposo mole, valor escolhido na ordem de grandeza dos ensaios publicados */
static const struct { int ra; double ta; int rb; double tb; double z, x, size; } g_bd_muscle[] = {       /* parte e posicao da origem e da insercao; lado (z frente, x para fora); ventre / raio do membro */
    {BR_UPARM, 0.12, BR_FOREARM, 0.12, 1, 0, 0.48}, {BR_UPARM, 0.12, BR_FOREARM, 0.02, -1, 0, 0.50}, {BR_UPARM, 0.92, BR_FOREARM, 0.75, 0.7, 0.5, 0.42},
    {BR_THIGH, 0.08, BR_SHIN, 0.06, 1, 0, 0.52}, {BR_THIGH, 0.10, BR_SHIN, 0.08, -1, 0, 0.45}, {BR_THIGH, 0.96, BR_SHIN, 0.62, -1, 0, 0.50}};
typedef struct { int j0, j1; BdV p0, p1, off; double L0, r0; int first, n; } BdMus;      /* pontos na pose de ligacao; off: da junta j1 ao ponto mais perto da linha */
typedef struct { int v; double w; } BdInf;                                                /* vertice sobre o ventre e quanto do engrossamento chega nele */
typedef struct { BdMus *mu; int nmu, cmu; BdInf *inf; int ninf, cinf; double *fat, *relief; BdV *u, *vel, *ys, *yv; double muscle; int started; BdNbr nb; double edge; } BdSoft;

static BdV bd_limb_pt(const BdRig *r, int role, int s, double t) { const BdLimb *l = &r->limb[role][s]; return bv_lerp(l->a, l->b, t); }
static int bd_limb_joint(const BdRig *r, int role, int s) { for (int j = 0; j < r->nj; j++) if (r->role[j] == role && r->side[j] == s) return j; return 0; }
/* comprimento na pose atual: reta entre os pontos levados pelos ossos; se a reta entra na junta (extensor na flexao), contorna-a */
static double bd_muscle_len(const BdRig *r, const BdMus *m) {
    const BdV a = bm_pt(&r->jm[m->j0], m->p0), b = bm_pt(&r->jm[m->j1], m->p1); const double lo = bv_len(m->off); if (m->j0 == m->j1 || lo < 1e-4) return bv_dist(a, b);
    const BdV c = bm_pt(&r->jm[m->j1], bd_joint_bind(r, m->j1)), dir = bq_rot(bq_slerp(r->jq[m->j0], r->jq[m->j1], 0.5), bv_mul(m->off, 1 / lo)), d = bv_sub(b, a); const BdV q = bv_mad(a, d, bd_clamp(bv_dot(bv_sub(c, a), d) / (bv_dot(d, d) + 1e-12), 0, 1));
    if (bv_dot(bv_sub(q, c), dir) >= lo * 0.98) return bv_dist(a, b);
    const BdV via = bv_mad(c, dir, lo); return bv_dist(a, via) + bv_dist(via, b);
}
static double bd_spindle(double r0, double L0, double L) { return r0 * sqrt(bd_clamp(L0 / L, 0.6, 1.9)); }
static void bd_mus_add(BdSoft *s, const BdRig *r, int j0, int j1, BdV p0, BdV p1, double r0) {
    BdMus m; memset(&m, 0, sizeof m); m.j0 = j0; m.j1 = j1; m.p0 = p0; m.p1 = p1; m.r0 = r0; const BdV c = bd_joint_bind(r, j1), d = bv_sub(p1, p0); const double l2 = bv_dot(d, d); if (l2 < 1e-6 || r0 < 1e-4) return;
    m.L0 = sqrt(l2); const BdV q = bv_mad(p0, d, bd_clamp(bv_dot(bv_sub(c, p0), d) / l2, 0, 1)); m.off = bv_sub(q, c); m.first = s->ninf; const BdMesh *k = r->m;
    for (int v = 0; v < k->n; v++) {
        const double t = bv_dot(bv_sub(k->p[v], p0), d) / l2; if (t <= 0 || t >= 1) continue; const BdV o = bv_sub(k->p[v], bv_mad(p0, d, t)); const double dist = bv_len(o); if (dist > 4 * r0 + 0.05) continue;
        const double e = sqrt(1 - (2 * t - 1) * (2 * t - 1)), gap = dist - r0 * e - s->fat[v], fade = 0.6 * r0 + 0.004, face = dist > 1e-6 ? bv_dot(o, k->vn[v]) / dist : 1, w = e * (gap > 0 ? exp(-(gap / fade) * (gap / fade)) : 1) * bd_smooth(0.2, 0.8, face);
        if (w > 0.02) { BD_PUSH(s->inf, s->ninf, s->cinf); s->inf[s->ninf].v = v; s->inf[s->ninf++].w = w; }
    }
    m.n = s->ninf - m.first; if (m.n) { BD_PUSH(s->mu, s->nmu, s->cmu); s->mu[s->nmu++] = m; }
}
static const BdJ *bd_body_extras(const BdRig *r) { const BdJ *n = bj_get(r->g->root, "nodes"); for (int i = 0; n && i < n->nv; i++) { const BdJ *b = bj_get(bj_get(n->v[i], "extras"), "body"); if (b) return b; } return NULL; }
/* fat: gordura do pedido, relativa a 0,2 (so quando o arquivo nao traz _FAT); muscle: ganho do relevo (1 = volume constante) */
static BdSoft *bd_soft_new(const BdRig *r, double fat, double muscle) {
    static const double th[BR_N] = {0, 0.026, 0.024, 0.016, 0.006, 0.003, 0.010, 0.011, 0.006, 0.002, 0.017, 0.008, 0.003, 0.003};     /* m, corpo de 1,75 m com 20% de gordura; escolhidos */
    BdSoft *s = BD_NEW(BdSoft, 1); const BdMesh *m = r->m; s->muscle = muscle; s->fat = BD_NEW(double, m->n); s->relief = BD_NEW(double, m->n); s->u = BD_NEW(BdV, m->n); s->vel = BD_NEW(BdV, m->n); s->ys = BD_NEW(BdV, m->n); s->yv = BD_NEW(BdV, m->n);
    s->nb = bd_neighbors(m); double L = 0; int c = 0; for (int v = 0; v < m->n; v++) for (int q = s->nb.off[v]; q < s->nb.off[v + 1]; q++) { L += bv_dist(m->p[v], m->p[s->nb.v[q]]); c++; } s->edge = L / (c ? c : 1);
    const double k = fat / 0.2 * r->height / 1.75; double *tmp = BD_NEW(double, m->n);
    for (int v = 0; v < m->n; v++) { if (r->fat) { s->fat[v] = r->fat[v]; continue; } double t = 0; for (int q = 0; q < BD_K; q++) { const int j = m->jt[v * BD_K + q]; if (m->w[v * BD_K + q] > 0) { const double x = th[r->role[j]] * k, lim = 0.4 * r->limb[r->role[j]][r->side[j]].r; t += m->w[v * BD_K + q] * (x < lim ? x : lim); } } s->fat[v] = t; }
    if (!r->fat) for (int it = 0; it < 6; it++) { for (int v = 0; v < m->n; v++) { double a = s->fat[v]; int n = 1; for (int q = s->nb.off[v]; q < s->nb.off[v + 1]; q++) { a += s->fat[s->nb.v[q]]; n++; } tmp[v] = a / n; } memcpy(s->fat, tmp, sizeof(double) * (size_t)m->n); }
    bd_free(tmp); const BdJ *ms = bj_get(bd_body_extras(r), "muscles");
    for (int i = 0; ms && i < ms->nv; i++) {
        int j0 = -1, j1 = -1; const char *a = bj_s(ms->v[i], "from", ""), *b = bj_s(ms->v[i], "to", ""); for (int j = 0; j < r->nj; j++) { const char *n = bj_s(bj_at(bj_get(r->g->root, "nodes"), r->jn[j]), "name", ""); if (!strcmp(n, a)) j0 = j; if (!strcmp(n, b)) j1 = j; } if (j0 < 0 || j1 < 0) continue;
        BdM w0, w1; bm_inv(&r->ibm[j0], &w0); bm_inv(&r->ibm[j1], &w1); bd_mus_add(s, r, j0, j1, bm_pt(&w0, bj_v3(ms->v[i], "p0", bv(0, 0, 0))), bm_pt(&w1, bj_v3(ms->v[i], "p1", bv(0, 0, 0))), bj_d(ms->v[i], "belly_m", 0));
    }
    if (!s->nmu) for (size_t i = 0; i < sizeof g_bd_muscle / sizeof *g_bd_muscle; i++) for (int e = 0; e < 2; e++) {
        const int a = g_bd_muscle[i].ra, b = g_bd_muscle[i].rb; if (!r->limb[a][e].seen || !r->limb[b][e].seen) continue; const BdV d = bv_norm(bv(g_bd_muscle[i].x * (e ? -1 : 1), 0, g_bd_muscle[i].z));
        bd_mus_add(s, r, bd_limb_joint(r, a, e), bd_limb_joint(r, b, e), bv_mad(bd_limb_pt(r, a, e, g_bd_muscle[i].ta), d, 0.45 * r->limb[a][e].r), bv_mad(bd_limb_pt(r, b, e, g_bd_muscle[i].tb), d, 0.45 * r->limb[b][e].r), g_bd_muscle[i].size * r->limb[a][e].r);
    }
    return s;
}
/* relevo dos musculos na pose atual, somado a pos ao longo da normal n; a gordura espalha o relevo por uma distancia igual a espessura */
static void bd_muscle_apply(BdSoft *s, const BdRig *r, BdV *pos, const BdV *n) {
    const BdMesh *m = r->m; memset(s->relief, 0, sizeof(double) * (size_t)m->n); if (s->muscle <= 0) return;
    for (int i = 0; i < s->nmu; i++) { const BdMus *u = s->mu + i; const double dr = (bd_spindle(u->r0, u->L0, bd_muscle_len(r, u)) - u->r0) * s->muscle; if (fabs(dr) > 1e-6) for (int k = u->first; k < u->first + u->n; k++) { double *q = s->relief + s->inf[k].v; const double x = dr * s->inf[k].w; if (fabs(x) > fabs(*q)) *q = x; } }        /* musculos sobrepostos: vale o maior, nao a soma */
    double mt = 0; for (int v = 0; v < m->n; v++) mt += s->fat[v] / m->n; const int it = (int)bd_clamp(1.5 * mt * mt / (s->edge * s->edge) + 1, 1, 12); double *tmp = BD_NEW(double, m->n);
    for (int k = 0; k < it; k++) { for (int v = 0; v < m->n; v++) { double a = 0; int c = 0; for (int q = s->nb.off[v]; q < s->nb.off[v + 1]; q++) { a += s->relief[s->nb.v[q]]; c++; } const double w = bd_clamp(s->fat[v] / s->edge, 0, 0.5); tmp[v] = c ? s->relief[v] * (1 - w) + w * a / c : 0; } memcpy(s->relief, tmp, sizeof(double) * (size_t)m->n); }
    bd_free(tmp); for (int v = 0; v < m->n; v++) pos[v] = bv_mad(pos[v], n[v], s->relief[v]);
}
/* oscilador amortecido x'' + 2 z w x' + w^2 x = f, passo exato (z < 1) */
static void bd_osc(double *x, double *v, double f, double w, double z, double dt) { const double eq = f / (w * w), wd = w * sqrt(1 - z * z), e = exp(-z * w * dt), c = cos(wd * dt), s = sin(wd * dt), a = *x - eq, b = (*v + z * w * a) / wd; *x = eq + e * (a * c + b * s); *v = e * ((b * wd - z * w * a) * c - (a * wd + z * w * b) * s); }
/* balanco da gordura: pos e o alvo (pele presa ao osso e ao musculo) e volta deformado. A malha ja foi modelada com o peso
 * da pose de ligacao, por isso so entra a diferenca entre a gravidade de agora e a de la, no referencial da pele. */
static void bd_fat_apply(BdSoft *s, const BdRig *r, BdV *pos, const BdV *n, double dt) {
    const BdMesh *m = r->m; const BdV g = bv(0, -9.81, 0);
    for (int v = 0; v < m->n; v++) {
        const double t = s->fat[v]; if (t < 0.002) continue; const BdV y = pos[v]; const BdQ q = bd_blend_q(r, m->jt + v * BD_K, m->w + v * BD_K); BdV yv = s->started ? bv_mul(bv_sub(y, s->ys[v]), 1 / dt) : bv(0, 0, 0), acc = s->started > 1 ? bv_mul(bv_sub(yv, s->yv[v]), 1 / dt) : bv(0, 0, 0);
        s->ys[v] = y; s->yv[v] = yv; const double al = bv_len(acc); if (al > 60) acc = bv_mul(acc, 60 / al);
        const BdV f = bv_sub(bv_sub(g, bq_rot(q, g)), acc); const double w = sqrt(BD_FAT_G / BD_FAT_RHO) / t; const BdV nn = n[v], t1 = bv_perp(nn), t2 = bv_cross(nn, t1), ax[3] = {t1, t2, nn}; BdV u = bv(0, 0, 0), uv = u;
        for (int k = 0; k < 3; k++) { double x = bv_dot(s->u[v], ax[k]), d = bv_dot(s->vel[v], ax[k]); bd_osc(&x, &d, bv_dot(f, ax[k]), k == 2 ? 3 * w : w, 0.25, dt); x = bd_clamp(x, -0.5 * t, 0.5 * t); u = bv_mad(u, ax[k], x); uv = bv_mad(uv, ax[k], d); }        /* na normal a camada e quase incompressivel: bem mais dura */
        s->u[v] = u; s->vel[v] = uv; pos[v] = bv_add(y, u);
    }
    if (s->started < 2) s->started++;
}
