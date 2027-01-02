/* ---------- studio/motion/human.c: a pose de uma pessoa, a partir de poucos controles, em qualquer esqueleto humanoide (docs/studio/motion.md) ----------
 * Um movimento nao guarda giros de osso: guarda onde estao o quadril, os pes e as maos, para onde viram o tronco e a cabeca, e o que a arma aponta.
 * Comprimentos em pernas (L) e bracos (A) da propria pessoa; angulos em graus. A cinematica inversa acha os ossos, e o que sai e sempre a diferenca
 * para o descanso, entao serve para o nosso esqueleto, o do Unreal, o do Mixamo e o do VRM. Frente +Z, esquerda +X, Y para cima. */
#define MV_DG (SI_PI / 180)
/* ---- controles ---- L e R sao vizinhos: o espelho troca os dois */
enum { MV_HIP = 0, MV_PELVIS = 3, MV_CHEST = 6, MV_HEAD = 9, MV_TUCK = 12,      /* head: para onde olha, no mundo; tuck 1: a cabeca segue o peito */
    MV_FOOT = 13 /* L 13..15, R 16..18: bola do pe no chao */, MV_TURN = 19 /* giro do pe: yaw, pitch (calcanhar sobe), roll */, MV_KNEE = 25, MV_AIR = 27 /* 1: a perna vale por kick */, MV_KICK = 29 /* yaw, elevacao, extensao */, MV_ANKLE = 35,
    MV_HAND = 37 /* do ombro, no tronco */, MV_REACH = 43 /* da base do pescoco, no mundo: soco */, MV_FREE = 49 /* 1: a mao vale por reach */, MV_FLOOR = 51 /* 1: a mao no chao, em ground */, MV_GROUND = 53 /* x, z */,
    MV_ELBOW = 57, MV_PALM = 59, MV_GRIP = 61, MV_BLADE = 63 /* para onde a arma aponta: yaw, elevacao */, MV_ARMED = 65 /* 1: a mao principal obedece a arma */, MV_TWO = 66 /* 1: a outra mao vai a arma */, MV_DRAW = 67 /* corda puxada, 0 a 1 */, MV_STRING = 68 /* 1: a outra mao segura a corda */, MV_HIGH = 69 /* altura do apoio da mao, em pernas: muro, degrau, guidao */, MV_LIMP = 71 /* 1: maos e cabeca soltas, so a gravidade manda (ground.c) */,
    MV_GO = 72 /* x, z: quanto a pessoa ja andou, em pernas */, MV_RISE = 74 /* quanto subiu */, MV_NC = 75 };
typedef struct { const char *name; int at, n, side; double mir[3]; } MvChan;      /* side: 1 = tem lado; mir: sinal de cada numero no espelho */
static const MvChan MV_CH[] = {
    {"hip", MV_HIP, 3, 0, {-1, 1, 1}}, {"pelvis", MV_PELVIS, 3, 0, {-1, 1, -1}}, {"chest", MV_CHEST, 3, 0, {-1, 1, -1}}, {"head", MV_HEAD, 3, 0, {-1, 1, -1}}, {"tuck", MV_TUCK, 1, 0, {1}},
    {"foot", MV_FOOT, 3, 1, {-1, 1, 1}}, {"turn", MV_TURN, 3, 1, {-1, 1, -1}}, {"knee", MV_KNEE, 1, 1, {1}}, {"air", MV_AIR, 1, 1, {1}}, {"kick", MV_KICK, 3, 1, {-1, 1, 1}}, {"ankle", MV_ANKLE, 1, 1, {1}},
    {"hand", MV_HAND, 3, 1, {-1, 1, 1}}, {"reach", MV_REACH, 3, 1, {-1, 1, 1}}, {"free", MV_FREE, 1, 1, {1}}, {"floor", MV_FLOOR, 1, 1, {1}}, {"ground", MV_GROUND, 2, 1, {-1, 1}}, {"elbow", MV_ELBOW, 1, 1, {1}}, {"palm", MV_PALM, 1, 1, {1}}, {"grip", MV_GRIP, 1, 1, {1}},
    {"blade", MV_BLADE, 2, 0, {-1, 1}}, {"armed", MV_ARMED, 1, 0, {1}}, {"two", MV_TWO, 1, 0, {1}}, {"draw", MV_DRAW, 1, 0, {1}}, {"string", MV_STRING, 1, 0, {1}}, {"go", MV_GO, 2, 0, {-1, 1}}, {"high", MV_HIGH, 1, 1, {1}}, {"limp", MV_LIMP, 1, 0, {1}}, {"rise", MV_RISE, 1, 0, {1}}};
#define MV_NCH ((int)(sizeof MV_CH / sizeof *MV_CH))

/* ---- o corpo ---- */
#define MV_MAXB 400
#define MV_CHAIN 8
#define MV_HULL 900
#define MV_WH 20
#define MV_WA 36
typedef struct { int b, kind; SiV o; } MvSkin;      /* ponto saliente do corpo, preso a um osso */
/* a pele da mao (grip.c): ate onde a palma vai (deep), os pontos dela e de cada falange, e as pegadas ja calculadas */
#define MV_PADN 48
#define MV_PALMN 150
#define MV_KEEP 16
#define MV_GRASP 0.70      /* onde o cabo cruza a palma: fracao do pulso ao no do dedo medio. Mais a frente os dedos so passam ao lado dele, sem dar a volta */
typedef struct { int ok, np, n[15], nkeep, turn; double deep; SiV palm[MV_PALMN], pad[15][MV_PADN]; struct { double thick, slope; SiQ q[15]; } keep[MV_KEEP]; } MvSkinHand;
typedef struct {
    int nb, map[SH_N], spine[MV_CHAIN], ns, neck[MV_CHAIN], nn, fin[2][5][3];      /* spine: do quadril (fora) ate o peito; neck: ate a cabeca (fora); fin: polegar, indicador, medio, anelar, minimo */
    SiV J[MV_MAXB]; SiQ G[MV_MAXB]; double gy, L, A, H, sole[2], hipw;      /* descanso: posicao e giro de cada osso; L: perna, A: braco; sole: altura da bola do pe */
    SiV hd[2], th[2], pn[2];      /* mao no descanso: direcao dos dedos, lado do polegar, palma */
    SiV heel[2], tip[2];      /* calcanhar e ponta, a partir do tornozelo */
    MvSkin hull[MV_HULL]; int nh; float wall[2][MV_WH][MV_WA]; double wy0[2], wy1[2], armr[2][3] /* meia grossura do antebraco no cotovelo e no pulso, e da mao */; double knuck[2], palm[2], fat[2];      /* mao: do pulso ao no dos dedos, do osso a pele da palma, meia grossura do dedo */
    SiV hc, hr;      /* a cabeca como um ovo: meio, a partir do osso, e meias medidas */
    int tw[2][8];      /* ossos auxiliares do braco e do joelho (twist.c); 0 = sem eles */
    MvSkinHand skin[2];
} MvRig;
typedef struct { SiQ D[MV_MAXB]; SiV P[MV_MAXB]; SiV sway[2]; double flick[2][2], curl[2]; /* embalo da mao solta (mv_trail): caminho, pulso (para a palma, para o polegar) e dedos */ SiQ hq[2]; double tw[2], away[2]; SiV cap[2]; char on[MV_MAXB], gait, low, ov; SiV hip; double go[2], rise, draw, string, two, armed, drop, dead; SiV sh[2], tg[2], pole[2]; char poled, wm[2], held, tight /* mao apoiada, arco ou arma de cano: quem diz onde o cotovelo fica e a coisa, e ele nao abre. */; double wr[2][3]; SiQ wq[2]; SiV wd[2]; SiV off[2]; } MvPose;      /* D: giro global desde o descanso; P: posicao; on: osso com trilha propria; gait: passada, o joelho pode quase esticar; drop: quanto o quadril teve de ceder para o pe alcancar o chao; sh, tg: ombro e alvo da mao; pole: para onde o cotovelo aponta, no peito, ja escolhido se poled; hq: giro da mao, no peito; cap: para onde o joelho aponta, na bacia; wm, wq, wd: o que a mao quer, no peito (1: so apontar a arma para wd; 2: o giro inteiro, wq), para o cotovelo ajudar o pulso; ov: 1 = vale o hq que ja esta escrito, 2 = o giro do antebraco continua o de tw */
/* como a arma fica na mao (weapon.c): grip na origem, ponta em +Y, corte em +Z (arco: flecha em +Z) */
typedef struct { int hand, hands, str, level, bar; double tilt, second, thick, thick2; SiV n0, n1; } MvHold;      /* hand: 0 E, 1 D; tilt: graus que o cabo inclina na mao; second: metros do cabo ate a outra mao; str: 1 arco, 2 besta; n0, n1: meio da corda solta e puxada */

