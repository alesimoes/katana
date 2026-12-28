/* ---------- body/check_rig.c: descobre o que cada osso e, pelo nome (ingles e portugues) e pela hierarquia ---------- */
enum { BS_HUMAN = 0, BS_DOG, BS_CAT, BS_HORSE, BS_BIRD, BS_N };
static const char *const bck_species[BS_N] = { "human", "dog", "cat", "horse", "bird" };
static const char *bck_role_name(int sp, int r) {
    static const char *const h[BCR_N] = { "?", "?", "hips", "spine", "neck", "head", "clavicle", "upper arm", "forearm", "hand", "thigh", "shin", "foot", "toes", "finger", "tail", "face", "root" };
    static const char *const q[BCR_N] = { "?", "?", "hips", "spine", "neck", "head", "shoulder blade", "front upper leg", "front lower leg", "front paw", "hind thigh", "hind shin", "hind cannon", "hind paw", "digit", "tail", "face", "root" };
    static const char *const b[BCR_N] = { "?", "?", "hips", "spine", "neck", "head", "shoulder", "wing humerus", "wing forearm", "wing hand", "thigh (femur)", "shin (tibiotarsus)", "tarsus", "toes", "digit", "tail", "face", "root" };
    return (sp == BS_HUMAN ? h : sp == BS_BIRD ? b : q)[r];
}
static void bck_role(BckNode *b) {
    char w[12][32], j[256] = ""; const int n = bck_words(b->name, w); b->side = 0; b->role = BCR_NONE;
    for (int i = 0; i < n; i++) {
        if (bck_has("|l|left|esq|esquerdo|esquerda|", w[i]) && (!strcmp(w[i], "l") || strlen(w[i]) > 2)) { b->side = 1; continue; }
        if (bck_has("|r|right|dir|direito|direita|", w[i]) && (!strcmp(w[i], "r") || strlen(w[i]) > 2)) { b->side = -1; continue; }
        if (bck_has("|mixamorig|def|org|bip|jnt|bone|osso|joint|c|j|valvebiped|", w[i]) && strlen(w[i]) != 2) continue;
        if (w[i][0] >= '0' && w[i][0] <= '9') continue;
        strcat(j, w[i]);
    }
    if (b->given) { b->role = b->given; return; }
    if (!j[0]) return;
    const int front = bck_has(j, "front|foreleg|diant|frente") || bck_is(w, n, "fore");
    int r = BCR_NONE;
    #define H(x) bck_has(j, x)
    if (H("twist|roll|pole|ctrl|control|target|handslot|helper|socket|headtop|tipend|nub|corrective") || bck_is(w, n, "ik|end|leaf|slot|mch|fk")) r = BCR_SKIP;
    else if (H("thumb|index|middle|ring|pinky|little|finger|dedo|polegar|indicador|anelar|minimo") && !H("spring|string|spine|coluna")) r = H("toe|pe") && !H("thumb|index|middle|ring|pinky") ? BCR_TOE : BCR_FINGER;
    else if (H("eye|olho|jaw|queixo|mandib|tongue|lingua|brow|lip|teeth|nose|nariz|beak|bico|ear|orelha|cheek") && !H("forearm|heart|rear")) r = BCR_FACE;
    else if (H("tail|cauda|rabo")) r = BCR_TAIL;
    else if (H("tibiotars")) r = BCR_SHIN;
    else if (H("hindpaw|hindhoof|hindpastern|hallux")) r = BCR_TOE;
    else if (H("frontfoot|frontpaw|fronthoof|forepaw|forehoof|forepastern|patadiant|cascodiant|metacarp|carpo|manus")) r = BCR_HAND;
    else if (front && H("upper|coxa|super")) r = BCR_UARM;
    else if (front && H("lower|infer|canela|fore")  && !H("foreleg")) r = BCR_FARM;
    else if (H("thigh|upleg|upperleg|legupper|coxa|femur")) r = BCR_THIGH;
    else if (H("forearm|lowerarm|armlower|antebra|elbow|cotovelo|radius|ulna")) r = BCR_FARM;
    else if (H("clavic|shoulder|ombro|scapula|escapula")) r = BCR_CLAV;
    else if (H("hand|wrist|punho|pulso") || bck_is(w, n, "mao")) r = BCR_HAND;
    else if (H("wing") || bck_is(w, n, "asa")) r = H("tip|hand|ponta") ? BCR_HAND : H("lower|fore|mid") ? BCR_FARM : BCR_UARM;
    else if (H("upperarm|armupper|humerus|umero|braco") || bck_is(w, n, "arm")) r = BCR_UARM;
    else if (H("toe|toebase") || bck_is(w, n, "ball")) r = BCR_TOE;
    else if (H("foot|ankle|tornozelo|hock|jarrete|tarsus|tarso|metatars|hoof|casco|paw") || bck_is(w, n, "pe")) r = BCR_FOOT;
    else if (H("shin|calf|lowerleg|leglower|canela|panturr|tibia|knee|joelho")) r = BCR_SHIN;
    else if (bck_is(w, n, "leg|perna") ) r = front ? BCR_UARM : BCR_SHIN;       /* o "Leg" do Mixamo e a canela; bck_rig acerta se nao houver coxa */
    else if (H("neck|pescoco")) r = BCR_NECK;
    else if (H("head|cabeca|skull|cranio")) r = BCR_HEAD;
    else if (H("hips|pelvis|quadril|bacia") || bck_is(w, n, "hip")) r = BCR_HIPS;
    else if (H("spine|chest|coluna|peito|torso|tronco|abdom|ribcage|costela|back|waist|cintura")) r = BCR_SPINE;
    else if (bck_is(w, n, "root|raiz|armature")) r = BCR_ROOT;
    #undef H
    b->role = r;
}
typedef struct { int b[BCR_N][2]; int sp, quad, side_names_ok, known; } BckRig;      /* osso principal de cada papel; [0] esquerda ou meio, [1] direita; -1 = nao ha */
static int bck_child_role(const BckScene *S, int b, int r) { for (int i = 0; i < S->nn; i++) if (S->nd[i].role == r) for (int q = S->nd[i].parent; q >= 0; q = S->nd[q].parent) if (q == b) return i; return -1; }
static void bck_pick(BckScene *S, BckRig *R) {
    for (int r = 0; r < BCR_N; r++) R->b[r][0] = R->b[r][1] = -1;
    for (int i = 0; i < S->nn; i++) if (S->nd[i].joint) {
        const int r = S->nd[i].role, s = S->nd[i].side < 0;
        if (r > BCR_SKIP && (R->b[r][s] < 0 || S->nd[i].depth < S->nd[R->b[r][s]].depth)) R->b[r][s] = i;
    }
}
static void bck_rig(BckScene *S, BckRig *R, int want, const char *path) {
    memset(R, 0, sizeof *R); char all[4096]; size_t l = (size_t)snprintf(all, sizeof all, "%s", strrchr(path, '/') ? strrchr(path, '/') + 1 : path); int wing = 0;
    for (int i = 0; i < S->nn; i++) {
        BckNode *b = &S->nd[i]; if (!b->joint) { if (l + strlen(b->name) + 2 < sizeof all) l += (size_t)snprintf(all + l, sizeof all - l, " %s", b->name); continue; }
        char w[12][32]; const int n = bck_words(b->name, w); wing |= bck_is(w, n, "wing|asa");
        bck_role(b);
    }
    bck_pick(S, R);
    for (int s = 0; s < 2; s++) {
        /* "Leg" sem coxa: o primeiro da cadeia e a coxa, o segundo a canela; o mesmo para "Arm" e asa repetidos */
        const int pairs[2][2] = { { BCR_SHIN, BCR_THIGH }, { BCR_UARM, BCR_UARM } };
        for (int k = 0; k < 2; k++) {
            const int have = pairs[k][0], top = pairs[k][1], low = k ? BCR_FARM : BCR_SHIN, a = R->b[have][s];
            if (a < 0 || (k ? R->b[low][s] : R->b[top][s]) >= 0) continue;
            S->nd[a].role = top; int c = bck_child_role(S, a, have);
            for (int i = 0; i < S->nn; i++) if (i != a && S->nd[i].role == have) for (int q = S->nd[i].parent; q >= 0; q = S->nd[q].parent) if (q == a) { if (S->nd[i].depth < S->nd[c].depth) c = i; }
            if (c >= 0) { S->nd[c].role = low; if (k) { const int h = bck_child_role(S, c, have); if (h >= 0) S->nd[h].role = BCR_HAND; } }
        }
    }
    bck_pick(S, R);
    if (R->b[BCR_UARM][0] < 0 && R->b[BCR_CLAV][0] >= 0 && R->b[BCR_FARM][0] >= 0) for (int s = 0; s < 2; s++) { const int c = R->b[BCR_CLAV][s]; if (c >= 0) S->nd[c].role = BCR_UARM; }      /* "Shoulder" que e o braco */
    bck_pick(S, R);
    char w[12][32]; int dog = 0, cat = 0, horse = 0, bird = wing;
    for (const char *p = all; *p;) { char t[100]; const size_t n = strcspn(p, " "); snprintf(t, sizeof t, "%.*s", (int)(n < 99 ? n : 99), p); const int k = bck_words(t, w); p += n + (p[n] != 0);
        dog |= bck_is(w, k, "dog|cachorro|cao|wolf|lobo|canine|puppy|fox|raposa"); cat |= bck_is(w, k, "cat|gato|gata|kitten|feline|onca"); horse |= bck_is(w, k, "horse|cavalo|egua|pony|potro|mule|burro"); bird |= bck_is(w, k, "bird|ave|passaro|pombo|pigeon|galinha|chicken|eagle|aguia|crow|corvo|pato|duck|arara|coruja|owl|parrot|urubu"); }
    int lying = 0; const int hp = R->b[BCR_HIPS][0], hd = R->b[BCR_NECK][0] >= 0 ? R->b[BCR_NECK][0] : R->b[BCR_HEAD][0];
    if (hp >= 0 && hd >= 0) { const double *a = S->nd[hp].pos, *b = S->nd[hd].pos; lying = hypot(b[0] - a[0], b[2] - a[2]) > fabs(b[1] - a[1]) && R->b[BCR_HAND][0] >= 0 && S->nd[R->b[BCR_HAND][0]].pos[1] < a[1] - 0.5 * fabs(a[1]); }
    R->sp = want >= 0 ? want : bird ? BS_BIRD : horse ? BS_HORSE : cat ? BS_CAT : dog || lying ? BS_DOG : BS_HUMAN;
    R->quad = R->sp == BS_DOG || R->sp == BS_CAT || R->sp == BS_HORSE;
    for (int i = 0; i < S->nn; i++) {            /* ponta de cada osso: o filho do papel seguinte, senao a media dos filhos, senao segue o pai */
        BckNode *b = &S->nd[i]; if (!b->joint) continue;
        R->known += b->role > BCR_SKIP;
        double c[3] = { 0, 0, 0 }; int n = 0, best = -1;
        for (int k = 0; k < S->nn; k++) if (S->nd[k].parent == i && S->nd[k].joint) {
            const int r = S->nd[k].role; n++; for (int x = 0; x < 3; x++) c[x] += S->nd[k].pos[x];
            if ((b->role == BCR_UARM && r == BCR_FARM) || (b->role == BCR_FARM && r == BCR_HAND) || (b->role == BCR_THIGH && r == BCR_SHIN) || (b->role == BCR_SHIN && r == BCR_FOOT) || (b->role == BCR_FOOT && r == BCR_TOE) || (b->role == BCR_CLAV && r == BCR_UARM) || (b->role == BCR_HIPS && r == BCR_SPINE) || (b->role == BCR_SPINE && (r == BCR_SPINE || r == BCR_NECK)) || (b->role == BCR_NECK && r == BCR_HEAD)) best = k;
        }
        if (best >= 0) memcpy(b->tail, S->nd[best].pos, 24);
        else if (n) for (int x = 0; x < 3; x++) b->tail[x] = c[x] / n;
        else if (b->parent >= 0 && S->nd[b->parent].joint) for (int x = 0; x < 3; x++) b->tail[x] = b->pos[x] + 0.6 * (b->pos[x] - S->nd[b->parent].pos[x]);
        else memcpy(b->tail, b->pos, 24);
        if (!n && b->wsum > 0) {                /* osso da ponta (cabeca, mao, pata): vai ate o outro lado da carne que ele move */
            double g[3] = { 0, 0, 0 }, w = 0; for (int k = 0; k < S->nm; k++) for (int v = 0; v < S->m[k].nv; v++) for (int q = 0; q < BCK_K; q++) if (S->m[k].j[v * BCK_K + q] == i) { const double x = S->m[k].w[v * BCK_K + q]; w += x; for (int y = 0; y < 3; y++) g[y] += x * S->m[k].p[v * 3 + y]; }
            if (w > 0) for (int y = 0; y < 3; y++) b->tail[y] = b->pos[y] + 1.8 * (g[y] / w - b->pos[y]);
        }
    }
}
