/* ---------- studio/fivem/bones.c: o esqueleto da pessoa do jogo e o caminho do nosso ate ele ----------
 * Nome, numero e ordem dos 128 ossos do ped freemode; ped = 1 nos 98 que o ped comum tem, na mesma ordem. A pele grava a posicao nessa lista,
 * entao a ordem e parte do formato. Convencao dos eixos (tabela publica de deslocamentos do esqueleto): X ao longo do osso, Y para a frente
 * do corpo; na mao, Y para o lado do polegar. A posicao de descanso exata do freemode nao e publica: FK_REST e uma estimativa (--fit a troca).
 * Espaco do ped: origem na bacia, frente +Y, cima +Z, esquerda -X. */
#define FK_N 128
#define FK_SPINE 1000
typedef struct { const char *n; int tag, up, ped; } FkBone;
static const FkBone FK_GTA[FK_N] = {
    {"SKEL_ROOT", 0, -1, 1}, {"SKEL_Pelvis", 11816, 0, 1}, {"SKEL_L_Thigh", 58271, 1, 1}, {"SKEL_L_Calf", 63931, 2, 1}, {"SKEL_L_Foot", 14201, 3, 1}, {"SKEL_L_Toe0", 2108, 4, 1},
    {"IK_L_Foot", 65245, 4, 1}, {"PH_L_Foot", 57717, 4, 1}, {"EO_L_Foot", 64157, 4, 0}, {"EO_L_Toe", 60734, 4, 0}, {"MH_L_CalfBack", 4115, 3, 0}, {"MH_L_Knee", 46078, 3, 1},
    {"SM_L_Skirt", 50201, 2, 0}, {"MH_L_ThighBack", 24589, 2, 0}, {"SKEL_R_Thigh", 51826, 1, 1}, {"SKEL_R_Calf", 36864, 14, 1}, {"SKEL_R_Foot", 52301, 15, 1}, {"SKEL_R_Toe0", 20781, 16, 1},
    {"IK_R_Foot", 35502, 16, 1}, {"PH_R_Foot", 24806, 16, 1}, {"EO_R_Foot", 34414, 16, 0}, {"EO_R_Toe", 62948, 16, 0}, {"MH_R_CalfBack", 45075, 15, 0}, {"MH_R_Knee", 16335, 15, 1},
    {"SM_R_Skirt", 30482, 14, 0}, {"MH_R_ThighBack", 20899, 14, 0}, {"RB_L_ThighRoll", 23639, 1, 1}, {"RB_R_ThighRoll", 6442, 1, 1}, {"SM_M_BackSkirtRoll", 3515, 1, 0},
    {"SM_L_BackSkirtRoll", 16562, 1, 0}, {"SM_R_BackSkirtRoll", 49473, 1, 0}, {"SM_M_FrontSkirtRoll", 52667, 1, 0}, {"SM_L_FrontSkirtRoll", 39785, 1, 0},
    {"SM_R_FrontSkirtRoll", 34545, 1, 0}, {"SKEL_Spine_Root", 57597, 0, 1}, {"SKEL_Spine0", 23553, 34, 1}, {"SKEL_Spine1", 24816, 35, 1}, {"SKEL_Spine2", 24817, 36, 1},
    {"SKEL_Spine3", 24818, 37, 1}, {"SKEL_L_Clavicle", 64729, 38, 1}, {"SKEL_L_UpperArm", 45509, 39, 1}, {"SKEL_L_Forearm", 61163, 40, 1}, {"SKEL_L_Hand", 18905, 41, 1},
    {"SKEL_L_Finger00", 26610, 42, 1}, {"SKEL_L_Finger01", 4089, 43, 1}, {"SKEL_L_Finger02", 4090, 44, 1}, {"MH_L_Finger00", 35939, 42, 0}, {"MH_L_FingerBulge00", 24504, 42, 0},
    {"SKEL_L_Finger10", 26611, 42, 1}, {"SKEL_L_Finger11", 4169, 48, 1}, {"SKEL_L_Finger12", 4170, 49, 1}, {"MH_L_Finger10", 35923, 42, 0}, {"SKEL_L_Finger20", 26612, 42, 1},
    {"SKEL_L_Finger21", 4185, 52, 1}, {"SKEL_L_Finger22", 4186, 53, 1}, {"SKEL_L_Finger30", 26613, 42, 1}, {"SKEL_L_Finger31", 4137, 55, 1}, {"SKEL_L_Finger32", 4138, 56, 1},
    {"SKEL_L_Finger40", 26614, 42, 1}, {"SKEL_L_Finger41", 4153, 58, 1}, {"SKEL_L_Finger42", 4154, 59, 1}, {"PH_L_Hand", 60309, 42, 1}, {"IK_L_Hand", 36029, 42, 1},
    {"MH_L_FingerTop00", 41540, 42, 0}, {"MH_L_HandSide", 51082, 42, 0}, {"RB_L_ForeArmRoll", 61007, 41, 1}, {"RB_L_ArmRoll", 5232, 40, 1}, {"MH_L_Elbow", 22711, 40, 1},
    {"SKEL_R_Clavicle", 10706, 38, 1}, {"SKEL_R_UpperArm", 40269, 68, 1}, {"SKEL_R_Forearm", 28252, 69, 1}, {"SKEL_R_Hand", 57005, 70, 1}, {"SKEL_R_Finger00", 58866, 71, 1},
    {"SKEL_R_Finger01", 64016, 72, 1}, {"SKEL_R_Finger02", 64017, 73, 1}, {"MH_R_Finger00", 11363, 71, 0}, {"MH_R_FingerBulge00", 27064, 71, 0}, {"SKEL_R_Finger10", 58867, 71, 1},
    {"SKEL_R_Finger11", 64096, 77, 1}, {"SKEL_R_Finger12", 64097, 78, 1}, {"MH_R_Finger10", 11347, 71, 0}, {"SKEL_R_Finger20", 58868, 71, 1}, {"SKEL_R_Finger21", 64112, 81, 1},
    {"SKEL_R_Finger22", 64113, 82, 1}, {"SKEL_R_Finger30", 58869, 71, 1}, {"SKEL_R_Finger31", 64064, 84, 1}, {"SKEL_R_Finger32", 64065, 85, 1}, {"SKEL_R_Finger40", 58870, 71, 1},
    {"SKEL_R_Finger41", 64080, 87, 1}, {"SKEL_R_Finger42", 64081, 88, 1}, {"PH_R_Hand", 28422, 71, 1}, {"IK_R_Hand", 6286, 71, 1}, {"MH_R_FingerTop00", 61259, 71, 0},
    {"MH_R_HandSide", 26875, 71, 0}, {"RB_R_ForeArmRoll", 43810, 70, 1}, {"RB_R_ArmRoll", 37119, 69, 1}, {"MH_R_Elbow", 2992, 69, 1}, {"SKEL_Neck_1", 39317, 38, 1},
    {"SKEL_Head", 31086, 97, 1}, {"IK_Head", 12844, 98, 1}, {"MH_Hair_Scale", 50788, 98, 0}, {"MH_Hair_Crown", 5749, 98, 0}, {"FACIAL_facialRoot", 65068, 98, 1},
    {"FB_L_Brow_Out", 58331, 102, 1}, {"FB_L_Lid_Upper", 45750, 102, 1}, {"FB_L_Eye", 25260, 102, 1}, {"FB_L_CheekBone", 21550, 102, 1}, {"FB_L_Lip_Corner", 29868, 102, 1},
    {"FB_R_Lid_Upper", 43536, 102, 1}, {"FB_R_Eye", 27474, 102, 1}, {"FB_R_CheekBone", 19336, 102, 1}, {"FB_R_Brow_Out", 1356, 102, 1}, {"FB_R_Lip_Corner", 11174, 102, 1},
    {"FB_Brow_Centre", 37193, 102, 1}, {"FB_UpperLipRoot", 20178, 102, 1}, {"FB_UpperLip", 61839, 114, 1}, {"FB_L_Lip_Top", 20279, 114, 1}, {"FB_R_Lip_Top", 17719, 114, 1},
    {"FB_Jaw", 46240, 102, 1}, {"FB_LowerLipRoot", 17188, 118, 1}, {"FB_LowerLip", 20623, 119, 1}, {"FB_L_Lip_Bot", 47419, 119, 1}, {"FB_R_Lip_Bot", 49979, 119, 1},
    {"FB_Tongue", 47495, 118, 1}, {"RB_Neck_1", 35731, 97, 1}, {"SPR_L_Breast", 64654, 38, 0}, {"SPR_R_Breast", 34911, 38, 0}, {"IK_Root", 56604, 0, 1},
};
static size_t fk_stem(const char *s) { const size_t n = strlen(s); return n > 7 && !strncasecmp(s, "FB_", 3) && s[n - 4] == '_' && isdigit((unsigned char)s[n - 1]) && isdigit((unsigned char)s[n - 2]) && isdigit((unsigned char)s[n - 3]) ? n - 4 : n; }      /* FB_Jaw_000 e FB_Jaw_045 sao o mesmo osso */
static int fk_gta(const char *s) { const size_t n = fk_stem(s); for (int i = 0; i < FK_N; i++) if (strlen(FK_GTA[i].n) == n && !strncasecmp(FK_GTA[i].n, s, n)) return i; return -1; }
static int fk_tag(const char *s) { const int i = fk_gta(s); return i >= 0 ? FK_GTA[i].tag : fv_tag(s); }      /* os numeros da pessoa sao de tabela; os do veiculo saem do nome */
static int fk_side(const char *fmt, int right) { char b[40]; snprintf(b, sizeof b, fmt, right ? 'R' : 'L'); return fk_gta(b); }
/* o osso do jogo para um nome dos nossos esqueletos, UE, VRM, Mixamo ou do proprio jogo; FK_SPINE = algum da coluna; -1 = nao se sabe */
static int fk_role(const char *name) {
    const int g = fk_gta(name); if (g >= 0) return g;
    char s[80], c[80]; size_t n = 0; const char *p = strrchr(name, ':'); p = p ? p + 1 : name; if (!strncasecmp(p, "mixamorig", 9)) { p += 9; while (isdigit((unsigned char)*p) || *p == '_') p++; }
    for (; *p && n + 1 < sizeof s; p++) s[n++] = (char)tolower((unsigned char)*p); s[n] = 0; char *q = s; int side = -1;
    if (!strncmp(q, "def-", 4) || !strncmp(q, "org-", 4)) q += 4; else if (!strncmp(q, "bip", 3)) { q += 3; while (isdigit((unsigned char)*q)) q++; while (*q == '_' || *q == ' ') q++; }
    n = strlen(q); if (n > 2 && strchr("_. -", q[n - 2]) && (q[n - 1] == 'l' || q[n - 1] == 'r')) { side = q[n - 1] == 'r'; q[n - 2] = 0; }
    else if (!strncmp(q, "left", 4)) { side = 0; q += 4; } else if (!strncmp(q, "right", 5)) { side = 1; q += 5; } else if ((q[0] == 'l' || q[0] == 'r') && (q[1] == '_' || q[1] == ' ')) { side = q[0] == 'r'; q += 2; }
    n = 0; for (; *q; q++) if (isalnum((unsigned char)*q)) c[n++] = *q; c[n] = 0; for (size_t i = 0; i < n; i++) if (!strncmp(c + i, "twist", 5)) return -1;
    if (side < 0) {
        if (!strcmp(c, "pelvis") || !strcmp(c, "hips") || !strcmp(c, "hip")) return fk_gta("SKEL_Pelvis"); if (!strcmp(c, "head")) return fk_gta("SKEL_Head"); if (!strncmp(c, "neck", 4)) return fk_gta("SKEL_Neck_1"); if (!strcmp(c, "jaw")) return fk_gta("FB_Jaw");
        return !strncmp(c, "spine", 5) || !strcmp(c, "chest") || !strcmp(c, "upperchest") || !strcmp(c, "torso") ? FK_SPINE : -1;
    }
    static const struct { const char *k, *to; } M[] = {{"clavicle", "SKEL_%c_Clavicle"}, {"shoulder", "SKEL_%c_Clavicle"}, {"collar", "SKEL_%c_Clavicle"}, {"upperarm", "SKEL_%c_UpperArm"}, {"arm", "SKEL_%c_UpperArm"}, {"forearm", "SKEL_%c_Forearm"}, {"lowerarm", "SKEL_%c_Forearm"}, {"hand", "SKEL_%c_Hand"}, {"wrist", "SKEL_%c_Hand"},
        {"thigh", "SKEL_%c_Thigh"}, {"upperleg", "SKEL_%c_Thigh"}, {"upleg", "SKEL_%c_Thigh"}, {"shin", "SKEL_%c_Calf"}, {"calf", "SKEL_%c_Calf"}, {"lowerleg", "SKEL_%c_Calf"}, {"leg", "SKEL_%c_Calf"}, {"foot", "SKEL_%c_Foot"}, {"ankle", "SKEL_%c_Foot"}, {"toe", "SKEL_%c_Toe0"}, {"toes", "SKEL_%c_Toe0"}, {"toebase", "SKEL_%c_Toe0"}, {"ball", "SKEL_%c_Toe0"}, {"eye", "FB_%c_Eye"}};
    for (size_t i = 0; i < sizeof M / sizeof *M; i++) if (!strcmp(M[i].k, c)) return fk_side(M[i].to, side);
    const char *f = !strncmp(c, "hand", 4) ? c + 4 : c; static const char *const F[] = {"thumb", "index", "middle", "ring", "pinky", "little"};
    for (int i = 0; i < 6; i++) if (!strncmp(f, F[i], strlen(F[i]))) {
        const char *t = f + strlen(F[i]); const int k = i == 5 ? 4 : i; int j; if (strstr(t, "metacarpal")) { if (k) return fk_side("SKEL_%c_Hand", side); j = 0; } else if (!strcmp(t, "proximal")) j = !k; else if (!strcmp(t, "intermediate")) j = 1; else if (!strcmp(t, "distal")) j = 2; else { while (*t && !isdigit((unsigned char)*t)) t++; if (!*t) return -1; j = atoi(t) - 1; j = j < 0 ? 0 : j > 2 ? 2 : j; }
        char b[40]; snprintf(b, sizeof b, "SKEL_%c_Finger%d%d", side ? 'R' : 'L', k, j); return fk_gta(b);
    }
    return -1;
}
/* juntas do corpo: posicao de cada uma e se foi dada pelo modelo; w = com os eixos do jogo */
typedef struct { float p[FK_N][3]; uint8_t has[FK_N]; FvXf w[FK_N]; } FkPose;
static const struct { const char *n; float p[3]; } FK_REST[] = {      /* lado esquerdo e meio; o direito e o espelho */
    {"SKEL_Pelvis", {0, 0, 0}}, {"SKEL_L_Thigh", {-.096f, 0, -.074f}}, {"SKEL_L_Calf", {-.1f, 0, -.481f}}, {"SKEL_L_Foot", {-.104f, -.02f, -.893f}}, {"SKEL_L_Toe0", {-.112f, .121f, -.972f}}, {"SKEL_Spine0", {0, 0, .019f}}, {"SKEL_Spine1", {0, .012f, .1f}}, {"SKEL_Spine2", {0, .024f, .178f}}, {"SKEL_Spine3", {0, .032f, .283f}},
    {"SKEL_Neck_1", {0, .02f, .531f}}, {"SKEL_Head", {0, .04f, .642f}}, {"SKEL_L_Clavicle", {-.032f, .04f, .5f}}, {"SKEL_L_UpperArm", {-.212f, .02f, .487f}}, {"SKEL_L_Forearm", {-.406f, .01f, .293f}}, {"SKEL_L_Hand", {-.588f, .03f, .11f}}};