static SiQ mv_euler(double yaw, double pitch, double roll) { return si_qmul(si_qaxis(si_v(0, 1, 0), yaw * MV_DG), si_qmul(si_qaxis(si_v(0, 0, 1), roll * MV_DG), si_qaxis(si_v(1, 0, 0), pitch * MV_DG))); }
static SiQ mv_slerp(SiQ a, SiQ b, double t) {
    double d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; if (d < 0) { b.x = -b.x; b.y = -b.y; b.z = -b.z; b.w = -b.w; d = -d; } double u = 1 - t, v = t;
    if (d < 0.9995) { const double o = acos(si_clamp(d, -1, 1)), s = sin(o); u = sin((1 - t) * o) / s; v = sin(t * o) / s; } return si_qnorm((SiQ){u * a.x + v * b.x, u * a.y + v * b.y, u * a.z + v * b.z, u * a.w + v * b.w});
}
static double mv_angle(SiQ q) { return 2 * acos(si_clamp(fabs(q.w), 0, 1)); }
static SiV mv_orth(SiV v, SiV d) { return si_unit(si_sub(v, si_mul(d, si_dot(v, d)))); }
/* giro que leva o par (direcao, lado) de descanso ao par novo */
static SiQ mv_align(SiV d0, SiV s0, SiV d, SiV s) { d0 = si_unit(d0); d = si_unit(d); s0 = mv_orth(s0, d0); s = mv_orth(s, d); return si_qnorm(si_qmul(si_qcols(d, s, si_cross(d, s)), si_qinv(si_qcols(d0, s0, si_cross(d0, s0))))); }
static SiV mv_dir(double yaw, double el) { yaw *= MV_DG; el *= MV_DG; return si_v(cos(el) * sin(yaw), sin(el), cos(el) * cos(yaw)); }

