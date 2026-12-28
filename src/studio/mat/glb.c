/* ---------- studio/mat/glb.c: le e grava GLB, poe o material dentro dele e faz as formas simples do modulo ---------- */
typedef struct { MtlJ *j; CyBuf bin; } MtlGlb;
static MtlJ *mtl_jn(double v) { char t[40]; snprintf(t, sizeof t, "%.9g", v); return mtl_jnew('n', t, strlen(t)); }
static MtlJ *mtl_js(const char *s) { CyBuf b = {0}; mtl_esc(&b, s); MtlJ *j = mtl_jnew('s', (char *)b.p + 1, b.n - 2); cy_free(&b); return j; }
static MtlJ *mtl_jarr(MtlJ *o, const char *k) { MtlJ *a = mtl_jget(o, k); return a ? a : mtl_jadd(o, k, mtl_jnew('a', NULL, 0)); }
static void mtl_jset(MtlJ *o, const char *k, MtlJ *v) {      /* troca o valor de k, ou acrescenta */
    MtlJ *c = mtl_jget(o, k); if (!c) { mtl_jadd(o, k, v); return; }
    c->t = v->t; c->s = v->s; c->c = v->c; c->last = v->last;
}
static MtlJ *mtl_jfmt(const char *f, ...) {
    char t[3000]; va_list a; va_start(a, f); const int n = vsnprintf(t, sizeof t, f, a); va_end(a);
    MtlJ *j = n > 0 && (size_t)n < sizeof t ? mtl_jparse(t, (size_t)n) : NULL; if (!j) mtl_fail("internal: bad JSON"); return j ? j : mtl_jnew('o', NULL, 0);
}
static int mtl_glb_read(const char *path, MtlGlb *g) {
    size_t n; const uint8_t *f = mtl_read(path, (size_t)256 << 20, &n); memset(g, 0, sizeof *g); if (!f) return mtl_next("give the path of a .glb file that exists");
    if (n < 20 || memcmp(f, "glTF", 4) || cy_r32le(f + 4) != 2 || cy_r32le(f + 8) > n || memcmp(f + 16, "JSON", 4)) return mtl_fail("%.200s is not a GLB file (glTF 2.0)", path);
    const size_t jl = cy_r32le(f + 12); if (jl > n - 20) return mtl_fail("%.200s is cut short", path);
    g->j = mtl_jparse((const char *)f + 20, jl); if (!g->j || g->j->t != 'o') return mtl_fail("the JSON inside %.200s is damaged", path);
    const size_t at = 20 + jl; if (at + 8 <= n && !memcmp(f + at + 4, "BIN\0", 4)) { const size_t bl = cy_r32le(f + at); if (bl > n - at - 8) return mtl_fail("%.200s is cut short", path); cy_add(&g->bin, f + at + 8, bl); }
    if (mtl_jget(mtl_jat(mtl_jget(g->j, "buffers"), 0), "uri")) return mtl_fail("%.200s keeps its data in another file", path);
    return 1;
}
static int mtl_glb_write(const char *path, MtlGlb *g) {
    while (g->bin.n & 3) cy_put(&g->bin, 0);
    MtlJ *bs = mtl_jarr(g->j, "buffers"); if (!bs->c) mtl_jadd(bs, NULL, mtl_jnew('o', NULL, 0));
    mtl_jset(bs->c, "byteLength", mtl_jn((double)g->bin.n));
    CyBuf j = {0}, o = {0}; mtl_jput(&j, g->j); while (j.n & 3) cy_put(&j, ' ');
    uint8_t h[28]; memcpy(h, "glTF", 4); cy_w32le(h + 4, 2); cy_w32le(h + 8, (uint32_t)(28 + j.n + g->bin.n)); cy_w32le(h + 12, (uint32_t)j.n); memcpy(h + 16, "JSON", 4);
    cy_add(&o, h, 20); cy_add(&o, j.p, j.n); cy_w32le(h, (uint32_t)g->bin.n); memcpy(h + 4, "BIN\0", 4); cy_add(&o, h, 8); cy_add(&o, g->bin.p, g->bin.n);
    const int ok = mtl_write(path, o.p, o.n); cy_free(&j); cy_free(&o); return ok;
}
static int mtl_view(MtlGlb *g, const void *p, size_t n, int stride, int target) {      /* bytes no fim do buffer; devolve o indice do bufferView */
    while (g->bin.n & 3) cy_put(&g->bin, 0);
    MtlJ *v = mtl_jfmt("{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu}", g->bin.n, n);
    if (stride) mtl_jadd(v, "byteStride", mtl_jn(stride));
    if (target) mtl_jadd(v, "target", mtl_jn(target));
    cy_add(&g->bin, p, n); MtlJ *a = mtl_jarr(g->j, "bufferViews"); mtl_jadd(a, NULL, v); return mtl_jlen(a) - 1;
}
static int mtl_acc(MtlGlb *g, int view, int ctype, int count, const char *type, const float *mm, int nc) {      /* mm: dados para min/max, ou NULL */
    MtlJ *a = mtl_jfmt("{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"}", view, ctype, count, type);
    if (mm) {
        MtlJ *lo = mtl_jnew('a', NULL, 0), *hi = mtl_jnew('a', NULL, 0);
        for (int c = 0; c < nc; c++) { float x = mm[c], y = mm[c]; for (int i = 1; i < count; i++) { const float v = mm[i * nc + c]; if (v < x) x = v; if (v > y) y = v; } mtl_jadd(lo, NULL, mtl_jn(x)); mtl_jadd(hi, NULL, mtl_jn(y)); }
        mtl_jadd(a, "min", lo); mtl_jadd(a, "max", hi);
    }
    MtlJ *l = mtl_jarr(g->j, "accessors"); mtl_jadd(l, NULL, a); return mtl_jlen(l) - 1;
}

