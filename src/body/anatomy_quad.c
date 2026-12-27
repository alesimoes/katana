/* ---------- body/anatomy_quad.c: cachorro, gato e cavalo ----------
 * Tudo e montado com a cernelha a 1 m e reduzido ou ampliado no fim: as tolerancias da malha valem para um chihuahua e para um cavalo.
 * Fontes por numero em docs/body/anatomy.md; o que esta marcado "escolhido" e nosso. */
typedef struct { double t, top, bot, w, n; } AnSt;                       /* estacao do tronco: 0 = nadega, 1 = ponta do peito; bot em fracao da profundidade do peito */
typedef struct { double t, w, up, dn; } AnHs;                            /* estacao da cabeca, em fracao do comprimento dela */
enum { AE_ERECT, AE_DROP };
typedef struct {
    const char *name; int sp;
    double Wm, Wf, Mm, Mf;                                               /* cernelha e massa do adulto medio: macho, femea */
    double len, depth, breadth, tuck;                                    /* comprimento do tronco, fundo e largura do peito (fracao da cernelha), ventre recolhido 0..1 */
    double head, muzzle, hwide;                                          /* comprimento da cabeca / cernelha, focinho relativo, largura relativa */
    double neck, neckup, neckr;                                          /* comprimento, inclinacao em graus, grossura relativa */
    double limb, thigh;                                                  /* grossura dos ossos longos e da coxa, relativa */
    int ear; double earlen; double tail, tailup;                         /* orelha / cabeca; rabo / cernelha, graus acima da horizontal */
    int coat; uint8_t c0[3], c1[3];                                      /* pelagem: 0 lisa, 1 manto, 2 tigrada, 3 baia, 4 lisa com peito claro */
    int src;                                                             /* origem de altura e massa */
} AnQuad;
static const AnQuad AN_QUAD[] = {
    /* cachorro */
    {"shepherd", AN_DOG, .625, .575, 35, 27, 1.13, .465, .30, .35, .41, 1.0, 1.0, .34, 40, 1.12, 1.0, 1.0, AE_ERECT, .38, .66, -58, 1, {140, 92, 50}, {30, 25, 23}, AN_SRC_PUBLISHED},
    {"labrador", AN_DOG, .565, .55, 32.5, 28, 1.08, .50, .36, .15, .42, .88, 1.12, .34, 40, 1.18, 1.12, 1.08, AE_DROP, .40, .62, -20, 0, {196, 158, 102}, {196, 158, 102}, AN_SRC_PUBLISHED},
    {"greyhound", AN_DOG, .735, .695, 33, 28, 1.02, .50, .25, 1.0, .37, 1.12, .78, .42, 48, .80, .86, 1.15, AE_DROP, .30, .66, -66, 0, {120, 112, 108}, {120, 112, 108}, AN_SRC_CHOSEN},
    {"dachshund", AN_DOG, .23, .215, 9, 8, 1.90, .68, .56, .20, .86, 1.08, .74, .56, 42, 1.75, 1.75, 1.35, AE_DROP, .50, .95, -12, 0, {116, 58, 30}, {116, 58, 30}, AN_SRC_CHOSEN},
    {"chihuahua", AN_DOG, .20, .19, 2.4, 2.1, 1.06, .48, .37, .50, .56, .62, 1.25, .40, 52, .95, .95, .95, AE_ERECT, .60, .70, 35, 4, {198, 146, 88}, {236, 220, 196}, AN_SRC_CHOSEN},
    {"mastiff", AN_DOG, .76, .70, 80, 66, 1.12, .53, .42, .10, .42, .66, 1.38, .32, 36, 1.45, 1.35, 1.10, AE_DROP, .34, .62, -58, 4, {186, 146, 98}, {212, 184, 146}, AN_SRC_CHOSEN},
    {"terrier", AN_DOG, .35, .33, 7.5, 6.6, 1.02, .50, .34, .30, .50, .92, .88, .38, 50, 1.08, 1.05, 1.05, AE_DROP, .30, .40, 60, 4, {232, 226, 214}, {150, 96, 52}, AN_SRC_CHOSEN},
    /* gato */
    {"cat", AN_CAT, .271, .247, 5.6, 4.5, 1.34, .50, .46, .30, .36, 1.0, 1.0, .30, 34, .50, 1.02, 1.0, AE_ERECT, .38, 1.05, -30, 2, {150, 132, 108}, {58, 48, 40}, AN_SRC_PUBLISHED},
    {"siamese", AN_CAT, .28, .255, 4.8, 3.7, 1.38, .46, .39, .55, .35, 1.12, .86, .34, 38, .72, .88, .95, AE_ERECT, .50, 1.20, -30, 5, {222, 204, 176}, {74, 52, 42}, AN_SRC_CHOSEN},
    {"persian", AN_CAT, .25, .235, 5.8, 4.6, 1.28, .54, .52, .05, .37, .62, 1.12, .24, 30, 1.25, 1.25, 1.10, AE_ERECT, .32, .85, -30, 0, {206, 200, 192}, {206, 200, 192}, AN_SRC_CHOSEN},
    /* cavalo */
    {"horse", AN_HORSE, 1.60, 1.56, 520, 490, 1.03, .477, .30, .12, .39, 1.0, 1.0, .53, 46, 1.0, 1.0, 1.0, AE_ERECT, .37, .52, -78, 3, {112, 58, 30}, {26, 20, 18}, AN_SRC_PUBLISHED},
    {"thoroughbred", AN_HORSE, 1.638, 1.60, 520, 490, 1.045, .478, .28, .30, .375, 1.02, .94, .56, 46, .92, .96, 1.02, AE_ERECT, .37, .50, -78, 3, {92, 44, 24}, {22, 17, 16}, AN_SRC_PUBLISHED},
    {"draft", AN_HORSE, 1.72, 1.66, 850, 780, 1.08, .51, .37, .04, .40, 1.0, 1.10, .50, 44, 1.34, 1.36, 1.15, AE_ERECT, .34, .48, -80, 3, {70, 42, 28}, {24, 19, 18}, AN_SRC_CHOSEN},
    {"pony", AN_HORSE, 1.25, 1.22, 260, 245, 1.05, .495, .32, .03, .41, .96, 1.06, .48, 44, 1.12, 1.08, 1.04, AE_ERECT, .34, .56, -80, 3, {150, 104, 62}, {64, 44, 32}, AN_SRC_CHOSEN},
};
/* ossos longos / cernelha e angulos internos em pe. gato: [CATB] media dos sexos; cavalo: [HORSE] grupo TN; cachorro: escolhidos sobre os angulos de [DOGROM] */
typedef struct { double sc, hu, ra, mc, fp, pe, fe, ti, mt, hp; double as, el, ca, fpa, hip, st, ta, hpa; double sc0; } AnLegs;
static const AnLegs AN_LEGS[3] = {
    {.27, .285, .285, .125, .10, .27, .315, .315, .205, .10, 120, 142, 188, 58, 94.4, 128, 148, 62, 22},
    {.27, .387, .375, .13, .13, .325, .415, .437, .23, .13, 112, 131, 184, 62, 92, 110, 140, 66, 18},
    {.311, .189, .242, .146, .061, .226, .221, .316, .182, .059, 104.7, 136.8, 180, 26, 88.6, 118.7, 146, 21, 30} };
