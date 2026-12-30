/* ---------- studio/gpu/bake.c: o penteado dentro do .glb de um jogo (docs/studio/hair.md) ----------
 * Um motor de jogo nao le .kgroom: aqui uma parte dos fios vira linhas (GL_LINES, a mesma curva, um ponto da tela de largura) presas ao osso
 * da cabeca, sobre um miolo de triangulos que fica por baixo: a massa interna e o couro cabeludo onde nasce cabelo. */
typedef struct { uint8_t *d; size_t n, cap; } SgBuf;
static size_t sg_bin_put(SgBuf *b, const void *p, size_t n) { while (b->n & 3) b->d[b->n++] = 0; if (b->n + n + 4 > b->cap) { b->cap = (b->n + n + 4) * 2; b->d = realloc(b->d, b->cap); if (!b->d) abort(); } const size_t at = b->n; memcpy(b->d + at, p, n); b->n += n; return at; }
typedef struct { float (*p)[3], (*n)[3]; uint8_t (*c)[4], (*j)[4], (*w)[4]; uint32_t *ix; int nv, ni, cv, ci; } SgPart;
static void sg_part_free(SgPart *a) { free(a->p); free(a->n); free(a->c); free(a->j); free(a->w); free(a->ix); memset(a, 0, sizeof *a); }
typedef struct { const SgHead *h; int j[2]; } SgHold;      /* ossos: a cabeca e o tronco, que leva o cabelo que cai abaixo do queixo */
static uint32_t sg_part_v(SgPart *a, const SgHold *H, VwV3 p, VwV3 n, float k) {
    if (a->nv == a->cv) { a->cv = a->cv ? a->cv * 2 : 4096; const size_t c = (size_t)a->cv; a->p = realloc(a->p, c * 12); a->n = realloc(a->n, c * 12); a->c = realloc(a->c, c * 4); a->j = realloc(a->j, c * 4); a->w = realloc(a->w, c * 4); if (!a->p || !a->n || !a->c || !a->j || !a->w) abort(); }
    const int i = a->nv++; const uint8_t g = (uint8_t)(255 * vw_clampf(k, 0, 1)), w = (uint8_t)(255 * sg_smooth(H->h->c.y - 2.1f * H->h->r.y, H->h->c.y - 1.0f * H->h->r.y, p.y) + .5f);
    a->p[i][0] = p.x; a->p[i][1] = p.y; a->p[i][2] = p.z; a->n[i][0] = n.x; a->n[i][1] = n.y; a->n[i][2] = n.z; a->c[i][0] = a->c[i][1] = a->c[i][2] = g; a->c[i][3] = 255;
    a->j[i][0] = (uint8_t)H->j[0]; a->j[i][1] = w == 255 ? 0 : (uint8_t)H->j[1]; a->j[i][2] = a->j[i][3] = 0; a->w[i][0] = w; a->w[i][1] = (uint8_t)(255 - w); a->w[i][2] = a->w[i][3] = 0; return (uint32_t)i;
}
static void sg_part_i(SgPart *a, uint32_t i) { if (a->ni == a->ci) { a->ci = a->ci ? a->ci * 2 : 8192; a->ix = realloc(a->ix, (size_t)a->ci * 4); if (!a->ix) abort(); } a->ix[a->ni++] = i; }
static VwV3 sg_away(const SgHead *h, VwV3 p, VwV3 t) { const VwV3 d = vw3_sub(p, vw_v3(h->c.x, fminf(p.y, h->c.y), h->c.z)), q = vw3_sub(d, vw3_mul(t, vw3_dot(d, t))); return vw3_len(q) > 1e-5f ? vw3_norm(q) : vw_v3(0, 1, 0); }
static void sg_part_hair(SgPart *a, const SgHold *H, const SgGroom *g, const SgSdf *sdf, int want) {      /* linhas */
    const int np = g->st.np, seg = (int)vw_clampf(ceilf(g->st.len / .022f) + 1, 2, 16), ns = g->ns < want ? g->ns : want; float (*o)[4] = xalloc((size_t)np, sizeof *o);
    for (int k = 0; k < ns; k++) {
        const int i = (int)((int64_t)k * g->ns / ns); sg_expand(g, (const float (*)[4])g->gp, sdf, i, o); const float r = .78f + .22f * sg_rnd(g->s[i].seed, 71); uint32_t last = 0;
        for (int s = 0; s <= seg; s++) { const int q = s * (np - 1) / seg; const VwV3 p = vw_v3(o[q][0], o[q][1], o[q][2]); const uint32_t v = sg_part_v(a, H, p, sg_away(H->h, p, sg_tan((const float (*)[4])o, q, np)), r * (.62f + .38f * (float)s / (float)seg)); if (s) { sg_part_i(a, last); sg_part_i(a, v); } last = v; }
    }
    free(o);
}
static void sg_part_core(SgPart *a, const SgHold *H, const SgChar *c, const SgMass *m) {      /* triangulos */
    for (int i = 0; i < m->nv; i++) sg_part_v(a, H, m->p[i], m->n[i], .60f); for (int i = 0; i < m->nt * 3; i++) sg_part_i(a, m->ix[i]);
    int *id = xalloc((size_t)c->all.nv + 1, sizeof *id); memset(id, 255, (size_t)c->all.nv * sizeof *id);
    for (int t = 0; t < c->all.nt; t++) { const uint32_t *x = c->all.ix + t * 3L; if (c->root[x[0]] < .45f || c->root[x[1]] < .45f || c->root[x[2]] < .45f) continue; for (int e = 0; e < 3; e++) { const uint32_t v = x[e]; if (id[v] < 0) id[v] = (int)sg_part_v(a, H, vw3_add(c->all.p[v], vw3_mul(c->all.n[v], .0008f + .0014f * sg_smooth(.45f, .9f, c->root[v]))), c->all.n[v], .55f); sg_part_i(a, (uint32_t)id[v]); } }
    free(id);
}
/* o miolo da barba: a pele que ela cobre, erguida um pouco menos que os fios. Na beira ele entra na pele, e o contorno que se ve e o dos fios:
 * from e alto para a borda ficar onde ja ha fio que a esconda, porque ela segue a malha, que e grossa */