/* nomes do VRoid (J_Bip_L_UpperArm) alem dos que o modulo de importacao ja conhece */
static int mv_map(const SiModel *m, int *map) {
    int miss = si_mapbones(m, map); if (!miss) return 0; static const char *const V[SH_N] = {"C_Hips", "C_Spine", "C_Chest", "C_UpperChest", "C_Neck", "C_Head", "L_Shoulder", "L_UpperArm", "L_LowerArm", "L_Hand", "R_Shoulder", "R_UpperArm", "R_LowerArm", "R_Hand", "L_UpperLeg", "L_LowerLeg", "L_Foot", "L_ToeBase", "R_UpperLeg", "R_LowerLeg", "R_Foot", "R_ToeBase"};
    int alt[SH_N], bad = 0; for (int b = 0; b < SH_N; b++) { alt[b] = -1; for (int i = 0; i < m->nb; i++) { const char *p = strstr(m->B[i].name, "J_Bip_"); if (p && !strcmp(p + 6, V[b])) alt[b] = i; } if (alt[b] < 0 && b != SH_CHEST && b != SH_UCHEST && b != SH_NECK && b != SH_LSHO && b != SH_RSHO && b != SH_LTOE && b != SH_RTOE) bad++; }
    if (bad < miss) { memcpy(map, alt, sizeof alt); miss = bad; } return miss;
}
static int mv_finger(const char *n, int *side, int *f, int *k) {      /* index_1_L, index_01_l, LeftHandIndex1, J_Bip_L_Index1, leftIndexProximal */
    static const char *const F[5] = {"thumb", "index", "middle", "ring", "pinky"}, *const VR[3] = {"proximal", "intermediate", "distal"}; char s[70]; int i = 0; for (; n[i] && i < 69; i++) s[i] = (char)tolower((unsigned char)n[i]); s[i] = 0; const char *p = NULL; *f = -1;
    for (int q = 0; q < 5 && !p; q++) if ((p = strstr(s, F[q]))) *f = q; if (!p && (p = strstr(s, "little"))) *f = 4; if (!p || strstr(s, "leaf") || strstr(s, "meta")) return 0;
    *k = -1; for (int q = 0; q < 3; q++) if (strstr(p, VR[q])) *k = q; if (strstr(s, "thumbmetacarpal")) *k = 0; if (*k < 0) { const char *d = p; while (*d && !isdigit((unsigned char)*d)) d++; const int v = atoi(d); if (v < 1 || v > 3) return 0; *k = v - 1; }
    const size_t L = strlen(s); *side = strstr(s, "left") || strstr(s, "_l_") || (L > 2 && !strcmp(s + L - 2, "_l")) || (L > 2 && !strcmp(s + L - 2, ".l")) ? 0 : strstr(s, "right") || strstr(s, "_r_") || (L > 2 && !strcmp(s + L - 2, "_r")) || (L > 2 && !strcmp(s + L - 2, ".r")) ? 1 : -1; return *side >= 0;
}
static void mvg_hull(MvRig *r, const SiModel *m);
static void mvh_hand(MvRig *r, const SiModel *m);
static int mvh_close(const MvRig *r, int s, double thick, double slope, int vary, SiQ *q);
static void mvt_ids(MvRig *r, const SiModel *m);
static int mvt_home(const MvRig *r, int b);
static int mv_rig(MvRig *r, const SiModel *m) {
    memset(r, 0, sizeof *r); mvt_ids(r, m); if (!m->nb) return si_fail("make the person with StudioCharacter, or add bones with StudioModel(kind=\"person\")", "the model has no skeleton"); if (m->nb > MV_MAXB) return si_fail("export it with fewer helper bones", "the skeleton has %d bones, more than %d", m->nb, MV_MAXB);
    if (mv_map(m, r->map)) return si_fail("animals use StudioMotion(op=\"animate\"); a person needs the usual bone names (katana, Unreal, Mixamo or VRM)", "the bones of a person were not recognised"); int *q = r->map; if (q[SH_LTOE] < 0 || q[SH_RTOE] < 0) return si_fail("make the skeleton with StudioModel(kind=\"person\")", "the skeleton has no toe bone");
    r->nb = m->nb; SiM *G = xalloc((size_t)m->nb, sizeof *G); si_globals(m, G); for (int i = 0; i < m->nb; i++) { r->J[i] = si_col(&G[i], 3); r->G[i] = si_mrot(&G[i]); } free(G);
    SiV lo, hi; si_box(m, &lo, &hi); r->gy = si_min(lo.y, si_min(r->J[q[SH_LTOE]].y, r->J[q[SH_RTOE]].y)); r->H = hi.y - r->gy; for (int i = 0; i < m->nb; i++) r->J[i].y -= r->gy;
    if (r->J[q[SH_LUL]].x < r->J[q[SH_RUL]].x || r->J[q[SH_HEAD]].y < r->J[q[SH_HIPS]].y || r->J[q[SH_LTOE]].z < r->J[q[SH_LFOOT]].z) return si_fail("import it with StudioModel first: it turns the model", "the person must stand, Y up, looking to +Z");
#define MV_LEN(a, b) si_len(si_sub(r->J[q[a]], r->J[q[b]]))
    r->L = 0.5 * (MV_LEN(SH_LUL, SH_LLL) + MV_LEN(SH_LLL, SH_LFOOT) + MV_LEN(SH_RUL, SH_RLL) + MV_LEN(SH_RLL, SH_RFOOT)); r->A = 0.5 * (MV_LEN(SH_LUA, SH_LLA) + MV_LEN(SH_LLA, SH_LHAND) + MV_LEN(SH_RUA, SH_RLA) + MV_LEN(SH_RLA, SH_RHAND)); r->hipw = 0.5 * fabs(r->J[q[SH_LUL]].x - r->J[q[SH_RUL]].x);
#undef MV_LEN
    int top = q[SH_LSHO] >= 0 ? m->B[q[SH_LSHO]].parent : m->B[q[SH_LUA]].parent; if (top < 0) top = q[SH_SPINE]; int t[64], n = 0; for (int i = top; i >= 0 && i != q[SH_HIPS] && n < 64; i = m->B[i].parent) t[n++] = i; if (!n || m->B[t[n - 1]].parent != q[SH_HIPS]) { n = 0; for (int i = top; i >= 0 && i != q[SH_HIPS] && n < 64; i = m->B[i].parent) if (i == q[SH_SPINE] || i == q[SH_CHEST] || i == q[SH_UCHEST]) t[n++] = i; }
    for (int i = n - 1; i >= 0 && r->ns < MV_CHAIN; i--) r->spine[r->ns++] = t[i]; n = 0; for (int i = m->B[q[SH_HEAD]].parent; i >= 0 && i != top && i != q[SH_HIPS] && n < 64; i = m->B[i].parent) t[n++] = i; for (int i = n - 1; i >= 0 && r->nn < MV_CHAIN; i--) r->neck[r->nn++] = t[i];
    if (!r->ns) return si_fail("make the skeleton with StudioModel(kind=\"person\")", "the skeleton has no spine between the hips and the arms");
    memset(r->fin, 255, sizeof r->fin); for (int i = 0; i < m->nb; i++) { int s, f, k; const char *c = strrchr(m->B[i].name, ':'); if (mv_finger(c ? c + 1 : m->B[i].name, &s, &f, &k) && r->fin[s][f][k] < 0) r->fin[s][f][k] = i; }
    for (int s = 0; s < 2; s++) {
        const int h = q[s ? SH_RHAND : SH_LHAND], e = q[s ? SH_RLA : SH_LLA], *a = r->fin[s][1], *z = r->fin[s][4], *md = r->fin[s][2]; r->hd[s] = si_unit(md[0] >= 0 ? si_sub(r->J[md[0]], r->J[h]) : si_sub(r->J[h], r->J[e]));
        r->th[s] = mv_orth(a[0] >= 0 && z[0] >= 0 ? si_sub(r->J[a[0]], r->J[z[0]]) : si_v(0, 0, 1), r->hd[s]); r->pn[s] = si_mul(si_cross(r->hd[s], r->th[s]), s ? -1 : 1);
        const SiV an = r->J[q[s ? SH_RFOOT : SH_LFOOT]], ball = r->J[q[s ? SH_RTOE : SH_LTOE]]; r->sole[s] = ball.y; double zh = 1e9, zt = -1e9; for (int i = 0; i < m->nv; i++) { const SiV p = si_f3(m->V[i].p); if (p.y - r->gy < 0.6 * an.y && fabs(p.x - an.x) < 0.09 && fabs(p.z - an.z) < 0.35) { zh = si_min(zh, p.z); zt = si_max(zt, p.z); } }
        if (zh > 1e8) { zh = an.z - 0.06; zt = ball.z + 0.08; } r->heel[s] = si_v(0, -an.y, zh - an.z); r->tip[s] = si_v(ball.x - an.x, -an.y, zt - an.z);
    }
    mvg_hull(r, m); mvh_hand(r, m); return 1;
}
/* os controles de quem esta de pe, bracos ao lado */
static void mv_stand(const MvRig *r, double *c) {
    memset(c, 0, MV_NC * sizeof *c); c[MV_HIP + 1] = 0.003 /* em pe de verdade: joelho quase reto */; const int *q = r->map;
    for (int s = 0; s < 2; s++) { const double g = s ? -1 : 1; const SiV b = r->J[q[s ? SH_RTOE : SH_LTOE]], h = r->J[q[SH_HIPS]]; c[MV_FOOT + 3 * s] = g * si_max(0.08, si_min(0.13, fabs(b.x - h.x) / r->L)); c[MV_FOOT + 3 * s + 2] = 0.13; c[MV_TURN + 3 * s] = g * 7; c[MV_KICK + 3 * s + 1] = -90; c[MV_KICK + 3 * s + 2] = 0.98; c[MV_HAND + 3 * s] = g * 0.16; c[MV_HAND + 3 * s + 1] = -0.965; c[MV_HAND + 3 * s + 2] = 0.10; c[MV_REACH + 3 * s + 2] = 0.8; c[MV_PALM + s] = 12; c[MV_GRIP + s] = 0.22; }
}
static SiV mv_ik(SiV a, SiV b, double l1, double l2, SiV pole, double lim, double bend, SiV *end) {      /* cotovelo ou joelho; end: onde a ponta fica, se o alvo esta fora do alcance */
    SiV d = si_sub(b, a); double l = si_len(d); if (l < 1e-6) { d = si_v(0, -1, 0); l = 1e-6; } d = si_unit(d); const double x = l1 + l2; const double sf = 0.999 - lim; l = l > lim * x ? lim * x + sf * x * (1 - exp(-(l - lim * x) / (sf * x))) : l; l = si_max(l, fabs(l1 - l2) + bend * x);      /* lim: fracao do comprimento em que comeca a encostar no reto, sem estalo */
    const double ca = si_clamp((l1 * l1 + l * l - l2 * l2) / (2 * l1 * l), -1, 1); *end = si_add(a, si_mul(d, l)); return si_add(a, si_add(si_mul(d, l1 * ca), si_mul(mv_orth(pole, d), l1 * sqrt(1 - ca * ca))));
}
/* fecha a mao: cada falange vai para uma direcao escrita na mao (dedos, polegar, palma), entao os dedos abertos do descanso se juntam no punho */
static double mv_under(const MvHold *h) { return h->str == 2 ? -0.060 : h->level && h->second > 0.05 ? -0.066 : 0; }      /* altura do meio da telha, onde a mao da frente segura por baixo */
static void mv_fingers(const MvRig *r, MvPose *o, int s, SiQ hand, double grip, double thick, double slope, int trigger, int gun, int vary) {      /* trigger: o indicador segue reto ao lado da arma e so a ponta dobra no gatilho */
    static const double C[3] = {82, 178, 238}; static const SiV T[3] = {{0.80, 0.22, 0.56}, {0.42, -0.20, 0.88}, {0.05, -0.93, 0.36}}; const SiV hd = r->hd[s], th = r->th[s], pn = r->pn[s]; const double g = si_clamp(grip, 0, 1.05);
    /* arma de cano: a conta pelos ossos, abaixo; todo o resto fecha pela pele (grip.c) */
    SiQ sk[15]; const int skin = !gun && thick > 0 && grip >= 0.45 && mvh_close(r, s, thick, slope, vary, sk);
    /* cabo de raio thick: cada falange encosta nele e segue a volta; o polegar vem pelo outro lado. slope: quanto o cabo inclina na palma */
    const double hw = thick > 0 ? si_clamp((grip - 0.45) / 0.2, 0, 1) : 0, cy = r->palm[s] + thick, R = thick + r->fat[s] * 0.92; if (hw > 0) for (int f = 0; f < 5; f++) { if (r->fin[s][f][0] < 0) continue; const SiV b0 = si_sub(r->J[r->fin[s][f][0]], r->J[r->map[s ? SH_RHAND : SH_LHAND]]); if (skin) { for (int k = 0; k < 3; k++) { const int b = r->fin[s][f][k]; o->on[b] = 1; o->D[b] = si_qmul(hand, mv_slerp((SiQ){0, 0, 0, 1}, sk[3 * f + k], hw)); } continue; }
        double x = si_dot(b0, hd), y = si_dot(b0, pn), u = si_dot(b0, th), last = f ? 0 : 200, len = 0.03; SiV d0 = hd;
        for (int k = 0; k < 3; k++) { const int b = r->fin[s][f][k], b2 = k < 2 ? r->fin[s][f][k + 1] : -1; if (b < 0) break; len = b2 >= 0 ? si_len(si_sub(r->J[b2], r->J[b])) : 0.8 * len; const SiV d = b2 >= 0 ? d0 = si_unit(si_sub(r->J[b2], r->J[b])) : d0; const double cx = 0.90 * r->knuck[s] + slope * u, D = si_max(hypot(cx - x, cy - y), 1e-4), ph = atan2(cy - y, cx - x) / MV_DG, off = asin(si_clamp(R / D, 0, 1)) / MV_DG;
            double a = f ? ph - off : ph + off; if (f) { if (a < last - 200) a += 360; a = si_clamp(a, last, last + (k ? 112 : 95)); } else a = si_clamp(a, k ? last - 75 : 10, k ? last : 100); if (trigger && f == 1) a = k == 0 ? 12 : k == 1 ? 46 : 84; last = a; const double sp = f ? si_dot(d, th) * 0.25 : k ? 0.05 : 0.22; const SiV e = si_unit(si_add(si_add(si_mul(hd, cos(a * MV_DG)), si_mul(pn, sin(a * MV_DG))), si_mul(th, sp))); x += len * si_dot(e, hd); y += len * si_dot(e, pn); u += len * si_dot(e, th); o->on[b] = 1;
            const SiQ full = f ? mv_align(d, si_cross(d, th), e, si_cross(e, th)) : si_qarc(d, e); o->D[b] = si_qmul(hand, mv_slerp((SiQ){0, 0, 0, 1}, full, hw)); } }
    if (hw < 0.999) for (int f = 0; f < 5; f++) { SiV d0 = hd; for (int k = 0; k < 3; k++) { const int b = r->fin[s][f][k], b2 = k < 2 ? r->fin[s][f][k + 1] : -1; if (b < 0) continue; o->on[b] = 1; const SiV d = b2 >= 0 ? d0 = si_unit(si_sub(r->J[b2], r->J[b])) : d0;
        if (f) { const double a0 = atan2(si_dot(d, pn), si_dot(d, hd)), sp = si_dot(d, th) * si_max(0, 1 - 1.3 * g) * (g > 0.1 ? 0.55 : 1), a = a0 + (C[k] * MV_DG - a0) * si_clamp(g + 0.075 * (f - 2) * si_clamp((0.8 - g) / 0.4, 0, 1) * si_clamp(g / 0.15, 0, 1), 0, 1.05);      /* mao solta: do indicador ao minimo cada dedo dobra mais */ const SiV e = si_add(si_add(si_mul(hd, cos(a)), si_mul(pn, sin(a))), si_mul(th, sp)); const SiV n0 = si_cross(d, th), n1 = si_cross(si_unit(e), th); o->D[b] = si_qmul(hand, mv_align(d, n0, e, n1)); }
        else { static const SiV S[3] = {{0.74, 0.46, 0.50}, {0.88, 0.26, 0.40}, {0.92, 0.10, 0.38}}; const SiV u = si_mix(S[k], T[k], si_clamp((g - 0.35) / 0.5, 0, 1)); const SiV e = si_add(si_add(si_mul(hd, u.x), si_mul(th, u.y)), si_mul(pn, u.z)); o->D[b] = si_qmul(hand, mv_slerp((SiQ){0, 0, 0, 1}, si_qarc(d, si_unit(e)), si_min(1, g / 0.22))); }      /* solta, o polegar cai ao lado do indicador */ } }
}
/* posicoes a partir dos giros: cada osso segue o pai. par: pais de SiModel */
static void mv_walk(const MvRig *r, const SiBone *B, MvPose *o) {
    const int h = r->map[SH_HIPS]; for (int i = 0; i < r->nb; i++) { const int p = B[i].parent; if (i == h) o->P[i] = o->hip; else if (p < 0) { o->P[i] = r->J[i]; } else { if (!o->on[i]) o->D[i] = o->D[p]; o->P[i] = si_add(o->P[p], si_qrot(o->D[p], si_sub(r->J[i], r->J[p]))); } }
}
/* lado de um osso b do par que dobra no plano (d, pole): gira junto com ele. Projetar pole no osso dava o mesmo ate 90 graus de d e o contrario depois, e o braco virava ao avesso
 * num quadro quando a mao chegava perto do ombro */
