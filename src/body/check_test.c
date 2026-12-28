/* ---------- body/check_test.c: katana body check --selftest [pasta] ----------
 * Corpos simples feitos por formula (capsulas unidas, malha por tetraedros, sempre fechada), com o esqueleto de docs/body/rig.md.
 * Cada caso estraga uma coisa e confere se o codigo certo aparece; os corpos bons nao podem ter erro. Com a pasta, grava os GLBs. */
typedef struct { const char *name, *parent; double p[3]; int two; double t[3], r; } BtBone;      /* nome, pai, junta, tem dois lados, ponta (se nao ha filho), raio */
typedef struct { const char *bone; double a[3], b[3], r0, r1; } BtFlesh;                         /* volume a mais, preso a um osso */
typedef struct { const char *name; double unit; const BtBone *b; const BtFlesh *f; } BtBody;
#define BT_END { NULL, NULL, { 0 }, 0, { 0 }, 0 }
static const BtBone bt_human[] = {
    { "root", NULL, { 0, 0, 0 }, 0, { 0, 0, 0 }, 0 }, { "pelvis", "root", { 0, .53, 0 }, 0, { 0 }, .058 }, { "spine_1", "pelvis", { 0, .59, -.005 }, 0, { 0 }, .055 }, { "chest", "spine_1", { 0, .70, -.01 }, 0, { 0 }, .055 },
    { "neck_1", "chest", { 0, .83, -.01 }, 0, { 0 }, .030 }, { "head", "neck_1", { 0, .875, 0 }, 0, { 0, .950, .012 }, .030 }, { "clavicle", "chest", { .015, .81, 0 }, 1, { 0 }, .028 },
    { "upper_arm", "clavicle", { .115, .815, -.01 }, 1, { 0 }, .026 }, { "forearm", "upper_arm", { .2465, .6835, -.016 }, 1, { 0 }, .021 }, { "hand", "forearm", { .351, .579, -.010 }, 1, { .418, .512, -.005 }, .015 },
    { "thigh", "pelvis", { .052, .52, 0 }, 1, { 0 }, .043 }, { "shin", "thigh", { .058, .285, .006 }, 1, { 0 }, .029 }, { "foot", "shin", { .062, .045, -.012 }, 1, { 0 }, .021 }, { "toes", "foot", { .066, .0145, .070 }, 1, { .066, .0145, .098 }, .0145 }, BT_END };
static const BtFlesh bt_human_f[] = { { "chest", { -.055, .74, 0 }, { .055, .74, 0 }, .062, .062 }, { "pelvis", { -.04, .54, 0 }, { .04, .54, 0 }, .058, .058 }, { "head", { 0, .918, .012 }, { 0, .952, .008 }, .046, .048 }, { "foot", { .062, .021, -.020 }, { .066, .016, .07 }, .021, .016 }, { NULL, { 0 }, { 0 }, 0, 0 } };
static const BtBone bt_dog[] = {
    { "root", NULL, { 0, 0, 0 }, 0, { 0 }, 0 }, { "pelvis", "root", { 0, .84, -.45 }, 0, { 0 }, .13 }, { "spine_1", "pelvis", { 0, .84, -.2 }, 0, { 0 }, .14 }, { "chest", "spine_1", { 0, .82, .12 }, 0, { 0 }, .14 }, { "neck_1", "chest", { 0, .92, .38 }, 0, { 0 }, .11 },
    { "head", "neck_1", { 0, 1.18, .60 }, 0, { 0, 1.12, .86 }, .075 }, { "tail_1", "pelvis", { 0, .85, -.55 }, 0, { 0, .60, -.78 }, .035 }, { "scapula", "chest", { .08, .90, .22 }, 1, { 0 }, .07 }, { "humerus", "scapula", { .10, .68, .38 }, 1, { 0 }, .065 }, { "radius", "humerus", { .11, .50, .16 }, 1, { 0 }, .040 }, { "metacarpus", "radius", { .11, .20, .17 }, 1, { 0 }, .034 }, { "fore_paw", "metacarpus", { .11, .045, .18 }, 1, { .11, .035, .25 }, .035 },
    { "femur", "pelvis", { .09, .74, -.42 }, 1, { 0 }, .085 }, { "tibia", "femur", { .11, .47, -.25 }, 1, { 0 }, .050 }, { "metatarsus", "tibia", { .11, .24, -.50 }, 1, { 0 }, .034 }, { "hind_paw", "metatarsus", { .11, .045, -.46 }, 1, { .11, .035, -.38 }, .035 }, BT_END };
