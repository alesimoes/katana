/* ---------- studio/motion/quiver.c: a aljava nas costas: uma peca a parte, presa no osso do peito (docs/studio/motion.md) ----------
 * A peca vem em pe, a boca para cima e a frente para +Z. O lugar sai do corpo: a boca atras do ombro direito, onde a mao busca a flecha, inclinada para o
 * quadril esquerdo, encostada no ponto mais saliente das costas (gola de pele, armadura) sem entrar nele. O cabelo que balanca desvia dela (swing.c). */
enum { MQV_N = 128 };      /* celulas de 1 cm no plano das costas */
typedef struct { SiModel g; int on, bone; SiV o; SiQ q; double deep, rad, y0, y1, gap; char worst[24]; double in, top, frad, limb; char worstl[24]; int many, manyl, skin; } MvQuiver;      /* o, q: lugar no modelo, na pose de ligacao; deep: do osso ate a face de fora; rad, y0, y1: o tubo, no espaco da peca; gap: folga media ate as costas; top, frad: fim e raio das penas; in, limb: quanto o tronco e os membros entram */
/* de que parte do corpo e cada osso: 0 tronco, 1 cabeca, 2 membros e dedos, 3 cabelo e pano que balancam */
static void mqv_parts(const SiModel *m, const MvRig *r, char *k) {
    for (int i = 0; i < m->nb; i++) { const char *n = m->B[i].name; k[i] = 0; if (!strncmp(n, "hair_", 5) || !strncmp(n, "cape_", 5) || !strncmp(n, "skirt_", 6)) { k[i] = 3; continue; }
        for (int b = i; b >= 0 && !k[i]; b = m->B[b].parent) { if (b == r->map[SH_HEAD]) k[i] = 1; else if (b == r->map[SH_LUA] || b == r->map[SH_RUA] || b == r->map[SH_LUL] || b == r->map[SH_RUL]) k[i] = 2; } }
}
static int mqv_main(const SiVx *v) { int b = 0; for (int i = 1; i < 4; i++) if (v->w[i] > v->w[b]) b = i; return v->j[b]; }
/* o tubo de couro dentro da peca (as penas abrem mais que ele). O eixo dele vai para x = z = 0 e a grossura para a de uma aljava de verdade, 12 cm: a rede
 * desenha um balde. rim: altura da boca, onde a parede deixa de dar a volta e so ha varas */
