/* ---------- body/check_rules.c: as regras; cada achado tem codigo, o que esta errado e o conserto ----------
 * Medidas em fracao da altura H (na cernelha W para quadrupedes). Posicoes impressas nos eixos do Blender: (x, -z, y). */
enum { BF_ERROR = 0, BF_WARN, BF_NOTE };
typedef struct { int sev, has; char code[32], msg[420], fix[420]; double p[3]; } BckFind;
typedef struct {
    BckScene S; BckRig R; BckTree T; BckFind *f; int nf, cap, stylized; const char *path, *bodyname;
    double lo[3], hi[3], H, floor, W; uint8_t *body, *cloth, *solid; int nbody, ncloth; BckTopo *topo; double inverted;     /* fracao do corpo com o lado trocado */
} Bck;

static void bck_add(Bck *C, int sev, const char *code, const double *p, const char *fix, const char *fmt, ...) {
    if (C->nf == C->cap) { C->cap = C->cap ? C->cap * 2 : 32; C->f = realloc(C->f, (size_t)C->cap * sizeof *C->f); if (!C->f) die("body check: out of memory"); }
    BckFind *f = &C->f[C->nf++]; memset(f, 0, sizeof *f); f->sev = sev; snprintf(f->code, sizeof f->code, "%s", code); snprintf(f->fix, sizeof f->fix, "%s", fix);
    va_list ap; va_start(ap, fmt); vsnprintf(f->msg, sizeof f->msg, fmt, ap); va_end(ap);
    if (p) { f->has = 1; memcpy(f->p, p, 24); }
}
#define BFIX(...) (snprintf(fx, sizeof fx, __VA_ARGS__), fx)
static const char *bck_side(const BckNode *b) { return b->side > 0 ? "left " : b->side < 0 ? "right " : ""; }
static const char *bck_bone_txt(const Bck *C, int b, char *o, size_t cap) {
    if (b < 0) snprintf(o, cap, "?"); else if (C->S.nd[b].role > BCR_SKIP) snprintf(o, cap, "%s%s", bck_side(&C->S.nd[b]), bck_role_name(C->R.sp, C->S.nd[b].role)); else snprintf(o, cap, "%.*s", (int)cap - 1, C->S.nd[b].name);
    return o;
}
static int bck_nearbone(const Bck *C, const double *p, double *dist) {       /* osso reconhecido mais perto */
    int b = -1; double d = 1e30; for (int i = 0; i < C->S.nn; i++) if (C->S.nd[i].joint && C->S.nd[i].role > BCR_SKIP && C->S.nd[i].role != BCR_ROOT) { const double x = bck_segdist(p, C->S.nd[i].pos, C->S.nd[i].tail); if (x < d) { d = x; b = i; } }
    if (dist) *dist = d;
    return b;
}
static const char *bck_where(const Bck *C, const double *p, char *o, size_t cap) {
    const int b = bck_nearbone(C, p, NULL); if (b >= 0) return bck_bone_txt(C, b, o, cap);
    snprintf(o, cap, "%s side, %.0f%% of the height", p[0] > 0.02 * C->H ? "left" : p[0] < -0.02 * C->H ? "right" : "middle", 100 * (p[1] - C->floor) / C->H); return o;
}
static int bck_dom(const BckMesh *m, int v) { int b = -1; float w = 0; for (int k = 0; k < BCK_K; k++) if (m->w[v * BCK_K + k] > w) { w = m->w[v * BCK_K + k]; b = m->j[v * BCK_K + k]; } return b; }
static int bck_vbone(const Bck *C, const BckMesh *m, int v) {     /* osso que manda no vertice; malha presa a um osso: esse osso; sem pele: o mais perto */
    if (m->skinned) { int b = bck_dom(m, v); while (b >= 0 && C->S.nd[b].role <= BCR_SKIP && C->S.nd[b].parent >= 0 && C->S.nd[C->S.nd[b].parent].joint) b = C->S.nd[b].parent; return b; }
    for (int q = m->node; q >= 0; q = C->S.nd[q].parent) if (C->S.nd[q].joint) return q;
    const double p[3] = { m->p[v * 3], m->p[v * 3 + 1], m->p[v * 3 + 2] }; return bck_nearbone(C, p, NULL);
}
static int bck_J(const Bck *C, int r, int s) { return C->R.b[r][s]; }
static const double *bck_P(const Bck *C, int r, int s) { const int b = bck_J(C, r, s); return b < 0 ? NULL : C->S.nd[b].pos; }

