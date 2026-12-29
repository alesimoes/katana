/* ---------- studio/fivem/district.c: um .glb grande (bairro, fazenda) vira mapa de mundo aberto ----------
 * O terreno e dividido em blocos; quem passa do orcamento de triangulos se divide em quatro. Malha repetida (arvore, poste) e um modelo so,
 * posto muitas vezes; o resto e cortado por bloco pelo centro de cada triangulo. Cada bloco leva seus .ydr, um .ytyp, o .ymap de perto, o
 * .ymap de longe (uma malha simplificada, pai dos objetos grandes de perto) e o .ybn da colisao. As texturas ficam em dicionarios .ytd comuns a
 * todos, cada um abaixo do limite; um desenho so usa materiais de um dicionario. */
#define FVC_EDGE 32.f      /* aresta maior que isto e partida: um triangulo nao sai longe do bloco do centro dele */
#define FVC_DRAW 60000      /* triangulos por .ydr (abaixo dos 16 MB de um arquivo) */
#define FVC_YTD (12 << 20)      /* bytes de textura por dicionario; as paginas arredondam para cima, e o limite e 16 MB */
#define FVC_BIG 6.f      /* diagonal a partir da qual um objeto repetido aparece na versao de longe */
typedef struct { double x, y, z, yaw; float block, far; int tex, tris, objects; } FvcOpt;
typedef struct { FvPrim *p; int np, uses; float lo[3], hi[3]; long tris; } FvcMesh;
typedef struct { int mesh, proto, solid, baked; FvXf x; float s[3], mid[3], diag; } FvcNode;      /* x: colunas nos eixos do jogo, com a escala */
typedef struct { int mesh, s[3], n, cell; int na, arch[8]; long tris; float lo[3], hi[3]; } FvcProto;      /* na, arch: um modelo por dicionario usado */
typedef struct { FvPrim *p; int n, cap; } FvcPrims;
typedef struct { float x, y; int kind, a; uint32_t t; int w; } FvcItem;      /* kind: 0 triangulo, 1 objeto repetido, 2 colisao */
typedef struct { int at, n; } FvcCell;
typedef struct { FvmArch a; long tris; } FvcArch;
typedef struct { FvmEnt e; int level, children; float childlod, lo[3], hi[3]; } FvcEnt;
typedef struct { FvcEnt *e; int n, cap; } FvcEnts;
typedef struct {
    FvSrc g; FvUse *u, *lu; int *bin, nbin, *none; FvcMesh *mesh; int nmesh; FvcNode *node; int nn, cn; FvcProto *proto; int np, cp; FvcPrims w; FviTris col; FvcItem *it; int nit, cit; FvcCell *cell; int ncell, ccell;
    FvcArch *arch; int na, ca; float lo[3], hi[3], spawn[3]; int has_spawn; long src_tris; double area; const char *dir, *name; FvcOpt o; FvSay *s; int files; size_t bytes;
} Fvc;
#define FVC_PUSH(p, n, cap) ((n) == (cap) ? ((cap) = (cap) * 2 + 64, (p) = realloc((p), (size_t)(cap) * sizeof *(p)), (p) ? 0 : (abort(), 0)) : 0, &(p)[(n)++])

/* ---- geometria ---- */
static void fvc_xform(const FvPrim *p, const FvXf *x, FvPrim *o) {      /* a primitiva levada ao mundo; x pode ter escala e espelho */
    float c[3][3]; f3_cross(x->r[1], x->r[2], c[0]); f3_cross(x->r[2], x->r[0], c[1]); f3_cross(x->r[0], x->r[1], c[2]); const float sg = f3_dot(x->r[0], c[0]) < 0 ? -1 : 1;
    *o = *p; o->v = malloc(((size_t)p->nv + 1) * sizeof *o->v); o->ix = malloc(((size_t)p->ni + 1) * 4); if (!o->v || !o->ix) abort();
    for (uint32_t i = 0; i < p->nv; i++) {
        const FvVx *a = &p->v[i]; FvVx *b = &o->v[i]; *b = *a; fx_ap(x, a->p, b->p); for (int k = 0; k < 3; k++) { b->n[k] = sg * (a->n[0] * c[0][k] + a->n[1] * c[1][k] + a->n[2] * c[2][k]); b->t[k] = a->t[0] * x->r[0][k] + a->t[1] * x->r[1][k] + a->t[2] * x->r[2][k]; }
        f3_norm(b->n); f3_norm(b->t); b->t[3] = a->t[3] * sg;
    }
    for (uint32_t t = 0; t + 2 < p->ni; t += 3) { o->ix[t] = p->ix[t]; o->ix[t + 1] = p->ix[t + (sg < 0 ? 2 : 1)]; o->ix[t + 2] = p->ix[t + (sg < 0 ? 1 : 2)]; }
}
static float fvc_len2(const float *a, const float *b) { float d = 0; for (int k = 0; k < 3; k++) d += (a[k] - b[k]) * (a[k] - b[k]); return d; }
/* parte as arestas longas ao meio; a regra olha so a aresta, entao os dois vizinhos cortam no mesmo ponto */
static void fvc_cut(FvPrim *p) {
    uint32_t *st = NULL, *ix = NULL; int ns = 0, cs = 0, ni = 0, ci = 0; uint32_t cv = p->nv;
    for (uint32_t t = 0; t + 2 < p->ni; t += 3) {
        for (int k = 0; k < 3; k++) *FVC_PUSH(st, ns, cs) = p->ix[t + (uint32_t)k];
        while (ns) {
            ns -= 3; const uint32_t a[3] = {st[ns], st[ns + 1], st[ns + 2]}; int e = 0; float best = 0; for (int k = 0; k < 3; k++) { const float d = fvc_len2(p->v[a[k]].p, p->v[a[(k + 1) % 3]].p); if (d > best) { best = d; e = k; } }
            if (best <= FVC_EDGE * FVC_EDGE) { for (int k = 0; k < 3; k++) *FVC_PUSH(ix, ni, ci) = a[k]; continue; }
            if (p->nv + 1 >= cv) { cv = cv * 2 + 64; p->v = realloc(p->v, (size_t)cv * sizeof *p->v); if (!p->v) abort(); }
            const uint32_t i = a[e], j = a[(e + 1) % 3], o = a[(e + 2) % 3], m = p->nv++; const FvVx *x = &p->v[i], *y = &p->v[j]; FvVx *q = &p->v[m]; for (int k = 0; k < 3; k++) { q->p[k] = (x->p[k] + y->p[k]) / 2; q->n[k] = x->n[k] + y->n[k]; q->t[k] = x->t[k] + y->t[k]; } f3_norm(q->n); f3_norm(q->t); q->t[3] = x->t[3]; for (int k = 0; k < 2; k++) q->uv[k] = (x->uv[k] + y->uv[k]) / 2;
            const uint32_t two[6] = {i, m, o, m, j, o}; for (int k = 0; k < 6; k++) *FVC_PUSH(st, ns, cs) = two[k];
        }
    }
    free(p->ix); free(st); p->ix = ix; p->ni = (uint32_t)ni;
}
static void fvc_item(Fvc *c, int kind, int a, uint32_t t, const float *x, const float *y, const float *z, int w) {
    FvcItem *i = FVC_PUSH(c->it, c->nit, c->cit); i->x = y ? (x[0] + y[0] + z[0]) / 3 : x[0]; i->y = y ? (x[1] + y[1] + z[1]) / 3 : x[1]; i->kind = kind; i->a = a; i->t = t; i->w = w;
}
/* uma primitiva ja no mundo entra na lista do mundo; item = 1: os triangulos dela vao para a divisao em blocos */
static int fvc_world(Fvc *c, FvPrim *p, int item) {
    fvc_cut(p); const int at = c->w.n; *FVC_PUSH(c->w.p, c->w.n, c->w.cap) = *p;
    for (uint32_t t = 0; item && t + 2 < p->ni; t += 3) fvc_item(c, 0, at, t, p->v[p->ix[t]].p, p->v[p->ix[t + 1]].p, p->v[p->ix[t + 2]].p, 1);
    return at;
}

