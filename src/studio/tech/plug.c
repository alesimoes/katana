/* ---------- studio/tech/plug.c: as tecnicas no encaixe studio.tech (StTech, studio/api.h) ----------
 * O agente so diz o arquivo (e, se quiser, a parte). Sem parte, a classe de cada material diz quem recebe a tecnica (studio/parts.c);
 * os numeros de qualidade estao aqui. O que muda malha reescreve so as primitivas da parte: texturas, esqueleto e animacoes ficam. */
#define TP_TRIS 2000000      /* teto de triangulos do microrrelevo de uma primitiva */
#define TP_CLOTH_POINTS 150000
#define TP_CLOTH_S 2.0f      /* segundos de queda */
#define TP_CLOTH_HOLD .03f   /* metros presos no alto de cada peca solta: cos, gola, presilha */
#define TP_CLOTH_THICK .0012f
#define TP_SPLATS 400000
#define TP_MAT 256

typedef struct { const char *cls, *relief; } TpRelief;
static const TpRelief TP_RELIEF[] = {{"skin", "pores"}, {"leather", "leather"}, {"cloth", "weave"}, {"scales", "scales"}, {"stone", "stone"}, {"wood", "scratch"}, {"metal", "scratch"}};
/* valores das extensoes de material do glTF por classe; -1: nao mexer */
typedef struct { const char *cls; float rough, metal, coat, coat_rough, trans, ior; } TpLayer;
static const TpLayer TP_LAYER[] = {{"eye", .4f, 0, 1, .03f, 0, 1.376f}, {"glass", .02f, 0, 0, 0, 1, 1.52f}, {"water", .02f, 0, 0, 0, 1, 1.333f},
    {"paint", -1, -1, 1, .05f, 0, 1.5f}, {"leather", -1, -1, .35f, .3f, 0, 1.5f}, {"scales", -1, -1, .6f, .15f, 0, 1.5f}, {"skin", -1, -1, 0, 0, 0, 1.4f}};
static const TpRelief *tp_relief(const char *cls) { for (size_t i = 0; i < sizeof TP_RELIEF / sizeof *TP_RELIEF; i++) if (!strcmp(TP_RELIEF[i].cls, cls)) return &TP_RELIEF[i]; return NULL; }
static const TpLayer *tp_layer(const char *cls) { for (size_t i = 0; i < sizeof TP_LAYER / sizeof *TP_LAYER; i++) if (!strcmp(TP_LAYER[i].cls, cls)) return &TP_LAYER[i]; return NULL; }

static int tp_err(StGot *got, const char *next, const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(got->error, sizeof got->error, fmt, a); va_end(a); snprintf(got->next, sizeof got->next, "%s", next); return 0; }
static void tp_note(StGot *got, const char *fmt, ...) { const size_t n = strlen(got->note); if (n + 2 >= sizeof got->note) return; va_list a; va_start(a, fmt); if (n) strcat(got->note, "; "); const size_t m = strlen(got->note); vsnprintf(got->note + m, sizeof got->note - m, fmt, a); va_end(a); }
static int tp_ext(const char *p, const char *e) { const size_t n = strlen(p), k = strlen(e); return n > k && !strcasecmp(p + n - k, e); }

/* os materiais que recebem a tecnica: a parte pedida (nome ou #numero), senao todos cuja classe a pede */
typedef struct { StAsset a; int n, idx[TP_MAT]; const StClass *cls[TP_MAT]; StJ *m[TP_MAT]; char part[96]; } TpPick;
static int tp_pick(TpPick *k, const StJ *ask, const char *tech, StGot *got) {
    memset(k, 0, sizeof *k); const char *file = sj_s(ask, "file", ""); snprintf(k->part, sizeof k->part, "%s", sj_s(ask, "part", ""));
    if (!file[0]) return tp_err(got, "file=\"parts/hero/hero.glb\"", "file (the .glb) is missing");
    if (!sa_open(&k->a, file)) { sa_close(&k->a); memset(&k->a, 0, sizeof k->a); return tp_err(got, "give a .glb that StudioParts can list", "cannot use %.200s", file); }
    long i = 0; for (StJ *m = sj_get(k->a.j, "materials")->kid; m && k->n < TP_MAT; m = m->next, i++) {
        const StPick p = sa_pick(m); int take;
        if (k->part[0]) take = !strcmp(k->part, "*") || (k->part[0] == '#' ? atol(k->part + 1) == i + 1 : !strcasecmp(k->part, sj_s(m, "name", "")));
        else { char all[200], w[40]; snprintf(all, sizeof all, ",%s,%s,", p.tech, p.also); snprintf(w, sizeof w, ",%s,", tech); take = strstr(all, w) != NULL; }
        if (take) { k->idx[k->n] = (int)i; k->cls[k->n] = p.c; k->m[k->n++] = m; }
    }
    if (!k->n) { sa_close(&k->a); memset(&k->a, 0, sizeof k->a); return tp_err(got, "list the parts with StudioParts and give part", k->part[0] ? "no part is called \"%.60s\"" : "no part of this file has a class that uses %.60s", k->part[0] ? k->part : tech); }
    return 1;
}
static void tp_drop(TpPick *k) { if (k->a.f) sa_close(&k->a); memset(&k->a, 0, sizeof k->a); }
static int tp_find(const TpPick *k, int mat) { for (int i = 0; i < k->n; i++) if (k->idx[i] == mat) return i; return -1; }