/* ---------- quem e corpo, roupa, cabelo, olho ---------- */
static void bck_kinds(Bck *C) {
    BckScene *S = &C->S; int named = 0, big = -1; double ba = -1;
    C->body = xalloc((size_t)S->nm, 1); C->cloth = xalloc((size_t)S->nm, 1); C->solid = xalloc((size_t)S->nm, 1); C->nbody = C->ncloth = 0;
    for (int i = 0; i < S->nm; i++) {
        BckMesh *m = &S->m[i]; int k = m->only >= 0 ? m->only : bck_kindof(m->name);
        if (m->only == -1 && k == -1) k = BK_BODY;                                      /* o resto de um objeto separado por material */
        if (C->bodyname) k = !strcmp(m->name, C->bodyname) ? BK_BODY : k == BK_BODY ? BK_CLOTH : k;
        m->kind = k < 0 ? BK_CLOTH : k; named |= k == BK_BODY;
        double a = 0, v[3][3], q[3]; if (m->kind == BK_CLOTH) for (int t = 0; t < m->nt; t++) { bck_tri(m, t, v); a += bck_cross(v, q); }
        if (a > ba) { ba = a; big = i; }
    }
    /* "binoculo_corpo", "vara_mao": se ha um corpo inteiro, as outras pecas com nome de corpo e mais alguma palavra sao acessorios */
    int main = -1, best = 0; for (int i = 0; i < S->nm; i++) if (S->m[i].kind == BK_BODY && S->m[i].skinned) { int r = 0; uint8_t has[BCR_N] = { 0 }; for (int v = 0; v < S->m[i].nv; v++) { int b = -1; float w = 0; for (int k = 0; k < BCK_K; k++) if (S->m[i].w[v * BCK_K + k] > w) { w = S->m[i].w[v * BCK_K + k]; b = S->m[i].j[v * BCK_K + k]; } if (b >= 0 && !has[S->nd[b].role]) { has[S->nd[b].role] = 1; r++; } } if (r > best) { best = r; main = i; } }
    if (best >= 6 && !C->bodyname) { char a[12][32], w[12][32]; const int na = bck_words(bck_last(S->m[main].name), a); for (int i = 0; i < S->nm; i++) if (i != main && S->m[i].kind == BK_BODY && S->m[i].only < 0) { const int n = bck_words(bck_last(S->m[i].name), w); int extra = 0;
        for (int k = 0; k < n; k++) { int known = strlen(w[k]) < 2 || (w[k][0] >= '0' && w[k][0] <= '9') || bck_has("|left|right|esq|dir|", w[k]) || bck_kindof(w[k]) == BK_BODY; for (int q = 0; q < na; q++) known |= !strcmp(w[k], a[q]); extra |= !known; } if (extra) S->m[i].kind = BK_CLOTH; } }
    for (int i = 0; i < S->nm; i++) if (S->m[i].kind == BK_CLOTH) {      /* rigido e preso so a mao: um objeto que ela segura */
        int b = -1, one = 1; if (S->m[i].skinned) { for (int v = 0; v < S->m[i].nv && one; v++) for (int k = 0; k < BCK_K; k++) if (S->m[i].w[v * BCK_K + k] > 0.01f) { if (b < 0) b = S->m[i].j[v * BCK_K + k]; else if (b != S->m[i].j[v * BCK_K + k]) one = 0; } }
        else for (int q = S->m[i].node; q >= 0 && b < 0; q = S->nd[q].parent) if (S->nd[q].joint) b = q;
        while (b >= 0 && S->nd[b].role <= BCR_SKIP && S->nd[b].parent >= 0 && S->nd[S->nd[b].parent].joint) b = S->nd[b].parent;
        if (one && b >= 0 && (S->nd[b].role == BCR_HAND || S->nd[b].role == BCR_FINGER)) S->m[i].kind = BK_ITEM; }
    if (C->bodyname && !named) bck_add(C, BF_WARN, "body.guess", NULL, "pass the exact object name", "no object is called \"%s\"", C->bodyname);
    if (!named && big >= 0) { S->m[big].kind = BK_BODY; if (S->nm > 1) bck_add(C, BF_NOTE, "body.guess", NULL, "name the skin object \"body\", or pass --body <object>", "no object is named as the body: \"%s\" (the largest) was taken as the body", S->m[big].name); }
    for (int i = 0; i < S->nm; i++) { const int k = S->m[i].kind; C->body[i] = k == BK_BODY; C->cloth[i] = k == BK_CLOTH; C->solid[i] = k == BK_BODY || k == BK_CLOTH; C->nbody += C->body[i]; C->ncloth += C->cloth[i]; }
}
static void bck_size(Bck *C) {
    BckScene *S = &C->S; double top = -1e30, htop = -1e30, fl = 1e30; for (int c = 0; c < 3; c++) { C->lo[c] = 1e30; C->hi[c] = -1e30; }
    for (int i = 0; i < S->nm; i++) for (int v = 0; v < S->m[i].nv; v++) {
        const float *p = S->m[i].p + v * 3; for (int c = 0; c < 3; c++) { if (p[c] < C->lo[c]) C->lo[c] = p[c]; if (p[c] > C->hi[c]) C->hi[c] = p[c]; }
        if (C->solid[i] && p[1] < fl) fl = p[1];                     /* chao: o ponto mais baixo do corpo e da roupa */
        if (C->body[i]) { if (p[1] > top) top = p[1]; const int b = S->m[i].skinned ? bck_dom(&S->m[i], v) : -1; if (b >= 0 && p[1] > htop && (S->nd[b].role == BCR_HEAD || S->nd[b].role == BCR_FACE)) htop = p[1]; }
    }
    C->floor = fl < 1e29 ? fl : C->lo[1];
    C->H = (htop > -1e29 ? htop : top) - C->floor; const double big = fmax(C->hi[0] - C->lo[0], fmax(C->hi[1] - C->lo[1], C->hi[2] - C->lo[2]));
    if (C->H < 0.05 * big) C->H = big > 0 ? big : 1;
    C->W = 0;
}

/* ---------- escala e orientacao ---------- */
static void bck_place(Bck *C) {
    const BckScene *S = &C->S; const BckRig *R = &C->R; char fx[420]; const double H = C->H;
    static const double lim[BS_N][2] = { { 1.40, 2.15 }, { 0.20, 1.30 }, { 0.22, 0.45 }, { 0.90, 2.70 }, { 0.06, 2.80 } };       /* altura total aceita sem aviso */
    static const double mean[BS_N] = { 1.75, 0.75, 0.32, 2.1, 0.33 };
    if (S->age > 0 && S->age < 16 && R->sp == BS_HUMAN && H > .5 && H < 1.95) {}      /* crianca, dito pelo arquivo */
    else if (H < lim[R->sp][0] || H > lim[R->sp][1]) {
        const double k = mean[R->sp] / H; const int cm = k > 0.005 && k < 0.02, mm = k > 0.0005 && k < 0.002, in = k > 50 && k < 200;
        const int bad = H < lim[R->sp][0] * 0.6 || H > lim[R->sp][1] * 1.3;
        bck_add(C, bad ? BF_ERROR : BF_WARN, "scale.size", NULL, cm ? "the model is in centimetres: scale everything by 0.01 and apply the scale (object.transform_apply)" : mm ? "the model is in millimetres: scale by 0.001 and apply the scale" : in ? "the model is 100 times too small: scale by 100 and apply the scale" : BFIX("scale the armature and the meshes together by %.4g and apply the scale; if this size is intended (a child, a giant), ignore this line", k),
                "the %s is %.3g m tall; expected %.2f to %.2f m", bck_species[R->sp], H, lim[R->sp][0], lim[R->sp][1]);
    }
    int ns = 0, neg = 0; char list[260] = ""; for (int i = 0; i < S->nn; i++) {
        const double *s = S->nd[i].scale; int use = S->nd[i].joint; for (int k = 0; k < S->nm; k++) use |= S->m[k].node == i; for (int k = 0; k < S->nn; k++) use |= S->nd[k].joint && S->nd[k].parent == i;
        if (!use) continue;
        const int ng = s[0] < 0 || s[1] < 0 || s[2] < 0; neg += ng;
        if (!ng && fabs(s[0] - 1) < 0.01 && fabs(s[1] - 1) < 0.01 && fabs(s[2] - 1) < 0.01) continue;
        if (ns++ < 3) snprintf(list + strlen(list), sizeof list - strlen(list), "%s%.40s (%.3g, %.3g, %.3g)", list[0] ? ", " : "", S->nd[i].name, s[0], s[2], s[1]);
    }
    if (ns) bck_add(C, neg ? BF_ERROR : BF_WARN, "scale.transform", NULL, neg ? "apply the scale, then recalculate the normals outside (mesh.normals_make_consistent)" : "select them and run bpy.ops.object.transform_apply(location=False, rotation=True, scale=True) before parenting to the armature", "%d object(s) have a scale that was not applied: %s%s", ns, list, neg ? "; a negative scale turns the faces inside out" : "");
    /* para cima: do pe a coxa, ou do quadril a cabeca */
    const double *hip = bck_P(C, BCR_HIPS, 0), *head = bck_P(C, BCR_HEAD, 0) ? bck_P(C, BCR_HEAD, 0) : bck_P(C, BCR_NECK, 0), *th = bck_P(C, BCR_THIGH, 0), *ft = bck_P(C, BCR_FOOT, 0);
    int upbad = 0; const double *a = th && ft ? ft : hip, *b = th && ft ? th : head;
    if (a && b && (R->sp == BS_HUMAN || (th && ft))) { const double dy = b[1] - a[1], dz = b[2] - a[2], dx = b[0] - a[0], l = bck_dist(a, b);
        if (l > 1e-9 && dy < 0.6 * l) { upbad = 1; bck_add(C, BF_ERROR, "orient.up", NULL, dy < -0.6 * l ? "rotate the root 180 degrees and apply the rotation" : "the file was written with Z up: export with export_yup=True, and do not rotate the armature by -90 degrees by hand", "the character is lying down or upside down: its legs go along %s, not down", dy < -0.6 * l ? "+Y" : fabs(dz) > fabs(dx) ? "Z" : "X"); } }
    else if (R->sp == BS_HUMAN && C->hi[2] - C->lo[2] > 1.4 * (C->hi[1] - C->lo[1])) { upbad = 1; bck_add(C, BF_ERROR, "orient.up", NULL, "export with export_yup=True, or stand the model up along Z in Blender", "the longest side is along the depth, not the height: the character lies down"); }
    if (upbad) return;
    /* para a frente: quadrupede e ave, do quadril a cabeca; pessoa, a ponta do pe */
    double f[2] = { 0, 0 }; int got = 0;
    if (R->sp != BS_HUMAN && hip && head) { f[0] = head[0] - hip[0]; f[1] = head[2] - hip[2]; got = 1; }
    else for (int s = 0; s < 2; s++) { const double *an = bck_P(C, BCR_FOOT, s); if (!an) continue;
        double c[2] = { 0, 0 }; int n = 0; for (int i = 0; i < S->nm; i++) if (C->solid[i] && S->m[i].skinned) for (int v = 0; v < S->m[i].nv; v++) { const float *p = S->m[i].p + v * 3; const int d = bck_dom(&S->m[i], v); if (d >= 0 && S->nd[d].side == (s ? -1 : 1) && (S->nd[d].role == BCR_FOOT || S->nd[d].role == BCR_TOE)) { c[0] += p[0] - an[0]; c[1] += p[2] - an[2]; n++; } }
        if (n) { f[0] += c[0] / n; f[1] += c[1] / n; got = 1; } }
    double turn = 0;
    if (got && hypot(f[0], f[1]) > 0.01 * H) { turn = atan2(f[0], f[1]) * 57.29578; if (fabs(turn) > 40) bck_add(C, BF_ERROR, "orient.front", NULL, BFIX("rotate the armature by %.0f degrees around the vertical axis and apply the rotation (in Blender the face must look along -Y)", -90 * floor(turn / 90 + 0.5)), "the character faces %s, not the front (+Z in the file, -Y in Blender)", fabs(turn) > 135 ? "backwards" : turn > 0 ? "+X" : "-X"); }
    /* esquerda e direita: olhando para +z, a esquerda do personagem e +x */
    double sx = 0; int k = 0; for (int r = BCR_CLAV; r <= BCR_TOE; r++) { const double *l = bck_P(C, r, 0), *q = bck_P(C, r, 1); if (l && q && S->nd[bck_J(C, r, 0)].side > 0) { sx += (l[0] - q[0]) * cos(turn / 57.29578) - (l[2] - q[2]) * sin(turn / 57.29578); k++; } }
    if (k && sx < -0.02 * H) bck_add(C, BF_ERROR, "rig.sides", NULL, "swap the names: the character's own left is +X in Blender when it faces -Y (.L on +X, .R on -X)", "the bones named left are on the character's right side");
}