/* ---- leitura do .glb: malhas uma vez so, cada no com o lugar dele ---- */
static int fvc_load(Fvc *c, const char *glb) {
    FvSay *s = c->s; size_t n; char *f = stu_slurp(glb, &n), er[200] = ""; if (!f) { fv_say(s, 2, "%.300s cannot be read", glb); return 0; }
    const uint8_t *b = (const uint8_t *)f; if (n < 28 || memcmp(b, "glTF", 4) || sg_u32(b + 4) != 2 || sg_u32(b + 12) > n - 20) { fv_say(s, 2, "%.300s is not a GLB (glTF 2.0) file", glb); free(f); return 0; }
    const size_t jn = sg_u32(b + 12); StJ *r = sj_parse(f + 20, jn, er, sizeof er); if (!r) { fv_say(s, 2, "%.300s: %s", glb, er); free(f); return 0; }
    const uint8_t *bin = 28 + jn <= n ? b + 28 + jn : NULL; const size_t nb = bin ? n - 28 - jn : 0; StGlb e; memset(&e, 0, sizeof e);
    fs_mats(r, &c->g, 0); if ((int)sj_len(sj_get(r, "materials")) > FV_MATS) fv_say(s, 1, "more than %d materials: the ones past that take the first material", FV_MATS);
    { const StJ *im = sj_get(r, "images"); c->g.nim = (int)sj_len(im); c->g.im = calloc((size_t)c->g.nim + 1, sizeof *c->g.im); if (!c->g.im) abort(); for (int i = 0; i < c->g.nim; i++) { const StJ *v = sj_at(sj_get(r, "bufferViews"), (long)sj_d(sj_at(im, i), "bufferView", -1)); const double o = sj_d(v, "byteOffset", 0), l = sj_d(v, "byteLength", 0); if (v && o >= 0 && l > 0 && o + l <= (double)nb) { c->g.im[i].f = malloc((size_t)l); if (!c->g.im[i].f) abort(); memcpy(c->g.im[i].f, bin + (size_t)o, (size_t)l); c->g.im[i].n = (size_t)l; } } }
    /* a mesma imagem posta duas vezes vira uma textura so */
    for (int i = 0; i < c->g.nm; i++) for (int k = 0; k < 3; k++) { const int a = c->g.m[i].img[k]; if (a < 0 || a >= c->g.nim || !c->g.im[a].f) continue; for (int j = 0; j < a; j++) if (c->g.im[j].n == c->g.im[a].n && !memcmp(c->g.im[j].f, c->g.im[a].f, c->g.im[a].n)) { c->g.m[i].img[k] = j; break; } }
    for (int i = 1; i < c->g.nm; i++) for (int j = 0; j < i; j++) if (!strcmp(c->g.m[i].name, c->g.m[j].name)) { const size_t l = strnlen(c->g.m[i].name, 48); snprintf(c->g.m[i].name + l, sizeof c->g.m[i].name - l, "_%d", i); break; }
    const StJ *ms = sj_get(r, "meshes"); c->nmesh = (int)sj_len(ms); c->mesh = calloc((size_t)c->nmesh + 1, sizeof *c->mesh); if (!c->mesh) abort(); double ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    { int i = 0; for (const StJ *m = ms ? ms->kid : NULL; m && i < c->nmesh; m = m->next, i++) {
        FvcMesh *o = &c->mesh[i]; fvi_zero(o->lo, o->hi); const StJ *ps = sj_get(m, "primitives"); o->p = calloc((size_t)sj_len(ps) + 1, sizeof *o->p); if (!o->p) abort();
        for (const StJ *q = ps ? ps->kid : NULL; q; q = q->next) { FvPrim *p = &o->p[o->np]; if (!fs_prim(&e, r, bin, nb, q, ID, c->g.nm, sj_s(m, "name", "mesh"), p, s)) continue; o->np++; o->tris += p->ni / 3; for (uint32_t v = 0; v < p->nv; v++) fvi_wide(o->lo, o->hi, p->v[v].p); }
    } }
    const StJ *no = sj_get(r, "nodes"), *w = NULL; const int nn = (int)sj_len(no); const StJ **node = calloc((size_t)nn + 1, sizeof *node); int *up = malloc(((size_t)nn + 1) * sizeof *up); double (*M)[16] = malloc(((size_t)nn + 1) * sizeof *M); if (!node || !up || !M) abort();
    { int i = 0; for (const StJ *q = no ? no->kid : NULL; q && i < nn; q = q->next, i++) { node[i] = q; up[i] = -1; sg_m4(q, M[i]); if (!w) w = sj_get(sj_get(q, "extras"), "world"); } }
    for (int i = 0; i < nn; i++) { const StJ *k = sj_get(node[i], "children"); for (const StJ *q = k ? k->kid : NULL; q; q = q->next) if (q->n >= 0 && q->n < nn && (int)q->n != i) up[(int)q->n] = i; }
    for (int i = 0; i < nn; i++) {
        const int mesh = (int)sj_d(node[i], "mesh", -1); if (mesh < 0 || mesh >= c->nmesh || !c->mesh[mesh].np) continue;
        double m[16]; memcpy(m, M[i], sizeof m); for (int p = up[i], left = 256; p >= 0 && left--; p = up[p]) { double o[16]; fv_mul(M[p], m, o); memcpy(m, o, sizeof m); }
        FvcNode *q = FVC_PUSH(c->node, c->nn, c->cn); memset(q, 0, sizeof *q); q->mesh = mesh; q->proto = -1; const StJ *so = sj_get(sj_get(node[i], "extras"), "solid"); q->solid = so && so->t == SJ_BOOL ? so->n != 0 : -1;
        /* colunas no jogo: (x, y, z) do glTF vira (x, -z, y), e o eixo y do jogo e o -z do glTF */
        const int col[3] = {0, 2, 1}; const double sg[3] = {1, -1, 1}; for (int a = 0; a < 3; a++) { const double *v = m + 4 * col[a]; const float g[3] = {(float)(sg[a] * v[0]), (float)(-sg[a] * v[2]), (float)(sg[a] * v[1])}; fvi_turn(c->o.yaw, g, q->x.r[a]); }
        { const float t[3] = {(float)m[12], (float)-m[14], (float)m[13]}; fvi_turn(c->o.yaw, t, q->x.t); }
        const FvcMesh *h = &c->mesh[mesh]; float lo[3], hi[3]; fvi_zero(lo, hi); for (int k = 0; k < 8; k++) { float p[3] = {k & 1 ? h->hi[0] : h->lo[0], k & 2 ? h->hi[1] : h->lo[1], k & 4 ? h->hi[2] : h->lo[2]}; fx_ap(&q->x, p, p); fvi_wide(lo, hi, p); }
        q->diag = sqrtf(fvc_len2(lo, hi)); for (int a = 0; a < 3; a++) { q->mid[a] = (lo[a] + hi[a]) / 2; c->lo[a] = fminf(c->lo[a], lo[a]); c->hi[a] = fmaxf(c->hi[a], hi[a]); } c->mesh[mesh].uses++; c->src_tris += h->tris;
    }
    free(node); free(up); free(M);
    /* colisao: os solidos exatos do .glb, quando ha, mais as malhas marcadas; sem solidos, toda malha que nao seja vidro nem folha */
    const StJ *co = sj_get(w, "colliders"), *sp = sj_get(w, "spawn"), *ms2 = sj_get(r, "materials"); const int exact = sj_len(co) > 0;
    int *mat = calloc((size_t)c->g.nm + 1, sizeof *mat), *soft = calloc((size_t)c->g.nm + 1, sizeof *soft); if (!mat || !soft) abort();
    for (int i = 0; i < c->g.nm; i++) { const FvMat *m = &c->g.m[i]; mat[i] = fvi_surface(sj_s(sj_get(sj_at(ms2, i), "extras"), "surface", "")); soft[i] = m->blend || m->cut || strstr(m->name, "water") || strstr(m->name, "foliage") || strstr(m->name, "leaf"); }
    FviPlan *plan = calloc(1, sizeof *plan); FviPoly *buf = malloc(FVI_POLYS * sizeof *buf); if (!plan || !buf) abort(); plan->nr = 1; for (const StJ *q = co ? co->kid : NULL; q; q = q->next) fvi_shape(plan, q, buf);
    for (int i = 0; i < plan->col[0].n; i++) { FviTri *t = &plan->col[0].t[i]; for (int k = 0; k < 3; k++) { fvi_turn(c->o.yaw, t->p[k], t->p[k]); fvi_wide(c->lo, c->hi, t->p[k]); } fvi_tri(&c->col, t->p[0], t->p[1], t->p[2], t->mat); }
    for (int i = 0; i < c->nn; i++) {
        const FvcNode *q = &c->node[i]; const FvcMesh *h = &c->mesh[q->mesh]; if (q->solid == 0 || (exact && q->solid != 1)) continue;
        for (int j = 0; j < h->np; j++) { if (q->solid != 1 && soft[h->p[j].mat]) continue; FvPrim o; fvc_xform(&h->p[j], &q->x, &o); for (uint32_t t = 0; t + 2 < o.ni; t += 3) fvi_tri(&c->col, o.v[o.ix[t]].p, o.v[o.ix[t + 1]].p, o.v[o.ix[t + 2]].p, (uint64_t)mat[o.mat]); free(o.v); free(o.ix); }
    }
    if (sp && sj_len(sp) == 3) { const float p[3] = {fvi_num(sp, 0), -fvi_num(sp, 2), fvi_num(sp, 1)}; fvi_turn(c->o.yaw, p, c->spawn); c->has_spawn = 1; }
    free(plan->col[0].t); free(plan); free(buf); free(mat); free(soft);
    for (int i = 0; i < e.nerr && i < 8; i++) fv_say(s, 2, "%s", e.err[i]);
    sj_free(r); free(f); if (!c->nn && !e.nerr) fv_say(s, 2, "%.300s has no triangles", glb); return c->nn > 0 && !e.nerr;
}