static const AnHs AN_HEADS[3][8] = {
    {{0, .17, .15, .16}, {.14, .245, .20, .22}, {.30, .270, .205, .24}, {.45, .220, .165, .24}, {.58, .158, .112, .205}, {.78, .132, .100, .175}, {.94, .110, .092, .135}, {1, .088, .070, .085}},
    {{0, .24, .24, .20}, {.16, .34, .33, .28}, {.38, .395, .345, .33}, {.56, .345, .265, .335}, {.70, .285, .175, .310}, {.84, .225, .125, .270}, {.95, .180, .095, .200}, {1, .110, .055, .110}},
    {{0, .110, .10, .13}, {.12, .150, .125, .22}, {.26, .172, .130, .285}, {.40, .162, .125, .260}, {.58, .108, .105, .175}, {.76, .090, .090, .130}, {.90, .102, .085, .135}, {1, .075, .055, .085}} };
static const AnSt AN_TRUNK[3][9] = {
    {{0, .85, .30, .26, 2}, {.10, .955, .46, .74, 2.1}, {.24, .985, .60, .80, 2.1}, {.38, .960, .70, .78, 2.1}, {.54, .950, .88, .93, 2.1}, {.68, .960, .985, 1.0, 2.15}, {.80, .985, 1.0, .96, 2.2}, {.91, .930, .90, .80, 2.1}, {1, .80, .66, .44, 2}},
    {{0, .88, .30, .28, 2}, {.10, 1.0, .52, .78, 2.1}, {.24, 1.045, .78, .88, 2.1}, {.38, 1.035, .92, .94, 2.1}, {.54, 1.0, .97, 1.0, 2.1}, {.68, .970, 1.0, .98, 2.1}, {.80, .970, .98, .90, 2.1}, {.91, .900, .90, .74, 2.1}, {1, .79, .70, .44, 2}},
    {{0, .85, .34, .30, 2}, {.10, .955, .62, .84, 2.15}, {.22, .995, .86, .98, 2.15}, {.36, .965, .99, 1.0, 2.15}, {.52, .940, 1.03, 1.05, 2.15}, {.66, .950, 1.02, 1.0, 2.15}, {.79, .990, 1.0, .88, 2.15}, {.90, .930, .88, .78, 2.1}, {1, .80, .52, .42, 2}} };
typedef struct { const AnQuad *q; AnQuad own; int sp; double W, M, g, grow, headk, limbk, fat, musk; AnBody *b;
    AnV wi, sj, ej, cj, mj, fj, ft, il, hj, kj, tj, oj, pj, ht, n0, n1, hw, hv, eye, nose; double HL, zb, zf, er; int wt, gt; } AnQz;
static AnV an_dirz(double deg) { const double r = deg * M_PI / 180; return an_v(0, -cos(r), sin(r)); }      /* 0 = para baixo, + = para a frente */

static void an_quad_pose(AnQz *z) {
    const AnQuad *q = z->q; const AnLegs *l = &AN_LEGS[z->sp - AN_DOG]; const double CB = q->breadth / 2, len = q->len * (1 - .10 * (1 - z->grow));
    /* frente: da cernelha ao chao; os comprimentos sao escalados juntos para fechar a altura */
    double th[5]; th[0] = l->sc0; th[1] = th[0] - (180 - l->as); th[2] = th[1] + (180 - l->el); th[3] = th[2] - (180 - l->ca); th[4] = l->fpa; const double L[5] = {l->sc, l->hu, l->ra, l->mc, l->fp};
    const double sole = z->sp == AN_HORSE ? .0 : .022 * q->limb; double drop = 0; for (int i = 0; i < 5; i++) drop += L[i] * cos(th[i] * M_PI / 180); double k = (.965 - sole) / drop;
    AnV p = an_v(0, .965, 0), P[6]; P[0] = p; for (int i = 0; i < 5; i++) { p = an_mad(p, an_dirz(th[i]), L[i] * k); P[i + 1] = p; }
    const double fx = CB * .78, dz = len * .5 - .035 - P[1].z; for (int i = 0; i < 6; i++) { P[i].z += dz; P[i].x = i == 0 ? CB * .30 : fx; }
    z->wi = P[0]; z->sj = P[1]; z->ej = P[2]; z->cj = P[3]; z->mj = P[4]; z->ft = P[5]; z->zf = len * .5; z->zb = -len * .5;
    /* atras: do quadril ao chao */
    double hh = z->sp == AN_HORSE ? .815 : z->sp == AN_CAT ? .84 : .80; double t0 = l->hip - 90 + (z->sp == AN_HORSE ? 31 : z->sp == AN_CAT ? 26 : 18); double u[4]; u[0] = t0; u[1] = u[0] - (180 - l->st); u[2] = u[1] + (180 - l->ta); u[3] = l->hpa; const double Lh[4] = {l->fe, l->ti, l->mt, l->hp};
    drop = 0; for (int i = 0; i < 4; i++) drop += Lh[i] * cos(u[i] * M_PI / 180);
    k = (hh - sole) / drop; p = an_v(0, hh, 0); P[0] = p; for (int i = 0; i < 4; i++) { p = an_mad(p, an_dirz(u[i]), Lh[i] * k); P[i + 1] = p; }
    const double hz = z->zb + (z->sp == AN_HORSE ? .135 : .115); for (int i = 0; i < 5; i++) { P[i].z += hz; P[i].x = CB * (i ? .80 : .62); }
    z->hj = P[0]; z->kj = P[1]; z->tj = P[2]; z->pj = P[3]; z->ht = P[4]; z->il = an_v(0, z->sp == AN_HORSE ? .93 : .925, z->hj.z + l->pe * .62);
    /* pescoco e cabeca */
    const double a = q->neckup * M_PI / 180; z->n0 = an_v(0, .80, z->zf - .13); z->n1 = an_add(z->n0, an_mul(an_v(0, sin(a), cos(a)), q->neck * (1 - .22 * (1 - z->grow))));
    const double hp = (z->sp == AN_HORSE ? 48 : z->sp == AN_CAT ? 14 : 16) * M_PI / 180; z->hw = an_v(0, -sin(hp), cos(hp)); z->hv = an_v(0, cos(hp), sin(hp)); z->HL = q->head * z->headk;
}
#define AN_HP(t, x, y) an_add(an_mad(an_mad(z->n1, z->hw, ((t) - .06) * z->HL), z->hv, (y) * z->HL), an_v((x) * z->HL, 0, 0))
static double an_muz(const AnQz *z, double t) { return t < .45 ? t : .45 + (t - .45) * z->q->muzzle; }      /* o focinho estica ou encolhe a frente dos olhos */

