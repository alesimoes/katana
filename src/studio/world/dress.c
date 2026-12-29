/* ---------- studio/world/dress.c: a aparencia do ambiente (docs/studio/world.md) ----------
 * src/body/world_*.c faz a planta, a colisao e a conferencia. Aqui entra o que se ve: texturas PBR em cada superficie (as do modulo de
 * materiais, ou fotos do usuario), relevo com camadas que se misturam, e os modelos realistas do usuario no lugar de cada arvore, carro,
 * poste, movel ou construcao. Cada modelo entra no arquivo uma vez so e aparece quantas vezes a cena pedir. Prefixo wd_. */

/* ---- glTF do usuario: .glb, ou .gltf com os arquivos ao lado ---- */
static size_t wd_b64(const char *s, uint8_t *o) {
    size_t n = 0; unsigned a = 0; int k = 0;
    for (; *s && *s != '='; s++) { const char c = *s; const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; if (v < 0) continue; a = a << 6 | (unsigned)v; if (++k == 4) { o[n++] = (uint8_t)(a >> 16); o[n++] = (uint8_t)(a >> 8); o[n++] = (uint8_t)a; k = 0; a = 0; } }
    if (k == 3) { o[n++] = (uint8_t)(a >> 10); o[n++] = (uint8_t)(a >> 2); } else if (k == 2) o[n++] = (uint8_t)(a >> 4);
    return n;
}
static const uint8_t *wd_uri(const char *base, char *uri, size_t *n) {      /* dado embutido, ou arquivo ao lado do modelo */
    if (!strncmp(uri, "data:", 5)) { const char *c = strstr(uri, ";base64,"); if (!c) { mtl_fail("a data address of the model is not base64"); return NULL; } uint8_t *o = mtl_alloc(strlen(c)); *n = wd_b64(c + 8, o); return o; }
    if (uri[0] == '/' || strstr(uri, "..") || strstr(uri, "://")) { mtl_next("keep the files of a .gltf in its own folder, or use a .glb"); mtl_fail("the model points to %.120s, outside its folder", uri); return NULL; }
    char *w = uri, p[1500]; for (const char *q = uri; *q; q++) { unsigned h; if (*q == '%' && isxdigit((unsigned char)q[1]) && isxdigit((unsigned char)q[2]) && sscanf(q + 1, "%2x", &h) == 1 && h) { *w++ = (char)h; q += 2; } else *w++ = *q; } *w = 0;
    const char *s = strrchr(base, '/'); snprintf(p, sizeof p, "%.*s%s", s ? (int)(s - base + 1) : 0, base, uri); return mtl_read(p, (size_t)1 << 30, n);
}
static int wd_gltf_read(const char *path, MtlGlb *g) {
    const size_t l = strlen(path); if (l < 6 || strcasecmp(path + l - 5, ".gltf")) return mtl_glb_read(path, g);
    size_t n; const uint8_t *f = mtl_read(path, (size_t)64 << 20, &n); memset(g, 0, sizeof *g); if (!f) return mtl_next("give the path of a .glb or .gltf file that exists");
    g->j = mtl_jparse((const char *)f, n); if (!g->j || g->j->t != 'o') return mtl_fail("%.200s is not valid glTF", path);
    const MtlJ *bu = mtl_jget(g->j, "buffers"); if (mtl_jlen(bu) != 1) return mtl_fail("%.200s must have one buffer", path);
    char *u = mtl_jstr(bu->c, "uri"); if (!u) return mtl_fail("%.200s has no data file", path);
    const uint8_t *d = wd_uri(path, u, &n); if (!d) return 0; cy_add(&g->bin, d, n); mtl_free((void *)d);
    return 1;
}
/* imagens fora do arquivo passam para dentro dele */
static int wd_images(MtlGlb *g, const char *path) {
    MTL_FOR(im, g->j, "images") {
        if (mtl_jget(im, "bufferView")) continue;
        char *u = mtl_jstr(im, "uri"); size_t n; const uint8_t *d; if (!u || !(d = wd_uri(path, u, &n))) return mtl_fail("a picture of %.160s is missing", path);
        const char *kd = img_kind(d, n); if (!kd || (strcmp(kd, "png") && strcmp(kd, "jpeg"))) return mtl_fail("a picture of %.160s is not PNG or JPEG", path);
        const int v = mtl_view(g, d, n, 0, 0); mtl_free((void *)d); char mt[24]; snprintf(mt, sizeof mt, "image/%s", kd);
        for (MtlJ **q = &im->c, *pv = NULL; *q; pv = *q, q = &(*q)->next) if (!strcmp((*q)->k, "uri")) { if (im->last == *q) im->last = pv; *q = (*q)->next; break; }
        mtl_jset(im, "mimeType", mtl_js(mt)); mtl_jset(im, "bufferView", mtl_jn(v));
    }
    return 1;
}

