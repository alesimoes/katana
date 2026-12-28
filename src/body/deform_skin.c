/* ---------- body/deform_skin.c: esqueleto do GLB, papeis das juntas, poses, animacao e skinning ----------
 * Skinning linear: Magnenat-Thalmann, Laperriere e Thalmann, "Joint-Dependent Local Deformations for Hand Animation and Object Grasping" (1988).
 * Quaternios duais: Kavan, Collins, Zara e O'Sullivan, "Geometric Skinning with Approximate Dual Quaternion Blending" (2008). */
enum { BR_NONE, BR_HIPS, BR_SPINE, BR_CHEST, BR_NECK, BR_HEAD, BR_CLAV, BR_UPARM, BR_FOREARM, BR_HAND, BR_THIGH, BR_SHIN, BR_FOOT, BR_TAIL, BR_N };
/* partes do nome (minusculas, so letras) -> papel; a primeira que aparece vence, por isso as especificas vem antes.
 * So vale para modelos de fora: no rig de docs/body/rig.md o papel vem escrito em extras.role de cada junta (g_bd_roles). */
static const struct { const char *s; int r; } g_bd_names[] = {
    {"forearm", BR_FOREARM}, {"lowerarm", BR_FOREARM}, {"elbow", BR_FOREARM}, {"radius", BR_FOREARM}, {"ulna", BR_FOREARM}, {"antebrach", BR_FOREARM},
    {"upperarm", BR_UPARM}, {"humerus", BR_UPARM}, {"uparm", BR_UPARM}, {"brachium", BR_UPARM}, {"clavicle", BR_CLAV}, {"collar", BR_CLAV}, {"scapula", BR_CLAV}, {"shoulder", BR_CLAV},
    {"forepaw", BR_HAND}, {"forepastern", BR_HAND}, {"forehoof", BR_HAND}, {"manus", BR_HAND}, {"hand", BR_HAND}, {"wrist", BR_HAND}, {"carp", BR_HAND}, {"forefoot", BR_HAND}, {"frontpaw", BR_HAND}, {"finger", BR_HAND}, {"thumb", BR_HAND}, {"index", BR_HAND}, {"wingtip", BR_HAND},
    {"upperleg", BR_THIGH}, {"upleg", BR_THIGH}, {"thigh", BR_THIGH}, {"femur", BR_THIGH}, {"lowerleg", BR_SHIN}, {"shin", BR_SHIN}, {"calf", BR_SHIN}, {"tibia", BR_SHIN}, {"tibio", BR_SHIN}, {"knee", BR_SHIN}, {"crus", BR_SHIN},
    {"foot", BR_FOOT}, {"ankle", BR_FOOT}, {"toe", BR_FOOT}, {"tars", BR_FOOT}, {"hindpaw", BR_FOOT}, {"hindpastern", BR_FOOT}, {"hindhoof", BR_FOOT}, {"paw", BR_FOOT}, {"tail", BR_TAIL}, {"caudal", BR_TAIL},
    {"pelvis", BR_HIPS}, {"hips", BR_HIPS}, {"hip", BR_HIPS}, {"sacrum", BR_HIPS}, {"chest", BR_CHEST}, {"thorax", BR_CHEST}, {"thoracic", BR_CHEST}, {"ribcage", BR_CHEST}, {"spine", BR_SPINE}, {"lumbar", BR_SPINE}, {"torso", BR_SPINE}, {"abdomen", BR_SPINE},
    {"neck", BR_NECK}, {"cervical", BR_NECK}, {"head", BR_HEAD}, {"skull", BR_HEAD}, {"cranium", BR_HEAD}, {"jaw", BR_HEAD}, {"eye", BR_HEAD}, {"arm", BR_UPARM}, {"wing", BR_UPARM}, {"leg", BR_SHIN}};
