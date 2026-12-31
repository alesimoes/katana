/* ---------- studio/fivem/src.c: a geometria do .glb nos eixos do jogo ----------
 * glTF: Y para cima, frente em -Z. Jogo: Z para cima, frente em +Y: (x, y, z) vira (x, -z, y), uma rotacao, entao o lado das faces nao muda.
 * Matrizes daqui em diante: linhas r[0..2] = para onde vao os eixos, t = origem; ponto = x r[0] + y r[1] + z r[2] + t. */
typedef struct { float r[3][3], t[3]; } FvXf;
typedef struct { float p[3], n[3], t[4], uv[2]; } FvVx;
typedef struct { int mat, bone, node, level; FvVx *v; uint32_t *ix; uint32_t nv, ni; int uv, tan; } FvPrim;      /* pontos no espaco do objeto */
typedef struct { char name[64], sh[40], layer[16], col[40]; int light, img[3], blend, cut; float base[4], em[3], rough, metal; int bare; } FvMat;      /* img: cor, relevo, rugosidade e metal; bare: o arquivo nao diz nada do metal */
typedef struct { uint8_t *f; size_t n; } FvImg;
typedef struct { FvPrim *p; int np, cp; FvMat *m; int nm; FvImg *im; int nim; } FvSrc;
typedef struct { char name[64]; int parent, tag, flags, lim; FvXf w, l; float lo[3], hi[3]; } FvBone;      /* w: no objeto; l: em relacao ao pai */
typedef struct { FvBone *b; int n; } FvSkel;

