/* ---------- body/anatomy_bird.c: aves ----------
 * Pombo: ossos medidos de [PIGEON]. Pardal, corvo e aguia: ossos longos pela regressao massa x comprimento de [BIRDREG]. Galinha: escolhida.
 * Montada com o tronco em 0,5 e levada ao tamanho no fim. As penas de voo e da cauda sao placas finas fechadas, rigidas num osso. */
typedef struct {
    const char *name; double M, Mf;                                      /* kg: macho, femea */
    double T, hum, uln, man, fem, tib, tar, toe;                         /* mm: tronco (ombro a base da cauda) e ossos */
    double skull, skw, bill, billd, hook, neck;                          /* mm; hook 0..1; pescoco */
    double prim, sec, tail; int nr;                                      /* mm: primaria mais longa, secundaria, cauda; numero de retrizes */
    double pitch, slot, comb;                                            /* graus do tronco; pontas separadas 0..1; crista mm */
    uint8_t body[3], belly[3], head[3], wing[3], tip[3], bilc[3], leg[3], iris[3]; int src;
} AnAve;
static const AnAve AN_AVE[] = {
    {"pigeon", .36, .33, 108, 45, 54, 62, 38.5, 57, 31, 27, 33, 19.4, 21, 7, .15, 52, 158, 92, 118, 12, 28, .05, 0, {126, 132, 146}, {142, 146, 158}, {72, 84, 100}, {158, 162, 172}, {52, 54, 62}, {62, 56, 58}, {178, 74, 72}, {214, 92, 34}, AN_SRC_PUBLISHED},
    {"sparrow", .028, .027, 44, 19, 21, 20, 17.5, 29, 16, 14, 17.5, 14, 12, 6.5, .05, 16, 58, 42, 54, 12, 30, .02, 0, {146, 112, 78}, {196, 186, 172}, {112, 88, 70}, {124, 90, 60}, {66, 52, 42}, {64, 56, 50}, {168, 124, 104}, {46, 30, 22}, AN_SRC_DERIVED},
    {"crow", .50, .45, 135, 76, 87, 78, 48.6, 85.5, 58.7, 40, 46, 31, 52, 19, .25, 60, 245, 150, 180, 12, 26, .55, 0, {34, 35, 42}, {38, 39, 46}, {30, 31, 38}, {30, 32, 42}, {22, 23, 30}, {30, 30, 32}, {32, 31, 33}, {48, 32, 24}, AN_SRC_DERIVED},
    {"eagle", 3.7, 5.1, 300, 208, 232, 205, 104, 188, 114, 78, 72, 56, 52, 32, 1, 130, 560, 330, 330, 12, 34, .95, 0, {78, 56, 38}, {86, 62, 42}, {156, 112, 62}, {84, 62, 44}, {42, 34, 30}, {54, 54, 60}, {218, 176, 56}, {198, 148, 52}, AN_SRC_DERIVED},
    {"chicken", 2.9, 2.2, 215, 78, 74, 64, 88, 125, 85, 58, 42, 28, 24, 12, .25, 120, 165, 120, 150, 14, 24, .02, 26, {172, 92, 40}, {150, 74, 34}, {204, 128, 56}, {158, 84, 38}, {52, 40, 36}, {214, 176, 112}, {222, 186, 92}, {206, 120, 40}, AN_SRC_CHOSEN},
};
typedef struct { const AnAve *a; AnAve own; AnBody *b; double u, g, fat, grow; AnV ax, up, tb, hj, kj, tj, oj, toe, hal, nk[5], hw, hv, hc, sj, ej, wj, wt, eye; double T, er, sk, skw, bl, bd; } AnAz;