static void fk_lerp(const float *a, const float *b, float t, float *o) { for (int k = 0; k < 3; k++) o[k] = a[k] + (b[k] - a[k]) * t; }
static float fk_len(const float *a, const float *b) { float d[3]; for (int k = 0; k < 3; k++) d[k] = b[k] - a[k]; return sqrtf(f3_dot(d, d)); }
/* eixos de um osso: x = direcao; r = para onde y (ou z, se zref) aponta, tirado o que segue x */
static void fk_axes(FvXf *w, const float *dir, const float *r, int zref) {
    float x[3], y[3]; memcpy(x, dir, 12); if (f3_norm(x) < 1e-6f) { x[0] = x[1] = 0; x[2] = 1; } memcpy(y, r, 12); float d = f3_dot(x, y); for (int k = 0; k < 3; k++) y[k] -= d * x[k];
    if (f3_norm(y) < .05f) { const float up[3] = {0, fabsf(x[2]) > .9f, fabsf(x[2]) <= .9f}; d = f3_dot(x, up); for (int k = 0; k < 3; k++) y[k] = up[k] - d * x[k]; f3_norm(y); }
    memcpy(w->r[0], x, 12); if (zref) { memcpy(w->r[2], y, 12); f3_cross(w->r[2], w->r[0], w->r[1]); } else { memcpy(w->r[1], y, 12); f3_cross(w->r[0], w->r[1], w->r[2]); }
}
/* completa o que o modelo nao tem e poe os eixos. As juntas dadas ja estao no espaco do ped */
static void fk_pose(FkPose *o) {
    static const float FWD[3] = {0, 1, 0}, RIGHT[3] = {1, 0, 0}, UP[3] = {0, 0, 1}, DOWN[3] = {0, 0, -1}; float (*p)[3] = o->p; uint8_t *has = o->has;
    const int pel = fk_gta("SKEL_Pelvis"), sr = fk_gta("SKEL_Spine_Root"), s0 = sr + 1, nk = fk_gta("SKEL_Neck_1"), hd = nk + 1; for (int i = 0; i < FK_N; i++) { o->w[i] = fx_id(); if (!has[i]) memcpy(p[i], p[pel], 12); }
#define FK_SET(I_) memcpy(o->w[I_].t, p[I_], 12)
    const int nb = has[nk]; for (int i = 0, prev = pel; i < 4; i++) { const int b = s0 + i; if (!has[b]) { int j = i + 1; while (j < 4 && !has[s0 + j]) j++; const float *to = j < 4 ? p[s0 + j] : nb ? p[nk] : p[hd]; fk_lerp(p[prev], to, 1.f / (float)(j - i + 1), p[b]); } prev = b; } if (!nb) fk_lerp(p[s0 + 3], p[hd], .65f, p[nk]);
    fk_axes(&o->w[pel], DOWN, FWD, 0); fk_axes(&o->w[sr], UP, FWD, 0); for (int i = 0; i < 4; i++) { float d[3]; const float *to = i < 3 ? p[s0 + i + 1] : p[nk]; for (int k = 0; k < 3; k++) d[k] = to[k] - p[s0 + i][k]; fk_axes(&o->w[s0 + i], d, FWD, 0); }
    { float d[3]; for (int k = 0; k < 3; k++) d[k] = p[hd][k] - p[nk][k]; fk_axes(&o->w[nk], d, FWD, 0); fk_axes(&o->w[hd], UP, FWD, 0); }
    for (int r = 0; r < 2; r++) {
        const float sx = r ? 1 : -1; const int th = fk_side("SKEL_%c_Thigh", r), ca = th + 1, fo = th + 2, to = th + 3, cl = fk_side("SKEL_%c_Clavicle", r), ua = cl + 1, fa = cl + 2, ha = cl + 3; float d[3];
        if (!has[to]) { p[to][0] = p[fo][0]; p[to][1] = p[fo][1] + .14f; p[to][2] = p[fo][2] - .07f; } const int leg[4] = {th, ca, fo, to}; for (int i = 0; i < 3; i++) { for (int k = 0; k < 3; k++) d[k] = p[leg[i + 1]][k] - p[leg[i]][k]; fk_axes(&o->w[leg[i]], d, RIGHT, 1); } fk_axes(&o->w[to], FWD, RIGHT, 1);
        if (!has[cl]) fk_lerp(p[nk], p[ua], .15f, p[cl]); for (int i = cl; i < ha; i++) { for (int k = 0; k < 3; k++) d[k] = p[i + 1][k] - p[i][k]; fk_axes(&o->w[i], d, FWD, 0); }
        /* mao: x para o dedo do meio, y do minimo para o indicador; os dedos que faltam vem da tabela publica, no tamanho do antebraco */
        static const float F[5][5] = {{.026f, .023f, .001f, .056f, .036f}, {.107f, .029f, -.021f, .047f, .024f}, {.106f, .005f, -.023f, .052f, .033f}, {.1f, -.018f, -.013f, .045f, .031f}, {.094f, -.034f, .002f, .038f, .023f}}; char b[40]; int fi[5]; for (int i = 0; i < 5; i++) { snprintf(b, sizeof b, "SKEL_%c_Finger%d0", r ? 'R' : 'L', i); fi[i] = fk_gta(b); }
        float y[3] = {0, 1, 0}; for (int k = 0; k < 3; k++) d[k] = has[fi[2]] ? p[fi[2]][k] - p[ha][k] : o->w[fa].r[0][k]; if (has[fi[1]] && has[fi[4]]) for (int k = 0; k < 3; k++) y[k] = p[fi[1]][k] - p[fi[4]][k]; FK_SET(ha); fk_axes(&o->w[ha], d, y, 0); const float sc = fk_len(p[fa], p[ha]) / .259f;
        for (int i = 0; i < 5; i++) {
            const int g = fi[i]; if (!has[g]) { const float q[3] = {F[i][0] * sc, F[i][1] * sc, F[i][2] * sc * -sx}; fx_ap(&o->w[ha], q, p[g]); } for (int j = 1; j < 3; j++) if (!has[g + j]) { const float l = F[i][2 + j] * sc; float *x = o->w[ha].r[0], v[3]; memcpy(v, x, 12); if (has[g] && j == 2) { for (int k = 0; k < 3; k++) v[k] = p[g + 1][k] - p[g][k]; f3_norm(v); } for (int k = 0; k < 3; k++) p[g + j][k] = p[g + j - 1][k] + v[k] * l; }
            for (int j = 0; j < 2; j++) { for (int k = 0; k < 3; k++) d[k] = p[g + j + 1][k] - p[g + j][k]; fk_axes(&o->w[g + j], d, o->w[ha].r[1], 0); } o->w[g + 2] = o->w[g + 1];
        }
        const int ph = fk_side("PH_%c_Hand", r); const float palm[3] = {.08f * sc, .01f * sc, .025f * sc * -sx}; fx_ap(&o->w[ha], palm, p[ph]); has[ph] = 2; const int fr = fk_side("RB_%c_ForeArmRoll", r), ar = fk_side("RB_%c_ArmRoll", r), el = fk_side("MH_%c_Elbow", r); fk_lerp(p[fa], p[ha], .5f, p[fr]); fk_lerp(p[ua], p[fa], .5f, p[ar]); memcpy(p[el], p[fa], 12); has[fr] = has[ar] = has[el] = 2; const int tr = fk_side("RB_%c_ThighRoll", r); memcpy(p[tr], p[th], 12); has[tr] = 2;
        const int ey = fk_side("FB_%c_Eye", r); if (!has[ey]) { p[ey][0] = p[hd][0] + sx * .032f; p[ey][1] = p[hd][1] + .07f; p[ey][2] = p[hd][2] + .07f; has[ey] = 2; }
    }
#undef FK_SET
    const int jw = fk_gta("FB_Jaw"); if (!has[jw]) { memcpy(p[jw], p[hd], 12); p[jw][1] += .01f; p[jw][2] += .02f; has[jw] = 2; }
    for (int i = 0; i < FK_N; i++) {      /* os auxiliares ficam no pai (os do rosto, na frente dele) e com os eixos dele */
        const char *n = FK_GTA[i].n; const int up = FK_GTA[i].up; if (!strncmp(n, "SKEL_", 5)) { memcpy(o->w[i].t, p[i], 12); continue; } if (has[i] != 1 && has[i] != 2) { memcpy(p[i], p[up], 12); if (!strncmp(n, "FB_", 3) && FK_GTA[up].n[0] == 'F' && FK_GTA[up].n[1] == 'A') { const float l = n[3] == 'L' ? -1 : n[3] == 'R' ? 1 : 0; p[i][0] += .03f * l; p[i][1] += .1f; p[i][2] += strstr(n, "Lip") ? .01f : strstr(n, "Cheek") ? .04f : .09f; } }
        o->w[i] = o->w[up]; memcpy(o->w[i].t, p[i], 12);
    }
}
static void fk_rest(FkPose *o) {      /* o corpo freemode, estimado */
    memset(o, 0, sizeof *o); for (size_t i = 0; i < sizeof FK_REST / sizeof *FK_REST; i++) { const int a = fk_gta(FK_REST[i].n); memcpy(o->p[a], FK_REST[i].p, 12); o->has[a] = 1; if (!strncmp(FK_REST[i].n, "SKEL_L_", 7)) { char b[40]; snprintf(b, sizeof b, "SKEL_R_%s", FK_REST[i].n + 7); const int r = fk_gta(b); memcpy(o->p[r], FK_REST[i].p, 12); o->p[r][0] *= -1; o->has[r] = 1; } }
}
/* o esqueleto do ped comum (98 ossos); at[i] = lugar do osso i da tabela, ou -1 */
static void fk_ped(const FkPose *o, FvSkel *k, int *at) {
    k->b = calloc(FK_N, sizeof *k->b); k->n = 0; if (!k->b) abort();
    for (int i = 0; i < FK_N; i++) { at[i] = -1; if (!FK_GTA[i].ped) continue; FvBone *b = &k->b[at[i] = k->n++]; snprintf(b->name, sizeof b->name, "%s%s", FK_GTA[i].n, !strncmp(FK_GTA[i].n, "FB_", 3) ? "_000" : ""); b->parent = i ? at[FK_GTA[i].up] : -1; b->tag = FK_GTA[i].tag; b->flags = i < 2 ? 0x77 : 7; b->w = o->w[i]; if (i) { b->l = fx_rel(&b->w, &k->b[b->parent].w); k->b[b->parent].flags |= 0x1000; } else b->l = b->w; }
}