static void an_quad_bones(AnBody *b, AnQz *z) {
    const AnV X = {1, 0, 0}, mX = {-1, 0, 0}; const AnLegs *l = &AN_LEGS[z->sp - AN_DOG]; const int horse = z->sp == AN_HORSE; int L, R, L2, R2; const int dsrc = z->sp == AN_DOG ? AN_SRC_DERIVED : AN_SRC_CHOSEN; b->nb = 0;
    const AnV sac = an_v(0, z->il.y - .02, z->il.z), cv = an_v(0, .80, z->zf - .13), t10 = an_v(0, .90, an_lerp(sac.z, cv.z, .52)), l2 = an_v(0, .915, an_lerp(sac.z, cv.z, .26));
    const int root = an_newbone(b, "root", "root", -1, an_v(0, 0, 0), an_v(0, 0, .1), X), pel = an_newbone(b, "pelvis", "pelvis", root, an_v(0, z->hj.y, z->hj.z), sac, X); an_lim(b, pel, -180, 180, -180, 180, -180, 180, AN_SRC_CHOSEN);
    const double fl = horse ? .45 : z->sp == AN_CAT ? 1.5 : 1; const int s1 = an_newbone(b, "spine_1", "spine", pel, sac, l2, X), s2 = an_newbone(b, "spine_2", "spine", s1, l2, t10, X), ct = an_newbone(b, "chest", "chest", s2, t10, cv, X);
    an_lim(b, s1, -20 * fl, 25 * fl, -5, 5, -12 * fl, 12 * fl, AN_SRC_CHOSEN); an_lim(b, s2, -12 * fl, 18 * fl, -8 * fl, 8 * fl, -14 * fl, 14 * fl, AN_SRC_CHOSEN); an_lim(b, ct, -5, 8, -10, 10, -8, 8, AN_SRC_CHOSEN);
    int p = ct; for (int i = 0; i < 3; i++) { char n[16]; snprintf(n, sizeof n, "neck_%d", i + 1); p = an_newbone(b, n, "neck", p, an_mix(z->n0, z->n1, i / 3.), an_mix(z->n0, z->n1, (i + 1) / 3.), X); an_lim(b, p, -30, 35, -20, 20, -30, 30, AN_SRC_CHOSEN); }
    const int hd = an_newbone(b, "head", "head", p, z->n1, AN_HP(an_muz(z, .98), 0, 0), X); an_lim(b, hd, -45, 45, -45, 45, -25, 25, AN_SRC_CHOSEN);
    const int jw = an_newbone(b, "jaw", "jaw", hd, AN_HP(.24, 0, -.08), AN_HP(an_muz(z, .90), 0, -.13), X); an_lim(b, jw, 0, horse ? 20 : 45, -4, 4, -4, 4, AN_SRC_CHOSEN);
    an_pair(b, "eye", "eye", hd, hd, z->eye, an_mad(z->eye, an_unit(an_v(horse ? 1 : .55, .1, 1)), z->er), X, &L, &R); an_lim2(b, L, R, -20, 20, 0, 0, -20, 20, AN_SRC_CHOSEN);
    const double el = z->q->earlen * z->HL; const AnV e0 = AN_HP(horse ? .06 : .14, horse ? .085 : z->sp == AN_CAT ? .23 : z->q->ear == AE_DROP ? .195 * z->q->hwide : .17, horse ? .10 : z->sp == AN_CAT ? .25 : .15); const AnV ed = z->q->ear == AE_ERECT ? an_unit(an_v(.28, 1, horse ? .15 : -.05)) : an_unit(an_v((.10 * z->q->hwide + .035) / z->q->earlen, -.95, .16));      /* a orelha caida desvia da largura da cabeca */
    an_pair(b, "ear", "ear", hd, hd, e0, an_mad(e0, ed, el), X, &L, &R); an_lim2(b, L, R, -60, 60, -60, 60, -35, 35, AN_SRC_CHOSEN);
    { const int nt = horse ? 5 : z->sp == AN_CAT ? 7 : 6; p = pel; const double tl = z->q->tail * an_lerp(.8, 1, z->grow), up = z->q->tailup; AnV h = an_v(0, horse ? .875 : z->sp == AN_CAT ? .915 : .875, z->zb + .045); for (int i = 0; i < nt; i++) { char n[16]; snprintf(n, sizeof n, "tail_%d", i + 1);
        const double f = (double)i / (nt - 1), a = (up > 0 ? an_lerp(up * .6, up * 1.6, f) : z->sp == AN_CAT ? an_lerp(-10, up * 1.9, sin(f * 2.4)) : an_lerp(up * .45, up, fmin(1, f * 2.2))) * M_PI / 180; const AnV t = an_mad(h, an_v(0, sin(a), -cos(a)), tl / nt); p = an_newbone(b, n, "tail", p, h, t, X); an_lim(b, p, -35, 35, -10, 10, -35, 35, AN_SRC_CHOSEN); h = t; } }
    /* perna da frente: limites pelos angulos internos extremos menos o angulo de repouso */
    an_pair(b, "scapula", "girdle", ct, ct, z->wi, z->sj, X, &L, &R); an_lim2(b, L, R, -20, 20, 0, 0, -5, 8, AN_SRC_CHOSEN);
    #define AN_LEG(nm, role, a, b_, ax, ...) do { an_pair(b, nm, role, L, R, a, b_, ax, &L2, &R2); an_lim2(b, L2, R2, __VA_ARGS__); L = L2; R = R2; } while (0)
    const double tw = horse ? .4 : 1;
    AN_LEG("humerus", "fore_1", z->sj, z->ej, X, horse ? -35 : -(164.5 - l->as), horse ? 45 : l->as - 47.9, -20 * tw, 20 * tw, -10 * tw, 30 * tw, dsrc); AN_LEG("radius", "fore_2", z->ej, z->cj, mX, horse ? -10 : -(165.6 - l->el), horse ? 85 : l->el - 32.1, -25 * tw, 25 * tw, 0, 0, dsrc);
    AN_LEG("metacarpus", "fore_3", z->cj, z->mj, X, horse ? -2 : -12, horse ? 115 : 145, -5, 5, horse ? -2 : -10.6, horse ? 2 : 11.1, dsrc);
    if (horse) { const AnV m = an_mix(z->mj, z->ft, .52); AN_LEG("fore_pastern", "fore_4", z->mj, m, X, -35, 90, 0, 0, -3, 3, AN_SRC_CHOSEN); AN_LEG("fore_hoof", "fore_5", m, z->ft, X, -20, 30, 0, 0, -3, 3, AN_SRC_CHOSEN); } else AN_LEG("fore_paw", "fore_4", z->mj, z->ft, X, -40, 60, 0, 0, -5, 5, AN_SRC_CHOSEN);
    L = R = pel; AN_LEG("femur", "hind_1", z->hj, z->kj, mX, horse ? -35 : -59.2, horse ? 45 : 49.6, -20 * tw, 20 * tw, -10 * tw, 45 * tw, dsrc); AN_LEG("tibia", "hind_2", z->kj, z->tj, X, horse ? -30 : -(165.6 - l->st), horse ? 75 : l->st - 40.2, -8, 8, 0, 0, dsrc);
    AN_LEG("metatarsus", "hind_3", z->tj, z->pj, mX, horse ? -20 : -(178 - l->ta), horse ? 85 : l->ta - 40.4, -5, 5, -5, 5, dsrc);
    if (horse) { const AnV m = an_mix(z->pj, z->ht, .52); AN_LEG("hind_pastern", "hind_4", z->pj, m, X, -35, 90, 0, 0, -3, 3, AN_SRC_CHOSEN); AN_LEG("hind_hoof", "hind_5", m, z->ht, X, -20, 30, 0, 0, -3, 3, AN_SRC_CHOSEN); } else AN_LEG("hind_paw", "hind_4", z->pj, z->ht, X, -40, 60, 0, 0, -5, 5, AN_SRC_CHOSEN);
}