/* ======== A: camadas ======== */
static StJ *tp_child(StJ *o, const char *key, int type) { StJ *c = sj_get(o, key); if (!c || c->t != type) { sj_set(o, key, sj_new(type)); c = sj_get(o, key); } return c; }
static void tp_used(StJ *root, const char *name) { StJ *u = tp_child(root, "extensionsUsed", SJ_ARR); for (const StJ *c = u->kid; c; c = c->next) if (c->t == SJ_STR && !strcmp(c->s, name)) return; sj_push(u, sj_str(name)); }
static void tp_extension(StJ *root, StJ *mat, const char *name, const char *k1, double v1, const char *k2, double v2) {
    StJ *o = sj_new(SJ_OBJ); sj_set(o, k1, sj_num(v1)); if (k2) sj_set(o, k2, sj_num(v2)); sj_set(tp_child(mat, "extensions", SJ_OBJ), name, o); tp_used(root, name);
}
static int tp_layers_make(const StAsk *ask, StGot *got) {
    char er[120]; StJ *j = sj_parse(ask->spec, strlen(ask->spec), er, sizeof er); TpPick k; int ok = 0, done = 0;
    if (!tp_ext(ask->out, ".glb")) { tp_err(got, "out=\"parts/hero.glb\"", "out must be a .glb"); goto end; }
    if (!tp_pick(&k, j, "layers", got)) goto end;
    for (int i = 0; i < k.n; i++) {
        const TpLayer *l = tp_layer(k.cls[i]->name); if (!l) continue; StJ *m = k.m[i], *pbr = tp_child(m, "pbrMetallicRoughness", SJ_OBJ); const int tex = sj_get(pbr, "metallicRoughnessTexture") != NULL;      /* com mapa, o mapa manda */
        if (l->rough >= 0 && !tex) sj_set(pbr, "roughnessFactor", sj_num(l->rough));
        if (l->metal >= 0 && !tex) sj_set(pbr, "metallicFactor", sj_num(l->metal));
        if (l->coat > 0) tp_extension(k.a.j, m, "KHR_materials_clearcoat", "clearcoatFactor", l->coat, "clearcoatRoughnessFactor", l->coat_rough);
        if (l->trans > 0) { tp_extension(k.a.j, m, "KHR_materials_transmission", "transmissionFactor", l->trans, NULL, 0); sj_del(m, "alphaMode"); }
        tp_extension(k.a.j, m, "KHR_materials_ior", "ior", l->ior, NULL, 0);
        tp_note(got, "%.40s: %s", sj_s(m, "name", "(no name)"), l->cls); done++;
    }
    if (!done) { tp_err(got, "set the class of the part with StudioParts: eye, glass, water, paint, leather, scales or skin", "no layered material is known for the class of the part (%.40s)", k.cls[0]->name); tp_drop(&k); goto end; }
    ok = sa_save(&k.a, ask->out); if (!ok) tp_err(got, "give another out", "cannot write %.200s", ask->out); else tp_note(got, "written as glTF material extensions; a viewer without them shows the base material");
    tp_drop(&k);
end:
    sj_free(j); return ok;
}