/* ---- mapas de 8 bits prontos para gravar: cor (com alfa se ha recorte), normal, e R = sombra, G = rugosidade, B = metal ---- */
enum { MT_COLOR, MT_NORMAL, MT_ORM, MT_EMIT, MT_N };
typedef struct { uint8_t *px[MT_N]; int ch[MT_N], w, h; CyBuf png[MT_N]; } MtlTex;
static uint8_t mtl_u8(float v) { return (uint8_t)(mtl_sat(v) * 255 + 0.5f); }
static void mtl_pack(const MtlMat *t, MtlTex *x) {
    memset(x, 0, sizeof *x); x->w = t->w; x->h = t->h; const size_t n = (size_t)t->w * (size_t)t->h; const int a = t->p.alpha && t->m[MO_OPACITY].p, e = t->m[MO_EMISSIVE].p != NULL;
    x->ch[MT_COLOR] = a ? 4 : 3; x->ch[MT_NORMAL] = x->ch[MT_ORM] = 3; x->ch[MT_EMIT] = e ? 3 : 0;
    for (int k = 0; k < MT_N; k++) if (x->ch[k]) x->px[k] = mtl_alloc(n * (size_t)x->ch[k]);
    for (size_t i = 0; i < n; i++) {
        for (int c = 0; c < 3; c++) { x->px[MT_COLOR][i * (size_t)x->ch[MT_COLOR] + (size_t)c] = mtl_u8(t->m[MO_ALBEDO].p[i * 3 + (size_t)c]); x->px[MT_NORMAL][i * 3 + (size_t)c] = mtl_u8(t->nrm.p[i * 3 + (size_t)c] * 0.5f + 0.5f); if (e) x->px[MT_EMIT][i * 3 + (size_t)c] = mtl_u8(t->m[MO_EMISSIVE].p[i * 3 + (size_t)c]); }
        if (a) x->px[MT_COLOR][i * 4 + 3] = mtl_u8(t->m[MO_OPACITY].p[i]);
        x->px[MT_ORM][i * 3] = mtl_u8(t->m[MO_AO].p[i]); x->px[MT_ORM][i * 3 + 1] = mtl_u8(t->m[MO_ROUGH].p[i]); x->px[MT_ORM][i * 3 + 2] = mtl_u8(t->m[MO_METAL].p[i]);
    }
}
static void mtl_png_job(void *q, int a, int b) { MtlTex *x = q; for (; a < b; a++) if (x->ch[a]) mtl_png(&x->png[a], x->px[a], x->w, x->h, x->ch[a], 8); }
static void mtl_encode(MtlTex *x) { cy_crc32(0, (const uint8_t *)"", 0, 0xEDB88320u); mtl_rows(mtl_png_job, x, MT_N, 1); }      /* a tabela do CRC nasce na primeira chamada: aqui, antes das threads */

