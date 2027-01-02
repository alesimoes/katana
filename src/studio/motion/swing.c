/* ---------- studio/motion/swing.c: a capa e a saia balancam: cada movimento leva o caminho dos ossos de pano (docs/studio/motion.md) ----------
 * Os ossos cape_c_e e skirt_c_e (body/wear_swing.c) viram uma rede de pontos com peso, ar e inercia, que bate nas pernas, no tronco e no chao. A rede corre
 * junto com o movimento pronto e o resultado fica gravado como giros comuns: qualquer jogo que toque a animacao mostra o balanco, sem conta nenhuma. */
enum { SWG_C = 8, SWG_L = 5, SWG_SUB = 10 };
typedef struct { int skirt, nc, nl, bone[SWG_C][SWG_L], up; SiV r[SWG_C][SWG_L + 1]; double len[SWG_C][SWG_L], wide[SWG_C][SWG_L + 1]; } SwgNet;      /* r: lugar dos nos na pose de descanso */
typedef struct { int a, b; double r; SiV pa, pb; int own; double near[SWG_C][SWG_L + 1], mid[SWG_C][SWG_L + 1]; } SwgCap;      /* capsula do corpo, de osso a osso; pa, pb: as pontas no espaco do osso */
static SwgCap swg_load = {.a = -1, .b = -1};      /* o que a pessoa leva nas costas (quiver.c): o cabelo e a capa desviam; a < 0: nada */
static int swg_find(const SiModel *m, const char *n) { for (int i = 0; i < m->nb; i++) if (!strcmp(m->B[i].name, n)) return i; return -1; }
static int swg_net(const SiModel *m, const SiM *G, int skirt, SwgNet *w) {
    memset(w, 0, sizeof *w); w->skirt = skirt; char s[32]; static const char *const NM[3] = {"cape", "skirt", "hair"};      /* 0 capa, 1 saia, 2 cabelo */ for (; w->nc < SWG_C; w->nc++) { int e = 0; for (; e < SWG_L; e++) { snprintf(s, sizeof s, "%s_%d_%d", NM[skirt], w->nc, e); const int b = swg_find(m, s); if (b < 0) break; w->bone[w->nc][e] = b; } if (!e) break; if (w->nc && e != w->nl) return 0; w->nl = e; } if (w->nc < 2 || w->nl < 1) return 0; w->up = m->B[w->bone[0][0]].parent; if (w->up < 0) return 0;
    for (int c = 0; c < w->nc; c++) { for (int e = 0; e < w->nl; e++) w->r[c][e] = si_col(&G[w->bone[c][e]], 3); const SiV a = w->r[c][w->nl - 1], y = si_unit(si_col(&G[w->bone[c][w->nl - 1]], 1)); const double l = w->nl > 1 ? si_len(si_sub(a, w->r[c][w->nl - 2])) : .2; w->r[c][w->nl] = si_add(a, si_mul(y, l)); for (int e = 0; e < w->nl; e++) w->len[c][e] = si_len(si_sub(w->r[c][e + 1], w->r[c][e])); }
    for (int c = 0; c < w->nc; c++) for (int e = 0; e <= w->nl; e++) w->wide[c][e] = si_len(si_sub(w->r[(c + 1) % w->nc][e], w->r[c][e])); return 1;
}
static double swg_seg(SiV p, SiV a, SiV b, SiV *out) { const SiV d = si_sub(b, a), q = si_sub(p, a); const double t = si_clamp(si_dot(q, d) / si_max(si_dot(d, d), 1e-9), 0, 1); const SiV n = si_sub(q, si_mul(d, t)); *out = n; return si_len(n); }
/* capsulas que o pano nao atravessa, com o raio que a pose de descanso permite */
static int swg_caps(const SiModel *m, const SiM *G, const SwgNet *w, SwgCap *o) {
    static const struct { const char *a, *b; double r; } K[] = {{"thigh_L", "shin_L", .125}, {"thigh_R", "shin_R", .125}, {"shin_L", "foot_L", .085}, {"shin_R", "foot_R", .085}, {"pelvis", "chest", .15}, {"foot_L", "toes_L", .085}, {"foot_R", "toes_R", .085}, {"chest", "neck_1", .11}, {"clavicle_L", "upper_arm_L", .08}, {"clavicle_R", "upper_arm_R", .08}}; int n = 0;
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) { SwgCap c = {.a = swg_find(m, K[i].a), .b = swg_find(m, K[i].b), .r = K[i].r}; if (c.a < 0 || c.b < 0) continue; const SiV A = si_col(&G[c.a], 3), B = si_col(&G[c.b], 3); for (int q = 0; q < w->nc; q++) for (int e = 1; e <= w->nl; e++) { SiV d; c.r = si_min(c.r, .97 * swg_seg(w->r[q][e], A, B, &d)); } if (c.r > .02) o[n++] = c; } if (swg_load.a >= 0 && w->skirt != 1) o[n++] = swg_load;
    /* a tranca nao cruza o pescoco nem a cabeca: cada no, e o meio de cada trecho, para na capsula ou onde ja estava no descanso, se era mais perto (own: raio de cada ponto) */
    const int nk = swg_find(m, "neck_1"), hd = swg_find(m, "head"); if (w->skirt == 2 && nk >= 0 && hd >= 0) { const SiV N = si_col(&G[nk], 3), H = si_col(&G[hd], 3); const double k = si_len(si_sub(H, N)) / 0.14; const SiV T = si_add(H, si_v(0, 0.10 * k, 0.02 * k)); const SiM iv = si_minv(G[hd]);
        for (int z = 0; z < 2; z++) { SwgCap c = {.a = z ? hd : nk, .b = hd, .r = (z ? 0.115 : 0.100) * k, .own = 1}; if (z) c.pb = si_mp(&iv, T); const SiV A = z ? H : N, B = z ? T : H; for (int q = 0; q < w->nc; q++) for (int e = 1; e <= w->nl; e++) { SiV d; c.near[q][e] = si_min(c.r, .97 * swg_seg(w->r[q][e], A, B, &d)); c.mid[q][e] = si_min(c.r, .97 * swg_seg(si_mix(w->r[q][e - 1], w->r[q][e], .5), A, B, &d)); } o[n++] = c; } }
    return n;
}
static void swg_out(SiV *p, const SiV *A, const SiV *B, const SwgCap *c, int n) { for (int i = 0; i < n; i++) { if (c[i].own) continue; SiV d; const double l = swg_seg(*p, A[i], B[i], &d); if (l < c[i].r && l > 1e-6) *p = si_add(*p, si_mul(d, (c[i].r - l) / l)); } }
static void swg_neck(SiV *p, int q, int nl, const SiV *A, const SiV *B, const SwgCap *c, int n) {      /* p: os nos da tranca q; o primeiro e preso na cabeca */
    for (int i = 0; i < n; i++) if (c[i].own) for (int e = 1; e <= nl; e++) { SiV d; double l = swg_seg(p[e], A[i], B[i], &d), r = c[i].near[q][e]; if (l < r && l > 1e-6) p[e] = si_add(p[e], si_mul(d, (r - l) / l));
        l = swg_seg(si_mix(p[e - 1], p[e], .5), A[i], B[i], &d); r = c[i].mid[q][e]; if (l < r && l > 1e-6) { const SiV v = si_mul(d, (r - l) / l); p[e] = si_add(p[e], si_mul(v, e > 1 ? 1 : 2)); if (e > 1) p[e - 1] = si_add(p[e - 1], v); } }
}
/* ate onde vai uma capsula de A a B, saindo de c na direcao u (unitaria); -1: nao cruza */
static double swg_exit(SiV c, SiV u, SiV A, SiV B, double r) {
    double best = -1; const SiV d = si_sub(B, A), w = si_sub(c, A); const double dd = si_max(si_dot(d, d), 1e-9), ud = si_dot(u, d) / dd, wd = si_dot(w, d) / dd; const SiV a = si_sub(u, si_mul(d, ud)), b = si_sub(w, si_mul(d, wd)); const double qa = si_dot(a, a), qb = si_dot(a, b), q = qb * qb - qa * (si_dot(b, b) - r * r); if (q >= 0 && qa > 1e-9) { const double t = (-qb + sqrt(q)) / qa, z = wd + ud * t; if (z >= 0 && z <= 1) best = t; }
    for (int i = 0; i < 2; i++) { const SiV e = i ? si_sub(c, B) : w; const double h = si_dot(e, u), g = h * h - si_dot(e, e) + r * r; if (g >= 0) best = si_max(best, sqrt(g) - h); } return best;
}
/* a saia fica sempre por fora das pernas, vista do meio da bacia: o ponto vai para fora do que ha na direcao dele, na altura dele ou acima, porque o pano que passa
 * por cima do joelho cai reto dali. Quando e longe demais (chute), ele sobe para cima da perna */