/* ======== edicao de malha: so as primitivas escolhidas, tudo o mais fica como estava ======== */
/* fn: malha no mundo -> malha nova no mundo. 1 = trocar, 0 = deixar, -1 = erro (got preenchido) */
typedef int (*TpOp)(void *ctx, int pick, const TqMesh *in, TqMesh *out, StGot *got);
typedef struct { TpPick *k; TqGF g; StB add; size_t nbin; } TpEdit;
static int tp_elem(const TpEdit *e, int acc, const uint8_t **p, size_t *st, size_t *size, int *count) {      /* bytes crus de um acessor */
    const JV *a = tq_gat(&e->g.js, "accessors", acc), *bv = a ? tq_gat(&e->g.js, "bufferViews", tq_gint(a, "bufferView", -1)) : NULL; if (!bv || tq_gint(bv, "buffer", 0)) return 0;
    const char *ty = jstr(a, "type"); const int ct = tq_gint(a, "componentType", 0), nc = !ty ? 0 : !strcmp(ty, "SCALAR") ? 1 : !strcmp(ty, "VEC2") ? 2 : !strcmp(ty, "VEC3") ? 3 : !strcmp(ty, "VEC4") ? 4 : 0, cs = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : ct == 5121 || ct == 5120 ? 1 : 0;
    const int n = tq_gint(a, "count", 0); if (n < 1 || !nc || !cs) return 0;
    *size = (size_t)nc * cs; 
    const int s = tq_gint(bv, "byteStride", 0); *st = s > 0 ? (size_t)s : *size; const double off = jnum(a, "byteOffset", 0) + jnum(bv, "byteOffset", 0);
    if (off < 0 || off + (double)*st * (n - 1) + (double)*size > (double)e->g.nbin) return 0; *p = e->g.bin + (size_t)off; *count = n; return 1;
}
/* grava um bloco novo no binario e devolve o acessor */
static int tp_acc(TpEdit *e, const void *data, size_t bytes, int count, int comp, const char *type, int normalized, int target, const float *lo, const float *hi) {
    while (e->add.n & 3) sb_add(&e->add, "", 1);
    const size_t off = e->nbin + e->add.n; sb_add(&e->add, data, bytes);
    StJ *root = e->k->a.j, *bvs = tp_child(root, "bufferViews", SJ_ARR), *acs = tp_child(root, "accessors", SJ_ARR), *v = sj_new(SJ_OBJ), *a = sj_new(SJ_OBJ);
    sj_set(v, "buffer", sj_num(0)); sj_set(v, "byteOffset", sj_num((double)off)); sj_set(v, "byteLength", sj_num((double)bytes)); if (target) sj_set(v, "target", sj_num(target)); const long iv = sj_len(bvs); sj_push(bvs, v);
    sj_set(a, "bufferView", sj_num((double)iv)); sj_set(a, "componentType", sj_num(comp)); sj_set(a, "count", sj_num(count)); sj_set(a, "type", sj_str(type)); if (normalized) sj_set(a, "normalized", sj_bool(1));
    if (lo) { StJ *x = sj_new(SJ_ARR), *y = sj_new(SJ_ARR); for (int i = 0; i < 3; i++) { sj_push(x, sj_num(lo[i])); sj_push(y, sj_num(hi[i])); } sj_set(a, "min", x); sj_set(a, "max", y); }
    const int ia = (int)sj_len(acs); sj_push(acs, a); return ia;
}
static TqV tp_solve(const float *b, TqV v) {      /* M^-1 v, com M = parte 3x3 da matriz b */
    const TqV a = tq_v(b[0], b[1], b[2]), c = tq_v(b[4], b[5], b[6]), d = tq_v(b[8], b[9], b[10]), r0 = tq_cross(c, d), r1 = tq_cross(d, a), r2 = tq_cross(a, c); const float det = tq_dot(a, r0);
    if (fabsf(det) < 1e-20f) return tq_g(0);
    return tq_mul(tq_v(tq_dot(r0, v), tq_dot(r1, v), tq_dot(r2, v)), 1 / det);
}
static int tp_prim(TpEdit *e, const JV *pr, StJ *spr, int pick, const float *world, const float *jm, int nj, TpOp fn, void *ctx, StGot *got) {
    const JV *at = jget(pr, "attributes"), *tg = jget(pr, "targets"); if (tq_gint(pr, "mode", 4) != 4 || !at || at->t != J_OBJ) return 0;
    if (tg) { tp_err(got, "use a copy of the model without shape keys, or another part", "the part has shape keys (morph targets), which would be lost"); return -1; }
    int nv = 0, ni = 0, nn = 0, nu = 0, nw = 0, nk = 0; float *p = tq_gacc(&e->g, tq_gint(at, "POSITION", -1), 3, &nv); if (!p) return 0;
    float *id = tq_gacc(&e->g, tq_gint(pr, "indices", -1), 1, &ni), *nr = tq_gacc(&e->g, tq_gint(at, "NORMAL", -1), 3, &nn), *uv = tq_gacc(&e->g, tq_gint(at, "TEXCOORD_0", -1), 2, &nu), *jo = tq_gacc(&e->g, tq_gint(at, "JOINTS_0", -1), 4, &nk), *we = tq_gacc(&e->g, tq_gint(at, "WEIGHTS_0", -1), 4, &nw);
    if (!id) ni = nv;
    const int skin = jm && jo && we && nk == nv && nw == nv, hasuv = uv && nu == nv; int rc = 0, f = 0;
    TqMesh in, out = {0}; TqBvh bv = {0}; tq_mesh_alloc(&in, nv, ni / 3); float (*B)[16] = xalloc((size_t)nv, sizeof *B);
    for (int i = 0; i < nv; i++) {
        float *b = B[i]; memcpy(b, world, 64); if (skin) { float s = 0; memset(b, 0, 64); for (int k = 0; k < 4; k++) { const int j = (int)jo[4 * i + k]; const float w = we[4 * i + k]; if (w <= 0 || j < 0 || j >= nj) continue; s += w; for (int c = 0; c < 16; c++) b[c] += w * jm[16 * j + c]; } if (s > 0) for (int c = 0; c < 16; c++) b[c] /= s; else memcpy(b, world, 64); }
        in.p[i] = tq_m4p(b, tq_v(p[3 * i], p[3 * i + 1], p[3 * i + 2]), 1); if (nr && nn == nv) in.n[i] = tq_norm(tq_m4p(b, tq_v(nr[3 * i], nr[3 * i + 1], nr[3 * i + 2]), 0)); if (hasuv) { in.uv[i][0] = uv[2 * i]; in.uv[i][1] = uv[2 * i + 1]; }
    }
    for (int i = 0; i + 2 < ni; i += 3) { int ok = 1; for (int k = 0; k < 3; k++) { const int v = id ? (int)id[i + k] : i + k; if (v < 0 || v >= nv) ok = 0; in.t[f][k] = v; } f += ok; }
    in.nt = f; if (!nr || nn != nv) tq_mesh_normals(&in, 180);
    if (!f) goto end;
    rc = fn(ctx, pick, &in, &out, got); if (rc != 1) goto end;
    {
        /* de que ponto antigo vem cada ponto novo: o mesmo, ou o canto de maior peso do triangulo mais perto */
        int *src = xalloc((size_t)out.nv, sizeof *src); const int same = out.nv == nv && out.nt == in.nt && !memcmp(out.t, in.t, (size_t)in.nt * sizeof *in.t);
        if (same) for (int i = 0; i < nv; i++) src[i] = i;
        else { tq_bvh_make(&bv, &in); for (int i = 0; i < out.nv; i++) { TqNear q; src[i] = 0; if (tq_bvh_near(&bv, out.p[i], 1e9f, &q)) { const float w = 1 - q.u - q.v; src[i] = in.t[q.id][w >= q.u && w >= q.v ? 0 : q.u >= q.v ? 1 : 2]; } } }
        float *np = xalloc((size_t)out.nv, 12), *nm = xalloc((size_t)out.nv, 12), lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        for (int i = 0; i < out.nv; i++) { const float *b = B[src[i]]; const TqV q = tp_solve(b, tq_sub(out.p[i], tq_v(b[12], b[13], b[14]))), d = tq_norm(tp_solve(b, out.n[i])); const float a[3] = {q.x, q.y, q.z}; memcpy(np + 3 * i, a, 12); nm[3 * i] = d.x; nm[3 * i + 1] = d.y; nm[3 * i + 2] = d.z; for (int c = 0; c < 3; c++) { lo[c] = fminf(lo[c], a[c]); hi[c] = fmaxf(hi[c], a[c]); } }
        StJ *na = sj_new(SJ_OBJ); sj_set(na, "POSITION", sj_num(tp_acc(e, np, (size_t)out.nv * 12, out.nv, 5126, "VEC3", 0, 34962, lo, hi))); sj_set(na, "NORMAL", sj_num(tp_acc(e, nm, (size_t)out.nv * 12, out.nv, 5126, "VEC3", 0, 34962, NULL, NULL)));
        if (hasuv) sj_set(na, "TEXCOORD_0", sj_num(tp_acc(e, out.uv, (size_t)out.nv * 8, out.nv, 5126, "VEC2", 0, 34962, NULL, NULL)));
        for (size_t q = 0; q < at->n && rc == 1; q++) {      /* o resto (juntas, pesos, cor, outra uv) e copiado byte a byte do ponto de origem */
            const char *key = at->k[q]; if (!strcmp(key, "POSITION") || !strcmp(key, "NORMAL") || !strcmp(key, "TEXCOORD_0") || !strcmp(key, "TANGENT")) continue;
            const int acc = tq_gint(at, key, -1); const uint8_t *sp; size_t st, size; int cnt; if (!tp_elem(e, acc, &sp, &st, &size, &cnt) || cnt != nv) { tp_err(got, "import the model again with StudioModel", "the attribute %.30s cannot be read", key); rc = -1; break; }
            const size_t step = (size + 3) & ~(size_t)3; uint8_t *d = xalloc((size_t)out.nv, step); for (int i = 0; i < out.nv; i++) memcpy(d + (size_t)i * step, sp + (size_t)src[i] * st, size);
            const JV *a = tq_gat(&e->g.js, "accessors", acc), *nz = jget(a, "normalized"); const int iacc = tp_acc(e, d, (size_t)out.nv * step, out.nv, tq_gint(a, "componentType", 0), jstr(a, "type"), nz && nz->t == J_BOOL && nz->i, 34962, NULL, NULL); free(d);
            if (step != size) sj_set((StJ *)sj_at(sj_get(e->k->a.j, "bufferViews"), sj_len(sj_get(e->k->a.j, "bufferViews")) - 1), "byteStride", sj_num((double)step));
            sj_set(na, key, sj_num(iacc));
        }
        if (rc == 1) { sj_set(spr, "attributes", na); sj_set(spr, "indices", sj_num(tp_acc(e, out.t, (size_t)out.nt * 12, out.nt * 3, 5125, "SCALAR", 0, 34963, NULL, NULL))); } else sj_free(na);
        free(src); free(np); free(nm);
    }
end:
    tq_bvh_free(&bv); tq_mesh_free(&out); tq_mesh_free(&in); free(B); free(p); free(id); free(nr); free(uv); free(jo); free(we); return rc;
}
/* abre o binario, passa fn nas primitivas dos materiais escolhidos e grava em out; devolve quantas mudaram, -1 = erro */
static int tp_edit(TpPick *k, const char *out, TpOp fn, void *ctx, StGot *got) {
    TpEdit e = {.k = k}; const uint8_t *f = (const uint8_t *)k->a.f;
    if (k->a.rest + 8 > k->a.n || sg_u32(f + k->a.rest) > k->a.n - k->a.rest - 8) { tp_err(got, "import the model again with StudioModel", "the .glb has no binary chunk"); return -1; }
    e.g.bin = f + k->a.rest + 8; e.g.nbin = sg_u32(f + k->a.rest); e.nbin = (e.g.nbin + 3) & ~(size_t)3;
    JP jp = {k->a.f + 20, k->a.f + k->a.rest, 0}; jp_value(&jp, &e.g.js, 0); if (jp.err) { jv_free(&e.g.js); tp_err(got, "import the model again with StudioModel", "the .glb header cannot be read"); return -1; }
    const JV *js = &e.g.js, *a = jget(js, "nodes"); const int nn = a && a->t == J_ARR ? (int)a->n : 0; int done = 0, rc = 0;
    float *w = xalloc((size_t)nn + 1, 64); int *par = xalloc((size_t)nn + 1, 4); uint8_t *dn = xalloc((size_t)nn + 1, 1), *seen = NULL; for (int i = 0; i < nn; i++) par[i] = -1;
    for (int i = 0; i < nn; i++) { const JV *c = jget(tq_gat(js, "nodes", i), "children"); if (c && c->t == J_ARR) for (size_t q = 0; q < c->n; q++) { const int j = (int)c->v[q].i; if (j >= 0 && j < nn && j != i) par[j] = i; } }
    for (int i = 0; i < nn; i++) tq_gworld(js, i, par, w, dn, 0);
    a = jget(js, "meshes"); seen = xalloc((a && a->t == J_ARR ? a->n : 0) + 1, 1);
    for (int i = 0; i < nn && rc >= 0; i++) {
        const JV *no = tq_gat(js, "nodes", i); const int mi = tq_gint(no, "mesh", -1); const JV *me = tq_gat(js, "meshes", mi), *ps = jget(me, "primitives"), *sk = tq_gat(js, "skins", tq_gint(no, "skin", -1)), *jl = jget(sk, "joints"); if (!ps || ps->t != J_ARR || seen[mi]) continue; seen[mi] = 1;
        float *jm = NULL; int nj = 0; if (jl && jl->t == J_ARR) { nj = (int)jl->n; int nb = 0; float *ib = tq_gacc(&e.g, tq_gint(sk, "inverseBindMatrices", -1), 16, &nb); jm = xalloc((size_t)nj + 1, 64); for (int q = 0; q < nj; q++) { const int j = (int)jl->v[q].i; if (j < 0 || j >= nn) continue; if (ib && q < nb) tq_m4mul(w + 16 * j, ib + 16 * q, jm + 16 * q); else memcpy(jm + 16 * q, w + 16 * j, 64); } free(ib); }
        const StJ *sps = sj_get(sj_at(sj_get(k->a.j, "meshes"), mi), "primitives");
        for (size_t q = 0; q < ps->n && rc >= 0; q++) { const int pk = tp_find(k, tq_gint(&ps->v[q], "material", -1)); StJ *spr = (StJ *)sj_at(sps, (long)q); if (pk < 0 || !spr) continue; rc = tp_prim(&e, &ps->v[q], spr, pk, w + 16 * i, jm, nj, fn, ctx, got); done += rc == 1; }
        free(jm);
    }
    if (rc >= 0 && done) {
        while (e.add.n & 3) sb_add(&e.add, "", 1);
        const size_t total = e.nbin + e.add.n;
        sj_set((StJ *)sj_at(sj_get(k->a.j, "buffers"), 0), "byteLength", sj_num((double)total));
        StB s = {0}, o = {0}; sj_write(&s, k->a.j, -1); while (s.n & 3) sb_s(&s, " ");
        const uint32_t h[5] = {0x46546c67, 2, (uint32_t)(28 + s.n + total), (uint32_t)s.n, 0x4e4f534a}, c[2] = {(uint32_t)total, 0x004e4942};
        if (28 + s.n + total > 0xffffffffu) { tp_err(got, "choose a smaller part", "the file would pass 4 GB"); rc = -1; }
        else { sb_add(&o, h, 20); sb_add(&o, s.p, s.n); sb_add(&o, c, 8); sb_add(&o, e.g.bin, e.g.nbin); for (size_t q = e.g.nbin; q < e.nbin; q++) sb_add(&o, "", 1); sb_add(&o, e.add.p, e.add.n); if (!stu_save(out, o.p, o.n)) { tp_err(got, "give another out", "cannot write %.200s", out); rc = -1; } }
        free(s.p); free(o.p);
    }
    free(w); free(par); free(dn); free(seen); free(e.add.p); jv_free(&e.g.js); return rc < 0 ? -1 : done;
}