static const struct { const char *s; int r; } g_bd_roles[] = {{"root", BR_NONE}, {"pelvis", BR_HIPS}, {"spine", BR_SPINE}, {"chest", BR_CHEST}, {"neck", BR_NECK}, {"head", BR_HEAD}, {"jaw", BR_HEAD}, {"eye", BR_HEAD}, {"ear", BR_HEAD}, {"tail", BR_TAIL},
    {"girdle", BR_CLAV}, {"fore_1", BR_UPARM}, {"fore_2", BR_FOREARM}, {"fore_3", BR_HAND}, {"fore_4", BR_HAND}, {"fore_5", BR_HAND}, {"finger", BR_HAND}, {"hind_1", BR_THIGH}, {"hind_2", BR_SHIN}, {"hind_3", BR_FOOT}, {"hind_4", BR_FOOT}, {"hind_5", BR_FOOT}};
typedef struct { int seen; BdV a, b; double r; } BdLimb;        /* eixo da parte na pose de ligacao e raio medio da pele */
typedef struct { BdV t, s; BdQ r; } BdXf;
typedef struct {
    BdGlb *g; int nn, *par; BdXf *x0, *x; BdM *w; int skin, nj, *jn, *jpar, *role, *side;      /* side: 0 esquerda ou centro, 1 direita */
    BdM *ibm, *jm; BdQ *jq; BdLimb limb[BR_N][2];
    BdMesh *raw, *m; int *map;                      /* raw: vertices do arquivo, m: malha soldada, map: raw -> m */
    struct { int mesh, prim, first, n; } *pr; int npr;
    int *vr; double height; BdV top; double *fat;                /* vr: papel*2+lado da junta dominante de cada vertice de m; fat: _FAT do arquivo, ou NULL */
} BdRig;

static BdXf bd_node_xf(const BdJ *n) {
    double d[16]; BdXf x = {bv(0, 0, 0), bv(1, 1, 1), bq(1, 0, 0, 0)};
    if (bj_nums(bj_get(n, "matrix"), d, 16) == 16) { const BdM m = {{d[0], d[4], d[8], d[12], d[1], d[5], d[9], d[13], d[2], d[6], d[10], d[14]}}; x.t = bv(d[12], d[13], d[14]); x.r = bm_quat(&m); x.s = bm_scale(&m); return x; }
    x.t = bj_v3(n, "translation", x.t); x.s = bj_v3(n, "scale", x.s); if (bj_nums(bj_get(n, "rotation"), d, 4) == 4) x.r = bq_norm(bq(d[3], d[0], d[1], d[2])); return x;
}
static BdM bd_world(BdRig *r, int n) { const BdM l = bm_trs(r->x[n].t, r->x[n].r, r->x[n].s); if (r->par[n] < 0) return l; const BdM p = bd_world(r, r->par[n]); return bm_mul(&p, &l); }
static void bd_pose_eval(BdRig *r) { for (int j = 0; j < r->nj; j++) { r->w[r->jn[j]] = bd_world(r, r->jn[j]); r->jm[j] = bm_mul(&r->w[r->jn[j]], &r->ibm[j]); r->jq[j] = bm_quat(&r->jm[j]); } }
static void bd_name_role(const char *name, int *role, int *side) {
    char t[80]; int n = 0; const char *e = name + strlen(name); *role = BR_NONE; *side = -1;
    for (const char *c = name; *c && n < 79; c++) if (isalpha((unsigned char)*c)) t[n++] = (char)tolower((unsigned char)*c);
    t[n] = 0;
    for (size_t i = 0; i < sizeof g_bd_names / sizeof *g_bd_names; i++) if (strstr(t, g_bd_names[i].s)) { *role = g_bd_names[i].r; break; }
    if (strstr(t, "left")) *side = 0; else if (strstr(t, "right")) *side = 1;
    else for (const char *c = name; c < e; c++) {           /* L ou R isolado: _l, .R, l_ */
        const int k = tolower((unsigned char)*c); if ((k == 'l' || k == 'r') && (c == name || !isalpha((unsigned char)c[-1])) && !isalpha((unsigned char)c[1])) *side = k == 'r';
    }
}
static int bd_paired(int role) { return role >= BR_CLAV && role <= BR_FOOT; }
static BdV bd_joint_bind(const BdRig *r, int j) { BdM b; bm_inv(&r->ibm[j], &b); return bv(b.m[3], b.m[7], b.m[11]); }
/* t ao longo do eixo da parte (0 = inicio, 1 = fim), sem corte, e distancia ao eixo */
static double bd_limb_t(const BdLimb *l, BdV p, double *dist) { const BdV d = bv_sub(l->b, l->a); const double t = bv_dot(bv_sub(p, l->a), d) / (bv_dot(d, d) + 1e-12); if (dist) *dist = bv_dist(p, bv_mad(l->a, d, bd_clamp(t, 0, 1))); return t; }
static const char g_bd_model_next[] = "send a .glb with a skeleton and a skinned mesh";