/* ---- objetos repetidos: mesma malha e mesma escala, so girada e posta, 3 vezes ou mais ---- */
static void fvc_split(Fvc *c) {
    for (int i = 0; i < c->nn; i++) {
        FvcNode *q = &c->node[i]; const FvcMesh *h = &c->mesh[q->mesh]; float x[3]; for (int a = 0; a < 3; a++) q->s[a] = sqrtf(f3_dot(q->x.r[a], q->x.r[a]));
        f3_cross(q->x.r[1], q->x.r[2], x); int rigid = q->s[0] > 1e-4f && q->s[1] > 1e-4f && q->s[2] > 1e-4f && f3_dot(q->x.r[0], x) > 0; for (int a = 0; rigid && a < 3; a++) rigid = fabsf(f3_dot(q->x.r[a], q->x.r[(a + 1) % 3])) < 1e-3f * q->s[a] * q->s[(a + 1) % 3];
        if (!rigid || h->uses < 3 || q->diag > c->o.block || h->tris > FVC_DRAW) continue;
        const int k[3] = {(int)(q->s[0] * 500 + .5f), (int)(q->s[1] * 500 + .5f), (int)(q->s[2] * 500 + .5f)}; int p = 0; while (p < c->np && (c->proto[p].mesh != q->mesh || memcmp(c->proto[p].s, k, sizeof k))) p++;
        if (p == c->np) { FvcProto *o = FVC_PUSH(c->proto, c->np, c->cp); memset(o, 0, sizeof *o); o->mesh = q->mesh; memcpy(o->s, k, sizeof k); o->tris = h->tris; } q->proto = p; c->proto[p].n++;
    }
    for (int i = 0; i < c->nn; i++) {
        FvcNode *q = &c->node[i]; if (q->proto >= 0 && c->proto[q->proto].n >= 3) { fvc_item(c, 1, i, 0, q->mid, NULL, NULL, (int)c->proto[q->proto].tris); continue; }
        q->proto = -1; q->baked = 1; const FvcMesh *h = &c->mesh[q->mesh]; for (int j = 0; j < h->np; j++) { FvPrim o; fvc_xform(&h->p[j], &q->x, &o); fvc_world(c, &o, 1); }
    }
    for (int i = 0; i < c->col.n; i++) fvc_item(c, 2, i, 0, c->col.t[i].p[0], c->col.t[i].p[1], c->col.t[i].p[2], 0);
}

/* ---- divisao em blocos ---- */
static int fvc_part(FvcItem *it, int n, int axis, float at) { int i = 0; for (int j = 0; j < n; j++) if ((axis ? it[j].y : it[j].x) < at) { const FvcItem t = it[i]; it[i] = it[j]; it[j] = t; i++; } return i; }
static void fvc_quad(Fvc *c, int at, int n, float x0, float y0, float size) {
    if (!n) return; long w = 0; for (int i = at; i < at + n; i++) w += c->it[i].w;
    if (w > c->o.tris && size >= 64) {
        const float h = size / 2; const int a = fvc_part(c->it + at, n, 0, x0 + h), b = fvc_part(c->it + at, a, 1, y0 + h), d = fvc_part(c->it + at + a, n - a, 1, y0 + h);
        fvc_quad(c, at, b, x0, y0, h); fvc_quad(c, at + b, a - b, x0, y0 + h, h); fvc_quad(c, at + a, d, x0 + h, y0, h); fvc_quad(c, at + a + d, n - a - d, x0 + h, y0 + h, h); return;
    }
    FvcCell *o = FVC_PUSH(c->cell, c->ncell, c->ccell); o->at = at; o->n = n; if (w > c->o.tris) fv_say(c->s, 1, "a block of %.0f m has %ld triangles, above the budget of %d: lighter models, or more room between them", size, w, c->o.tris);
}
static void fvc_grid(Fvc *c) {
    const float B = c->o.block; const int nx = (int)((c->hi[0] - c->lo[0]) / B) + 1, ny = (int)((c->hi[1] - c->lo[1]) / B) + 1; int at = 0;
    for (int x = 0; x < nx; x++) { const int a = x == nx - 1 ? c->nit - at : fvc_part(c->it + at, c->nit - at, 0, c->lo[0] + (float)(x + 1) * B); int in = at; for (int y = 0; y < ny; y++) { const int k = y == ny - 1 ? at + a - in : fvc_part(c->it + in, at + a - in, 1, c->lo[1] + (float)(y + 1) * B); fvc_quad(c, in, k, c->lo[0] + (float)x * B, c->lo[1] + (float)y * B, B); in += k; } at += a; }
}

/* orcamento de objetos: em cada bloco, os repetidos mais leves alem do limite passam a fazer parte da malha dele (kind 3) */
static void fvc_budget(Fvc *c) {
    const int room = c->o.objects > 24 ? c->o.objects - 12 : c->o.objects / 2; int *places = calloc((size_t)c->np + 1, sizeof *places); uint8_t *seen = calloc((size_t)c->nbin + 1, 1); if (!places || !seen) abort();
    for (int i = 0; i < c->np; i++) { const FvcMesh *h = &c->mesh[c->proto[i].mesh]; memset(seen, 0, (size_t)c->nbin + 1); for (int j = 0; j < h->np; j++) { const int b = c->bin[h->p[j].mat]; if (b >= 0 && !seen[b]) { seen[b] = 1; places[i]++; } } }
    for (int b = 0; b < c->ncell; b++) {
        FvcItem *it = c->it + c->cell[b].at; int total = 0; for (int i = 0; i < c->cell[b].n; i++) if (it[i].kind == 1) total += places[c->node[it[i].a].proto];
        while (total > room) { int best = -1; for (int i = 0; i < c->cell[b].n; i++) if (it[i].kind == 1 && (best < 0 || it[i].w < it[best].w)) best = i; if (best < 0) break; it[best].kind = 3; total -= places[c->node[it[best].a].proto]; }
    }
    free(places); free(seen);
}

/* ---- texturas: um dicionario so ate o limite; o material vai inteiro para um deles ---- */
static size_t fvc_texbytes(const FvTex *t) { size_t n = 0; for (int i = 0, lv = ft_levels(t->w, t->h); i < lv; i++) n += ft_size(t->w >> i, t->h >> i, t->alpha); return n; }
static int fvc_textures(Fvc *c) {
    FvSay *s = c->s; FvTexs tx = {0}; char er[200] = "", q[90], nm[64]; const int M = c->g.nm;
    int cp = 0; for (int i = 0; i < c->nmesh; i++) for (int j = 0; c->mesh[i].uses && j < c->mesh[i].np; j++) *FVC_PUSH(c->g.p, c->g.np, cp) = c->mesh[i].p[j];      /* copia rasa: so para saber quais materiais sao usados */
    c->u = calloc((size_t)M + 1, sizeof *c->u); c->lu = calloc((size_t)M + 1, sizeof *c->lu); c->bin = calloc((size_t)M + 1, sizeof *c->bin); c->none = calloc((size_t)M + 1, sizeof *c->none); if (!c->u || !c->lu || !c->bin || !c->none) abort();
    fh_uses(&c->g, c->name, 0, NULL, c->u, &tx, s);
    for (int i = 0; i < tx.n; i++) { FvTex *t = &tx.t[i]; while (t->w > c->o.tex || t->h > c->o.tex) { const int w = t->w > 4 ? t->w / 2 : 4, h = t->h > 4 ? t->h / 2 : 4; uint8_t *p = malloc((size_t)w * (size_t)h * 4); if (!p) abort(); ft_scale(t->px, t->w, t->h, p, w, h, t->linear); free(t->px); t->px = p; t->w = w; t->h = h; } }
    typedef struct { char *in; size_t bytes; } Bin; Bin *b = calloc((size_t)M + 1, sizeof *b); if (!b) abort();
    for (int m = 0; m < M; m++) {
        c->bin[m] = -1; int used = 0; for (int p = 0; p < c->g.np; p++) used |= c->g.p[p].mat == m; if (!used) continue;
        const char *names[4] = {c->u[m].diff, c->u[m].diff2, c->u[m].bump, c->u[m].spec}; int t[4]; for (int k = 0; k < 4; k++) t[k] = names[k][0] ? ft_find(&tx, names[k]) : -1;
        int j = 0; for (;; j++) { if (j == c->nbin) { b[j].in = calloc((size_t)tx.n + 1, 1); if (!b[j].in) abort(); c->nbin++; } size_t add = 0; for (int k = 0; k < 4; k++) if (t[k] >= 0 && !b[j].in[t[k]]) add += fvc_texbytes(&tx.t[t[k]]); if (!b[j].bytes || b[j].bytes + add <= FVC_YTD) { b[j].bytes += add; break; } }
        for (int k = 0; k < 4; k++) if (t[k] >= 0) b[j].in[t[k]] = 1; c->bin[m] = j;
    }
    for (int j = 0; j < c->nbin; j++) {
        FvTexs one = {0}; one.t = calloc((size_t)tx.n + 1, sizeof *one.t); if (!one.t) abort(); for (int i = 0; i < tx.n; i++) if (b[j].in[i]) one.t[one.n++] = tx.t[i];
        snprintf(q, sizeof q, "stream/%s_t%d.ytd", c->name, j); const size_t n = ft_dict(&one, stu_path(c->dir, q), er, sizeof er); if (!n) fv_say(s, 2, "%s: %s", q, er); c->files++; c->bytes += n; free(one.t); free(b[j].in);
    }
    /* a versao de longe: uma imagem pequena por material, todas num dicionario so */
    FvTexs far = {0}; snprintf(nm, sizeof nm, "%s_ln", c->name); ft_flat(&far, nm, 128, 128, 255, 255, 1); snprintf(nm, sizeof nm, "%s_ls", c->name); ft_flat(&far, nm, 20, 40, 0, 255, 1);
    for (int m = 0; m < M; m++) {
        FvUse *o = &c->lu[m]; const int cut = c->g.m[m].cut; o->s = fh_find(cut ? "normal_spec_cutout" : "default"); o->mdc[0] = o->mdc[1] = o->mdc[2] = 1; if (c->bin[m] < 0) continue;
        snprintf(o->diff, sizeof o->diff, "%s_l%d", c->name, m); if (cut) { snprintf(o->bump, sizeof o->bump, "%s_ln", c->name); snprintf(o->spec, sizeof o->spec, "%s_ls", c->name); }
        const int k = ft_find(&tx, c->u[m].diff); if (k < 0) { ft_flat(&far, o->diff, 128, 128, 128, 255, 0); continue; }
        const FvTex *a = &tx.t[k]; const int w = a->w < 64 ? a->w : 64, h = a->h < 64 ? a->h : 64; FvTex *t = ft_add(&far, o->diff, w, h, 0); ft_scale(a->px, a->w, a->h, t->px, w, h, 0); t->alpha = cut && a->alpha;
    }
    snprintf(q, sizeof q, "stream/%s_lod.ytd", c->name); const size_t n = ft_dict(&far, stu_path(c->dir, q), er, sizeof er); if (!n) fv_say(s, 2, "%s: %s", q, er); c->files++; c->bytes += n;
    fv_say(s, 0, "textures: %d in %d shared dictionaries of at most %d MB, and one small for the far level", tx.n, c->nbin, FVC_YTD >> 20);
    free(b); ft_free(&tx); ft_free(&far); free(c->g.p); c->g.p = NULL; c->g.np = 0; return !s->bad;
}