/* ---------- chao ---------- */
static void bck_ground(Bck *C) {
    const BckScene *S = &C->S; char fx[420]; const double H = C->H, y = C->floor;
    if (y > 0.006 * H) bck_add(C, y > 0.02 * H ? BF_ERROR : BF_WARN, "ground.float", NULL, BFIX("move the armature down by %.4f m and apply the location", y), "the feet are %.1f cm above the ground (lowest point at height %.4f)", y * 100, y);
    else if (y < -0.006 * H) bck_add(C, y < -0.02 * H ? BF_ERROR : BF_WARN, "ground.sink", NULL, BFIX("move the armature up by %.4f m and apply the location", -y), "the feet are %.1f cm below the ground (lowest point at height %.4f)", -y * 100, y);
    double f[2], at[2][3] = { { 0 } }; const int roles[2] = { BCR_FOOT, BCR_HAND };
    for (int g = 0; g < (C->R.quad ? 2 : 1); g++) {
        f[0] = f[1] = 1e30;
        for (int i = 0; i < S->nm; i++) if (C->solid[i]) for (int v = 0; v < S->m[i].nv; v++) { const int b = bck_vbone(C, &S->m[i], v); if (b < 0 || !S->nd[b].side) continue; const int r = S->nd[b].role; if (r != roles[g] && r != (g ? BCR_FINGER : BCR_TOE)) continue; const int s = S->nd[b].side < 0; const float *p = S->m[i].p + v * 3; if (p[1] < f[s]) { f[s] = p[1]; for (int c = 0; c < 3; c++) at[s][c] = p[c]; } }
        const double d = fabs(f[0] - f[1]); if (f[0] < 1e29 && f[1] < 1e29 && d > 0.012 * H) { const int u = f[1] > f[0]; bck_add(C, d > 0.04 * H ? BF_ERROR : BF_WARN, "ground.uneven", at[u], "make the two legs the same length and pose, or mirror the good leg (Mirror modifier, or bone names .L/.R and Symmetrize)", "the %s %s is %.1f cm higher than the other one", u ? "right" : "left", bck_role_name(C->R.sp, roles[g]), d * 100); }
    }
}