static BdRig *bd_rig_new(BdGlb *g) {
    BdRig *r = BD_NEW(BdRig, 1); r->g = g; const BdJ *nodes = bj_get(g->root, "nodes"), *meshes = bj_get(g->root, "meshes"), *skins = bj_get(g->root, "skins");
    r->nn = nodes ? nodes->nv : 0; r->par = BD_NEW(int, r->nn); r->x0 = BD_NEW(BdXf, r->nn); r->x = BD_NEW(BdXf, r->nn); r->w = BD_NEW(BdM, r->nn);
    for (int i = 0; i < r->nn; i++) { r->par[i] = -1; r->x0[i] = r->x[i] = bd_node_xf(nodes->v[i]); }
    for (int i = 0; i < r->nn; i++) { const BdJ *c = bj_get(nodes->v[i], "children"); for (int k = 0; c && k < c->nv; k++) { const int j = (int)c->v[k]->n; if (j < 0 || j >= r->nn || r->par[j] >= 0 || j == i) bd_fail(g_bd_bad, "\"model\": broken node tree"); r->par[j] = i; } }
    for (int i = 0; i < r->nn; i++) { int k = i, d = 0; while (k >= 0 && d++ <= r->nn) k = r->par[k]; if (k >= 0) bd_fail(g_bd_bad, "\"model\": the node tree has a cycle"); }
    r->skin = -1; double best = 0;                          /* a pele com mais vertices e o corpo */
    for (int i = 0; i < r->nn; i++) { const int s = bj_i(nodes->v[i], "skin", -1); const BdJ *pr = bj_get(bj_at(meshes, bj_i(nodes->v[i], "mesh", -1)), "primitives"); double c = 0; if (s < 0 || !pr) continue; for (int k = 0; k < pr->nv; k++) c += bj_d(bj_at(bj_get(g->root, "accessors"), bj_i(bj_get(pr->v[k], "attributes"), "POSITION", -1)), "count", 0); if (c > best) { best = c; r->skin = s; } }
    const BdJ *sk = bj_at(skins, r->skin), *jo = bj_get(sk, "joints"); if (!jo || !jo->nv) bd_fail(g_bd_model_next, "\"model\" has no skinned mesh (no skeleton)");
    r->nj = jo->nv; r->jn = BD_NEW(int, r->nj); r->jpar = BD_NEW(int, r->nj); r->role = BD_NEW(int, r->nj); r->side = BD_NEW(int, r->nj); r->ibm = BD_NEW(BdM, r->nj); r->jm = BD_NEW(BdM, r->nj); r->jq = BD_NEW(BdQ, r->nj);
    int *n2j = BD_NEW(int, r->nn), c = 0; for (int i = 0; i < r->nn; i++) n2j[i] = -1;
    for (int j = 0; j < r->nj; j++) { const int n = (int)jo->v[j]->n; if (n < 0 || n >= r->nn) bd_fail(g_bd_bad, "\"model\": joint %d is not a node", j); r->jn[j] = n; n2j[n] = j; r->ibm[j] = bm_id(); }
    if (bj_get(sk, "inverseBindMatrices")) { const double *d = bd_acc_read(g, bj_i(sk, "inverseBindMatrices", -1), 16, &c); if (c < r->nj) bd_fail(g_bd_bad, "\"model\": too few inverse bind matrices"); for (int j = 0; j < r->nj; j++, d += 16) r->ibm[j] = (BdM){{d[0], d[4], d[8], d[12], d[1], d[5], d[9], d[13], d[2], d[6], d[10], d[14]}}; }
    for (int j = 0; j < r->nj; j++) { int p = r->par[r->jn[j]]; while (p >= 0 && n2j[p] < 0) p = r->par[p]; r->jpar[j] = p < 0 ? -1 : n2j[p]; bd_name_role(bj_s(nodes->v[r->jn[j]], "name", ""), &r->role[j], &r->side[j]); const char *ro = bj_s(bj_get(nodes->v[r->jn[j]], "extras"), "role", ""); for (size_t k = 0; k < sizeof g_bd_roles / sizeof *g_bd_roles; k++) if (!strcmp(ro, g_bd_roles[k].s)) r->role[j] = g_bd_roles[k].r; }
    int chest = 0; for (int j = 0; j < r->nj; j++) chest |= r->role[j] == BR_CHEST;      /* spine_01..03 sem osso de peito: o que segura pescoco ou claviculas e o peito */
    if (!chest) for (int j = 0; j < r->nj; j++) { const int p = r->jpar[j]; if (p >= 0 && (r->role[j] == BR_NECK || r->role[j] == BR_CLAV) && r->role[p] == BR_SPINE) r->role[p] = BR_CHEST; }
    for (int pass = 0; pass < r->nj; pass++) { int ch = 0; for (int j = 0; j < r->nj; j++) if (r->role[j] == BR_NONE && r->jpar[j] >= 0 && r->role[r->jpar[j]] != BR_NONE) { r->role[j] = r->role[r->jpar[j]]; if (r->side[j] < 0) r->side[j] = r->side[r->jpar[j]]; ch = 1; } if (!ch) break; }
    for (int j = 0; j < r->nj; j++) { if (r->side[j] < 0) r->side[j] = bd_joint_bind(r, j).x < 0; if (!bd_paired(r->role[j])) r->side[j] = 0; }
    /* malhas da pele escolhida, todas juntas */
    double *rf = NULL; BdMesh *m = r->raw = BD_NEW(BdMesh, 1); int cv = 0, ct = 0, cpr = 0; char *used = BD_NEW(char, meshes->nv);
    for (int i = 0; i < r->nn; i++) {
        const int mi = bj_i(nodes->v[i], "mesh", -1); const BdJ *me = bj_at(meshes, mi), *pr = bj_get(me, "primitives"); if (!me || !pr || bj_i(nodes->v[i], "skin", -1) != r->skin || used[mi]) continue;
        used[mi] = 1;
        for (int k = 0; k < pr->nv; k++) {
            const BdJ *at = bj_get(pr->v[k], "attributes"); int n, q, ni; if (bj_i(pr->v[k], "mode", 4) != 4) continue;
            const double *P = bd_acc_read(g, bj_i(at, "POSITION", -1), 3, &n), *J[2] = {0}, *W[2] = {0};
            for (int s = 0; s < 2; s++) { const char *a = s ? "JOINTS_1" : "JOINTS_0", *b = s ? "WEIGHTS_1" : "WEIGHTS_0"; if (!bj_get(at, a)) { if (!s) bd_fail(g_bd_model_next, "\"model\": a skinned mesh has no JOINTS_0"); break; } J[s] = bd_acc_read(g, bj_i(at, a, -1), 4, &q); if (q == n) W[s] = bd_acc_read(g, bj_i(at, b, -1), 4, &q); if (q != n) bd_fail(g_bd_bad, "\"model\": attribute counts differ"); }
            if (m->n + n > cv) { cv = (m->n + n) * 2; m->p = bd_realloc(m->p, sizeof(BdV) * (size_t)cv); m->jt = bd_realloc(m->jt, sizeof(int) * BD_K * (size_t)cv); m->w = bd_realloc(m->w, sizeof(double) * BD_K * (size_t)cv); if (rf) rf = bd_realloc(rf, sizeof(double) * (size_t)cv); }
            if (bj_get(at, "_FAT")) { double *F = bd_acc_read(g, bj_i(at, "_FAT", -1), 1, &q); if (q != n) bd_fail(g_bd_bad, "\"model\": attribute counts differ"); if (!rf) rf = BD_NEW(double, cv); memcpy(rf + m->n, F, sizeof(double) * (size_t)n); bd_free(F); }
            BD_PUSH(r->pr, r->npr, cpr); r->pr[r->npr].mesh = mi; r->pr[r->npr].prim = k; r->pr[r->npr].first = m->n; r->pr[r->npr++].n = n;
            for (int v = 0; v < n; v++) {
                const int o = m->n + v; double s = 0; m->p[o] = bv(P[3 * v], P[3 * v + 1], P[3 * v + 2]);
                for (int a = 0; a < BD_K; a++) { m->jt[o * BD_K + a] = J[a / 4] ? (int)J[a / 4][4 * v + a % 4] : 0; s += m->w[o * BD_K + a] = W[a / 4] ? W[a / 4][4 * v + a % 4] : 0; if (m->jt[o * BD_K + a] < 0 || m->jt[o * BD_K + a] >= r->nj) bd_fail(g_bd_bad, "\"model\": a vertex uses a joint that does not exist"); }
                if (s < 1e-9) { m->w[o * BD_K] = s = 1; } for (int a = 0; a < BD_K; a++) m->w[o * BD_K + a] /= s;
            }
            double *I = NULL; if (bj_get(pr->v[k], "indices")) I = bd_acc_read(g, bj_i(pr->v[k], "indices", -1), 1, &ni); else ni = n;
            if (m->nt * 3 + ni > ct) { ct = (m->nt * 3 + ni) * 2; m->t = bd_realloc(m->t, sizeof(int) * (size_t)ct); }
            for (int x = 0; x + 2 < ni; x += 3) { for (int a = 0; a < 3; a++) { const double id = I ? I[x + a] : x + a; if (id >= n) bd_fail(g_bd_bad, "\"model\": an index points past the vertices"); m->t[3 * m->nt + a] = m->n + (int)id; } m->nt++; }
            m->n += n; bd_free((void *)P); bd_free(I); for (int s = 0; s < 2; s++) { bd_free((void *)J[s]); bd_free((void *)W[s]); }
        }
    }
    if (!m->nt) bd_fail(g_bd_model_next, "\"model\": the skinned mesh has no triangles");
    r->map = BD_NEW(int, m->n); r->m = bd_weld(m, r->map); bd_mesh_update(r->m); if (rf) { r->fat = BD_NEW(double, r->m->n); for (int v = 0; v < m->n; v++) r->fat[r->map[v]] = bd_clamp(rf[v], 0, 0.1 * 3); } BdV lo, hi; bd_bounds(r->m, &lo, &hi); r->height = hi.y - lo.y; r->top = hi;
    if (r->height < 0.02 || r->height > 30) bd_fail("export the model in metres", "\"model\" is %.3f m tall in its bind pose; the unit is the metre", r->height);
    /* eixo de cada parte: da primeira junta do papel ate a primeira junta da parte seguinte */
    BdV sum[BR_N][2]; int cnt[BR_N][2]; memset(sum, 0, sizeof sum); memset(cnt, 0, sizeof cnt);
    for (int j = 0; j < r->nj; j++) { const int a = r->role[j], s = r->side[j]; if (r->jpar[j] >= 0 && r->role[r->jpar[j]] == a && r->side[r->jpar[j]] == s && r->limb[a][s].seen) continue; if (r->limb[a][s].seen) continue; r->limb[a][s].seen = 1; r->limb[a][s].a = bd_joint_bind(r, j); }
    r->vr = BD_NEW(int, r->m->n);
    for (int v = 0; v < r->m->n; v++) { int b = 0; for (int k = 1; k < BD_K; k++) if (r->m->w[v * BD_K + k] > r->m->w[v * BD_K + b]) b = k; const int j = r->m->jt[v * BD_K + b]; r->vr[v] = r->role[j] * 2 + r->side[j]; sum[r->role[j]][r->side[j]] = bv_add(sum[r->role[j]][r->side[j]], r->m->p[v]); cnt[r->role[j]][r->side[j]]++; }
    static const int nxt[BR_N] = {0, BR_SPINE, BR_CHEST, BR_NECK, BR_HEAD, 0, BR_UPARM, BR_FOREARM, BR_HAND, 0, BR_SHIN, BR_FOOT, 0, 0};
    for (int a = 1; a < BR_N; a++) for (int s = 0; s < 2; s++) {
        BdLimb *l = &r->limb[a][s]; if (!l->seen) continue; int k = nxt[a]; while (k && !r->limb[k][bd_paired(k) ? s : 0].seen) k = nxt[k];
        if (k && bv_dist(l->a, r->limb[k][bd_paired(k) ? s : 0].a) > 1e-4) l->b = r->limb[k][bd_paired(k) ? s : 0].a;
        else { const BdV c2 = cnt[a][s] ? bv_mul(sum[a][s], 1.0 / cnt[a][s]) : bv_add(l->a, bv(0, 0.1, 0)); l->b = bv_lerp(l->a, c2, 2); if (bv_dist(l->a, l->b) < 0.01) l->b = bv_add(l->a, bv(0, 0.02 * r->height, 0)); }
    }
    double rs[BR_N][2]; int rc[BR_N][2]; memset(rs, 0, sizeof rs); memset(rc, 0, sizeof rc);
    for (int v = 0; v < r->m->n; v++) { const int a = r->vr[v] / 2, s = r->vr[v] & 1; double d; const double t = bd_limb_t(&r->limb[a][s], r->m->p[v], &d); if (t > 0.2 && t < 0.8) { rs[a][s] += d; rc[a][s]++; } }
    for (int a = 1; a < BR_N; a++) for (int s = 0; s < 2; s++) r->limb[a][s].r = rc[a][s] ? rs[a][s] / rc[a][s] : 0.03 * r->height;
    bd_pose_eval(r); bd_free(n2j); bd_free(used); return r;
}