/* ---- matrizes 4x4 por colunas, como no glTF ---- */
typedef struct { double m[16]; } WdM;
static const WdM WD_ID = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
static WdM wd_mul(const WdM *a, const WdM *b) { WdM o; for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) { double s = 0; for (int k = 0; k < 4; k++) s += a->m[k * 4 + r] * b->m[c * 4 + k]; o.m[c * 4 + r] = s; } return o; }
static WdM wd_node(const MtlJ *n) {
    const MtlJ *m = mtl_jget(n, "matrix"); WdM o = WD_ID; if (m) { for (int i = 0; i < 16; i++) o.m[i] = mtl_jval(mtl_jat(m, i), WD_ID.m[i]); return o; }
    double t[3], q[4], s[3]; for (int i = 0; i < 4; i++) { q[i] = mtl_jval(mtl_jat(mtl_jget(n, "rotation"), i), i == 3); if (i < 3) { t[i] = mtl_jval(mtl_jat(mtl_jget(n, "translation"), i), 0); s[i] = mtl_jval(mtl_jat(mtl_jget(n, "scale"), i), 1); } }
    const double x = q[0], y = q[1], z = q[2], w = q[3], R[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
    for (int c = 0; c < 3; c++) { for (int r = 0; r < 3; r++) o.m[c * 4 + r] = R[c * 3 + r] * s[c]; o.m[12 + c] = t[c]; }
    return o;
}

/* ---- um modelo do usuario ja dentro da cena ---- */
typedef struct { WdM m; int mesh; } WdPiece;
typedef struct { char *path; WdPiece *p; int np, used; double lo[3], hi[3]; long tris; double turn; } WdModel;      /* turn: giro que leva a frente do modelo a +Z */
#define WD_MODELS 64
typedef struct { MtlGlb g; WdModel md[WD_MODELS]; int nmd; int pick[WG_N][16], npick[WG_N]; char tmp[1500]; } WdJob;
static void wd_shift(MtlJ *v, int by) { if (v && v->s) { char t[24]; snprintf(t, sizeof t, "%d", atoi(v->s) + by); v->s = mtl_dup(t, strlen(t)); } }
static void wd_shift_tex(MtlJ *o, int by) { for (MtlJ *q = o ? o->c : NULL; q; q = q->next) if (q->t == 'o' && strcmp(q->k ? q->k : "", "extras")) { const size_t l = q->k ? strlen(q->k) : 0; if (l >= 7 && !strcmp(q->k + l - 7, "Texture")) wd_shift(mtl_jget(q, "index"), by); wd_shift_tex(q, by); } }
static void wd_drop(MtlJ *o, const char *k) { for (MtlJ **q = &o->c, *pv = NULL; *q; pv = *q, q = &(*q)->next) if (!strcmp((*q)->k, k)) { if (o->last == *q) o->last = pv; *q = (*q)->next; return; } }
static WdM wd_world(const MtlJ *const *nd, int nn, int i) {      /* matriz de um no no mundo, subindo pelos pais */
    WdM w = wd_node(nd[i]);
    for (int up = 0; up < 256; up++) { int f = -1; for (int k = 0; k < nn && f < 0; k++) MTL_FOR(c, nd[k], "children") if ((int)mtl_jval(c, -1) == i) f = k; if (f < 0) break; const WdM l = wd_node(nd[f]); w = wd_mul(&l, &w); i = f; }
    return w;
}
static void wd_pieces(const MtlGlb *g, const int *mesh0, const MtlJ *const *nd, int nn, int i, WdM up, int depth, WdModel *d, int *cap) {
    if (i < 0 || i >= nn || depth > 64) return;
    const MtlJ *n = nd[i]; const WdM l = wd_node(n); WdM w = wd_mul(&up, &l); const int me = (int)mtl_jnum(n, "mesh", -1), sk = (int)mtl_jnum(n, "skin", -1);
    if (me >= 0) {
        WdM at = w;
        if (sk >= 0) {      /* malha com esqueleto: a pose de repouso, dada pelo primeiro osso */
            const MtlJ *s = mtl_jat(mtl_jget(g->j, "skins"), sk), *ib = mtl_jget(s, "inverseBindMatrices"); const int j0 = (int)mtl_jval(mtl_jat(mtl_jget(s, "joints"), 0), -1); at = WD_ID;
            const MtlJ *ac = ib ? mtl_jat(mtl_jget(g->j, "accessors"), (int)mtl_jval(ib, -1)) : NULL, *bv = ac ? mtl_jat(mtl_jget(g->j, "bufferViews"), (int)mtl_jnum(ac, "bufferView", -1)) : NULL;
            if (j0 >= 0 && j0 < nn) { at = wd_world(nd, nn, j0); const double off = bv ? mtl_jnum(bv, "byteOffset", 0) + mtl_jnum(ac, "byteOffset", 0) : -1; if (off >= 0 && off + 64 <= (double)g->bin.n) { float f[16]; WdM I; memcpy(f, g->bin.p + (size_t)off, 64); for (int k = 0; k < 16; k++) I.m[k] = f[k]; at = wd_mul(&at, &I); } }
        }
        if (d->np == *cap) { WdPiece *q = mtl_alloc((size_t)(*cap = *cap ? *cap * 2 : 16) * sizeof *q); memcpy(q, d->p, (size_t)d->np * sizeof *q); d->p = q; }
        d->p[d->np++] = (WdPiece){at, *mesh0 + me};
        MTL_FOR(p, mtl_jat(mtl_jget(g->j, "meshes"), me), "primitives") {
            const MtlJ *a = mtl_jat(mtl_jget(g->j, "accessors"), (int)mtl_jnum(mtl_jget(p, "attributes"), "POSITION", -1)), *lo = mtl_jget(a, "min"), *hi = mtl_jget(a, "max"), *ix = mtl_jat(mtl_jget(g->j, "accessors"), (int)mtl_jnum(p, "indices", -1));
            d->tris += (long)(mtl_jnum(ix ? ix : a, "count", 0) / 3); if (!lo || !hi) continue;
            for (int c = 0; c < 8; c++) for (int r = 0; r < 3; r++) { double v = at.m[12 + r]; for (int k = 0; k < 3; k++) v += at.m[k * 4 + r] * mtl_jval(mtl_jat(c >> k & 1 ? hi : lo, k), 0); if (v < d->lo[r]) d->lo[r] = v; if (v > d->hi[r]) d->hi[r] = v; }
        }
    }
    MTL_FOR(c, n, "children") wd_pieces(g, mesh0, nd, nn, (int)mtl_jval(c, -1), w, depth + 1, d, cap);
}
/* triangulo virado ao contrario da propria normal (comum em pecas espelhadas): troca dois cantos, no lugar. A forma nao muda */
static void wd_turn(MtlGlb *a) {
    int done[4096], nd = 0;
    MTL_FOR(m, a->j, "meshes") MTL_FOR(p, m, "primitives") {
        const MtlJ *at = mtl_jget(p, "attributes"); const int ip = (int)mtl_jnum(at, "POSITION", -1), in = (int)mtl_jnum(at, "NORMAL", -1), ix = (int)mtl_jnum(p, "indices", -1); if (ip < 0 || in < 0 || ix < 0 || (int)mtl_jnum(p, "mode", 4) != 4 || nd == 4096) continue;
        int seen = 0; for (int i = 0; i < nd; i++) seen |= done[i] == ix; if (seen) continue; done[nd++] = ix;
        MtlAcc P, N, I; if (!mtl_acc_get(a, ip, &P) || !mtl_acc_get(a, in, &N) || !mtl_acc_get(a, ix, &I) || N.n != P.n || (int)mtl_jnum(mtl_jat(mtl_jget(a->j, "accessors"), in), "componentType", 0) != 5126 || (int)mtl_jnum(mtl_jat(mtl_jget(a->j, "accessors"), ip), "componentType", 0) != 5126) continue;
        for (int i = 0; i + 2 < I.n; i += 3) {
            int v[3], ok = 1; float q[3][3], n[3]; double d = 0; for (int k = 0; k < 3; k++) { v[k] = mtl_idx(&I, i + k); ok &= v[k] >= 0 && v[k] < P.n; } if (!ok) continue;
            for (int k = 0; k < 3; k++) memcpy(q[k], P.p + (size_t)P.stride * (size_t)v[k], 12);
            double e[2][3]; for (int k = 0; k < 3; k++) { e[0][k] = q[1][k] - q[0][k]; e[1][k] = q[2][k] - q[0][k]; }
            for (int c = 0; c < 3; c++) { memcpy(n, N.p + (size_t)N.stride * (size_t)v[c], 12); for (int k = 0; k < 3; k++) d += n[k] * (e[0][(k + 1) % 3] * e[1][(k + 2) % 3] - e[0][(k + 2) % 3] * e[1][(k + 1) % 3]); }
            if (d < 0) { uint8_t t[4], *x = (uint8_t *)I.p + (size_t)I.stride * (size_t)(i + 1), *y = x + I.stride; const size_t w = (size_t)(I.stride < 4 ? I.stride : 4); memcpy(t, x, w); memcpy(x, y, w); memcpy(y, t, w); }
        }
    }
}
/* le o modelo e poe as partes dele nas listas da cena, com os numeros deslocados */
static int wd_merge(WdJob *w, WdModel *d) {
    MtlGlb a; if (!wd_gltf_read(d->path, &a)) { cy_free(&a.bin); return 0; }
    if (!wd_images(&a, d->path)) { cy_free(&a.bin); return 0; }
    MTL_FOR(e, a.j, "extensionsRequired") if (e->s && (!strcmp(e->s, "KHR_draco_mesh_compression") || !strcmp(e->s, "EXT_meshopt_compression") || !strcmp(e->s, "KHR_texture_basisu"))) { mtl_next("import it first: StudioModel(file=\"%.80s\", out=\"parts\"), and use the .glb it writes", d->path); mtl_fail("%.160s is compressed with %.60s", d->path, e->s); cy_free(&a.bin); return 0; }
    wd_turn(&a);
    static const char *const L[] = {"bufferViews", "accessors", "images", "samplers", "textures", "materials", "meshes"}; int at[7]; MtlJ *to[7];
    for (int i = 0; i < 7; i++) { to[i] = mtl_jarr(w->g.j, L[i]); at[i] = mtl_jlen(to[i]); }
    const MtlJ *ns = mtl_jget(a.j, "nodes"); const int nn = mtl_jlen(ns); const MtlJ **nd = mtl_alloc((size_t)(nn + 1) * sizeof *nd); { int i = 0; for (const MtlJ *n = ns ? ns->c : NULL; n; n = n->next) nd[i++] = n; }
    const MtlJ *sc = mtl_jat(mtl_jget(a.j, "scenes"), (int)mtl_jnum(a.j, "scene", 0)); int cap = 0; for (int k = 0; k < 3; k++) { d->lo[k] = 1e30; d->hi[k] = -1e30; }
    if (sc) { MTL_FOR(c, sc, "nodes") wd_pieces(&a, &at[6], nd, nn, (int)mtl_jval(c, -1), WD_ID, 0, d, &cap); }
    else for (int i = 0; i < nn; i++) { int kid = 0; for (int k = 0; k < nn && !kid; k++) MTL_FOR(c, nd[k], "children") if ((int)mtl_jval(c, -1) == i) kid = 1; if (!kid) wd_pieces(&a, &at[6], nd, nn, i, WD_ID, 0, d, &cap); }
    if (!d->np || !(d->hi[1] > d->lo[1])) { cy_free(&a.bin); mtl_next("give a .glb with a visible model"); return mtl_fail("%.200s has no mesh in its scene", d->path); }
    while (w->g.bin.n & 3) cy_put(&w->g.bin, 0);
    const size_t base = w->g.bin.n; cy_add(&w->g.bin, a.bin.p, a.bin.n); cy_free(&a.bin);
    MTL_FOR(v, a.j, "bufferViews") mtl_jset(v, "byteOffset", mtl_jn(mtl_jnum(v, "byteOffset", 0) + (double)base));
    MTL_FOR(v, a.j, "accessors") { wd_shift(mtl_jget(v, "bufferView"), at[0]); MtlJ *s = mtl_jget(v, "sparse"); if (s) { wd_shift(mtl_jget(mtl_jget(s, "indices"), "bufferView"), at[0]); wd_shift(mtl_jget(mtl_jget(s, "values"), "bufferView"), at[0]); } }
    MTL_FOR(v, a.j, "images") wd_shift(mtl_jget(v, "bufferView"), at[0]);
    MTL_FOR(v, a.j, "textures") { wd_shift(mtl_jget(v, "source"), at[2]); wd_shift(mtl_jget(v, "sampler"), at[3]); }
    MTL_FOR(v, a.j, "materials") wd_shift_tex(v, at[4]);
    MTL_FOR(m, a.j, "meshes") { wd_drop(m, "extras"); MTL_FOR(p, m, "primitives") {
        wd_shift(mtl_jget(p, "indices"), at[1]); wd_shift(mtl_jget(p, "material"), at[5]); MtlJ *x = mtl_jget(p, "attributes"); wd_drop(p, "extensions");
        if (x) { static const char *const S[] = {"JOINTS_0", "WEIGHTS_0", "JOINTS_1", "WEIGHTS_1"}; for (int k = 0; k < 4; k++) wd_drop(x, S[k]); for (MtlJ *q = x->c; q; q = q->next) wd_shift(q, at[1]); }
        MTL_FOR(t, p, "targets") for (MtlJ *q = t->c; q; q = q->next) wd_shift(q, at[1]); } }
    for (int i = 0; i < 7; i++) { MtlJ *l = mtl_jget(a.j, L[i]); for (MtlJ *q = l ? l->c : NULL, *nx; q; q = nx) { nx = q->next; q->next = NULL; q->k = NULL; mtl_jadd(to[i], NULL, q); } }
    static const char *const X[] = {"extensionsUsed", "extensionsRequired"};
    for (int i = 0; i < 2; i++) MTL_FOR(e, a.j, X[i]) if (e->s && strcmp(e->s, "KHR_materials_variants")) { MtlJ *u = mtl_jarr(w->g.j, X[i]); int has = 0; for (const MtlJ *q = u->c; q; q = q->next) has |= mtl_streq(q, e->s); if (!has) mtl_jadd(u, NULL, mtl_js(e->s)); }
    return 1;
}

/* ---- "models": {"tree":["art/oak.glb","art/elm.glb"], "car":{"file":"art/van.glb","front":"-z"}} ---- */
static const char *wd_kind_name(int k) { static const char *const N[WG_ITEM] = {"tree", "pine", "palm", "shrub", "rock", "streetlamp", "bench", "busstop", "car", "bin", "hydrant", "sign", "house", "shop", "apartments", "barn", "tuft", "wheat"}; return k < WG_ITEM ? N[k] : g_wi[k - WG_ITEM].name; }
static int wd_model(WdJob *w, int kind, const MtlJ *v) {
    char *path = v->t == 's' ? mtl_jtext(v) : mtl_jstr(v, "file"), *fr = v->t == 'o' ? mtl_jstr(v, "front") : NULL; double turn = 0; int i;
    if (!path || !path[0]) { mtl_next("write \"models\":{\"%s\":[\"art/model.glb\"]}", wd_kind_name(kind)); return mtl_fail("models.%s is not a file name", wd_kind_name(kind)); }
    if (fr && fr[0]) { turn = !strcmp(fr, "+z") || !strcmp(fr, "z") ? 0 : !strcmp(fr, "-z") ? M_PI : !strcmp(fr, "+x") || !strcmp(fr, "x") ? -M_PI / 2 : !strcmp(fr, "-x") ? M_PI / 2 : 9; if (turn == 9) { mtl_next("use \"front\":\"+z\", -z, +x or -x"); return mtl_fail("models.%s: front \"%.20s\" is not a direction", wd_kind_name(kind), fr); } }
    struct stat st; if (stat(path, &st) || !S_ISREG(st.st_mode)) { mtl_next("give the path of a .glb or .gltf that exists"); return mtl_fail("models.%s: cannot read %.200s", wd_kind_name(kind), path); }
    for (i = 0; i < w->nmd; i++) if (!strcmp(w->md[i].path, path) && w->md[i].turn == turn) break;
    if (i == WD_MODELS || w->npick[kind] == 16) return mtl_fail("too many models: at most %d, and 16 for one kind", WD_MODELS);
    if (i == w->nmd) { w->md[i].path = path; w->md[i].turn = turn; w->nmd++; }
    w->pick[kind][w->npick[kind]++] = i; g_wo_have |= 1ull << kind; return 1;
}
static int wd_models(WdJob *w, const MtlJ *spec) {
    g_wo_have = 0;
    MTL_FOR(m, spec, "models") {
        int k = 0; while (k < WG_N && strcmp(wd_kind_name(k), m->k)) k++;
        if (k == WG_N) { mtl_next("use tree, pine, palm, shrub, rock, car, streetlamp, bench, busstop, bin, hydrant, sign, house, shop, apartments, barn, or furniture: bed, sofa, table, desk, wardrobe, ..."); return mtl_fail("models.%.40s is not a kind of object of a scene", m->k); }
        if (m->t == 'a') { for (const MtlJ *v = m->c; v; v = v->next) if (!wd_model(w, k, v)) return 0; } else if (!wd_model(w, k, m)) return 0;
    }
    return 1;
}
static double wd_fit(double have, double room) { return have <= room * 1.02 && have >= room * 0.6 ? 1 : room / have; }      /* um modelo ja em metros que cabe fica no tamanho dele */
static int wd_place(WdJob *w, int *done) {
    MtlJ *ns = mtl_jarr(w->g.j, "nodes"), *kids = mtl_jget(ns->c, "children"); int nn = mtl_jlen(ns);
    for (int i = 0; i < g_wo_nspot; i++) {
        const WoSpot *s = &g_wo_spot[i]; if (!s->hidden) continue;
        const int k = s->kind; WdModel *d = &w->md[w->pick[k][s->seed % (uint32_t)w->npick[k]]]; if (!d->np && !wd_merge(w, d)) return 0;
        const double mx = d->hi[0] - d->lo[0], my = d->hi[1] - d->lo[1], mz = d->hi[2] - d->lo[2], var = (double)(s->seed >> 8 & 0xffff) / 65535; double yaw = d->turn, sc, dy = 0, dz = 0;
        const int side = fabs(sin(yaw)) > 0.5; const double fx = side ? mz : mx, fz = side ? mx : mz;      /* largura e fundo do modelo, com a frente em +Z */
        if (k == WG_TUFT || k == WG_WHEAT) { sc = k == WG_TUFT ? 0.75 + 0.6 * var : 1; yaw += k == WG_TUFT ? var * 6.2832 : 0; }      /* mancha de capim ou de trigo: ja no tamanho; o giro do trigo e o do lugar */
        else if (k <= WG_SHRUB) { sc = s->h / my; yaw += var * 6.2832; dy = -0.02 * s->h; }
        else if (k == WG_ROCK) { sc = 0.5 * (s->w + s->d) / fmax(mx, mz); yaw += var * 6.2832; dy = -0.12 * my * sc; }
        else if (k == WG_CAR) { const double len = fmax(mx, mz); sc = len > 2.6 && len < 5.3 ? 1 : 4.3 / len; if (d->turn == 0 ? mz >= mx : !side) yaw += M_PI / 2; else if (side) yaw += M_PI / 2; }      /* a frente do carro da cena e +X */
        else if (k == WG_LAMP) { sc = my > 2.5 && my < s->h * 1.3 ? 1 : s->h / my; }
        else if (k >= WG_HOUSE && k <= WG_BARN) { sc = fmin(wd_fit(fx, s->w), wd_fit(fz, s->d)); if (fx * sc > s->w * 1.02 || fz * sc > s->d * 1.02) sc = fmin(s->w / fx, s->d / fz); dz = s->d / 2 - fz * sc / 2; }
        else { sc = k == WG_BIN || k == WG_HYDRANT || k == WG_SIGN ? wd_fit(my, s->h) : wd_fit(fx, s->w); if (fx * sc > s->w * 1.1) sc = s->w / fx; if (k >= WG_ITEM) dz = -fmax(0, s->d / 2 - fz * sc / 2); }      /* movel: costas na parede */
        const double a = s->yaw + yaw, c = cos(a) * sc, q = sin(a) * sc, cx = (d->lo[0] + d->hi[0]) / 2, cz = (d->lo[2] + d->hi[2]) / 2, ox = s->x + sin(s->yaw) * dz, oz = s->z + cos(s->yaw) * dz; const int plant = k <= WG_PALM || k == WG_TUFT || k == WG_WHEAT;      /* planta: o tronco (origem do modelo) no ponto, nao o meio da copa */
        const double px = plant && d->lo[0] < 0 && d->hi[0] > 0 ? 0 : cx, pz = plant && d->lo[2] < 0 && d->hi[2] > 0 ? 0 : cz, by = plant && d->lo[1] < 0.3 * my && d->lo[1] > -0.1 * my ? fmin(d->lo[1], 0) : d->lo[1];
        const WdM T = {{c, 0, -q, 0, 0, sc, 0, 0, q, 0, c, 0, ox - (c * px + q * pz), s->y + dy - sc * by, oz - (-q * px + c * pz), 1}};
        for (int p = 0; p < d->np; p++) {
            const WdM m = wd_mul(&T, &d->p[p].m); const double *v = m.m;
            mtl_jadd(ns, NULL, mtl_jfmt("{\"name\":\"%s_%d\",\"mesh\":%d,\"matrix\":[%.8g,%.8g,%.8g,0,%.8g,%.8g,%.8g,0,%.8g,%.8g,%.8g,0,%.8g,%.8g,%.8g,1]}", wd_kind_name(k), i, d->p[p].mesh, v[0], v[1], v[2], v[4], v[5], v[6], v[8], v[9], v[10], v[12], v[13], v[14]));
            mtl_jadd(kids, NULL, mtl_jn(nn++));
        }
        d->used++; done[k]++;
    }
    return 1;
}

/* ---- superficies: cada material da cena, a textura pronta que o veste e o nome que o usuario usa para trocar por fotos ---- */
typedef struct { const char *mat, *group, *preset, *color; double tile; int tint; } WdSurf;      /* tint: textura clara, colorida pela cor do material da cena */
static const WdSurf g_wd_surf[] = {
    {"grass", "grass", "grass", "#475530", 1.2, 0}, {"soil", "soil", "soil", NULL, 2, 0}, {"dirt_road", "dirt_road", "soil", "#7d6046", 3, 0}, {"rock", "rock", "rock", NULL, 3, 0}, {"asphalt", "asphalt", "asphalt", NULL, 1.5, 0},
    {"concrete", "concrete", "concrete", NULL, 2, 0}, {"curb_stone", "curb", "granite", "#b5b1aa", 0.6, 0}, {"paver", "sidewalk", "cobblestone", "#8f867c", 1.5, 0},
    {"plaster", "wall", "plaster", "#f0f0f0", 2, 1}, {"paint_white", "wall", "plaster", "#f0f0f0", 2, 1}, {"paint_cream", "wall", "plaster", "#f0f0f0", 2, 1}, {"paint_ochre", "wall", "plaster", "#f0f0f0", 2, 1}, {"paint_rose", "wall", "plaster", "#f0f0f0", 2, 1},
    {"paint_blue", "wall", "plaster", "#f0f0f0", 2, 1}, {"paint_green", "wall", "plaster", "#f0f0f0", 2, 1}, {"paint_grey", "wall", "plaster", "#f0f0f0", 2, 1},
    {"brick", "brick", "brick", NULL, 1, 0}, {"hollow_clay_block", "block", "brick", "#b4633a", 2, 0}, {"floor_tile", "floor", "marble", "#d8d2c6", 1.2, 0}, {"roof_tile", "roof", "scales", "#a4502e", 2.2, 0}, {"zinc_sheet", "metal_roof", "painted_metal", "#a9adb0", 2, 0},
    {"wood_floor", "wood_floor", "parquet", NULL, 1.2, 0}, {"wood", "wood", "wood", NULL, 0.8, 0}, {"dark_wood", "wood", "wood", "#4a2f1e", 0.8, 0}, {"barn_wood", "barn", "planks", "#7a2a20", 1.2, 0}, {"painted_metal", "metal", "painted_metal", "#3a4144", 1, 0},
    {"rebar", "rust", "rust", NULL, 1, 0}, {"fabric", "fabric", "cotton", "#5b6478", 0.1, 0}, {"linen", "linen", "cotton", "#d9d3c5", 0.1, 0}, {"rubber", "rubber", "rubber", NULL, 0.3, 0}, {"bark", "bark", "bark", NULL, 0.6, 0},
    {"sand", "sand", "sand", NULL, 1.5, 0},
    {"wall_inside", "inner_wall", "wall_paint", "#f0f0f0", 1.5, 1}, {"wall_sage", "inner_wall", "wall_paint", "#f0f0f0", 1.5, 1}, {"wall_dusk_blue", "inner_wall", "wall_paint", "#f0f0f0", 1.5, 1}, {"wall_clay", "inner_wall", "wall_paint", "#f0f0f0", 1.5, 1}, {"ceiling", "ceiling", "wall_paint", "#f2f2f2", 1.5, 1},
    {"oak", "oak", "timber", "#b98d5f", 0.8, 0}, {"walnut", "walnut", "timber", "#6e4a33", 0.8, 0}, {"countertop", "countertop", "marble", "#e6e3dd", 1.3, 0}, {"porcelain_tile", "tiles", "marble", "#c9c3b8", 1.7, 0}, {"leather_camel", "leather", "leather", "#9a6238", 0.4, 0},
    {"upholstery_grey", "upholstery", "cotton", "#f0f0f0", 0.16, 1}, {"upholstery_teal", "upholstery", "cotton", "#f0f0f0", 0.16, 1}, {"cloth_terracotta", "upholstery", "cotton", "#f0f0f0", 0.16, 1}, {"cloth_mustard", "upholstery", "cotton", "#f0f0f0", 0.16, 1}, {"cloth_navy", "upholstery", "cotton", "#f0f0f0", 0.16, 1},
    {"cloth_white", "upholstery", "cotton", "#f0f0f0", 0.16, 1}, {"curtain", "curtain", "cotton", "#f0f0f0", 0.12, 1}, {"rug_ivory", "rug", "cotton", "#f0f0f0", 0.3, 1}, {"rug_charcoal", "rug", "cotton", "#f0f0f0", 0.3, 1},
    {"rubble_stone", "castle_wall", "rubble_wall", NULL, 2.6, 0}, {"ashlar_stone", "dressed_stone", "ashlar", NULL, 2, 0}, {"daub", "daub", "daub", "#f0ece2", 2.4, 1}, {"daub_ochre", "daub", "daub", "#f0ece2", 2.4, 1}, {"limewash", "daub", "daub", "#f0ece2", 2.4, 1},
    {"old_timber", "beam", "oak_beam", "#4d3b29", 1, 0}, {"old_planks", "old_planks", "planks", "#75593f", 1.2, 0}, {"worn_oak", "old_oak", "oak_beam", "#8a6843", 0.8, 0}, {"charred_wood", "beam", "oak_beam", "#231d19", 1, 0},
    {"thatch", "thatch", "thatch", NULL, 1.6, 0}, {"clay_tile", "clay_roof", "clay_tiles", NULL, 1.28, 0}, {"wood_shingle", "shingles", "shingles", NULL, 1.28, 0}, {"slate_tile", "slate_roof", "slate_tiles", NULL, 1.28, 0},
    {"flagstone", "flagstone", "flagstones", NULL, 2.4, 0}, {"street_cobble", "street", "cobblestone", "#5f5a53", 1.5, 0}, {"earth_floor", "earth_floor", "soil", "#5f4e3c", 2.2, 0}, {"straw", "straw", "straw", NULL, 0.8, 0},
    {"wrought_iron", "ironwork", "steel", "#37342f", 0.6, 0}, {"canvas", "canvas", "cotton", "#f0f0f0", 0.12, 1}, {"cloth_madder", "canvas", "cotton", "#f0f0f0", 0.12, 1}, {"cloth_woad", "canvas", "cotton", "#f0f0f0", 0.12, 1}, {"cloth_weld", "canvas", "cotton", "#f0f0f0", 0.12, 1},
    {"wicker", "wicker", "oak_beam", "#98774b", 0.4, 0}, {"rawhide", "hide", "leather", "#7d5b3c", 0.4, 0}, {"beaten_copper", "copperware", "copper", NULL, 0.5, 0},
};
typedef struct { const WdSurf *s; int mat; double tile, mean[3]; } WdTex;
/* fotos do usuario: pasta com diff/color, nor e rough (nomes usuais), usadas como estao, sem recomprimir */
static char *wd_find(const char *dir, const char *const *w) {
    DIR *d = opendir(dir); if (!d) return NULL; char best[300] = "";
    for (struct dirent *e; (e = readdir(d));) {
        const char *x = strrchr(e->d_name, '.'); if (!x || strlen(e->d_name) >= sizeof best || (strcasecmp(x, ".jpg") && strcasecmp(x, ".jpeg") && strcasecmp(x, ".png"))) continue;
        for (int i = 0; w[i]; i++) if (strcasestr(e->d_name, w[i]) && (!best[0] || strcmp(e->d_name, best) < 0)) snprintf(best, sizeof best, "%s", e->d_name);
    }
    closedir(d); if (!best[0]) return NULL; const size_t n = strlen(dir) + strlen(best) + 2; char *o = mtl_alloc(n); snprintf(o, n, "%s/%s", dir, best); return o;
}
static int wd_texture(MtlGlb *g, const char *path) {      /* arquivo de imagem -> indice de textura */
    size_t n; const uint8_t *f = mtl_read(path, (size_t)64 << 20, &n); if (!f) return -1; const char *kd = img_kind(f, n);
    if (!kd || (strcmp(kd, "png") && strcmp(kd, "jpeg"))) { mtl_fail("%.200s is not a PNG or JPEG", path); return -1; }
    const int v = mtl_view(g, f, n, 0, 0); mtl_free((void *)f); MtlJ *sm = mtl_jarr(g->j, "samplers"), *im = mtl_jarr(g->j, "images"), *te = mtl_jarr(g->j, "textures"); const int s = mtl_jlen(sm), i = mtl_jlen(im);
    mtl_jadd(sm, NULL, mtl_jfmt("{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}")); mtl_jadd(im, NULL, mtl_jfmt("{\"mimeType\":\"image/%s\",\"bufferView\":%d}", kd, v)); mtl_jadd(te, NULL, mtl_jfmt("{\"sampler\":%d,\"source\":%d}", s, i));
    return mtl_jlen(te) - 1;
}
static int wd_photo(MtlGlb *g, const char *dir, const char *group, WdTex *t) {      /* material feito das fotos */
    static const char *const C[] = {"diff", "albedo", "color", "basecolor", NULL}, *const N[] = {"nor_gl", "normalgl", "nor.", "normal.", "_nor_", NULL}, *const R[] = {"rough", NULL}; struct stat st;
    const int isd = !stat(dir, &st) && S_ISDIR(st.st_mode); char *c = isd ? wd_find(dir, C) : (char *)dir, *n = isd ? wd_find(dir, N) : NULL, *r = isd ? wd_find(dir, R) : NULL;
    if (!c) { mtl_next("the folder needs a picture named with diff or color, and can have nor and rough"); return mtl_fail("textures.%s: no color picture in %.160s", group, dir); }
    const int tc = wd_texture(g, c), tn = n ? wd_texture(g, n) : -1, tr = r ? wd_texture(g, r) : -1; if (tc < 0 || (n && tn < 0) || (r && tr < 0)) { mtl_next("give a folder with PNG or JPEG pictures"); return mtl_fail("textures.%s: a picture could not be read", group); }
    MtlJ *m = mtl_jfmt("{\"name\":\"set_%s\",\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":%d},\"metallicFactor\":0,\"roughnessFactor\":%s}}", group, tc, tr >= 0 ? "1" : "0.9"), *p = mtl_jget(m, "pbrMetallicRoughness");
    if (tr >= 0) mtl_jadd(p, "metallicRoughnessTexture", mtl_jfmt("{\"index\":%d}", tr)); if (tn >= 0) mtl_jadd(m, "normalTexture", mtl_jfmt("{\"index\":%d}", tn));
    MtlJ *ma = mtl_jarr(g->j, "materials"); t->mat = mtl_jlen(ma); mtl_jadd(ma, NULL, m); return 1;
}
/* textura de uma superficie, feita uma vez e partilhada pelos materiais que so mudam na cor */
static int wd_tex(WdJob *w, const MtlJ *spec, const WdSurf *s, int px, uint32_t seed, WdTex *list, int *n, WdTex **out) {
    for (int i = 0; i < *n; i++) if (!strcmp(list[i].s->group, s->group) && !strcmp(list[i].s->preset, s->preset) && !strcmp(list[i].s->color ? list[i].s->color : "", s->color ? s->color : "")) { *out = &list[i]; return 1; }
    WdTex *t = &list[(*n)++]; memset(t, 0, sizeof *t); t->s = s; t->tile = s->tile; t->mean[0] = t->mean[1] = t->mean[2] = s->tint ? 0.8 : 1; *out = t;
    const MtlJ *u = mtl_jget(mtl_jget(spec, "textures"), s->group); char *dir = u ? u->t == 'o' ? mtl_jstr(u, "file") : mtl_jtext(u) : NULL;
    if (dir && dir[0]) { const double own = stt_in("grass|soil|dirt_road|rock|sand", s->group) ? 5 : 2; t->tile = mtl_jnum(u, "tile_m", own); if (!(t->tile > 0.01 && t->tile < 500)) t->tile = own; return wd_photo(&w->g, dir, s->group, t); }
    MtlJ *q = mtl_jnew('o', NULL, 0); mtl_jadd(q, "material", mtl_js(s->preset)); if (s->color) mtl_jadd(q, "color", mtl_js(s->color)); mtl_jadd(q, "tile_m", mtl_jn(s->tile));
    if (!strcmp(s->group, "metal")) mtl_jadd(q, "wear", mtl_jn(0));      /* caixilho e cano pintados, sem ferrugem */
    const double own = !strcmp(s->preset, "scales") ? 0.25 : !strcmp(s->preset, "grass") || !strcmp(s->preset, "cotton") ? 0.8 : 1; mtl_jadd(q, "relief", mtl_jn(own));
    MtlMat M; if (!mtl_material(q, s->preset, px, seed, 16, &M)) return 0;
    if (s->tint) for (int c = 0; c < 3; c++) { double a = 0; const MtlBuf *b = &M.m[MO_ALBEDO]; const size_t N = (size_t)b->w * (size_t)b->h; for (size_t i = 0; i < N; i += 7) a += mtl_lin(b->p[i * 3 + (size_t)c]); t->mean[c] = a / ((double)(N + 6) / 7); }
    MtlTex x; mtl_pack(&M, &x); mtl_encode(&x); char nm[40]; snprintf(nm, sizeof nm, "set_%s", s->group);      /* o nome nao pode ser o de um material da cena */
    t->mat = mtl_embed(&w->g, &x, &M.p, nm, M.how, seed); mtl_mfree(&M); for (int m = 0; m < MT_N; m++) mtl_free(x.px[m]); return 1;
}
static MtlJ *wd_clone(const MtlJ *o) { CyBuf b = {0}; mtl_jput(&b, o); MtlJ *c = mtl_jparse((const char *)b.p, b.n); cy_free(&b); return c; }
/* peca que ja vem com coordenadas em metros (outras epocas: a fiada de pedra segue a parede girada): so muda para a escala da textura */
static int wd_uv(MtlGlb *g, MtlJ *p, const double one[3], double tile, int mat) {
    MtlJ *at = mtl_jget(p, "attributes"); const int iu = (int)mtl_jnum(at, "TEXCOORD_0", -1); MtlAcc U; (void)mat; if (iu < 0) return mtl_boxmap(g, p, one, tile);
    if (!mtl_acc_get(g, iu, &U)) return 0;
    const int n = U.n; float *uv = mtl_alloc((size_t)n * 8 + 8); for (int i = 0; i < n; i++) { memcpy(uv + i * 2, U.p + (size_t)U.stride * (size_t)i, 8); uv[i * 2] = (float)(uv[i * 2] / tile); uv[i * 2 + 1] = (float)(uv[i * 2 + 1] / tile); }
    const int a = mtl_acc(g, mtl_view(g, uv, (size_t)n * 8, 0, 34962), 5126, n, "VEC2", NULL, 0); mtl_jset(at, "TEXCOORD_0", mtl_jn(a)); return 1;
}
/* veste os materiais da cena. As superficies planas ganham coordenadas por projecao em metros: a escala da textura e a do mundo */
static int wd_surfaces(WdJob *w, const MtlJ *spec, int px, uint32_t seed, WdTex *list, int *nl, int *dressed) {
    MtlJ *ma = mtl_jget(w->g.j, "materials"); const int nm = mtl_jlen(ma); const double one[3] = {1, 1, 1};
    for (int i = 0; i < nm; i++) {
        MtlJ *m = mtl_jat(ma, i); const WdSurf *s = NULL; for (size_t k = 0; k < sizeof g_wd_surf / sizeof *g_wd_surf; k++) if (mtl_streq(mtl_jget(m, "name"), g_wd_surf[k].mat)) s = &g_wd_surf[k];
        if (!s) continue;
        WdTex *t; if (!wd_tex(w, spec, s, px, seed, list, nl, &t)) return 0;
        const MtlJ *was = mtl_jget(mtl_jget(m, "pbrMetallicRoughness"), "baseColorFactor"); double f[3] = {1, 1, 1}; const int photo = mtl_jget(mtl_jget(spec, "textures"), s->group) != NULL;
        if (s->tint) for (int c = 0; c < 3; c++) { const double v = mtl_jval(mtl_jat(was, c), 1) / (photo ? 0.62 : t->mean[c]); f[c] = v > 1 ? 1 : v; }
        MtlJ *c = wd_clone(mtl_jat(ma, t->mat)); mtl_jset(c, "name", mtl_js(s->mat)); mtl_jset(mtl_jget(c, "pbrMetallicRoughness"), "baseColorFactor", mtl_jfmt("[%.4g,%.4g,%.4g,1]", f[0], f[1], f[2]));
        MtlJ *ex = wd_clone(mtl_jget(m, "extras")); mtl_jset(c, "extras", ex); m->c = c->c; m->last = c->last;
        MTL_FOR(me, w->g.j, "meshes") MTL_FOR(p, me, "primitives") if ((int)mtl_jnum(p, "material", -1) == i && !wd_uv(&w->g, p, one, t->tile, i)) return 0;
        (*dressed)++;
    }
    return 1;
}
/* relevo: uma camada por solo sobre a mesma malha; a de cima e transparente onde nao ha aquele solo. A textura repete em metros (perto fica
 * nitida) e uma variacao larga de brilho quebra a repeticao de longe */
