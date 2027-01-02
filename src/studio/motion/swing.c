/* ---------- studio/motion/swing.c: a capa e a saia balancam: cada movimento leva o caminho dos ossos de pano (docs/studio/motion.md) ----------
 * Os ossos cape_c_e e skirt_c_e (body/wear_swing.c) viram uma rede de pontos com peso, ar e inercia, que bate nas pernas, no tronco e no chao. A rede corre
 * junto com o movimento pronto e o resultado fica gravado como giros comuns: qualquer jogo que toque a animacao mostra o balanco, sem conta nenhuma. */
enum { SWG_C = 8, SWG_L = 6, SWG_SUB = 10 };
typedef struct { int skirt, nc, nl, bone[SWG_C][SWG_L], up; SiV r[SWG_C][SWG_L + 1]; double len[SWG_C][SWG_L], wide[SWG_C][SWG_L + 1]; } SwgNet;      /* r: lugar dos nos na pose de descanso */
typedef struct { int a, b; double r; SiV pa, pb; } SwgCap;      /* capsula do corpo, de osso a osso; pa, pb: as pontas no espaco do osso */
static SwgCap swg_load = {-1, -1, 0, {0, 0, 0}, {0, 0, 0}};      /* o que a pessoa leva nas costas (quiver.c): o cabelo e a capa desviam; a < 0: nada */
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
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) { SwgCap c = {swg_find(m, K[i].a), swg_find(m, K[i].b), K[i].r, {0, 0, 0}, {0, 0, 0}}; if (c.a < 0 || c.b < 0) continue; const SiV A = si_col(&G[c.a], 3), B = si_col(&G[c.b], 3); for (int q = 0; q < w->nc; q++) for (int e = 1; e <= w->nl; e++) { SiV d; c.r = si_min(c.r, .97 * swg_seg(w->r[q][e], A, B, &d)); } if (c.r > .02) o[n++] = c; } if (swg_load.a >= 0 && w->skirt != 1) o[n++] = swg_load; return n;
}
static void swg_out(SiV *p, const SiV *A, const SiV *B, const SwgCap *c, int n) { for (int i = 0; i < n; i++) { SiV d; const double l = swg_seg(*p, A[i], B[i], &d); if (l < c[i].r && l > 1e-6) *p = si_add(*p, si_mul(d, (c[i].r - l) / l)); } }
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
/* ---- a roupa de verdade para a tranca: amostras da superficie de fora do corpo, que andam com a pele. As capsulas dos ossos nao sabem da gola de pele nem da
 * ombreira, e a tranca sumia dentro delas quando a cabeca virava ou o braco subia ---- */