/* ======== D: microrrelevo ======== */
typedef struct { const TpPick *k; } TpDisp;
static int tp_disp_op(void *ctx, int pick, const TqMesh *in, TqMesh *out, StGot *got) {
    const TpDisp *d = ctx; const char *cls = d->k->cls[pick]->name; const TpRelief *t = tp_relief(cls); if (!t) return 0;
    TqRelief r = *tq_relief_find(t->relief); double area = 0; for (int f = 0; f < in->nt; f++) area += .5 * tq_len(tq_cross(tq_sub(in->p[in->t[f][1]], in->p[in->t[f][0]]), tq_sub(in->p[in->t[f][2]], in->p[in->t[f][0]])));
    const float edge = fmaxf(r.scale / 7, 1.15f * sqrtf((float)(area / (.433 * TP_TRIS)))), seen = tq_relief_fit(&r, edge);
    if (seen <= 0) { tp_note(got, "%.40s: %s of %.1f mm is finer than %d triangles carry on %.2f m2, left as it was (use the relief map of StudioMaterial)", sj_s(d->k->m[pick], "name", cls), r.name, r.scale * 1e3, TP_TRIS, area); return 0; }
    TqDispOpt o = {.edge = edge, .max_tris = TP_TRIS}; TqDispGot g; if (!tq_displace(in, tq_relief_h, &r, &o, out, &g)) return 0;
    tp_note(got, "%.40s: %s at %.0f%%, %d to %ld triangles%s", sj_s(d->k->m[pick], "name", cls), r.name, seen * 100, in->nt, g.tris, g.full ? " (stopped at the limit)" : ""); return 1;
}
/* ======== S: tecido ======== */
typedef struct { const TpPick *k; TqMesh body; float floor; } TpCloth;
static int tp_open_border(const TqMesh *m) {      /* folha (tem borda) ganha espessura; solido fechado nao */
    int *id = tq_weld(m), *cnt = xalloc((size_t)m->nt * 3 + 1, 4), ne = 0, open = 0; TqEdges E; tq_edges_init(&E, (size_t)m->nt * 3 / 2 + 16);
    for (int f = 0; f < m->nt; f++) for (int q = 0; q < 3; q++) { int nw; int *v = tq_edge(&E, id[m->t[f][q]], id[m->t[f][(q + 1) % 3]], &nw); if (nw) *v = ne++; cnt[*v]++; }
    for (int i = 0; i < ne; i++) open += cnt[i] == 1;
    free(E.k); free(E.v); free(id); free(cnt); return open > 0;
}
static int tp_cloth_op(void *ctx, int pick, const TqMesh *in, TqMesh *out, StGot *got) {
    TpCloth *d = ctx; const char *nm = sj_s(d->k->m[pick], "name", "part");
    if (in->nv > TP_CLOTH_POINTS) { tp_err(got, "give a lighter garment (StudioModel(lods=...)) or another part", "%.40s has %d points; the limit for cloth is %d", nm, in->nv, TP_CLOTH_POINTS); return -1; }
    TqClothOpt o = tq_cloth_cotton(); TqCloth c; tq_cloth_init(&c, in, &o); if (d->body.nt) tq_cloth_body(&c, &d->body); tq_cloth_floor(&c, d->floor); tq_cloth_hold(&c, TP_CLOTH_HOLD);
    for (int f = 0; f < (int)(TP_CLOTH_S * 60); f++) tq_cloth_step(&c, 1 / 60.f);
    const TqClothCheck q = tq_cloth_check(&c); TqMesh m = {0}; tq_mesh_add(&m, &c.m, -1); tq_mesh_normals(&m, 60); tq_cloth_free(&c);
    const int shell = tp_open_border(&m); if (shell) { tq_shell(&m, TP_CLOTH_THICK, out); tq_mesh_free(&m); } else *out = m;
    tp_note(got, "%.40s: settled %.0f s, stretch %.1f%%, %d points inside the body%s", nm, TP_CLOTH_S, q.stretch * 100, q.inside, shell ? ", thickness added" : ""); return 1;
}
static int tp_geom_make(const StAsk *ask, StGot *got, const char *tech) {
    char er[120]; StJ *j = sj_parse(ask->spec, strlen(ask->spec), er, sizeof er); TpPick k; int ok = 0; const int cloth = !strcmp(tech, "cloth"); TpCloth cl = {.k = &k}; TpDisp dp = {&k}; TqGlb g = {0};
    if (!tp_ext(ask->out, ".glb")) { tp_err(got, "out=\"parts/hero.glb\"", "out must be a .glb"); goto end; }
    if (!tp_pick(&k, j, tech, got)) goto end;
    if (cloth) {      /* sem parte, so os materiais de classe cloth; o corpo e todo o resto do modelo */
        char e[300]; if (!tq_glb_load(&g, sj_s(j, "file", ""), e, sizeof e)) { tp_err(got, "import the model again with StudioModel", "%.250s", e); tp_drop(&k); goto end; }
        TqV lo, hi; tq_mesh_box(&g.mesh, &lo, &hi); cl.floor = lo.y; tq_mesh_add(&cl.body, &g.mesh, 0); int n = 0; for (int f = 0; f < g.mesh.nt; f++) if (!g.mat[g.mesh.m[f]].blend && tp_find(&k, g.mesh.m[f]) < 0) memcpy(cl.body.t[n++], g.mesh.t[f], 12); cl.body.nt = n;
    }
    {
        const int n = tp_edit(&k, ask->out, cloth ? tp_cloth_op : tp_disp_op, cloth ? (void *)&cl : (void *)&dp, got);
        if (!n) { char why[300]; snprintf(why, sizeof why, "%.290s", got->note); tp_err(got, "choose a part with a class that uses it (StudioParts)", "nothing was changed%s%s", why[0] ? ": " : "", why); }
        ok = n > 0;
    }
    tp_drop(&k);
end:
    tq_mesh_free(&cl.body); tq_glb_free(&g); sj_free(j); return ok;
}
static int tp_disp_make(const StAsk *ask, StGot *got) { return tp_geom_make(ask, got, "displacement"); }
static int tp_cloth_make(const StAsk *ask, StGot *got) { return tp_geom_make(ask, got, "cloth"); }