/* ---------- esqueleto ---------- */
static int bck_under(const Bck *C, int b, int top) { for (int q = C->S.nd[b].parent; q >= 0; q = C->S.nd[q].parent) if (q == top) return 1; return 0; }
static const double bck_six[6][3] = { { 1, .03, .02 }, { -1, .02, .05 }, { .03, 1, .04 }, { .05, -1, .02 }, { .02, .04, 1 }, { .04, .02, -1 } };
static int bck_inside(const Bck *C, const double *p, const uint8_t *use) { int in = 0; BckHit h; for (int k = 0; k < 6; k++) in += bck_ray(&C->T, p, bck_six[k], 1e-6 * C->H, 10 * C->H, use, &h) && h.back; return in; }      /* de 6 raios, quantos saem por tras de uma face */
static void bck_skeleton(Bck *C) {
    BckScene *S = &C->S; const BckRig *R = &C->R; char fx[420], a[64], b[64];
    if (!S->njoint) { bck_add(C, BF_NOTE, "rig.none", NULL, "if it must move, add an armature and parent the meshes with automatic weights; the checks by body part need it", "there is no skeleton (skin): only shape, size and mesh were checked, not the proportions of each limb"); return; }
    static const int need[] = { BCR_HIPS, BCR_SPINE, BCR_HEAD, BCR_UARM, BCR_FARM, BCR_HAND, BCR_THIGH, BCR_SHIN, BCR_FOOT };
    char miss[300] = ""; int nm = 0, limb = 0;
    for (size_t k = 0; k < sizeof need / sizeof *need; k++) for (int s = 0; s < (need[k] >= BCR_UARM ? 2 : 1); s++) if (bck_J(C, need[k], s) < 0 && !(R->sp == BS_BIRD && need[k] == BCR_SPINE)) { nm++; limb += need[k] >= BCR_UARM; snprintf(miss + strlen(miss), sizeof miss - strlen(miss), "%s%s%s", miss[0] ? ", " : "", need[k] >= BCR_UARM ? (s ? "right " : "left ") : "", bck_role_name(R->sp, need[k])); }
    if (nm >= 9 && R->known * 2 < S->njoint) bck_add(C, BF_ERROR, "rig.names", NULL, R->quad ? "use the names of docs/body/rig.md: pelvis, spine_1, chest, neck_1, head, tail_1, scapula_L, humerus_L, radius_L, metacarpus_L, fore_paw_L, femur_L, tibia_L, metatarsus_L, hind_paw_L, and the same with _R" : R->sp == BS_BIRD ? "use the names of docs/body/rig.md: pelvis, neck_1, head, tail_1, humerus_L, ulna_L, manus_L, femur_L, tibiotarsus_L, tarsometatarsus_L, toes_L, and the same with _R" : "use the names of docs/body/rig.md: pelvis, spine_1, chest, neck_1, head, clavicle_L, upper_arm_L, forearm_L, hand_L, thigh_L, shin_L, foot_L, toes_L, and the same with _R", "the bone names are not recognised (%d of %d were); animations made for other characters will not fit", R->known, S->njoint);
    else if (nm) bck_add(C, limb ? BF_ERROR : BF_WARN, "rig.missing", NULL, "add the missing bones, or rename them if they exist under another name (names in docs/body/rig.md)", "bones not found: %s", miss);
    int nounk = 0; char unk[200] = ""; for (int i = 0; i < S->nn; i++) if (S->nd[i].joint && S->nd[i].role == BCR_NONE) { if (nounk++ < 4) snprintf(unk + strlen(unk), sizeof unk - strlen(unk), "%s%.40s", unk[0] ? ", " : "", S->nd[i].name[0] ? S->nd[i].name : "(no name)"); }
    if (nounk && R->known * 2 >= S->njoint) bck_add(C, BF_NOTE, "rig.unknown", NULL, "nothing to do if they are extra bones (cloth, hair, props)", "%d bone name(s) with no known meaning: %s", nounk, unk);
    static const int up[][2] = { { BCR_FARM, BCR_UARM }, { BCR_HAND, BCR_FARM }, { BCR_SHIN, BCR_THIGH }, { BCR_FOOT, BCR_SHIN }, { BCR_TOE, BCR_FOOT }, { BCR_UARM, BCR_SPINE }, { BCR_THIGH, BCR_HIPS }, { BCR_HEAD, BCR_SPINE } };
    for (size_t k = 0; k < sizeof up / sizeof *up; k++) for (int s = 0; s < 2; s++) {
        const int c = bck_J(C, up[k][0], s), p = bck_J(C, up[k][1], up[k][1] >= BCR_CLAV ? s : 0); if (c < 0 || p < 0 || bck_under(C, c, p)) continue;
        bck_add(C, BF_ERROR, "rig.hierarchy", S->nd[c].pos, BFIX("in edit mode set edit_bones[\"%s\"].parent = edit_bones[\"%s\"]", S->nd[c].name, S->nd[p].name), "the bone %s (%s) does not hang from the %s: it will not follow it", S->nd[c].name, bck_bone_txt(C, c, a, sizeof a), bck_bone_txt(C, p, b, sizeof b));
    }
    int dup = 0; char dn[96] = ""; for (int i = 0; i < S->nn; i++) if (S->nd[i].joint) for (int k = i + 1; k < S->nn; k++) if (S->nd[k].joint && !strcmp(S->nd[i].name, S->nd[k].name)) { if (!dup++) snprintf(dn, sizeof dn, "%s", S->nd[i].name); }
    if (dup) bck_add(C, BF_ERROR, "rig.duplicate", NULL, "give every bone its own name", "%d bone name(s) repeated, for example \"%s\"", dup, dn);
    for (int r = BCR_CLAV; r <= BCR_FOOT; r++) { const int l = bck_J(C, r, 0), q = bck_J(C, r, 1); if (l < 0 || q < 0 || r == BCR_HAND) continue;
        const double x = bck_dist(S->nd[l].pos, S->nd[l].tail), y = bck_dist(S->nd[q].pos, S->nd[q].tail), d = fabs(x - y); if (d > 0.03 * fmax(x, y) && d > 0.004 * C->H) bck_add(C, d > 0.1 * fmax(x, y) ? BF_ERROR : BF_WARN, "rig.asymmetry", S->nd[x > y ? q : l].pos, "copy the good side: select it in edit mode and run bpy.ops.armature.symmetrize()", "the left %s bone is %.1f cm and the right one is %.1f cm", bck_role_name(R->sp, r), x * 100, y * 100); }
    for (int r = BCR_UARM; r <= BCR_FOOT; r++) for (int s = 0; s < 2; s++) { const int j = bck_J(C, r, s); if (j < 0) continue;     /* junta fora do volume */
        const double d = bck_near(&C->T, S->nd[j].pos, C->H, C->solid, NULL); if (d > 0.012 * C->H && bck_inside(C, S->nd[j].pos, C->solid) < 3) bck_add(C, d > 0.05 * C->H ? BF_ERROR : BF_WARN, "rig.outside", S->nd[j].pos, "move the joint to the centre of the limb in edit mode, before binding the skin", "the joint of the %s (%s) is outside the mesh, %.1f cm from it", bck_bone_txt(C, j, a, sizeof a), S->nd[j].name, d * 100); }
    /* sentido em que as juntas dobram, no plano y-z: o meio da perna para a frente (z) ou para tras da linha entre as pontas */
    static const struct { int a, b, c; int dir[3]; const char *nm; } bend[] = {      /* pessoa, quadrupede, ave: 1 = para a frente, -1 = para tras */
        { BCR_THIGH, BCR_SHIN, BCR_FOOT, { 1, 1, 1 }, "knee" }, { BCR_UARM, BCR_FARM, BCR_HAND, { -1, -1, 0 }, "elbow" }, { BCR_SHIN, BCR_FOOT, BCR_TOE, { 0, -1, -1 }, "hock (ankle)" } };
    for (int k = 0; k < 3; k++) for (int s = 0; s < 2; s++) {
        const double *A = bck_P(C, bend[k].a, s), *B = bck_P(C, bend[k].b, s), *D = bck_P(C, bend[k].c, s); const int want = bend[k].dir[R->sp == BS_HUMAN ? 0 : R->quad ? 1 : 2]; if (!A || !B || !D || !want) continue;
        const double L = bck_dist(A, B) + bck_dist(B, D); if (L < 1e-9 || fabs(A[1] - D[1]) < 0.3 * L) continue;
        const double t = (A[1] - B[1]) / (A[1] - D[1]), off = (B[2] - (A[2] + t * (D[2] - A[2]))) / L;
        if (off * want < -0.03) bck_add(C, BF_ERROR, "rig.bend", B, BFIX("move the %s joint %s by about %.1f cm; a small bend in the right direction also makes IK choose the right side", bend[k].nm, want > 0 ? "forward (-Y in Blender)" : "backward (+Y in Blender)", (fabs(off) + 0.02) * L * 100), "the %s %s bends the wrong way", s ? "right" : "left", bend[k].nm);
    }
    if (S->posed) bck_add(C, BF_NOTE, "rig.posed", NULL, "save the file in the rest pose if it will receive other animations", "the file is saved in a pose different from the bind pose; the pose shown is the one checked");
}