#define SWG_SIDE .25
enum { SWG_NEAR = 96, SWG_MID = 3, SWG_LEAD = 30 };      /* amostras olhadas por ponto; pontos da tranca testados entre um no e outro; quadros da pose de descanso ate o comeco do movimento */
typedef struct { SiV p, n; int j[4]; double w[4]; } SwgPt;
static struct { SwgPt *s; int n; double rad[SWG_C][SWG_L + 1], on[SWG_C][SWG_L + 1]; SiV up[SWG_C][SWG_L + 1]; } swg_coat;      /* rad: grossura da tranca em cada no; on: 1 = o no descansa sobre a roupa; up: o lado da roupa em que ele descansa */
static void swg_coat_free(void) { free(swg_coat.s); memset(&swg_coat, 0, sizeof swg_coat); }
typedef struct { int x, y, z, v; } SwgCell;
static int swg_cell_cmp(const void *a, const void *b) { const SwgCell *p = a, *q = b; return p->x != q->x ? (p->x < q->x ? -1 : 1) : p->y != q->y ? (p->y < q->y ? -1 : 1) : p->z != q->z ? (p->z < q->z ? -1 : 1) : (p->v > q->v) - (p->v < q->v); }
/* distancia de q ate a superficie feita pelas amostras perto dele (negativa: dentro) e o lado de fora ali; 9: nada perto. side: so conta a roupa virada para esse lado, senao a face de dentro da gola joga a tranca na garganta */
static double swg_face(SiV q, const SiV *p, const SiV *n, const int *id, int k, double R, const SiV *side, SiV *out) {
    double best = 1e9; int at = -1; for (int i = 0; i < k; i++) { if (side && si_dot(n[id ? id[i] : i], *side) < SWG_SIDE) continue; const SiV d = si_sub(q, p[id ? id[i] : i]); const double l = si_dot(d, d); if (l < best) { best = l; at = id ? id[i] : i; } } if (at < 0 || best > R * R) return 9;
    R = si_max(.03, 2 * sqrt(best)); SiV m = {0, 0, 0}; double d = 0, all = 0; for (int i = 0; i < k; i++) { const int a = id ? id[i] : i; const SiV v = si_sub(q, p[a]); const double l = si_dot(v, v) / (R * R); if (l >= 1 || si_dot(n[a], n[at]) < .2) continue; const double w = (1 - l) * (1 - l); d += w * si_dot(v, n[a]); m = si_add(m, si_mul(n[a], w)); all += w; }
    if (all <= 0 || si_len(m) < 1e-6) return 9; *out = si_unit(m); return d / all;
}
static void swg_coat_make(const SiModel *m) {
    swg_coat_free(); SiM *G = xalloc((size_t)m->nb, sizeof *G); si_globals(m, G); SwgNet w; if (!swg_net(m, G, 2, &w)) { free(G); return; }
    char *k = xalloc((size_t)m->nb, 1); const int fa[2] = {swg_find(m, "forearm_L"), swg_find(m, "forearm_R")};      /* 1 cabeca, 2 cabelo e pano solto, 3 antebraco e mao */
    for (int i = 0; i < m->nb; i++) { const char *s = m->B[i].name; const int up = m->B[i].parent; k[i] = !strncmp(s, "hair_", 5) || !strncmp(s, "cape_", 5) || !strncmp(s, "skirt_", 6) ? 2 : i == w.up ? 1 : i == fa[0] || i == fa[1] ? 3 : up >= 0 ? k[up] : 0; }
    double near_[SWG_C][SWG_L + 1], num[SWG_C][SWG_L + 1]; memset(num, 0, sizeof num); memset(near_, 0, sizeof near_); SwgCell *c = xalloc((size_t)m->nv + 1, sizeof *c); int nc = 0; const double cell = .016;
    for (int v = 0; v < m->nv; v++) {
        const SiVx *x = &m->V[v]; const SiV p = si_f3(x->p); double part[4] = {0}, best = 1e9; int c0 = 0, e0 = 0; for (int e = 0; e < 4; e++) if (x->w[e] > 0) part[(int)k[x->j[e]]] += x->w[e];
        for (int q = 0; q < w.nc; q++) for (int e = 0; e < w.nl; e++) { SiV d; const double l = swg_seg(p, w.r[q][e], w.r[q][e + 1], &d); if (l < best) { best = l; c0 = q; e0 = e + (si_len(si_sub(p, w.r[q][e])) > si_len(si_sub(p, w.r[q][e + 1]))); } }
        if (part[2] > .6 && best < .08) { near_[c0][e0] += best; num[c0][e0]++; }
        if (best > .32 || part[2] > .01 || part[1] > .6 || part[3] > .3) continue; c[nc++] = (SwgCell){(int)floor(p.x / cell), (int)floor(p.y / cell), (int)floor(p.z / cell), v};
    }
    qsort(c, (size_t)nc, sizeof *c, swg_cell_cmp); SwgPt *s = xalloc((size_t)nc + 1, sizeof *s); int n = 0;
    for (int a = 0, b; a < nc; a = b) {      /* um cubo, uma amostra: a media do lado que aparece, no ponto mais saliente dela */
        SiV mid = {0, 0, 0}, nn = mid; for (b = a; b < nc && c[b].x == c[a].x && c[b].y == c[a].y && c[b].z == c[a].z; b++) nn = si_add(nn, si_f3(m->V[c[b].v].n)); if (si_len(nn) < .3 * (b - a)) continue; nn = si_unit(nn); int cnt = 0, at = -1; double far_ = -1e9, l = 1e9;
        for (int i = a; i < b; i++) { const SiVx *x = &m->V[c[i].v]; if (si_dot(si_f3(x->n), nn) < .2) continue; mid = si_add(mid, si_f3(x->p)); cnt++; far_ = si_max(far_, si_dot(si_f3(x->p), nn)); } if (!cnt) continue; mid = si_mul(mid, 1. / cnt); mid = si_add(mid, si_mul(nn, far_ - si_dot(mid, nn)));
        for (int i = a; i < b; i++) { const double z = si_len(si_sub(si_f3(m->V[c[i].v].p), mid)); if (z < l) { l = z; at = c[i].v; } } SwgPt *o = &s[n++]; o->p = mid; o->n = nn; for (int e = 0; e < 4; e++) { o->j[e] = m->V[at].j[e]; o->w[e] = m->V[at].w[e]; }
    }
    char *in = xalloc((size_t)n + 1, 1); for (int i = 0; i < n; i++) for (int q = 0; q < n && !in[i]; q++) { const SiV d = si_sub(s[q].p, s[i].p); const double l = si_len(d); in[i] = l > .004 && l < .05 && si_dot(d, s[i].n) > .85 * l && si_dot(s[q].n, s[i].n) > .3; }      /* forro: tem outra camada logo por cima */
    int o = 0; for (int i = 0; i < n; i++) if (!in[i]) s[o++] = s[i]; n = o; swg_coat.s = s; swg_coat.n = n; SiV *P = xalloc((size_t)n + 1, sizeof *P), *N = xalloc((size_t)n + 1, sizeof *N); for (int i = 0; i < n; i++) { P[i] = s[i].p; N[i] = s[i].n; }
    for (int q = 0; q < w.nc; q++) for (int e = 0; e <= w.nl; e++) { const double r = num[q][e] > 5 ? si_clamp(near_[q][e] / num[q][e], .006, .035) : .012; SiV u; const double d = swg_face(w.r[q][e], P, N, NULL, n, .12, NULL, &u); swg_coat.up[q][e] = d < 8 ? u : si_v(0, 0, 0); swg_coat.rad[q][e] = si_clamp(d, .6 * r, r); swg_coat.on[q][e] = d < r + .04; }
    free(P); free(N); free(in); free(c); free(k); free(G);
}
/* a mesma roupa para o balanco em tempo real do jogo (sway.gd, sway.js, KSway.h): amostras mais espacadas, nos eixos do modelo na pose de descanso.
 * at: por amostra, x y z (decimos de milimetro), normal x y z (milesimos) e 3 pares de osso (em `bones`) e peso (centesimos) */