static int wd_ground(WdJob *w, const MtlJ *spec, int px, uint32_t seed, WdTex *list, int *nl, int *dressed) {
    static const char *const G[4] = {"grass", "soil", "rock", "sand"}; MtlJ *mesh = NULL; MTL_FOR(m, w->g.j, "meshes") if (mtl_streq(mtl_jget(m, "name"), "terrain")) mesh = m;
    MtlJ *ps = mtl_jget(mesh, "primitives"), *p0 = ps ? ps->c : NULL, *at = mtl_jget(p0, "attributes"); if (!p0 || !g_wo_mix) return 1;
    MtlAcc P, N, I; const int ia = (int)mtl_jnum(p0, "indices", -1); if (!mtl_acc_get(&w->g, (int)mtl_jnum(at, "POSITION", -1), &P) || !mtl_acc_get(&w->g, (int)mtl_jnum(at, "NORMAL", -1), &N) || !mtl_acc_get(&w->g, ia, &I)) return 0;
    if (P.n != g_wo_nmix) return 1;
    const int n = P.n, ni = I.n; float *pos = mtl_alloc((size_t)n * 12), *nor = mtl_alloc((size_t)n * 12), *col = mtl_alloc((size_t)n * 16), *uv = mtl_alloc((size_t)n * 8), *lift = mtl_alloc((size_t)n * 12); uint32_t *ix = mtl_alloc((size_t)ni * 4), *use = mtl_alloc((size_t)ni * 4);
    for (int i = 0; i < n; i++) { memcpy(pos + i * 3, P.p + (size_t)P.stride * (size_t)i, 12); memcpy(nor + i * 3, N.p + (size_t)N.stride * (size_t)i, 12); }
    for (int i = 0; i < ni; i++) ix[i] = mtl_idx(&I, i);
    const int an = (int)mtl_jnum(at, "NORMAL", -1); ps->c = ps->last = NULL; const char *mp[4]; int first = 1;
    for (int k = 0; k < 4; k++) {
        double sum = 0; for (int i = 0; i < n; i++) sum += g_wo_mix[i * 5 + k]; if (k && sum < 1e-3 * n) continue; mp[k] = G[k];
        const WdSurf *s = NULL; for (size_t q = 0; q < sizeof g_wd_surf / sizeof *g_wd_surf; q++) if (!strcmp(g_wd_surf[q].mat, g_wo_uv && k == 1 ? "earth_floor" : mp[k])) s = &g_wd_surf[q];
        WdTex *t; if (!wd_tex(w, spec, s, px, seed, list, nl, &t)) return 0;
        MtlJ *ma = mtl_jget(w->g.j, "materials"), *c = wd_clone(mtl_jat(ma, t->mat)); char nm[40]; snprintf(nm, sizeof nm, "ground_%s", G[k]); mtl_jset(c, "name", mtl_js(nm)); mtl_jset(c, "extras", mtl_jfmt("{\"surface\":\"%s\"}", G[k])); if (!first) mtl_jset(c, "alphaMode", mtl_js("BLEND"));
        const int mi = mtl_jlen(ma); mtl_jadd(ma, NULL, c); int nu = 0;
        for (int i = 0; i < n; i++) {
            const float *q = g_wo_mix + i * 5; float under = q[k]; for (int j = 0; j < k; j++) under += q[j];      /* parte desta camada sobre as de baixo */
            const float b = g_wo_uv ? 0.68f + 0.32f * mtl_sat(0.5f + 1.1f * q[4]) : 0.86f + 0.14f * mtl_sat(0.5f + 0.9f * q[4]); col[i * 4] = b; col[i * 4 + 1] = b; col[i * 4 + 2] = b * (0.94f + 0.06f * mtl_sat(0.5f - q[4])); col[i * 4 + 3] = first ? 1 : under > 1e-4f ? mtl_sat(q[k] / under) : 0;
            uv[i * 2] = (float)(pos[i * 3] / t->tile); uv[i * 2 + 1] = (float)(pos[i * 3 + 2] / t->tile); for (int j = 0; j < 3; j++) lift[i * 3 + j] = pos[i * 3 + j] + nor[i * 3 + j] * 0.004f * (float)k;
        }
        for (int i = 0; i < ni; i += 3) if (first || col[ix[i] * 4 + 3] + col[ix[i + 1] * 4 + 3] + col[ix[i + 2] * 4 + 3] > 0.01f) { use[nu++] = ix[i]; use[nu++] = ix[i + 1]; use[nu++] = ix[i + 2]; }
        if (!nu) continue;
        const int ap = mtl_acc(&w->g, mtl_view(&w->g, lift, (size_t)n * 12, 0, 34962), 5126, n, "VEC3", lift, 3), ac = mtl_acc(&w->g, mtl_view(&w->g, col, (size_t)n * 16, 0, 34962), 5126, n, "VEC4", NULL, 0), au = mtl_acc(&w->g, mtl_view(&w->g, uv, (size_t)n * 8, 0, 34962), 5126, n, "VEC2", NULL, 0), ai = mtl_acc(&w->g, mtl_view(&w->g, use, (size_t)nu * 4, 0, 34963), 5125, nu, "SCALAR", NULL, 0);
        mtl_jadd(ps, NULL, mtl_jfmt("{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"COLOR_0\":%d,\"TEXCOORD_0\":%d},\"indices\":%d,\"material\":%d}", ap, an, ac, au, ai, mi)); first = 0; (*dressed)++;
    }
    return 1;
}