static SiV mv_bendside(SiV b, SiV d, SiV pole) { return si_sub(si_mul(pole, si_dot(b, d)), si_mul(d, si_dot(b, pole))); }
static void mv_leg(const MvRig *r, MvPose *o, int s, SiV hipj, SiV ankle, SiV cap) {
    const int a = r->map[s ? SH_RUL : SH_LUL], b = r->map[s ? SH_RLL : SH_LLL], c = r->map[s ? SH_RFOOT : SH_LFOOT]; const double l1 = si_len(si_sub(r->J[b], r->J[a])), l2 = si_len(si_sub(r->J[c], r->J[b])); const SiV d = si_unit(si_sub(ankle, hipj)); cap = mv_orth(cap, d); SiV e; const SiV k = mv_ik(hipj, ankle, l1, l2, cap, o->gait ? 0.992 : 0.996, 0.18, &e); const SiV Z = {0, 0, 1};
    o->D[a] = mv_align(si_sub(r->J[b], r->J[a]), Z, si_sub(k, hipj), mv_bendside(si_unit(si_sub(k, hipj)), d, cap)); o->D[b] = mv_align(si_sub(r->J[c], r->J[b]), Z, si_sub(e, k), mv_bendside(si_unit(si_sub(e, k)), d, cap)); o->on[a] = o->on[b] = o->on[c] = 1;
}
/* arma na mao principal: posicao do cabo e base (y: para a ponta, z: para o corte) no mundo */
typedef struct { SiV p; SiQ q; } MvAt;
static SiV mv_palm(const MvRig *r, int s, double thick, int gun) { if (!gun && r->skin[s].ok) return si_add(si_mul(r->hd[s], MV_GRASP * r->knuck[s]), si_mul(r->pn[s], r->skin[s].deep + thick)); return si_add(si_mul(r->hd[s], 0.90 * r->knuck[s]), si_mul(r->pn[s], r->palm[s] + thick)); }      /* do pulso ao eixo do cabo encostado na palma, pelos ossos e pela pele da propria mao */
static double mv_slide(const MvRig *r, int s, const MvHold *h) { return !h->level && !h->str && !h->bar && r->skin[s].ok ? 0.14 * r->knuck[s] : 0; }      /* a mao fica logo abaixo da guarda, nao em cima dela: quanto o cabo sobe na mao */
static MvAt mv_weapon_at(const MvRig *r, const MvPose *o, const MvHold *h) {      /* a palma segura o cabo; o mesmo calculo do jogo (life.gd) */
    const int s = h->hand, hb = r->map[s ? SH_RHAND : SH_LHAND]; const double t = h->tilt * MV_DG; const SiV y = si_add(si_mul(r->th[s], cos(t)), si_mul(r->hd[s], sin(t))), z = si_sub(si_mul(r->hd[s], cos(t)), si_mul(r->th[s], sin(t))); const SiQ q0 = si_qcols(si_cross(y, z), y, z);
    const int gun = h->level || h->str == 2; const SiV c = si_add(mv_palm(r, s, h->thick, gun), si_mul(y, mv_slide(r, s, h))); MvAt a = {si_add(o->P[hb], si_qrot(o->D[hb], c)), si_qmul(o->D[hb], q0)}; return a;
}
static void mv_arm(const MvRig *r, MvPose *o, int s, SiQ chest, SiV up, SiV target, double elbow, SiV *fore, SiV *elb) {
    const int cl = r->map[s ? SH_RSHO : SH_LSHO], a = r->map[s ? SH_RUA : SH_LUA], b = r->map[s ? SH_RLA : SH_LLA], c = r->map[s ? SH_RHAND : SH_LHAND]; const double sg = s ? -1 : 1, l1 = si_len(si_sub(r->J[b], r->J[a])), l2 = si_len(si_sub(r->J[c], r->J[b])); const int top = r->spine[r->ns - 1];
    SiV sh = si_add(o->P[top], si_qrot(chest, si_sub(r->J[a], r->J[top])));
    if (cl >= 0) {      /* a clavicula acompanha o braco: sobe com ele e avanca com o soco */
        const SiV c0 = si_add(o->P[top], si_qrot(chest, si_sub(r->J[cl], r->J[top]))), loc = si_mul(si_qrot(si_qinv(chest), si_sub(target, sh)), 1 / (l1 + l2)); const int old = o->tight || o->low; const double up = si_clamp((loc.y + 0.20) / 1.05, 0, 1), ahead = si_clamp((loc.z - 0.62) / 0.36, 0, 1), over = si_clamp((-sg * loc.x - 0.30) / 0.5, 0, 1), raise = old ? 22 * si_clamp(loc.y + 0.25, 0, 1.1) : 20 * up * up * (3 - 2 * up), fwd = old ? 15 * si_clamp(loc.z, -0.25, 1) : 9 * ahead * ahead * (3 - 2 * ahead) - 32 * si_clamp(-loc.z - 0.04, 0, 0.45), rot = old ? 10 * si_clamp(-sg * loc.x, 0, 1) : 6 * over;      /* o ombro faz quase tudo sozinho: a clavicula so entra com a mao acima dele, no fim do alcance ou cruzando o peito. Antes ela girava com qualquer passo e o ombro mexia mais que a mao */
        const SiQ q = si_qmul(chest, si_qmul(si_qaxis(si_v(0, 1, 0), -sg * (fwd + rot) * MV_DG), si_qaxis(si_v(0, 0, 1), sg * raise * MV_DG))); o->D[cl] = q; o->on[cl] = 1; sh = si_add(c0, si_qrot(q, si_sub(r->J[a], r->J[cl])));
    }
    (void)up; const SiV d = si_unit(si_sub(target, sh)); const double up1 = si_dot(si_qrot(si_qinv(chest), d), si_v(0, 1.1, 0));      /* mao acima do ombro: o cotovelo vai para a frente, nao para tras da cabeca */ /* braco levado para tras: a direcao fixa ficava na linha do proprio braco e o cotovelo saltava para fora, torcendo o ombro; aqui ela gira junto, para tras e para cima */
    const double bk = si_clamp(-3 * si_dot(si_qrot(si_qinv(chest), d), si_v(0, 0, 1)), 0, 1) * si_clamp(1 - up1 * 4, 0, 1); const SiV out = si_qrot(chest, si_v(sg, 0, 0)); const double lift = si_clamp((up1 + 0.95) / 0.5, 0, 1), open = lift * (o->tight == 1 || o->low ? 0 : 1 - o->dead), wide = si_clamp(si_dot(d, out) * 1.6, 0, 1) * lift * si_clamp(1.3 - 2 * up1, 0, 1) * (o->tight == 1 || o->low ? 0 : 1);      /* mao erguida: o cotovelo abre; mao para o lado: ele vai para tras, porque so para baixo seria para dentro */ SiV pole = mv_orth(si_qrot(chest, si_v(sg * (0.12 + 0.30 * open), -1 + 1.3 * bk + 0.35 * wide, -0.38 - bk - 0.7 * wide + 1.5 * si_clamp(up1, 0, 1) * (1 - wide))), d); { const double in = -si_dot(pole, out); if (in > 0 && o->tight != 1 && !o->low) pole = mv_orth(si_add(pole, si_mul(out, in * lift)), d); } if (fabs(elbow) > 1e-6) { SiV sd = si_cross(pole, d); if (si_dot(sd, out) < 0) sd = si_mul(sd, -1); pole = si_add(si_mul(pole, cos(elbow * MV_DG)), si_mul(sd, sin(elbow * MV_DG))); }
    if (o->low) {      /* de brucos o cotovelo deita no chao, para fora: com ele para as costas o antebraco ficava em pe e a mao virava do avesso */
        const SiV fw = si_qrot(chest, si_v(0, 0, 1)); const double w = si_clamp((-fw.y - 0.45) / 0.3, 0, 1) * si_clamp((0.36 * r->H / 1.75 - sh.y) / 0.12, 0, 1); if (w > 0) pole = si_unit(si_add(si_mul(pole, 1 - w), si_mul(mv_orth(si_qrot(chest, si_v(sg, -0.55, 0.12)), d), w))); }
    o->sh[s] = sh; o->tg[s] = target; if (o->poled & (1 << s)) pole = mv_orth(si_qrot(chest, o->pole[s]), d); else o->pole[s] = si_qrot(si_qinv(chest), pole);
    if (o->low) {      /* perto do chao o cotovelo gira so o que falta para ficar por cima dele */
        const double was = o->ov & 2 ? o->away[s] : 0; o->away[s] = 0; SiV e0; const SiV k0 = mv_ik(sh, target, l1, l2, pole, 0.97, 0.22, &e0), m0 = si_add(sh, si_mul(d, si_dot(si_sub(k0, sh), d))), p0 = si_sub(k0, m0), q0 = si_cross(d, p0); const double need = 0.036 * r->H / 1.75, R = hypot(p0.y, q0.y); if (k0.y < need && R > 1e-4) { const double f0 = atan2(q0.y, p0.y), x = (need - m0.y) / R, w = x >= 1 ? 0 : x <= -1 ? SI_PI : acos(x); double a = f0 - w, b = f0 + w; a -= 2 * SI_PI * floor(a / (2 * SI_PI) + 0.5); b -= 2 * SI_PI * floor(b / (2 * SI_PI) + 0.5); double t = fabs(a) < fabs(b) ? a : b; if (was != 0) {      /* no empate, o lado do quadro anterior: senao o cotovelo pula de um lado do corpo para o outro */ a += 2 * SI_PI * floor((was - a) / (2 * SI_PI) + 0.5); b += 2 * SI_PI * floor((was - b) / (2 * SI_PI) + 0.5); const double u = fabs(a - was) < fabs(b - was) ? a : b; if (fabs(u) < 3.5) t = u; } o->away[s] = t; pole = si_unit(si_add(si_mul(p0, cos(t)), si_mul(q0, sin(t)))); } }
    SiV e; const SiV k = mv_ik(sh, target, l1, l2, pole, 0.97, 0.22, &e); const SiV u = si_unit(si_sub(k, sh)), f = si_unit(si_sub(e, k)), Z = {0, 0, -1};
    o->D[a] = mv_align(si_sub(r->J[b], r->J[a]), Z, u, mv_bendside(u, d, pole)); const SiV pf = mv_bendside(f, d, pole); o->D[b] = mv_align(si_sub(r->J[c], r->J[b]), Z, f, pf); o->P[c] = e; o->on[a] = o->on[b] = o->on[c] = 1; *fore = f; *elb = pf;
}
static void mv_hand(const MvRig *r, MvPose *o, int s, SiV fore, SiV elb, SiV hd, SiV th) {      /* vira a mao; metade do giro sai do antebraco */
    const int b = r->map[s ? SH_RLA : SH_LLA], c = r->map[s ? SH_RHAND : SH_LHAND]; o->D[c] = mv_align(r->hd[s], r->th[s], hd, th); const SiV t = mv_orth(th, fore), n = si_mul(elb, -1); double a = atan2(si_dot(si_cross(n, t), fore), si_dot(n, t)); if (si_len(si_cross(si_unit(th), fore)) < 0.15) a = 0; const double sg = s ? -1 : 1;
    if (sg * a < -2.4) a += sg * 2 * SI_PI; o->tw[s] = a; o->D[b] = si_qmul(si_qaxis(fore, 0.55 * si_clamp(a, -2.6, 2.6)), o->D[b]);
}
/* o que um pulso faz: palma para baixo ou para cima ate uns 100 graus, para o polegar 24, para o minimo 40, para a palma 72, para tras 72 (88 apoiado no chao). rel: graus de giro,
 * desvio e dobra; devolve quanto passou do limite, ao quadrado, e com fix a mao volta para dentro dele */