static void an_bird_pose(AnAz *z) {
    const AnAve *a = z->a; const double u = z->u, T = z->T = a->T * u, p = a->pitch * M_PI / 180; z->ax = an_v(0, sin(p), cos(p)); z->up = an_v(0, cos(p), -sin(p));
    const double fe = a->fem * u, ti = a->tib * u, ta = a->tar * u, sole = .011;
    const AnV f = an_dirz(58), t = an_dirz(-34), m = an_dirz(14); const double hh = sole - (f.y * fe + t.y * ti + m.y * ta); z->hj = an_v(.17 * T, hh, -(f.z * fe + t.z * ti + m.z * ta) * .75);
    z->kj = an_mad(z->hj, f, fe); z->kj.x += .06 * T; z->tj = an_mad(z->kj, t, ti); z->tj.x = z->kj.x; z->oj = an_mad(z->tj, m, ta); z->toe = an_add(z->oj, an_v(0, -.001, a->toe * u)); z->hal = an_add(z->oj, an_v(0, -.001, -a->toe * u * .45));
    z->tb = an_mad(an_mad(an_v(0, hh, z->hj.z), z->ax, -.40 * T), z->up, .13 * T);      /* base da cauda no eixo do tronco */
    const AnV sh = an_mad(z->tb, z->ax, T); const double N = a->neck * u; z->sk = a->skull * u * pow(z->grow, -.3); z->skw = a->skw * u * pow(z->grow, -.3); z->bl = a->bill * u; z->bd = a->billd * u; z->hw = an_v(0, -.10, 1); z->hw = an_unit(z->hw); z->hv = an_perp(an_v(0, 1, 0), z->hw);
    const AnV n0 = an_mad(sh, z->ax, -.10 * T), n1 = an_add(n0, an_mul(z->ax, .55 * N)), n2 = an_add(an_mad(n0, an_v(0, 1, 0), N * 1.02), an_v(0, 0, .16 * N)); for (int i = 0; i < 5; i++) { const double s = i / 4.; z->nk[i] = an_mix(an_mix(n0, n1, s), an_mix(n1, n2, s), s); }
    z->hc = an_add(z->nk[4], an_add(an_mul(z->hw, z->sk * .30), an_mul(z->hv, z->sk * .12))); z->er = z->sk * (a->hook > .5 ? .150 : .135); z->eye = an_add(an_mad(an_mad(z->hc, z->hw, z->sk * .16), z->hv, z->sk * .06), an_v(z->skw * .5 - z->er * .62, 0, 0));
    z->sj = an_add(an_mad(an_mad(z->tb, z->ax, T * .84), z->up, T * .10), an_v(T * .15, 0, 0)); z->ej = an_mad(z->sj, an_unit(an_v(.86, .14, -.48)), a->hum * u); z->wj = an_mad(z->ej, an_unit(an_v(.90, .10, .42)), a->uln * u); z->wt = an_mad(z->wj, an_unit(an_v(.96, .04, -.26)), a->man * u);
}
static void an_bird_bones(AnBody *b, AnAz *z) {
    const AnV X = {1, 0, 0}, mX = {-1, 0, 0}; int L, R, L2, R2; b->nb = 0;
    const int root = an_newbone(b, "root", "root", -1, an_v(0, 0, 0), an_v(0, 0, .1), X), pel = an_newbone(b, "pelvis", "pelvis", root, an_v(0, z->hj.y, z->hj.z), an_mad(z->tb, z->ax, z->T * .9), X); an_lim(b, pel, -180, 180, -180, 180, -180, 180, AN_SRC_CHOSEN);
    int p = pel; for (int i = 0; i < 4; i++) { char n[16]; snprintf(n, sizeof n, "neck_%d", i + 1); p = an_newbone(b, n, "neck", p, z->nk[i], z->nk[i + 1], X); an_lim(b, p, -45, 45, -35, 35, -35, 35, AN_SRC_CHOSEN); }
    const AnV front = an_mad(z->hc, z->hw, z->sk * .5); const int hd = an_newbone(b, "head", "head", p, z->nk[4], an_mad(front, z->hw, z->bl), X), jw = an_newbone(b, "jaw", "jaw", hd, an_mad(z->hc, z->hv, -z->sk * .16), an_mad(an_mad(front, z->hw, z->bl * .8), z->hv, -z->bd * .4 - z->sk * .04), X); an_lim(b, hd, -50, 60, -60, 60, -40, 40, AN_SRC_CHOSEN); an_lim(b, jw, 0, 25, 0, 0, 0, 0, AN_SRC_CHOSEN);
    an_pair(b, "eye", "eye", hd, hd, z->eye, an_mad(z->eye, an_unit(an_v(1, 0, .4)), z->er), X, &L, &R); an_lim2(b, L, R, -8, 8, 0, 0, -8, 8, AN_SRC_CHOSEN);
    const int tl = an_newbone(b, "tail_1", "tail", pel, z->tb, an_mad(z->tb, an_mul(z->ax, -1), .16 * z->T), X); an_lim(b, tl, -35, 45, -25, 25, -25, 25, AN_SRC_CHOSEN);
    L = R = pel;      /* asa: X positivo no umero = bater para baixo; no cotovelo e no punho = fechar */
    AN_LEG("humerus", "fore_1", z->sj, z->ej, an_v(0, 0, -1), -80, 60, -60, 50, -35, 75, AN_SRC_CHOSEN); AN_LEG("ulna", "fore_2", z->ej, z->wj, an_v(0, -1, 0), -15, 105, -20, 20, -5, 5, AN_SRC_CHOSEN); AN_LEG("manus", "fore_3", z->wj, z->wt, an_v(0, 1, 0), -15, 130, -30, 30, -15, 15, AN_SRC_CHOSEN);
    L = R = pel; AN_LEG("femur", "hind_1", z->hj, z->kj, mX, -60, 40, -15, 15, -10, 30, AN_SRC_CHOSEN); AN_LEG("tibiotarsus", "hind_2", z->kj, z->tj, X, -70, 55, -15, 15, 0, 0, AN_SRC_CHOSEN); AN_LEG("tarsometatarsus", "hind_3", z->tj, z->oj, mX, -45, 95, 0, 0, -3, 3, AN_SRC_CHOSEN);
    const int tL = L, tR = R; AN_LEG("toes", "hind_4", z->oj, z->toe, X, -40, 80, 0, 0, -10, 10, AN_SRC_CHOSEN); an_pair(b, "hallux", "finger", tL, tR, z->oj, z->hal, mX, &L, &R); an_lim2(b, L, R, -20, 80, 0, 0, -10, 10, AN_SRC_CHOSEN);
}
static void an_bird_field(AnBody *b, AnField *f, AnAz *z) {
    memset(f, 0, sizeof *f); const AnAve *a = z->a; const double T = z->T, g = z->g, sg = sqrt(g); const AnV X = {1, 0, 0}, Z = {0, 0, 1}; const int pel = AN_B("pelvis"), hd = AN_B("head"), jw = AN_B("jaw"), chick = a->comb > 0;
    int bone = pel, grp = an_group(f, 0, 0); const int trunk = grp; static const double S[7][4] = {{0, .075, .055, .07}, {.14, .155, .11, .15}, {.34, .225, .165, .235}, {.58, .255, .185, .30}, {.78, .235, .175, .285}, {.92, .175, .15, .21}, {1, .125, .12, .145}}; AnKey k[7]; for (int i = 0; i < 7; i++) k[i] = (AnKey){S[i][0], S[i][1] * T * g, S[i][2] * T * sg, S[i][3] * T * g, 2.05, 0, 0};
    an_tube(f, grp, bone, z->tb, an_mad(z->tb, z->ax, T), z->up, k, 7, .05 * T, .06 * T, 0);
    an_cap(f, grp, AN_B("tail_1"), an_mad(z->tb, z->ax, .08 * T), an_mad(z->tb, z->ax, -.12 * T), .075 * T, .030 * T, .05 * T);
    /* pescoco coberto de penas: grosso, some no tronco */
    grp = an_group(f, trunk, .10 * T); const int ng = grp; const double r1 = z->skw * .5 * (chick ? .86 : .92), r0 = fmax(.135 * T * sg, r1 * 1.15); for (int i = 0; i < 4; i++) { char n[16]; snprintf(n, sizeof n, "neck_%d", i + 1); an_cap(f, grp, AN_B(n), z->nk[i], z->nk[i + 1], an_lerp(r0, r1, pow(i / 4., .7)), an_lerp(r0, r1, pow((i + 1) / 4., .7)), .04 * T); }
    /* cabeca e bico */
    grp = an_group(f, ng, .22 * z->sk); an_ell(f, AN_ELL, grp, hd, z->hc, X, z->hv, z->skw * .52, z->sk * .37, z->sk * .54, 0); an_ell(f, AN_ELL, grp, hd, an_mad(an_mad(z->hc, z->hw, z->sk * .28), z->hv, -z->sk * .07), X, z->hv, z->skw * .36, z->sk * .24, z->sk * .32, .10 * z->sk);
    const AnV bf = an_mad(an_mad(z->hc, z->hw, z->sk * .46), z->hv, -z->sk * .05); { const double h = z->bd * .5, dn = a->hook * z->bd * .62; const AnKey q[4] = {{0, h * .85, h * 1.05, h * .95, 2, 0, 0}, {.40, h * .62, h * .92, h * .62, 2, 0, -dn * .05}, {.75, h * .38, h * .55, h * .42, 2, 0, -dn * .45}, {1, h * .14, h * .16, h * .22, 2, 0, -dn - h * .15}}; an_tube(f, grp, hd, bf, an_mad(bf, z->hw, z->bl), z->hv, q, 4, h * .3, h * .16, .04 * z->sk);
      an_ell(f, AN_CUT, grp, jw, an_add(an_mad(an_mad(bf, z->hw, z->bl * .42), z->hv, -h * .30), an_v(h * .62, 0, 0)), z->hw, z->hv, z->bl * .50, fmax(h * .10, .0035), h * .42, h * .05); }
    an_ell(f, AN_CUT, grp, hd, an_mad(z->eye, X, z->er * .75), X, z->hv, z->er * .7, z->er * .80, z->er * .86, z->er * .2); if (a->hook > .5) an_cap(f, grp, hd, an_mad(an_mad(z->eye, z->hv, z->er * 1.0), z->hw, -z->er * .7), an_mad(an_mad(z->eye, z->hv, z->er * .82), z->hw, z->er * 1.2), z->er * .30, z->er * .22, z->er * .4);
    if (chick) { const double c = a->comb * z->u; for (int i = 0; i < 4; i++) an_ell(f, AN_ELL, grp, hd, an_mad(an_mad(z->hc, z->hw, z->sk * (.42 - i * .24)), z->hv, z->sk * .37 + c * (i == 1 || i == 2 ? .22 : .08)), X, z->hv, .0060, c * .48, c * .20, .012); for (int i = 0; i < 1; i++) an_ell(f, AN_ELL, grp, jw, an_add(an_mad(an_mad(z->hc, z->hw, z->sk * .46), z->hv, -z->sk * .52), an_v(z->skw * .13, 0, 0)), X, z->hv, .0065, c * .52, c * .28, .010); }
    /* asa: braco achatado e coberto */
    grp = an_group(f, trunk, .06 * T); { const AnV Y = {0, 1, 0}; const double h = .085 * T, e = .055 * T, w = .042 * T, t = .016 * T; const AnKey q0[2] = {{0, h * 1.3, h * .72, h * .72, 2, 0, 0}, {1, e * 1.25, e * .62, e * .62, 2, 0, 0}}, q1[3] = {{0, e * 1.25, e * .62, e * .62, 2, 0, 0}, {.3, e * 1.15, e * .60, e * .56, 2, 0, 0}, {1, w * 1.0, w * .52, w * .48, 2, 0, 0}}, q2[2] = {{0, w * 1.0, w * .52, w * .48, 2, 0, 0}, {1, t, t * .7, t * .7, 2, 0, 0}};
      an_tube(f, grp, AN_B("humerus_L"), z->sj, z->ej, Y, q0, 2, h, e, 0); an_tube(f, grp, AN_B("ulna_L"), z->ej, z->wj, Y, q1, 3, e, w, .03 * T); an_tube(f, grp, AN_B("manus_L"), z->wj, z->wt, Y, q2, 2, w, t, .02 * T); }
    /* pernas */
    grp = an_group(f, trunk, .05 * T); const double rs = fmax(a->tar * z->u * (chick ? .062 : .055), .0085) * (a->hook > .5 ? 1.35 : 1), rq = .125 * T * sg; an_cap(f, grp, AN_B("femur_L"), z->hj, z->kj, rq * 1.05, rq * .72, 0); { const double r = a->hook > .5 ? 1.25 : 1; const AnKey q[4] = {{0, rq * .66, rq * .78, rq * .85, 2, 0, 0}, {.30, rq * .55 * r, rq * .66 * r, rq * .74 * r, 2, 0, 0}, {.72, rs * 1.75, rs * 1.9, rs * 2.0, 2, 0, 0}, {1, rs * 1.25, rs * 1.3, rs * 1.35, 2, 0, 0}}; an_tube(f, grp, AN_B("tibiotarsus_L"), z->kj, z->tj, Z, q, 4, rq * .5, rs, .03 * T); }
    an_cap(f, grp, AN_B("tarsometatarsus_L"), z->tj, z->oj, rs * 1.25, rs * 1.02, rs * .8); static const double AT[4] = {28, 0, -27, 180}, LT[4] = {.80, 1, .80, .45};
    for (int i = 0; i < 4; i++) { const double r = AT[i] * M_PI / 180, l = a->toe * z->u * LT[i]; const AnV d = an_v(sin(r), 0, cos(r)), o = an_v(z->oj.x, rs * .95, z->oj.z); const AnV m = an_add(an_mad(o, d, l * .5), an_v(0, rs * .10, 0)), e = an_v(o.x + d.x * l, rs * .78, o.z + d.z * l); const int bn = AN_B(i == 3 ? "hallux_L" : "toes_L"); an_cap(f, grp, bn, o, m, rs * .92, rs * .80, rs * .5); an_cap(f, grp, bn, m, e, rs * .80, rs * .70, rs * .15);
        const double cl = rs * (a->hook > .5 ? 3.0 : 1.7); an_cap(f, grp, bn, an_add(e, an_v(0, rs * .15, 0)), an_add(an_mad(e, d, cl), an_v(0, -rs * .42, 0)), rs * .46, rs * .16, rs * .12); }
}
static double an_bird_fat(const void *c, AnV p, int bone) { const AnAz *z = c; const char *r = z->b->bone[bone].role; (void)p; return z->fat * .02 * (!strcmp(r, "pelvis") ? 1 : !strncmp(r, "hind_1", 6) ? .5 : .1); }
/* 3 no bico, nas unhas */
static int an_bird_part(const void *c, AnV p, int bone) {
    const AnAz *z = c; const char *r = z->b->bone[bone].role;
    if (!strcmp(r, "head") || !strcmp(r, "jaw") || !strcmp(r, "eye")) { const AnV d = an_sub(p, z->hc); return an_dot(d, z->hw) > z->sk * .555 && an_dot(d, z->hv) < z->sk * .22 && an_dot(d, z->hv) > (z->a->comb > 0 ? -z->sk * .235 : -z->sk * .30 - z->bd) ? 3 : 0; }
    if (!strcmp(r, "hind_4")) { const AnV d = an_v(p.x - z->oj.x, 0, p.z - z->oj.z); const double an = fabs(atan2(d.x, d.z)) * 180 / M_PI; return an_len(d) > z->a->toe * z->u * an_lerp(1, .80, an_smooth(8, 22, an)) + .004 ? 3 : 0; }
    if (!strcmp(r, "finger")) return z->oj.z - p.z > z->a->toe * z->u * .45 + .004 ? 3 : 0;
    return 0;
}
static void an_bird_color(const void *c, AnV p, AnV n, int bone, uint8_t *rgb) {
    const AnAz *z = c; const AnAve *a = z->a; const char *r = z->b->bone[bone].role; const double ns = an_noise(an_mul(p, 40)); double v[3];
    const AnV d = an_sub(p, z->hc); const double hz = an_dot(d, z->hw), hy = an_dot(d, z->hv); const double hd = an_smooth(z->sk * 1.6, z->sk * .7, an_len(d)); const int chick = a->comb > 0;
    const double bel = an_smooth(.1, -.75, an_dot(n, z->up)); for (int i = 0; i < 3; i++) { v[i] = an_lerp(a->body[i], a->belly[i], bel); if (!strncmp(r, "fore_", 5)) v[i] = a->wing[i]; else v[i] = an_lerp(v[i], a->head[i], hd); v[i] *= .92 + .16 * ns; }
    const int foot = !strcmp(r, "hind_3") || !strcmp(r, "hind_4") || !strcmp(r, "finger") || (!strcmp(r, "hind_2") && p.y < z->tj.y + .10 * z->T * (a->hook > .5 ? .2 : 1)); if (foot) for (int i = 0; i < 3; i++) v[i] = a->leg[i] * (.9 + .2 * ns);
    if (chick && hd > .5 && (hy > z->sk * .36 || (hy < -z->sk * .235 && hz > z->sk * .50) || (an_len(an_sub(p, z->eye)) < z->sk * .24))) { v[0] = 186; v[1] = 34; v[2] = 34; }
    if (!strcmp(a->name, "pigeon") && !strcmp(r, "neck")) { const double q = .5 + .5 * sin(p.y * 60 + p.z * 40); v[0] = an_lerp(v[0], an_lerp(70, 104, q), .6); v[1] = an_lerp(v[1], an_lerp(112, 74, q), .6); v[2] = an_lerp(v[2], an_lerp(92, 122, q), .6); }
    if (an_bird_part(z, p, bone)) for (int i = 0; i < 3; i++) v[i] = foot ? 38 : a->bilc[i];
    for (int i = 0; i < 3; i++) rgb[i] = (uint8_t)an_clamp(v[i] + .5, 0, 255);
}
/* pena: lamina fechada de secao em losango, 30 triangulos. o = raiz, d = direcao, up = face de cima */
static int an_feather(AnBody *b, AnV o, AnV d, AnV up, double len, double wid, double skew, double bend, int bone, const uint8_t *c0, const uint8_t *c1, double tipat) {
    AnMesh *m = &b->mesh; if (!an_mgrow(m, m->nv + 17, m->nt + 30)) return 0;
    d = an_unit(d); const AnV u = an_perp(up, d), s = an_cross(d, u); const int v0 = m->nv; static const double S[4] = {0, .22, .62, .90}, Wd[4] = {.30, .82, 1, .66}; const double th = fmin(wid * .06, len * .012);
    for (int i = 0; i < 17; i++) {
        const int r = i / 4, q = i % 4; const double t = i == 16 ? 1 : S[r], w = i == 16 ? 0 : Wd[r] * wid * .5; const AnV c = an_mad(an_mad(o, d, t * len), u, -bend * t * t * len); AnV p = c, nn = u;
        if (i < 16) { if (q == 0) p = an_mad(c, s, w * (1 + skew)); else if (q == 1) p = an_mad(c, u, th); else if (q == 2) p = an_mad(c, s, -w * (1 - skew)); else p = an_mad(c, u, -th); }
        if (q == 3 && i < 16) nn = an_mul(u, -1); else if (q == 0 && i < 16) nn = an_unit(an_mad(u, s, .5)); else if (q == 2) nn = an_unit(an_mad(u, s, -.5));
        const int k = v0 + i; an_to3(m->pos + 3 * k, p); an_to3(m->nrm + 3 * k, nn); m->uv[2 * k] = (float)(.96 + .025 * (q == 0 ? 1 : q == 2 ? -1 : 0) * (w > 0)); m->uv[2 * k + 1] = (float)(.05 + .45 * t); const double tk = an_smooth(tipat - .08, tipat + .08, t);
        for (int e = 0; e < 3; e++) m->col[4 * k + e] = an_linear((uint8_t)(an_lerp(c0[e], c1[e], tk) * (q == 1 ? .92 : q == 3 ? .84 : 1))); m->col[4 * k + 3] = 255; for (int e = 0; e < 4; e++) { m->joint[4 * k + e] = e ? 0 : (uint16_t)bone; m->weight[4 * k + e] = e ? 0 : 1; } m->fat[k] = 0;
    }
    uint32_t *q = m->idx + 3 * m->nt; int n = 0; const uint32_t a = (uint32_t)v0;
    #define AN_TR(x, y, z_) do { q[3 * n] = a + (uint32_t)(x); q[3 * n + 1] = a + (uint32_t)(y); q[3 * n + 2] = a + (uint32_t)(z_); n++; } while (0)
    for (int r = 0; r < 3; r++) for (int e = 0; e < 4; e++) { const int i = r * 4 + e, j = r * 4 + (e + 1) % 4; AN_TR(i, i + 4, j); AN_TR(j, i + 4, j + 4); }
    for (int e = 0; e < 4; e++) AN_TR(12 + e, 16, 12 + (e + 1) % 4);
    AN_TR(0, 1, 2); AN_TR(0, 2, 3);
    #undef AN_TR
    { const AnV p0 = an_f3(m->pos + 3 * q[0]), p1 = an_f3(m->pos + 3 * q[1]), p2 = an_f3(m->pos + 3 * q[2]); const AnV fn = an_cross(an_sub(p1, p0), an_sub(p2, p0)); if (an_dot(fn, an_sub(an_mul(an_add(p0, an_add(p1, p2)), 1 / 3.), an_mad(o, d, .11 * len))) < 0) for (int i = 0; i < n; i++) { const uint32_t x = q[3 * i + 1]; q[3 * i + 1] = q[3 * i + 2]; q[3 * i + 2] = x; } }
    memset(m->part + m->nt, 2, (size_t)n); m->nv += 17; m->nt += n; return 1;
}
static int an_bird_feathers(AnBody *b, const AnAz *z, int dense) {
    const AnAve *a = z->a; const double u = z->u; int ok = 1; const int np = 10, ns = a->hum > 150 ? 16 : 11; uint8_t cov[3]; for (int i = 0; i < 3; i++) cov[i] = (uint8_t)an_lerp(a->wing[i], a->body[i], .5);
    for (int sd = 1; sd >= -1 && ok; sd -= 2) {
        const char *bn[3] = {sd > 0 ? "humerus_L" : "humerus_R", sd > 0 ? "ulna_L" : "ulna_R", sd > 0 ? "manus_L" : "manus_R"}; int id[3]; for (int i = 0; i < 3; i++) id[i] = an_bone(b, bn[i]);
        const double lift = .004;
        #define AN_FE(p_, d_, l_, w_, sk_, bd_, bo_, c0_, c1_, t_) ok &= an_feather(b, an_side(p_, sd), an_side(d_, sd), an_v(0, 1, 0), l_, w_, (sk_) * sd, bd_, bo_, c0_, c1_, t_)
        for (int i = 0; i < np; i++) { const double t = (i + .5) / np; const AnV p = an_add(an_mix(z->wj, z->wt, t * .97), an_v(0, -lift - i * .0004, -.006)); const double an = an_lerp(8, 74, pow(t, 1.15)) * M_PI / 180, l = a->prim * u * (1 - .30 * pow(fabs(t - .72) / .72, 1.6)); AN_FE(p, an_v(sin(an), 0, -cos(an)), l, a->prim * u * an_lerp(.21, .145, a->slot * t), .25, .05, id[2], a->wing, a->tip, a->slot > .5 ? .45 : .68); }      /* primarias, na mao */
        for (int i = 0; i < ns; i++) { const double t = (i + .5) / ns; const AnV p = an_add(an_mix(z->ej, z->wj, t), an_v(0, -lift + i * .0003, -.006)); AN_FE(p, an_v(an_lerp(-.10, .13, t), 0, -1), a->sec * u * an_lerp(.92, 1.05, t), a->sec * u * (ns > 12 ? .20 : .27), .15, .06, id[1], a->wing, a->tip, .80); }      /* secundarias, na ulna */
        for (int i = 0; i < 4; i++) { const double t = (i + .8) / 4.6; AN_FE(an_add(an_mix(z->sj, z->ej, t), an_v(0, .002, -.006)), an_v(-.16, .02, -1), a->sec * u * an_lerp(.80, .92, t), a->sec * u * .34, 0, .08, id[0], cov, a->wing, .5); }      /* terciarias */
        for (int ro = 0; ro < (dense ? 2 : 1); ro++) { const double k = ro ? .30 : .50, y = .006 + .006 * ro; const int nc = ns; for (int i = 0; i < nc && ok; i++) { const double t = (i + .5) / nc; AN_FE(an_add(an_mix(z->ej, z->wj, t), an_v(0, y + i * .0002, .004)), an_v(.06, .0, -1), a->sec * u * k, a->sec * u * .30, 0, .10, id[1], ro ? a->body : cov, a->wing, .7); }
            for (int i = 0; i < 7 && ok; i++) { const double t = (i + .5) / 7, an = an_lerp(8, 66, t) * M_PI / 180; AN_FE(an_add(an_mix(z->wj, z->wt, t * .95), an_v(0, y - .003 + i * .0002, .002)), an_v(sin(an), 0, -cos(an)), a->prim * u * k * .72, a->prim * u * .17, 0, .06, id[2], ro ? a->body : cov, a->wing, .7); } }
    }
    const int tb = an_bone(b, "tail_1"); const AnV back = an_mul(an_unit(an_v(0, z->ax.y * .55, z->ax.z)), -1), tup = an_unit(an_cross(back, an_v(1, 0, 0))); const AnV T0 = an_mad(z->tb, z->ax, -.04 * z->T), Tu = tup.y < 0 ? an_mul(tup, -1) : tup;
    for (int i = 0; i < a->nr && ok; i++) { const double t = (i + .5) / a->nr * 2 - 1, an = t * (a->comb > 0 ? 16 : 24) * M_PI / 180; const AnV d = an_add(an_mul(back, cos(an)), an_v(sin(an), a->comb > 0 ? .55 : 0, 0)); ok &= an_feather(b, an_add(an_mad(T0, Tu, .010 + .006 * (1 - fabs(t))), an_v(t * .045 * z->T, 0, 0)), d, Tu, a->tail * u * (1 - .08 * fabs(t)), a->tail * u * .20, 0, a->comb > 0 ? .25 : .02, tb, a->wing, a->tip, .80); }
    for (int i = 0; i < 5 && ok; i++) { const double t = i / 2. - 1; const AnV d = an_add(back, an_v(t * .28, a->comb > 0 ? .30 : 0, 0)); ok &= an_feather(b, an_add(an_mad(an_mad(z->tb, z->ax, .05 * z->T), Tu, .052 * z->T), an_v(t * .05 * z->T, 0, 0)), d, Tu, a->tail * u * .42, a->tail * u * .20, 0, .10, tb, a->body, a->body, .7); }
    #undef AN_FE
    return ok;
}
static const AnAve *an_ave_find(const char *n) { if (!*n) return AN_AVE; for (size_t i = 0; i < sizeof AN_AVE / sizeof *AN_AVE; i++) if (!strcmp(n, AN_AVE[i].name)) return &AN_AVE[i]; return NULL; }
static int an_avian(AnBody *b, const AnParams *p, const uint8_t *coat, char *err, size_t cap) {
    AnAz *z = calloc(1, sizeof *z); AnPlan *pl = calloc(1, sizeof *pl); int ok = 0; double S = 1, M = 0; if (!z || !pl) { snprintf(err, cap, "out of memory"); goto end; }
    const AnAve *a = z->a = an_ave_find(p->breed); if (!a) { snprintf(err, cap, "breed: unknown bird '%s'", p->breed); goto end; }
    if (coat) { z->own = *a; for (int i = 0; i < 3; i++) { z->own.body[i] = z->own.belly[i] = z->own.head[i] = z->own.wing[i] = coat[i]; z->own.tip[i] = (uint8_t)(coat[i] * .45); } a = z->a = &z->own; }
    /* tamanho: os ossos seguem a raiz cubica da massa dentro da especie; o que passar disso e gordura */
    const double M0 = an_lerp(a->M, a->Mf, p->female); double k = cbrt(M0 / ((a->M + a->Mf) / 2)); if (p->height > 0) k = p->height; M = p->mass > 0 ? p->mass : M0; z->b = b; z->grow = 1; S = a->T / 1000 / .5; z->u = 1 / 1000. / S; z->g = 1;
    an_bird_pose(z); { const double top = z->hc.y + z->sk * .37; if (p->height > 0) { k = p->height / (top * S); if (p->mass <= 0) M = (a->M + a->Mf) / 2 * k * k * k; } } S *= k; const double Mn = (a->M + a->Mf) / 2 * k * k * k, ra = M / Mn; if (ra < .6 || ra > 1.8) { snprintf(err, cap, "mass: %.4g kg does not fit this %s (%.3g to %.3g)", M, a->name, Mn * .62, Mn * 1.75); goto end; }
    z->fat = p->fat >= 0 ? p->fat : an_clamp((.08 * Mn + .6 * (M - Mn)) / M, .03, .45); const double musk = (1 - z->fat) * M * .52 * p->muscle;
    an_bird_bones(b, z); b->mass = M; b->fat_kg = z->fat * M; b->muscle_kg = musk; b->other_kg = M - b->fat_kg - musk; b->height = (z->hc.y + z->sk * .37) * S;
    /* corpo com penas: 650 kg/m3 de volume externo, escolhido */
    const double want = M / 650 / (S * S * S), T = z->T; pl->lo = an_v(0, 0, z->tb.z - .30 * T); pl->hi = an_v(z->wt.x + .05, z->hc.y + z->sk * .4 + .10 + a->comb * z->u, fmax(z->hc.z + z->sk * .6 + z->bl, z->toe.z) + .08); pl->vh = .0085; double lo = .4, hi = 1.9;
    for (int it = 0; it < 9; it++) { an_bird_field(b, &pl->f, z); if (pl->f.over) { snprintf(err, cap, "internal: too many parts"); goto end; } an_bounds(&pl->f); const double V = an_volume(&pl->f, pl->lo, pl->hi, pl->vh, NULL, NULL, 0); if (fabs(V / want - 1) < .008) break; if (V > want) hi = z->g; else lo = z->g; const double n = z->g * pow(want / V, .55); z->g = n > lo && n < hi ? n : (lo + hi) / 2; }
    pl->keep = z->g; b->mass = M / (S * S * S); an_masses(b, pl); const double Mv = musk / 1060 / (S * S * S); AnMus mu = {b, &pl->f, 1, .02, AN_SRC_CHOSEN, 0}; const AnV keel = an_mad(an_mad(z->tb, z->ax, .55 * T), z->up, -.27 * T * z->g);
    AN_MU("pectoralis", -1, "pelvis", "humerus_L", keel, an_mix(z->sj, z->ej, .22), an_v(0, -1, 0), .42, 2, .4); AN_MU("supracoracoideus", -1, "pelvis", "humerus_L", an_mad(keel, z->up, .03), an_mix(z->sj, z->ej, .12), an_v(0, -1, 0), .07, 2, .4); AN_MU("biceps_brachii", -1, "humerus_L", "ulna_L", z->sj, an_mix(z->ej, z->wj, .12), an_v(0, 0, 1), .02, 1, .5); AN_MU("triceps_brachii", -1, "humerus_L", "ulna_L", an_mad(z->sj, z->ax, -.02), z->ej, an_v(0, 0, -1), .03, 1, .5);
    AN_MU("iliotibialis", -1, "pelvis", "tibiotarsus_L", an_v(.08 * T, z->hj.y + .10 * T, z->hj.z), z->kj, an_v(1, 0, 0), .12, 2, .5); AN_MU("flexor_cruris", -1, "pelvis", "tibiotarsus_L", an_v(.08 * T, z->hj.y, z->hj.z - .1 * T), an_mix(z->kj, z->tj, .15), an_v(0, 0, -1), .08, 1.5, .5); AN_MU("gastrocnemius", -1, "tibiotarsus_L", "tarsometatarsus_L", z->kj, z->tj, an_v(0, 0, -1), .10, 1, .3); AN_MU("tibialis_cranialis", -1, "tibiotarsus_L", "tarsometatarsus_L", an_mad(z->kj, z->ax, .02), z->tj, an_v(0, 0, 1), .05, 1, .3);
    an_mark(b, "vertex", an_bone(b, "head"), an_mad(z->hc, z->hv, z->sk * .37), 0); an_mark(b, "bill_tip", an_bone(b, "head"), an_mad(z->hc, z->hw, z->sk * .46 + z->bl), 0); an_mark(b, "breast", an_bone(b, "pelvis"), an_mad(z->tb, z->ax, .6 * T), an_girth(&pl->f, 0, an_mad(z->tb, z->ax, .6 * T), z->ax, an_v(1, 0, 0), .5)); an_mark(b, "tail_base", an_bone(b, "tail_1"), z->tb, 0); an_mark(b, "wing_tip_L", an_bone(b, "manus_L"), an_add(z->wt, an_mul(an_v(.9, 0, -.4), a->prim * z->u)), 0);
    if (p->no_mesh) { ok = 1; goto end; }
    pl->all = (AnPatch){.x = {1, 0, 0}, .y = {0, 1, 0}, .z = {0, 0, 1}, .lo = {0, -.02, pl->lo.z}, .hi = {pl->hi.x, pl->hi.y, pl->hi.z}, .h = .0052, .imp = 1};
    { const double K = z->sk; pl->cut[0] = (AnPatch){.o = z->hc, .x = {1, 0, 0}, .y = z->hv, .z = z->hw, .lo = {-.01, -.62 * K - a->comb * z->u * (a->comb > 0) * .8, -1.0 * K}, .hi = {1.0 * K, 1.0 * K + a->comb * z->u, .60 * K + z->bl}, .h = fmin(.0028, .024 * K), .imp = 14}; }
    { const double r = a->toe * z->u; pl->cut[1] = (AnPatch){.x = {1, 0, 0}, .y = {0, 1, 0}, .z = {0, 0, 1}, .lo = {fmax(.0005, z->oj.x - .85 * r), -.01, z->oj.z - 1.0 * r}, .hi = {z->oj.x + .85 * r, z->oj.y + .22 * (z->tj.y - z->oj.y) + .006, z->oj.z + 1.55 * r}, .h = .0026, .imp = 8}; }
    pl->ncut = 2; pl->fatat = an_bird_fat; pl->color = an_bird_color; pl->partat = an_bird_part; pl->ctx = z; pl->neye = 2;
    for (int i = 0; i < 2; i++) { pl->eye[i].c = an_side(z->eye, i ? -1 : 1); pl->eye[i].front = an_side(an_unit(an_v(1, 0, a->hook > .5 ? .55 : .3)), i ? -1 : 1); pl->eye[i].r = z->er; pl->eye[i].bone = an_bone(b, i ? "eye_R" : "eye_L"); memcpy(pl->eye[i].iris, a->iris, 3); pl->eye[i].ir = 1.35; }
    const int dense = p->max_tris >= 9000; const int nf = 2 * (10 + (a->hum > 150 ? 16 : 11) * (dense ? 3 : 2) + 4 + (dense ? 14 : 7)) + a->nr + 5; if (p->max_tris < nf * 30L + 2600) { snprintf(err, cap, "max_tris: a bird with feathers needs at least %ld", nf * 30L + 2600); goto end; }
    ok = an_meshit(b, pl, p->max_tris - nf * 30L, err, cap); if (ok && !an_bird_feathers(b, z, dense)) { ok = 0; snprintf(err, cap, "out of memory"); }
end:
    if (ok) { an_rescale(b, S); b->mass = M; }
    free(z); free(pl); return ok;
}