#define SWG_APART .024
static StJ *swg_facts(const SiModel *m, const SiM *G) {
    SwgNet w; if (!swg_coat.n || !swg_net(m, G, 2, &w)) return NULL; StJ *o = sj_new(SJ_OBJ), *bn = sj_new(SJ_ARR), *at = sj_new(SJ_ARR), *rad = sj_new(SJ_ARR), *on = sj_new(SJ_ARR), *up = sj_new(SJ_ARR); int *id = xalloc((size_t)m->nb, sizeof *id), nb = 0, n = 0; SiV *got = xalloc((size_t)swg_coat.n, sizeof *got), *gn = xalloc((size_t)swg_coat.n, sizeof *gn);
    for (int i = 0; i < swg_coat.n; i++) {
        const SwgPt *s = &swg_coat.s[i]; double far_ = 1e9; for (int c = 0; c < w.nc; c++) for (int e = 0; e < w.nl; e++) { SiV d; far_ = si_min(far_, swg_seg(s->p, w.r[c][e], w.r[c][e + 1], &d)); } if (far_ > .24) continue;
        int near_ = 0; for (int k = 0; k < n && !near_; k++) near_ = si_len(si_sub(got[k], s->p)) < SWG_APART && si_dot(gn[k], s->n) > .5; if (near_) continue; got[n] = s->p; gn[n++] = s->n;
        const double v[6] = {s->p.x * 1e4, s->p.y * 1e4, s->p.z * 1e4, s->n.x * 1e3, s->n.y * 1e3, s->n.z * 1e3}; for (int k = 0; k < 6; k++) sj_push(at, sj_num(round(v[k])));
        double q[4], all = 0; int use[3]; for (int k = 0; k < 4; k++) q[k] = s->w[k]; for (int k = 0; k < 3; k++) { int b = 0; for (int z = 1; z < 4; z++) if (q[z] > q[b]) b = z; use[k] = b; all += s->w[b] * (q[b] > 0); q[b] = -1; }
        for (int k = 0; k < 3; k++) { const int j = s->j[use[k]]; const double x = s->w[use[k]] / si_max(all, 1e-9); if (x >= .005 && !id[j]) { id[j] = ++nb; sj_push(bn, sj_str(m->B[j].name)); } sj_push(at, sj_num(x >= .005 ? id[j] - 1 : 0)); sj_push(at, sj_num(x >= .005 ? round(x * 100) : 0)); }
    }
    for (int c = 0; c < w.nc; c++) for (int e = 0; e <= w.nl; e++) { const SiV u = swg_coat.up[c][e]; sj_push(rad, sj_num(round(swg_coat.rad[c][e] * 1e4) / 1e4)); sj_push(on, sj_num(swg_coat.on[c][e])); const double v[3] = {u.x, u.y, u.z}; for (int k = 0; k < 3; k++) sj_push(up, sj_num(round(v[k] * 1e3) / 1e3)); }
    sj_set(o, "bones", bn); sj_set(o, "at", at); sj_set(o, "rad", rad); sj_set(o, "on", on); sj_set(o, "up", up); const int ch = swg_find(m, "chest"); sj_set(o, "chest", sj_str(m->B[ch >= 0 ? ch : w.up].name));
    if (swg_load.a >= 0) { StJ *l = sj_new(SJ_ARR); const SiV e[2] = {si_mp(&G[swg_load.a], swg_load.pa), si_mp(&G[swg_load.b], swg_load.pb)}; for (int k = 0; k < 2; k++) { const double v[3] = {e[k].x, e[k].y, e[k].z}; for (int z = 0; z < 3; z++) sj_push(l, sj_num(round(v[z] * 1e4) / 1e4)); } sj_push(l, sj_num(round(swg_load.r * 1e4) / 1e4)); sj_set(o, "load", l); sj_set(o, "load_bone", sj_str(m->B[swg_load.a].name)); }      /* a aljava: de ponta a ponta, na pose de descanso, e a grossura */
    free(id); free(got); free(gn); return o;
}
/* a tranca nao cruza o pescoco nem a cabeca: numa queda a garganta passa por ela mais depressa do que as amostras da roupa empurram. Cada no, e o meio de cada
 * trecho, para na capsula, ou onde ja estava no descanso se era mais perto */