/* acrescenta imagens, texturas e material; devolve o indice do material */
static int mtl_embed(MtlGlb *g, MtlTex *x, const MtlProps *p, const char *name, const char *how, uint32_t seed) {
    static const char *const NM[MT_N] = { "color", "normal", "orm", "emissive" }; int tx[MT_N];
    MtlJ *sm = mtl_jarr(g->j, "samplers"), *im = mtl_jarr(g->j, "images"), *te = mtl_jarr(g->j, "textures"), *ma = mtl_jarr(g->j, "materials");
    const int s = mtl_jlen(sm); mtl_jadd(sm, NULL, mtl_jfmt("{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":%d}", p->alpha ? 33071 : 10497));
    for (int k = 0; k < MT_N; k++) {
        tx[k] = -1; if (!x->ch[k]) continue;
        const int v = mtl_view(g, x->png[k].p, x->png[k].n, 0, 0), i = mtl_jlen(im); mtl_jadd(im, NULL, mtl_jfmt("{\"name\":\"%s_%s\",\"mimeType\":\"image/png\",\"bufferView\":%d}", name, NM[k], v));
        tx[k] = mtl_jlen(te); mtl_jadd(te, NULL, mtl_jfmt("{\"sampler\":%d,\"source\":%d}", s, i)); cy_free(&x->png[k]);
    }
    MtlJ *m = mtl_jfmt("{\"name\":\"%s\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":%d},\"metallicRoughnessTexture\":{\"index\":%d},\"metallicFactor\":1,\"roughnessFactor\":1},\"normalTexture\":{\"index\":%d},\"occlusionTexture\":{\"index\":%d}}", name, tx[0], tx[2], tx[1], tx[2]);
    if (tx[MT_EMIT] >= 0) { mtl_jadd(m, "emissiveTexture", mtl_jfmt("{\"index\":%d}", tx[MT_EMIT])); mtl_jadd(m, "emissiveFactor", mtl_jfmt("[1,1,1]")); }
    if (p->alpha) { mtl_jadd(m, "alphaMode", mtl_js(p->alpha == 1 ? "MASK" : "BLEND")); if (p->alpha == 1) mtl_jadd(m, "alphaCutoff", mtl_jn(p->cutoff)); }
    if (p->twosided) mtl_jadd(m, "doubleSided", mtl_jnew('l', "true", 4));
    MtlJ *ex = mtl_jnew('o', NULL, 0);
    if (p->sheen[0] + p->sheen[1] + p->sheen[2] > 0) mtl_jadd(ex, "KHR_materials_sheen", mtl_jfmt("{\"sheenColorFactor\":[%.4g,%.4g,%.4g],\"sheenRoughnessFactor\":%.4g}", mtl_lin(p->sheen[0]), mtl_lin(p->sheen[1]), mtl_lin(p->sheen[2]), p->sheen_rough));
    if (p->clearcoat > 0) mtl_jadd(ex, "KHR_materials_clearcoat", mtl_jfmt("{\"clearcoatFactor\":%.4g,\"clearcoatRoughnessFactor\":%.4g}", p->clearcoat, p->clearcoat_rough));
    if (p->ior != 1.5) mtl_jadd(ex, "KHR_materials_ior", mtl_jfmt("{\"ior\":%.4g}", p->ior));
    if (p->transmission > 0) mtl_jadd(ex, "KHR_materials_transmission", mtl_jfmt("{\"transmissionFactor\":%.4g}", p->transmission));
    if (tx[MT_EMIT] >= 0 && p->emissive > 1) mtl_jadd(ex, "KHR_materials_emissive_strength", mtl_jfmt("{\"emissiveStrength\":%.4g}", p->emissive));
    if (ex->c) {
        MtlJ *u = mtl_jarr(g->j, "extensionsUsed");
        for (const MtlJ *c = ex->c; c; c = c->next) { int has = 0; for (const MtlJ *q = u->c; q; q = q->next) if (q->s && !strcmp(q->s, c->k)) has = 1; if (!has) mtl_jadd(u, NULL, mtl_js(c->k)); }
        mtl_jadd(m, "extensions", ex);
    }
    MtlJ *xt = mtl_jfmt("{\"size_m\":%.6g,\"height_m\":%.6g,\"density\":%.6g,\"friction\":%.4g,\"restitution\":%.4g,\"seed\":%u}", p->size_m, p->height_m, p->density, p->friction, p->bounce, seed);
    mtl_jadd(xt, "source", mtl_js(how)); mtl_jadd(m, "extras", xt);
    mtl_jadd(ma, NULL, m); return mtl_jlen(ma) - 1;
}

/* ---- leitura de acessores do GLB que recebe o material ---- */
typedef struct { const uint8_t *p; int n, stride, es, ct, nc; const char *type; } MtlAcc;
static int mtl_acc_get(const MtlGlb *g, int i, MtlAcc *a) {
    const MtlJ *c = mtl_jat(mtl_jget(g->j, "accessors"), i), *v = c ? mtl_jat(mtl_jget(g->j, "bufferViews"), (int)mtl_jnum(c, "bufferView", -1)) : NULL, *t = mtl_jget(c, "type");
    if (!c || !v || !t || !t->s || mtl_jget(c, "sparse")) return mtl_fail("accessor %d of the model is missing or of a kind this does not read", i);
    a->ct = (int)mtl_jnum(c, "componentType", 0); a->type = t->s; a->n = (int)mtl_jnum(c, "count", 0);
    const int cs = a->ct == 5126 || a->ct == 5125 ? 4 : a->ct == 5122 || a->ct == 5123 ? 2 : a->ct == 5120 || a->ct == 5121 ? 1 : 0; a->nc = !strcmp(a->type, "SCALAR") ? 1 : !strncmp(a->type, "VEC", 3) ? a->type[3] - '0' : 0;
    a->es = cs * a->nc; a->stride = (int)mtl_jnum(v, "byteStride", a->es);
    const double off = mtl_jnum(v, "byteOffset", 0) + mtl_jnum(c, "byteOffset", 0);
    if (!a->es || a->nc > 4 || a->n < 1 || a->stride < a->es || off < 0 || off + (double)a->stride * (a->n - 1) + a->es > (double)g->bin.n) return mtl_fail("accessor %d of the model points outside the file", i);
    a->p = g->bin.p + (size_t)off; return 1;
}
static uint32_t mtl_idx(const MtlAcc *a, int i) { const uint8_t *p = a->p + (size_t)a->stride * (size_t)i; return a->ct == 5125 ? cy_r32le(p) : a->ct == 5123 ? (uint32_t)(p[0] | p[1] << 8) : *p; }
/* coordenadas de textura por projecao em caixa, em metros: cada triangulo usa o eixo da sua normal, entao um vertice so se
 * divide quando os triangulos dele olham para eixos diferentes. A textura fica do tamanho certo em qualquer malha, mesmo sem UV. */