/* ---------- proporcoes ---------- */
typedef struct { int sp; const char *key, *what; double c, lo, hi; const char *src; } BckProp;       /* c: valor da fonte; lo, hi: faixa aceita (docs/body/check.md) */
static const BckProp bck_props[] = {
    { BS_HUMAN, "head", "head (chin to top)", .130, .112, .155, "D&C" }, { BS_HUMAN, "shoulders", "shoulder width (joint to joint)", .230, .165, .270, "ANSUR" },
    { BS_HUMAN, "upper_arm", "upper arm", .191, .135, .215, "ANSUR" }, { BS_HUMAN, "forearm", "forearm", .150, .125, .178, "ANSUR" }, { BS_HUMAN, "hand", "hand", .110, .088, .130, "ANSUR" },
    { BS_HUMAN, "thigh", "thigh", .238, .205, .285, "ANSUR" }, { BS_HUMAN, "shin", "shin", .236, .205, .275, "ANSUR" }, { BS_HUMAN, "foot", "foot (with shoe)", .153, .130, .195, "ANSUR" },
    { BS_HUMAN, "hip_height", "hip joint height", .515, .465, .570, "ANSUR" }, { BS_HUMAN, "shoulder_height", "shoulder joint height", .820, .765, .860, "ANSUR" },
    { BS_HORSE, "body", "body length", 1.02, .90, 1.15, "TP,CR" }, { BS_HORSE, "head", "head length", .39, .32, .47, "TP" }, { BS_HORSE, "chest", "chest depth", .46, .38, .54, "TP,CR" },
    { BS_HORSE, "upper_arm", "humerus", .19, .14, .25, "TP,CR" }, { BS_HORSE, "forearm", "radius", .245, .19, .30, "TP,CR" }, { BS_HORSE, "thigh", "femur", .235, .18, .32, "TP,CR" }, { BS_HORSE, "shin", "tibia", .32, .25, .39, "TP,CR" }, { BS_HORSE, "hock", "metatarsus", .195, .145, .26, "TP,CR" },
    { BS_CAT, "upper_arm", "humerus", .387, .30, .48, "CAT" }, { BS_CAT, "forearm", "radius", .375, .29, .47, "CAT" }, { BS_CAT, "thigh", "femur", .416, .32, .52, "CAT" }, { BS_CAT, "shin", "tibia", .438, .34, .54, "CAT" },
    { BS_DOG, "body", "body length", 1.11, .92, 1.35, "FCI" }, { BS_DOG, "head", "head length", .36, .28, .48, "FCI" }, { BS_DOG, "chest", "chest depth", .50, .38, .60, "FCI" },
    { BS_DOG, "upper_arm", "humerus", .305, .23, .38, "HAR" }, { BS_DOG, "forearm", "radius", .304, .23, .38, "HAR" }, { BS_DOG, "thigh", "femur", .325, .24, .41, "HAR" }, { BS_DOG, "shin", "tibia", .337, .25, .42, "HAR" },
    { BS_BIRD, "leg_thigh", "femur, part of the leg", .303, .18, .40, "PIG" }, { BS_BIRD, "leg_shin", "tibiotarsus, part of the leg", .451, .36, .56, "PIG" }, { BS_BIRD, "leg_hock", "tarsus, part of the leg", .246, .14, .42, "PIG" },
    { BS_BIRD, "wing_fore", "ulna, against the humerus", 1.21, .85, 1.55, "PIG" },
};
static void bck_prop(Bck *C, const char *key, double val, double unit, int bone, const char *side) {
    char fx[420]; for (size_t i = 0; i < sizeof bck_props / sizeof *bck_props; i++) {
        const BckProp *p = &bck_props[i]; if (p->sp != C->R.sp || strcmp(p->key, key)) continue;
        const double v = val / unit; if (v >= p->lo && v <= p->hi) return;
        const char *u = C->R.sp == BS_HUMAN ? "of the height" : C->R.sp == BS_BIRD ? (key[0] == 'w' ? "of the humerus" : "of the leg") : "of the height at the withers";
        bck_add(C, C->stylized ? BF_NOTE : v < p->lo * 0.8 || v > p->hi * 1.2 ? BF_ERROR : BF_WARN, "prop.size", bone >= 0 ? C->S.nd[bone].pos : NULL,
                strstr(key, "height") ? BFIX("the joint should be near %.2f m from the ground: correct the length of the legs or of the trunk", p->c * unit) : BFIX("scale it by %.2f, to about %.1f cm; scale the bone and the mesh around it together", p->c / v, p->c * unit * 100),
                "%s%s too %s: %.1f%% %s; expected %.1f%% to %.1f%% (reference %.1f%%, %s)", side, p->what, v < p->lo ? "small" : "large", v * 100, u, p->lo * 100, p->hi * 100, p->c * 100, p->src);
        return;
    }
}
static double bck_reach(const Bck *C, int side, int r1, int r2, const double *from) {     /* distancia do osso ao vertice mais longe que ele move; de luva, a pele nao tem dedos e a medida e a da luva */
    double d = 0; int bare = 0; for (int i = 0; i < C->S.nm && !bare; i++) if (C->body[i]) for (int v = 0; v < C->S.m[i].nv && !bare; v++) { const int b = bck_vbone(C, &C->S.m[i], v); bare = b >= 0 && C->S.nd[b].side == side && C->S.nd[b].role == r2; }
    for (int i = 0; i < C->S.nm; i++) if (bare ? C->body[i] : C->solid[i]) { const BckMesh *m = &C->S.m[i]; for (int v = 0; v < m->nv; v++) { const int b = bck_vbone(C, m, v); if (b < 0 || C->S.nd[b].side != side || (C->S.nd[b].role != r1 && C->S.nd[b].role != r2)) continue; const double p[3] = { m->p[v * 3], m->p[v * 3 + 1], m->p[v * 3 + 2] }, x = bck_dist(p, from); if (x > d) d = x; } }
    return d;
}
static double bck_head(const Bck *C) {      /* pessoa: do queixo ao topo; o queixo e onde o perfil da frente recua para o pescoco */
    enum { NB = 80 }; double z[NB]; for (int i = 0; i < NB; i++) z[i] = -1e30;
    const double top = C->floor + C->H, st = 0.005 * C->H, *hd = bck_P(C, BCR_HEAD, 0), cx = hd ? hd[0] : 0;
    for (int i = 0; i < C->S.nm; i++) if (C->body[i]) for (int t = 0; t < C->S.m[i].nt; t++) { double v[3][3]; bck_tri(&C->S.m[i], t, v); for (int k = 0; k < 3; k++) for (int q = 0; q < 4; q++) { double p[3]; for (int c = 0; c < 3; c++) p[c] = v[k][c] + (v[(k + 1) % 3][c] - v[k][c]) * q / 4; if (fabs(p[0] - cx) > 0.02 * C->H) continue; const int b = (int)floor((top - p[1]) / st); if (b >= 0 && b < NB && p[2] > z[b]) z[b] = p[2]; } }
    double face = -1e30, neck = 1e30; int fi = 0; for (int i = 8; i < 28; i++) if (z[i] > face) { face = z[i]; fi = i; }
    int ni = fi; for (int i = fi; i < NB; i++) if (z[i] > -1e29 && z[i] < neck) { neck = z[i]; ni = i; } else if (z[i] > neck + 0.02 * C->H) break;
    if (face < -1e29 || neck > 1e29 || face - neck < 0.012 * C->H) return 0;
    int c = fi; for (int i = fi; i <= ni; i++) if (z[i] > neck + 0.5 * (face - neck)) c = i;
    return (c + 1) * st;
}
static void bck_proportions(Bck *C) {
    const BckScene *S = &C->S; const BckRig *R = &C->R; const double H = C->H; double seg[5][2] = { { 0 } }; const int nf0 = C->nf;
    if (R->sp == BS_HUMAN && C->nbody) { const double h = bck_head(C); if (h > 0) bck_prop(C, "head", h, H, bck_J(C, BCR_HEAD, 0), ""); }
    if (S->njoint < 8) return;
    static const int ch[5][2] = { { BCR_UARM, BCR_FARM }, { BCR_FARM, BCR_HAND }, { BCR_THIGH, BCR_SHIN }, { BCR_SHIN, BCR_FOOT }, { BCR_FOOT, BCR_TOE } }; static const char *const key[5] = { "upper_arm", "forearm", "thigh", "shin", "hock" };
    for (int k = 0; k < 5; k++) for (int s = 0; s < 2; s++) { const double *a = bck_P(C, ch[k][0], s), *b = bck_P(C, ch[k][1], s); if (a && b) seg[k][s] = bck_dist(a, b); }
    double unit = H;
    if (R->quad) {                      /* cernelha: o topo do tronco em cima do cotovelo; comprimento: do peito a nadega; so vertices do tronco e das raizes das pernas */
        const double *el = bck_P(C, BCR_FARM, 0); if (!el) return; double w = -1e30, z0 = 1e30, z1 = -1e30, low = 1e30, hz0 = 1e30, hz1 = -1e30, hy0 = 1e30, hy1 = -1e30;
        for (int i = 0; i < S->nm; i++) if (C->body[i]) for (int v = 0; v < S->m[i].nv; v++) { const float *p = S->m[i].p + v * 3; const int b = bck_vbone(C, &S->m[i], v), r = b < 0 ? 0 : S->nd[b].role;
            if (r == BCR_HEAD || r == BCR_FACE) { if (p[2] < hz0) hz0 = p[2]; if (p[2] > hz1) hz1 = p[2]; if (p[1] < hy0) hy0 = p[1]; if (p[1] > hy1) hy1 = p[1]; }
            if (r != BCR_SPINE && r != BCR_HIPS && r != BCR_CLAV && r != BCR_UARM && r != BCR_THIGH) continue;
            if (p[2] < z0) z0 = p[2];
            if (p[2] > z1) z1 = p[2];
            if (fabs(p[2] - el[2]) < 0.05 * H) { if (p[1] > w) w = p[1]; if (r == BCR_SPINE && p[1] < low) low = p[1]; } }
        if (w < -1e29) return;
        C->W = unit = w - C->floor;
        static const double lim[BS_N][2] = { { 0 }, { .14, .95 }, { .19, .34 }, { .70, 1.90 }, { 0 } };
        if (unit < lim[R->sp][0] || unit > lim[R->sp][1]) bck_add(C, BF_WARN, "scale.withers", NULL, "scale the whole character, then apply the scale", "the height at the withers is %.2f m; expected %.2f to %.2f m for a %s", unit, lim[R->sp][0], lim[R->sp][1], bck_species[R->sp]);
        bck_prop(C, "body", z1 - z0, unit, bck_J(C, BCR_HIPS, 0), ""); if (low < 1e29) bck_prop(C, "chest", w - low, unit, bck_J(C, BCR_SPINE, 0), "");
        if (hz1 > hz0) bck_prop(C, "head", hypot(hz1 - hz0, 0.5 * (hy1 - hy0)), unit, bck_J(C, BCR_HEAD, 0), "");
    }
    if (R->sp == BS_BIRD) for (int s = 0; s < 2; s++) { const double L = seg[2][s] + seg[3][s] + seg[4][s]; const char *sd = s ? "right " : "left ";
        if (seg[2][s] > 0 && seg[3][s] > 0 && seg[4][s] > 0) { bck_prop(C, "leg_thigh", seg[2][s], L, bck_J(C, BCR_THIGH, s), sd); bck_prop(C, "leg_shin", seg[3][s], L, bck_J(C, BCR_SHIN, s), sd); bck_prop(C, "leg_hock", seg[4][s], L, bck_J(C, BCR_FOOT, s), sd); }
        if (seg[0][s] > 0 && seg[1][s] > 0) bck_prop(C, "wing_fore", seg[1][s], seg[0][s], bck_J(C, BCR_FARM, s), sd); }
    else for (int k = 0; k < 5; k++) { const double a = seg[k][0], b = seg[k][1]; const int one = a > 0 && b > 0 && fabs(a - b) < 0.03 * a;      /* lados iguais: uma linha so */
        for (int s = 0; s < (one ? 1 : 2); s++) if (seg[k][s] > 0) bck_prop(C, key[k], seg[k][s], unit, bck_J(C, ch[k][0], s), one ? "" : s ? "right " : "left "); }
    if (R->sp == BS_HUMAN) {
        for (int s = 0; s < 2; s++) { const double *h = bck_P(C, BCR_HAND, s), *f = bck_P(C, BCR_FOOT, s); const char *sd = s ? "right " : "left ";
            if (h) { const double x = bck_reach(C, s ? -1 : 1, BCR_HAND, BCR_FINGER, h); if (x > 0) bck_prop(C, "hand", x, H, bck_J(C, BCR_HAND, s), sd); }
            if (f) { double z0 = 1e30, z1 = -1e30; for (int i = 0; i < S->nm; i++) if (C->solid[i]) for (int v = 0; v < S->m[i].nv; v++) { const float *p = S->m[i].p + v * 3; if (p[1] > C->floor + 0.04 * H) continue; const int b = bck_vbone(C, &S->m[i], v); if (b < 0 || S->nd[b].side != (s ? -1 : 1) || (S->nd[b].role != BCR_FOOT && S->nd[b].role != BCR_TOE)) continue; if (p[2] < z0) z0 = p[2]; if (p[2] > z1) z1 = p[2]; } if (z1 > z0) bck_prop(C, "foot", z1 - z0, H, bck_J(C, BCR_FOOT, s), sd); } }
        const double *t = bck_P(C, BCR_THIGH, 0), *f = bck_P(C, BCR_FOOT, 0), *l = bck_P(C, BCR_UARM, 0), *r = bck_P(C, BCR_UARM, 1);
        if (t && f && t[1] - f[1] > 0.95 * (seg[2][0] + seg[3][0])) { bck_prop(C, "hip_height", t[1] - C->floor, H, bck_J(C, BCR_THIGH, 0), ""); if (l) bck_prop(C, "shoulder_height", l[1] - C->floor, H, bck_J(C, BCR_UARM, 0), ""); }     /* so de pe */
        if (l && r) bck_prop(C, "shoulders", bck_dist(l, r), H, bck_J(C, BCR_UARM, 0), "");
    }
    if (C->nf - nf0 >= 3 && !C->stylized) bck_add(C, BF_NOTE, "prop.style", NULL, "run again with --stylized to turn the proportion lines into notes", "%d proportions are outside the range of a real %s: if it is a cartoon or a creature on purpose, that is expected", C->nf - nf0, bck_species[R->sp]);
}