/* ---- a entrada ---- */
static StMake g_wd_scene = world_make;      /* quem faz a cena sem textura: world_make, ou city_make (modulo studio_city) durante o pedido dele; so muda com g_mtl_mx na mao */
static int wd_make1(const StAsk *ask, StGot *got, WdJob *w) {
    const char *s = ask->spec && ask->spec[0] ? ask->spec : "{}"; MtlJ *spec = mtl_jparse(s, strlen(s)); if (!spec || spec->t != 'o') { mtl_next("write {\"kind\":\"city\"}"); return mtl_fail("the description is not a JSON object"); }
    const int px = mtl_px(spec, 1024), plain = mtl_jnum(spec, "plain", 0) != 0; if (!px || !wd_models(w, spec)) return 0;
    MTL_FOR(t, spec, "textures") { int ok = 0; for (size_t k = 0; k < sizeof g_wd_surf / sizeof *g_wd_surf; k++) ok |= !strcmp(g_wd_surf[k].group, t->k); if (!ok) { mtl_next("use grass, soil, dirt_road, rock, sand, asphalt, sidewalk, curb, concrete, wall, brick, block, floor, roof, metal_roof, wood_floor, wood, metal, bark, inner_wall, ceiling, oak, walnut, countertop, tiles, leather, upholstery, curtain, rug; medieval: castle_wall, dressed_stone, daub, beam, old_planks, old_oak, thatch, clay_roof, shingles, slate_roof, flagstone, street, earth_floor, straw, ironwork, canvas, wicker, hide, copperware"); return mtl_fail("textures.%.40s is not a surface of a scene", t->k); } }
    StGot in; StAsk raw = *ask; raw.out = w->tmp; snprintf(w->tmp, sizeof w->tmp, "%s.part", ask->out); if (!g_wd_scene(&raw, &in)) { *got = in; return 0; }
    int dressed = 0, done[WG_N] = {0}, left[WG_N] = {0}, nl = 0; WdTex list[sizeof g_wd_surf / sizeof *g_wd_surf];
    if (!mtl_glb_read(w->tmp, &w->g)) return 0;
    if (!plain) { const uint32_t seed = (uint32_t)(ask->seed ^ ask->seed >> 32); if (!wd_ground(w, spec, px, seed, list, &nl, &dressed) || !wd_surfaces(w, spec, px, seed, list, &nl, &dressed)) return 0; mtl_prune(&w->g); }
    if (!wd_place(w, done) || !mtl_glb_write(ask->out, &w->g)) return 0;
    StB b = {0}; long mt = 0; int nd = 0, npl = 0; for (int i = 0; i < g_wo_nspot; i++) if (!g_wo_spot[i].hidden) left[g_wo_spot[i].kind]++;
    for (int i = 0; i < w->nmd; i++) if (w->md[i].used) mt += w->md[i].tris;
    sb_f(&b, "%s", in.note); if (dressed) sb_f(&b, "; %d textured surfaces", dressed);
    for (int k = 0; k < WG_N; k++) if (done[k]) { sb_f(&b, "%s%d %s", nd++ ? ", " : "\nyour models: ", done[k], wd_kind_name(k)); } if (nd) sb_f(&b, " (%ld different triangles)", mt);
    for (int k = 0; k < WG_N; k++) if (left[k] && (k < WG_HOUSE || k == WG_TUFT || k == WG_WHEAT || (k > WG_WHEAT && !g_wo_fine))) sb_f(&b, "%s%d %s", npl++ ? ", " : "\nplain test shapes, not final: ", left[k], wd_kind_name(k)); if (npl) sb_f(&b, "; give realistic files in models");
    snprintf(got->note, sizeof got->note, "%s", b.p); free(b.p); return 1;
}
static int wd_make_by(StMake scene, const StAsk *ask, StGot *got) {
    pthread_mutex_lock(&g_mtl_mx); g_wd_scene = scene; volatile int ok = 0; memset(got, 0, sizeof *got); g_mtl_err[0] = g_mtl_next[0] = 0; memset(&g_mtl_photo, 0, sizeof g_mtl_photo); static WdJob w; memset(&w, 0, sizeof w); g_mtl_jmp_on = 1;
    if (!setjmp(g_mtl_jmp)) ok = wd_make1(ask, got, &w);
    g_mtl_jmp_on = 0; cy_free(&w.g.bin); mtl_drop(); mtl_free_all(); memset(&g_mtl_photo, 0, sizeof g_mtl_photo);
    free(g_wo_spot); g_wo_spot = NULL; g_wo_nspot = g_wo_cspot = 0; free(g_wo_mix); g_wo_mix = NULL; g_wo_nmix = 0; g_wo_have = 0;
    if (!ok && !got->error[0]) { got->note[0] = 0; snprintf(got->error, sizeof got->error, "%s", g_mtl_err[0] ? g_mtl_err : "the scene could not be made"); snprintf(got->next, sizeof got->next, "%s", g_mtl_next[0] ? g_mtl_next : "try {\"kind\":\"city\"}"); }
    if (w.tmp[0]) remove(w.tmp);
    pthread_mutex_unlock(&g_mtl_mx); return ok;
}
static int wd_make(const StAsk *ask, StGot *got) { return wd_make_by(world_make, ask, got); }