static int mtl_boxmap(MtlGlb *g, MtlJ *prim, const double *scale, double size_m) {
    if (mtl_jget(prim, "targets")) { mtl_next("give that mesh TEXCOORD_0, or choose another target"); return mtl_fail("a mesh with shape keys has no texture coordinates"); }
    if (mtl_jnum(prim, "mode", 4) != 4) return mtl_fail("only triangle meshes can receive a material");
    MtlJ *at = mtl_jget(prim, "attributes"); MtlAcc P, I; const int pi = (int)mtl_jnum(at, "POSITION", -1), ii = (int)mtl_jnum(prim, "indices", -1);
    if (!mtl_acc_get(g, pi, &P)) return 0;
    if (P.ct != 5126 || P.nc != 3) return mtl_fail("the positions of the model are not VEC3 float");
    if (ii >= 0 && !mtl_acc_get(g, ii, &I)) return 0;
    const int n = (ii >= 0 ? I.n : P.n) / 3 * 3; uint32_t *ix = mtl_alloc((size_t)n * 4); if (n < 3) return mtl_fail("the mesh has no triangles");
    for (int i = 0; i < n; i++) { ix[i] = ii >= 0 ? mtl_idx(&I, i) : (uint32_t)i; if (ix[i] >= (uint32_t)P.n) return mtl_fail("the model has an index outside its vertices"); }
    float *uv = mtl_alloc((size_t)n * 8), *ps = mtl_alloc((size_t)n * 12); uint32_t *at6 = mtl_alloc((size_t)P.n * 24), *from = mtl_alloc((size_t)n * 4), *ni = mtl_alloc((size_t)n * 4); int nv = 0;      /* at6: onde ficou o vertice em cada um dos 6 lados, + 1 */
    memset(at6, 0, (size_t)P.n * 24);
    for (int i = 0; i < n; i += 3) {
        double q[3][3]; for (int k = 0; k < 3; k++) { float v[3]; memcpy(v, P.p + (size_t)P.stride * ix[i + k], 12); for (int c = 0; c < 3; c++) q[k][c] = v[c] * scale[c]; }
        double a[3], b[3], N[3]; for (int c = 0; c < 3; c++) { a[c] = q[1][c] - q[0][c]; b[c] = q[2][c] - q[0][c]; }
        N[0] = a[1] * b[2] - a[2] * b[1]; N[1] = a[2] * b[0] - a[0] * b[2]; N[2] = a[0] * b[1] - a[1] * b[0];
        const int ax = fabs(N[1]) >= fabs(N[0]) && fabs(N[1]) >= fabs(N[2]) ? 1 : fabs(N[0]) >= fabs(N[2]) ? 0 : 2; const double s = N[ax] < 0 ? -1 : 1;
        for (int k = 0; k < 3; k++) {
            uint32_t *w = &at6[(size_t)ix[i + k] * 6 + (size_t)(ax * 2 + (s < 0))];
            if (!*w) { const int j = nv++; *w = (uint32_t)nv; from[j] = ix[i + k]; memcpy(ps + j * 3, P.p + (size_t)P.stride * ix[i + k], 12); uv[j * 2] = (float)((ax == 1 ? q[k][0] : ax == 0 ? -q[k][2] * s : q[k][0] * s) / size_m); uv[j * 2 + 1] = (float)((ax == 1 ? q[k][2] * s : -q[k][1]) / size_m); }
            ni[i + k] = *w - 1;
        }
    }
    MtlJ *na = mtl_jnew('o', NULL, 0);
    for (const MtlJ *c = at->c; c; c = c->next) {
        if (!strncmp(c->k, "TEXCOORD_", 9) || !strcmp(c->k, "TANGENT")) continue;
        MtlAcc A; if (!mtl_acc_get(g, (int)mtl_jval(c, -1), &A)) return 0;
        if (A.n != P.n) return mtl_fail("the attributes of the model have different lengths");
        const int st = (A.es + 3) & ~3; uint8_t *d = mtl_alloc((size_t)st * (size_t)nv); for (int i = 0; i < nv; i++) memcpy(d + (size_t)st * (size_t)i, A.p + (size_t)A.stride * from[i], (size_t)A.es);
        const MtlJ *old = mtl_jat(mtl_jget(g->j, "accessors"), (int)mtl_jval(c, 0)), *nm = mtl_jget(old, "normalized"); const int ct = A.ct, isn = nm && nm->s && !strcmp(nm->s, "true"); char ty[8]; snprintf(ty, sizeof ty, "%s", A.type);
        const int v = mtl_view(g, d, (size_t)st * (size_t)nv, st, 34962), id = mtl_acc(g, v, ct, nv, ty, !strcmp(c->k, "POSITION") ? ps : NULL, 3);
        if (isn) mtl_jadd(mtl_jat(mtl_jget(g->j, "accessors"), id), "normalized", mtl_jnew('l', "true", 4));
        mtl_jadd(na, c->k, mtl_jn(id)); mtl_free(d);
    }
    mtl_jadd(na, "TEXCOORD_0", mtl_jn(mtl_acc(g, mtl_view(g, uv, (size_t)nv * 8, 0, 34962), 5126, nv, "VEC2", NULL, 0)));
    const int id = mtl_acc(g, mtl_view(g, ni, (size_t)n * 4, 0, 34963), 5125, n, "SCALAR", NULL, 0);
    at->c = na->c; at->last = na->last;
    mtl_jset(prim, "indices", mtl_jn(id));
    mtl_free(ix); mtl_free(uv); mtl_free(ps); mtl_free(at6); mtl_free(from); mtl_free(ni); return 1;
}
static int mtl_uvscale(MtlGlb *g, MtlJ *prim, double k) {      /* repete a textura k vezes sobre a UV que a malha ja tem */
    MtlJ *at = mtl_jget(prim, "attributes"); MtlAcc A; if (!mtl_acc_get(g, (int)mtl_jnum(at, "TEXCOORD_0", -1), &A)) return 0;
    float *uv = mtl_alloc((size_t)A.n * 8);
    for (int i = 0; i < A.n; i++) for (int c = 0; c < 2; c++) { const uint8_t *p = A.p + (size_t)A.stride * (size_t)i; float v; if (A.ct == 5126) memcpy(&v, p + c * 4, 4); else if (A.ct == 5123) v = (float)(p[c * 2] | p[c * 2 + 1] << 8) / 65535; else v = p[c] / 255.0f; uv[i * 2 + c] = (float)(v * k); }
    const int n = A.n, id = mtl_acc(g, mtl_view(g, uv, (size_t)n * 8, 0, 34962), 5126, n, "VEC2", NULL, 0); mtl_jset(at, "TEXCOORD_0", mtl_jn(id)); mtl_free(uv); return 1;
}
static int mtl_streq(const MtlJ *v, const char *s) { char *t = mtl_jtext(v); return t && !strcmp(t, s); }
/* aplica o material mat aos alvos: "*" ou o nome de um material, malha ou no que exista no GLB. Devolve quantas partes mudaram */
static int mtl_apply(MtlGlb *g, const char *target, int mat, double size_m, double tiles, int box, long *tris) {
    const MtlJ *ms = mtl_jget(g->j, "meshes"), *ns = mtl_jget(g->j, "nodes"), *ma = mtl_jget(g->j, "materials"); int hit = 0, mi = 0; *tris = 0;
    for (MtlJ *m = ms ? ms->c : NULL; m; m = m->next, mi++) {
        int all = !strcmp(target, "*") || mtl_streq(mtl_jget(m, "name"), target); double sc[3] = {1, 1, 1};
        for (const MtlJ *n = ns ? ns->c : NULL; n; n = n->next) if ((int)mtl_jnum(n, "mesh", -1) == mi) { if (mtl_streq(mtl_jget(n, "name"), target)) all = 1; const MtlJ *s = mtl_jget(n, "scale"); if (s) for (int c = 0; c < 3; c++) sc[c] = mtl_jval(mtl_jat(s, c), 1); }
        const MtlJ *ps = mtl_jget(m, "primitives");
        for (MtlJ *p = ps ? ps->c : NULL; p; p = p->next) {
            const MtlJ *at = mtl_jget(p, "attributes"), *pa = mtl_jat(mtl_jget(g->j, "accessors"), (int)mtl_jnum(p, "indices", mtl_jnum(at, "POSITION", -1))); *tris += (long)(mtl_jnum(pa, "count", 0) / 3);
            const int om = (int)mtl_jnum(p, "material", -1); if (!all && !(om >= 0 && mtl_streq(mtl_jget(mtl_jat(ma, om), "name"), target))) continue;
            if (box || !mtl_jget(at, "TEXCOORD_0")) { if (!mtl_boxmap(g, p, sc, size_m)) return 0; }
            else if (tiles != 1 && !mtl_uvscale(g, p, tiles)) return 0;
            mtl_jset(p, "material", mtl_jn(mat)); hit++;
        }
    }
    if (!hit) {
        char all[190] = ""; for (const MtlJ *m = ms ? ms->c : NULL; m; m = m->next) { char *t = mtl_jstr(m, "name"); if (t) snprintf(all + strlen(all), sizeof all - strlen(all), "%s%.40s", all[0] ? ", " : "", t); }
        for (const MtlJ *m = ma ? ma->c : NULL; m; m = m->next) { char *t = mtl_jstr(m, "name"); if (t) snprintf(all + strlen(all), sizeof all - strlen(all), "%s%.40s", all[0] ? ", " : "", t); }
        mtl_next("use \"target\":\"*\", or one of: %.150s", all); return mtl_fail("target \"%.60s\" is not a mesh, node or material of the model", target);
    }
    return hit;
}