static const double MVW_LIM[3][2] = {{-105, 110}, {-40, 24}, {-72, 72}};
static double mv_wrist(int s, SiV fore, SiV elb, SiV *hd, SiV *th, double floor, double gun, double *say, int fix) {      /* gun: graus a mais para o minimo, com o cabo de uma arma de fogo; say: os tres angulos; fix 2: vale o que esta em say */
    const double sg = s ? -1 : 1; const SiV n = si_mul(elb, -1), t = mv_orth(*th, fore); double a = sg * atan2(si_dot(si_cross(n, t), fore), si_dot(n, t)); if (si_len(si_cross(si_unit(*th), fore)) < 0.1) a = 0; if (a < -140 * MV_DG) a += 2 * SI_PI;
    const SiV tn = si_qrot(si_qaxis(fore, sg * a), n), pn = si_mul(si_cross(fore, tn), sg); const double dv = atan2(-si_dot(*th, fore), si_dot(*th, tn)); const SiV mid = si_add(si_mul(fore, cos(dv)), si_mul(tn, sin(dv))); const double fl = atan2(si_dot(*hd, pn), si_dot(*hd, mid)); double x[3] = {a / MV_DG, dv / MV_DG, fl / MV_DG}, bad = 0;
    for (int k = 0; k < 3; k++) { const double lo = MVW_LIM[k][0] - (k == 2 ? 16 * floor : k == 1 ? 6 * floor + gun : 0), hi = MVW_LIM[k][1] + (k == 1 ? 8 * floor : 0), y = x[k] < lo ? lo : x[k] > hi ? hi : x[k], e = (x[k] - y) / (k ? 12 : 20); bad += e * e; x[k] = y; } if (fix == 2) memcpy(x, say, sizeof x); else { if (say) memcpy(say, x, sizeof x); if (!fix || bad <= 0) return bad; }
    const SiV t2 = si_qrot(si_qaxis(fore, sg * x[0] * MV_DG), n), p2 = si_mul(si_cross(fore, t2), sg); const double d2 = x[1] * MV_DG, f2 = x[2] * MV_DG; *th = si_sub(si_mul(t2, cos(d2)), si_mul(fore, sin(d2))); *hd = si_add(si_mul(si_add(si_mul(fore, cos(d2)), si_mul(t2, sin(d2))), cos(f2)), si_mul(p2, sin(f2))); return bad;
}
static SiV mv_thumb(int s, SiV fore, SiV elb, double palm) { const SiV n = si_mul(elb, -1); const double a = (s ? -1 : 1) * palm * MV_DG; return si_qrot(si_qaxis(fore, a), n); }      /* palm 0: polegar para cima; 90: palma para baixo */
/* mao que faz a arma apontar para dir: gira no plano do antebraco, ate onde o pulso deixa */
static void mv_wield(const MvHold *h, SiV fore, SiV elb, SiV dir, SiV *hd, SiV *th) {
    dir = si_unit(dir); if (h->str == 2 || h->level) {      /* besta e arma de fogo: o topo fica para cima; o pulso acompanha ate 70 graus */
        const double t = h->tilt * MV_DG; const SiV z = si_mul(mv_orth(fabs(dir.y) > 0.8 ? si_v(0, dir.y > 0 ? 0.3 : -0.3, 1 * (dir.y > 0 ? -1 : 1)) : si_v(0, 1, 0), dir), -1); *th = si_sub(si_mul(dir, cos(t)), si_mul(z, sin(t))); *hd = si_add(si_mul(dir, sin(t)), si_mul(z, cos(t))); const double a = acos(si_clamp(si_dot(*hd, fore), -1, 1)), lim = 70 * MV_DG; if (a > lim) { const SiQ q = si_qaxis(si_cross(*hd, fore), a - lim); *hd = si_qrot(q, *hd); *th = si_qrot(q, *th); } return; }
    SiV n = si_cross(fore, dir); n = si_unit(si_add(n, si_mul(si_cross(fore, si_mul(elb, -1)), 0.35 * (1 - si_len(n)))));      /* perto da linha do antebraco a mao rola, sem virar de repente */
    const double t = h->tilt * MV_DG, want = acos(si_clamp(si_dot(fore, dir), -1, 1)); double w = want - (SI_PI / 2 - t); w = si_clamp(w, (h->tilt >= 30 ? -50 : -40) * MV_DG, 24 * MV_DG); /* haste deitada na palma: pode quase seguir o antebraco */      /* w: quanto os dedos saem da linha do antebraco */
    *hd = si_qrot(si_qaxis(n, w), fore); *th = si_qrot(si_qaxis(n, w + SI_PI / 2), fore);
}
/* corda puxada: a mao do arco so o empurra, e ele gira no pulso ate a flecha apontar para a frente, mesmo que o antebraco venha de lado. Sem isso a flecha
 * seguia o antebraco e a corda acabava atras do rosto */