/* ----- skinning ----- */
static BdM bd_blend(const BdRig *r, const int *jt, const double *w) { BdM m = {{0}}; for (int k = 0; k < BD_K; k++) if (w[k] > 0) for (int i = 0; i < 12; i++) m.m[i] += w[k] * r->jm[jt[k]].m[i]; return m; }
static BdQ bd_blend_q(const BdRig *r, const int *jt, const double *w) {
    int b = 0; for (int k = 1; k < BD_K; k++) if (w[k] > w[b]) b = k; const BdQ pv = r->jq[jt[b]]; BdQ q = bq(0, 0, 0, 0);
    for (int k = 0; k < BD_K; k++) if (w[k] > 0) q = bq_mad(q, r->jq[jt[k]], bq_dot(pv, r->jq[jt[k]]) < 0 ? -w[k] : w[k]); return bq_norm(q);
}
/* quaternio dual da mistura; a escala das juntas entra antes, por mistura linear (as duas fases de Kavan 2008, secao 4.2) */
static BdV bd_dqs(const BdRig *r, const int *jt, const double *w, BdV p) {
    int b = 0; for (int k = 1; k < BD_K; k++) if (w[k] > w[b]) b = k; const BdQ pv = r->jq[jt[b]]; BdQ q0 = bq(0, 0, 0, 0), qe = q0; BdV ps = bv(0, 0, 0);
    for (int k = 0; k < BD_K; k++) if (w[k] > 0) {
        const BdM *m = &r->jm[jt[k]]; const BdQ q = r->jq[jt[k]]; const double s = bq_dot(pv, q) < 0 ? -w[k] : w[k]; const BdQ t = bq(0, m->m[3], m->m[7], m->m[11]);
        q0 = bq_mad(q0, q, s); qe = bq_mad(qe, bq_mul(t, q), 0.5 * s); ps = bv_mad(ps, bq_rot(bq_conj(q), bm_dir(m, p)), w[k]);
    }
    const double l = 1 / sqrt(bq_dot(q0, q0) + 1e-300); q0 = bq(q0.w * l, q0.x * l, q0.y * l, q0.z * l); qe = bq(qe.w * l, qe.x * l, qe.y * l, qe.z * l);
    const BdQ t = bq_mul(qe, bq_conj(q0)); return bv_add(bq_rot(q0, ps), bv(2 * t.x, 2 * t.y, 2 * t.z));
}
static void bd_skin(const BdRig *r, const BdMesh *m, int dqs, BdV *out) {
    for (int v = 0; v < m->n; v++) { const int *jt = m->jt + v * BD_K; const double *w = m->w + v * BD_K; if (dqs) out[v] = bd_dqs(r, jt, w, m->p[v]); else { const BdM b = bd_blend(r, jt, w); out[v] = bm_pt(&b, m->p[v]); } }
}