/* ======== imagem de um modelo com a tecnica aplicada (StudioCompare) ======== */
static void tp_coat(const TqMat *m, const TqPoint *p, TqSurf *s) { (void)p; if (m->a[0] > 0) { s->coat = m->a[0]; s->coat_rough = m->a[1]; s->coat_ior = m->a[2]; s->coat_n = s->n; } }
static TqV tp_frame(TqGlb *g) {      /* centra em x e z, poe no chao; devolve o tamanho */
    TqV lo, hi; tq_mesh_box(&g->mesh, &lo, &hi); tq_mesh_move(&g->mesh, 1, tq_v(-.5f * (lo.x + hi.x), -lo.y, -.5f * (lo.z + hi.z))); return tq_sub(hi, lo);
}
static TqCam tp_camera(TqV size, const StJ *j, int w, int h) {
    const StJ *c = sj_get(j, "camera"), *cx = sj_at(c, 0), *cy = sj_at(c, 1); const float yaw = (cx ? (float)cx->n : 0) * TQ_PI / 180, pit = (cy ? (float)cy->n : 0) * TQ_PI / 180, fov = 28, R = .5f * tq_len(size), D = R / tanf(fov * TQ_PI / 360) * 1.05f * fmaxf(1, (float)h / w);
    const TqV at = tq_v(0, .5f * size.y, 0); return tq_camera(tq_add(at, tq_mul(tq_v(sinf(yaw) * cosf(pit), sinf(pit), cosf(yaw) * cosf(pit)), D)), at, fov, w, h);
}
static int tp_draw(const StAsk *ask, StGot *got, const char *tech) {
    char er[200]; StJ *j = sj_parse(ask->spec, strlen(ask->spec), er, sizeof er); TpPick k; TqGlb g = {0}; int ok = 0; char tmp[4400]; tmp[0] = 0; const char *file = sj_s(j, "file", ""), *use = file; const int lay = !strcmp(tech, "layers");
    const int w = (int)sj_d(j, "width", 768), h = (int)sj_d(j, "height", 768);
    if (w < 16 || h < 16 || w > 4096 || h > 4096) { tp_err(got, "use 768 by 768", "the picture size %dx%d is not valid", w, h); goto end; }
    if (!lay) { snprintf(tmp, sizeof tmp, "%.4000s.tmp.glb", ask->out); const StAsk a = {ask->id, ask->kind, ask->spec, tmp, {0, 0, 0}, ask->seed, 0}; if (!tp_geom_make(&a, got, tech)) goto end; use = tmp; }
    { char e[300]; if (!tq_glb_load(&g, use, e, sizeof e)) { tp_err(got, "import the model again with StudioModel", "%.250s", e); goto end; } }
    {
        const TqV size = tp_frame(&g); TqScene s; tq_scene_init(&s); tq_scene_glb(&s, &g);
        if (lay) { if (!tp_pick(&k, j, "layers", got)) { tq_scene_free(&s); goto end; }
            for (int i = 0; i < k.n; i++) { const TpLayer *l = tp_layer(k.cls[i]->name); if (!l || k.idx[i] >= g.nmat) continue; TqMat *m = &s.mat[k.idx[i]]; if (l->rough >= 0) m->rough = l->rough; if (l->metal >= 0) m->metal = l->metal;
                if (l->trans > 0) { const TqMat *t = tq_mat_find(!strcmp(l->cls, "water") ? "water" : "glass"); *m = *t; } else { m->fn = tp_coat; m->a[0] = l->coat; m->a[1] = l->coat_rough; m->a[2] = l->ior; } }
            tp_drop(&k); }
        tq_studio(&s, .5f * tq_len(size), tq_g(.30f)); const TqCam c = tp_camera(size, j, w, h); TqImg m = tq_img(w, h); tq_draw(&s, &c, &m, 48); ok = tq_img_png(&m, ask->out, 1, 1); tq_img_free(&m); tq_scene_free(&s);
        if (!ok) tp_err(got, "give another out", "cannot write %.200s", ask->out);
    }
end:
    if (tmp[0]) unlink(tmp);
    tq_glb_free(&g); sj_free(j); return ok;
}
static int tp_layers_draw(const StAsk *ask, StGot *got) { return tp_draw(ask, got, "layers"); }
static int tp_disp_draw(const StAsk *ask, StGot *got) { return tp_draw(ask, got, "displacement"); }
static int tp_cloth_draw(const StAsk *ask, StGot *got) { return tp_draw(ask, got, "cloth"); }