/* ---- um desenho: os triangulos pedidos viram .ydr e a descricao dele ---- */
static int fvc_drawable(Fvc *c, const char *file, FvPrim *p, int np, const FvUse *u, uint32_t txd, float lod) {      /* devolve o indice do modelo, ou -1 */
    FvSrc g = c->g; g.p = p; g.np = np; FvLod l[4]; memset(l, 0, sizeof l); fdl_make(&g, NULL, 0, -1, NULL, c->none, &l[0]); FvSols none = {0}; char q[96], er[200] = ""; FgDone d; const float dist[4] = {lod, lod, lod, lod};
    FvcArch *a = FVC_PUSH(c->arch, c->na, c->ca); memset(a, 0, sizeof *a); snprintf(q, sizeof q, "stream/%s.ydr", file);
    if (!fg_ydr(stu_path(c->dir, q), file, &g, u, l, &none, dist, NULL, a->a.lo, a->a.hi, &d, er, sizeof er)) { fv_say(c->s, 2, "%s: %s", q, er); c->na--; fdl_free(&l[0]); return -1; }
    fdl_free(&l[0]); c->files++; c->bytes += d.bytes; a->tris = d.tris; a->a.name = a->a.asset = fr_hash(file); a->a.txd = txd; a->a.type = 2; a->a.lod = lod; a->a.flags = FVI_STILL; fvi_ball(&a->a); return c->na - 1;
}
typedef struct { int prim; uint32_t t; float k; } FvcRef;
static int fvc_bykey(const void *a, const void *b) { const FvcRef *x = a, *y = b; return x->k < y->k ? -1 : x->k > y->k ? 1 : x->prim != y->prim ? x->prim - y->prim : x->t < y->t ? -1 : x->t > y->t; }
static int fvc_byprim(const void *a, const void *b) { const FvcRef *x = a, *y = b; return x->prim != y->prim ? x->prim - y->prim : x->t < y->t ? -1 : x->t > y->t; }
/* triangulos do mundo para primitivas proprias, medidas a partir de o */
static int fvc_gather(const Fvc *c, const FvcRef *r, int n, const float *o, FvPrim **out) {
    FvPrim *p = NULL; int np = 0, cp = 0;
    for (int i = 0; i < n;) {
        int j = i; while (j < n && r[j].prim == r[i].prim) j++; const FvPrim *q = &c->w.p[r[i].prim]; FvPrim *x = FVC_PUSH(p, np, cp); *x = *q; x->level = 0; x->bone = 0; x->ni = 0; x->nv = 0;
        x->v = malloc(((size_t)q->nv + 1) * sizeof *x->v); x->ix = malloc(((size_t)(j - i) * 3 + 1) * 4); uint32_t *to = malloc(((size_t)q->nv + 1) * 4); if (!x->v || !x->ix || !to) abort(); memset(to, 255, ((size_t)q->nv + 1) * 4);
        for (; i < j; i++) for (int k = 0; k < 3; k++) { const uint32_t a = q->ix[r[i].t + (uint32_t)k]; if (to[a] == UINT32_MAX) { to[a] = x->nv; x->v[x->nv] = q->v[a]; for (int d = 0; d < 3; d++) x->v[x->nv].p[d] -= o[d]; x->nv++; } x->ix[x->ni++] = to[a]; }
        free(to);
    }
    *out = p; return np;
}
static void fvc_drop_prims(FvPrim *p, int n) { for (int i = 0; i < n; i++) { free(p[i].v); free(p[i].ix); } free(p); }
static FvcEnt *fvc_ent(FvcEnts *l, const FvcArch *a, const float *pos, const float *q, int level, const FvcOpt *o) {      /* q: giro do objeto; o arquivo guarda o inverso */
    FvcEnt *e = FVC_PUSH(l->e, l->n, l->cap); memset(e, 0, sizeof *e); e->e.arch = a->a.name; e->e.flags = FVI_SHADOW | 32; e->e.lod = a->a.lod; e->e.parent = -1; e->level = level;
    const float org[3] = {(float)o->x, (float)o->y, (float)o->z}; for (int k = 0; k < 3; k++) e->e.pos[k] = pos[k] + org[k]; if (q) { for (int k = 0; k < 3; k++) e->e.rot[k] = -q[k]; e->e.rot[3] = q[3]; } else e->e.rot[3] = 1;
    fvi_zero(e->lo, e->hi); const float *r = q; for (int i = 0; i < 8; i++) { float v[3] = {i & 1 ? a->a.hi[0] : a->a.lo[0], i & 2 ? a->a.hi[1] : a->a.lo[1], i & 4 ? a->a.hi[2] : a->a.lo[2]}; if (r) { float x[3], y[3]; f3_cross(r, v, x); for (int k = 0; k < 3; k++) x[k] += r[3] * v[k]; f3_cross(r, x, y); for (int k = 0; k < 3; k++) v[k] += 2 * y[k]; } for (int k = 0; k < 3; k++) v[k] += e->e.pos[k]; fvi_wide(e->lo, e->hi, v); }
    return e;
}

/* ---- .ymap de um bloco: rage como o jogo le, com o pai de longe ---- */
static int fvc_ymap(const char *path, const char *name, const char *parent, int lodmap, const FvcEnts *l, const char *phys, char *err, size_t cap) {
    FvmOut *o = calloc(1, sizeof *o); uint32_t *p = calloc((size_t)l->n + 1, 4); if (!o || !p) abort(); FvmRec root = fvm_rec("CMapData"); fvm_put(o, &root); float lo[3], hi[3], slo[3], shi[3]; fvi_zero(lo, hi); fvi_zero(slo, shi);
    for (int i = 0; i < l->n; i++) {
        const FvcEnt *q = &l->e[i]; FvmRec e = fvm_rec("CEntityDef"); fvm_ent(&e, &q->e); fvm_u(&e, "lodLevel", (uint32_t)q->level); fvm_u(&e, "parentIndex", (uint32_t)q->e.parent); fvm_u(&e, "numChildren", (uint32_t)q->children); fvm_f(&e, "childLodDist", q->childlod); p[i] = fvm_put(o, &e);
        for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], q->lo[k]); hi[k] = fmaxf(hi[k], q->hi[k]); slo[k] = fminf(slo[k], q->lo[k] - q->e.lod); shi[k] = fmaxf(shi[k], q->hi[k] + q->e.lod); }
    }
    fvm_ptrs(o, &root, "entities", p, l->n);
    if (phys) { uint8_t h[4]; fvm_le(h, fr_hash(phys)); fvm_list(&root, "physicsDictionaries", fvm_add(o, 0x4A, h, 4, 1), 1); }
    fvm_u(&root, "name", fr_hash(name)); if (parent) fvm_u(&root, "parent", fr_hash(parent)); fvm_u(&root, "flags", lodmap ? 2 : 0); fvm_u(&root, "contentFlags", (lodmap ? 2u : 1u) | (phys ? 64u : 0));
    fvm_v(&root, "streamingExtentsMin", slo, 3); fvm_v(&root, "streamingExtentsMax", shi, 3); fvm_v(&root, "entitiesExtentsMin", lo, 3); fvm_v(&root, "entitiesExtentsMax", hi, 3); memcpy(o->b[0].d.p, root.b, (size_t)root.s->size);
    const size_t n = fvm_save(o, "rage__fwInstancedMapData CLODLight CDistantLODLight CBlockDesc CMapData CEntityDef", path, err, cap); free(o); free(p); return n != 0;
}
static int fvc_ytyp(const char *path, const char *name, const FvcArch *a, int n, char *err, size_t cap) {
    FvmTypes t; memset(&t, 0, sizeof t); t.a = calloc((size_t)n + 1, sizeof *t.a); if (!t.a) abort(); for (int i = 0; i < n; i++) t.a[i] = a[i].a; t.na = n; t.name = fr_hash(name); const size_t k = fvm_ytyp(&t, path, err, cap); free(t.a); return k != 0;
}