static void sg_part_beard(SgPart *a, const SgHold *H, const SgChar *c, const SgGroom *g) {
    float *w = sg_beard_cover(c, g); const float L = g->st.len, up = L < .005f ? .0004f : fminf(.0006f + .05f * L, .0028f), from = .58f; int *id = xalloc((size_t)c->all.nv + 1, sizeof *id); memset(id, 255, (size_t)c->all.nv * sizeof *id);
    for (int t = 0; t < c->all.nt; t++) { const uint32_t *x = c->all.ix + t * 3L; if (w[x[0]] + w[x[1]] + w[x[2]] < 3 * from) continue; for (int e = 0; e < 3; e++) { const uint32_t v = x[e]; if (id[v] < 0) { const float k = sg_smooth(from, .92f, w[v]), r = sg_rnd(sg_hash(v), 3); id[v] = (int)sg_part_v(a, H, vw3_add(c->all.p[v], vw3_mul(c->all.n[v], up * k * (.8f + .4f * r) - .0004f * (1 - k))), c->all.n[v], .46f + .16f * r + .10f * k); } sg_part_i(a, (uint32_t)id[v]); } }
    free(id); free(w);
}
static StJ *sg_i(double v) { return sj_num(v); }
static StJ *sg_view_add(StJ *root, size_t at, size_t n, int target) { StJ *V = (StJ *)sj_get(root, "bufferViews"), *v = sj_new(SJ_OBJ); sj_set(v, "buffer", sg_i(0)); sj_set(v, "byteOffset", sg_i((double)at)); sj_set(v, "byteLength", sg_i((double)n)); sj_set(v, "target", sg_i(target)); const long i = sj_len(V); sj_push(V, v); return sg_i((double)i); }
static StJ *sg_acc_add(StJ *root, StJ *view, int type, const char *shape, int n, int norm, const float (*p)[3]) {
    StJ *A = (StJ *)sj_get(root, "accessors"), *a = sj_new(SJ_OBJ); sj_set(a, "bufferView", view); sj_set(a, "componentType", sg_i(type)); sj_set(a, "count", sg_i(n)); sj_set(a, "type", sj_str(shape)); if (norm) sj_set(a, "normalized", sj_bool(1));
    if (p) { float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], p[i][k]); hi[k] = fmaxf(hi[k], p[i][k]); } StJ *l = sj_new(SJ_ARR), *h = sj_new(SJ_ARR); for (int k = 0; k < 3; k++) { sj_push(l, sg_i(lo[k])); sj_push(h, sg_i(hi[k])); } sj_set(a, "min", l); sj_set(a, "max", h); }
    const long i = sj_len(A); sj_push(A, a); return sg_i((double)i);
}
static void sg_prim(StJ *root, StJ *prims, SgBuf *b, const SgPart *a, int mode, int mat) {
    if (!a->ni) return; const size_t n = (size_t)a->nv; StJ *p = sj_new(SJ_OBJ), *at = sj_new(SJ_OBJ);
    #define SG_AT(name, ptr, bytes, type, shape, norm, box) { const size_t o_ = sg_bin_put(b, ptr, n * (bytes)); sj_set(at, name, sg_acc_add(root, sg_view_add(root, o_, n * (bytes), 34962), type, shape, a->nv, norm, box)); }
    SG_AT("POSITION", a->p, 12, 5126, "VEC3", 0, (const float (*)[3])a->p) SG_AT("NORMAL", a->n, 12, 5126, "VEC3", 0, NULL) SG_AT("COLOR_0", a->c, 4, 5121, "VEC4", 1, NULL) SG_AT("JOINTS_0", a->j, 4, 5121, "VEC4", 0, NULL) SG_AT("WEIGHTS_0", a->w, 4, 5121, "VEC4", 1, NULL)
    sj_set(p, "attributes", at); const size_t o = sg_bin_put(b, a->ix, (size_t)a->ni * 4); sj_set(p, "indices", sg_acc_add(root, sg_view_add(root, o, (size_t)a->ni * 4, 34963), 5125, "SCALAR", a->ni, 0, NULL)); sj_set(p, "mode", sg_i(mode)); sj_set(p, "material", sg_i(mat)); sj_push(prims, p);
}
static int sg_hair_mat(StJ *root, const SgStyle *st) {      /* a cor do fio espalhada muitas vezes, vista de longe */
    StJ *M = (StJ *)sj_get(root, "materials"), *m = sj_new(SJ_OBJ), *p = sj_new(SJ_OBJ), *c = sj_new(SJ_ARR); float o[3];
    static const float K[3][4] = {{.38f, -2.18f, .04f, -.17f}, {.54f, -3.20f, .38f, -.99f}, {.28f, -3.88f, .69f, -1.78f}};      /* ajustado a cor que cada cabelo tem de longe: a absorcao de um fio so fazia do castanho e do ruivo um louro escuro */
    for (int k = 0; k < 3; k++) o[k] = vw_clampf(expf(K[k][0] + K[k][1] * sqrtf(fmaxf(st->eu, 0)) + K[k][2] * st->eu + K[k][3] * st->ph), .004f, .9f);
    if (st->ph <= 0) o[2] = fmaxf(o[2], .92f * o[1]);      /* grisalho e branco nao amarelam */
    for (int k = 0; k < 3; k++) sj_push(c, sg_i(o[k])); sj_push(c, sg_i(1));
    sj_set(p, "baseColorFactor", c); sj_set(p, "metallicFactor", sg_i(0)); sj_set(p, "roughnessFactor", sg_i(.62)); sj_set(m, "name", sj_str("hair")); sj_set(m, "pbrMetallicRoughness", p); sj_set(m, "doubleSided", sj_bool(1)); const long i = sj_len(M); sj_push(M, m); return (int)i;
}
static int sg_bake(const SgOpt *o) {      /* 0 = feito */
    size_t n = 0; char *f = stu_slurp(o->bake, &n), er[200] = ""; const char *why = NULL; uint32_t H[5]; StJ *root = NULL; SgBuf b = {0}; SgShot s; int have = 0, rc = 1;
    if (!f || n < 28 || memcmp(f, "glTF", 4)) { why = "it is not a .glb"; goto end; }
    memcpy(H, f, 20); if (H[3] > n - 28 || H[4] != 0x4E4F534Au) { why = "it is not a .glb"; goto end; }
    if (!(root = sj_parse(f + 20, H[3], er, sizeof er))) { why = er; goto end; }
    StJ *N = (StJ *)sj_get(root, "nodes"), *S = (StJ *)sj_get(root, "skins"), *M = (StJ *)sj_get(root, "meshes"); StJ *J = S && S->kid ? (StJ *)sj_get(S->kid, "joints") : NULL; if (!N || !J || !M || !sj_get(root, "materials")) { why = "it has no skeleton"; goto end; }
    for (const StJ *m = M->kid; m; m = m->next) if (!strcmp(sj_s(m, "name", ""), "hair")) { rc = 0; goto end; }      /* ja tem */
    SgHold K = {&s.c.head, {-1, -1}}; int nn = 0, up[1024], at[1024], head = -1; for (int i = 0; i < 1024; i++) up[i] = at[i] = -1;
    { int k = 0; for (const StJ *j = J->kid; j; j = j->next, k++) { const int v = (int)j->n; if (v >= 0 && v < 1024) at[v] = k; } }
    for (const StJ *x = N->kid; x; x = x->next, nn++) { const StJ *kd = sj_get(x, "children"); for (const StJ *c = kd ? kd->kid : NULL; c; c = c->next) if (c->n >= 0 && c->n < 1024) up[(int)c->n] = nn; if (nn < 1024 && at[nn] >= 0 && !strcasecmp(sj_s(x, "name", ""), "head")) head = nn; }
    if (head < 0 || at[head] > 255) { why = "it has no joint named Head"; goto end; }
    K.j[0] = K.j[1] = at[head]; { int t = up[head]; if (t >= 0 && up[t] >= 0 && up[t] < 1024 && at[up[t]] >= 0) t = up[t]; if (t >= 0 && t < 1024 && at[t] >= 0 && at[t] < 256) K.j[1] = at[t]; }      /* cabeca, pescoco, tronco */
    if (!(have = sg_shot_make(&s, o))) { why = "the person or the hair cannot be read"; goto end; }
    memcpy(H, f + 20 + H[3], 8); const size_t bin = 28 + ((uint32_t *)f)[3]; if (H[1] != 0x004E4942u || bin + H[0] > n) { why = "it has no data"; goto end; }
    b.cap = (size_t)H[0] + (64u << 20); b.d = xalloc(b.cap, 1); sg_bin_put(&b, f + bin, H[0]);
    StJ *P = sj_new(SJ_ARR); const VwV3 hc = s.c.head.c, far_ = vw_v3(.3f, .4f, .3f); const int bald = !strcmp(s.g[0].st.name, "none"); int lines = 0, tris = 0;
    for (int i = 0; i < s.ng; i++) {
        if (!i && bald) continue; SgPart a = {0}; const int mat = sg_hair_mat(root, &s.g[i].st);
        if (!i) { SgHair h; sg_hair_build(&h, &s.g[0], &s.sdf, &s.f, vw3_sub(hc, far_), vw3_add(hc, far_), o->deep, NULL, NULL, 0); sg_part_core(&a, &K, &s.c, &h.mass); tris += a.ni / 3; sg_prim(root, P, &b, &a, 4, mat); sg_part_free(&a); sg_hair_free(&h); }
        else if (sg_is_beard(&s.g[i].st)) {      /* a barba tem miolo proprio; a comprida, tambem o do volume que cai do queixo */
            sg_part_beard(&a, &K, &s.c, &s.g[i]); if (s.g[i].st.len > .03f) { SgHair h; sg_hair_build(&h, &s.g[i], NULL, &s.f, vw3_sub(hc, far_), vw3_add(hc, far_), 3.f, NULL, NULL, 0); const uint32_t v0 = (uint32_t)a.nv; for (int v = 0; v < h.mass.nv; v++) sg_part_v(&a, &K, h.mass.p[v], h.mass.n[v], .50f + .16f * sg_rnd(sg_hash((uint32_t)v), 3)); for (int k = 0; k < h.mass.nt * 3; k++) sg_part_i(&a, v0 + h.mass.ix[k]); sg_hair_free(&h); }
            tris += a.ni / 3; sg_prim(root, P, &b, &a, 4, mat); sg_part_free(&a);
        }
        sg_part_hair(&a, &K, &s.g[i], i ? NULL : &s.sdf, !i ? o->bake_n : sg_is_beard(&s.g[i].st) ? 16000 : 6000); lines += a.ni / 2; sg_prim(root, P, &b, &a, 1, mat); sg_part_free(&a);
    }
    StJ *m = sj_new(SJ_OBJ), *x = sj_new(SJ_OBJ); const long mi = sj_len(M); sj_set(m, "name", sj_str("hair")); sj_set(m, "primitives", P); sj_push(M, m); sj_set(x, "name", sj_str("hair")); sj_set(x, "mesh", sg_i((double)mi)); sj_set(x, "skin", sg_i(0)); sj_push(N, x);
    { StJ *sc = (StJ *)sj_get(root, "scenes"); const int k = (int)sj_d(root, "scene", 0); sc = sc ? sc->kid : NULL; for (int i = 0; sc && i < k; i++) sc = sc->next; StJ *l = sc ? (StJ *)sj_get(sc, "nodes") : NULL; if (!l) { why = "it has no scene"; goto end; } sj_push(l, sg_i(nn)); }
    { StJ *B = (StJ *)sj_get(root, "buffers"); while (b.n & 3) b.d[b.n++] = 0; if (B && B->kid) sj_set(B->kid, "byteLength", sg_i((double)b.n)); }
    StB t = {0}; sj_write(&t, root, 0); while (t.n & 3) sb_s(&t, " ");
    char tmp[4600]; snprintf(tmp, sizeof tmp, "%s.new", o->bake); FILE *w = fopen(tmp, "wb"); const uint32_t A[5] = {0x46546C67u, 2, (uint32_t)(28 + t.n + b.n), (uint32_t)t.n, 0x4E4F534Au}, C[2] = {(uint32_t)b.n, 0x004E4942u};
    int ok = w && fwrite(A, 20, 1, w) == 1 && fwrite(t.p, t.n, 1, w) == 1 && fwrite(C, 8, 1, w) == 1 && fwrite(b.d, b.n, 1, w) == 1; if (w && fclose(w)) ok = 0; free(t.p); if (!ok || rename(tmp, o->bake)) { remove(tmp); why = "it cannot be written"; goto end; }
    printf("hair in %s: %d lines over %d triangles\n", o->bake, lines, tris); rc = 0;
end:
    if (why) fprintf(stderr, "error: the hair did not go into %s: %s\n", o->bake, why);
    if (have) sg_shot_free(&s); sj_free(root); free(b.d); free(f); return rc;
}
