/* ---------- body/wear_grow.c: o que nasce no corpo (chifre, presa, cauda, asa, aureola) e o pano rasgado (docs/body/wardrobe.md) ----------
 * Tudo sai de uma linha: "grow shape=horn limb=head off_x=... len=... radius=... pitch=... curl=...". Um tubo que afina ao longo de uma curva
 * faz chifre, presa, cauda, antena, espinho e aureola; membrana e penas saem dos mesmos tubos. Angulos em graus, medidas em cm num corpo de 1,80 m. */
#define P_(n) (s->v[WP_##n])
typedef struct { WrMesh *m; const WrBody *b; } WgrOut;
static void wgr_tri(WrMesh *m, const int *v, const double *u, int a, int b, int c) { const int t = wm_tri(m, v[a], v[b], v[c], 0); if (t < 0) return; const int k[3] = {a, b, c}; for (int e = 0; e < 3; e++) { m->uv[6 * t + 2 * e] = u[2 * k[e]]; m->uv[6 * t + 2 * e + 1] = u[2 * k[e] + 1]; } }
/* tubo pelos pontos c[0..n]; r0 na base, afinando ate a ponta (taper 0: a mesma grossura); ridge: aneis em relevo. u0: onde o molde comeca */
static void wgr_tube(WrMesh *m, const BdV *c, int n, double r0, double taper, double ridge, double u0) {
    enum { NS = 20 }; int *v = BD_NEW(int, (n + 1) * (NS + 1)); double *u = BD_NEW(double, 2 * (n + 1) * (NS + 1)), len = 0; BdV side = bv(0, 0, 0);
    for (int i = 0; i <= n; i++) {
        const double t = (double)i / n; const BdV d = bv_norm(bv_sub(c[i < n ? i + 1 : n], c[i ? i - 1 : 0])); side = bv_len(side) < .5 ? bv_perp(d) : bv_norm(bv_mad(side, d, -bv_dot(side, d))); const BdV up = bv_cross(d, side); if (i) len += bv_dist(c[i], c[i - 1]);
        double r = r0 * (taper > 0 ? pow(fmax(0, 1 - t), taper * .85) + .02 : 1); if (ridge > 0) r *= 1 + ridge * .09 * fmax(0, sin(t * 60));
        for (int j = 0; j <= NS; j++) { const double a = 2 * BD_PI * j / NS; const int k = i * (NS + 1) + j; v[k] = wm_vert(m, bv_mad(bv_mad(c[i], side, r * cos(a)), up, r * sin(a))); u[2 * k] = u0 + 2 * BD_PI * r0 * j / NS; u[2 * k + 1] = len; }
    }
    for (int i = 0; i < n; i++) for (int j = 0; j < NS; j++) { const int a = i * (NS + 1) + j, b = a + NS + 1; wgr_tri(m, v, u, a, a + 1, b); wgr_tri(m, v, u, a + 1, b + 1, b); }
    const int tip = wm_vert(m, c[n]); for (int j = 0; j < NS; j++) wm_tri(m, v[n * (NS + 1) + j], v[n * (NS + 1) + j + 1], tip, 0);
    bd_free(v); bd_free(u);
}
/* a curva: sai de p na direcao (yaw a partir da frente, pitch para cima) e gira curl (para cima) e twist (para os lados) ao longo do comprimento; sx = -1 espelha */
static void wgr_curve(BdV *c, int n, BdV p, double len, double yaw, double pitch, double curl, double twist, double sx) {
    for (int i = 0; i <= n; i++) { c[i] = p; const double t = (i + .5) / n, e = (pitch + curl * t) * BD_PI / 180, a = (yaw + twist * t) * BD_PI / 180; p = bv_mad(p, bv(sx * cos(e) * sin(a), sin(e), cos(e) * cos(a)), len / n); }
}
/* folha entre duas curvas (mesmo numero de pontos); sag puxa o meio para dentro e para baixo */
static void wgr_web(WrMesh *m, const BdV *a, const BdV *b, int n, double sag) {
    enum { NC = 10 }; int *v = BD_NEW(int, (n + 1) * (NC + 1)); double *u = BD_NEW(double, 2 * (n + 1) * (NC + 1));
    for (int i = 0; i <= n; i++) for (int j = 0; j <= NC; j++) { const double t = (double)j / NC, s = (double)i / n, q = sin(BD_PI * t) * sag * s; BdV p = bv_lerp(a[i], b[i], t); p = bv_lerp(p, a[0], q * .35); p.z += q * .04; const int k = i * (NC + 1) + j; v[k] = wm_vert(m, p); u[2 * k] = t * bv_dist(a[n], b[n]); u[2 * k + 1] = s * bv_dist(a[0], a[n]); }
    for (int i = 0; i < n; i++) for (int j = 0; j < NC; j++) { const int x = i * (NC + 1) + j, y = x + NC + 1; wgr_tri(m, v, u, x, x + 1, y); wgr_tri(m, v, u, x + 1, y + 1, y); }
    bd_free(v); bd_free(u);
}
/* uma pena: folha de base em p, na direcao d, larga w na direcao s, com a haste levantada */
static void wgr_feather(WrMesh *m, BdV p, BdV d, BdV s, double len, double w, double u0) {
    enum { NL = 10 }; int v[3 * (NL + 1)]; double u[6 * (NL + 1)]; const BdV up = bv_norm(bv_cross(s, d));
    for (int i = 0; i <= NL; i++) { const double t = (double)i / NL, h = w * pow(sin(BD_PI * (.08 + .92 * t * .98)), .55); const BdV c = bv_mad(p, d, len * t); for (int j = 0; j < 3; j++) { const int k = 3 * i + j; v[k] = wm_vert(m, bv_mad(bv_mad(c, s, (j - 1) * h), up, j == 1 ? w * .12 : 0)); u[2 * k] = u0 + (j - 1) * w; u[2 * k + 1] = len * t; } }
    for (int i = 0; i < NL; i++) for (int j = 0; j < 2; j++) { const int x = 3 * i + j; wgr_tri(m, v, u, x, x + 1, x + 3); wgr_tri(m, v, u, x + 1, x + 4, x + 3); }
}
/* asa: braco, cotovelo, mao e dedos a partir das costas; pat=feather cobre de penas, senao estica membrana. len: envergadura de um lado */
static void wgr_wing(WrMesh *m, BdV root, double L, double r, int feather, double sx) {
    enum { N = 16 }; const BdV sh = bv_add(root, bv(sx * .02, 0, -.02)), el = bv_add(sh, bv(sx * .22 * L, .16 * L, -.14 * L)), wr = bv_add(el, bv(sx * .28 * L, .14 * L, -.02 * L));
    BdV arm[N + 1]; for (int i = 0; i <= N; i++) { const double t = (double)i / N; arm[i] = t < .5 ? bv_lerp(sh, el, 2 * t) : bv_lerp(el, wr, 2 * t - 1); } wgr_tube(m, arm, N, r, .35, 0, 0);
    if (feather) {
        const BdV tip = bv_add(wr, bv(sx * .30 * L, -.02 * L, 0)); BdV bone[N + 1]; for (int i = 0; i <= N; i++) bone[i] = bv_lerp(wr, tip, (double)i / N); wgr_tube(m, bone, N, r * .6, 1, 0, 0);
        for (int row = 0; row < 3; row++) for (int i = 0; i < 44; i++) {      /* cobertoras curtas por cima das remiges longas */
            const double t = (i + .5 * (row & 1)) / 44, z = .004 * row; const BdV p = t < .25 ? bv_lerp(sh, el, t * 4) : t < .55 ? bv_lerp(el, wr, (t - .25) / .30) : bv_lerp(wr, tip, (t - .55) / .45); const double out = bd_smooth(.45, 1, t);
            const BdV d = bv_norm(bv(sx * (.08 + 1.1 * out * out), -1 + .55 * out, -.05)), s = bv_norm(bv_cross(d, bv(0, 0, 1))); const double len = L * (.24 + .20 * bd_smooth(.1, .75, t) - .10 * bd_smooth(.9, 1, t)) * (row == 0 ? 1 : row == 1 ? .62 : .36); wgr_feather(m, bv_add(p, bv(0, 0, z - .012 + .0004 * (i & 3))), d, s, len, L * .022, i * .03 + row);
        }
    } else {
        static const double F[5][3] = {{.50, .06, -.02}, {.36, -.30, -.04}, {.14, -.48, -.05}, {-.12, -.56, -.04}, {-.42, -.62, .02}}; BdV fin[5][N + 1];
        for (int f = 0; f < 5; f++) { const BdV a = f < 4 ? wr : sh, e = f < 4 ? bv_add(wr, bv(sx * F[f][0] * L, F[f][1] * L, F[f][2] * L)) : bv_add(root, bv(sx * .03, -.45 * L, -.01)); for (int i = 0; i <= N; i++) { const double t = (double)i / N; fin[f][i] = bv_lerp(a, e, t); if (f < 4) fin[f][i].y += sin(BD_PI * t) * .05 * L; } if (f < 4) wgr_tube(m, fin[f], N, r * .45, .8, 0, 0); }
        for (int f = 0; f < 3; f++) wgr_web(m, fin[f], fin[f + 1], N, .5);
        { BdV a[N + 1], b[N + 1]; for (int i = 0; i <= N; i++) { const double t = (double)i / N; a[i] = fin[3][i]; b[i] = bv_lerp(el, fin[4][N], t); b[i].y += sin(BD_PI * t) * .07 * L; } wgr_web(m, a, b, N, .25); for (int i = 0; i <= N; i++) { a[i] = bv_lerp(wr, el, (double)i / N); } BdV c[N + 1]; for (int i = 0; i <= N; i++) c[i] = arm[N - i]; for (int i = 0; i <= N; i++) a[i] = bv_lerp(c[i], fin[4][N], (double)i / N); wgr_web(m, b, a, N, 0); }
    }
}
/* onde nasce: do centro do lugar (limb) para fora na direcao off_*, ate a pele; gap afasta (cm) */
static BdV wgr_anchor(const WrBody *b, const WrPart *s, double sx) {
    const double S = wr_scale(b); const int head = !strcmp(s->limb, "head"), pelvis = !strcmp(s->limb, "pelvis");
    const BdV c = head ? bv(0, b->head.y + .070, b->head.z + .012) : pelvis ? bv(0, b->crotch + .11, wr_zc(b, b->crotch + .11)) : bv(0, b->neck.y - .17 * S, wr_zc(b, b->neck.y - .17 * S));
    const BdV d = bv_norm(bv(sx * P_(off_x), P_(off_y), P_(off_z))); double h = wr_ray(b, c, d, .6, head ? WR_HEAD : WR_TORSO | WR_LEGS, 0); if (h <= 0) h = .09 * S;
    return bv_mad(c, d, h + (P_(gap) - .6) * .01 * S);
}
static WrMesh *wr_grow(WrBody *b, const WrPart *s) {
    WrMesh *m = wm_new(b->nb); const double S = wr_scale(b), L = P_(len) * .01 * S, R = P_(radius) * .01 * S; const int two = P_(mirror) > 0 && P_(off_x) != 0, only = (int)P_(only);
    for (int side = 0; side < 2; side++) {
        if (side ? (!two && only != 2) || only == 1 : only == 2) continue; const double sx = side ? -1 : 1; const BdV a = wgr_anchor(b, s, sx); const int v0 = m->n;
        if (!strcmp(s->pat, "wing") || !strcmp(s->pat, "feather")) wgr_wing(m, a, L, R, !strcmp(s->pat, "feather"), sx);
        else { enum { N = 48 }; BdV c[N + 1]; wgr_curve(c, N, a, L, P_(yaw), P_(pitch), P_(curl), P_(twist), sx); wgr_tube(m, c, N, R, P_(taper), P_(ridge), 0); }
        float w[HU_NB]; wr_skinw(b, g_wr_nude, a, w); for (int v = v0; v < m->n; v++) memcpy(wm_w(m, v), w, (size_t)b->nb * 4);      /* rigido no osso de onde nasce */
    }
    for (int i = 0; i < m->n * WA_N; i++) m->a[i] = 1;      /* longe de qualquer barra */
    memcpy(m->r, m->p, sizeof(BdV) * (size_t)m->n); return m;
}
/* rasga o pano: buracos soltos e a barra e os punhos em dentes. torn: 0 inteiro, 1 rasgado, 2 em farrapos */
static void wr_tear(const WrBody *b, WrMesh *m, double torn, uint32_t seed) {
    if (torn <= 0 || !m->nt) return; const double k = bd_clamp(torn, 0, 2), S = wr_scale(b), ox = (seed % 97) * .013; double *q = BD_NEW(double, m->n);
    for (int i = 0; i < m->n; i++) {
        const BdV r = bv_add(m->r[i], bv(ox, ox * .7, 0)), z = bv(r.x * .6 + r.y * .35, r.y * 2.4 - r.x * .6, r.z * .6); const double n = hp_noise(z, 13) + .55 * hp_noise(z, 31), fine = hp_noise(r, 95);
        const double hole = (.80 - .22 * k - n) * .05 + fine * .004; const double edge = fmin(m->a[WA_N * i + WA_HEM], m->a[WA_N * i + WA_CUFF]) - S * k * (.035 + .045 * hp_noise(r, 24) + .022 * fine);
        q[i] = fmin(hole, edge); if (q[i] == 0) q[i] = 1e-6;
    }
    wm_split(m, q, 1); bd_free(q); if (m->nt) { wm_compact(m); wr_flatten(b, m); }
}
#undef P_
