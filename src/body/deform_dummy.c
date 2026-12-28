/* ---------- body/deform_dummy.c: bonecos simples proprios (pessoa, cachorro, ave) ----------
 * So para o teste isolado (tools/deformtest): o produto nunca entrega um deles. Cones arredondados unidos por minimo suave e poligonizados; as juntas ficam
 * nas pontas dos cones, com nomes de papeis. */
typedef struct { const char *j, *par; BdV a, b; double ra, rb; } BdCone;       /* par "": raiz; par NULL: so volume, da junta j */
static const BdCone g_bd_human[] = {
    {"hips", "", {0, .95, 0}, {0, 1.05, 0}, .110, .115}, {"spine", "hips", {0, 1.05, 0}, {0, 1.22, .01}, .118, .125}, {"chest", "spine", {0, 1.22, .01}, {0, 1.40, 0}, .125, .100},
    {"neck", "chest", {0, 1.47, -.01}, {0, 1.57, .01}, .056, .052}, {"head", "neck", {0, 1.57, .01}, {0, 1.68, 0}, .066, .088}, {"head", NULL, {0, 1.60, .070}, {0, 1.605, .092}, .024, .010},
    {"hips", NULL, {-.07, .94, -.01}, {.07, .94, -.01}, .110, .110}, {"chest", NULL, {-.075, 1.32, .01}, {.075, 1.32, .01}, .112, .112}, {"chest", NULL, {-.12, 1.42, -.01}, {.12, 1.42, -.01}, .058, .058},
    {"clavicle_l", "chest", {.03, 1.42, 0}, {.17, 1.42, -.01}, .05, .055}, {"upper_arm_l", "clavicle_l", {.17, 1.42, -.01}, {.393, 1.234, -.01}, .054, .042}, {"forearm_l", "upper_arm_l", {.393, 1.234, -.01}, {.593, 1.068, .01}, .042, .029}, {"hand_l", "forearm_l", {.593, 1.068, .01}, {.70, .979, .02}, .032, .026},
    {"thigh_l", "hips", {.09, .92, 0}, {.10, .50, .005}, .088, .058}, {"shin_l", "thigh_l", {.10, .50, .005}, {.10, .09, -.02}, .056, .036}, {"foot_l", "shin_l", {.10, .045, -.03}, {.105, .036, .14}, .042, .034}, {NULL, NULL, {0, 0, 0}, {0, 0, 0}, 0, 0}};
static const BdCone g_bd_dog[] = {
    {"hips", "", {0, .53, -.30}, {0, .54, -.12}, .085, .080}, {"spine", "hips", {0, .54, -.12}, {0, .52, .06}, .080, .100}, {"chest", "spine", {0, .52, .06}, {0, .53, .24}, .110, .095},
    {"neck", "chest", {0, .57, .26}, {0, .72, .40}, .075, .060}, {"head", "neck", {0, .74, .42}, {0, .74, .50}, .070, .055}, {"head", NULL, {0, .72, .52}, {0, .705, .62}, .038, .028}, {"head", NULL, {.05, .80, .40}, {.065, .86, .39}, .022, .008}, {"head", NULL, {-.05, .80, .40}, {-.065, .86, .39}, .022, .008},
    {"tail_1", "hips", {0, .57, -.37}, {0, .63, -.50}, .026, .020}, {"tail_2", "tail_1", {0, .63, -.50}, {0, .73, -.62}, .020, .012},
    {"upper_arm_l", "chest", {.075, .49, .20}, {.085, .33, .15}, .055, .038}, {"forearm_l", "upper_arm_l", {.085, .33, .15}, {.085, .10, .17}, .034, .020}, {"hand_l", "forearm_l", {.085, .08, .17}, {.085, .028, .21}, .022, .026},
    {"thigh_l", "hips", {.07, .50, -.30}, {.085, .32, -.22}, .070, .042}, {"shin_l", "thigh_l", {.085, .32, -.22}, {.085, .15, -.37}, .038, .020}, {"foot_l", "shin_l", {.085, .14, -.37}, {.085, .028, -.32}, .020, .025}, {NULL, NULL, {0, 0, 0}, {0, 0, 0}, 0, 0}};