static void swg_over(SiV *p, const SiV *A, const SiV *B, const SwgCap *c, int n, SiV ce) {
    SiV u = si_v(p->x - ce.x, 0, p->z - ce.z); const double ro = si_len(u); if (ro < 1e-4) return; u = si_mul(u, 1 / ro); double far = ro, lift = 0;
    for (int i = 0; i < n; i++) { const double r = c[i].r, lo = si_min(A[i].y, B[i].y) - r, hi = si_max(A[i].y, B[i].y) + r; if (hi <= p->y) continue; const double y0 = si_max(p->y, lo), y1 = si_min(hi, ce.y + .1); double m = -1; if (y1 <= y0) continue; for (int k = 0; k < 6; k++) m = si_max(m, swg_exit(si_v(ce.x, y0 + (y1 - y0) * k / 5, ce.z), u, A[i], B[i], r)); if (m <= ro) continue; if (m - ro < .50) far = si_max(far, m); else lift = si_max(lift, swg_exit(*p, si_v(0, 1, 0), A[i], B[i], r)); }
    p->x += u.x * (far - ro); p->z += u.z * (far - ro); p->y += lift;
}
/* corre a rede pelo movimento e grava os giros. N: poses do corpo, nb por quadro; way: por onde o corpo anda */
static void swg_run(const SiModel *m, const SiM *G, const SwgNet *w, const SiM *N, const SiV *way, int n, double dt, int loop, double gy, SiClip *out, const MvClip *mv) {
    SwgCap cap[16]; const int nk = swg_caps(m, G, w, cap), nl = w->nl, nc = w->nc, laps = loop ? 4 : 1, pre = loop ? 0 : 45, ring = w->skirt == 1, hair = w->skirt == 2; const SiM iv = si_minv(G[w->up]); SiV L[SWG_C][SWG_L + 1], p[SWG_C][SWG_L + 1], o[SWG_C][SWG_L + 1], *X = xalloc((size_t)n * SWG_C * (SWG_L + 1) * 2, sizeof *X); for (int c = 0; c < nc; c++) for (int e = 0; e <= nl; e++) L[c][e] = si_mp(&iv, w->r[c][e]);
#define SWG_X(k, f) (X + ((size_t)(k) * (size_t)n + (size_t)(f)) * SWG_C * (SWG_L + 1))
    const double h = dt / SWG_SUB; const SiV lap = si_sub(way[n - 1], way[0]); int first = 1; const int F = pre + laps * (n - 1) + 1;
    for (int k = 0; k < F; k++) {      /* k: quadro corrido; f: quadro do movimento */
        int f = 0, turn = 0, pf = 0, pt = 0; if (k > pre) { const int q = k - pre; turn = (q - 1) / (n - 1); f = q - turn * (n - 1); pt = turn; pf = f - 1; } const SiM *U0 = N + (size_t)pf * m->nb, *U1 = N + (size_t)f * m->nb; const SiV w0 = si_add(way[pf], si_mul(lap, pt)), w1 = si_add(way[f], si_mul(lap, turn));
        for (int s = 1; s <= SWG_SUB; s++) {
            const double t = (double)s / SWG_SUB; const SiV go = si_mix(w0, w1, t); SiV goal[SWG_C][SWG_L + 1], A[16], B[16]; const SiV ce = si_add(si_mix(si_col(&U0[w->up], 3), si_col(&U1[w->up], 3), t), go); for (int c = 0; c < nc; c++) for (int e = 0; e <= nl; e++) goal[c][e] = si_add(si_mix(si_mp(&U0[w->up], L[c][e]), si_mp(&U1[w->up], L[c][e]), t), go); for (int i = 0; i < nk; i++) { A[i] = si_add(si_mix(si_mp(&U0[cap[i].a], cap[i].pa), si_mp(&U1[cap[i].a], cap[i].pa), t), go); B[i] = si_add(si_mix(si_mp(&U0[cap[i].b], cap[i].pb), si_mp(&U1[cap[i].b], cap[i].pb), t), go); }
            if (first) { memcpy(p, goal, sizeof p); memcpy(o, goal, sizeof o); first = 0; }
            for (int c = 0; c < nc; c++) for (int e = 0; e <= nl; e++) { if (!e) { o[c][0] = p[c][0] = goal[c][0]; continue; } const SiV v = si_mul(si_sub(p[c][e], o[c][e]), 1 - 2.2 * h); SiV q = si_add(si_add(p[c][e], v), si_v(0, -9.8 * h * h, 0)); o[c][e] = p[c][e]; q = si_mix(q, goal[c][e], (hair ? 600 : w->skirt ? 40 : 25) * h * h); p[c][e] = q; }      /* o ar freia; um pouco da forma do molde fica */
            for (int it = 0; it < 8; it++) {
                for (int c = 0; c < nc; c++) for (int e = 0; e < nl; e++) { SiV d = si_sub(p[c][e + 1], p[c][e]); const double l = si_max(si_len(d), 1e-6), x = (l - w->len[c][e]) / l; if (!e) p[c][1] = si_sub(p[c][1], si_mul(d, x)); else { p[c][e] = si_add(p[c][e], si_mul(d, x * .35)); p[c][e + 1] = si_sub(p[c][e + 1], si_mul(d, x * .65)); } }
                for (int c = 0; !hair && c + !ring < nc; c++) for (int e = 1; e <= nl; e++) { SiV *a = &p[c][e], *b = &p[(c + 1) % nc][e], d = si_sub(*b, *a); const double l = si_max(si_len(d), 1e-6), r = w->wide[c][e], hi = (ring ? 1.3 : 1.1) * r, lo = .55 * r, x = l > hi ? (l - hi) / l : l < lo ? (l - lo) / l : 0; *a = si_add(*a, si_mul(d, x * .5)); *b = si_sub(*b, si_mul(d, x * .5)); }      /* o pano dobra, mas nao estica */
                for (int c = 0; c < nc; c++) for (int e = 1; e <= nl; e++) { if (ring) swg_over(&p[c][e], A, B, cap, nk, ce); else swg_out(&p[c][e], A, B, cap, nk); if (p[c][e].y < gy + .012) p[c][e].y = gy + .012; } for (int c = 0; hair && c < nc; c++) swg_neck(p[c], c, nl, A, B, cap, nk);
                for (int c = 0; c < nc; c++) for (int e = 1; !hair && e <= nl; e++) for (int z = 0; z < 2; z++) for (int y = 1; y < 4; y++) { if ((!z && c + !ring >= nc) || (!ring && y != 2)) continue; SiV *a = &p[c][e], *b = z ? &p[c][e - 1] : &p[(c + 1) % nc][e], q = si_mix(*a, *b, y * .25), q0 = q; if (ring) swg_over(&q, A, B, cap, nk, ce); else swg_out(&q, A, B, cap, nk); const SiV d = si_sub(q, q0); *a = si_add(*a, si_mul(d, y > 2 ? .5 : 1)); if (!z || e > 1) *b = si_add(*b, si_mul(d, y < 2 ? .5 : 1)); }      /* o pano entre dois nos tambem fica fora do corpo */
            }
            const SiV bv = si_mul(si_add(si_sub(si_col(&U1[w->up], 3), si_col(&U0[w->up], 3)), si_sub(w1, w0)), 1. / SWG_SUB); const double top = (ring ? 2.2 : 3.5) * h; for (int c = 0; c < nc; c++) for (int e = 1; e <= nl; e++) { const SiV v = si_sub(si_sub(p[c][e], o[c][e]), bv); const double l = si_len(v); if (l > top) o[c][e] = si_sub(p[c][e], si_add(bv, si_mul(v, top / l))); }      /* a batida da perna nao vira estilingue */
        }
        if (k < pre) continue; const int q = k - pre, last = laps - 1; const SiV back = si_add(way[f], si_mul(lap, turn)); for (int z = 0; z < 2; z++) { const int g = q - (last - 1 + z) * (n - 1); if (last - 1 + z < 0 || g < 0 || g >= n) continue; SiV *x = SWG_X(z, g); for (int c = 0; c < nc; c++) for (int e = 0; e <= nl; e++) x[c * (SWG_L + 1) + e] = si_sub(p[c][e], back); }
    }
    int tr[SWG_C][SWG_L]; for (int c = 0; c < nc; c++) for (int e = 0; e < nl; e++) { si_track(out, w->bone[c][e], 1, n); tr[c][e] = out->n - 1; }
    for (int f = 0; f < n; f++) for (int c = 0; c < nc; c++) {
        const SiM *U = N + (size_t)f * m->nb; SiQ P = si_mrot(&U[w->up]), D = si_qmul(P, si_qinv(si_mrot(&G[w->up]))); const SiV *x1 = SWG_X(1, f), *x0 = SWG_X(0, f); const double k = loop ? si_clamp((double)f / (n - 1), 0, 1) : 0;      /* a volta fecha: o fim desta passada e o comeco dela */
        SiV at = si_mp(&U[w->up], L[c][0]); for (int e = 0; e < nl; e++) {
            const int i = c * (SWG_L + 1) + e + 1; const SiV to = si_mix(x1[i], x0[i], k), d = si_unit(si_sub(to, at)), r = si_qrot(D, si_unit(si_sub(w->r[c][e + 1], w->r[c][e]))); D = si_qnorm(si_qmul(si_qarc(r, d), D)); const SiV from = at; at = si_add(at, si_mul(d, w->len[c][e])); const SiQ g = si_qmul(D, si_mrot(&G[w->bone[c][e]])), l = si_qnorm(si_qmul(si_qinv(P), g)); P = g; MvPose *z0 = &mv->f[f]; const int b0 = w->bone[c][e]; z0->D[b0] = D; z0->P[b0] = si_add(from, si_v(z0->go[0], -gy, z0->go[1]));      /* a folha de quadros desenha destas poses */
            SiTrack *t = &out->tr[tr[c][e]]; t->tm[f] = (float)(dt * f); float *q = t->val + 4 * f; q[0] = (float)l.x; q[1] = (float)l.y; q[2] = (float)l.z; q[3] = (float)l.w; if (f) { const float *b = q - 4; if (b[0] * q[0] + b[1] * q[1] + b[2] * q[2] + b[3] * q[3] < 0) for (int z = 0; z < 4; z++) q[z] = -q[z]; }
        }
    }
#undef SWG_X
    free(X);
}
/* o movimento c, ja com o corpo gravado, ganha o pano */
static void swg_clip(const SiModel *m, const SiM *G, const MvRig *r, const MvClip *k, SiClip *c) {
    SwgNet w; int any = 0; for (int z = 0; z < 3; z++) any |= swg_net(m, G, z, &w); if (!any || k->n < 3) return; const int n = k->n; const double dt = k->dur / (n - 1); SiM *N = xalloc((size_t)n * (size_t)m->nb, sizeof *N); SiV *way = xalloc((size_t)n, sizeof *way);
    for (int f = 0; f < n; f++) { si_pose(m, c, dt * f, N + (size_t)f * m->nb); const double s = k->speed * dt * f; way[f] = si_v(k->f[f].go[0] + s * sin(k->dir * MV_DG), 0, k->f[f].go[1] + s * cos(k->dir * MV_DG)); }
    for (int z = 0; z < 3; z++) if (swg_net(m, G, z, &w)) swg_run(m, G, &w, N, way, n, dt, k->loop, r->gy, c, k); free(N); free(way);
}