/* ======== G: splats de um modelo, para o longe ======== */
static int tp_splats(const StAsk *ask, StGot *got, int draw) {
    char er[200]; StJ *j = sj_parse(ask->spec, strlen(ask->spec), er, sizeof er); TqGlb g = {0}; TqSplats sp = {0}; int ok = 0; const char *file = sj_s(j, "file", "");
    if (!draw && !tp_ext(ask->out, ".ply")) { tp_err(got, "out=\"far/house.ply\"", "out must be a .ply"); goto end; }
    if (!file[0]) { tp_err(got, "file=\"parts/house.glb\"", sj_get(j, "photos") ? "training splats from photos is not built; a .glb can be turned into splats" : "file (the .glb) is missing"); goto end; }
    {
        TqV size;
        if (tp_ext(file, ".ply")) { char e[300]; if (!tq_splats_load(&sp, file, e, sizeof e)) { tp_err(got, "give a .ply of splats or a .glb", "%.250s", e); goto end; } TqV lo = tq_g(1e9f), hi = tq_g(-1e9f); for (int i = 0; i < sp.n; i++) { lo = tq_vmin(lo, sp.s[i].p); hi = tq_vmax(hi, sp.s[i].p); } size = tq_sub(hi, lo); }
        else {
            char e[300]; if (!tq_glb_load(&g, file, e, sizeof e)) { tp_err(got, "import the model again with StudioModel", "%.250s", e); goto end; }
            size = tp_frame(&g); const float R = .5f * tq_len(size); TqScene s; tq_scene_init(&s); tq_scene_glb(&s, &g);      /* sem chao: so o modelo vira manchas */
            const TqV at = tq_v(0, .5f * size.y, 0); tq_env_studio(&s, tq_g(.34f), tq_v(.20f, .21f, .23f), tq_g(.10f)); tq_scene_light(&s, tq_v(-5 * R, 6.5f * R, 5.5f * R), at, 4 * R, 4 * R, tq_v(11.5f, 10.8f, 9.8f), 1); tq_scene_light(&s, tq_v(6.5f * R, 4 * R, 2.5f * R), at, 2.2f * R, 6 * R, tq_v(3.4f, 3.9f, 4.8f), 1);
            tq_splats_bake(&s, TP_SPLATS, 3, 40, 2, 1, &sp); tq_scene_free(&s);
        }
        if (!draw) { ok = tq_splats_save(&sp, ask->out); if (ok) tp_note(got, "%d splats of the model, light baked in; no collision or animation, sharp shine is lost: for far away", sp.n); else tp_err(got, "give another out", "cannot write %.200s", ask->out); }
        else { const int w = (int)sj_d(j, "width", 768), h = (int)sj_d(j, "height", 768); if (w >= 16 && h >= 16 && w <= 4096 && h <= 4096) { const TqCam c = tp_camera(size, j, w, h); TqImg m = tq_img(w, h); ok = tq_splats_draw(&sp, &c, -.12f, tq_g(.12f), &m) && tq_img_png(&m, ask->out, 1, 0); tq_img_free(&m); } if (!ok) tp_err(got, "use 768 by 768", "the picture was not made"); }
    }
end:
    tq_splats_free(&sp); tq_glb_free(&g); sj_free(j); return ok;
}
static int tp_splats_make(const StAsk *ask, StGot *got) { return tp_splats(ask, got, 0); }
static int tp_splats_draw(const StAsk *ask, StGot *got) { return tp_splats(ask, got, 1); }

