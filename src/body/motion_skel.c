/* ---------- body/motion_skel.c: esqueletos ----------
 * Por dentro, a pose de repouso so tem translacoes: a rotacao local e a propria diferenca para o repouso. Os eixos de
 * docs/body/rig.md entram na exportacao (mo_pose_local). O esqueleto da anatomia (AnBody) entra por mo_skel_from_body. Medidas em unidades da altura de referencia (humano: estatura; quadrupede: cernelha; ave:
 * comprimento do corpo). Humano: proporcoes de segmentos de Winter (Biomechanics and Motor Control of Human Movement);
 * animais: proporcoes de desenho, na ordem das anatomias de referencia, nao medidas de um animal. */
#define MO_MAXB AN_MAXBONE
#define MO_MAXL 4
typedef enum { MO_HUMAN = AN_HUMAN, MO_DOG = AN_DOG, MO_CAT = AN_CAT, MO_HORSE = AN_HORSE, MO_BIRD = AN_BIRD, MO_NCRE = AN_NSPECIES } MoCre;
/* p e tail no mundo, em repouso; rest: eixos do osso em repouso (rig.md: +Y ao longo do osso, +X flexao), so para exportar */
typedef struct { char name[24], role[20]; int parent; MoV p, tail; double r0, r1, chord; MoQ rest; } MoBone;
typedef struct { int scap, up, lo, meta, toe, front; double side, pole, l1, l2, l3; MoV heel; int plant; } MoLeg;   /* pole: joelho para +Z ou -Z */
typedef struct {
    MoCre cre; int n; MoBone b[MO_MAXB]; int nl; MoLeg leg[MO_MAXL];
    int pelvis, chest, head, spine[8], nspine, neck[8], nneck, tail[24], ntail, arm[2][3], wing[2][3];      /* spine: sem o peito */
    MoQ armq[2];                            /* leva o braco do repouso (45 graus no rig) a pendurado */
    double unit, mass, hip, len;            /* metros por unidade, kg, altura do quadril, distancia quadril-ombro */
} MoSkel;
typedef struct { MoV rootp, pelp; MoQ q[MO_MAXB]; } MoPose;      /* q: rotacoes locais; pelp: posicao do quadril */