/* pata: coxim, quatro dedos e unhas; casco: cone cortado */
static void an_paw(AnField *f, int grp, int bone, AnV a, AnV t, double r, double sole) {
    const double fw = t.z - a.z; an_ell(f, AN_ELL, grp, bone, an_v(a.x, sole + r * .80, a.z + fw * .42), an_v(1, 0, 0), an_v(0, 1, 0), r * 1.15, r * .85, fmax(fw * .62, r * 1.1), r * .35);
    static const double X[4] = {-.78, -.27, .27, .78}, Z[4] = {.70, 1.0, 1.0, .70};
    for (int i = 0; i < 4; i++) { const AnV c = an_v(a.x + X[i] * r * 1.1, sole + r * .52, a.z + fw * Z[i] - r * .1); an_ell(f, AN_ELL, grp, bone, c, an_v(1, 0, 0), an_v(0, 1, 0), r * .37, r * .52, r * .72, r * .10); an_cap(f, grp, bone, an_add(c, an_v(0, r * .02, r * .55)), an_add(c, an_v(0, -r * .28, r * .98)), r * .13, r * .05, r * .06); }
    for (int i = 0; i < 3; i++) an_ell(f, AN_CUT, grp, bone, an_v(a.x + (i - 1) * .54 * r * 1.1, sole + r * 1.0, a.z + fw * .98), an_v(1, 0, 0), an_v(0, 1, 0), r * .045, r * .55, r * .65, r * .10);
}
static void an_quad_field(AnBody *b, AnField *f, AnQz *z) {
    memset(f, 0, sizeof *f); b->nm = 0; const AnQuad *q = z->q; const int horse = z->sp == AN_HORSE, cat = z->sp == AN_CAT; const AnV X = {1, 0, 0}, Y = {0, 1, 0}, Z = {0, 0, 1};
    const double g = z->g, CB = q->breadth / 2 * g, CDp = q->depth * (.55 + .45 * g) * an_lerp(.92, 1, z->grow), lk = q->limb * z->limbk * sqrt(g);
    #define AN_B(n) an_bone(b, n)
    int bone = AN_B("chest"), grp = z->gt = an_group(f, 0, 0); const double y = .72, T = z->zf - z->zb; AnKey k[9];
    for (int i = 0; i < 9; i++) { const AnSt *s = &AN_TRUNK[z->sp - AN_DOG][i]; const double tk = q->tuck * .30 * exp(-pow((s->t - .34) / .20, 2)), fatb = .25 * fmax(0, z->fat - .22) * exp(-pow((s->t - .45) / .25, 2)), bot = 1 - CDp * (s->bot * (1 - tk) + fatb); k[i] = (AnKey){s->t, CB * s->w, s->top - y, fmax(y - bot, .03), s->n, 0, 0}; }
    an_tube(f, grp, bone, an_v(0, y, z->zb + .035), an_v(0, y, z->zf - .055), Y, k, 9, .04, .065, 0);
    const double Mv = z->musk / 1060;      /* m3 de musculo em escala de 1 m, repartido pelas fracoes abaixo (escolhidas) */
    AnMus mu = {b, f, 1, cat ? .045 : .026, AN_SRC_CHOSEN, cat ? .22 : horse ? .75 : .65};
    #define AN_MU(nm, gr, b0, b1, p0, p1, out, share, flat, mid) an_musc(&mu, nm, gr, AN_B(b0), AN_B(b1), p0, p1, out, Mv * (share) * 5e5, flat, mid)
    AN_MU("longissimus", grp, "pelvis", "chest", an_v(CB * .28, .925, z->zb + .22 * T), an_v(CB * .26, .925, z->zb + .74 * T), Y, .11, 1.3, .5);
    AN_MU("trapezius", -1, "chest", "scapula_L", an_v(.01, .95, z->wi.z - .05), an_mix(z->wi, z->sj, .4), X, .03, 4, .5);
    AN_MU("latissimus_dorsi", grp, "spine_2", "humerus_L", an_v(CB * .62, .86, z->zb + .48 * T), an_v(CB * .82, z->sj.y + .02, z->sj.z - .10), X, .05, 3.6, .65);
    AN_MU("pectorals", grp, "chest", "humerus_L", an_v(CB * .14, 1 - CDp * .86, z->zf - .16), an_v(CB * .72, z->sj.y - .03, z->sj.z - .02), Z, .07, 1.7, .4);
    AN_MU("abdominals", -1, "chest", "pelvis", an_v(CB * .3, 1 - CDp, z->zb + .62 * T), an_v(CB * .2, .70, z->zb + .08), an_v(0, -1, 0), .07, 5, .5);
    const int sg = horse ? grp : -1;      /* no cachorro e no gato a escapula some na massa do ombro */
    AN_MU("supraspinatus", sg, "scapula_L", "humerus_L", an_mad(z->wi, Z, .02), an_mad(z->sj, Z, .015), X, .025, 1.6, .55);
    AN_MU("infraspinatus", sg, "scapula_L", "humerus_L", an_mad(an_v(CB * .62, z->wi.y - .02, z->wi.z), Z, -.035), an_mad(z->sj, Z, -.02), X, .03, 1.9, .55);
    an_ell(f, AN_ELL, grp, bone, an_v(0, 1 - CDp * .80, z->zf - .15), X, Y, CB * .62, CDp * .24, .085, .07);      /* peito entre os bracos */
    /* ombro e braco colados ao tronco */
    const double ar = (horse ? .075 : cat ? .058 : .062) * lk; { const AnV m = an_mix(z->sj, z->ej, .42); an_ell(f, AN_ELL, grp, AN_B("scapula_L"), an_v(CB * .80, z->sj.y + .035, z->sj.z - .012), X, Y, ar * .62, ar * 1.35, ar * 1.15, .035); an_ell(f, AN_ELL, grp, AN_B("humerus_L"), an_v(z->sj.x, m.y, m.z - ar * .3), X, an_sub(z->ej, z->sj), ar * .80, an_len(an_sub(z->ej, z->sj)) * .55, ar * 1.35, .030); }
    if (cat) { an_ell(f, AN_ELL, grp, bone, an_v(0, z->sj.y + .075, z->sj.z - .055), X, Y, CB * .86, .175, .150, .07); an_ell(f, AN_ELL, grp, bone, an_v(0, z->sj.y + .02, z->sj.z + .015), X, Y, CB * .70, .150, .085, .07); }
    else if (!horse) { an_ell(f, AN_ELL, grp, bone, an_v(0, z->sj.y + .055, z->sj.z - .055), X, Y, CB * .84, .150, .130, .06); an_ell(f, AN_ELL, grp, bone, an_v(0, z->sj.y, z->sj.z + .005), X, Y, CB * .74, .120, .075, .06); }      /* cintura do ombro: liga o tronco, a escapula e o pescoco */
    /* pescoco */
    grp = an_group(f, z->gt, horse ? .055 : cat ? .080 : .045); const double NL = an_len(an_sub(z->n1, z->n0)), HK = AN_HEADS[z->sp - AN_DOG][1].w * q->hwide * z->HL, nb = q->neckr * sqrt(g) * (horse ? .152 : cat ? .128 : .118), nt = horse ? .088 * q->neckr : HK * (cat ? .70 : .88) * (.8 + .2 * q->neckr); const AnV nw = an_unit(an_sub(z->n1, z->n0)), nv = an_unit(an_v(0, nw.z, -nw.y)); (void)NL; bone = AN_B("neck_1");
    { const double wn = horse ? .55 : .92; const AnKey n[4] = {{0, nb * wn * 1.05, nb * 1.15, nb * 1.35, 2.1, 0, 0}, {.35, nb * wn * .82, nb * .98, nb * 1.08, 2.1, 0, 0}, {.72, an_lerp(nb * wn, nt * (horse ? .72 : 1), .75) * .92, an_lerp(nb, nt, .7), an_lerp(nb, nt, .75), 2.1, 0, 0}, {1, nt * (horse ? .72 : 1) * .94, nt * .74, nt * 1.0, 2.1, 0, 0}}; an_tube(f, grp, bone, an_mad(z->n0, nw, -.06), an_mad(z->n1, nw, -.01), nv, n, 4, .05, .06, 0); const int ng = grp;
      AN_MU("splenius", -1, "chest", "head", an_mad(z->n0, nv, nb * .6), an_mad(z->n1, nv, nt * .6), nv, .05, 1.5, .4); AN_MU("brachiocephalicus", -1, "head", "humerus_L", an_add(an_mad(z->n1, nv, -nt * .3), an_v(nt * .6, 0, 0)), an_v(CB * .66, z->sj.y + .02, z->sj.z + .015), an_v(1, 0, .4), .035, 1.6, .6);
      grp = an_group(f, ng, .10 * z->HL); }
    /* cabeca */
    { const int hb = AN_B("head"); const AnHs *s = AN_HEADS[z->sp - AN_DOG]; const double H = z->HL; AnKey n[8]; const double tm = an_muz(z, 1);
      for (int i = 0; i < 8; i++) n[i] = (AnKey){an_muz(z, s[i].t) / tm, s[i].w * H * q->hwide, s[i].up * H, s[i].dn * H * (s[i].t > .5 ? an_lerp(1, q->hwide, .5) : 1), 2.15, 0, 0};
      an_tube(f, grp, hb, AN_HP(0, 0, 0), AN_HP(tm, 0, 0), z->hv, n, 8, .07 * H, .045 * H, 0);
      const AnV zy = an_mad(z->eye, z->hv, -.075 * H); an_cap(f, grp, hb, an_mad(zy, z->hw, .02 * H), an_mad(an_mad(zy, z->hw, -.20 * H), X, .015 * H), .026 * H, .030 * H, .05 * H);      /* arco zigomatico */
      an_ell(f, AN_ELL, grp, AN_B("jaw"), AN_HP(horse ? .27 : .27, s[2].w * q->hwide * .62, -s[2].dn * .42), X, z->hv, .075 * H, (horse ? .15 : .10) * H, .11 * H, .05 * H);      /* masseter */
      if (horse) an_ell(f, AN_ELL, grp, hb, an_add(an_mad(z->eye, z->hv, z->er * 1.15), an_v(-z->er * .25, 0, 0)), z->hw, z->hv, z->er * 1.4, z->er * .36, z->er * .8, z->er * 1.0);      /* arcada */
      an_ell(f, AN_CUT, grp, hb, an_mad(z->eye, an_unit(an_v(horse || z->sp == AN_DOG ? .75 : .45, .05, .8)), z->er * .55), an_unit(an_v(horse ? 1 : .6, 0, horse ? .2 : 1)), z->hv, z->er * .95, z->er * (cat ? .78 : .66), z->er * 1.02, z->er * .25);
      for (int i = 0; i < 1; i++) { const double lx = .10 * q->hwide; an_cap(f, grp, AN_B("jaw"), AN_HP(an_muz(z, .92), 0, horse ? -.09 : -.105), AN_HP(an_muz(z, .60), lx * .5, -.13), .035 * H, .035 * H, .04 * H); AnPrim *c = an_ell(f, AN_CUT, grp, AN_B("jaw"), AN_HP(an_muz(z, horse ? .93 : .80), .10 * q->hwide, horse ? -.055 : cat ? -.115 : -.075), z->hw, z->hv, (horse ? .10 : cat ? .10 : .22) * H * q->muzzle, .008 * H, .07 * H, .012 * H); (void)c; }      /* boca */
      if (!horse) { an_ell(f, AN_ELL, grp, hb, z->nose, X, z->hv, (cat ? .052 : .056) * H * q->hwide, (cat ? .032 : .044) * H, .040 * H, .012 * H); an_ell(f, AN_CUT, grp, hb, an_add(z->nose, an_add(an_mul(z->hw, .038 * H), an_v(.030 * H, 0, 0))), X, z->hv, .014 * H, .012 * H, .022 * H, .006 * H); }
      else an_ell(f, AN_CUT, grp, hb, AN_HP(.945, .098, .022), z->hw, z->hv, .030 * H, .020 * H, .030 * H, .012 * H);
      /* orelha */
      const int hg = grp; const AnBone *e = &b->bone[AN_B("ear_L")]; const AnV e0 = an_f3(e->head), e1 = an_f3(e->tail), ew = an_unit(an_sub(e1, e0)); const double L = an_len(an_sub(e1, e0)); grp = an_group(f, hg, .03 * H); bone = AN_B("ear_L");
      if (q->ear == AE_ERECT) { const double w = L * (horse ? .25 : cat ? .40 : .34); const AnV fr = an_unit(an_v(horse ? .5 : .35, 0, 1)); const AnKey n2[4] = {{0, w * .80, w * .55, w * .55, 2, 0, 0}, {.30, w, w * .42, w * .46, 2, 0, 0}, {.70, w * .62, w * .24, w * .30, 2, 0, 0}, {1, w * .15, w * .12, w * .14, 2, 0, 0}}; an_tube(f, grp, bone, an_mad(e0, ew, -.10 * L), an_mad(e1, ew, -.04 * L), fr, n2, 4, w * .3, w * .16, 0); an_ell(f, AN_CUT, grp, bone, an_mad(an_mad(e0, ew, (horse ? .48 : .42) * L), fr, w * (horse ? .58 : .52)), an_cross(ew, fr), fr, w * (horse ? .5 : .62), w * (horse ? .38 : .62), L * (horse ? .28 : .40), w * .10); }
      else { const double w = L * .36; const AnV fr = an_unit(an_v(1, .5, 0)); const AnKey n2[4] = {{0, w * .60, w * .20, w * .20, 2, 0, 0}, {.40, w, w * .17, w * .17, 2, 0, 0}, {.78, w * .80, w * .14, w * .14, 2, 0, 0}, {1, w * .35, w * .12, w * .12, 2, 0, 0}}; an_tube(f, grp, bone, an_mad(e0, ew, -.05 * L), e1, fr, n2, 4, w * .3, w * .28, 0); } }
    /* rabo */
    { grp = an_group(f, z->gt, .025); int i = 1; char n[16]; const double r0 = (horse ? .040 : cat ? .030 : .034) * sqrt(lk), r1 = (horse ? .018 : cat ? .020 : .013) * sqrt(lk); int nt2 = 0; while (snprintf(n, sizeof n, "tail_%d", nt2 + 1), AN_B(n) >= 0) nt2++;
      for (; i <= nt2; i++) { snprintf(n, sizeof n, "tail_%d", i); const AnBone *t = &b->bone[AN_B(n)]; an_cap(f, grp, AN_B(n), an_f3(t->head), an_f3(t->tail), an_lerp(r0, r1, (i - 1.) / nt2), an_lerp(r0, r1, (double)i / nt2), .012); } }
    /* perna da frente */
    grp = an_group(f, z->gt, .045); const double re = (horse ? .052 : cat ? .046 : .048) * lk, rc = (horse ? .034 : cat ? .034 : .031) * lk, rm = (horse ? .0205 : cat ? .029 : .027) * lk, rp = (horse ? .026 : cat ? .040 : .038) * lk;
    #define AN_K1(t, w, fr, bk) {t, w, fr, bk, 2.1, 0, 0}
    #define AN_KT(bn, a, b_, c0, c1, bl, ...) do { const AnKey k_[] = {__VA_ARGS__}; an_tube(f, grp, AN_B(bn), a, b_, Z, k_, (int)(sizeof k_ / sizeof *k_), c0, c1, bl); } while (0)
    AN_KT("humerus_L", an_mix(z->sj, z->ej, .25), z->ej, .02, re * .8, 0, AN_K1(0, ar * .72, ar * .95, ar * 1.0), AN_K1(.6, re * 1.05, re * 1.25, re * 1.55), AN_K1(1, re * .92, re * 1.05, re * 1.25));
    AN_KT("radius_L", z->ej, z->cj, re * .7, rc * .8, .018, AN_K1(0, re * .92, re * 1.1, re * 1.2), AN_K1(.22, re * .95, re * 1.15, re * 1.1), AN_K1(.62, an_lerp(re, rc, .72) * .9, an_lerp(re, rc, .72), an_lerp(re, rc, .72)), AN_K1(.88, rc * .86, rc * .9, rc * .9), AN_K1(1, rc * .98, rc * 1.06, rc * 1.04));
    an_ball(f, grp, AN_B("radius_L"), an_add(z->ej, an_v(0, re * .45, -re * 1.05)), re * .48, .02);      /* olecrano */
    AN_MU("triceps_brachii", grp, "scapula_L", "radius_L", an_v(CB * .70, z->sj.y + .06, z->sj.z - .13), an_add(z->ej, an_v(0, re * .45, -re * .85)), an_v(.5, 0, -1), .06, 1.0, .45); AN_MU("biceps_brachii", grp, "scapula_L", "radius_L", an_mad(z->sj, Z, .012), an_mad(z->ej, Z, re * .7), Z, .012, 1, .5);
    AN_MU("carpal_extensors", grp, "humerus_L", "metacarpus_L", an_mad(z->ej, Z, re * .55), an_mad(z->cj, Z, rc * .55), Z, .012, 1, .28); AN_MU("carpal_flexors", grp, "humerus_L", "metacarpus_L", an_mad(z->ej, Z, -re * .7), an_mad(z->cj, Z, -rc * .6), an_v(0, 0, -1), .016, 1, .28);
    /* perna de tras: coxa funda, colada ao tronco */
    const double rt = (horse ? .150 : cat ? .125 : .122) * q->thigh * sqrt(g) * sqrt(z->limbk), rk = (horse ? .072 : cat ? .058 : .058) * lk, rh = (horse ? .044 : cat ? .034 : .033) * lk, rn = (horse ? .0235 : cat ? .030 : .028) * lk; const int hgp = an_group(f, z->gt, .040); const int fg = grp; grp = hgp;
    AN_KT("femur_L", an_add(z->hj, an_v(0, .035, 0)), z->kj, .05, rk * .8, 0, {0, CB * .52, rt * .95, rt * 1.0, 2.1, 0, 0}, {.35, CB * .50, rt * .88, rt * 1.08, 2.1, 0, 0}, {.72, an_lerp(CB * .5, rk, .5), rt * .62, rt * .92, 2.1, 0, 0}, {1, rk * .84, rk * 1.0, rk * 1.1, 2.1, 0, 0});
    AN_KT("tibia_L", z->kj, z->tj, rk * .8, rh * .7, .030, {0, rk * .84, rk * 1.0, rk * 1.25, 2.1, 0, 0}, {.25, rk * .82, rk * .82, rk * 1.12, 2.1, 0, 0}, {.62, an_lerp(rk, rh, .72) * .74, an_lerp(rk, rh, .75) * .82, an_lerp(rk, rh, .72) * .9, 2.1, 0, 0}, {.9, rh * .72, rh * .86, rh * .9, 2.1, 0, 0}, {1, rh * .84, rh * .95, rh, 2.1, 0, 0});
    const AnV hk = an_add(z->tj, an_v(0, (horse ? .040 : .030) * sqrt(lk), -(horse ? .048 : .036) * sqrt(lk))); an_cap(f, grp, AN_B("metatarsus_L"), hk, an_mix(z->tj, z->pj, .30), rh * .46, rn * .8, .014); an_cap(f, grp, AN_B("tibia_L"), an_mad(an_mix(z->kj, z->tj, .50), Z, -rk * .85), hk, rh * .28, rh * .32, .018);      /* ponta do jarrete e tendao */
    AN_MU("gluteus", grp, "pelvis", "femur_L", an_v(CB * .45, .91, z->hj.z + .08), an_add(z->hj, an_v(.02, -.05, -.02)), an_v(1, .5, 0), .09, 1.7, .5); AN_MU("quadriceps", grp, "femur_L", "tibia_L", an_add(z->hj, an_v(0, .01, rt * .35)), an_mad(z->kj, Z, rk * .75), Z, .09, 1.0, .42);
    AN_MU("biceps_femoris", grp, "pelvis", "tibia_L", an_v(CB * .50, z->hj.y + .02, z->zb + .055), an_add(z->kj, an_v(rk * .4, -.05, -rk * .6)), an_v(1, 0, -.4), .09, 1.5, .45); AN_MU("semitendinosus", grp, "pelvis", "tibia_L", an_v(CB * .36, z->hj.y + .01, z->zb + .045), an_add(z->kj, an_v(-rk * .3, -.07, -rk * .9)), an_v(0, 0, -1), .07, 1.1, .45);
    AN_MU("adductors", -1, "pelvis", "femur_L", an_v(CB * .2, z->hj.y - .08, z->hj.z), an_mix(z->hj, z->kj, .7), an_v(-1, 0, 0), .05, 1.5, .5); AN_MU("gastrocnemius", grp, "femur_L", "metatarsus_L", an_mad(z->kj, Z, -rk * .8), hk, an_v(0, 0, -1), .022, 1, .30); AN_MU("tibialis_cranialis", grp, "tibia_L", "metatarsus_L", an_add(z->kj, an_v(0, -.02, rk * .5)), an_mad(z->tj, Z, rh * .6), Z, .008, 1, .3);
    /* extremidades */
    for (int s = 0; s < 2; s++) {
        const AnV a = s ? z->tj : z->cj, m = s ? z->pj : z->mj, t = s ? z->ht : z->ft; const double r = s ? rn : rm, r0 = s ? rh * .9 : rc; grp = s ? hgp : fg;
        const char *mb = s ? "metatarsus_L" : "metacarpus_L"; AN_KT(mb, a, m, r0 * .6, rp * .5, .012, AN_K1(0, r0 * .86, r0 * .92, r0 * .95), AN_K1(.22, an_lerp(r, r0, .3) * .95, r * 1.08, r * 1.15), AN_K1(.65, r * .95, r * 1.0, r * 1.1), AN_K1(1, rp * .84, rp * .90, rp * .95));
        if (horse) { const char *pb = s ? "hind_pastern_L" : "fore_pastern_L", *hb = s ? "hind_hoof_L" : "fore_hoof_L"; const AnV c = an_mix(m, t, .52); an_ball(f, grp, AN_B(mb), an_add(m, an_v(0, -.002, -.008)), rp * .95, .012); an_cap(f, grp, AN_B(pb), m, c, rp * .86, rp * .84, .012);
            const double hr = .037 * sqrt(lk); const AnV top = an_v(c.x, c.y + .004, c.z + .002), low = an_v(c.x, 0, c.z + (t.z - c.z) * .55); const AnKey hk2[3] = {{0, hr * .80, hr * .82, hr * .85, 2.2, 0, 0}, {.12, hr * .86, hr * .90, hr * .90, 2.2, 0, 0}, {1, hr * 1.12, hr * 1.30, hr * .98, 2.3, 0, 0}}; an_tube(f, grp, AN_B(hb), top, low, Z, hk2, 3, .006, .003, .005); }
        else an_paw(f, grp, AN_B(s ? "hind_paw_L" : "fore_paw_L"), m, t, rp * (s ? .98 : 1.04), 0);
    }
}
static double an_hash3(int x, int y, int z) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffff) / 65535.; }
static double an_noise(AnV p) { const int x = (int)floor(p.x), y = (int)floor(p.y), z = (int)floor(p.z); const double u = an_smooth(0, 1, p.x - x), v = an_smooth(0, 1, p.y - y), w = an_smooth(0, 1, p.z - z); double r = 0; for (int i = 0; i < 8; i++) r += an_hash3(x + (i & 1), y + (i >> 1 & 1), z + (i >> 2)) * (i & 1 ? u : 1 - u) * (i & 2 ? v : 1 - v) * (i & 4 ? w : 1 - w); return r; }
static double an_quad_fat(const void *c, AnV p, int bone) { const AnQz *z = c; const char *r = z->b->bone[bone].role; const double t = z->fat * .045; (void)p; return !strncmp(r, "spine", 5) || !strcmp(r, "pelvis") ? t : !strcmp(r, "chest") ? t * .75 : !strcmp(r, "neck") ? t * .6 : !strcmp(r, "hind_1") || !strcmp(r, "fore_1") ? t * .45 : t * .12; }      /* reparticao escolhida */
static int an_quad_part_(const void *c, AnV p, int bone) { const AnQz *z = c; if (z->sp != AN_HORSE) return 0; const char *r = z->b->bone[bone].role; const int s = !strcmp(r, "hind_5") || !strcmp(r, "hind_4") ? 1 : !strcmp(r, "fore_5") || !strcmp(r, "fore_4") ? 0 : -1; if (s < 0) return 0; const AnV m = s ? an_mix(z->pj, z->ht, .52) : an_mix(z->mj, z->ft, .52); return p.y < m.y ? 3 : 0; }
static void an_quad_color(const void *c, AnV p, AnV n, int bone, uint8_t *rgb) {
    const AnQz *z = c; const AnQuad *q = z->q; const char *r = z->b->bone[bone].role; const int horse = z->sp == AN_HORSE, head = !strcmp(r, "head") || !strcmp(r, "jaw"); double k = 0, dark = 0;
    const double ns = an_noise(an_mul(p, 9)), low = 1 - an_smooth(.16, .34, p.y); const AnV h = an_sub(p, z->n1); const double ht = an_dot(h, z->hw) / z->HL + .06, muz = an_smooth(an_muz(z, .62), an_muz(z, .86), ht);
    const int leg = !strncmp(r, "fore_", 5) || !strncmp(r, "hind_", 5);
    if (q->coat == 1) k = head ? .75 * muz + .35 * an_smooth(.55, 1, n.y) : !strcmp(r, "tail") ? .6 : leg ? 0 : an_smooth(.60, .74, p.y + .10 * (ns - .5) - .06 * (p.z > 0)) * (!strcmp(r, "neck") ? an_smooth(-.2, .5, n.y) : 1);
    else if (q->coat == 2) { const double s = !strcmp(r, "tail") ? sin((p.y - p.z) * 62) : leg ? sin(p.y * 58 + ns * 3) : head ? sin(p.x * 95 + ns * 2) * an_smooth(.2, .8, n.y) : sin(p.z * 40 + ns * 3); k = .75 * an_smooth(.15, .75, s) * an_smooth(-.9, -.1, n.y) + .10 * ns; }
    else if (q->coat == 3) k = !strcmp(r, "tail") ? .9 : leg ? low : head ? .7 * muz : 0;
    else if (q->coat == 4) k = head ? .5 * muz : !leg && strcmp(r, "tail") ? an_smooth(-.3, -.85, n.y) : low * .5;
    else if (q->coat == 5) k = head ? an_smooth(.35, .75, ht) : !strcmp(r, "ear") || !strcmp(r, "tail") ? .95 : leg ? low : 0;
    double v[3]; for (int i = 0; i < 3; i++) v[i] = an_lerp(q->c0[i], q->c1[i], an_clamp(k, 0, 1)) * (.93 + .12 * ns) * (q->coat == 0 ? an_lerp(1.05, .98, an_smooth(-1, 1, n.y)) : 1);
    if (!horse) { const AnV d = an_sub(p, z->nose); dark = an_smooth(.068, .050, an_len(an_v(d.x / q->hwide, d.y, d.z)) / z->HL) * (z->sp == AN_CAT ? .55 : .95); }
    { const AnV d = an_sub(p, z->eye); dark = fmax(dark, .85 * an_smooth(1.5, 1.05, an_len(d) / z->er)); }
    if (head && !horse) { const AnV m = AN_HP(ht, p.x / z->HL, z->sp == AN_CAT ? -.115 : -.075); const double e = fabs(an_dot(an_sub(p, m), z->hv)) / z->HL; if (ht > an_muz(z, z->sp == AN_CAT ? .72 : .60)) dark = fmax(dark, .8 * an_smooth(.012, .004, e)); }
    if (an_quad_part_(z, p, bone)) dark = .75;
    const double D[3] = {28, 23, 22}; for (int i = 0; i < 3; i++) rgb[i] = (uint8_t)an_clamp(an_lerp(v[i], D[i], dark) + .5, 0, 255);
}
static const AnQuad *an_quad_find(int sp, const char *breed) { const AnQuad *first = NULL; for (size_t i = 0; i < sizeof AN_QUAD / sizeof *AN_QUAD; i++) { if (AN_QUAD[i].sp != sp) continue; if (!first) first = &AN_QUAD[i]; if (*breed && !strcmp(breed, AN_QUAD[i].name)) return &AN_QUAD[i]; } return *breed ? NULL : first; }
/* crescimento: fracao da altura adulta por idade; curvas escolhidas (nascimento e meia-vida por especie) */
static double an_grown(int sp, double age) { if (age <= 0) return 1; const double h0 = sp == AN_HORSE ? .62 : sp == AN_CAT ? .33 : .28, tau = sp == AN_HORSE ? .85 : .30; return 1 - (1 - h0) * exp(-age / tau); }
static int an_quadruped(AnBody *b, const AnParams *p, const uint8_t *coat, char *err, size_t cap) {
    AnQz *z = calloc(1, sizeof *z); AnPlan *pl = calloc(1, sizeof *pl); int ok = 0; if (!z || !pl) { snprintf(err, cap, "out of memory"); goto end; }
    const AnQuad *q = z->q = an_quad_find(p->species, p->breed); if (!q) { snprintf(err, cap, "breed: unknown '%s'", p->breed); goto end; }
    if (coat) { z->own = *q; for (int i = 0; i < 3; i++) { z->own.c0[i] = coat[i]; z->own.c1[i] = q->coat ? (uint8_t)(coat[i] * (q->coat == 4 ? 1 : .35)) : coat[i]; } q = z->q = &z->own; }
    z->b = b; z->sp = p->species; const double fem = p->female, W0 = an_lerp(q->Wm, q->Wf, fem), hg = an_grown(z->sp, p->age); const int foal = z->sp == AN_HORSE;
    z->grow = an_clamp((hg - .3) / .7, 0, 1); z->W = p->height > 0 ? p->height : W0 * hg; const double M0 = an_lerp(q->Mm, q->Mf, fem) * pow(z->W / (W0 * hg), 3) * pow(hg, foal ? 4.6 : 3) * (foal ? 1 : 1);
    z->M = p->mass > 0 ? p->mass : M0; const double ratio = z->M / M0; if (ratio < .6 || ratio > 1.9) { snprintf(err, cap, "mass: %.4g kg does not fit a %s %.4g m at the withers (%.3g to %.3g)", z->M, q->name, z->W, M0 * .62, M0 * 1.85); goto end; }
    /* gordura: base escolhida, e tres quartos do que passa da massa normal; musculo: 55 % do magro, escolhido */
    const double f0 = z->sp == AN_HORSE ? .13 : q->tuck > .9 ? .10 : .18; z->fat = p->fat >= 0 ? p->fat : an_clamp((f0 * M0 + .75 * (z->M - M0)) / z->M, .05, .55); const double musk = (1 - z->fat) * z->M * .55 * p->muscle;
    z->musk = musk / pow(z->W, 3); z->headk = pow(hg, foal ? -.18 : -.33); z->limbk = pow(hg, foal ? -.05 : -.25);
    an_quad_pose(z); z->er = (foal ? .040 : z->sp == AN_CAT ? .078 : .052) * z->HL * (z->W < .4 && z->sp == AN_DOG ? 1.35 : 1);
    { const AnHs *s = AN_HEADS[z->sp - AN_DOG]; const double te = foal ? .36 : z->sp == AN_CAT ? .60 : .46; int i = 0; while (s[i + 1].t < te) i++; const double f = (te - s[i].t) / (s[i + 1].t - s[i].t), w = an_lerp(s[i].w, s[i + 1].w, f) * q->hwide, up = an_lerp(s[i].up, s[i + 1].up, f); const double an = foal ? 28 : z->sp == AN_CAT ? 46 : 42, ca = cos(an * M_PI / 180), sa = sin(an * M_PI / 180); z->eye = AN_HP(an_muz(z, te), w * ca - z->er / z->HL * .55 * ca, up * sa - z->er / z->HL * .45 * sa); }
    z->nose = AN_HP(an_muz(z, 1) + .012, 0, z->sp == AN_CAT ? -.012 : .022);
    an_quad_bones(b, z); b->height = z->W; b->mass = z->M; b->fat_kg = z->fat * z->M; b->muscle_kg = musk; b->other_kg = b->mass - b->fat_kg - musk;
    /* densidade do corpo: 1000 kg/m3 (os segmentos do pastor alemao vao de 935 a 1083 [DOGSEG]); a largura fecha a massa */
    const double want = z->M / 1000 / pow(z->W, 3); pl->lo = an_v(0, 0, z->zb - .12 - q->tail); pl->hi = an_v(.48, fmax(1.05, z->n1.y + .45), z->n1.z + z->HL * 1.35 + .05); pl->vh = .0125; double lo = .35, hi = 2.6, V = 0; z->g = 1;
    for (int it = 0; it < 9; it++) { an_quad_field(b, &pl->f, z); if (pl->f.over) { snprintf(err, cap, "internal: too many parts"); goto end; } an_bounds(&pl->f); V = an_volume(&pl->f, pl->lo, pl->hi, pl->vh, NULL, NULL, 0); if (fabs(V / want - 1) < .006) break; if (V > want) hi = z->g; else lo = z->g; const double n = z->g * pow(want / V, .8); z->g = n > lo && n < hi ? n : (lo + hi) / 2; }
    b->mass = z->M / pow(z->W, 3); an_masses(b, pl); pl->keep = z->g; const int nk = b->nk; (void)nk;
    { const double y = .72; const AnV Z = {0, 0, 1}; const double T = z->zf - z->zb; an_mark(b, "withers", an_bone(b, "chest"), an_v(0, 1, z->wi.z), 0); an_mark(b, "chest", an_bone(b, "chest"), an_v(0, y, z->zb + .74 * T), an_girth(&pl->f, z->gt, an_v(0, y, z->zb + .74 * T), Z, an_v(1, 0, 0), .9)); an_mark(b, "waist", an_bone(b, "spine_1"), an_v(0, y, z->zb + .34 * T), an_girth(&pl->f, z->gt, an_v(0, y, z->zb + .34 * T), Z, an_v(1, 0, 0), .9));
      an_mark(b, "point_of_shoulder", an_bone(b, "chest"), an_v(0, z->sj.y, z->zf), 0); an_mark(b, "point_of_buttock", an_bone(b, "pelvis"), an_v(0, z->hj.y, z->zb), 0); an_mark(b, "nose", an_bone(b, "head"), z->nose, 0); an_mark(b, "poll", an_bone(b, "head"), AN_HP(.05, 0, .14), 0); an_mark(b, "saddle", an_bone(b, "spine_2"), an_v(0, .95, z->zb + .56 * T), 0); }
    if (p->no_mesh) { ok = 1; goto end; }
    pl->all = (AnPatch){.x = {1, 0, 0}, .y = {0, 1, 0}, .z = {0, 0, 1}, .lo = {0, -.02, pl->lo.z}, .hi = {pl->hi.x, pl->hi.y, pl->hi.z}, .h = .0068, .imp = 1};
    { const double H = z->HL; double back = (foal ? .06 : z->sp == AN_CAT ? .02 : .04) * H; if (q->ear == AE_ERECT) { const AnBone *e = &b->bone[an_bone(b, "ear_L")]; const AnV e0 = an_f3(e->head), e1 = an_f3(e->tail); back = fmin(back, fmin(an_dot(an_sub(e0, z->n1), z->hw), an_dot(an_sub(e1, z->n1), z->hw)) - .30 * an_len(an_sub(e1, e0))); }      /* a costura passa atras das orelhas */
      pl->cut[0] = (AnPatch){.o = z->n1, .x = {1, 0, 0}, .y = z->hv, .z = z->hw, .lo = {-.01, -.42 * H - (q->ear == AE_DROP ? .12 * H : 0), back}, .hi = {.75 * H, .95 * H, (an_muz(z, 1) + .12) * H}, .h = .0115 * H, .imp = 12}; }
    pl->ncut = 1; for (int s = 0; s < 2; s++) { const AnV m = s ? z->pj : z->mj; const double r = .042 * q->limb * z->limbk * sqrt(z->g); pl->cut[pl->ncut++] = (AnPatch){.x = {1, 0, 0}, .y = {0, 1, 0}, .z = {0, 0, 1}, .lo = {m.x - 2.2 * r, -.01, m.z - 2.6 * r}, .hi = {m.x + 2.2 * r, foal ? .10 : fmin(m.y + .010, .10), m.z + 5.2 * r}, .h = .0036 * sqrt(q->limb), .imp = 10}; if (pl->cut[pl->ncut - 1].lo[0] < .001) pl->cut[pl->ncut - 1].lo[0] = .001; }
    pl->fatat = an_quad_fat; pl->color = an_quad_color; pl->partat = an_quad_part_; pl->ctx = z;
    for (int i = 0; i < 2; i++) { static const uint8_t IR[3][3] = {{52, 28, 12}, {146, 134, 44}, {34, 20, 12}}; pl->eye[i].c = an_side(z->eye, i ? -1 : 1); pl->eye[i].front = an_side(an_unit(an_v(foal ? 1 : z->sp == AN_CAT ? .55 : .80, foal ? .05 : .05, foal ? .45 : 1)), i ? -1 : 1); pl->eye[i].r = z->er; pl->eye[i].bone = an_bone(b, i ? "eye_R" : "eye_L"); memcpy(pl->eye[i].iris, IR[z->sp - AN_DOG], 3); pl->eye[i].ir = z->sp == AN_CAT ? 1.15 : 1.35; pl->eye[i].slit = z->sp == AN_CAT ? .45 : 0; }
    pl->neye = 2; ok = an_meshit(b, pl, p->max_tris, err, cap);
end:
    if (ok) { an_rescale(b, z->W); b->mass = z->M; }
    free(z); free(pl); return ok;
}