/* ---- a versao de longe: pontos juntados numa grade; quanto maior a celula, menos triangulos ---- */
typedef struct { FvVx v[3]; int mat; } FvcFace;
typedef struct { int64_t k[3]; int i; } FvcKey;
static int fvc_kcmp(const void *a, const void *b) { const FvcKey *x = a, *y = b; for (int k = 0; k < 3; k++) if (x->k[k] != y->k[k]) return x->k[k] < y->k[k] ? -1 : 1; return x->i - y->i; }
static int fvc_simplify(const FvcFace *f, int n, const float *org, int budget, FvPrim **out, int nm, float *used) {
    FvcKey *q = malloc(((size_t)n * 3 + 1) * sizeof *q), *t = malloc(((size_t)n + 1) * sizeof *t); int *cl = malloc(((size_t)n * 3 + 1) * sizeof *cl); float (*pos)[3] = malloc(((size_t)n * 3 + 1) * 12); if (!q || !t || !cl || !pos) abort(); int kept = 0; float cell = .5f;
    for (;; cell *= 2) {
        for (int i = 0; i < 3 * n; i++) { const float *p = f[i / 3].v[i % 3].p; for (int k = 0; k < 3; k++) q[i].k[k] = (int64_t)floorf(p[k] / cell); q[i].i = i; } qsort(q, (size_t)n * 3, sizeof *q, fvc_kcmp);
        int nc = 0; for (int i = 0; i < 3 * n;) { int j = i; double s[3] = {0}; while (j < 3 * n && !memcmp(q[j].k, q[i].k, sizeof q[i].k)) { for (int k = 0; k < 3; k++) s[k] += f[q[j].i / 3].v[q[j].i % 3].p[k]; cl[q[j].i] = nc; j++; } for (int k = 0; k < 3; k++) pos[nc][k] = (float)(s[k] / (j - i)); nc++; i = j; }
        kept = 0; for (int i = 0; i < n; i++) { const int *c = cl + 3 * i; if (c[0] == c[1] || c[1] == c[2] || c[0] == c[2]) continue; const int m = c[0] < c[1] ? (c[0] < c[2] ? 0 : 2) : (c[1] < c[2] ? 1 : 2); for (int k = 0; k < 3; k++) t[kept].k[k] = c[(m + k) % 3]; t[kept++].i = i; }
        qsort(t, (size_t)kept, sizeof *t, fvc_kcmp); int u = 0; for (int i = 0; i < kept; i++) if (!u || memcmp(t[i].k, t[u - 1].k, sizeof t[i].k)) t[u++] = t[i]; kept = u;
        if (kept <= budget || cell >= 16) break;
    }
    FvPrim *p = calloc((size_t)nm + 1, sizeof *p); if (!p) abort(); int np = 0;
    for (int m = 0; m < nm; m++) {
        int cnt = 0; for (int i = 0; i < kept; i++) cnt += f[t[i].i].mat == m; if (!cnt) continue; FvPrim *x = &p[np++]; x->mat = m; x->uv = 1; x->v = malloc(((size_t)cnt * 3 + 1) * sizeof *x->v); x->ix = malloc(((size_t)cnt * 3 + 1) * 4); if (!x->v || !x->ix) abort();
        for (int i = 0; i < kept; i++) if (f[t[i].i].mat == m) for (int k = 0; k < 3; k++) { const int a = t[i].i; FvVx v = f[a].v[k]; for (int d = 0; d < 3; d++) v.p[d] = pos[cl[3 * a + k]][d] - org[d]; x->v[x->nv] = v; x->ix[x->ni++] = x->nv++; }
        fs_normals(x); for (uint32_t v = 0; v < x->nv; v++) if (f3_norm(x->v[v].n) < 1e-12f) x->v[v].n[2] = 1; fs_tangents(x);
    }
    *used = cell; free(q); free(t); free(cl); free(pos); *out = p; return np;
}