typedef struct { int n, a[2], b[2]; SiV pb[2]; double near_[2][SWG_C][SWG_L + 1], mid[2][SWG_C][SWG_L + 1]; } SwgNeck;
static void swg_neck_make(const SiModel *m, const SiM *G, const SwgNet *w, SwgNeck *o) {
    memset(o, 0, sizeof *o); const int nk = swg_find(m, "neck_1"), hd = swg_find(m, "head"); if (w->skirt != 2 || nk < 0 || hd < 0) return;
    const SiV N = si_col(&G[nk], 3), H = si_col(&G[hd], 3); const double k = si_len(si_sub(H, N)) / 0.14; const SiV T = si_add(H, si_v(0, 0.10 * k, 0.02 * k)); const SiM iv = si_minv(G[hd]); o->n = 2; o->a[0] = nk; o->a[1] = o->b[0] = o->b[1] = hd; o->pb[1] = si_mp(&iv, T);
    for (int z = 0; z < 2; z++) { const SiV A = z ? H : N, B = z ? T : H; const double r = (z ? 0.115 : 0.100) * k; for (int q = 0; q < w->nc; q++) for (int e = 1; e <= w->nl; e++) { SiV d; o->near_[z][q][e] = si_min(r, .97 * swg_seg(w->r[q][e], A, B, &d)); o->mid[z][q][e] = si_min(r, .97 * swg_seg(si_mix(w->r[q][e - 1], w->r[q][e], .5), A, B, &d)); } }
}
static void swg_neck(SiV *p, int q, int nl, const SiV *A, const SiV *B, const SwgNeck *c) {      /* p: os nos da tranca q; o primeiro e preso na cabeca */
    for (int i = 0; i < c->n; i++) for (int e = 1; e <= nl; e++) { SiV d; double l = swg_seg(p[e], A[i], B[i], &d), r = c->near_[i][q][e]; if (l < r && l > 1e-6) p[e] = si_add(p[e], si_mul(d, (r - l) / l));
        l = swg_seg(si_mix(p[e - 1], p[e], .5), A[i], B[i], &d); r = c->mid[i][q][e]; if (l < r && l > 1e-6) { const SiV v = si_mul(d, (r - l) / l); p[e] = si_add(p[e], si_mul(v, e > 1 ? 1 : 2)); if (e > 1) p[e - 1] = si_add(p[e - 1], v); } }
}
/* corre a rede pelo movimento e grava os giros. N: poses do corpo, nb por quadro; way: por onde o corpo anda */
static void swg_run(const SiModel *m, const SiM *G, const SwgNet *w, const SiM *N0, const SiV *way, int n, double dt, int loop, double gy, SiClip *out, const MvClip *mv) {
    SwgCap cap[12]; const int coat = w->skirt == 2 && swg_coat.n > 50 ? swg_coat.n : 0; const SiM *N = N0; SiM *All = NULL; int nk = swg_caps(m, G, w, cap); const int nl = w->nl, nc = w->nc, laps = loop ? 4 : 1, pre = loop && !coat ? 0 : 45, nf = n + (coat ? SWG_LEAD + 1 : 0), ring = w->skirt == 1, hair = w->skirt == 2; const SiM iv = si_minv(G[w->up]); SiV L[SWG_C][SWG_L + 1], p[SWG_C][SWG_L + 1], o[SWG_C][SWG_L + 1], *X = xalloc((size_t)n * SWG_C * (SWG_L + 1) * 2, sizeof *X); for (int c = 0; c < nc; c++) for (int e = 0; e <= nl; e++) L[c][e] = si_mp(&iv, w->r[c][e]);
    if (coat) { nk = 0; if (swg_load.a >= 0) cap[nk++] = swg_load; }      /* a superficie de verdade vale mais que as capsulas */
    SiV *CP = NULL, *CN = NULL, *cp = NULL, *cn = NULL; int *near_ = NULL, nn[SWG_C][SWG_L * (SWG_MID + 1)]; const int ch = swg_find(m, "chest") >= 0 ? swg_find(m, "chest") : w->up; const SiM ic = si_minv(G[ch]);
    if (coat) {      /* a tranca sai da pose de descanso, onde esta por cima da roupa, e vai com o corpo ate o comeco do movimento: nascida ja na pose, podia nascer dentro do peito */
        All = xalloc((size_t)nf * (size_t)m->nb, sizeof *All); memcpy(All, N0, (size_t)n * (size_t)m->nb * sizeof *All); N = All;
        for (int k = 0; k <= SWG_LEAD; k++) for (int i = 0; i < m->nb; i++) { const double x = (double)k / SWG_LEAD; const SiQ a = si_mrot(&G[i]), b = si_mrot(&N0[i]); const double g = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -x : x; const SiQ q = si_qnorm((SiQ){a.x * (1 - x) + b.x * g, a.y * (1 - x) + b.y * g, a.z * (1 - x) + b.z * g, a.w * (1 - x) + b.w * g}); float t[3]; const float r[4] = {(float)q.x, (float)q.y, (float)q.z, (float)q.w}, one[3] = {1, 1, 1}; si_put3(t, si_mix(si_col(&G[i], 3), si_col(&N0[i], 3), x)); All[(size_t)(n + k) * m->nb + i] = si_trs(t, r, one); }
        CP = xalloc((size_t)nf * (size_t)coat, sizeof *CP); CN = xalloc((size_t)nf * (size_t)coat, sizeof *CN); cp = xalloc((size_t)coat, sizeof *cp); cn = xalloc((size_t)coat, sizeof *cn); near_ = xalloc(SWG_C * SWG_L * (SWG_MID + 1) * SWG_NEAR, sizeof *near_); SiM *I = xalloc((size_t)m->nb, sizeof *I); for (int i = 0; i < m->nb; i++) I[i] = si_minv(G[i]);
        for (int f = 0; f < nf; f++) { SiM *K = xalloc((size_t)m->nb, sizeof *K); for (int i = 0; i < m->nb; i++) K[i] = si_mm(N[(size_t)f * m->nb + i], I[i]); for (int i = 0; i < coat; i++) { const SwgPt *s = &swg_coat.s[i]; SiV a = {0, 0, 0}, b = a; for (int e = 0; e < 4; e++) if (s->w[e] > 0) { a = si_add(a, si_mul(si_mp(&K[s->j[e]], s->p), s->w[e])); b = si_add(b, si_mul(si_md(&K[s->j[e]], s->n), s->w[e])); } CP[(size_t)f * coat + i] = a; CN[(size_t)f * coat + i] = si_unit(b); } free(K); } free(I); }
    SwgNeck nq; swg_neck_make(m, G, w, &nq);
#define SWG_X(k, f) (X + ((size_t)(k) * (size_t)n + (size_t)(f)) * SWG_C * (SWG_L + 1))
    const double h = dt / SWG_SUB; const SiV lap = si_sub(way[n - 1], way[0]); int first = 1; const int F = pre + laps * (n - 1) + 1;
    for (int k = 0; k < F; k++) {      /* k: quadro corrido; f: quadro do movimento */
        int f = 0, turn = 0, pf = 0, pt = 0; if (k > pre) { const int q = k - pre; turn = (q - 1) / (n - 1); f = q - turn * (n - 1); pt = turn; pf = f - 1; } const int wp = pf, wf = f; if (coat && k <= SWG_LEAD) { f = n + k; pf = n + (k ? k - 1 : 0); } const SiM *U0 = N + (size_t)pf * m->nb, *U1 = N + (size_t)f * m->nb; const SiV w0 = si_add(way[wp], si_mul(lap, pt)), w1 = si_add(way[wf], si_mul(lap, turn));
        const SiV ride = si_add(si_sub(si_col(&U1[w->up], 3), si_col(&U0[w->up], 3)), si_sub(w1, w0)), bv = si_mul(ride, 1. / SWG_SUB);      /* quanto a cabeca anda neste quadro, e em cada passo dele */
        const int touch = coat && !first; if (touch) for (int c = 0; c < nc; c++) for (int e = 0; e < nl; e++) for (int y = 0; y <= SWG_MID; y++) {      /* as amostras perto de cada ponto da tranca, uma vez por quadro; o que passa da conta sao as mais longe */
            const SiV a0 = si_mix(p[c][e], p[c][e + 1], (y + 1.) / (SWG_MID + 1)), a = si_sub(si_add(a0, ride), w1); const int q = e * (SWG_MID + 1) + y; int *id = near_ + ((size_t)c * SWG_L * (SWG_MID + 1) + q) * SWG_NEAR, k0 = 0, fa = 0; double d2[SWG_NEAR]; const SiV *S = CP + (size_t)f * coat;
            for (int i = 0; i < coat; i++) { const SiV d = si_sub(S[i], a); const double l = si_dot(d, d); if (l > .12 * .12 || (k0 == SWG_NEAR && l >= d2[fa])) continue; const int at = k0 < SWG_NEAR ? k0++ : fa; id[at] = i; d2[at] = l; if (k0 == SWG_NEAR) { fa = 0; for (int z = 1; z < SWG_NEAR; z++) if (d2[z] > d2[fa]) fa = z; } } nn[c][q] = k0;
        }
        const SiM HR[2] = {si_mm(U0[w->up], iv), si_mm(U1[w->up], iv)}, CR[2] = {si_mm(U0[ch], ic), si_mm(U1[ch], ic)};
        const SiQ tw = si_qmul(si_qinv(si_mrot(&HR[1])), si_mrot(&CR[1])); const double yaw = 2 * acos(si_clamp(fabs(tw.w), 0, 1)) / MV_DG;      /* quantos graus a cabeca esta virada em relacao ao peito */
        for (int s = 1; s <= SWG_SUB; s++) {
            const double t = (double)s / SWG_SUB; const SiV go = si_mix(w0, w1, t); SiV goal[SWG_C][SWG_L + 1], A[12], B[12]; const SiV ce = si_add(si_mix(si_col(&U0[w->up], 3), si_col(&U1[w->up], 3), t), go); for (int c = 0; c < nc; c++) for (int e = 0; e <= nl; e++) goal[c][e] = si_add(si_mix(si_mp(&U0[w->up], L[c][e]), si_mp(&U1[w->up], L[c][e]), t), go); for (int i = 0; i < nk; i++) { A[i] = si_add(si_mix(si_mp(&U0[cap[i].a], cap[i].pa), si_mp(&U1[cap[i].a], cap[i].pa), t), go); B[i] = si_add(si_mix(si_mp(&U0[cap[i].b], cap[i].pb), si_mp(&U1[cap[i].b], cap[i].pb), t), go); }
            if (coat) {      /* a parte de baixo da tranca cai como no peito, e nao gira com a cabeca: cada elo aponta para onde um ou outro manda, e o comprimento fica */
                for (int c = 0; c < nc; c++) for (int e = 0; e < nl; e++) { double z = si_clamp((e + .5) / (.67 * nl), 0, 1); z *= z * (3 - 2 * z) * swg_coat.on[c][e + 1]; const SiV d = si_sub(w->r[c][e + 1], w->r[c][e]), hd = si_mix(si_md(&HR[0], d), si_md(&HR[1], d), t), cd = si_mix(si_md(&CR[0], d), si_md(&CR[1], d), t); goal[c][e + 1] = si_add(goal[c][e], si_mul(si_unit(si_mix(hd, cd, z)), w->len[c][e])); }
                if (!first) for (int i = 0; i < coat; i++) { cp[i] = si_add(si_mix(CP[(size_t)pf * coat + i], CP[(size_t)f * coat + i], t), go); cn[i] = si_unit(si_mix(CN[(size_t)pf * coat + i], CN[(size_t)f * coat + i], t)); }
            }
            SiV QA[2], QB[2]; for (int i = 0; i < nq.n; i++) { QA[i] = si_add(si_mix(si_col(&U0[nq.a[i]], 3), si_col(&U1[nq.a[i]], 3), t), go); QB[i] = si_add(si_mix(si_mp(&U0[nq.b[i]], nq.pb[i]), si_mp(&U1[nq.b[i]], nq.pb[i]), t), go); }
            if (first) { memcpy(p, goal, sizeof p); memcpy(o, goal, sizeof o); first = 0; }
            for (int c = 0; c < nc; c++) for (int e = 0; e <= nl; e++) { if (!e) { o[c][0] = p[c][0] = goal[c][0]; continue; } const SiV v = si_mul(si_sub(p[c][e], o[c][e]), 1 - (coat ? 6 : 2.2) * h); SiV q = si_add(si_add(p[c][e], v), si_v(0, -9.8 * h * h, 0)); o[c][e] = p[c][e]; q = si_mix(q, goal[c][e], (hair ? 600 - 350. * (e - 1) / nl : w->skirt ? 40 : 25) * h * h); p[c][e] = q; }      /* o ar freia; um pouco da forma do molde fica */
            SiV hit[SWG_C][SWG_L + 1]; if (coat) memset(hit, 0, sizeof hit);      /* para onde a roupa empurrou cada no */
            for (int it = 0; it < 8; it++) {
                for (int c = 0; c < nc; c++) for (int e = 0; e < nl; e++) { SiV d = si_sub(p[c][e + 1], p[c][e]); const double l = si_max(si_len(d), 1e-6), x = (l - w->len[c][e]) / l; if (!e) p[c][1] = si_sub(p[c][1], si_mul(d, x)); else { p[c][e] = si_add(p[c][e], si_mul(d, x * .35)); p[c][e + 1] = si_sub(p[c][e + 1], si_mul(d, x * .65)); } }
                for (int c = 0; !hair && c + !ring < nc; c++) for (int e = 1; e <= nl; e++) { SiV *a = &p[c][e], *b = &p[(c + 1) % nc][e], d = si_sub(*b, *a); const double l = si_max(si_len(d), 1e-6), r = w->wide[c][e], hi = (ring ? 1.3 : 1.1) * r, lo = .55 * r, x = l > hi ? (l - hi) / l : l < lo ? (l - lo) / l : 0; *a = si_add(*a, si_mul(d, x * .5)); *b = si_sub(*b, si_mul(d, x * .5)); }      /* o pano dobra, mas nao estica */
                for (int c = 0; c < nc; c++) for (int e = 1; e <= nl; e++) { if (ring) swg_over(&p[c][e], A, B, cap, nk, ce); else swg_out(&p[c][e], A, B, cap, nk); if (p[c][e].y < gy + .012) p[c][e].y = gy + .012; }
                for (int c = 0; c < nc; c++) for (int e = 1; !hair && e <= nl; e++) for (int z = 0; z < 2; z++) for (int y = 1; y < 4; y++) { if ((!z && c + !ring >= nc) || (!ring && y != 2)) continue; SiV *a = &p[c][e], *b = z ? &p[c][e - 1] : &p[(c + 1) % nc][e], q = si_mix(*a, *b, y * .25), q0 = q; if (ring) swg_over(&q, A, B, cap, nk, ce); else swg_out(&q, A, B, cap, nk); const SiV d = si_sub(q, q0); *a = si_add(*a, si_mul(d, y > 2 ? .5 : 1)); if (!z || e > 1) *b = si_add(*b, si_mul(d, y < 2 ? .5 : 1)); }      /* o pano entre dois nos tambem fica fora do corpo */
                if (coat) for (int c = 0; c < nc; c++) for (int e = 0; e + 2 <= nl; e++) {      /* a tranca e grossa: nao dobra ao meio */
                    const double lo = si_min(.93 * (w->len[c][e] + w->len[c][e + 1]), .97 * si_len(si_sub(w->r[c][e + 2], w->r[c][e]))); const SiV d = si_sub(p[c][e + 2], p[c][e]); const double l = si_max(si_len(d), 1e-6), x = (lo - l) / l; if (x <= 0) continue; if (e) p[c][e] = si_sub(p[c][e], si_mul(d, .25 * x)); p[c][e + 2] = si_add(p[c][e + 2], si_mul(d, (e ? .45 : .7) * x)); }
                if (coat) for (int c = 0; c < nc; c++) for (int e = 0; e < nl; e++) {      /* nenhum elo vira mais que o cone em volta do descanso dele: presa no queixo ou na gola, a tranca ficava de pe. A raiz dobra mais quanto mais a cabeca vira */
                    const double co = cos(si_min(e == 0 ? 40 + 1.3 * yaw : e == 1 ? 50 + 1.2 * yaw : 70, 105) * MV_DG), si = sqrt(1 - co * co); const SiV g = si_unit(si_sub(goal[c][e + 1], goal[c][e])), d = si_sub(p[c][e + 1], p[c][e]); const double l = si_len(d), x = si_dot(d, g); if (x >= co * l) continue; const SiV a = si_sub(d, si_mul(g, x)); if (si_len(a) < 1e-6) { p[c][e + 1] = si_add(p[c][e], si_mul(g, l)); continue; }
                    p[c][e + 1] = si_add(p[c][e], si_mul(si_add(si_mul(g, co), si_mul(si_unit(a), si)), l)); }
                if (!first) for (int c = 0; hair && c < nc; c++) swg_neck(p[c], c, nl, QA, QB, &nq);
                if (touch) for (int c = 0; c < nc; c++) for (int e = 0; e < nl; e++) for (int y = it < 5 ? SWG_MID : 0; y <= SWG_MID; y++) {
                    const double x = (y + 1.) / (SWG_MID + 1), r = swg_coat.rad[c][e] * (1 - x) + swg_coat.rad[c][e + 1] * x; if (!e && y < 1) continue; const int q = e * (SWG_MID + 1) + y; SiV u; const SiV side = si_md(&CR[1], si_mix(swg_coat.up[c][e], swg_coat.up[c][e + 1], x)); const double d = swg_face(si_mix(p[c][e], p[c][e + 1], x), cp, cn, near_ + ((size_t)c * SWG_L * (SWG_MID + 1) + q) * SWG_NEAR, nn[c][q], .10, si_len(side) > .1 ? &side : NULL, &u); if (d >= r) continue;
                    const SiV go1 = si_mul(u, si_min(r - d, .02)); const double a = e ? 1 - x : 0, g = a * a + x * x; if (a > 0) { p[c][e] = si_add(p[c][e], si_mul(go1, a / g)); hit[c][e] = si_add(hit[c][e], si_mul(u, a)); } p[c][e + 1] = si_add(p[c][e + 1], si_mul(go1, x / g)); hit[c][e + 1] = si_add(hit[c][e + 1], si_mul(u, x)); }
            }
            const double top = (ring ? 2.2 : coat ? 2 : 3.5) * h;
            if (touch) for (int c = 0; c < nc; c++) for (int e = 1; e <= nl; e++) { if (si_len(hit[c][e]) < 1e-6) continue; const SiV u = si_unit(hit[c][e]), v = si_sub(si_sub(p[c][e], o[c][e]), bv), vt = si_sub(v, si_mul(u, si_dot(v, u))); o[c][e] = si_sub(p[c][e], si_add(bv, si_mul(vt, .985))); }      /* encosta e escorrega: o empurrao da roupa nao joga a tranca para o alto */
            for (int c = 0; c < nc; c++) for (int e = 1; e <= nl; e++) { const SiV v = si_sub(si_sub(p[c][e], o[c][e]), bv); const double l = si_len(v); if (l > top) o[c][e] = si_sub(p[c][e], si_add(bv, si_mul(v, top / l))); }      /* a batida da perna nao vira estilingue */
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
    free(X); free(All); free(CP); free(CN); free(cp); free(cn); free(near_);
}
/* o movimento c, ja com o corpo gravado, ganha o pano */
static void swg_clip(const SiModel *m, const SiM *G, const MvRig *r, const MvClip *k, SiClip *c) {
    SwgNet w; int any = 0; for (int z = 0; z < 3; z++) any |= swg_net(m, G, z, &w); if (!any || k->n < 3) return; const int n = k->n; const double dt = k->dur / (n - 1); SiM *N = xalloc((size_t)n * (size_t)m->nb, sizeof *N); SiV *way = xalloc((size_t)n, sizeof *way);
    for (int f = 0; f < n; f++) { si_pose(m, c, dt * f, N + (size_t)f * m->nb); const double s = k->speed * dt * f; way[f] = si_v(k->f[f].go[0] + s * sin(k->dir * MV_DG), 0, k->f[f].go[1] + s * cos(k->dir * MV_DG)); }
    for (int z = 0; z < 3; z++) if (swg_net(m, G, z, &w)) swg_run(m, G, &w, N, way, n, dt, k->loop, r->gy, c, k); free(N); free(way);
}