static const BtFlesh bt_dog_f[] = { { "chest", { 0, .755, -.02 }, { 0, .755, .25 }, .235, .225 }, { "pelvis", { 0, .79, -.35 }, { 0, .76, -.02 }, .16, .22 }, { NULL, { 0 }, { 0 }, 0, 0 } };
static const BtBone bt_cat[] = {
    { "root", NULL, { 0, 0, 0 }, 0, { 0 }, 0 }, { "pelvis", "root", { 0, .86, -.55 }, 0, { 0 }, .13 }, { "spine_1", "pelvis", { 0, .86, -.25 }, 0, { 0 }, .13 }, { "chest", "spine_1", { 0, .84, .08 }, 0, { 0 }, .13 }, { "neck_1", "chest", { 0, .92, .34 }, 0, { 0 }, .11 },
    { "head", "neck_1", { 0, 1.10, .52 }, 0, { 0, 1.08, .70 }, .13 }, { "tail_1", "pelvis", { 0, .85, -.65 }, 0, { 0, .62, -1.30 }, .04 }, { "scapula", "chest", { .08, .90, .20 }, 1, { 0 }, .07 }, { "humerus", "scapula", { .10, .72, .35 }, 1, { 0 }, .065 }, { "radius", "humerus", { .11, .46, .07 }, 1, { 0 }, .045 }, { "metacarpus", "radius", { .11, .10, .12 }, 1, { 0 }, .040 }, { "fore_paw", "metacarpus", { .11, .045, .16 }, 1, { .11, .04, .20 }, .04 },
    { "femur", "pelvis", { .09, .78, -.55 }, 1, { 0 }, .085 }, { "tibia", "femur", { .12, .50, -.25 }, 1, { 0 }, .050 }, { "metatarsus", "tibia", { .12, .24, -.59 }, 1, { 0 }, .036 }, { "hind_paw", "metatarsus", { .12, .045, -.50 }, 1, { .12, .04, -.42 }, .04 }, BT_END };
static const BtFlesh bt_cat_f[] = { { "chest", { 0, .80, -.05 }, { 0, .79, .22 }, .20, .20 }, { "pelvis", { 0, .80, -.45 }, { 0, .80, -.05 }, .17, .20 }, { NULL, { 0 }, { 0 }, 0, 0 } };
static const BtBone bt_horse[] = {
    { "root", NULL, { 0, 0, 0 }, 0, { 0 }, 0 }, { "pelvis", "root", { 0, .86, -.34 }, 0, { 0 }, .12 }, { "spine_1", "pelvis", { 0, .86, -.15 }, 0, { 0 }, .13 }, { "chest", "spine_1", { 0, .85, .12 }, 0, { 0 }, .13 }, { "neck_1", "chest", { 0, .92, .38 }, 0, { 0 }, .11 },
    { "head", "neck_1", { 0, 1.35, .80 }, 0, { 0, 1.13, 1.04 }, .07 }, { "tail_1", "pelvis", { 0, .88, -.50 }, 0, { 0, .45, -.62 }, .04 }, { "scapula", "chest", { .07, .93, .24 }, 1, { 0 }, .06 }, { "humerus", "scapula", { .10, .70, .42 }, 1, { 0 }, .06 }, { "radius", "humerus", { .11, .57, .28 }, 1, { 0 }, .045 }, { "metacarpus", "radius", { .11, .325, .30 }, 1, { 0 }, .027 }, { "fore_hoof", "metacarpus", { .11, .15, .30 }, 1, { .11, .035, .34 }, .033 },
    { "femur", "pelvis", { .10, .78, -.36 }, 1, { 0 }, .085 }, { "tibia", "femur", { .12, .585, -.23 }, 1, { 0 }, .055 }, { "metatarsus", "tibia", { .12, .33, -.42 }, 1, { 0 }, .030 }, { "hind_hoof", "metatarsus", { .12, .135, -.39 }, 1, { .12, .035, -.34 }, .033 }, BT_END };
static const BtFlesh bt_horse_f[] = { { "chest", { 0, .775, .0 }, { 0, .775, .27 }, .225, .22 }, { "pelvis", { 0, .79, -.28 }, { 0, .775, .0 }, .21, .225 }, { NULL, { 0 }, { 0 }, 0, 0 } };
static const BtBone bt_bird[] = {
    { "root", NULL, { 0, 0, 0 }, 0, { 0 }, 0 }, { "pelvis", "root", { 0, .55, -.10 }, 0, { 0, .62, .15 }, .14 }, { "neck_1", "pelvis", { 0, .72, .20 }, 0, { 0 }, .075 }, { "head", "neck_1", { 0, .92, .28 }, 0, { 0, .91, .42 }, .055 }, { "tail_1", "pelvis", { 0, .50, -.28 }, 0, { 0, .42, -.62 }, .05 },
    { "humerus", "pelvis", { .12, .68, .10 }, 1, { 0 }, .045 }, { "ulna", "humerus", { .38, .72, -.02 }, 1, { 0 }, .035 }, { "manus", "ulna", { .70, .72, .06 }, 1, { .98, .72, -.05 }, .028 },
    { "femur", "pelvis", { .09, .50, -.02 }, 1, { 0 }, .06 }, { "tibiotarsus", "femur", { .12, .40, .13 }, 1, { 0 }, .04 }, { "tarsometatarsus", "tibiotarsus", { .12, .17, -.04 }, 1, { 0 }, .025 }, { "toes", "tarsometatarsus", { .12, .035, .03 }, 1, { .12, .025, .16 }, .025 }, BT_END };
static const BtFlesh bt_bird_f[] = { { "pelvis", { 0, .55, -.14 }, { 0, .60, .12 }, .15, .16 }, { "head", { 0, .93, .29 }, { 0, .93, .30 }, .075, .07 }, { NULL, { 0 }, { 0 }, 0, 0 } };
static const BtBody bt_body[BS_N] = { { "human", 1.75, bt_human, bt_human_f }, { "dog", .60, bt_dog, bt_dog_f }, { "cat", .26, bt_cat, bt_cat_f }, { "horse", 1.60, bt_horse, bt_horse_f }, { "bird", .32, bt_bird, bt_bird_f } };