/* ---------- pesos ---------- */
static void bck_skin(Bck *C) {
    BckScene *S = &C->S; char fx[420], nm[64], n2[64]; if (!S->njoint) return;
    for (int i = 0; i < S->nm; i++) {
        BckMesh *m = &S->m[i];
        if (!m->skinned) { int on = 0; for (int q = m->node; q >= 0; q = S->nd[q].parent) on |= S->nd[q].joint; if (!on) bck_add(C, BF_ERROR, "skin.none", NULL, "parent it to the armature (Armature modifier plus weights), or to one bone if it is rigid (hat, weapon)", "\"%s\" is not attached to the skeleton: it stays behind when the character moves", m->name); continue; }
        if (m->bad_joint) bck_add(C, BF_ERROR, "skin.joint", NULL, "export again; the vertex groups do not match the bones", "\"%s\": %ld influences point to bones that do not exist", m->name, m->bad_joint);
        if (m->w_zero) { double p[3] = { 0 }; int k = 0; while (k < m->nv - 1 && bck_dom(m, k) >= 0) k++; for (int c = 0; c < 3; c++) p[c] = m->p[k * 3 + c]; bck_add(C, BF_ERROR, "skin.zero", p, "assign them: copy the weights from the body (Data Transfer), then object.vertex_group_normalize_all", "\"%s\": %ld of %d vertices have no weight: they will not follow any bone", m->name, m->w_zero, m->nv); }
        if (m->w_sum) bck_add(C, BF_WARN, "skin.sum", NULL, "bpy.ops.object.vertex_group_normalize_all(lock_active=False)", "\"%s\": the weights of %ld vertices do not add up to 1", m->name, m->w_sum);
        long far = 0, side = 0; double worst = 0, pf[3] = { 0 }, ps[3] = { 0 }; int bf = -1, bn = -1, bs = -1, bones = 0; int *cnt = xalloc((size_t)S->nn, sizeof(int)); memset(cnt, 0, (size_t)S->nn * sizeof(int));
        for (int v = 0; v < m->nv; v++) {
            const int b = bck_dom(m, v); if (b < 0) continue; if (!cnt[b]++) bones++;
            const int r = S->nd[b].role; if (m->kind == BK_HAIR || r <= BCR_SKIP) continue;
            const double p[3] = { m->p[v * 3], m->p[v * 3 + 1], m->p[v * 3 + 2] }, d = bck_segdist(p, S->nd[b].pos, S->nd[b].tail);
            if (d < 0.04 * C->H) continue;
            if (r >= BCR_CLAV && r <= BCR_FINGER && S->nd[b].side) { const int o = bck_J(C, r == BCR_FINGER ? BCR_HAND : r, S->nd[b].side > 0); if (o >= 0 && bck_segdist(p, S->nd[o].pos, S->nd[o].tail) < 0.5 * d) { if (!side++) { memcpy(ps, p, 24); bs = b; } continue; } }
            double dn; const int n = bck_nearbone(C, p, &dn); if (n >= 0 && d > dn + (r == BCR_HEAD || r == BCR_FACE || r == BCR_HIPS || r == BCR_ROOT || (C->R.sp != BS_HUMAN && (r == BCR_SPINE || r == BCR_CLAV)) ? 0.25 : 0.12) * C->H) { far++; if (d - dn > worst) { worst = d - dn; memcpy(pf, p, 24); bf = b; bn = n; } }
        }
        if (bones == 1 && (m->kind == BK_CLOTH || m->kind == BK_ITEM)) far = side = 0;       /* peca rigida presa de proposito a um osso (arma, mochila) */
        if (side > m->nv / 500 + 2) bck_add(C, BF_ERROR, "skin.side", ps, "delete the wrong vertex group on that side, or bind again with the legs and arms apart", "\"%s\": %ld vertices follow the opposite side: the %s bone moves the other side of the body", m->name, side, bck_bone_txt(C, bs, nm, sizeof nm));
        if (far > m->nv / 200 + 2) bck_add(C, far > m->nv / 20 ? BF_ERROR : BF_WARN, "skin.far", pf, BFIX("remove the influence of \"%s\" there and give it to \"%s\"; or bind again with automatic weights and all transforms applied", S->nd[bf].name, S->nd[bn].name), "\"%s\": %ld vertices follow a distant bone; the worst is moved by the %s but is at the %s", m->name, far, bck_bone_txt(C, bf, nm, sizeof nm), bck_bone_txt(C, bn, n2, sizeof n2));
        if (bones == 1 && m->kind == BK_BODY && C->nbody == 1 && S->njoint > 5) bck_add(C, BF_ERROR, "skin.rigid", NULL, "bind with automatic weights (object.parent_set type='ARMATURE_AUTO')", "\"%s\" follows only one bone: the body will not bend", m->name);
        free(cnt);
        long tear = 0; double pt[3] = { 0 }; int *rep = xalloc((size_t)m->nweld + 1, sizeof(int)); for (int k = 0; k < m->nweld; k++) rep[k] = -1;      /* mesmo lugar, pesos diferentes: abre ao mover */
        for (int v = 0; v < m->nv; v++) { const int w = m->weld[v]; if (rep[w] < 0) { rep[w] = v; continue; } const int u = rep[w]; double df = 0;
            for (int k = 0; k < BCK_K; k++) { const int b = m->j[v * BCK_K + k]; if (b < 0) continue; double o = 0, me = 0; for (int q = 0; q < BCK_K; q++) { if (m->j[u * BCK_K + q] == b) o += m->w[u * BCK_K + q]; if (m->j[v * BCK_K + q] == b) me += m->w[v * BCK_K + q]; } df += fabs(o - me); }
            if (df > 0.1 && !tear++) for (int c = 0; c < 3; c++) pt[c] = m->p[v * 3 + c]; }
        free(rep);
        if (tear > 2) bck_add(C, tear > m->nv / 50 ? BF_ERROR : BF_WARN, "skin.tear", pt, "merge the vertices by distance before binding, or smooth the weights across the seam", "\"%s\": %ld vertices share a place but have different weights: the surface opens there when it moves", m->name, tear);
    }
    char un[300] = ""; int n = 0; for (int r = BCR_UARM; r <= BCR_FOOT; r++) for (int s = 0; s < 2; s++) { const int b = bck_J(C, r, s); if (b < 0) continue; double w = S->nd[b].wsum; for (int i = 0; i < S->nn; i++) if (S->nd[i].joint && i != b && (S->nd[i].role == r || S->nd[i].role <= BCR_SKIP || (r == BCR_HAND && S->nd[i].role == BCR_FINGER)) && bck_under(C, i, b)) w += S->nd[i].wsum;
        for (int i = 0; i < S->nm; i++) if (!S->m[i].skinned) for (int q = S->m[i].node; q >= 0; q = S->nd[q].parent) if (q == b) w += 1;
        if (w < 1e-3) { n++; snprintf(un + strlen(un), sizeof un - strlen(un), "%s%s%s", un[0] ? ", " : "", s ? "right " : "left ", bck_role_name(C->R.sp, r)); } }
    if (n) bck_add(C, BF_ERROR, "skin.unused", NULL, "model the missing part, or bind the mesh to these bones", "no vertex follows these bones: %s (the part is missing or was never bound)", un);
}