/* ----- animacao do arquivo ----- */
static BdJ *bd_anim_find(BdGlb *g, const char *name) { const BdJ *a = bj_get(g->root, "animations"); for (int i = 0; a && i < a->nv; i++) if (!strcmp(bj_s(a->v[i], "name", ""), name)) return a->v[i]; return NULL; }
typedef struct { int node, path, mode, n; double *t, *v; } BdChan;
typedef struct { BdChan *c; int n; double dur; } BdAnim;
static BdAnim *bd_anim_load(BdGlb *g, const BdJ *an, int nn) {
    BdAnim *a = BD_NEW(BdAnim, 1); const BdJ *ch = bj_get(an, "channels"), *sa = bj_get(an, "samplers"); a->c = BD_NEW(BdChan, ch ? ch->nv : 0);
    for (int i = 0; ch && i < ch->nv; i++) {
        const BdJ *tg = bj_get(ch->v[i], "target"), *s = bj_at(sa, bj_i(ch->v[i], "sampler", -1)); const char *p = bj_s(tg, "path", ""), *im = bj_s(s, "interpolation", "LINEAR"); BdChan c = {bj_i(tg, "node", -1), !strcmp(p, "translation") ? 0 : !strcmp(p, "rotation") ? 1 : !strcmp(p, "scale") ? 2 : 3, !strcmp(im, "STEP") ? 1 : !strcmp(im, "CUBICSPLINE") ? 2 : 0, 0, NULL, NULL}; int q;
        if (!s || c.path == 3 || c.node < 0 || c.node >= nn) continue;
        c.t = bd_acc_read(g, bj_i(s, "input", -1), 1, &c.n); c.v = bd_acc_read(g, bj_i(s, "output", -1), c.path == 1 ? 4 : 3, &q); if (!c.n || q != c.n * (c.mode == 2 ? 3 : 1)) bd_fail(g_bd_bad, "\"model\": animation with mismatched keys");
        if (c.t[c.n - 1] > a->dur) a->dur = c.t[c.n - 1];
        a->c[a->n++] = c;
    }
    return a;
}
static void bd_anim_apply(BdRig *r, const BdAnim *a, double t) {
    memcpy(r->x, r->x0, sizeof(BdXf) * (size_t)r->nn);
    for (int i = 0; a && i < a->n; i++) {
        const BdChan *c = a->c + i; const int nc = c->path == 1 ? 4 : 3, st = c->mode == 2 ? 3 : 1, mid = c->mode == 2 ? 1 : 0; int k = 0; double o[4];
        while (k + 1 < c->n && c->t[k + 1] <= t) k++;
        const double *v0 = c->v + (k * st + mid) * nc;
        if (k + 1 >= c->n || t <= c->t[k] || c->mode == 1) memcpy(o, v0, sizeof(double) * (size_t)nc);
        else {
            const double h = c->t[k + 1] - c->t[k], u = (t - c->t[k]) / h, *v1 = c->v + ((k + 1) * st + mid) * nc;
            if (c->mode == 2) for (int d = 0; d < nc; d++) { const double u2 = u * u, u3 = u2 * u; o[d] = (2 * u3 - 3 * u2 + 1) * v0[d] + (u3 - 2 * u2 + u) * h * v0[nc + d] + (3 * u2 - 2 * u3) * v1[d] + (u3 - u2) * h * v1[d - nc]; }
            else if (nc == 4) { const BdQ q = bq_slerp(bq(v0[3], v0[0], v0[1], v0[2]), bq(v1[3], v1[0], v1[1], v1[2]), u); o[0] = q.x; o[1] = q.y; o[2] = q.z; o[3] = q.w; }
            else for (int d = 0; d < 3; d++) o[d] = v0[d] + (v1[d] - v0[d]) * u;
        }
        if (c->path == 1) r->x[c->node].r = bq_norm(bq(o[3], o[0], o[1], o[2])); else if (c->path == 0) r->x[c->node].t = bv(o[0], o[1], o[2]); else r->x[c->node].s = bv(o[0], o[1], o[2]);
    }
    bd_pose_eval(r);
}