static void mqv_shape(SiModel *g, double L, double k, double *rad, double *rim) {
    enum { S = 60, W = 24 }; double lo[2] = {9, 9}, hi[2] = {-9, -9}; for (int i = 0; i < g->nv; i++) { const float *p = g->V[i].p; if (p[1] < -.05 * L && p[1] > -.4 * L) for (int e = 0; e < 2; e++) { lo[e] = si_min(lo[e], p[2 * e]); hi[e] = si_max(hi[e], p[2 * e]); } }
    if (hi[0] < lo[0]) { lo[0] = lo[1] = -.06 * k; hi[0] = hi[1] = .06 * k; } const double cx = (lo[0] + hi[0]) / 2, cz = (lo[1] + hi[1]) / 2, R = si_max(.02, .96 * (hi[0] - lo[0] + hi[1] - lo[1]) / 4), f = si_clamp(.06 * k / R, .6, 1);      /* as cintas passam um pouco da parede */
    for (int i = 0; i < g->nv; i++) { g->V[i].p[0] -= (float)cx; g->V[i].p[2] -= (float)cz; }
    static char on[S][W]; memset(on, 0, sizeof on); for (int i = 0; i < g->nt; i++) { const SiV a = si_f3(g->V[g->T[i].v[0]].p), b = si_sub(si_f3(g->V[g->T[i].v[1]].p), a), c = si_sub(si_f3(g->V[g->T[i].v[2]].p), a); const int n = (int)si_clamp(si_max(si_len(b), si_len(c)) / .005, 1, 200) + 1;
        for (int u = 0; u <= n; u++) for (int v = 0; u + v <= n; v++) { const SiV p = si_add(a, si_add(si_mul(b, (double)u / n), si_mul(c, (double)v / n))); const int y = (int)((p.y / L + .5) * S), s = (int)((atan2(p.z, p.x) / SI_PI + 1) * W / 2); if (y >= 0 && y < S && fabs(hypot(p.x, p.z) - R) < .12 * R) on[y][s < 0 ? 0 : s >= W ? W - 1 : s] = 1; } }
    int top = S / 2; for (; top < S; top++) { int q = 0; for (int s = 0; s < W; s++) q += on[top][s]; if (q < W * 3 / 4) break; } *rim = ((double)top / S - .5) * L; *rad = R * f;
    for (int i = 0; i < g->nv; i++) { SiVx *v = &g->V[i]; v->p[0] *= (float)f; v->p[2] *= (float)f; SiV q = si_unit(si_v(v->n[0] / f, v->n[1], v->n[2] / f)); const double r = si_max(hypot(v->p[0], v->p[2]), 1e-6); const SiV e = si_v(v->p[0] / r, 0, v->p[2] / r); if (v->p[1] < *rim && r > .85 * *rad && si_dot(q, e) > .8) q = e; si_put3(v->n, q); }
    for (int i = 0; i < g->nm; i++) g->M[i].nscale *= .35f;      /* a parede sai em facetas, no mapa de relevo tambem: a normal do cilindro a deixa redonda */
}
static int mqv_fit(MvQuiver *u, const char *file, const MvRig *r, const SiModel *m) {
    memset(u, 0, sizeof *u); SiModel *g = &u->g; if (!si_load(file, g)) return 0; SiV lo, hi; si_box(g, &lo, &hi); const double k = si_clamp(r->H / 1.75, .4, 1.5), L = (hi.y - lo.y) * k; if (!g->nv || L < .2 || L > 1.3) { si_free(g); return si_fail("katana studio make-object aljava --way image --size 0.74 --axis height", "%.300s is not a standing quiver", file); }
    si_xform(g, (SiQ){0, 0, 0, 1}, k, si_mul(si_mix(lo, hi, .5), -k)); double rim; mqv_shape(g, L, k, &u->rad, &rim); u->y0 = -L / 2 + u->rad; u->y1 = si_max(rim, u->y0 + .01); u->top = L / 2; for (int i = 0; i < g->nv; i++) if (g->V[i].p[1] > .7 * L / 2) u->frad = si_max(u->frad, .9 * hypot(g->V[i].p[0], g->V[i].p[2])); u->bone = r->map[r->map[SH_UCHEST] >= 0 ? SH_UCHEST : r->map[SH_CHEST] >= 0 ? SH_CHEST : SH_SPINE];
    char *part = xalloc((size_t)m->nb, 1); mqv_parts(m, r, part); float *B = xalloc(MQV_N * MQV_N, sizeof *B), *Q = xalloc(MQV_N * MQV_N, sizeof *Q); const SiV sh = si_add(r->J[r->map[SH_RUA]], si_v(0, r->gy, 0)), mouth = si_v(r->J[u->bone].x + .5 * (sh.x - r->J[u->bone].x), sh.y - .01 * k, 0); const double side = sh.x < r->J[u->bone].x ? -1 : 1; double best = 1e9;
#define MQV_AT(a) ((int)floor((a) * 100 + MQV_N / 2.))
    for (int p = -30; p <= 30; p += 2) {      /* quanto o tubo acompanha a inclinacao das costas: fica o que encosta melhor */
        const SiQ q = si_qmul(si_qaxis(si_v(1, 0, 0), p * MV_DG), si_qmul(si_qaxis(si_v(0, 0, 1), -side * 24 * MV_DG), si_qaxis(si_v(0, 1, 0), SI_PI))); const SiV X = si_qrot(q, si_v(1, 0, 0)), Y = si_qrot(q, si_v(0, 1, 0)), Z = si_qrot(q, si_v(0, 0, 1)), c = si_sub(mouth, si_mul(Y, rim));
        for (int i = 0; i < MQV_N * MQV_N; i++) { B[i] = -9; Q[i] = 9; }
        for (int i = 0; i < m->nv; i++) { if (part[mqv_main(&m->V[i])] > 1) continue; const SiV d = si_sub(si_f3(m->V[i].p), c); const int a = MQV_AT(si_dot(d, X)), b = MQV_AT(si_dot(d, Y)); const float z = (float)si_dot(d, Z); for (int e = 0; e < 9; e++) { const int x = a + e % 3 - 1, y = b + e / 3 - 1; if (x >= 0 && y >= 0 && x < MQV_N && y < MQV_N && z > B[y * MQV_N + x]) B[y * MQV_N + x] = z; } }
        for (int i = 0; i < g->nv; i++) { const int a = MQV_AT(g->V[i].p[0]), b = MQV_AT(g->V[i].p[1]); const float z = g->V[i].p[2] + (g->V[i].p[1] > rim ? .025f : 0) /* pena na gola de pele: afunda um pouco */; if (a >= 0 && b >= 0 && a < MQV_N && b < MQV_N && z < Q[b * MQV_N + a]) Q[b * MQV_N + a] = z; }
        double s = -9, sum = 0; int n = 0; for (int i = 0; i < MQV_N * MQV_N; i++) if (Q[i] < 8 && B[i] > -8) s = si_max(s, B[i] - Q[i]); if (s < -8) continue; for (int i = 0; i < MQV_N * MQV_N; i++) if (Q[i] < 8 && B[i] > -8 && i / MQV_N < MQV_AT(rim)) { sum += s + Q[i] - B[i]; n++; }
        if (!n) continue; sum /= n; if (sum < best) { best = sum; u->q = q; u->o = si_add(c, si_mul(Z, s + .004)); }
    }
#undef MQV_AT
    free(part); free(B); free(Q); if (best > 8) { si_free(g); return si_fail("use a person with a skeleton", "the back of the person was not found"); } u->gap = best + .004; u->on = 1; for (int e = 0; e < 2; e++) u->deep = si_max(u->deep, r->J[u->bone].z - si_add(u->o, si_qrot(u->q, si_v(0, e ? u->y1 : u->y0, 0))).z + u->rad); return 1;
}
/* o tubo entra na conta do cabelo que balanca */
static void mqv_swing(const MvQuiver *u, const SiModel *m) { SiM *G = xalloc((size_t)m->nb, sizeof *G); si_globals(m, G); const SiM iv = si_minv(G[u->bone]); swg_load = (SwgCap){u->bone, u->bone, u->rad + .012, si_mp(&iv, si_add(u->o, si_qrot(u->q, si_v(0, u->y0, 0)))), si_mp(&iv, si_add(u->o, si_qrot(u->q, si_v(0, u->y1, 0))))}; free(G); }
/* quanto o corpo entra na aljava, em 5 instantes de cada movimento */
static void mqv_check(MvQuiver *u, const SiModel *m, const MvRig *r) {
    SiM *G = xalloc((size_t)m->nb, sizeof *G), *N = xalloc((size_t)m->nb, sizeof *N); SiV *p = xalloc((size_t)m->nv, sizeof *p); char *part = xalloc((size_t)m->nb, 1); mqv_parts(m, r, part); si_globals(m, G); const SiM iv = si_minv(G[u->bone]); const SiV o = si_mp(&iv, u->o), y = si_sub(si_mp(&iv, si_add(u->o, si_qrot(u->q, si_v(0, 1, 0)))), o);
    for (int c = 0; c < m->nc; c++) { double most = 0, mostl = 0; for (int e = 0; e < 5; e++) { si_pose(m, &m->C[c], m->C[c].dur * e / 5, N); si_skin(m, G, N, p, NULL); const SiV O = si_mp(&N[u->bone], o), Y = si_sub(si_mp(&N[u->bone], si_add(o, y)), O), a = si_add(O, si_mul(Y, u->y0)), b = si_add(O, si_mul(Y, u->y1)); double ml = 0;
        for (int i = 0; i < (u->skin ? u->skin : m->nv); i += 2) { const int limb = part[mqv_main(&m->V[i])] == 2; SiV d = si_sub(p[i], O); const double y = si_dot(d, Y), f = (y - u->y1) / si_max(u->top - u->y1, .01), in = f > 0 && f < 1 ? u->rad + (u->frad - u->rad) * f - si_len(si_sub(d, si_mul(Y, y))) : u->rad - swg_seg(p[i], a, b, &d);      /* acima da boca, o cone das penas */ if (limb) { ml = si_max(ml, in); if (in > u->limb) { u->limb = in; snprintf(u->worstl, sizeof u->worstl, "%.23s", m->C[c].name); } continue; } most = si_max(most, in); if (in > u->in) { u->in = in; snprintf(u->worst, sizeof u->worst, "%.23s", m->C[c].name); } } mostl = si_max(mostl, ml); } u->many += most > .01; u->manyl += mostl > .01; }
    free(G); free(N); free(p); free(part);
}