/* ---- os blocos ---- */
typedef struct { char (*map)[40], (*types)[40]; int nm, ntyp; char (*typ)[40]; int hd, lod, ybn, ents, demoted, props; long tris, lodtris, faces; } FvcDone;
static int fvc_quat(const FvcNode *n, float *q) { FvXf r = n->x; for (int a = 0; a < 3; a++) for (int k = 0; k < 3; k++) r.r[a][k] /= n->s[a]; fx_quat(&r, q); const float l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); for (int k = 0; k < 4; k++) q[k] /= l; return 1; }
static void fvc_block(Fvc *c, int id, FvcDone *D) {
    const FvcCell *cell = &c->cell[id]; const FvcItem *it = c->it + cell->at; char nm[40], lodnm[48], file[64], q[96], er[200] = ""; snprintf(nm, sizeof nm, "%s_b%03d", c->name, id); snprintf(lodnm, sizeof lodnm, "%s_lod", nm);
    const float near = fmaxf(250, 2.5f * c->o.block), far = fmaxf(c->o.far, near + 200); float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    int nref = 0, cref = 0, nin = 0, cin = 0; FvcRef *ref = NULL; FvcItem *in = NULL; FviTris col = {0};
    for (int i = 0; i < cell->n; i++) {
        if (it[i].kind == 0) { FvcRef *r = FVC_PUSH(ref, nref, cref); r->prim = it[i].a; r->t = it[i].t; const FvPrim *p = &c->w.p[r->prim]; for (int k = 0; k < 3; k++) fvi_wide(lo, hi, p->v[p->ix[r->t + (uint32_t)k]].p); }
        else if (it[i].kind == 1) { *FVC_PUSH(in, nin, cin) = it[i]; fvi_wide(lo, hi, c->node[it[i].a].mid); }
        else if (it[i].kind == 2) { const FviTri *t = &c->col.t[it[i].a]; fvi_tri(&col, t->p[0], t->p[1], t->p[2], t->mat); }
    }
    for (int i = 0; i < cell->n; i++) if (it[i].kind == 3) {      /* acima do orcamento de objetos: entra na malha do bloco */
        const FvcNode *n = &c->node[it[i].a]; const FvcMesh *h = &c->mesh[n->mesh];
        for (int j = 0; j < h->np; j++) { FvPrim o; fvc_xform(&h->p[j], &n->x, &o); const int at = fvc_world(c, &o, 0); const FvPrim *p = &c->w.p[at]; for (uint32_t t = 0; t + 2 < p->ni; t += 3) { FvcRef *r = FVC_PUSH(ref, nref, cref); r->prim = at; r->t = t; for (int k = 0; k < 3; k++) fvi_wide(lo, hi, p->v[p->ix[t + (uint32_t)k]].p); } }
        D->demoted++;
    }
    const float mid[3] = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]}; const int first = c->na; FvcEnts hd = {0}, ld = {0}; int children = 0;
    /* a versao de longe sai antes: diz se os objetos de perto tem pai */
    int nf = 0, cf = 0; FvcFace *f = NULL;
    for (int i = 0; i < nref; i++) { const FvPrim *p = &c->w.p[ref[i].prim]; FvcFace *x = FVC_PUSH(f, nf, cf); x->mat = p->mat; for (int k = 0; k < 3; k++) x->v[k] = p->v[p->ix[ref[i].t + (uint32_t)k]]; }
    for (int i = 0; i < nin; i++) { const FvcNode *n = &c->node[in[i].a]; if (n->diag < FVC_BIG) continue; const FvcMesh *h = &c->mesh[n->mesh]; for (int j = 0; j < h->np; j++) { FvPrim o; fvc_xform(&h->p[j], &n->x, &o); for (uint32_t t = 0; t + 2 < o.ni; t += 3) { FvcFace *x = FVC_PUSH(f, nf, cf); x->mat = o.mat; for (int k = 0; k < 3; k++) x->v[k] = o.v[o.ix[t + (uint32_t)k]]; } free(o.v); free(o.ix); } }
    if (nf) {
        FvPrim *p; float used = 0; const int np = fvc_simplify(f, nf, mid, c->o.tris / 20, &p, c->g.nm, &used);
        if (np) { char tx[48]; snprintf(tx, sizeof tx, "%s_lod", c->name); const int a = fvc_drawable(c, lodnm, p, np, c->lu, fr_hash(tx), far); if (a >= 0) { FvcEnt *e = fvc_ent(&ld, &c->arch[a], mid, NULL, 1, &c->o); e->childlod = near; D->lodtris += c->arch[a].tris; } }
        fvc_drop_prims(p, np);
    }
    free(f);
    /* a malha do bloco, um desenho por dicionario e por pedaco */
    int k = 0;
    for (int bin = 0; bin < c->nbin; bin++) {
        FvcRef *r = malloc(((size_t)nref + 1) * sizeof *r); if (!r) abort(); int n = 0; for (int i = 0; i < nref; i++) if (c->bin[c->w.p[ref[i].prim].mat] == bin) r[n++] = ref[i];
        if (!n) { free(r); continue; }
        const int axis = hi[1] - lo[1] > hi[0] - lo[0]; for (int i = 0; i < n; i++) { const FvPrim *p = &c->w.p[r[i].prim]; r[i].k = p->v[p->ix[r[i].t]].p[axis] + p->v[p->ix[r[i].t + 1]].p[axis] + p->v[p->ix[r[i].t + 2]].p[axis]; }
        if (n > FVC_DRAW) qsort(r, (size_t)n, sizeof *r, fvc_bykey);
        for (int at = 0; at < n; at += FVC_DRAW) {
            const int len = n - at < FVC_DRAW ? n - at : FVC_DRAW; qsort(r + at, (size_t)len, sizeof *r, fvc_byprim); FvPrim *p; const int np = fvc_gather(c, r + at, len, mid, &p);
            snprintf(file, sizeof file, "%s_h%d", nm, k++); snprintf(q, sizeof q, "%s_t%d", c->name, bin); const int a = fvc_drawable(c, file, p, np, c->u, fr_hash(q), near); fvc_drop_prims(p, np);
            if (a >= 0) { FvcEnt *e = fvc_ent(&hd, &c->arch[a], mid, NULL, ld.n ? 0 : 5, &c->o); if (ld.n) { e->e.parent = 0; children++; } D->tris += c->arch[a].tris; }
        }
        free(r);
    }
    /* os objetos repetidos: os grandes sao filhos da versao de longe, os pequenos somem sozinhos */
    for (int i = 0; i < nin; i++) {
        const FvcNode *n = &c->node[in[i].a]; const FvcProto *pr = &c->proto[n->proto]; float quat[4]; fvc_quat(n, quat); const int child = ld.n && n->diag >= FVC_BIG;
        for (int j = 0; j < pr->na; j++) { const FvcArch *a = &c->arch[pr->arch[j]]; FvcEnt *e = fvc_ent(&hd, a, n->x.t, quat, child ? 0 : 5, &c->o); if (child) { e->e.parent = 0; e->e.lod = near; children++; } D->tris += a->tris; D->props++; }
    }
    if (ld.n) ld.e[0].children = children;
    if (ld.n && !children) ld.n = 0;      /* sem filhos nao ha o que trocar */
    if (hd.n > c->o.objects) fv_say(c->s, 1, "%s: %d objects, above the budget of %d", nm, hd.n, c->o.objects);
    D->ents += hd.n + ld.n;
    /* colisao do bloco */
    FvSols sols = {0}; if (col.n) { fvi_mesh(&col, 0, &sols); snprintf(q, sizeof q, "stream/%s.ybn", nm);
        /* a colisao e gravada no mundo: os pontos levam a origem do mapa */
        for (int i = 0; i < sols.n; i++) { FvSol *s = &sols.s[i]; const float org[3] = {(float)c->o.x, (float)c->o.y, (float)c->o.z}; for (int k2 = 0; k2 < 3; k2++) { for (int v = 0; v < s->nv; v++) s->v[v][k2] += org[k2]; s->lo[k2] += org[k2]; s->hi[k2] += org[k2]; s->c[k2] += org[k2]; s->cg[k2] += org[k2]; } }
        FrOut w = {0}; fb_all(&w, &sols, NULL, 0, NULL, NULL); const size_t bytes = fr_save(&w, 43, stu_path(c->dir, q), er, sizeof er); if (!bytes) fv_say(c->s, 2, "%s: %s", q, er); else { D->ybn++; c->files++; c->bytes += bytes; D->faces += col.n; } fr_free(&w); }
    /* descricoes e mapas */
    if (c->na > first) {
        snprintf(q, sizeof q, "stream/%s.ytyp", nm); if (!fvc_ytyp(stu_path(c->dir, q), nm, c->arch + first, c->na - first, er, sizeof er)) fv_say(c->s, 2, "%s: %s", q, er); c->files++;
        snprintf(D->typ[D->ntyp++], 40, "%s", nm);
    }
    for (int m = 0; m < 2; m++) {
        const FvcEnts *l = m ? &ld : &hd; if (!l->n) continue; const char *mn = m ? lodnm : nm; snprintf(q, sizeof q, "stream/%s.ymap", mn);
        if (!fvc_ymap(stu_path(c->dir, q), mn, !m && ld.n ? lodnm : NULL, m, l, !m && sols.n ? nm : NULL, er, sizeof er)) fv_say(c->s, 2, "%s: %s", q, er); c->files++;
        snprintf(D->map[D->nm], 40, "%s", mn); snprintf(D->types[D->nm], 40, "%s", nm); D->nm++; if (m) D->lod++; else D->hd++;
    }
    fb_free(&sols); free(col.t); free(hd.e); free(ld.e); free(ref); free(in);
}
static void fvc_free(Fvc *c) {
    for (int i = 0; i < c->nmesh; i++) { for (int j = 0; j < c->mesh[i].np; j++) { free(c->mesh[i].p[j].v); free(c->mesh[i].p[j].ix); } free(c->mesh[i].p); }
    for (int i = 0; i < c->w.n; i++) { free(c->w.p[i].v); free(c->w.p[i].ix); }
    for (int i = 0; i < c->g.nim; i++) free(c->g.im[i].f);
    free(c->g.im); free(c->g.m); free(c->mesh); free(c->node); free(c->proto); free(c->w.p); free(c->col.t); free(c->it); free(c->cell); free(c->arch); free(c->u); free(c->lu); free(c->bin); free(c->none);
}