/* tira do arquivo o que ficou sem uso (material trocado, imagens dele, vertices antigos) e renumera. Referencias conhecidas do glTF 2.0;
 * com extensao que este codigo nao conhece nada e tirado, porque ela pode apontar para qualquer coisa */
enum { MG_MAT, MG_TEX, MG_IMG, MG_SAM, MG_ACC, MG_VIEW, MG_N };
typedef struct { int *map[MG_N], n[MG_N], write; } MtlGc;
static void mtl_ref(MtlGc *c, int k, MtlJ *v) {      /* write = 0 marca; 1 troca pelo numero novo */
    if (!v || !v->s) return;
    const int i = atoi(v->s); if (i < 0 || i >= c->n[k]) return;
    if (c->write) { char t[16]; snprintf(t, sizeof t, "%d", c->map[k][i]); v->s = mtl_dup(t, strlen(t)); } else c->map[k][i] = 1;
}
static void mtl_ref_tex(MtlGc *c, MtlJ *o) {      /* textureInfo em qualquer profundidade do material: chave terminada em Texture com index */
    for (MtlJ *q = o ? o->c : NULL; q; q = q->next) if (q->t == 'o' && strcmp(q->k ? q->k : "", "extras")) { const size_t l = q->k ? strlen(q->k) : 0; if (l >= 7 && !strcmp(q->k + l - 7, "Texture")) mtl_ref(c, MG_TEX, mtl_jget(q, "index")); mtl_ref_tex(c, q); }
}
static void mtl_ref_all(MtlGc *c, MtlJ *v) { for (MtlJ *q = v ? v->c : NULL; q; q = q->next) mtl_ref(c, MG_ACC, q); }
#define MTL_FOR(q, o, k) for (MtlJ *q = mtl_jget(o, k) ? mtl_jget(o, k)->c : NULL; q; q = q->next)
static void mtl_refs(MtlJ *j, MtlGc *c) {      /* na passada que marca, cada lista so conta os itens ja marcados: por isso a ordem */
    int i = 0;
    MTL_FOR(m, j, "meshes") MTL_FOR(p, m, "primitives") { mtl_ref(c, MG_MAT, mtl_jget(p, "material")); mtl_ref(c, MG_ACC, mtl_jget(p, "indices")); mtl_ref_all(c, mtl_jget(p, "attributes")); MTL_FOR(t, p, "targets") mtl_ref_all(c, t); }
    MTL_FOR(s, j, "skins") mtl_ref(c, MG_ACC, mtl_jget(s, "inverseBindMatrices"));
    MTL_FOR(a, j, "animations") MTL_FOR(s, a, "samplers") { mtl_ref(c, MG_ACC, mtl_jget(s, "input")); mtl_ref(c, MG_ACC, mtl_jget(s, "output")); }
#define MTL_LIVE(k) (c->write || c->map[k][i])
    MTL_FOR(m, j, "materials") { if (MTL_LIVE(MG_MAT)) mtl_ref_tex(c, m); i++; }
    i = 0; MTL_FOR(t, j, "textures") { if (MTL_LIVE(MG_TEX)) { mtl_ref(c, MG_IMG, mtl_jget(t, "source")); mtl_ref(c, MG_SAM, mtl_jget(t, "sampler")); } i++; }
    i = 0; MTL_FOR(m, j, "images") { if (MTL_LIVE(MG_IMG)) mtl_ref(c, MG_VIEW, mtl_jget(m, "bufferView")); i++; }
    i = 0; MTL_FOR(a, j, "accessors") { if (MTL_LIVE(MG_ACC)) mtl_ref(c, MG_VIEW, mtl_jget(a, "bufferView")); i++; }
#undef MTL_LIVE
}
static void mtl_prune(MtlGlb *g) {
    static const char *const L[MG_N] = { "materials", "textures", "images", "samplers", "accessors", "bufferViews" }; MtlGc c; memset(&c, 0, sizeof c);
    MTL_FOR(e, g->j, "extensionsUsed") if (!e->s || !strcmp(e->s, "KHR_materials_variants") || (strncmp(e->s, "KHR_materials_", 14) && strcmp(e->s, "KHR_texture_transform") && strcmp(e->s, "KHR_mesh_quantization") && strcmp(e->s, "KHR_lights_punctual"))) return;
    MTL_FOR(a, g->j, "accessors") if (mtl_jget(a, "sparse")) return;
    double sum = 0; MTL_FOR(v, g->j, "bufferViews") { const double o = mtl_jnum(v, "byteOffset", 0), n = mtl_jnum(v, "byteLength", -1); if (mtl_jnum(v, "buffer", 0) != 0 || o < 0 || n < 0 || o + n > (double)g->bin.n || (sum += n) > 2.0 * (double)g->bin.n) return; }
    for (int k = 0; k < MG_N; k++) { c.n[k] = mtl_jlen(mtl_jget(g->j, L[k])); c.map[k] = mtl_alloc((size_t)(c.n[k] + 1) * sizeof(int)); }
    mtl_refs(g->j, &c);
    CyBuf nb = {0}; int at = 0;
    MTL_FOR(v, g->j, "bufferViews") if (c.map[MG_VIEW][at++]) { while (nb.n & 3) cy_put(&nb, 0); const size_t o = (size_t)mtl_jnum(v, "byteOffset", 0), n = (size_t)mtl_jnum(v, "byteLength", 0); mtl_jset(v, "byteOffset", mtl_jn((double)nb.n)); cy_add(&nb, g->bin.p + o, n); }
    cy_free(&g->bin); g->bin = nb;
    for (int k = 0; k < MG_N; k++) {      /* tira das listas e da o numero novo */
        MtlJ *a = mtl_jget(g->j, L[k]), *q = a ? a->c : NULL; int n = 0, i = 0; if (!a) continue;
        a->c = a->last = NULL;
        while (q) { MtlJ *nx = q->next; q->next = NULL; if (c.map[k][i]) { mtl_jadd(a, NULL, q); c.map[k][i] = n++; } i++; q = nx; }
        if (!n) for (MtlJ **p = &g->j->c, *pv = NULL; *p; pv = *p, p = &(*p)->next) if (*p == a) { if (g->j->last == a) g->j->last = pv; *p = a->next; break; }      /* lista vazia nao e permitida no glTF */
    }
    c.write = 1; mtl_refs(g->j, &c);
}