/* ======== V e P: a cena pronta escolhida pelas palavras ======== */
static const char *tp_word(const StJ *j, const char *const (*tab)[2], size_t n) {
    char w[500]; snprintf(w, sizeof w, "%.450s", sj_s(j, "look", "")); for (char *c = w; *c; c++) *c = (char)tolower((unsigned char)*c);
    for (size_t i = 0; i < n; i++) if (strstr(w, tab[i][0])) return tab[i][1];
    return NULL;
}
static int tp_volume_make(const StAsk *ask, StGot *got) {
    static const char *const K[][2] = {{"cloud", "cloud"}, {"nuvem", "cloud"}, {"fire", "fire"}, {"fogo", "fire"}, {"flame", "fire"}, {"chama", "fire"}, {"smoke", "smoke"}, {"fumaca", "smoke"}, {"fog", "smoke"}, {"steam", "smoke"}, {"dust", "smoke"}, {"poeira", "smoke"}};
    char er[120], png[4400], vol[4400]; StJ *j = sj_parse(ask->spec, strlen(ask->spec), er, sizeof er); const char *what = tp_word(j, K, sizeof K / sizeof *K); sj_free(j);
    const int grid = tp_ext(ask->out, ".kvol"); if (!what) return tp_err(got, "look=\"campfire flames\"", "look must say fire, smoke (also fog, steam, dust) or cloud");
    if (!grid && !tp_ext(ask->out, ".png")) return tp_err(got, "out=\"fx/fire.kvol\"", "out must be a .kvol (density grid and picture) or a .png (picture)");
    snprintf(png, sizeof png, "%.*s.png", (int)(strlen(ask->out) - (grid ? 5 : 4)), ask->out); snprintf(vol, sizeof vol, "%.4300s", ask->out);
    TqArg a = {.n = 0};
#define TP_ARG(key, val) (a.k[a.n] = key, a.v[a.n++] = val)
    TP_ARG("scene", what); TP_ARG("out", png); TP_ARG("spp", "48"); TP_ARG("size", !strcmp(what, "cloud") ? "960x600" : "640x640"); TP_ARG("quality", ".8"); if (grid) TP_ARG("save", vol);
    if (tq_cmd_volume(&a)) return tp_err(got, "try another out", "the volume was not made (the line above says why)");
    tp_note(got, "a ready %s scene, not shaped by size; picture %.200s%s", what, png, grid ? ", density grid in out" : ""); return 1;
}
static int tp_particles_make(const StAsk *ask, StGot *got) {
    static const char *const K[][2] = {{"rain", "rain"}, {"chuva", "rain"}, {"drop", "rain"}, {"spray", "rain"}, {"spark", "sparks"}, {"faisca", "sparks"}, {"ember", "sparks"}, {"grind", "sparks"}};
    char er[120]; StJ *j = sj_parse(ask->spec, strlen(ask->spec), er, sizeof er); const char *what = tp_word(j, K, sizeof K / sizeof *K); sj_free(j);
    if (!what) return tp_err(got, "look=\"sparks from a grinder\"", "look must say sparks or rain; debris and splashes are in StudioPhysics");
    if (!tp_ext(ask->out, ".png")) return tp_err(got, "out=\"fx/sparks.png\"", "out must be a .png: particles are only a picture for now, not a part a game plays");
    TqArg a = {.n = 0}; TP_ARG("scene", what); TP_ARG("out", ask->out); TP_ARG("spp", "48"); TP_ARG("size", "960x600");
#undef TP_ARG
    if (tq_cmd_particles(&a)) return tp_err(got, "try another out", "the particles were not made (the line above says why)");
    tp_note(got, "a picture of a ready %s scene", what); return 1;
}