/* ---- conferencia: so com o que esta na pasta ---- */
typedef struct { char (*f)[64]; int n, cap; } FvcDir;
static int fvc_scmp(const void *a, const void *b) { return strcmp(a, b); }
static void fvc_list(const char *dir, FvcDir *o) { memset(o, 0, sizeof *o); DIR *d = opendir(stu_path(dir, "stream")); if (!d) return; for (struct dirent *e; (e = readdir(d));) if (e->d_name[0] != '.' && strlen(e->d_name) < 64) strcpy(*FVC_PUSH(o->f, o->n, o->cap), e->d_name); closedir(d); if (o->n) qsort(o->f, (size_t)o->n, 64, fvc_scmp); }
static int fvc_ext(const char *f, const char *ext, char *base) { const char *e = strrchr(f, '.'); if (!e || strcmp(e, ext)) return 0; snprintf(base, 64, "%.*s", (int)(e - f), f); return 1; }
typedef struct { uint32_t h, typ; FvmArch a; int used, tris_ok; long tris; char file[64]; } FvcSeen;
typedef struct { uint32_t h; char (*nm)[64]; int n; } FvcTxd;
typedef struct { uint32_t name, parent, flags, content, types[4]; int nt, ne; FvcEnt *e; uint32_t phys[8]; int nphys; float lo[3], hi[3], slo[3], shi[3]; char file[64]; } FvcMapIn;
static int fvc_rmap(const char *path, const char *what, FvcMapIn *t, FvSay *s) {
    FvmIn m; const uint8_t *top, *l; int n; if (!fvm_open(path, what, "CMapData", &m, &top, s)) return 0; const char *D = "CMapData"; t->name = fvm_gu(&m, top, D, "name"); t->parent = fvm_gu(&m, top, D, "parent"); t->flags = fvm_gu(&m, top, D, "flags"); t->content = fvm_gu(&m, top, D, "contentFlags");
    fvm_gv(&m, top, D, "streamingExtentsMin", t->slo, 3); fvm_gv(&m, top, D, "streamingExtentsMax", t->shi, 3); fvm_gv(&m, top, D, "entitiesExtentsMin", t->lo, 3); fvm_gv(&m, top, D, "entitiesExtentsMax", t->hi, 3);
    l = fvm_gl(&m, top, D, "physicsDictionaries", 4, &n); for (int i = 0; i < n && i < 8; i++) t->phys[t->nphys++] = sg_u32(l + 4 * i);
    l = fvm_gl(&m, top, D, "entities", 8, &n); t->e = calloc((size_t)n + 1, sizeof *t->e); if (!t->e) abort();
    for (int i = 0; i < n; i++) { const uint8_t *p = fvm_at(&m, sg_u32(l + 8 * i), 128); if (!p) continue; FvcEnt *e = &t->e[t->ne++]; fvm_gent(&m, p, "CEntityDef", &e->e); e->level = (int)fvm_gu(&m, p, "CEntityDef", "lodLevel"); e->children = (int)fvm_gu(&m, p, "CEntityDef", "numChildren"); fvm_gv(&m, p, "CEntityDef", "childLodDist", &e->childlod, 1); }
    fvm_close(&m, what, s); return 1;
}
/* area_out, LO, HI: area e caixa das malhas de perto; all: guarda tudo no lugar, para abrir num .glb */
static int fvc_check(const char *dir, FiGot *all, FvTexs *tx, double *area_out, float *LO, float *HI, FvSay *s) {
    FvcDir d; fvc_list(dir, &d); char base[64], q[96]; FvcSeen *a = NULL; int na = 0, ca = 0, ntxd = 0, ctxd = 0, nmap = 0, cmap = 0; FvcTxd *txd = NULL; FvcMapIn *map = NULL; const int bad = s->bad;
    for (int i = 0; i < d.n; i++) if (fvc_ext(d.f[i], ".ytyp", base)) { FvmTypes t; FvSay z = {{0}, 0, 0}; snprintf(q, sizeof q, "stream/%s", d.f[i]); if (fvm_rtyp(stu_path(dir, q), q, &t, &z)) for (int k = 0; k < t.na; k++) { FvcSeen *x = FVC_PUSH(a, na, ca); memset(x, 0, sizeof *x); x->h = t.a[k].name; x->typ = fr_hash(base); x->a = t.a[k]; } fvi_only(s, &z); fvm_drop(&t); }
    for (int i = 0; i < d.n; i++) if (fvc_ext(d.f[i], ".ytd", base)) { FvcTxd *x = FVC_PUSH(txd, ntxd, ctxd); x->h = fr_hash(base); x->nm = calloc(1024, 64); if (!x->nm) abort(); snprintf(q, sizeof q, "stream/%s", d.f[i]); FvSay z = {{0}, 0, 0}; const int k = fi_ytd(stu_path(dir, q), q, tx, x->nm, 1024, &z); x->n = k > 0 ? k : 0; fvi_only(s, &z); }
    /* modelos */
    int files = 0; long tris = 0; FiGot *got = calloc((size_t)na + 1, sizeof *got); if (!got) abort();
    for (int i = 0; i < d.n; i++) if (fvc_ext(d.f[i], ".ydr", base)) {
        const uint32_t h = fr_hash(base); int k = 0; while (k < na && a[k].a.asset != h) k++; if (k == na) { fv_say(s, 1, "stream/%s is described by no .ytyp", d.f[i]); continue; }
        FiGot *g = &got[k]; g->inside = 1; snprintf(q, sizeof q, "stream/%s", d.f[i]); FvSay z = {{0}, 0, 0}; const int ok = fi_check(stu_path(dir, q), d.f[i], 1, g, &z); int t = 0; while (t < ntxd && txd[t].h != a[k].a.txd) t++;
        if (t == ntxd) fv_say(&z, 2, "%s: its texture dictionary is not in stream/", d.f[i]); else if (ok) fi_needs(g, txd[t].nm, txd[t].n, d.f[i], &z); fvi_only(s, &z); if (!ok) continue;
        for (int c = 0; c < 3; c++) if (g->lo[c] < a[k].a.lo[c] - .01f || g->hi[c] > a[k].a.hi[c] + .01f) { fv_say(s, 2, "%s is larger than its box in the .ytyp", d.f[i]); break; }
        a[k].tris_ok = 1; a[k].tris = g->tris[0]; snprintf(a[k].file, 64, "%s", d.f[i]); files++; tris += g->tris[0];
    }
    for (int k = 0; k < na; k++) if (!a[k].tris_ok) fv_say(s, 2, "the model %08x of a .ytyp has no readable .ydr", a[k].h);
    /* mapas */
    for (int i = 0; i < d.n; i++) if (fvc_ext(d.f[i], ".ymap", base)) { FvcMapIn t; memset(&t, 0, sizeof t); snprintf(q, sizeof q, "stream/%s", d.f[i]); snprintf(t.file, 64, "%s", d.f[i]); FvSay z = {{0}, 0, 0}; if (fvc_rmap(stu_path(dir, q), q, &t, &z)) { if (t.name != fr_hash(base)) fv_say(&z, 2, "%s carries the name of another map", q); *FVC_PUSH(map, nmap, cmap) = t; } fvi_only(s, &z); }
    if (!nmap) fv_say(s, 2, "no .ymap puts anything in the world");
    FvmManifest *mf = calloc(1, sizeof *mf); if (!mf) abort(); if (!fvm_rmf(stu_path(dir, "stream/_manifest.ymf"), "stream/_manifest.ymf", mf, s)) fv_say(s, 2, "stream/_manifest.ymf is missing");
    int objects = 0, lods = 0, worst = 0; long hdtris = 0, lodtris = 0; double area = 0;
    for (int m = 0; m < nmap; m++) {
        FvcMapIn *t = &map[m]; const int lodmap = (t->flags & 2) != 0; FvcMapIn *pa = NULL; for (int j = 0; t->parent && j < nmap; j++) if (map[j].name == t->parent) pa = &map[j];
        if (t->parent && !pa) fv_say(s, 2, "%s: its parent map is not in stream/", t->file);
        int f = 0; while (f < mf->nm && mf->map[f] != t->name) f++; if (f == mf->nm) fv_say(s, 2, "%s is not in _manifest.ymf", t->file);
        if (!lodmap && t->ne > worst) worst = t->ne;
        for (int i = 0; i < t->ne; i++) {
            const FvcEnt *e = &t->e[i]; int k = 0; while (k < na && a[k].h != e->e.arch) k++; if (k == na) { fv_say(s, 2, "%s: the object %d uses a model that no .ytyp describes", t->file, i); continue; }
            a[k].used++; objects++; const float *r = e->e.rot; if (fabsf(f3_dot(r, r) + r[3] * r[3] - 1) > .001f) fv_say(s, 2, "%s: the object %d has a rotation that is not a rotation", t->file, i);
            if (f < mf->nm) { int has = 0; for (int j = 0; j < mf->nt[f]; j++) has |= mf->types[f][j] == a[k].typ; if (!has) fv_say(s, 2, "%s: _manifest.ymf does not tie the map to the .ytyp of its object %d", t->file, i); }
            if (e->e.parent >= 0 && (!pa || e->e.parent >= pa->ne || pa->e[e->e.parent].level != 1 || e->level != 0)) fv_say(s, 2, "%s: the object %d has no valid parent for the far level", t->file, i);
            if (lodmap) { lods++; lodtris += a[k].tris; int kids = 0; for (int j = 0; j < nmap; j++) if (map[j].parent == t->name) for (int c = 0; c < map[j].ne; c++) kids += map[j].e[c].e.parent == i; if (kids != e->children) fv_say(s, 2, "%s: the object %d says %d children and has %d", t->file, i, e->children, kids); }
            else hdtris += a[k].tris;
            /* a caixa do objeto no mundo, pela malha lida */
            if (!a[k].tris_ok || (lodmap && all == NULL)) continue; float lo[3], hi[3]; const double x = fvi_place(lodmap ? NULL : all, &got[k], &e->e, lo, hi); if (!lodmap) { area += x; if (LO) { fvi_wide(LO, HI, lo); fvi_wide(LO, HI, hi); } }
            for (int c = 0; c < 3; c++) if (lo[c] < t->lo[c] - .1f || hi[c] > t->hi[c] + .1f || t->slo[c] > t->lo[c] - e->e.lod + .5f || t->shi[c] < t->hi[c] + e->e.lod - .5f) { fv_say(s, 2, "%s: the object %d is outside the box of its map: it would load late or never", t->file, i); break; }
        }
    }
    for (int k = 0; k < na; k++) if (!a[k].used) fv_say(s, 1, "%s is used by no object", a[k].file);
    int ybn = 0; long faces = 0;
    for (int i = 0; i < d.n; i++) if (fvc_ext(d.f[i], ".ybn", base)) { FiGot g; memset(&g, 0, sizeof g); snprintf(q, sizeof q, "stream/%s", d.f[i]); FvSay z = {{0}, 0, 0}; if (fi_check(stu_path(dir, q), d.f[i], 0, &g, &z)) { ybn++; faces += g.polys; } fvi_only(s, &z); fi_drop(&g); }
    for (int m = 0; m < nmap; m++) for (int i = 0; i < map[m].nphys; i++) { int has = 0; for (int j = 0; j < d.n; j++) has |= fvc_ext(d.f[j], ".ybn", base) && fr_hash(base) == map[m].phys[i]; if (!has) fv_say(s, 2, "%s names a collision that is not in stream/", map[m].file); }
    fv_say(s, 0, "read back: %d maps, %d .ytyp models, %d .ydr (%ld triangles), %d objects (%d of the far level), %d texture dictionaries, %d .ybn with %ld faces", nmap, na, files, tris, objects, lods, ntxd, ybn, faces);
    fv_say(s, 0, "near: %ld triangles placed, %.0f m2 of surface; far: %ld triangles; at most %d objects in one near map", hdtris, area, lodtris, worst);
    if (area_out) *area_out = area;
    for (int k = 0; k < na; k++) fi_drop(&got[k]); for (int i = 0; i < ntxd; i++) free(txd[i].nm); for (int i = 0; i < nmap; i++) free(map[i].e); free(got); free(txd); free(map); free(a); free(mf); free(d.f);
    return nmap && s->bad == bad;
}