static void mv_nocked(const MvHold *h, double w, SiV *hd, SiV *th) {
    if (w <= 0) return; const double t = h->tilt * MV_DG; const SiV z = si_unit(si_sub(si_mul(*hd, cos(t)), si_mul(*th, sin(t)))), ax = si_cross(z, si_v(0, 0, 1)); if (si_len(ax) < 1e-6) return;
    const double a = w * si_min(acos(si_clamp(z.z, -1, 1)), 25 * MV_DG); const SiQ q = si_qaxis(si_unit(ax), a); *hd = si_qrot(q, *hd); *th = si_qrot(q, *th);
}
/* controles -> pose inteira */
static void mvt_pose(const MvRig *r, const SiBone *B, MvPose *o, double *was, int first, int done);
static void mv_solve(const MvRig *r, const SiBone *B, const double *c, const MvHold *h, MvPose *o) {
    memset(o->on, 0, sizeof o->on); for (int i = 0; i < r->nb; i++) o->D[i] = (SiQ){0, 0, 0, 1}; const int *q = r->map, H = q[SH_HIPS]; const double L = r->L, A = r->A; const SiQ pel = mv_euler(c[MV_PELVIS], c[MV_PELVIS + 1], c[MV_PELVIS + 2]), ch = mv_euler(c[MV_CHEST], c[MV_CHEST + 1], c[MV_CHEST + 2]), chest = si_qmul(pel, ch);
    o->go[0] = c[MV_GO] * L; o->go[1] = c[MV_GO + 1] * L; o->rise = c[MV_RISE] * L; o->draw = si_clamp(c[MV_DRAW], 0, 1); o->string = c[MV_STRING]; o->two = c[MV_TWO]; o->armed = c[MV_ARMED]; o->dead = si_clamp(c[MV_LIMP], 0, 1);       /* dead: corpo solto, o cotovelo tambem cai */
    /* o giro da bacia e em volta do meio dos quadris */
    const SiV mid = si_mul(si_add(r->J[q[SH_LUL]], r->J[q[SH_RUL]]), 0.5), hipm = si_add(si_v(0, mid.y, mid.z), si_v(c[MV_HIP] * L, c[MV_HIP + 1] * L, c[MV_HIP + 2] * L)); SiV base = si_add(hipm, si_qrot(pel, si_sub(r->J[H], mid)));
    /* pes: bola do pe -> tornozelo; pe apoiado que nao alcanca baixa o quadril */
    SiV an[2]; SiQ fq[2]; double air[2]; for (int s = 0; s < 2; s++) { const SiV bl = r->J[q[s ? SH_RTOE : SH_LTOE]], ak = r->J[q[s ? SH_RFOOT : SH_LFOOT]]; const double *f = c + MV_FOOT + 3 * s, *t = c + MV_TURN + 3 * s; fq[s] = mv_euler(t[0], t[1], t[2]); an[s] = si_add(si_v(f[0] * L, r->sole[s] + f[1] * L, f[2] * L + r->J[H].z), si_qrot(fq[s], si_sub(ak, bl))); air[s] = si_clamp(c[MV_AIR + s], 0, 1); if (o->low && t[1] > 25) an[s].y += 0.04 * L * si_clamp((t[1] - 25) / 30, 0, 1);      /* de joelhos: os dedos do pe dobrados tem grossura */
        if (air[s] < 0.99) { const double hy = si_qrot(fq[s], r->heel[s]).y + an[s].y, ty = si_qrot(fq[s], r->tip[s]).y + an[s].y, low = t[1] > 0 ? hy : si_min(hy, ty); if (low < 0 && t[1] <= 0) an[s].y -= low; } }
    double drop = 0; for (int s = 0; s < 2; s++) if (air[s] < 0.5) { const SiV j = si_add(base, si_qrot(pel, si_sub(r->J[q[s ? SH_RUL : SH_LUL]], r->J[H]))); const double m = (o->gait ? 0.995 : 0.9975) * L, dx = an[s].x - j.x, dz = an[s].z - j.z, v = m * m - dx * dx - dz * dz, top = an[s].y + sqrt(si_max(v, 0.02 * L * L)); if (j.y > top) drop = si_max(drop, (j.y - top) * (1 - air[s])); } base.y -= drop; o->drop = drop;
    o->hip = base; o->D[H] = pel; o->on[H] = 1; for (int i = 0; i < r->ns; i++) { const double f = r->ns == 1 ? 1 : (i + 1.0) / r->ns; o->D[r->spine[i]] = i == r->ns - 1 ? chest : si_qmul(pel, mv_slerp((SiQ){0, 0, 0, 1}, ch, f)); o->on[r->spine[i]] = 1; }
    mv_walk(r, B, o); const int top = r->spine[r->ns - 1], hd = q[SH_HEAD];
    /* pernas */
    for (int s = 0; s < 2; s++) {
        const double sg = s ? -1 : 1; const SiV j = o->P[q[s ? SH_RUL : SH_LUL]]; const double *k = c + MV_KICK + 3 * s; const SiV kd = mv_dir(k[0], k[1]); const SiV ka = si_add(j, si_mul(kd, k[2] * L)), a = si_mix(an[s], ka, air[s]); const SiV d = si_unit(si_sub(a, j));
        const SiQ sw = si_qarc(si_qrot(pel, si_v(0, -1, 0)), d); double fy = c[MV_TURN + 3 * s] - c[MV_PELVIS]; fy -= 360 * floor((fy + 180) / 360); const double tw = sg * c[MV_KNEE + s] + (1 - air[s]) * 0.55 * si_clamp(fy, -70, 70); SiV cap = si_qrot(sw, si_qrot(pel, mv_dir(tw, 0))); if (o->ov & 1) cap = mv_orth(si_qrot(pel, o->cap[s]), d); else o->cap[s] = si_qrot(si_qinv(pel), cap); mv_leg(r, o, s, j, a, cap);
        const int sh = q[s ? SH_RLL : SH_LLL], ft = q[s ? SH_RFOOT : SH_LFOOT], tt = q[s ? SH_RTOE : SH_LTOE]; const SiQ fa = si_qmul(o->D[sh], si_qaxis(si_v(1, 0, 0), c[MV_ANKLE + s] * MV_DG)); SiQ f = mv_slerp(fq[s], fa, air[s]); if (air[s] > 0.01) { const double low = a.y + si_min(si_qrot(f, r->heel[s]).y, si_qrot(f, r->tip[s]).y); if (low < 0) { SiV a2 = a; a2.y -= low; mv_leg(r, o, s, j, a2, cap); } }      /* perna no ar: o pe nao entra no chao */
        const double pt = c[MV_TURN + 3 * s + 1]; o->D[ft] = f; o->D[tt] = pt > 0 && air[s] < 1 ? mv_slerp(si_qmul(f, si_qaxis(si_v(1, 0, 0), -si_min(pt, 62) * MV_DG * si_clamp(1 - 12 * c[MV_FOOT + 3 * s + 1], 0.25, 1))), f, air[s]) : f; o->on[tt] = 1;
    }
    /* cabeca */
    { const double w = si_clamp(c[MV_TUCK], 0, 1); const SiQ gl = mv_euler(c[MV_HEAD], c[MV_HEAD + 1], c[MV_HEAD + 2]), lo = si_qmul(chest, gl); SiQ g = mv_slerp(gl, lo, w), rel = si_qmul(si_qinv(chest), g); const double a = mv_angle(rel), lim = 72 * MV_DG; if (a > lim) rel = mv_slerp((SiQ){0, 0, 0, 1}, rel, lim / a); g = si_qmul(chest, rel);
        for (int i = 0; i < r->nn; i++) { o->D[r->neck[i]] = si_qmul(chest, mv_slerp((SiQ){0, 0, 0, 1}, rel, 0.55 * (i + 1.0) / r->nn)); o->on[r->neck[i]] = 1; } o->D[hd] = g; o->on[hd] = 1; }
    /* bracos: a mao principal primeiro; a outra pode depender da arma */
    const SiV neck = si_add(o->P[top], si_qrot(chest, si_sub(r->nn ? r->J[r->neck[0]] : r->J[hd], r->J[top]))); const int main_ = h ? h->hand : 1;
    SiV give = {0, 0, 0}; const int both = h && !h->str && h->hands == 2 && c[MV_ARMED] > 0.5 && c[MV_TWO] > 0.5; for (int round = 0; round < (both ? 6 : 1); round++) { double off = 0;      /* se a outra mao nao alcanca o cabo, a arma vem para ela */
    for (int e = 0; e < 2; e++) {
        const int s = e ? !main_ : main_, sj = q[s ? SH_RUA : SH_LUA], hb = q[s ? SH_RHAND : SH_LHAND]; const double *p = c + MV_HAND + 3 * s, *u = c + MV_REACH + 3 * s, *gr = c + MV_GROUND + 2 * s; const SiV sh = si_add(o->P[top], si_qrot(chest, si_sub(r->J[sj], r->J[top])));
        SiV t = si_add(sh, si_qrot(chest, si_v(p[0] * A, p[1] * A, p[2] * A))); t = si_mix(t, si_add(neck, si_v(u[0] * A, u[1] * A, u[2] * A)), si_clamp(c[MV_FREE + s], 0, 1)); if (!e) t = si_add(t, give); t = si_add(t, si_add(o->off[s], o->sway[s])); const double fl = si_clamp(c[MV_FLOOR + s], 0, 1); const SiV gp = si_v(gr[0] * L, (0.085 + c[MV_HIGH + s]) * L, gr[1] * L + r->J[H].z); const int bar = fl > 0 && c[MV_HIGH + s] > 0.05 && c[MV_GRIP + s] > 0.55; const SiV bc = si_v(gr[0] * L, c[MV_HIGH + s] * L, gr[1] * L + r->J[H].z), t0 = t; t = si_mix(t, gp, fl); if (o->low && fl < 0.01) { const double k = r->H / 1.75, w0 = h && c[MV_ARMED] > 0.5 ? 0 : si_clamp((-si_qrot(chest, si_v(0, 0, 1)).y - 0.6) / 0.25, 0, 1) * si_clamp((0.24 * k - t.y) / (0.08 * k), 0, 1); t.y = si_max(t.y + (0.036 * k - t.y) * w0 /* de brucos a mao descansa no chao, nao no ar */, 0.032 * k); }
        double wr[3]; SiV f, eb, d, th; const int arm = h && c[MV_ARMED] > 0.001; MvAt w = {{0, 0, 0}, {0, 0, 0, 1}}; double wt = 0; SiV wd = {0, 0, 0}, wp = {0, 0, 0};
        const SiV ba = si_qrot(si_qaxis(si_v(0, 1, 0), (s ? -1 : 1) * c[MV_PALM + s] * MV_DG), si_v(s ? 1 : -1, 0, 0));      /* barra fixa no mundo (guidao, degrau, barra de porta): palma por cima dela, polegar para dentro */ double flat = 0, under = 0, ws = 0, thick = arm && !e ? h->thick : 0, slope = 0; if (thick > 0) slope = h->level || h->str == 2 ? -1 / tan(h->tilt * MV_DG) : tan(h->tilt * MV_DG); if (e && arm && (h->hands == 2 || h->str)) {      /* a outra mao: no cabo ou na corda */
            w = mv_weapon_at(r, o, h); ws = h->str ? si_clamp(c[MV_STRING], 0, 1) : 0; const double wh = h->hands == 2 ? si_clamp(c[MV_TWO], 0, 1) * (1 - ws) : 0; wt = ws + wh; wp = si_add(w.p, si_qrot(w.q, si_v(0, h->second - mv_slide(r, h->hand, h), mv_under(h)))); wd = si_qrot(w.q, si_v(0, 1, 0));
            const double pc = 0.125 * A * 2 * 0.72; const SiV sp = si_add(w.p, si_qrot(w.q, si_mix(h->n0, h->n1, si_clamp(c[MV_DRAW], 0, 1)))), pull = si_qrot(w.q, h->str == 1 ? si_v(0, 0, -1) : si_v(0, -0.8, -0.6)); if (wt > 0) t = si_mix(t, si_mix(si_add(wp, si_mul(si_unit(si_sub(sh, wp)), pc)), si_add(sp, si_mul(pull, pc * 1.15)), ws / wt), wt);
        }
        const double fix = wt > 0 && ws < wt ? (wt - ws) / wt * wt : 0; for (int it = 0; it < (fix > 0 || bar ? 5 : 1); it++) {      /* a segunda mao: vira, mede onde a palma ficou e volta, ate o cabo cair nela */
        o->tight = (h && (h->level || h->str)) || fl > 0.5; mv_arm(r, o, s, chest, sh, t, c[MV_ELBOW + s], &f, &eb); d = f; th = mv_thumb(s, f, eb, c[MV_PALM + s]);
        if (!e && arm) { SiV hd2, th2; mv_wield(h, f, eb, mv_dir(c[MV_BLADE], c[MV_BLADE + 1]), &hd2, &th2); if (h->str == 1) mv_nocked(h, si_clamp(c[MV_DRAW], 0, 1), &hd2, &th2); const SiQ a = mv_align(r->hd[s], r->th[s], d, th), b = mv_align(r->hd[s], r->th[s], hd2, th2), m = mv_slerp(a, b, si_clamp(c[MV_ARMED], 0, 1)); d = si_qrot(m, r->hd[s]); th = si_qrot(m, r->th[s]); }
        if (wt > 0) {
            MvHold k = *h; SiV hd2 = d, th2 = th; if (ws < wt) { if (h->bar) { th2 = si_mul(wd, h->bar); hd2 = mv_orth(f, wd); } else if (h->level && h->second <= 0.05) { th2 = si_qrot(w.q, si_v(0, 0, -1)); hd2 = si_qrot(w.q, si_unit(si_v(s ? 0.62 : -0.62, 0.78, 0))); } else if (h->str == 2 || h->level) { const SiV up = si_qrot(w.q, si_v(0, 0, -1)), side = si_mul(si_cross(up, wd), s ? 1 : -1) /* para o outro lado do cano */, pn = si_unit(si_add(up, si_mul(side, 0.35))); hd2 = mv_orth(f, pn); { const double a = si_dot(hd2, wd), lm = cos(35 * MV_DG); if (a > lm || si_dot(hd2, side) < 0) hd2 = si_unit(si_add(si_mul(wd, a > 0 ? 0.80 : 0.1), si_mul(mv_orth(side, pn), 0.60))), hd2 = mv_orth(hd2, pn); } th2 = si_mul(si_cross(pn, hd2), s ? -1 : 1); under = si_clamp(si_dot(wd, hd2) / si_max(0.35, si_dot(wd, th2)), -1.3, 1.3); } else mv_wield(&k, f, eb, wd, &hd2, &th2); }      /* besta: a mao de frente segura por baixo */
            SiQ b = mv_align(r->hd[s], r->th[s], hd2, th2); if (ws > 0) { const SiQ g = h->str == 1 ? mv_align(r->hd[s], r->th[s], si_qrot(w.q, si_v(0, 0, 1)), wd) : mv_align(r->hd[s], r->th[s], si_qrot(w.q, si_v(0, 0.8, 0.6)), si_qrot(w.q, si_v(s ? 1 : -1, 0, 0))); b = ws >= wt ? g : mv_slerp(b, g, ws / wt); }
            const SiQ m = mv_slerp(mv_align(r->hd[s], r->th[s], d, th), b, wt); d = si_qrot(m, r->hd[s]); th = si_qrot(m, r->th[s]); }
        if ((o->ov & 1) && fix > 0) { const SiQ g = si_qmul(chest, o->hq[s]); d = si_qrot(g, r->hd[s]); th = si_qrot(g, r->th[s]); }
        if (bar) { const SiV b0 = mv_orth(f, ba); const SiQ m = mv_slerp(mv_align(r->hd[s], r->th[s], d, th), mv_align(r->hd[s], r->th[s], b0, ba), fl); d = si_qrot(m, r->hd[s]); th = si_qrot(m, r->th[s]); if (o->ov & 1) { const SiQ g = si_qmul(chest, o->hq[s]); d = si_qrot(g, r->hd[s]); th = si_qrot(g, r->th[s]); } if (it == 4) break; t = si_mix(t0, si_sub(bc, si_qrot(mv_align(r->hd[s], r->th[s], d, th), mv_palm(r, s, 0.016, 0))), fl); continue; }
        { const int keep = o->held && (o->ov & 1); if (keep) memcpy(wr, o->wr[s], sizeof wr); mv_wrist(s, f, eb, &d, &th, 0, h && (h->level || h->str == 2) ? 12 : h && h->tilt >= 30 ? 10 : 0, wr, keep ? 2 : 1);
            /* segunda mao num cabo: o limite do pulso a deixava atravessada, com o cabo saindo da palma. Ela vira ate o cabo deitar nela outra vez e volta ao limite, ate os dois valerem */
            if (!(o->ov & 1) && fix > 0 && !h->level && !h->str && fabs(h->second) > 0.11 /* maos coladas, como na katana, ja caem certas, e a correcao dava tranco nos golpes dela (medido) */) { const SiV d0 = d, h0 = th; const double off0 = fabs(si_dot(wd, si_unit(si_cross(d, th)))), need = si_clamp((off0 - 0.25) / 0.2, 0, 1) /* so quando o cabo sai mesmo da palma */; for (int n = 0; need > 0 && n < 8; n++) { const SiV pn = si_unit(si_cross(d, th)), w2 = h->bar < 0 ? si_mul(wd, -1) : wd; const double y = si_dot(w2, pn), t0 = (h->bar ? 0 : h->tilt) * MV_DG, a = atan2(si_dot(w2, d), si_dot(w2, th)), b = si_clamp(a, t0 - 50 * MV_DG, t0 + 35 * MV_DG) /* deitado na palma, mas nunca ao longo dos dedos */; if ((fabs(y) < 0.02 && a == b) || fabs(y) > 0.98) break; const SiQ g = mv_slerp((SiQ){0, 0, 0, 1}, si_qarc(si_add(si_mul(th, cos(b)), si_mul(d, sin(b))), w2), si_clamp(fix, 0, 1)); d = si_qrot(g, d); th = si_qrot(g, th); mv_wrist(s, f, eb, &d, &th, 0, h->tilt >= 30 ? 10 : 0, wr, 1); }
                if (need > 0 && need < 1) { const SiQ g = mv_slerp(mv_align(r->hd[s], r->th[s], d0, h0), mv_align(r->hd[s], r->th[s], d, th), need); d = si_qrot(g, r->hd[s]); th = si_qrot(g, r->th[s]); mv_wrist(s, f, eb, &d, &th, 0, h->tilt >= 30 ? 10 : 0, wr, 1); } } }
        if (fix <= 0 || it == 4) break; { const SiQ g = mv_align(r->hd[s], r->th[s], d, th); t = si_add(t, si_mul(si_sub(si_sub(wp, si_qrot(g, mv_palm(r, s, h->thick2, h->level || h->str == 2))), o->P[hb]), it ? 0.9 * fix : fix)); } }
        if (fix > 0.5) { thick = h->thick2; slope = h->bar ? 0 : h->level || h->str == 2 ? under : tan(h->tilt * MV_DG); }
        if (o->low && fl < 0.01 && !arm && wt <= 0) {      /* mao solta que chega ao chao deita nele, palma para baixo */
            const double w2 = si_clamp((0.13 - o->P[hb].y) / 0.08, 0, 1); flat = w2; if (w2 > 0) { SiV out = si_v(f.x, 0, f.z); if (si_len(out) < 0.05) out = si_v(s ? -1 : 1, 0, 0.3); out = si_unit(out); const SiV tg = si_mul(si_cross(out, si_v(0, -1, 0)), s ? 1 : -1); const SiQ m = mv_slerp(mv_align(r->hd[s], r->th[s], d, th), mv_align(r->hd[s], r->th[s], out, tg), w2); d = si_qrot(m, r->hd[s]); th = si_qrot(m, r->th[s]); } }
        if (bar) { thick = 0.016; slope = 0; }
        if (fl > 0 && !bar) { SiV out = si_v(gp.x - base.x, 0, gp.z - base.z); if (si_len(out) < 0.02) out = si_v(0, 0, 1); const double y = c[MV_PALM + s] * MV_DG; out = si_qrot(si_qaxis(si_v(0, 1, 0), (s ? -1 : 1) * y), si_unit(out)); { const double lf = hypot(f.x, f.z); if (lf > 0.05) { const SiV fh = si_v(f.x / lf, 0, f.z / lf); const double an = atan2(si_cross(fh, out).y, si_dot(fh, out)), lm = (25 + 150 * si_clamp(1 - lf * 1.25, 0, 1)) * MV_DG; if (fabs(an) > lm) out = si_qrot(si_qaxis(si_v(0, 1, 0), an > 0 ? lm : -lm), fh); } }      /* dedos para onde o antebraco aponta: pulso nenhum dobra de volta sobre ele */ const SiV tg = si_mul(si_cross(out, si_v(0, -1, 0)), s ? 1 : -1); const SiQ a = mv_align(r->hd[s], r->th[s], d, th), b = mv_align(r->hd[s], r->th[s], out, tg), m = mv_slerp(a, b, fl); d = si_qrot(m, r->hd[s]); th = si_qrot(m, r->th[s]); }
        if (o->low && fl < 0.5) {      /* dedos e polegar por cima do chao */
            const double y = o->P[hb].y - 0.014, dl = 2.05 * r->knuck[s], dn = -si_clamp(y / dl, -0.2, 1), tn = -si_clamp(y / (0.8 * r->knuck[s]), -0.2, 1); if (d.y < dn) { SiV q = si_v(d.x, 0, d.z); if (si_len(q) < 0.05) q = si_v(f.x, 0, f.z); if (si_len(q) < 0.05) q = si_v(s ? -1 : 1, 0, 0); q = si_add(si_mul(si_unit(q), sqrt(1 - dn * dn)), si_v(0, dn, 0)); const SiQ m = si_qarc(d, q); d = si_qrot(m, d); th = si_qrot(m, th); }
            if (th.y < tn) { const SiV x = si_cross(d, th); const double R = hypot(th.y, x.y); if (R > 1e-3) { const double f0 = atan2(x.y, th.y), w3 = acos(si_clamp(tn / R, -1, 1)); double a = f0 - w3, b = f0 + w3; a -= 2 * SI_PI * floor(a / (2 * SI_PI) + 0.5); b -= 2 * SI_PI * floor(b / (2 * SI_PI) + 0.5); th = si_qrot(si_qaxis(d, fabs(a) < fabs(b) ? a : b), th); } } }
        if (o->ov & 1) { const SiQ g = si_qmul(chest, o->hq[s]); d = si_qrot(g, r->hd[s]); th = si_qrot(g, r->th[s]); }
        else { const int gun = h && (h->level || h->str == 2); o->wm[s] = (char)(!e && arm && c[MV_ARMED] > 0.5 ? gun ? 2 : 1 : fl > 0.5 || wt > 0.5 || flat > 0.5 ? 2 : 0); o->wd[s] = si_qrot(si_qinv(chest), mv_dir(c[MV_BLADE], c[MV_BLADE + 1])); o->wq[s] = si_qmul(si_qinv(chest), mv_align(r->hd[s], r->th[s], d, th)); }
        if (!(o->ov & 1) && !o->wm[s]) { const SiV pn = si_mul(si_cross(d, th), s ? -1 : 1); const SiQ g = si_qmul(si_qaxis(si_cross(d, pn), o->flick[s][0]), si_qaxis(si_cross(d, th), o->flick[s][1])); d = si_qrot(g, d); th = si_qrot(g, th); }
        if (!(o->held && (o->ov & 1))) mv_wrist(s, f, eb, &d, &th, si_clamp(si_max(fl, flat), 0, 1), arm && h && (h->level || h->str == 2) ? 12 : 0, o->wr[s], 1); else mv_wrist(s, f, eb, &d, &th, 0, 0, o->wr[s], 2); o->hq[s] = si_qmul(si_qinv(chest), mv_align(r->hd[s], r->th[s], d, th));
        if (fix > 0.5 && !h->level && !h->str) { const double y = si_dot(wd, th), x = si_dot(wd, d); slope = si_clamp(x / (fabs(y) < 0.35 ? (y < 0 ? -0.35 : 0.35) : y), -1.3, 1.3); }      /* a outra mao: como o cabo de fato a cruza, depois do que o pulso deixou */
        mv_hand(r, o, s, f, eb, d, th); mv_fingers(r, o, s, o->D[hb], c[MV_GRIP + s] * (1 - 0.75 * flat) + (o->wm[s] ? 0 : o->curl[s]), thick, slope, !e && arm && c[MV_ARMED] > 0.5 && (h->level || h->str == 2), thick > 0 && !bar && h && (h->level || h->str == 2), e && fix > 0.5); if (e && both && fix > 0) { const SiV miss = si_sub(si_add(o->P[hb], si_qrot(o->D[hb], mv_palm(r, s, h->thick2, h->level || h->str == 2))), wp); off = si_len(miss); give = si_add(give, si_mul(miss, si_clamp((c[MV_TWO] - 0.5) / 0.4, 0, 1))); } mv_walk(r, B, o);
    } if (off < 0.004) break; }
    mv_walk(r, B, o);
    if (r->tw[0][0] > 0) { double was[2] = {0}; mvt_pose(r, B, o, was, 1, 0); }
}