/* ---- malha propria: posicao, normal, tangente, UV. Y para cima, metros, origem no meio da base ---- */
typedef struct { float *p, *n, *t, *uv; uint32_t *ix; int nv, ni, cv, ci; } MtlMesh;
static void mtl_mnew(MtlMesh *m, int nv, int ni) { memset(m, 0, sizeof *m); m->cv = nv; m->ci = ni; m->p = mtl_alloc((size_t)nv * 12); m->n = mtl_alloc((size_t)nv * 12); m->t = mtl_alloc((size_t)nv * 16); m->uv = mtl_alloc((size_t)nv * 8); m->ix = mtl_alloc((size_t)ni * 4); }
static int mtl_vert(MtlMesh *m, const double *p, const double *n, const double *t, double u, double v) {
    const int i = m->nv++; for (int c = 0; c < 3; c++) { m->p[i * 3 + c] = (float)p[c]; m->n[i * 3 + c] = (float)n[c]; m->t[i * 4 + c] = (float)t[c]; }
    m->t[i * 4 + 3] = 1; m->uv[i * 2] = (float)u; m->uv[i * 2 + 1] = (float)v; return i;
}
static void mtl_tri(MtlMesh *m, int a, int b, int c) { m->ix[m->ni++] = (uint32_t)a; m->ix[m->ni++] = (uint32_t)b; m->ix[m->ni++] = (uint32_t)c; }
/* retangulo com centro c, meio-lado a (direita, tangente) e b (para cima na textura): normal = a x b */
static void mtl_quad(MtlMesh *m, const double *c, const double *a, const double *b, const double *uv) {
    double n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }, t[3], l = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), k = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); int q[4];
    for (int i = 0; i < 3; i++) { n[i] /= l; t[i] = a[i] / k; }
    for (int i = 0; i < 4; i++) { const double s = i == 1 || i == 2 ? 1 : -1, r = i >= 2 ? 1 : -1, p[3] = { c[0] + s * a[0] + r * b[0], c[1] + s * a[1] + r * b[1], c[2] + s * a[2] + r * b[2] }; q[i] = mtl_vert(m, p, n, t, s > 0 ? uv[2] : uv[0], r > 0 ? uv[1] : uv[3]); }
    mtl_tri(m, q[0], q[1], q[2]); mtl_tri(m, q[0], q[2], q[3]);
}
static void mtl_mbox(MtlMesh *m, double x, double y, double z, double s) {
    mtl_mnew(m, 24, 36); const double X = x / 2, Y = y / 2, Z = z / 2, c = Y;
    mtl_quad(m, (double[]){0, c, Z}, (double[]){X, 0, 0}, (double[]){0, Y, 0}, (double[]){0, 0, x / s, y / s}); mtl_quad(m, (double[]){0, c, -Z}, (double[]){-X, 0, 0}, (double[]){0, Y, 0}, (double[]){0, 0, x / s, y / s});
    mtl_quad(m, (double[]){X, c, 0}, (double[]){0, 0, -Z}, (double[]){0, Y, 0}, (double[]){0, 0, z / s, y / s}); mtl_quad(m, (double[]){-X, c, 0}, (double[]){0, 0, Z}, (double[]){0, Y, 0}, (double[]){0, 0, z / s, y / s});
    mtl_quad(m, (double[]){0, y, 0}, (double[]){X, 0, 0}, (double[]){0, 0, -Z}, (double[]){0, 0, x / s, z / s}); mtl_quad(m, (double[]){0, 0, 0}, (double[]){X, 0, 0}, (double[]){0, 0, Z}, (double[]){0, 0, x / s, z / s});
}
/* bola (elipsoide) ou cilindro (com tampas); a volta leva um numero inteiro de repeticoes, para a costura casar */
static void mtl_mround(MtlMesh *m, int cyl, double x, double y, double z, double s, int seg) {
    const int ring = cyl ? 1 : seg / 2; mtl_mnew(m, (seg + 1) * (ring + 1) + (cyl ? 2 * (seg + 2) : 0), (cyl ? 4 * seg : 2 * seg * (ring - 1)) * 3);
    const double w = MTL_PI * (x + z) / 2; int ru = (int)floor(w / s + 0.5); if (ru < 1) ru = 1;
    const double rv = cyl ? y / s : w / 2 / s;
    for (int j = 0; j <= ring; j++) for (int i = 0; i <= seg; i++) {
        const double a = 2 * MTL_PI * i / seg, b = MTL_PI * j / ring, sb = cyl ? 1 : sin(b), cb = cyl ? 0 : cos(b), sa = i == seg ? 0 : sin(a), ca = i == seg ? 1 : cos(a);
        const double p[3] = { sa * sb * x / 2, cyl ? y * (1 - j) : y / 2 * (1 + cb), ca * sb * z / 2 }; double n[3] = { sa * sb / x, cb / y, ca * sb / z }, t[3] = { ca * x, 0, -sa * z };
        const double l = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), k = sqrt(t[0] * t[0] + t[2] * t[2]); for (int c = 0; c < 3; c++) { n[c] /= l; t[c] /= k; }
        mtl_vert(m, p, n, t, (double)i / seg * ru, (double)j / ring * rv);
    }
    for (int j = 0; j < ring; j++) for (int i = 0; i < seg; i++) { const int a = j * (seg + 1) + i, b = a + seg + 1; if (cyl || j) mtl_tri(m, a, b, a + 1); if (cyl || j < ring - 1) mtl_tri(m, a + 1, b, b + 1); }
    if (cyl) for (int e = 0; e < 2; e++) {
        const double n[3] = { 0, e ? -1 : 1, 0 }, t[3] = { 1, 0, 0 }, sg = e ? -1 : 1; const int c0 = mtl_vert(m, (double[]){0, e ? 0 : y, 0}, n, t, 0, 0); int f = 0;
        for (int i = 0; i <= seg; i++) { const double a = 2 * MTL_PI * i / seg, px = sin(a) * x / 2, pz = cos(a) * z / 2; const int v = mtl_vert(m, (double[]){px, e ? 0 : y, pz}, n, t, px / s, sg * pz / s); if (!i) f = v; }
        for (int i = 0; i < seg; i++) { if (e) mtl_tri(m, c0, f + i + 1, f + i); else mtl_tri(m, c0, f + i, f + i + 1); }
    }
}
/* n folhas cruzadas em pe, para tufos, copas e cabelo */
static void mtl_mcard(MtlMesh *m, double x, double y, double z, int n) {
    mtl_mnew(m, n * 4, n * 6);
    for (int i = 0; i < n; i++) { const double a = MTL_PI * i / n; mtl_quad(m, (double[]){0, y / 2, 0}, (double[]){cos(a) * x / 2, 0, -sin(a) * z / 2}, (double[]){0, y / 2, 0}, (double[]){0, 0, 1, 1}); }
}
static int mtl_mesh_json(MtlGlb *g, const MtlMesh *m, const char *name, int mat) {
    const int p = mtl_acc(g, mtl_view(g, m->p, (size_t)m->nv * 12, 0, 34962), 5126, m->nv, "VEC3", m->p, 3), n = mtl_acc(g, mtl_view(g, m->n, (size_t)m->nv * 12, 0, 34962), 5126, m->nv, "VEC3", NULL, 0),
              t = mtl_acc(g, mtl_view(g, m->t, (size_t)m->nv * 16, 0, 34962), 5126, m->nv, "VEC4", NULL, 0), u = mtl_acc(g, mtl_view(g, m->uv, (size_t)m->nv * 8, 0, 34962), 5126, m->nv, "VEC2", NULL, 0), i = mtl_acc(g, mtl_view(g, m->ix, (size_t)m->ni * 4, 0, 34963), 5125, m->ni, "SCALAR", NULL, 0);
    MtlJ *ms = mtl_jarr(g->j, "meshes"); mtl_jadd(ms, NULL, mtl_jfmt("{\"name\":\"%s\",\"primitives\":[{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"TANGENT\":%d,\"TEXCOORD_0\":%d},\"indices\":%d,\"material\":%d}]}", name, p, n, t, u, i, mat));
    return mtl_jlen(ms) - 1;
}
static void mtl_glb_new(MtlGlb *g) { memset(g, 0, sizeof *g); g->j = mtl_jfmt("{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana studio\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[],\"buffers\":[{\"byteLength\":0}]}"); }