/* ---------- malha ---------- */
static void bck_meshes(Bck *C) {
    BckScene *S = &C->S; const double H = C->H; C->topo = xalloc((size_t)S->nm, sizeof *C->topo); char fx[420];
    for (int i = 0; i < S->nm; i++) {
        BckMesh *m = &S->m[i]; BckTopo *o = &C->topo[i]; bck_topo(m, o, 0.0002 * H); const int soft = m->kind == BK_HAIR || m->kind == BK_EYE;
        if (m->bad_num) bck_add(C, BF_ERROR, "mesh.nan", NULL, "find the script step that divides by zero (a zero-length normal or a bone of length 0)", "\"%s\": %ld vertices have invalid numbers (NaN or infinity)", m->name, m->bad_num);
        if (m->bad_index) bck_add(C, BF_ERROR, "mesh.index", NULL, "export again; run mesh.validate() before", "\"%s\": %ld triangles point to vertices that do not exist", m->name, m->bad_index);
        if (o->multi) bck_add(C, soft || o->multi <= 1 + o->edges / 1000 ? BF_NOTE : BF_WARN, "mesh.nonmanifold", o->pmulti, "delete the inner faces (select non manifold, remove the walls inside the volume); join parts with a boolean union or voxel remesh, not only by overlapping them", "\"%s\": %ld edges are shared by three or more faces", m->name, o->multi);
        if (o->wind) bck_add(C, soft || o->wind <= o->edges / 200 + 4 ? BF_NOTE : o->wind > o->edges / 50 ? BF_ERROR : BF_WARN, "mesh.winding", o->pwind, "in edit mode select all and run bpy.ops.mesh.normals_make_consistent(inside=False)", "\"%s\": %ld edges join faces that point to opposite sides", m->name, o->wind);
        if (o->degen > 2 + m->nt / 200) bck_add(C, BF_WARN, "mesh.degenerate", NULL, "bpy.ops.mesh.dissolve_degenerate()", "\"%s\": %ld triangles without area", m->name, o->degen);
        if (o->dup > 2 && !soft) bck_add(C, BF_WARN, "mesh.duplicate", NULL, "merge by distance, then delete the repeated faces: the same surface drawn twice flickers", "\"%s\": %ld repeated triangles", m->name, o->dup);
        if (o->unwelded > 4 && !soft) bck_add(C, m->kind == BK_BODY ? BF_WARN : BF_NOTE, "mesh.unwelded", o->punw, "bpy.ops.mesh.remove_doubles(threshold=0.0005) before binding the skin", "\"%s\": %ld border vertices touch another border without being joined", m->name, o->unwelded);
        long dis = 0, ck = 0; if (m->has_n) for (int t = 0; t < m->nt; t++) { double v[3][3], n[3]; bck_tri(m, t, v); if (bck_cross(v, n) < 1e-9 * H * H) continue; double d = 0; for (int k = 0; k < 3; k++) for (int c = 0; c < 3; c++) d += n[c] * m->n[m->t[t * 3 + k] * 3 + c]; ck++; dis += d < -0.1; }
        if (dis > ck / 50 + 2 && !soft) bck_add(C, BF_WARN, "mesh.normals", NULL, "remove the custom normals (mesh.customdata_custom_splitnormals_clear) and recalculate them", "\"%s\": the stored normals of %.0f%% of the triangles point against the face", m->name, 100.0 * dis / ck);
        if (!m->has_n) bck_add(C, BF_NOTE, "mesh.nonormals", NULL, "export with export_normals=True and shade smooth", "\"%s\" has no normals: it will look faceted", m->name);
    }
    /* lado para fora: do ponto saem raios para os dois lados; se so o de tras chega ao ceu, a face esta virada */
    const size_t nm = (size_t)S->nm; uint8_t *use = xalloc(nm, 1); for (size_t i = 0; i < nm; i++) use[i] = S->m[i].kind != BK_HAIR;
    BckPt *pt; const int np = bck_samples(S, use, 24000, &pt); long *inv = xalloc(nm * 3, sizeof *inv), *vis = inv + nm, *two = vis + nm; double (*pi)[3] = xalloc(nm, sizeof *pi); memset(inv, 0, nm * 3 * sizeof *inv);
    for (int k = 0; k < np; k++) {
        const BckPt *q = &pt[k]; int e[2] = { 0, 0 }; BckHit h; const int ax = fabs(q->n[1]) > 0.9; const double u[3] = { ax, !ax, 0 };
        double a[3] = { q->n[1] * u[2] - q->n[2] * u[1], q->n[2] * u[0] - q->n[0] * u[2], q->n[0] * u[1] - q->n[1] * u[0] }; const double al = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); for (int c = 0; c < 3; c++) a[c] /= al > 0 ? al : 1;
        const double b[3] = { q->n[1] * a[2] - q->n[2] * a[1], q->n[2] * a[0] - q->n[0] * a[2], q->n[0] * a[1] - q->n[1] * a[0] };
        for (int s = 0; s < 2; s++) for (int r = 0; r < 5; r++) { const double x = r ? 0.8 * cos(r * 1.5708) : 0, y = r ? 0.8 * sin(r * 1.5708) : 0, sg = s ? -1 : 1; double d[3]; for (int c = 0; c < 3; c++) d[c] = sg * q->n[c] + x * a[c] + y * b[c]; e[s] += !bck_ray(&C->T, q->p, d, 0.0003 * H, 20 * H, NULL, &h); }
        if (e[0] + e[1] < 2 || abs(e[0] - e[1]) < 2) continue;
        vis[q->m]++; if (e[1] > e[0]) { if (!inv[q->m]++) memcpy(pi[q->m], q->p, 24); two[q->m] += S->m[q->m].two[q->t]; }
    }
    long bi = 0, bv = 0; for (size_t i = 0; i < nm; i++) {
        if (C->body[i]) { bi += inv[i]; bv += vis[i]; }
        const double f = vis[i] ? (double)inv[i] / vis[i] : 0; if (vis[i] < 20 || f < 0.04 || inv[i] < 8) continue;
        const int hid = two[i] > inv[i] / 2; if (hid && f < 0.5) continue;       /* material dos dois lados e so um pedaco: e a barra ou a gola vista por dentro */
        bck_add(C, f > 0.5 ? BF_ERROR : f > 0.12 ? BF_WARN : BF_NOTE, "mesh.inverted", pi[i], BFIX("in edit mode select all of \"%s\" and run bpy.ops.mesh.normals_make_consistent(inside=False)%s", S->m[i].name, f > 0.9 ? "; if it is an open surface, bpy.ops.mesh.flip_normals()" : ""), "\"%s\": %.0f%% of the visible surface is turned inside out%s", S->m[i].name, f * 100, hid ? " (a two-sided material hides it, but the light is wrong)" : " and will be invisible or black in an engine");
    }
    C->inverted = bv ? (double)bi / bv : 0; free(inv); free(pi); free(pt); free(use);
}