static void fx_ap(const FvXf *m, const float *p, float *o) { float q[3]; for (int k = 0; k < 3; k++) q[k] = p[0] * m->r[0][k] + p[1] * m->r[1][k] + p[2] * m->r[2][k] + m->t[k]; memcpy(o, q, 12); }
static void fx_inv(const FvXf *m, const float *p, float *o) { float q[3]; for (int k = 0; k < 3; k++) q[k] = (p[0] - m->t[0]) * m->r[k][0] + (p[1] - m->t[1]) * m->r[k][1] + (p[2] - m->t[2]) * m->r[k][2]; memcpy(o, q, 12); }      /* so para matriz de giro */
static void fx_inv_dir(const FvXf *m, const float *p, float *o) { float q[3]; for (int k = 0; k < 3; k++) q[k] = p[0] * m->r[k][0] + p[1] * m->r[k][1] + p[2] * m->r[k][2]; memcpy(o, q, 12); }
static FvXf fx_id(void) { FvXf m; memset(&m, 0, sizeof m); m.r[0][0] = m.r[1][1] = m.r[2][2] = 1; return m; }
static FvXf fx_rel(const FvXf *w, const FvXf *pa) { FvXf o; fx_inv(pa, w->t, o.t); for (int i = 0; i < 3; i++) fx_inv_dir(pa, w->r[i], o.r[i]); return o; }      /* w visto de pa */
static float f3_dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void f3_cross(const float *a, const float *b, float *o) { const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0]; o[0] = x; o[1] = y; o[2] = z; }
static float f3_norm(float *a) { const float l = sqrtf(f3_dot(a, a)); if (l > 1e-20f) for (int i = 0; i < 3; i++) a[i] /= l; return l; }
static FvXf fx_node(const double *m) {      /* a matriz do no, sem escala, nos eixos do jogo */
    double c[3][3]; for (int j = 0; j < 3; j++) { double l = 0; for (int k = 0; k < 3; k++) l += m[4 * j + k] * m[4 * j + k]; l = sqrt(l); for (int k = 0; k < 3; k++) c[j][k] = l > 1e-12 ? m[4 * j + k] / l : j == k; }
    const double E[3][3] = {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}; FvXf o;      /* os eixos do jogo escritos em glTF */
    for (int i = 0; i < 3; i++) { double g[3]; for (int k = 0; k < 3; k++) g[k] = E[i][0] * c[0][k] + E[i][1] * c[1][k] + E[i][2] * c[2][k]; o.r[i][0] = (float)g[0]; o.r[i][1] = (float)-g[2]; o.r[i][2] = (float)g[1]; }
    o.t[0] = (float)m[12]; o.t[1] = (float)-m[14]; o.t[2] = (float)m[13]; return o;
}
/* numero do osso: resumo do nome em maiusculas; o osso raiz e 0 */
static int fv_tag(const char *s) { uint32_t h = 0; for (; *s; s++) { h = (h << 4) + (uint32_t)toupper((unsigned char)*s); const uint32_t g = h & 0xF0000000u; if (g) h ^= g >> 24; h &= ~g; } return (int)(h % 0xFE8F + 0x170); }
static int fk_find(const FvSkel *k, const char *n) { for (int i = 0; i < k->n; i++) if (!strcmp(k->b[i].name, n)) return i; return -1; }
static void fk_add(const FvModel *m, FvSkel *k, int node, int parent) {
    const FvNode *n = &m->n[node]; if (k->n >= FV_NODES) return;
    int me = parent; if (n->mesh < 0 && n->name[0] && fk_find(k, n->name) < 0) {
        FvBone *b = &k->b[me = k->n++]; memset(b, 0, sizeof *b); snprintf(b->name, sizeof b->name, "%s", n->name); b->parent = parent; b->w = fx_node(n->m); b->l = parent < 0 ? b->w : fx_rel(&b->w, &k->b[parent].w); b->tag = parent < 0 ? 0 : fv_tag(b->name);
    }
    for (int i = 0; i < m->nn; i++) if (m->n[i].parent == node && i != node) fk_add(m, k, i, me);
}
/* ossos = nos sem malha, a partir do chassis; os que estao fora dele passam a ser filhos dele */
static void fk_vehicle(const FvModel *m, FvSkel *k) {
    k->b = calloc(FV_NODES, sizeof *k->b); k->n = 0; if (!k->b) abort(); const FvNode *c = fv_node(m, "chassis"); if (!c) return; const int root = (int)(c - m->n); fk_add(m, k, root, -1);
    for (int i = 0; i < m->nn; i++) { int up = root, p = i, left = FV_NODES; while (up >= 0 && up != i) up = m->n[up].parent; if (up == i) continue; while (p >= 0 && p != root && left--) p = m->n[p].parent; if (p != root && m->n[i].mesh < 0 && fk_find(k, m->n[i].name) < 0) { int q = m->n[i].parent, b = -1; while (q >= 0 && (b = fk_find(k, m->n[q].name)) < 0) q = m->n[q].parent; fk_add(m, k, i, b < 0 ? 0 : b); } }
    static const struct { const char *n; float lo[3], hi[3]; } L[] = {{"door_dside_f", {0, 0, -65}, {0, 0, 0}}, {"door_dside_r", {0, 0, -65}, {0, 0, 0}}, {"door_pside_f", {0, 0, 0}, {0, 0, 65}}, {"door_pside_r", {0, 0, 0}, {0, 0, 65}}, {"bonnet", {0, 0, 0}, {55, 0, 0}}, {"boot", {-90, 0, 0}, {0, 0, 0}}};
    for (int i = 0; i < k->n; i++) {      /* giro liberado em todos; deslocamento nos que o jogo move; limite nas partes que abrem */
        FvBone *b = &k->b[i]; b->flags = 7; if (!i || !strncmp(b->name, "wheel_", 6) || !strcmp(b->name, "boot")) b->flags |= 0x70;
        for (size_t j = 0; j < sizeof L / sizeof *L; j++) if (!strcmp(b->name, L[j].n)) { b->lim = 1; b->flags |= 8; for (int a = 0; a < 3; a++) { b->lo[a] = L[j].lo[a] * .017453293f; b->hi[a] = L[j].hi[a] * .017453293f; } }
        for (int j = 0; j < k->n; j++) if (k->b[j].parent == i) { b->flags |= 0x1000; break; }
    }
}
/* tampa traseira com a dobradica embaixo (a malha fica acima do osso) desce para tras: giro positivo; a de cima sobe: negativo */
static void fk_boot(FvSkel *k, const FvSrc *g) {
    const int b = fk_find(k, "boot"); if (b < 0) return; float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (int i = 0; i < g->np; i++) if (g->p[i].bone == b) for (uint32_t v = 0; v < g->p[i].nv; v++) for (int a = 1; a < 3; a++) { lo[a] = fminf(lo[a], g->p[i].v[v].p[a] - k->b[b].w.t[a]); hi[a] = fmaxf(hi[a], g->p[i].v[v].p[a] - k->b[b].w.t[a]); }
    if (hi[2] + lo[2] > fabsf(hi[1] + lo[1])) { k->b[b].hi[0] = -k->b[b].lo[0]; k->b[b].lo[0] = 0; }
}
static void fs_free(FvSrc *g) { for (int i = 0; i < g->np; i++) { free(g->p[i].v); free(g->p[i].ix); } for (int i = 0; i < g->nim; i++) free(g->im[i].f); free(g->p); free(g->m); free(g->im); memset(g, 0, sizeof *g); }
/* passa as malhas de b para a, como nivel de distancia; materiais iguais pelo nome */
static void fs_join(FvSrc *a, FvSrc *b, int level) {
    int *to = malloc(((size_t)b->nm + 1) * sizeof *to); if (!to) abort(); const int im = a->nim; a->m = realloc(a->m, (size_t)(a->nm + b->nm + 1) * sizeof *a->m); a->im = realloc(a->im, (size_t)(a->nim + b->nim + 1) * sizeof *a->im); a->p = realloc(a->p, (size_t)(a->np + b->np + 1) * sizeof *a->p); if (!a->m || !a->im || !a->p) abort(); a->cp = a->np + b->np + 1;
    for (int i = 0; i < b->nm; i++) { int j = 0; while (j < a->nm && strcmp(a->m[j].name, b->m[i].name)) j++; if (j == a->nm) { a->m[a->nm] = b->m[i]; for (int k = 0; k < 3; k++) if (a->m[a->nm].img[k] >= 0) a->m[a->nm].img[k] += im; a->nm++; } to[i] = j; }
    memcpy(a->im + a->nim, b->im, (size_t)b->nim * sizeof *a->im); a->nim += b->nim; b->nim = 0; for (int i = 0; i < b->np; i++) { b->p[i].mat = to[b->p[i].mat]; b->p[i].level = level; a->p[a->np++] = b->p[i]; } b->np = 0; free(to); fs_free(b);
}
static void fs_normals(FvPrim *p) {
    for (uint32_t i = 0; i < p->nv; i++) memset(p->v[i].n, 0, 12);
    for (uint32_t i = 0; i + 2 < p->ni; i += 3) { FvVx *a = &p->v[p->ix[i]], *b = &p->v[p->ix[i + 1]], *c = &p->v[p->ix[i + 2]]; float u[3], w[3], n[3]; for (int k = 0; k < 3; k++) { u[k] = b->p[k] - a->p[k]; w[k] = c->p[k] - a->p[k]; } f3_cross(u, w, n); for (int k = 0; k < 3; k++) { a->n[k] += n[k]; b->n[k] += n[k]; c->n[k] += n[k]; } }
}
static void fs_tangents(FvPrim *p) {
    float (*b)[3] = calloc((size_t)p->nv + 1, sizeof *b); if (!b) abort(); for (uint32_t i = 0; i < p->nv; i++) memset(p->v[i].t, 0, 16);
    for (uint32_t i = 0; i + 2 < p->ni; i += 3) {      /* v cresce para cima na conta, como no mapa de relevo do glTF */
        FvVx *q[3] = {&p->v[p->ix[i]], &p->v[p->ix[i + 1]], &p->v[p->ix[i + 2]]}; float e[2][3], d[2][2]; for (int j = 0; j < 2; j++) { for (int k = 0; k < 3; k++) e[j][k] = q[j + 1]->p[k] - q[0]->p[k]; d[j][0] = q[j + 1]->uv[0] - q[0]->uv[0]; d[j][1] = q[0]->uv[1] - q[j + 1]->uv[1]; }
        const float dt = d[0][0] * d[1][1] - d[1][0] * d[0][1]; if (fabsf(dt) < 1e-14f) continue; const float s = dt < 0 ? -1 : 1;
        for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) { q[j]->t[k] += s * (e[0][k] * d[1][1] - e[1][k] * d[0][1]); b[p->ix[i + (uint32_t)j]][k] += s * (e[1][k] * d[0][0] - e[0][k] * d[1][0]); }
    }
    for (uint32_t i = 0; i < p->nv; i++) {
        FvVx *v = &p->v[i]; const float d = f3_dot(v->n, v->t); for (int k = 0; k < 3; k++) v->t[k] -= d * v->n[k];
        if (f3_norm(v->t) < 1e-12f) { const float ax[3] = {fabsf(v->n[0]) < .9f, fabsf(v->n[0]) >= .9f, 0}; f3_cross(ax, v->n, v->t); f3_norm(v->t); }
        float c[3]; f3_cross(v->n, v->t, c); v->t[3] = f3_dot(c, b[i]) < 0 ? -1 : 1;
    }
    free(b);
}
static int fs_tex(const StJ *r, const StJ *o, const char *k) { const StJ *t = sj_get(o, k); return t ? (int)sj_d(sj_at(sj_get(r, "textures"), (long)sj_d(t, "index", -1)), "source", -1) : -1; }
static void fs_nums(const StJ *a, float *o, int n) { if (sj_len(a) == n) for (int i = 0; i < n; i++) o[i] = (float)sj_at(a, i)->n; }
static void fs_mats(const StJ *r, FvSrc *g, int vehicle) {
    const StJ *ms = sj_get(r, "materials"); g->nm = (int)sj_len(ms); const int none = !g->nm; if (none) g->nm = 1; if (g->nm > FV_MATS) g->nm = FV_MATS; g->m = calloc((size_t)g->nm, sizeof *g->m); if (!g->m) abort();
    for (int i = 0; i < g->nm; i++) {
        const StJ *m = none ? NULL : sj_at(ms, i), *pb = sj_get(m, "pbrMetallicRoughness"), *x = sj_get(sj_get(m, "extras"), "katana"); FvMat *o = &g->m[i]; for (int k = 0; k < 4; k++) o->base[k] = 1;
        snprintf(o->name, sizeof o->name, "%s", sj_s(m, "name", "")); if (!o->name[0]) snprintf(o->name, sizeof o->name, "material_%d", i);
        fs_nums(sj_get(pb, "baseColorFactor"), o->base, 4); fs_nums(sj_get(m, "emissiveFactor"), o->em, 3); o->rough = (float)sj_d(pb, "roughnessFactor", 1); o->metal = (float)sj_d(pb, "metallicFactor", 1); o->bare = !sj_get(pb, "metallicFactor") && !sj_get(pb, "metallicRoughnessTexture");
        o->img[0] = fs_tex(r, pb, "baseColorTexture"); o->img[1] = fs_tex(r, m, "normalTexture"); o->img[2] = fs_tex(r, pb, "metallicRoughnessTexture"); const char *al = sj_s(m, "alphaMode", "OPAQUE"); o->blend = !strcmp(al, "BLEND"); o->cut = !strcmp(al, "MASK");
        o->light = (int)sj_d(x, "light_id", 0); snprintf(o->layer, sizeof o->layer, "%s", sj_s(x, "layer", "")); snprintf(o->col, sizeof o->col, "%s", sj_s(x, "gta_collision", "")); const int em = o->em[0] + o->em[1] + o->em[2] > .02f;
        const char *sh = sj_s(x, "gta", ""); const int paint = !strncmp(o->name, "paint", 5) || !strncmp(o->name, "body", 4);
        if (!sh[0]) sh = vehicle ? (o->blend ? "vehicle_vehglass" : em ? "vehicle_lightsemissive" : paint ? "vehicle_paint4" : "vehicle_mesh") : em ? (o->blend ? "emissive_alpha" : "emissive") : o->blend ? "normal_spec_alpha" : o->cut ? "normal_spec_cutout" : "normal_spec";
        if (vehicle && paint && !o->layer[0]) snprintf(o->layer, sizeof o->layer, "PRIMARY");
        snprintf(o->sh, sizeof o->sh, "%s", sh);
    }
}
/* uma primitiva do .glb nos eixos do jogo, levada pela matriz M do no; 0 = nao e de triangulos ou nao sobrou nada */
static int fs_prim(StGlb *e, const StJ *r, const uint8_t *bin, size_t nb, const StJ *q, const double *M, int nm, const char *who, FvPrim *o, FvSay *s) {
    const double C[3][3] = {{M[5] * M[10] - M[6] * M[9], M[6] * M[8] - M[4] * M[10], M[4] * M[9] - M[5] * M[8]}, {M[9] * M[2] - M[10] * M[1], M[10] * M[0] - M[8] * M[2], M[8] * M[1] - M[9] * M[0]}, {M[1] * M[6] - M[2] * M[5], M[2] * M[4] - M[0] * M[6], M[0] * M[5] - M[1] * M[4]}};
    const int flip = M[0] * C[0][0] + M[1] * C[0][1] + M[2] * C[0][2] < 0;
    const StJ *at = sj_get(q, "attributes"); StAcc P, N, U, T, I; if (sj_d(q, "mode", 4) != 4) { fv_say(s, 1, "%s: a primitive that is not triangles was left out", who); return 0; }
    if (!sg_acc(e, r, bin, nb, sj_get(at, "POSITION"), "POSITION", &P) || P.type != 3) return 0;
    const int hn = sg_acc(e, r, bin, nb, sj_get(at, "NORMAL"), "NORMAL", &N) && N.n == P.n && N.type == 3, hu = sg_acc(e, r, bin, nb, sj_get(at, "TEXCOORD_0"), "TEXCOORD_0", &U) && U.n == P.n && U.type == 2, ht = sg_acc(e, r, bin, nb, sj_get(at, "TANGENT"), "TANGENT", &T) && T.n == P.n && T.type == 4, hi = sj_get(q, "indices") && sg_acc(e, r, bin, nb, sj_get(q, "indices"), "indices", &I);
    if (sj_get(q, "indices") && !hi) return 0;
    memset(o, 0, sizeof *o); o->mat = (int)sj_d(q, "material", 0); if (o->mat < 0 || o->mat >= nm) o->mat = 0; o->uv = hu; o->nv = (uint32_t)P.n; o->ni = (uint32_t)((hi ? I.n : P.n) / 3 * 3); o->v = calloc((size_t)o->nv + 1, sizeof *o->v); o->ix = malloc(((size_t)o->ni + 1) * 4); if (!o->v || !o->ix) abort();
    for (uint32_t v = 0; v < o->nv; v++) {
        double a[3], w[3]; for (int c = 0; c < 3; c++) a[c] = sg_val(&P, v, c); for (int c = 0; c < 3; c++) w[c] = M[c] * a[0] + M[4 + c] * a[1] + M[8 + c] * a[2] + M[12 + c]; FvVx *x = &o->v[v]; x->p[0] = (float)w[0]; x->p[1] = (float)-w[2]; x->p[2] = (float)w[1];
        if (hn) { for (int c = 0; c < 3; c++) a[c] = sg_val(&N, v, c); for (int c = 0; c < 3; c++) w[c] = (C[0][c] * a[0] + C[1][c] * a[1] + C[2][c] * a[2]) * (flip ? -1 : 1); x->n[0] = (float)w[0]; x->n[1] = (float)-w[2]; x->n[2] = (float)w[1]; }
        if (hu) { x->uv[0] = (float)sg_val(&U, v, 0); x->uv[1] = (float)sg_val(&U, v, 1); }
        if (ht) { for (int c = 0; c < 3; c++) a[c] = sg_val(&T, v, c); for (int c = 0; c < 3; c++) w[c] = M[c] * a[0] + M[4 + c] * a[1] + M[8 + c] * a[2]; x->t[0] = (float)w[0]; x->t[1] = (float)-w[2]; x->t[2] = (float)w[1]; f3_norm(x->t); x->t[3] = (float)(sg_val(&T, v, 3) < 0 ? -1 : 1) * (flip ? -1 : 1); }
    }
    uint32_t w = 0; for (uint32_t t = 0; t + 2 < o->ni; t += 3) { uint32_t a[3]; for (int c = 0; c < 3; c++) a[c] = hi ? (uint32_t)sg_val(&I, t + (uint32_t)c, 0) : t + (uint32_t)c; if (a[0] >= o->nv || a[1] >= o->nv || a[2] >= o->nv || a[0] == a[1] || a[1] == a[2] || a[0] == a[2]) continue; o->ix[w] = a[0]; o->ix[w + 1] = a[flip ? 2 : 1]; o->ix[w + 2] = a[flip ? 1 : 2]; w += 3; }
    o->ni = w; if (!w) { free(o->v); free(o->ix); return 0; }
    if (!hn) fs_normals(o); for (uint32_t v = 0; v < o->nv; v++) if (f3_norm(o->v[v].n) < 1e-12f) { o->v[v].n[0] = o->v[v].n[1] = 0; o->v[v].n[2] = 1; }
    if (!ht) fs_tangents(o);
    return 1;
}
/* so triangulos; aceita nomes de osso so do esqueleto k (NULL: tudo no osso 0) */
static int fs_load(const char *path, const FvSkel *k, int vehicle, int images, FvSrc *g, FvSay *s) {
    memset(g, 0, sizeof *g); FvModel m; if (!fv_load(path, &m, s)) return 0;
    size_t n; char *f = stu_slurp(path, &n), er[200] = ""; const size_t jn = sg_u32((const uint8_t *)f + 12); StJ *r = sj_parse(f + 20, jn, er, sizeof er); const uint8_t *bin = 28 + jn <= n ? (const uint8_t *)f + 28 + jn : NULL; const size_t nb = bin ? n - 28 - jn : 0;
    fs_mats(r, g, vehicle); StGlb e; memset(&e, 0, sizeof e); int lost = 0;
    if (images) { const StJ *im = sj_get(r, "images"); g->nim = (int)sj_len(im); g->im = calloc((size_t)g->nim + 1, sizeof *g->im); if (!g->im) abort(); for (int i = 0; i < g->nim; i++) { const StJ *v = sj_at(sj_get(r, "bufferViews"), (long)sj_d(sj_at(im, i), "bufferView", -1)); const double o = sj_d(v, "byteOffset", 0), l = sj_d(v, "byteLength", 0); if (v && o >= 0 && l > 0 && o + l <= (double)nb) { g->im[i].f = malloc((size_t)l); if (!g->im[i].f) abort(); memcpy(g->im[i].f, bin + (size_t)o, (size_t)l); g->im[i].n = (size_t)l; } } }
    for (int i = 0; i < m.nn; i++) {
        if (m.n[i].mesh < 0) continue;
        int bone = 0; if (k) { int q = i; bone = -1; while (q >= 0 && (m.n[q].mesh >= 0 || (bone = fk_find(k, m.n[q].name)) < 0)) q = m.n[q].parent; if (bone < 0) { bone = 0; lost++; } }
        const StJ *ps = sj_get(sj_at(sj_get(r, "meshes"), m.n[i].mesh), "primitives");
        for (const StJ *q = ps ? ps->kid : NULL; q; q = q->next) {
            if (g->np == g->cp) { g->cp = g->cp * 2 + 64; g->p = realloc(g->p, (size_t)g->cp * sizeof *g->p); if (!g->p) abort(); }
            FvPrim *o = &g->p[g->np]; if (!fs_prim(&e, r, bin, nb, q, m.n[i].m, g->nm, m.n[i].name, o, s)) continue; o->bone = bone; o->node = i; g->np++;
        }
    }
    if (lost) fv_say(s, 1, "%d meshes hang on nothing the skeleton has and went to the chassis", lost);
    for (int i = 0; i < e.nerr && i < 8; i++) fv_say(s, 2, "%s", e.err[i]);
    fv_free(&m); sj_free(r); free(f); if (!g->np && !e.nerr) fv_say(s, 2, "%.300s has no triangles", path); return g->np > 0 && !e.nerr;
}