typedef struct { const char *name, *parent, *role; double p[3], t[3], r0, r1, chord; } MoBoneDef;    /* nome com "_L" ganha o espelho "_R" */
static const MoBoneDef g_mo_human[] = {
    {"root", "", "root", {0, 0, 0}, {0, 0, 0}, 0, 0, 0},
    {"pelvis", "root", "pelvis", {0, .53, 0}, {0, .59, 0}, .075, .070, 0},
    {"spine_1", "pelvis", "spine", {0, .59, 0}, {0, .66, -.005}, .068, .068, 0},
    {"spine_2", "spine_1", "spine", {0, .66, -.005}, {0, .73, -.005}, .070, .078, 0},
    {"chest", "spine_2", "chest", {0, .73, -.005}, {0, .815, -.005}, .080, .060, 0},
    {"neck_1", "chest", "neck", {0, .82, -.005}, {0, .845, .001}, .032, .031, 0},
    {"neck_2", "neck_1", "neck", {0, .845, .001}, {0, .87, .008}, .031, .030, 0},
    {"head", "neck_2", "head", {0, .87, .008}, {0, .965, .012}, .045, .050, 0},
    {"clavicle_L", "chest", "girdle", {.015, .81, 0}, {.112, .81, -.005}, .025, .030, 0},
    {"upper_arm_L", "clavicle_L", "fore_1", {.115, .805, -.005}, {.2465, .6735, -.005}, .030, .024, 0},
    {"forearm_L", "upper_arm_L", "fore_2", {.2465, .6735, -.005}, {.3497, .5703, -.005}, .023, .016, 0},
    {"hand_L", "forearm_L", "fore_3", {.3497, .5703, -.005}, {.424, .496, -.005}, .019, .010, 0},
    {"thigh_L", "pelvis", "hind_1", {.052, .53, 0}, {.054, .285, .003}, .050, .034, 0},
    {"shin_L", "thigh_L", "hind_2", {.054, .285, .003}, {.054, .039, -.002}, .033, .021, 0},
    {"foot_L", "shin_L", "hind_3", {.054, .039, -.002}, {.058, .014, .080}, .022, .017, 0},
    {"toes_L", "foot_L", "hind_4", {.058, .014, .080}, {.059, .010, .118}, .016, .010, 0},
};
static const MoBoneDef g_mo_dog[] = {
    {"root", "", "root", {0, 0, 0}, {0, 0, 0}, 0, 0, 0},
    {"pelvis", "root", "pelvis", {0, .88, -.40}, {0, .92, -.20}, .11, .10, 0},
    {"spine_1", "pelvis", "spine", {0, .92, -.20}, {0, .91, .02}, .10, .13, 0},
    {"spine_2", "spine_1", "spine", {0, .91, .02}, {0, .88, .22}, .13, .16, 0},
    {"chest", "spine_2", "chest", {0, .88, .22}, {0, .92, .44}, .16, .12, 0},
    {"neck_1", "chest", "neck", {0, .95, .44}, {0, 1.08, .56}, .10, .08, 0},
    {"neck_2", "neck_1", "neck", {0, 1.08, .56}, {0, 1.20, .64}, .08, .075, 0},
    {"head", "neck_2", "head", {0, 1.22, .65}, {0, 1.17, .95}, .085, .035, 0},
    {"tail_1", "pelvis", "tail", {0, .90, -.50}, {0, .82, -.66}, .035, .030, 0},
    {"tail_2", "tail_1", "tail", {0, .82, -.66}, {0, .74, -.80}, .030, .022, 0},
    {"tail_3", "tail_2", "tail", {0, .74, -.80}, {0, .70, -.95}, .022, .010, 0},
    {"scapula_L", "chest", "girdle", {.07, .97, .26}, {.12, .70, .42}, .045, .050, 0},
    {"humerus_L", "scapula_L", "fore_1", {.12, .70, .42}, {.125, .50, .26}, .050, .035, 0},
    {"radius_L", "humerus_L", "fore_2", {.125, .50, .26}, {.125, .17, .31}, .034, .022, 0},
    {"metacarpus_L", "radius_L", "fore_3", {.125, .17, .31}, {.125, .035, .34}, .022, .022, 0},
    {"fore_paw_L", "metacarpus_L", "fore_4", {.125, .035, .34}, {.125, .022, .42}, .028, .018, 0},
    {"femur_L", "pelvis", "hind_1", {.10, .80, -.42}, {.12, .52, -.30}, .075, .048, 0},
    {"tibia_L", "femur_L", "hind_2", {.12, .52, -.30}, {.12, .24, -.53}, .042, .024, 0},
    {"metatarsus_L", "tibia_L", "hind_3", {.12, .24, -.53}, {.12, .035, -.47}, .023, .021, 0},
    {"hind_paw_L", "metatarsus_L", "hind_4", {.12, .035, -.47}, {.12, .022, -.39}, .027, .018, 0},
};
static const MoBoneDef g_mo_cat[] = {
    {"root", "", "root", {0, 0, 0}, {0, 0, 0}, 0, 0, 0},
    {"pelvis", "root", "pelvis", {0, .92, -.52}, {0, .96, -.28}, .12, .11, 0},
    {"spine_1", "pelvis", "spine", {0, .96, -.28}, {0, .95, -.02}, .11, .13, 0},
    {"spine_2", "spine_1", "spine", {0, .95, -.02}, {0, .90, .22}, .13, .14, 0},
    {"chest", "spine_2", "chest", {0, .90, .22}, {0, .92, .44}, .14, .11, 0},
    {"neck_1", "chest", "neck", {0, .95, .44}, {0, 1.03, .55}, .085, .08, 0},
    {"neck_2", "neck_1", "neck", {0, 1.03, .55}, {0, 1.11, .63}, .08, .08, 0},
    {"head", "neck_2", "head", {0, 1.14, .64}, {0, 1.10, .87}, .115, .055, 0},
    {"tail_1", "pelvis", "tail", {0, .93, -.62}, {0, .85, -.86}, .035, .032, 0},
    {"tail_2", "tail_1", "tail", {0, .85, -.86}, {0, .78, -1.10}, .032, .030, 0},
    {"tail_3", "tail_2", "tail", {0, .78, -1.10}, {0, .78, -1.34}, .030, .026, 0},
    {"tail_4", "tail_3", "tail", {0, .78, -1.34}, {0, .84, -1.56}, .026, .014, 0},
    {"scapula_L", "chest", "girdle", {.07, .98, .27}, {.11, .70, .43}, .045, .045, 0},
    {"humerus_L", "scapula_L", "fore_1", {.11, .70, .43}, {.115, .48, .27}, .048, .035, 0},
    {"radius_L", "humerus_L", "fore_2", {.115, .48, .27}, {.115, .16, .33}, .034, .025, 0},
    {"metacarpus_L", "radius_L", "fore_3", {.115, .16, .33}, {.115, .040, .36}, .025, .026, 0},
    {"fore_paw_L", "metacarpus_L", "fore_4", {.115, .040, .36}, {.115, .030, .43}, .032, .024, 0},
    {"femur_L", "pelvis", "hind_1", {.10, .84, -.54}, {.12, .54, -.38}, .080, .045, 0},
    {"tibia_L", "femur_L", "hind_2", {.12, .54, -.38}, {.12, .25, -.64}, .042, .025, 0},
    {"metatarsus_L", "tibia_L", "hind_3", {.12, .25, -.64}, {.12, .040, -.57}, .024, .025, 0},
    {"hind_paw_L", "metatarsus_L", "hind_4", {.12, .040, -.57}, {.12, .030, -.49}, .031, .023, 0},
};
static const MoBoneDef g_mo_horse[] = {
    {"root", "", "root", {0, 0, 0}, {0, 0, 0}, 0, 0, 0},
    {"pelvis", "root", "pelvis", {0, .88, -.42}, {0, .90, -.20}, .17, .16, 0},
    {"spine_1", "pelvis", "spine", {0, .90, -.20}, {0, .86, .02}, .16, .18, 0},
    {"spine_2", "spine_1", "spine", {0, .86, .02}, {0, .86, .22}, .18, .18, 0},
    {"chest", "spine_2", "chest", {0, .86, .22}, {0, .88, .42}, .18, .14, 0},
    {"neck_1", "chest", "neck", {0, .92, .42}, {0, 1.12, .60}, .13, .10, 0},
    {"neck_2", "neck_1", "neck", {0, 1.12, .60}, {0, 1.32, .74}, .10, .075, 0},
    {"head", "neck_2", "head", {0, 1.34, .76}, {0, 1.12, 1.03}, .080, .045, 0},
    {"tail_1", "pelvis", "tail", {0, .92, -.55}, {0, .78, -.64}, .035, .045, 0},
    {"tail_2", "tail_1", "tail", {0, .78, -.64}, {0, .58, -.68}, .045, .050, 0},
    {"tail_3", "tail_2", "tail", {0, .58, -.68}, {0, .38, -.69}, .050, .020, 0},
    {"scapula_L", "chest", "girdle", {.07, .96, .22}, {.12, .68, .40}, .055, .065, 0},
    {"humerus_L", "scapula_L", "fore_1", {.12, .68, .40}, {.125, .55, .25}, .065, .055, 0},
    {"radius_L", "humerus_L", "fore_2", {.125, .55, .25}, {.12, .30, .28}, .048, .032, 0},
    {"metacarpus_L", "radius_L", "fore_3", {.12, .30, .28}, {.12, .115, .28}, .030, .026, 0},
    {"fore_pastern_L", "metacarpus_L", "fore_4", {.12, .115, .28}, {.12, .055, .315}, .027, .028, 0},
    {"fore_hoof_L", "fore_pastern_L", "fore_5", {.12, .055, .315}, {.12, .032, .335}, .032, .036, 0},
    {"femur_L", "pelvis", "hind_1", {.11, .78, -.44}, {.13, .58, -.28}, .095, .070, 0},
    {"tibia_L", "femur_L", "hind_2", {.13, .58, -.28}, {.13, .36, -.50}, .058, .035, 0},
    {"metatarsus_L", "tibia_L", "hind_3", {.13, .36, -.50}, {.13, .115, -.47}, .033, .027, 0},
    {"hind_pastern_L", "metatarsus_L", "hind_4", {.13, .115, -.47}, {.13, .055, -.435}, .028, .028, 0},
    {"hind_hoof_L", "hind_pastern_L", "hind_5", {.13, .055, -.435}, {.13, .032, -.415}, .032, .036, 0},
};
static const MoBoneDef g_mo_bird[] = {
    {"root", "", "root", {0, 0, 0}, {0, 0, 0}, 0, 0, 0},
    {"pelvis", "root", "pelvis", {0, .55, -.10}, {0, .67, .20}, .115, .125, 0},
    {"neck_1", "pelvis", "neck", {0, .70, .22}, {0, .79, .28}, .080, .062, 0},
    {"neck_2", "neck_1", "neck", {0, .79, .28}, {0, .88, .30}, .062, .055, 0},
    {"head", "neck_2", "head", {0, .90, .31}, {0, .88, .50}, .062, .010, 0},
    {"tail_1", "pelvis", "tail", {0, .55, -.20}, {0, .50, -.58}, .055, .016, .20},
    {"humerus_L", "pelvis", "fore_1", {.09, .68, .14}, {.28, .69, .08}, .030, .022, .30},
    {"ulna_L", "humerus_L", "fore_2", {.28, .69, .08}, {.56, .69, .14}, .022, .016, .34},
    {"manus_L", "ulna_L", "fore_3", {.56, .69, .14}, {.985, .69, -.02}, .016, .006, .26},
    {"femur_L", "pelvis", "hind_1", {.08, .52, -.02}, {.10, .41, .10}, .050, .032, 0},
    {"tibiotarsus_L", "femur_L", "hind_2", {.10, .41, .10}, {.10, .21, -.05}, .030, .015, 0},
    {"tarsometatarsus_L", "tibiotarsus_L", "hind_3", {.10, .21, -.05}, {.10, .020, .01}, .013, .012, 0},
    {"toes_L", "tarsometatarsus_L", "hind_4", {.10, .020, .01}, {.10, .014, .13}, .014, .008, 0},
};
static const struct { const char *name; const MoBoneDef *d; int n; double unit, mass, hip; } g_mo_cre[MO_NCRE] = {      /* hip: altura do quadril em unidades */
    #define MO_D(x) x, (int)(sizeof x / sizeof x[0])
    [MO_HUMAN] = {"human", MO_D(g_mo_human), 1.75, 70, .53}, [MO_DOG] = {"dog", MO_D(g_mo_dog), 0.60, 28, .80}, [MO_CAT] = {"cat", MO_D(g_mo_cat), 0.25, 4.5, .84},
    [MO_HORSE] = {"horse", MO_D(g_mo_horse), 1.60, 500, .78}, [MO_BIRD] = {"bird", MO_D(g_mo_bird), 0.33, 0.35, .52},
    #undef MO_D
};
static int mo_bone(const MoSkel *s, const char *name) { for (int i = 0; i < s->n; i++) if (!strcmp(s->b[i].name, name)) return i; return -1; }
/* osso pela funcao e pelo lado (sinal de x: 1 esquerda, -1 direita) */
static int mo_role(const MoSkel *s, const char *role, int side) {
    for (int i = 0; i < s->n; i++) if (!strcmp(s->b[i].role, role) && (!side || (s->b[i].tail.x + s->b[i].p.x) * side > 0)) return i;
    return -1;
}
/* eixos de repouso do rig: +Y ao longo do osso, +X o eixo de flexao (braco, coxa e pe dobram para a frente; canela para tras) */
static MoQ mo_rest_axes(const MoBone *b) {
    const MoV y = mo_norm(mo_sub(b->tail, b->p)); if (mo_len(y) < 0.5) return mo_qid;
    const char *r = b->role; const int back = !strncmp(r, "fore_", 5) || !strcmp(r, "hind_1") || !strcmp(r, "hind_3");
    MoV x = mo_v(back ? -1 : 1, 0, 0); if (fabs(y.x) > 0.9) x = mo_v(0, 0, back ? 1 : -1);
    return mo_qbasis(mo_v(0, 1, 0), mo_v(1, 0, 0), y, x);
}
static int mo_skel_leg(MoSkel *s, int front) {
    static const char *const fr[4] = {"fore_1", "fore_2", "fore_3", "fore_4"}, *const hr[4] = {"hind_1", "hind_2", "hind_3", "hind_4"};
    for (int k = 0; k < 2; k++) {
        const int sd = k ? -1 : 1; const char *const *r = front ? fr : hr;
        MoLeg *l = &s->leg[s->nl++]; memset(l, 0, sizeof *l);
        l->scap = front ? mo_role(s, "girdle", sd) : -1; l->up = mo_role(s, r[0], sd); l->lo = mo_role(s, r[1], sd); l->meta = mo_role(s, r[2], sd); l->toe = mo_role(s, r[3], sd);
        if (l->up < 0 || l->lo < 0 || l->meta < 0 || l->toe < 0) return 0;
        l->front = front; l->pole = front ? -1 : 1; l->side = sd;
        const MoV a = s->b[l->up].p, b = s->b[l->lo].p, c = s->b[l->meta].p, d = s->b[l->toe].p;
        l->l1 = mo_len(mo_sub(b, a)); l->l2 = mo_len(mo_sub(c, b)); l->l3 = mo_len(mo_sub(d, c));
        if (!(l->l1 > 0 && l->l2 > 0 && l->l3 > 0)) return 0;
        if (s->cre == MO_HUMAN) { l->plant = 1; l->heel = mo_v(c.x, d.y, c.z - 0.5 * (d.z - c.z)); }
    }
    return 1;
}
/* acha as partes pela funcao; serve ao esqueleto proprio e ao da anatomia. 0 = falta alguma parte */
static int mo_skel_link(MoSkel *s) {
    s->nl = s->nspine = s->nneck = s->ntail = 0;
    s->pelvis = mo_role(s, "pelvis", 0); s->chest = mo_role(s, "chest", 0); s->head = mo_role(s, "head", 0);
    if (s->pelvis < 0 || s->head < 0) return 0;
    if (s->chest < 0) s->chest = s->pelvis;      /* ave: tronco rigido */
    for (int i = 0; i < s->n; i++) {
        if (!strcmp(s->b[i].role, "spine") && s->nspine < 8) s->spine[s->nspine++] = i;
        if (!strcmp(s->b[i].role, "neck") && s->nneck < 8) s->neck[s->nneck++] = i;
        if (!strcmp(s->b[i].role, "tail") && s->ntail < 24) s->tail[s->ntail++] = i;
    }
    if (!s->nneck) return 0;
    static const char *const fr[3] = {"fore_1", "fore_2", "fore_3"};
    for (int k = 0; k < 2; k++) {
        for (int j = 0; j < 3; j++) { s->arm[k][j] = s->cre == MO_HUMAN ? mo_role(s, fr[j], k ? -1 : 1) : -1; s->wing[k][j] = s->cre == MO_BIRD ? mo_role(s, fr[j], k ? -1 : 1) : -1; }
        s->armq[k] = mo_qid;
        if (s->cre == MO_HUMAN) { if (s->arm[k][0] < 0 || s->arm[k][1] < 0) return 0; s->armq[k] = mo_qfromto(mo_norm(mo_sub(s->b[s->arm[k][1]].p, s->b[s->arm[k][0]].p)), mo_norm(mo_v(k ? -.09 : .09, -1, 0))); }
        if (s->cre == MO_BIRD && (s->wing[k][0] < 0 || s->wing[k][1] < 0 || s->wing[k][2] < 0)) return 0;
    }
    if (!mo_skel_leg(s, 0)) return 0;
    if (s->cre != MO_HUMAN && s->cre != MO_BIRD) { if (!mo_skel_leg(s, 1)) return 0; s->len = s->b[s->leg[2].up].p.z - s->b[s->leg[0].up].p.z; }
    s->hip = s->b[s->leg[0].up].p.y;
    return 1;
}
/* esqueleto proprio. scale: 1 = tamanho de referencia; a massa acompanha o cubo */
static void mo_skel_init(MoSkel *s, MoCre cre, double scale) {
    memset(s, 0, sizeof *s); s->cre = cre;
    const double u = s->unit = g_mo_cre[cre].unit * scale; s->mass = g_mo_cre[cre].mass * scale * scale * scale;
    for (int k = 0; k < 2; k++) for (int i = 0; i < g_mo_cre[cre].n; i++) {
        const MoBoneDef *d = &g_mo_cre[cre].d[i]; const size_t ln = strlen(d->name); const int lr = ln > 2 && !strcmp(d->name + ln - 2, "_L");
        if (k && !lr) continue;
        MoBone *b = &s->b[s->n]; const double sx = k ? -u : u;
        snprintf(b->name, sizeof b->name, "%s", d->name); if (k) b->name[ln - 1] = 'R';
        char pn[24]; snprintf(pn, sizeof pn, "%s", d->parent); const size_t pl = strlen(pn);
        if (k && pl > 2 && !strcmp(pn + pl - 2, "_L")) pn[pl - 1] = 'R';
        b->parent = mo_bone(s, pn); snprintf(b->role, sizeof b->role, "%s", d->role);
        b->p = mo_v(d->p[0] * sx, d->p[1] * u, d->p[2] * u); b->tail = mo_v(d->t[0] * sx, d->t[1] * u, d->t[2] * u);
        b->r0 = d->r0 * u; b->r1 = d->r1 * u; b->chord = d->chord * u; b->rest = mo_rest_axes(b); s->n++;
    }
    mo_skel_link(s);
}
/* rotacao pura, por colunas, para quaternio */
static MoQ mo_qcols(const float *m) {
    const MoV x = mo_v(m[0], m[1], m[2]), y = mo_v(m[3], m[4], m[5]);
    return mo_qbasis(mo_v(0, 1, 0), mo_v(1, 0, 0), y, x);
}
/* esqueleto do modulo de anatomia: qualquer especie, idade e tamanho, pelas funcoes dos ossos. 0 = falta alguma parte */
static int mo_skel_from_body(MoSkel *s, const AnBody *a) {
    memset(s, 0, sizeof *s); if (a->par.species < 0 || a->par.species >= MO_NCRE || a->nb < 1 || a->nb > MO_MAXB) return 0;
    s->cre = (MoCre)a->par.species; s->mass = a->mass; s->n = a->nb;
    for (int i = 0; i < a->nb; i++) {
        const AnBone *o = &a->bone[i]; MoBone *b = &s->b[i];
        snprintf(b->name, sizeof b->name, "%s", o->name); snprintf(b->role, sizeof b->role, "%s", o->role); b->parent = o->parent;
        b->p = mo_v(o->head[0], o->head[1], o->head[2]); b->tail = mo_v(o->tail[0], o->tail[1], o->tail[2]); b->r0 = b->r1 = o->radius; b->rest = mo_qcols(o->rot);
        if (b->parent >= i) return 0;
    }
    if (!mo_skel_link(s) || !(s->hip > 0)) return 0;
    s->unit = s->hip / g_mo_cre[s->cre].hip;
    static const double ch[3] = {.30, .34, .26};      /* corda da asa: a do esqueleto proprio, na mesma escala */
    for (int k = 0; k < 2; k++) for (int j = 0; j < 3; j++) if (s->wing[k][j] >= 0) s->b[s->wing[k][j]].chord = ch[j] * s->unit;
    return 1;
}
static double mo_skel_height(const MoSkel *s) { double h = 0; for (int i = 1; i < s->n; i++) h = fmax(h, fmax(s->b[i].p.y + s->b[i].r0, s->b[i].tail.y + s->b[i].r1)); return h; }
static void mo_pose_rest(const MoSkel *s, MoPose *p) { p->rootp = mo_v(0, 0, 0); p->pelp = s->b[s->pelvis].p; for (int i = 0; i < s->n; i++) p->q[i] = mo_qid; }
/* cinematica direta: os pais vem antes dos filhos na lista */
static void mo_pose_world(const MoSkel *s, const MoPose *p, MoX *x) {
    for (int i = 0; i < s->n; i++) {
        const int a = s->b[i].parent;
        if (a < 0) { x[i].q = p->q[i]; x[i].p = p->rootp; continue; }
        const MoV off = i == s->pelvis ? p->pelp : mo_sub(s->b[i].p, s->b[a].p);
        x[i].q = mo_qmul(x[a].q, p->q[i]); x[i].p = mo_xp(x[a], off);
    }
}
static MoX mo_bone_world(const MoSkel *s, const MoPose *p, int i) {
    int up[MO_MAXB], n = 0; MoX x = {{0, 0, 0, 1}, {0, 0, 0}};
    for (int k = i; k >= 0; k = s->b[k].parent) up[n++] = k;
    while (n--) {
        const int k = up[n], a = s->b[k].parent;
        x.p = mo_xp(x, a < 0 ? p->rootp : k == s->pelvis ? p->pelp : mo_sub(s->b[k].p, s->b[a].p)); x.q = mo_qmul(x.q, p->q[k]);
    }
    return x;
}
static MoV mo_bone_tail(const MoSkel *s, const MoX *x, int i) { return mo_xp(x[i], mo_sub(s->b[i].tail, s->b[i].p)); }
/* rotacao local do osso i no formato do rig: giro do mundo aplicado sobre os eixos de repouso */
static MoQ mo_pose_local(const MoSkel *s, const MoPose *p, int i) {
    const int a = s->b[i].parent; const MoQ q = mo_qmul(p->q[i], s->b[i].rest);
    return mo_qnorm(a < 0 ? q : mo_qmul(mo_qconj(s->b[a].rest), q));
}
/* as animacoes escrevem os bracos como se o repouso fosse pendurado; aqui entram os 45 graus do rig */
static void mo_pose_arms(const MoSkel *s, MoPose *p) {
    for (int k = 0; k < 2; k++) if (s->arm[k][0] >= 0) {
        const MoQ B = s->armq[k]; MoQ *u = &p->q[s->arm[k][0]], *f = &p->q[s->arm[k][1]];
        *u = mo_qmul(*u, B); *f = mo_qmul(mo_qconj(B), mo_qmul(*f, B));
    }
}