typedef struct { double a[3], b[3], r0, r1; int bone; } BtCap;
typedef struct { char name[64][40]; int parent[64]; double p[64][3]; int nb; BtCap c[96]; int nc; } BtRig;      /* em metros */
typedef struct { float *p, *n, *w; uint16_t *j; uint32_t *t; int nv, nt, cv, ct; const char *name; } BtMesh;
enum { BT_NOPART = 1, BT_LOOSE = 2, BT_LONG = 4, BT_KNEE = 8, BT_NOLEG = 16 };
static void bt_rig(const BtBody *B, int fault, BtRig *R) {
    memset(R, 0, sizeof *R); const double u = B->unit;
    for (const BtBone *b = B->b; b->name; b++) for (int s = 0; s <= b->two; s++) { const int i = R->nb++; snprintf(R->name[i], 40, "%s%s", b->name, b->two ? (s ? "_R" : "_L") : ""); R->parent[i] = -1; for (int c = 0; c < 3; c++) R->p[i][c] = b->p[c] * u * (c == 0 && s ? -1 : 1);
        if (b->parent) for (int k = 0; k < i; k++) { char q[40]; snprintf(q, sizeof q, "%s%s", b->parent, s ? "_R" : "_L"); if (!strcmp(R->name[k], b->parent) || !strcmp(R->name[k], q)) R->parent[i] = k; } }
    #define BTN(n) ({ int q_ = 0; for (int k_ = 0; k_ < R->nb; k_++) if (!strcmp(R->name[k_], n)) q_ = k_; q_; })
    if (fault & BT_LONG) for (int s = 0; s < 2; s++) { const int e = BTN(s ? "forearm_R" : "forearm_L"), h = BTN(s ? "hand_R" : "hand_L"); for (int c = 0; c < 3; c++) R->p[h][c] = R->p[e][c] + 1.6 * (R->p[h][c] - R->p[e][c]); }
    if (fault & BT_KNEE) for (int s = 0; s < 2; s++) R->p[BTN(s ? "tibia_R" : "tibia_L")][2] = -.62 * u;
    int i = 0; for (const BtBone *b = B->b; b->name; b++) for (int s = 0; s <= b->two; s++, i++) {
        if (b->r <= 0) continue;
        if ((fault & BT_NOPART) && s && (!strcmp(b->name, "forearm") || !strcmp(b->name, "hand"))) continue;
        if ((fault & BT_NOLEG) && s && (!strcmp(b->name, "metatarsus") || !strcmp(b->name, "hind_paw") || !strcmp(b->name, "tibia"))) continue;
        const int loose = (fault & BT_LOOSE) && !s && !strcmp(b->name, "hand");
        int kid = -1; for (int k = 0; k < R->nb; k++) if (R->parent[k] == i && strncmp(R->name[k], "tail", 4) && strncmp(R->name[k], "clav", 4) && strncmp(R->name[k], "scap", 4) && strncmp(R->name[k], "thigh", 5) && strncmp(R->name[k], "femur", 5) && !(B->b == bt_bird && !strcmp(b->name, "pelvis"))) kid = k;
        BtCap *q = &R->c[R->nc++]; q->bone = i; q->r0 = b->r * u; double rk = b->r; if (kid >= 0) for (const BtBone *x = B->b; x->name; x++) if (!strncmp(x->name, R->name[kid], strlen(x->name))) { rk = x->r; }
        q->r1 = rk * u;
        for (int c = 0; c < 3; c++) { const double m = c == 0 && s ? -1 : 1; q->a[c] = R->p[i][c]; q->b[c] = kid >= 0 ? R->p[kid][c] : b->t[c] * u * m + (R->p[i][c] - b->p[c] * u * m); if (loose) { const double d = (c == 0 ? .07 : c == 1 ? -.07 : 0) * u; q->a[c] += d; q->b[c] += d; } }
    }
    for (const BtFlesh *f = B->f; f->bone; f++) { char l[40]; snprintf(l, sizeof l, "%s_L", f->bone); int two = 0; for (int k = 0; k < R->nb; k++) two |= !strcmp(R->name[k], l);
        for (int s = 0; s <= two; s++) { BtCap *q = &R->c[R->nc++]; if (two) snprintf(l, sizeof l, "%s_%c", f->bone, s ? 'R' : 'L'); else snprintf(l, sizeof l, "%s", f->bone); q->bone = BTN(l); q->r0 = f->r0 * u; q->r1 = f->r1 * u; for (int c = 0; c < 3; c++) { const double m = (c == 0 && s ? -1 : 1) * u; q->a[c] = f->a[c] * m; q->b[c] = f->b[c] * m; } } }
    #undef BTN
}
static double bt_cap(const BtCap *q, const double *p) { double d[3], l = 0, t = 0; for (int c = 0; c < 3; c++) { d[c] = q->b[c] - q->a[c]; l += d[c] * d[c]; t += (p[c] - q->a[c]) * d[c]; } t = l > 0 ? t / l : 0; t = t < 0 ? 0 : t > 1 ? 1 : t; double e[3]; for (int c = 0; c < 3; c++) e[c] = q->a[c] + t * d[c]; return bck_dist(p, e) - (q->r0 + t * (q->r1 - q->r0)); }
typedef struct { const BtRig *R; double grow, k; int shirt; double y0, y1; } BtField;
static double bt_sdf(const BtField *F, const double *p) {
    double d = 1e9; for (int i = 0; i < F->R->nc; i++) { if (F->shirt) { const char *n = F->R->name[F->R->c[i].bone]; if (strncmp(n, "chest", 5) && strncmp(n, "spine", 5) && strncmp(n, "upper", 5) && strncmp(n, "clav", 4) && strncmp(n, "pelvis", 6)) continue; }
        const double x = bt_cap(&F->R->c[i], p), h = fmax(F->k - fabs(d - x), 0) / F->k; d = fmin(d, x) - h * h * F->k / 4; }
    d -= F->grow; if (F->shirt) d = fmax(d, fmax(F->y0 - p[1], p[1] - F->y1));
    return d;
}
static void bt_put(BtMesh *m, const double *p, const double *n, const int *b, const double *w) {
    if (m->nv == m->cv) { m->cv = m->cv ? m->cv * 2 : 4096; m->p = realloc(m->p, (size_t)m->cv * 12); m->n = realloc(m->n, (size_t)m->cv * 12); m->w = realloc(m->w, (size_t)m->cv * 16); m->j = realloc(m->j, (size_t)m->cv * 8); if (!m->p || !m->n || !m->w || !m->j) die("body check: out of memory"); }
    for (int c = 0; c < 3; c++) { m->p[m->nv * 3 + c] = (float)p[c]; m->n[m->nv * 3 + c] = (float)n[c]; }
    for (int c = 0; c < 4; c++) { m->w[m->nv * 4 + c] = (float)w[c]; m->j[m->nv * 4 + c] = (uint16_t)b[c]; }
    m->nv++;
}
static void bt_face(BtMesh *m, int a, int b, int c) { if (m->nt == m->ct) { m->ct = m->ct ? m->ct * 2 : 8192; m->t = realloc(m->t, (size_t)m->ct * 12); if (!m->t) die("body check: out of memory"); } m->t[m->nt * 3] = (uint32_t)a; m->t[m->nt * 3 + 1] = (uint32_t)b; m->t[m->nt++ * 3 + 2] = (uint32_t)c; }
static void bt_vertex(const BtField *F, BtMesh *m, const double *p) {
    double n[3], l = 0, w[4] = { 0 }, s = 0; const double e = 1e-4 * F->k + 1e-6; int b[4] = { 0 };
    for (int c = 0; c < 3; c++) { double q[3] = { p[0], p[1], p[2] }; q[c] += e; n[c] = bt_sdf(F, q); q[c] -= 2 * e; n[c] -= bt_sdf(F, q); l += n[c] * n[c]; } l = sqrt(l); for (int c = 0; c < 3; c++) n[c] = l > 0 ? n[c] / l : c == 1;
    double best[64]; for (int i = 0; i < F->R->nb; i++) best[i] = 1e9;
    for (int i = 0; i < F->R->nc; i++) { const double d = fmax(bt_cap(&F->R->c[i], p), 0) + 0.004 * F->k / .02; if (d < best[F->R->c[i].bone]) best[F->R->c[i].bone] = d; }
    for (int k = 0; k < 4; k++) { int q = 0; for (int i = 0; i < F->R->nb; i++) if (best[i] < best[q]) q = i; b[k] = q; w[k] = best[q] < 1e8 ? pow(best[q], -4) : 0; if (k && w[k] < 0.02 * w[0]) w[k] = 0; best[q] = 1e9; s += w[k]; }
    for (int k = 0; k < 4; k++) w[k] /= s;
    bt_put(m, p, n, b, w);
}
typedef struct { uint64_t k; int v; } BtEdge;
/* superficie f = 0 por tetraedros numa grade; cada aresta cortada tem um vertice so, entao a malha sai fechada */
static void bt_surface(const BtField *F, double cell, BtMesh *m) {
    double lo[3] = { 1e9, 1e9, 1e9 }, hi[3] = { -1e9, -1e9, -1e9 }; for (int i = 0; i < F->R->nc; i++) { const BtCap *q = &F->R->c[i]; const double r = fmax(q->r0, q->r1) + F->grow + 2.5 * cell; for (int c = 0; c < 3; c++) { lo[c] = fmin(lo[c], fmin(q->a[c], q->b[c]) - r); hi[c] = fmax(hi[c], fmax(q->a[c], q->b[c]) + r); } }
    lo[0] = -(hi[0] = fmax(-lo[0], hi[0])); int n[3]; for (int c = 0; c < 3; c++) n[c] = (int)ceil((hi[c] - lo[c]) / cell) + 1;
    const size_t N = (size_t)n[0] * n[1] * n[2]; float *v = xalloc(N, 4); double p[3];
    #define BT_ID(x, y, z) (((size_t)(z) * n[1] + (y)) * n[0] + (x))
    for (int z = 0; z < n[2]; z++) for (int y = 0; y < n[1]; y++) for (int x = 0; x < n[0]; x++) { p[0] = lo[0] + x * cell; p[1] = lo[1] + y * cell; p[2] = lo[2] + z * cell; const float f = (float)bt_sdf(F, p); v[BT_ID(x, y, z)] = fabsf(f) < 0.03f * (float)cell ? 0.03f * (float)cell : f; }
    size_t cap = 1 << 19; BtEdge *h = xalloc(cap, sizeof *h); for (size_t i = 0; i < cap; i++) h[i].v = -1;
    static const int tet[6][4] = { { 0, 5, 1, 6 }, { 0, 1, 2, 6 }, { 0, 2, 3, 6 }, { 0, 3, 7, 6 }, { 0, 7, 4, 6 }, { 0, 4, 5, 6 } }, cor[8][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } };
    for (int z = 0; z + 1 < n[2]; z++) for (int y = 0; y + 1 < n[1]; y++) for (int x = 0; x + 1 < n[0]; x++) for (int t = 0; t < 6; t++) {
        size_t id[4]; int in[4], ni = 0; for (int k = 0; k < 4; k++) { const int *c = cor[tet[t][k]]; id[k] = BT_ID(x + c[0], y + c[1], z + c[2]); if (v[id[k]] < 0) in[ni++] = k; } if (!ni || ni == 4) continue;
        int out[4], no = 0; for (int k = 0; k < 4; k++) if (v[id[k]] >= 0) out[no++] = k;
        int ed[4][2], ne = 0; if (ni == 2) { ed[0][0] = in[0]; ed[0][1] = out[0]; ed[1][0] = in[0]; ed[1][1] = out[1]; ed[2][0] = in[1]; ed[2][1] = out[1]; ed[3][0] = in[1]; ed[3][1] = out[0]; ne = 4; } else for (int k = 0; k < 3; k++) { ed[k][0] = ni == 1 ? in[0] : in[k]; ed[k][1] = ni == 1 ? out[k] : out[0]; ne = 3; }
        int q[4]; for (int k = 0; k < ne; k++) {
            size_t a = id[ed[k][0]], b = id[ed[k][1]]; if (a > b) { const size_t s = a; a = b; b = s; } const uint64_t key = (uint64_t)a << 32 | b; size_t s = (size_t)(key * 0x9E3779B97F4A7C15ull >> 45) & (cap - 1);
            while (h[s].v >= 0 && h[s].k != key) s = (s + 1) & (cap - 1);
            if (h[s].v < 0) { if ((size_t)m->nv * 2 > cap) die("body check: test mesh too large"); const double f = v[a] / (v[a] - v[b]); const size_t g[2] = { a, b }; double e[2][3]; for (int w = 0; w < 2; w++) { e[w][0] = lo[0] + (double)(g[w] % n[0]) * cell; e[w][1] = lo[1] + (double)(g[w] / n[0] % n[1]) * cell; e[w][2] = lo[2] + (double)(g[w] / n[0] / n[1]) * cell; } for (int c = 0; c < 3; c++) p[c] = e[0][c] + f * (e[1][c] - e[0][c]); h[s].k = key; h[s].v = m->nv; bt_vertex(F, m, p); }
            q[k] = h[s].v; }
        for (int k = 0; k + 2 < ne; k++) { const int a = q[0], b = q[k + 1], c = q[k + 2]; const float *A = m->p + a * 3, *B = m->p + b * 3, *Cc = m->p + c * 3; double tri[3][3], nn[3]; for (int w = 0; w < 3; w++) { tri[0][w] = A[w]; tri[1][w] = B[w]; tri[2][w] = Cc[w]; } bck_cross(tri, nn);
            double inn[3] = { 0 }; for (int w = 0; w < ni; w++) { const int *cc = cor[tet[t][in[w]]]; inn[0] += lo[0] + (x + cc[0]) * cell; inn[1] += lo[1] + (y + cc[1]) * cell; inn[2] += lo[2] + (z + cc[2]) * cell; } double s = 0; for (int w = 0; w < 3; w++) s += nn[w] * (tri[0][w] - inn[w] / ni);
            if (s >= 0) bt_face(m, a, b, c); else bt_face(m, a, c, b); }
    }
    #undef BT_ID
    free(h); free(v);
}
static uint8_t *bt_glb(const BtRig *R, const BtMesh *m, int nm, size_t *len) {
    size_t nb = (size_t)R->nb * 64; for (int i = 0; i < nm; i++) nb += (size_t)m[i].nv * 48 + (size_t)m[i].nt * 12;
    const size_t jc = 60000; char *js = xalloc(jc, 1); uint8_t *bin = xalloc(nb, 1); size_t l = 0, o = 0; char ac[8000] = "", bv[8000] = ""; int na = 0; size_t la = 0, lb = 0;
    #define J(...) l += (size_t)snprintf(js + l, jc - l, __VA_ARGS__)
    #define BT_ACC(ptr, sz, cnt, ct, ty, ex) do { memcpy(bin + o, ptr, sz); lb += (size_t)snprintf(bv + lb, sizeof bv - lb, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}", na ? "," : "", o, (size_t)(sz)); la += (size_t)snprintf(ac + la, sizeof ac - la, "%s{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"%s}", na ? "," : "", na, ct, cnt, ty, ex); o += sz; na++; } while (0)
    float *ib = xalloc((size_t)R->nb, 64); for (int i = 0; i < R->nb; i++) { ib[i * 16] = ib[i * 16 + 5] = ib[i * 16 + 10] = ib[i * 16 + 15] = 1; for (int c = 0; c < 3; c++) ib[i * 16 + 12 + c] = (float)-R->p[i][c]; }
    BT_ACC(ib, (size_t)R->nb * 64, R->nb, 5126, "MAT4", ""); free(ib);
    J("{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0");
    for (int i = 0; i < nm; i++) J(",%d", R->nb + i);
    J("]}],\"nodes\":["); for (int i = 0; i < R->nb; i++) { double t[3]; for (int c = 0; c < 3; c++) t[c] = R->p[i][c] - (R->parent[i] >= 0 ? R->p[R->parent[i]][c] : 0); J("%s{\"name\":\"%s\",\"translation\":[%.6f,%.6f,%.6f]", i ? "," : "", R->name[i], t[0], t[1], t[2]); int k = 0; for (int q = 0; q < R->nb; q++) if (R->parent[q] == i) J("%s%d", k++ ? "," : ",\"children\":[", q); J("%s}", k ? "]" : ""); }
    for (int i = 0; i < nm; i++) J(",{\"name\":\"%s\",\"mesh\":%d,\"skin\":0}", m[i].name, i);
    J("],\"skins\":[{\"inverseBindMatrices\":0,\"joints\":["); for (int i = 0; i < R->nb; i++) J("%s%d", i ? "," : "", i); J("]}],\"meshes\":[");
    for (int i = 0; i < nm; i++) { float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }; for (int v = 0; v < m[i].nv; v++) for (int c = 0; c < 3; c++) { lo[c] = fminf(lo[c], m[i].p[v * 3 + c]); hi[c] = fmaxf(hi[c], m[i].p[v * 3 + c]); } char ex[200]; snprintf(ex, sizeof ex, ",\"min\":[%g,%g,%g],\"max\":[%g,%g,%g]", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
        J("%s{\"primitives\":[{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"JOINTS_0\":%d,\"WEIGHTS_0\":%d},\"indices\":%d}]}", i ? "," : "", na, na + 1, na + 2, na + 3, na + 4);
        BT_ACC(m[i].p, (size_t)m[i].nv * 12, m[i].nv, 5126, "VEC3", ex); BT_ACC(m[i].n, (size_t)m[i].nv * 12, m[i].nv, 5126, "VEC3", ""); BT_ACC(m[i].j, (size_t)m[i].nv * 8, m[i].nv, 5123, "VEC4", ""); BT_ACC(m[i].w, (size_t)m[i].nv * 16, m[i].nv, 5126, "VEC4", ""); BT_ACC(m[i].t, (size_t)m[i].nt * 12, m[i].nt * 3, 5125, "SCALAR", ""); }
    J("],\"accessors\":[%s],\"bufferViews\":[%s],\"buffers\":[{\"byteLength\":%zu}]}", ac, bv, o); while (l % 4) js[l++] = ' ';
    #undef J
    #undef BT_ACC
    const size_t T = 28 + l + o; uint8_t *g = xalloc(T, 1); const uint32_t h[5] = { 0x46546C67u, 2, (uint32_t)T, (uint32_t)l, 0x4E4F534Au }, h2[2] = { (uint32_t)o, 0x004E4942u }; memcpy(g, h, 20); memcpy(g + 20, js, l); memcpy(g + 20 + l, h2, 8); memcpy(g + 28 + l, bin, o); free(js); free(bin); *len = T; return g;
}
static int bt_named(const BtRig *R, const char *n) { for (int i = 0; i < R->nb; i++) if (!strcmp(R->name[i], n)) return i; return 0; }
static void bt_turn(BtRig *R, BtMesh *m, int nm, double (*f)[3]) {      /* gira tudo pela matriz 3x3 */
    for (int i = 0; i < R->nb; i++) { double q[3]; for (int r = 0; r < 3; r++) q[r] = f[r][0] * R->p[i][0] + f[r][1] * R->p[i][1] + f[r][2] * R->p[i][2]; memcpy(R->p[i], q, 24); }
    for (int k = 0; k < nm; k++) for (int i = 0; i < m[k].nv; i++) for (int a = 0; a < 2; a++) { float *p = (a ? m[k].n : m[k].p) + i * 3, q[3]; for (int r = 0; r < 3; r++) q[r] = (float)(f[r][0] * p[0] + f[r][1] * p[1] + f[r][2] * p[2]); memcpy(p, q, 12); }
}
static const struct { const char *name; int sp; const char *want; } bt_case[] = {      /* want: codigos aceitos; "" = nenhum erro nem aviso */
    { "good_human", BS_HUMAN, "" }, { "good_dog", BS_DOG, "" }, { "good_cat", BS_CAT, "" }, { "good_horse", BS_HORSE, "" }, { "good_bird", BS_BIRD, "" }, { "good_shirt", BS_HUMAN, "" },
    { "bad_centimetres", BS_HUMAN, "scale.size" }, { "bad_floating", BS_HUMAN, "ground.float" }, { "bad_backwards", BS_HUMAN, "orient.front" }, { "bad_zup", BS_HUMAN, "orient.up" }, { "bad_noforearm", BS_HUMAN, "body.missing" }, { "bad_loosehand", BS_HUMAN, "body.loose" },
    { "bad_inverted", BS_HUMAN, "mesh.inverted" }, { "bad_patch", BS_HUMAN, "mesh.winding" }, { "bad_longarm", BS_HUMAN, "prop.size" }, { "bad_parent", BS_HUMAN, "rig.hierarchy" }, { "bad_sides", BS_HUMAN, "rig.sides" }, { "bad_names", BS_HUMAN, "rig.names" }, { "bad_shirt", BS_HUMAN, "cloth.poke" },
    { "bad_armintrunk", BS_HUMAN, "body.cross" }, { "bad_zeroweight", BS_HUMAN, "skin.zero" }, { "bad_farweight", BS_HUMAN, "skin.far" }, { "bad_sideweight", BS_HUMAN, "skin.side" }, { "bad_fins", BS_HUMAN, "mesh.nonmanifold" }, { "bad_hole", BS_HUMAN, "body.hole" },
    { "bad_dogleg", BS_DOG, "body.legs" }, { "bad_dogknee", BS_DOG, "rig.bend" }, { "bad_horsehead", BS_HORSE, "prop.size" }, { "bad_unweld", BS_CAT, "mesh.unwelded" }, { "bad_birdjoint", BS_BIRD, "rig.outside" } };