/* ---- gravacao ---- */
static double fvc_source_area(const Fvc *c) {
    double a = 0; for (int i = 0; i < c->nn; i++) { const FvcNode *n = &c->node[i]; const FvcMesh *h = &c->mesh[n->mesh]; for (int j = 0; j < h->np; j++) { const FvPrim *p = &h->p[j]; for (uint32_t t = 0; t + 2 < p->ni; t += 3) { float v[3][3]; for (int k = 0; k < 3; k++) fx_ap(&n->x, p->v[p->ix[t + (uint32_t)k]].p, v[k]); a += fvi_area(v[0], v[1], v[2]); } } } return a;
}
static int fvc_make(const char *glb, const char *dir, const char *name, const FvcOpt *opt, FvSay *s) {
    Fvc *c = calloc(1, sizeof *c); if (!c) abort(); c->o = *opt; c->s = s; c->dir = dir; c->name = name; fvi_zero(c->lo, c->hi); const int bad = s->bad;
    if (!fvc_load(c, glb)) { fvc_free(c); free(c); return 0; }
    /* o que ja era deste mapa sai, para a conferencia nao ler sobras */
    { FvcDir d; fvc_list(dir, &d); char pre[48], q[96]; snprintf(pre, sizeof pre, "%s_", name); for (int i = 0; i < d.n; i++) if (!strncmp(d.f[i], pre, strlen(pre)) || !strcmp(d.f[i], "_manifest.ymf")) { snprintf(q, sizeof q, "stream/%s", d.f[i]); remove(stu_path(dir, q)); } free(d.f); }
    const double area = fvc_source_area(c); fv_say(s, 0, "model: %d objects of %d meshes, %d materials, %ld triangles, %.0f x %.0f x %.0f m, %d faces of collision", c->nn, c->nmesh, c->g.nm, c->src_tris, c->hi[0] - c->lo[0], c->hi[1] - c->lo[1], c->hi[2] - c->lo[2], c->col.n);
    { const double o[3] = {c->o.x, c->o.y, c->o.z}; for (int k = 0; k < 3; k++) if (fabs(o[k] + c->lo[k]) > (k < 2 ? 16000 : 3000) || fabs(o[k] + c->hi[k]) > (k < 2 ? 16000 : 3000)) { fv_say(s, 2, "the map goes past the world of the game: move it with --at"); break; } }
    if (!c->col.n) fv_say(s, 2, "the map has no solids: everybody would fall through it");
    if (s->bad || !fvc_textures(c)) { fvc_free(c); free(c); return 0; }
    fvc_split(c); fvc_grid(c); fvc_budget(c);
    /* os modelos repetidos, um por dicionario usado */
    char q[96], er[200] = "", props[40]; snprintf(props, sizeof props, "%s_p", name); int nfile = 0;
    for (int i = 0; i < c->np; i++) {
        FvcProto *p = &c->proto[i]; int live = 0; for (int k = 0; k < c->nit && !live; k++) live = c->it[k].kind == 1 && c->node[c->it[k].a].proto == i; if (!live) continue; const FvcMesh *h = &c->mesh[p->mesh]; int node = 0; while (c->node[node].proto != i) node++; const FvcNode *n = &c->node[node];
        FvXf sc = fx_id(); for (int a = 0; a < 3; a++) sc.r[a][a] = n->s[a];
        for (int bin = 0; bin < c->nbin && p->na < 8; bin++) {
            FvPrim *o = calloc((size_t)h->np + 1, sizeof *o); if (!o) abort(); int no = 0; for (int j = 0; j < h->np; j++) if (c->bin[h->p[j].mat] == bin) fvc_xform(&h->p[j], &sc, &o[no++]);
            if (no) { char file[64], tx[48]; snprintf(file, sizeof file, "%s_p%d", name, nfile++); snprintf(tx, sizeof tx, "%s_t%d", name, bin); const float lod = fminf(fmaxf(250, 2.5f * c->o.block), fmaxf(80, 40 * n->diag / 2)); const int a = fvc_drawable(c, file, o, no, c->u, fr_hash(tx), lod); if (a >= 0) p->arch[p->na++] = a; }
            fvc_drop_prims(o, no);
        }
    }
    const int nprops = c->na; if (nprops) { snprintf(q, sizeof q, "stream/%s.ytyp", props); if (!fvc_ytyp(stu_path(dir, q), props, c->arch, nprops, er, sizeof er)) fv_say(s, 2, "%s: %s", q, er); c->files++; }
    FvcDone D; memset(&D, 0, sizeof D); D.map = calloc((size_t)c->ncell * 2 + 1, 40); D.types = calloc((size_t)c->ncell * 2 + 1, 40); D.typ = calloc((size_t)c->ncell + 2, 40); if (!D.map || !D.types || !D.typ) abort(); if (nprops) snprintf(D.typ[D.ntyp++], 40, "%s", props);
    if (c->ncell * 2 > FVM_MAPS) fv_say(s, 2, "%d blocks: at most %d; use a larger --block", c->ncell, FVM_MAPS / 2);
    for (int i = 0; i < c->ncell && !s->bad; i++) fvc_block(c, i, &D);
    /* o indice: cada mapa com o .ytyp do bloco e o dos repetidos */
    if (D.nm) {
        const char **maps = calloc((size_t)D.nm, sizeof *maps), **types = calloc((size_t)D.nm * 2, sizeof *types); int *in = calloc((size_t)D.nm, sizeof *in); if (!maps || !types || !in) abort(); const int nt = nprops ? 2 : 1;
        for (int i = 0; i < D.nm; i++) { maps[i] = D.map[i]; types[i * nt] = D.types[i]; if (nt == 2) types[i * nt + 1] = props; }
        if (!fvm_ymf(maps, in, D.nm, types, nt, NULL, stu_path(dir, "stream/_manifest.ymf"))) fv_say(s, 2, "stream/_manifest.ymf cannot be written"); c->files++; free(maps); free(types); free(in);
    }
    StB b = {0}; sb_f(&b, "fx_version 'cerulean'\ngame 'gta5'\n\nname '%s'\ndescription 'Map %s'\nversion '1.0.0'\n\nthis_is_a_map 'yes'\nkatana_map 'yes'\n\n", name, name); for (int i = 0; i < D.ntyp; i++) sb_f(&b, "data_file 'DLC_ITYP_REQUEST' 'stream/%s.ytyp'\n", D.typ[i]); sb_s(&b, "\nclient_script 'map.lua'\n"); fv_put(dir, "fxmanifest.lua", &b, s);
    const double sp[3] = {c->o.x + (c->has_spawn ? c->spawn[0] : (c->lo[0] + c->hi[0]) / 2), c->o.y + (c->has_spawn ? c->spawn[1] : (c->lo[1] + c->hi[1]) / 2), c->o.z + (c->has_spawn ? c->spawn[2] : c->hi[2])};
    sb_f(&b, "-- /%s in the chat takes the player to the map\nRegisterCommand('%s', function()\n    local ped = PlayerPedId()\n    local x, y, z = %.3f, %.3f, %.3f\n    RequestCollisionAtCoord(x, y, z)\n    SetEntityCoords(ped, x, y, z + 1.0, false, false, false, false)\n    FreezeEntityPosition(ped, true)\n    local till = GetGameTimer() + 8000\n    while not HasCollisionLoadedAroundEntity(ped) and GetGameTimer() < till do Wait(0) end\n    FreezeEntityPosition(ped, false)\nend, false)\n", name, name, sp[0], sp[1], sp[2]); fv_put(dir, "map.lua", &b, s);
    fv_say(s, 0, "map: %d blocks, %d near maps and %d far, %d objects (%d repeated, %d merged to fit the budget), %ld triangles near and %ld far, %ld faces of collision in %d .ybn, %d files, %.1f MB", c->ncell, D.hd, D.lod, D.ents, D.props, D.demoted, D.tris, D.lodtris, D.faces, D.ybn, c->files, c->bytes / 1048576.0);
    /* ida e volta: o que foi gravado contra o que entrou */
    if (!s->bad) {
        double got = 0; float LO[3], HI[3]; fvi_zero(LO, HI); fvc_check(dir, NULL, NULL, &got, LO, HI, s); const float org[3] = {(float)c->o.x, (float)c->o.y, (float)c->o.z}; float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        for (int i = 0; i < c->nn; i++) { const FvcNode *n = &c->node[i]; const FvcMesh *h = &c->mesh[n->mesh]; for (int j = 0; j < h->np; j++) for (uint32_t v = 0; v < h->p[j].nv; v++) { float p[3]; fx_ap(&n->x, h->p[j].v[v].p, p); for (int k = 0; k < 3; k++) p[k] += org[k]; fvi_wide(lo, hi, p); } }
        float e = 0; for (int k = 0; k < 3; k++) e = fmaxf(e, fmaxf(fabsf(LO[k] - lo[k]), fabsf(HI[k] - hi[k]))); const double x = area > 0 ? fabs(got - area) / area : 0; const int wrong = x > .002 || e > .05f;
        fv_say(s, wrong ? 2 : 0, "put together again: %.0f m2 of surface against %.0f m2 in the .glb, corners within %.1f mm%s", got, area, e * 1000, wrong ? ": something was lost or moved" : "");
    }
    free(D.map); free(D.types); free(D.typ); fvc_free(c); free(c); return s->bad == bad;
}