static const StTech TP_LAYERS = {"layers", tp_layers_make, tp_layers_draw, "clear coat, transmission and index of refraction by class of material", "StudioLayers(file=\"parts/car.glb\", out=\"parts/car.glb\")"};
static const StTech TP_DISP = {"displacement", tp_disp_make, tp_disp_draw, "micro relief as real geometry, by class of material", "StudioDisplacement(file=\"parts/bag.glb\", part=\"leather\", out=\"parts/bag_fine.glb\")"};
static const StTech TP_CLOTH = {"cloth", tp_cloth_make, tp_cloth_draw, "garment settled on the body by cloth simulation", "StudioCloth(file=\"parts/hero.glb\", part=\"shirt\", out=\"parts/hero.glb\")"};
static const StTech TP_SPLAT = {"splats", tp_splats_make, tp_splats_draw, "a model turned into Gaussian splats for far away", "StudioSplats(file=\"parts/house.glb\", out=\"far/house.ply\")"};
static const StTech TP_VOLUME = {"volume", tp_volume_make, NULL, "fire, smoke or cloud as a density grid with a picture", "StudioVolume(look=\"campfire\", out=\"fx/fire.kvol\")"};
static const StTech TP_PARTS = {"particles", tp_particles_make, NULL, "a picture of sparks or rain", "StudioParticles(look=\"grinder sparks\", out=\"fx/sparks.png\")"};
