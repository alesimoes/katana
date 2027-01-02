/* ---------- studio/motion/grip.c: a pegada, medida na pele da propria mao (docs/studio/motion.md) ----------
 * O cabo e um cilindro encostado na palma, atravessado nela, e cada dedo fecha ate a pele dele encostar no cabo: as tres dobras sao procuradas juntas,
 * com a pele de cada falange como ela e. O polegar fecha por ultimo, pela frente do cabo, por cima dos outros dedos. Serve para mao fina ou grossa,
 * nossa ou de outro esqueleto; mao sem pele nos dedos fica com a conta pelos ossos (mv_fingers). A conta e feita uma vez por cabo e guardada. */
#define MVH_MM 1000.0
typedef struct { const MvRig *r; const MvSkinHand *k; int s; double R, ks; SiV c, ax, lat; SiV cap[12][2]; int nc; } MvhJob;
static double mvh_off(const MvhJob *j, SiV x) { const SiV v = si_sub(x, j->c); return si_len(si_sub(v, si_mul(j->ax, si_dot(v, j->ax)))) - j->R; }      /* da pele a superficie do cabo */
/* ate max pontos bem espalhados de p */
static int mvh_thin(SiV *p, int n, int max) {
    if (n <= max) return n;
    double *d = xalloc((size_t)n, sizeof *d); for (int i = 0; i < n; i++) d[i] = 1e9;
    for (int k = 0; k < max; k++) { int b = k; if (k) for (int i = k; i < n; i++) if (d[i] > d[b]) b = i; const SiV t = p[k]; p[k] = p[b]; p[b] = t; d[b] = d[k]; for (int i = k + 1; i < n; i++) d[i] = si_min(d[i], si_len(si_sub(p[i], p[k]))); } free(d); return max;
}
/* a pele de cada osso da mao, no descanso, a partir do osso (palma: a partir do pulso). Ponto que nenhum triangulo usa nao conta: a mao trocada deixa os antigos no arquivo */
static void mvh_hand(MvRig *r, const SiModel *m) {
    char *used = xalloc((size_t)m->nv + 1, 1); for (int i = 0; i < m->nt; i++) for (int k = 0; k < 3; k++) used[m->T[i].v[k]] = 1; SiV *p = xalloc((size_t)m->nv + 1, sizeof *p);
    for (int s = 0; s < 2; s++) { MvSkinHand *h = &r->skin[s]; const int hb = r->map[s ? SH_RHAND : SH_LHAND]; h->ok = 1;
        for (int g = 0; g < 16; g++) { const int b = g == 15 ? hb : r->fin[s][g / 3][g % 3]; int n = 0; if (b >= 0) for (int i = 0; i < m->nv; i++) { const SiVx *x = &m->V[i]; double w = 0; if (!used[i]) continue; for (int e = 0; e < 4; e++) if (x->w[e] > 0 && x->j[e] == b) w += x->w[e]; if (w <= 0.6) continue;
                const SiV o = si_sub(si_sub(si_f3(x->p), si_v(0, r->gy, 0)), r->J[b]); if (g == 15 && (si_dot(o, r->pn[s]) < 0.005 || si_dot(o, r->hd[s]) < 0.2 * r->knuck[s] || si_len(o) > 1.6 * r->knuck[s])) continue; p[n++] = o; }
            if (g == 15) { h->np = mvh_thin(p, n, MV_PALMN); memcpy(h->palm, p, (size_t)h->np * sizeof *p); if (n < 8) h->ok = 0; } else { h->n[g] = mvh_thin(p, n, MV_PADN); memcpy(h->pad[g], p, (size_t)h->n[g] * sizeof *p); if (n < 5) h->ok = 0; } }
        /* o cabo encosta na palma: o eixo fica onde o primeiro ponto dela toca um cabo comum, atravessado como numa espada */
        if (h->ok) { const double t = 24 * MV_DG, R = 0.0145; const SiV ax = si_add(si_mul(r->th[s], cos(t)), si_mul(r->hd[s], sin(t))), lat = si_sub(si_mul(r->hd[s], cos(t)), si_mul(r->th[s], sin(t))), c = si_mul(r->hd[s], MV_GRASP * r->knuck[s]); double z = -1;
            for (int i = 0; i < h->np; i++) { const SiV v = si_sub(h->palm[i], c); const double d = si_dot(v, lat); if (fabs(d) < R && fabs(si_dot(v, ax)) < 0.45 * r->knuck[s]) z = si_max(z, si_dot(v, r->pn[s]) + sqrt(R * R - d * d) - R); } if (z > 0.003 && z < 0.05) h->deep = z - 0.0020 /* a carne cede um pouco */; else h->ok = 0; }
    }
    free(used); free(p);
}
/* dobras a: para onde vai cada falange do dedo f (giro e lugar, na mao em descanso) */
static void mvh_bend(const MvhJob *j, int f, SiQ q0, SiV ax, SiV ax2, const double *a, SiQ *q, SiV *at) {
    const int *b = j->r->fin[j->s][f]; SiV p = si_sub(j->r->J[b[0]], j->r->J[j->r->map[j->s ? SH_RHAND : SH_LHAND]]); SiQ g = q0;
    for (int k = 0; k < 3; k++) { g = si_qmul(si_qaxis(k ? ax2 : ax, a[k] * MV_DG), g); q[k] = si_qnorm(g); at[k] = p; if (k < 2) p = si_add(p, si_qrot(g, si_sub(j->r->J[b[k + 1]], j->r->J[b[k]]))); }
}
static double mvh_gap(const MvhJob *j, int f, int k, SiQ q, SiV at) { double g = 1; for (int i = 0; i < j->k->n[3 * f + k]; i++) g = si_min(g, mvh_off(j, si_add(at, si_qrot(q, j->k->pad[3 * f + k][i])))); return g * MVH_MM + 0.7; }      /* 0,7 mm de carne apertada */
/* o dedo f com as dobras a: 0 e a pele de cada falange no cabo, a ponta na frente dele e fora da palma */
static double mvh_cost(const MvhJob *j, int f, SiQ q0, SiV ax, const double *a, double stop) {
    static const double K[3] = {0.3, 1, 1}; const MvRig *r = j->r; const SiV pn = r->pn[j->s]; SiQ q[3]; SiV at[3]; mvh_bend(j, f, q0, ax, ax, a, q, at); const SiV d = si_unit(si_sub(r->J[r->fin[j->s][f][2]], r->J[r->fin[j->s][f][1]])); double e = 0.002 * (a[1] - 1.5 * a[2]) * (a[1] - 1.5 * a[2]), x = si_max(0, a[0] - 80); e += 0.004 * x * x;
    SiV t = si_sub(si_add(at[2], si_mul(si_qrot(q[2], d), 0.012 * j->ks)), j->c); t = si_sub(t, si_mul(j->ax, si_dot(t, j->ax))); x = si_max(0, -MVH_MM * si_dot(t, pn)); e += 0.5 * x * x; x = MVH_MM * si_len(si_sub(t, si_mul(si_sub(si_mul(pn, 0.55), si_mul(j->lat, 0.83)), j->R + 0.008 * j->ks))); e += 0.015 * x * x;
    /* a ponta acompanha a volta do cabo em vez de sair reta dele */
    { double tip = 0; for (int i = 0; i < j->k->n[3 * f + 2]; i++) tip = si_max(tip, si_len(j->k->pad[3 * f + 2][i])); x = MVH_MM * mvh_off(j, si_add(at[2], si_mul(si_qrot(q[2], d), tip - 0.006 * j->ks))) - 7 * j->ks; e += 0.5 * x * x; x = MVH_MM * mvh_off(j, at[2]) - 8 * j->ks; e += 0.15 * x * x; }
    for (int k = 0; k < 3 && e < stop; k++) { x = mvh_gap(j, f, k, q[k], at[k]); e += x * x * (x < 0 ? 6 : K[k]); } if (e >= stop) return e;
    x = 1; for (int i = 0; i < j->k->n[3 * f + 2]; i++) { const SiV v = si_add(at[2], si_qrot(q[2], j->k->pad[3 * f + 2][i])); for (int n = 0; n < j->k->np; n++) x = si_min(x, si_len(si_sub(v, j->k->palm[n]))); } x = si_max(0, 4 - MVH_MM * x); return e + 4 * x * x;
}
static double mvh_segd(const MvhJob *j, SiV x) { double d = 1; for (int i = 0; i < j->nc; i++) { const SiV a = j->cap[i][0], ab = si_sub(j->cap[i][1], a); d = si_min(d, si_len(si_sub(x, si_add(a, si_mul(ab, si_clamp(si_dot(si_sub(x, a), ab) / si_max(si_dot(ab, ab), 1e-9), 0, 1)))))); } return d; }
typedef struct { SiQ q[3]; SiV at[3]; } MvhThumb;
static double mvh_thumb(const MvhJob *j, const double *a, double stop, MvhThumb *o) {      /* a: dobra e abertura da base, dobra do meio e da ponta */
    static const double K[3] = {0, 0.05, 0.5}; const MvRig *r = j->r; const int *b = r->fin[j->s][0]; const SiV d1 = si_sub(r->J[b[1]], r->J[b[0]]), d2 = si_sub(r->J[b[2]], r->J[b[1]]), pn = r->pn[j->s]; SiV fx = si_cross(d1, d2); fx = si_len(fx) < 0.05 * si_len(d1) * si_len(d2) ? si_mul(mv_orth(r->th[j->s], d1), j->s ? 1 : -1) : si_unit(fx); const SiV sd = si_unit(si_cross(fx, d1));
    const SiQ q0 = si_qaxis(sd, a[1] * MV_DG); const SiV f2 = si_qrot(si_qmul(si_qaxis(fx, a[0] * MV_DG), q0), fx); const double v[3] = {a[0], a[2], a[3]}; mvh_bend(j, 0, q0, fx, f2, v, o->q, o->at);
    double tip = 0; for (int i = 0; i < j->k->n[2]; i++) tip = si_max(tip, si_len(j->k->pad[2][i])); const SiV goal = si_add(si_add(j->c, si_mul(j->ax, 0.020 * j->ks)), si_add(si_mul(pn, j->R + 0.009 * j->ks), si_mul(r->hd[j->s], 0.004 * j->ks)));
    double x = MVH_MM * si_len(si_sub(si_add(o->at[2], si_mul(si_qrot(o->q[2], si_unit(d2)), 0.75 * tip)), goal)), e = 0.08 * x * x + 0.006 * (a[0] * a[0] + a[1] * a[1]) + 0.01 * (a[2] - a[3]) * (a[2] - a[3]);
    for (int k = 0; k < 3 && e < stop; k++) { double g = 1, z = 1; for (int i = 0; i < j->k->n[k]; i++) { const SiV p = si_add(o->at[k], si_qrot(o->q[k], j->k->pad[k][i])); g = si_min(g, mvh_off(j, p)); z = si_min(z, mvh_segd(j, p)); } g = g * MVH_MM + 0.7; e += g * g * (g < 0 ? 6 : K[k]); z = si_min(0, MVH_MM * (z - 0.0075 * j->ks)); e += 5 * z * z; } return e;
}
/* os quinze giros da mao fechada num cabo de raio thick, inclinado slope na palma; NULL: a mao nao tem pele para medir */
static const SiQ *mvh_grip(const MvRig *cr, int s, double thick, double slope) {
    MvRig *r = (MvRig *)cr; MvSkinHand *h = &r->skin[s]; if (!h->ok || thick <= 0) return NULL; for (int i = 0; i < h->nkeep; i++) if (fabs(h->keep[i].thick - thick) < 1e-5 && fabs(h->keep[i].slope - slope) < 1e-4) return h->keep[i].q;
    const int z = h->nkeep < MV_KEEP ? h->nkeep++ : (h->turn++ % MV_KEEP); SiQ *out = h->keep[z].q; h->keep[z].thick = thick; h->keep[z].slope = slope;
    static MvhJob job; MvhJob *j = &job; memset(j, 0, sizeof *j); j->r = r; j->k = h; j->s = s; j->R = thick; j->ks = r->knuck[s] / 0.1; j->c = mv_palm(r, s, thick, 0); j->ax = si_unit(si_add(r->th[s], si_mul(r->hd[s], slope))); j->lat = mv_orth(r->hd[s], j->ax);
    const SiV hd = r->hd[s], th = r->th[s], pn = r->pn[s], H = r->J[r->map[s ? SH_RHAND : SH_LHAND]]; const double sg = s ? 1 : -1, mid = si_dot(si_sub(r->J[r->fin[s][2][0]], H), th); static const double SIDE[5] = {0, 0.0185, 0, -0.0175, -0.0335};
    for (int f = 1; f < 5; f++) {      /* lean: os dedos abertos do descanso se juntam; o eixo da dobra fica entre o da mao e o do cabo */
        const int *b = r->fin[s][f]; const SiV s0 = si_sub(r->J[b[1]], r->J[b[0]]), ax = si_mul(si_unit(si_add(th, j->ax)), sg); const double l0 = si_len(s0), lean = si_clamp(((mid + SIDE[f] * j->ks - si_dot(si_sub(r->J[b[0]], H), th)) / l0 - si_dot(s0, th) / l0) / MV_DG, -10, 14); const SiQ q0 = si_qaxis(pn, -sg * lean * MV_DG); static const double TOP[3] = {95, 110, 80}; double a[3] = {0, 0, 0}, best = 1e18;
        for (double x = 0; x <= 95; x += 16) for (double y = 0; y <= 110; y += 16) for (double w = 0; w <= 80; w += 16) { const double v[3] = {x, y, w}, e = mvh_cost(j, f, q0, ax, v, best); if (e < best) { best = e; memcpy(a, v, sizeof a); } }
        for (double st = 8; st >= 0.5;) { int hit = 0; for (int k = 0; k < 3; k++) for (int u = -1; u < 2; u += 2) { double v[3]; memcpy(v, a, sizeof v); v[k] = si_clamp(v[k] + u * st, 0, TOP[k]); const double e = mvh_cost(j, f, q0, ax, v, best); if (e < best - 1e-9) { best = e; memcpy(a, v, sizeof a); hit = 1; } } if (!hit) st /= 2; }
        SiV at[3]; mvh_bend(j, f, q0, ax, ax, a, out + 3 * f, at); double tip = 0; for (int i = 0; i < h->n[3 * f + 2]; i++) tip = si_max(tip, si_len(h->pad[3 * f + 2][i])); const SiV d = si_unit(si_sub(r->J[b[2]], r->J[b[1]])); for (int k = 0; k < 3; k++) { j->cap[j->nc][0] = at[k]; j->cap[j->nc++][1] = k < 2 ? at[k + 1] : si_add(at[2], si_mul(si_qrot(out[3 * f + 2], d), si_max(0.002, tip - 0.006 * j->ks))); }
    }
    (void)hd; { static const double LO[4] = {-45, -45, -10, -5}, HI[4] = {45, 45, 60, 80}; double a[4] = {0, 0, 0, 0}, best = 1e18; MvhThumb t;
        for (double x = -40; x <= 40; x += 20) for (double y = -40; y <= 40; y += 20) for (double u = 0; u <= 60; u += 20) for (double w = 0; w <= 80; w += 20) { const double v[4] = {x, y, u, w}, e = mvh_thumb(j, v, best, &t); if (e < best) { best = e; memcpy(a, v, sizeof a); } }
        for (double st = 10; st >= 0.5;) { int hit = 0; for (int k = 0; k < 4; k++) for (int u = -1; u < 2; u += 2) { double v[4]; memcpy(v, a, sizeof v); v[k] = si_clamp(v[k] + u * st, LO[k], HI[k]); const double e = mvh_thumb(j, v, best, &t); if (e < best - 1e-9) { best = e; memcpy(a, v, sizeof a); hit = 1; } } if (!hit) st /= 2; }
        mvh_thumb(j, a, 1e18, &t); memcpy(out, t.q, sizeof t.q); }
    return out;
}
/* a pegada num cabo de inclinacao slope. vary: a mao anda no cabo de quadro em quadro; a pegada vem entre duas ja resolvidas, sem tranco nem conta nova */
static int mvh_close(const MvRig *r, int s, double thick, double slope, int vary, SiQ *q) {
    if (!vary) { const SiQ *a = mvh_grip(r, s, thick, slope); if (a) memcpy(q, a, 15 * sizeof *q); return a != NULL; }
    const double g = 0.25, k = floor(slope / g), t = slope / g - k; const SiQ *a = mvh_grip(r, s, thick, k * g); if (!a) return 0; memcpy(q, a, 15 * sizeof *q); if (t < 1e-3) return 1;
    a = mvh_grip(r, s, thick, (k + 1) * g); for (int i = 0; i < 15; i++) q[i] = mv_slerp(q[i], a[i], t); return 1;
}