static const BdCone g_bd_bird[] = {
    {"hips", "", {0, .15, -.07}, {0, .16, -.01}, .036, .046}, {"chest", "hips", {0, .16, -.01}, {0, .185, .045}, .050, .046}, {"neck", "chest", {0, .20, .06}, {0, .245, .085}, .028, .022}, {"head", "neck", {0, .255, .09}, {0, .26, .105}, .024, .021}, {"head", NULL, {0, .257, .12}, {0, .250, .150}, .009, .002},
    {"tail_1", "hips", {0, .150, -.10}, {0, .150, -.135}, .020, .010}, {"upper_arm_l", "chest", {.035, .205, .03}, {.115, .212, .000}, .017, .012}, {"forearm_l", "upper_arm_l", {.115, .212, .000}, {.225, .218, .030}, .012, .009}, {"hand_l", "forearm_l", {.225, .218, .030}, {.31, .22, .015}, .009, .005},
    {"thigh_l", "hips", {.025, .125, -.03}, {.028, .085, -.005}, .020, .011}, {"shin_l", "thigh_l", {.028, .085, -.005}, {.028, .035, -.025}, .008, .005}, {"foot_l", "shin_l", {.028, .010, -.030}, {.028, .007, .012}, .006, .005}, {NULL, NULL, {0, 0, 0}, {0, 0, 0}, 0, 0}};