static int bck_selftest(const char *dir, const char *one) {
    int bad = 0, run = 1; const int n = (int)(sizeof bt_case / sizeof *bt_case);
    for (int c = 0; c < n; c++) {
        const char *nm = bt_case[c].name; const int sp = bt_case[c].sp; if (one && !strstr(nm, one)) continue;
        run++; BtRig R; BtMesh m[2]; memset(m, 0, sizeof m); m[0].name = "body"; m[1].name = "shirt"; int k = 1;
        #define IS(x) (!strcmp(nm, x))
        bt_rig(&bt_body[sp], IS("bad_noforearm") ? BT_NOPART : IS("bad_loosehand") ? BT_LOOSE : IS("bad_longarm") ? BT_LONG : IS("bad_dogleg") ? BT_NOLEG : IS("bad_dogknee") ? BT_KNEE : 0, &R);
        const double u = bt_body[sp].unit; if (IS("bad_horsehead")) for (int i = 0; i < R.nc; i++) if (!strcmp(R.name[R.c[i].bone], "head")) for (int x = 0; x < 3; x++) R.c[i].b[x] = R.c[i].a[x] + 0.35 * (R.c[i].b[x] - R.c[i].a[x]);
        BtField F = { &R, 0, 0.012 * u, 0, 0, 0 }; bt_surface(&F, (sp == BS_HUMAN ? 0.0125 : 0.018) * u, &m[0]);
        if (IS("good_shirt") || IS("bad_shirt")) { BtField G = { &R, (IS("bad_shirt") ? -0.003 : 0.012) * u, 0.012 * u, 1, 0.56 * u, 0.80 * u }; BtMesh s = { 0 }; bt_surface(&G, 0.0125 * u, &s); int w = 0;      /* sem as tampas que ficam dentro do corpo */
            for (int t = 0; t < s.nt; t++) { double q[3] = { 0 }; for (int a = 0; a < 3; a++) for (int x = 0; x < 3; x++) q[x] += s.p[s.t[t * 3 + a] * 3 + x] / 3; if (q[1] < G.y0 + 0.002 * u || q[1] > G.y1 - 0.002 * u || bt_sdf(&F, q) < (IS("bad_shirt") ? -0.0045 : 0) * u) continue; memcpy(s.t + w++ * 3, s.t + t * 3, 12); } s.nt = w; s.name = "shirt"; m[1] = s; k = 2; }
        BtMesh *b = &m[0];
        if (IS("bad_centimetres")) { double f[3][3] = { { 100, 0, 0 }, { 0, 100, 0 }, { 0, 0, 100 } }; bt_turn(&R, m, k, f); for (int i = 0; i < b->nv * 3; i++) b->n[i] /= 100; }
        if (IS("bad_floating")) { for (int i = 0; i < R.nb; i++) R.p[i][1] += 0.12; for (int i = 0; i < b->nv; i++) b->p[i * 3 + 1] += 0.12f; }
        if (IS("bad_backwards")) { double f[3][3] = { { -1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } }; bt_turn(&R, m, k, f); }
        if (IS("bad_zup")) { double f[3][3] = { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } }; bt_turn(&R, m, k, f); }
        for (int t = 0; t < b->nt; t++) { uint32_t *q = b->t + t * 3; const float *p = b->p + q[0] * 3; if (IS("bad_inverted") || (IS("bad_patch") && p[1] > 0.7 * u && p[1] < 0.78 * u && p[2] > 0)) { const uint32_t x = q[1]; q[1] = q[2]; q[2] = x; } }
        if (IS("bad_hole")) { int w = 0; for (int t = 0; t < b->nt; t++) { const float *p = b->p + b->t[t * 3] * 3; if (p[2] > 0.02 && p[1] > 0.62 * u && p[1] < 0.68 * u) continue; memcpy(b->t + w++ * 3, b->t + t * 3, 12); } b->nt = w; }
        if (IS("bad_parent")) R.parent[bt_named(&R, "forearm_L")] = bt_named(&R, "chest");
        if (IS("bad_sides")) for (int i = 0; i < R.nb; i++) { char *e = R.name[i] + strlen(R.name[i]) - 1; if (e > R.name[i] && e[-1] == '_') *e = *e == 'L' ? 'R' : *e == 'R' ? 'L' : *e; }
        if (IS("bad_names")) for (int i = 0; i < R.nb; i++) snprintf(R.name[i], 40, "Bone.%03d", i);
        if (IS("bad_armintrunk")) { const int e = bt_named(&R, "forearm_L"), h = bt_named(&R, "hand_L"); const double a = 100 / 57.29578, cs = cos(a), sn = sin(a), o[2] = { R.p[e][0], R.p[e][1] };      /* dobra o cotovelo para dentro do tronco */
            for (int i = 0; i < b->nv; i++) if (b->j[i * 4] == e || b->j[i * 4] == h) { float *p = b->p + i * 3; const double x = p[0] - o[0], y = p[1] - o[1]; p[0] = (float)(o[0] + cs * x + sn * y); p[1] = (float)(o[1] - sn * x + cs * y); }
            const double x = R.p[h][0] - o[0], y = R.p[h][1] - o[1]; R.p[h][0] = o[0] + cs * x + sn * y; R.p[h][1] = o[1] - sn * x + cs * y; }
        for (int i = 0; i < b->nv; i++) { const float *p = b->p + i * 3; float *w = b->w + i * 4; uint16_t *j = b->j + i * 4; const int hand = p[0] > 0.36 * u, shin = p[1] < 0.25 * u && p[0] > 0;
            if (IS("bad_zeroweight") && hand) w[0] = w[1] = w[2] = w[3] = 0;
            if ((IS("bad_farweight") && hand) || (IS("bad_sideweight") && shin)) { w[0] = 1; w[1] = w[2] = w[3] = 0; j[0] = (uint16_t)bt_named(&R, IS("bad_farweight") ? "thigh_R" : "shin_R"); } }
        if (IS("bad_fins")) { const int t0 = b->nt; for (int t = 0; t < t0; t += 40) { const uint32_t *q = b->t + t * 3; const uint32_t q0 = q[0], q1 = q[1]; double p[3], nn[3] = { 0, 1, 0 }, w[4] = { 1, 0, 0, 0 }; int j[4] = { b->j[q0 * 4], 0, 0, 0 }; for (int x = 0; x < 3; x++) p[x] = b->p[q0 * 3 + x] - 0.01 * u * b->n[q0 * 3 + x]; bt_put(b, p, nn, j, w); bt_face(b, (int)q0, (int)q1, b->nv - 1); } }
        if (IS("bad_unweld")) { const int nv = b->nv; int *cp = xalloc((size_t)nv, sizeof(int)); for (int t = 0; t < b->nt; t++) { double z = 0; for (int a = 0; a < 3; a++) z += b->p[b->t[t * 3 + a] * 3 + 2] / 3; if (z < 0) continue; for (int a = 0; a < 3; a++) { const int q = (int)b->t[t * 3 + a]; if (!cp[q]) { double p[3], nn[3], w[4]; int j[4]; for (int x = 0; x < 3; x++) { p[x] = b->p[q * 3 + x] + (x == 2 ? 1e-5 * u : 0); nn[x] = b->n[q * 3 + x]; } for (int x = 0; x < 4; x++) { w[x] = b->w[q * 4 + x]; j[x] = b->j[q * 4 + x]; } bt_put(b, p, nn, j, w); cp[q] = b->nv; } b->t[t * 3 + a] = (uint32_t)(cp[q] - 1); } } free(cp); }
        if (IS("bad_birdjoint")) for (int s = 0; s < 2; s++) R.p[bt_named(&R, s ? "tibiotarsus_R" : "tibiotarsus_L")][2] += 0.25 * u;
        size_t len; uint8_t *g = bt_glb(&R, m, k, &len); char path[4300]; if (dir) { snprintf(path, sizeof path, "%s/%s.glb", dir, nm); FILE *f = fopen(path, "wb"); if (f) { fwrite(g, 1, len, f); fclose(f); } else fprintf(stderr, "error: cannot write %s\n", path); }
        Bck C; memset(&C, 0, sizeof C); C.path = "selftest"; int hit = 0, others = 0; char seen[600] = "";
        if (!bck_run(&C, g, len, sp)) snprintf(seen, sizeof seen, "not read: %.300s", C.S.err); else { const int good = !bt_case[c].want[0]; hit = good; for (int i = 0; i < C.nf; i++) { if (C.f[i].sev == BF_NOTE) continue; if (!strcmp(C.f[i].code, bt_case[c].want)) hit = 1; else others++; if (good) hit = 0; if (!strstr(seen, C.f[i].code) && strlen(seen) < 500) snprintf(seen + strlen(seen), sizeof seen - strlen(seen), " %s", C.f[i].code); } }
        printf("%-4s %-16s expected %-18s got%s\n", hit ? "ok" : "FAIL", nm, bt_case[c].want[0] ? bt_case[c].want : "nothing", seen[0] ? seen : " nothing"); fflush(stdout); bad += !hit; bck_done(&C); free(g); for (int i = 0; i < k; i++) { free(m[i].p); free(m[i].n); free(m[i].w); free(m[i].j); free(m[i].t); }
        #undef IS
    }
    Bck C; memset(&C, 0, sizeof C); C.path = "selftest"; const uint8_t junk[64] = "glTF\2\0\0\0"; const int rd = bck_run(&C, junk, sizeof junk, -1); printf("%-4s broken file is refused: %s\n", rd ? "FAIL" : "ok", C.S.err); bck_done(&C); bad += rd;
    printf("body check selftest: %d of %d passed\n", run - bad, run);
    return bad ? 1 : 0;
}