typedef struct { int n, nj; BdV a[64], b[64]; double ra[64], rb[64], k; int j[64]; char nm[40][24]; int par[40]; BdV pos[40]; } BdDummy;
static double bd_round_cone(BdV p, BdV a, BdV b, double ra, double rb) { const BdV d = bv_sub(b, a); const double l2 = bv_dot(d, d), t = l2 > 0 ? bd_clamp(bv_dot(bv_sub(p, a), d) / l2, 0, 1) : 0; return bv_dist(p, bv_mad(a, d, t)) - (ra + (rb - ra) * t); }
static double bd_dummy_f(void *u, BdV p) { const BdDummy *d = u; double r = 1e9; for (int i = 0; i < d->n; i++) { const double x = bd_round_cone(p, d->a[i], d->b[i], d->ra[i], d->rb[i]), h = bd_clamp(d->k - fabs(r - x), 0, d->k) / d->k; r = (r < x ? r : x) - h * h * d->k * 0.25; } return r; }
static void bd_dummy_side(BdDummy *d, const BdCone *c, int mir) {
    char nm[24], pn[24]; snprintf(nm, sizeof nm, "%s", c->j); snprintf(pn, sizeof pn, "%s", c->par ? c->par : ""); if (mir) { nm[strlen(nm) - 1] = 'r'; const size_t l = strlen(pn); if (l > 2 && !strcmp(pn + l - 2, "_l")) pn[l - 1] = 'r'; }
    const double sx = mir ? -1 : 1; int j = -1; for (int i = 0; i < d->nj; i++) if (!strcmp(d->nm[i], nm)) j = i;
    if (j < 0) { j = d->nj++; snprintf(d->nm[j], 24, "%s", nm); d->pos[j] = bv(c->a.x * sx, c->a.y, c->a.z); d->par[j] = -1; for (int i = 0; i < j; i++) if (!strcmp(d->nm[i], pn)) d->par[j] = i; }
    d->a[d->n] = bv(c->a.x * sx, c->a.y, c->a.z); d->b[d->n] = bv(c->b.x * sx, c->b.y, c->b.z); d->ra[d->n] = c->ra; d->rb[d->n] = c->rb; d->j[d->n++] = j;
}
static BdQ bd_toward(BdV dir, BdV to, double deg) { return bq_axis(bv_cross(bv_norm(dir), to), deg * BD_PI / 180); }
/* rotacao da junta (eixos do modelo) no instante u de 0 a 1 do ciclo; which: 0 idle, 1 walk */
static BdQ bd_dummy_rot(const BdDummy *d, int j, int which, double u, int kind) {
    int role, side; bd_name_role(d->nm[j], &role, &side); if (side < 0) side = 0; const double w = 2 * BD_PI * u, ph = w + (side ? BD_PI : 0), sg = side ? -1 : 1, r = BD_PI / 180; const BdV X = bv(1, 0, 0);
    BdV dir = bv(0, -1, 0); for (int i = 0; i < d->n; i++) if (d->j[i] == j) { dir = bv_sub(d->b[i], d->a[i]); break; }
    if (kind == 0) {
        if (role == BR_UPARM) return bq_mul(bq_axis(X, (which ? 28 * sin(ph) : 0) * r), bq_axis(bv(0, 0, 1), -38 * sg * r));
        if (role == BR_FOREARM) return bd_toward(dir, bv(0, 0, 1), which ? 28 - 12 * sin(ph) : 12);
        if (role == BR_CHEST) return which ? bq_axis(bv(0, 1, 0), 6 * sin(w) * r) : bq_axis(X, -1.5 * sin(w) * r);
        if (which && role == BR_THIGH) return bq_axis(X, (-26 * sin(ph) - 4) * r);
        if (which && role == BR_SHIN) return bq_axis(X, (6 + 50 * pow(bd_clamp(cos(ph), 0, 1), 2)) * r);
        if (which && role == BR_FOOT) return bq_axis(X, -10 * sin(ph) * r);
    } else if (kind == 1) {
        const double q = role == BR_UPARM || role == BR_FOREARM ? ph + BD_PI : ph, lift = pow(bd_clamp(sin(q - 1.6), 0, 1), 2);
        if (role == BR_TAIL) return bq_axis(bv(0, 1, 0), (which ? 12 : 18) * sin(w) * r);
        if (which && (role == BR_UPARM || role == BR_THIGH)) return bq_axis(X, 20 * sin(q) * r);
        if (which && role == BR_FOREARM) return bq_axis(X, 34 * lift * r);
        if (which && role == BR_SHIN) return bq_axis(X, 26 * lift * r);
        if (which && role == BR_FOOT) return bq_axis(X, -22 * lift * r);
    } else { if (role == BR_UPARM) return bq_axis(bv(0, 0, 1), sg * (which ? 32 : 2) * sin(w) * r); if (which && role == BR_HAND) return bq_axis(bv(0, 0, 1), sg * 20 * sin(w - 0.9) * r); }
    return bq(1, 0, 0, 0);
}
static BdGlb *bd_dummy(int kind, long tris, double height) {                /* 0 pessoa, 1 cachorro, 2 ave */
    static const double hs[3] = {1.768, 0.868, 0.281}; static const BdCone *tb[3] = {g_bd_human, g_bd_dog, g_bd_bird}; const double sc = height > 0 ? height / hs[kind] : 1, H = hs[kind] * sc;
    BdDummy *d = BD_NEW(BdDummy, 1);
    for (const BdCone *c = tb[kind]; c->j; c++) bd_dummy_side(d, c, 0);
    for (const BdCone *c = tb[kind]; c->j; c++) if (!strcmp(c->j + strlen(c->j) - 2, "_l")) bd_dummy_side(d, c, 1);
    for (int i = 0; i < d->n; i++) { d->a[i] = bv_mul(d->a[i], sc); d->b[i] = bv_mul(d->b[i], sc); d->ra[i] *= sc; d->rb[i] *= sc; } for (int j = 0; j < d->nj; j++) d->pos[j] = bv_mul(d->pos[j], sc);
    d->k = 0.022 * H; BdV lo = bv(1e9, 1e9, 1e9), hi = bv(-1e9, -1e9, -1e9); for (int i = 0; i < d->n; i++) for (int e = 0; e < 2; e++) { const BdV p = e ? d->b[i] : d->a[i]; const double r = (e ? d->rb[i] : d->ra[i]) + d->k; lo = bd_vmin(lo, bv(p.x - r, p.y - r, p.z - r)); hi = bd_vmax(hi, bv(p.x + r, p.y + r, p.z + r)); }
    double cell = 0.0122 * H; BdMesh *m = NULL; for (int it = 0; it < 6; it++) { m = bd_isosurface(bd_dummy_f, d, lo, hi, cell); if (m->nt <= tris) break; cell *= sqrt((double)m->nt / tris) * 1.03; }
    bd_keep_largest(m); bd_compact(m); double ymin = 1e9; for (int i = 0; i < m->n; i++) if (m->p[i].y < ymin) ymin = m->p[i].y; for (int i = 0; i < m->n; i++) m->p[i].y -= ymin; for (int j = 0; j < d->nj; j++) d->pos[j].y -= ymin; for (int i = 0; i < d->n; i++) { d->a[i].y -= ymin; d->b[i].y -= ymin; }
    int *src; BdMesh *box = bd_boxuv(m, 0.05, &src); bd_mesh_update(m); box->p = BD_NEW(BdV, box->n); box->vn = BD_NEW(BdV, box->n); for (int v = 0; v < box->n; v++) { box->p[v] = m->p[src[v]]; box->vn[v] = m->vn[src[v]]; } m = box; double *J = BD_NEW(double, 4 * m->n), *W = BD_NEW(double, 4 * m->n), *I = BD_NEW(double, 3 * m->nt);
    for (int v = 0; v < m->n; v++) {                                                   /* pesos pela distancia aos cones, so entre a junta mais perto e as vizinhas dela */
        double dj[40], w[40], s = 0; int nr = 0; for (int j = 0; j < d->nj; j++) dj[j] = 1e9; for (int i = 0; i < d->n; i++) { const double x = bd_round_cone(m->p[v], d->a[i], d->b[i], d->ra[i], d->rb[i]); if (x < dj[d->j[i]]) dj[d->j[i]] = x; }
        for (int j = 0; j < d->nj; j++) if (dj[j] < dj[nr]) nr = j;
        for (int j = 0; j < d->nj; j++) w[j] = j == nr || d->par[j] == nr || d->par[nr] == j ? exp(-(dj[j] - dj[nr]) / (0.010 * H)) : 0;
        for (int k = 0; k < 4; k++) { int b = 0; for (int j = 1; j < d->nj; j++) if (w[j] > w[b]) b = j; const int ok = w[b] > 1e-3; J[4 * v + k] = ok ? b : 0; W[4 * v + k] = ok ? w[b] : 0; s += W[4 * v + k]; w[b] = 0; } for (int k = 0; k < 4; k++) W[4 * v + k] /= s;
    }
    for (int i = 0; i < 3 * m->nt; i++) I[i] = m->t[i];
    BdGlb *g = bd_glb_new(); BdJ *at = bj_new(BJ_OBJ), *pr = bj_new(BJ_OBJ), *me = bj_new(BJ_OBJ); bj_set(at, "POSITION", bj_num(bd_acc_v3(g, m->p, m->n, 1))); bj_set(at, "NORMAL", bj_num(bd_acc_v3(g, m->vn, m->n, 0))); bj_set(at, "TEXCOORD_0", bj_num(bd_acc_add(g, m->uv, m->n, "VEC2", 5126, 34962, 0))); bj_set(at, "JOINTS_0", bj_num(bd_acc_add(g, J, m->n, "VEC4", 5123, 34962, 0))); bj_set(at, "WEIGHTS_0", bj_num(bd_acc_add(g, W, m->n, "VEC4", 5126, 34962, 0)));
    bj_set(pr, "attributes", at); bj_set(pr, "indices", bj_num(bd_acc_add(g, I, 3 * m->nt, "SCALAR", 5125, 34963, 0))); bj_set(me, "name", bj_str("body")); bj_push(bj_need(me, "primitives", BJ_ARR), pr); bj_push(bj_need(g->root, "meshes", BJ_ARR), me);
    BdJ *sk = bj_new(BJ_OBJ), *jo = bj_new(BJ_ARR); double *ib = BD_NEW(double, 16 * d->nj);
    for (int j = 0; j < d->nj; j++) {
        BdJ *n = bj_new(BJ_OBJ); const BdV p = d->par[j] < 0 ? d->pos[j] : bv_sub(d->pos[j], d->pos[d->par[j]]); const double t[3] = {p.x, p.y, p.z}; bj_set(n, "name", bj_str(d->nm[j])); bj_set(n, "translation", bj_darr(t, 3)); bj_push(jo, bj_num(bd_node_add(g, n, d->par[j]))); ib[16 * j] = ib[16 * j + 5] = ib[16 * j + 10] = ib[16 * j + 15] = 1; ib[16 * j + 12] = -d->pos[j].x; ib[16 * j + 13] = -d->pos[j].y; ib[16 * j + 14] = -d->pos[j].z;
    }
    bj_set(sk, "joints", jo); bj_set(sk, "inverseBindMatrices", bj_num(bd_acc_add(g, ib, d->nj, "MAT4", 5126, 0, 0))); bj_push(bj_need(g->root, "skins", BJ_ARR), sk);
    BdJ *bn = bj_new(BJ_OBJ); bj_set(bn, "name", bj_str("body")); bj_set(bn, "mesh", bj_num(0)); bj_set(bn, "skin", bj_num(0)); bd_node_add(g, bn, -1);
    for (int a = 0; a < 2; a++) {
        enum { NK = 25 }; const double dur = a ? kind == 2 ? 0.5 : kind == 1 ? 0.8 : 1.0 : 2.4; BdJ *an = bj_new(BJ_OBJ), *ch = bj_need(an, "channels", BJ_ARR), *sa = bj_need(an, "samplers", BJ_ARR); bj_set(an, "name", bj_str(a ? "walk" : "idle"));
        ch = bj_get(an, "channels"); double tm[NK], q[4 * NK]; for (int k = 0; k < NK; k++) tm[k] = dur * k / (NK - 1); const int ti = bd_acc_add(g, tm, NK, "SCALAR", 5126, 0, 1);
        for (int j = 0; j < d->nj; j++) {
            double mv = 0; for (int k = 0; k < NK; k++) { const BdQ r = bd_dummy_rot(d, j, a, k == NK - 1 ? 0 : (double)k / (NK - 1), kind); q[4 * k] = r.x; q[4 * k + 1] = r.y; q[4 * k + 2] = r.z; q[4 * k + 3] = r.w; mv += 1 - fabs(r.w); } if (mv < 1e-9) continue;
            BdJ *s = bj_push(sa, bj_new(BJ_OBJ)), *c = bj_push(ch, bj_new(BJ_OBJ)), *tg = bj_new(BJ_OBJ); bj_set(s, "input", bj_num(ti)); bj_set(s, "output", bj_num(bd_acc_add(g, q, NK, "VEC4", 5126, 0, 0))); bj_set(tg, "node", bj_num(jo->v[j]->n)); bj_set(tg, "path", bj_str("rotation")); bj_set(c, "sampler", bj_num(sa->nv - 1)); bj_set(c, "target", tg);
        }
        bj_push(bj_need(g->root, "animations", BJ_ARR), an);
    }
    bd_free(d); return g;
}
