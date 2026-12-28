/* ---------- body/deform_glb.c: GLB (glTF 2.0) de entrada e de saida ----------
 * O arquivo lido fica inteiro como arvore JSON mais o bloco binario: o que este modulo nao entende sai como entrou. Khronos, "glTF 2.0 Specification". */
typedef struct { BdJ *root; BdBuf bin; } BdGlb;
static uint32_t bd_u32(const void *p) { const unsigned char *c = p; return c[0] | (uint32_t)c[1] << 8 | (uint32_t)c[2] << 16 | (uint32_t)c[3] << 24; }

static BdGlb *bd_glb_new(void) {
    BdGlb *g = BD_NEW(BdGlb, 1); g->root = bj_new(BJ_OBJ); BdJ *a = bj_set(g->root, "asset", bj_new(BJ_OBJ));
    bj_set(a, "version", bj_str("2.0")); bj_set(a, "generator", bj_str("katana body")); bj_set(g->root, "scene", bj_num(0));
    BdJ *s = bj_push(bj_need(g->root, "scenes", BJ_ARR), bj_new(BJ_OBJ)); bj_need(s, "nodes", BJ_ARR); bj_need(g->root, "nodes", BJ_ARR); return g;
}
static BdGlb *bd_glb_mem(const char *d, size_t n, const char *path) {
    static const char *nx = "give \"model\" a .glb with a skinned mesh, or leave it out to use the built-in figure";
    if (n < 20 || memcmp(d, "glTF", 4)) bd_fail(nx, "\"model\" %s is not a GLB file", path);
    if (bd_u32(d + 4) != 2) bd_fail(nx, "\"model\" %s is glTF version %u; only 2 is read", path, bd_u32(d + 4));
    const size_t jl = bd_u32(d + 12); if (jl > n - 20 || bd_u32(d + 16) != 0x4E4F534Au) bd_fail(nx, "\"model\" %s: truncated or damaged", path);
    BdGlb *g = BD_NEW(BdGlb, 1); g->root = bj_parse(d + 20, jl, path); if (g->root->t != BJ_OBJ) bd_fail(nx, "\"model\" %s: damaged JSON chunk", path);
    const size_t o = 20 + jl;
    if (o + 8 <= n) { const size_t bl = bd_u32(d + o); if (bl > n - o - 8 || bd_u32(d + o + 4) != 0x004E4942u) bd_fail(nx, "\"model\" %s: truncated or damaged", path); bb_put(&g->bin, d + o + 8, bl); }
    const BdJ *b = bj_get(g->root, "buffers"); if (b && (b->nv > 1 || bj_get(bj_at(b, 0), "uri"))) bd_fail(nx, "\"model\" %s uses external buffers", path);
    const BdJ *ex = bj_get(g->root, "extensionsRequired");
    for (int i = 0; ex && i < ex->nv; i++) if (ex->v[i]->t == BJ_STR && (strstr(ex->v[i]->s, "draco") || strstr(ex->v[i]->s, "meshopt") || strstr(ex->v[i]->s, "quantization"))) bd_fail(nx, "\"model\" %s is compressed (%s)", path, ex->v[i]->s);
    return g;
}
static BdGlb *bd_glb_load(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) bd_fail("give \"model\" the path of an existing .glb, or leave it out", "\"model\": cannot open %s", path);
    char *d = NULL; size_t n = 0, cap = 0;
    for (;;) { if (cap - n < 65536) { cap = cap ? cap * 2 : 1 << 20; if (cap > (size_t)1 << 30) { fclose(f); bd_fail("use a smaller file", "\"model\" %s is larger than 512 MB", path); } char *q = realloc(d, cap); if (!q) { free(d); fclose(f); bd_fail("use a smaller file", "out of memory reading %s", path); } d = q; } const size_t r = fread(d + n, 1, cap - n, f); if (!r) break; n += r; }
    fclose(f); char *c = bd_alloc(n + 1); memcpy(c, d, n); free(d); return bd_glb_mem(c, n, path);
}
static void bd_glb_bytes(BdGlb *g, BdBuf *out) {
    while (g->bin.n & 3) bb_put(&g->bin, "", 1);
    if (g->bin.n) { BdJ *b = bj_need(g->root, "buffers", BJ_ARR); if (!b->nv) bj_push(b, bj_new(BJ_OBJ)); bj_set(b->v[0], "byteLength", bj_num((double)g->bin.n)); }
    BdBuf js = {0}; bj_write(&js, g->root); while (js.n & 3) bb_put(&js, " ", 1);
    if (js.n + g->bin.n > 0xf0000000u) bd_fail("remove \"simulate\"", "the result does not fit in a GLB");
    #define BD_W32(x) do { const uint32_t u_ = (uint32_t)(x); const unsigned char c_[4] = {(unsigned char)u_, (unsigned char)(u_ >> 8), (unsigned char)(u_ >> 16), (unsigned char)(u_ >> 24)}; bb_put(out, c_, 4); } while (0)
    bb_put(out, "glTF", 4); BD_W32(2); BD_W32(12 + 8 + js.n + (g->bin.n ? 8 + g->bin.n : 0));
    BD_W32(js.n); BD_W32(0x4E4F534Au); bb_put(out, js.p, js.n); if (g->bin.n) { BD_W32(g->bin.n); BD_W32(0x004E4942u); bb_put(out, g->bin.p, g->bin.n); }
}
static void bd_glb_save(BdGlb *g, const char *path) {
    BdBuf o = {0}; bd_glb_bytes(g, &o); FILE *f = fopen(path, "wb"); size_t w = 0; if (f) { w = fwrite(o.p, 1, o.n, f); if (fclose(f)) w = 0; }
    if (w != o.n) { remove(path); bd_fail("check that the folder exists and the disk has room", "cannot write %s", path); }
}

static int bd_ncomp(const char *t) { return !strcmp(t, "SCALAR") ? 1 : !strcmp(t, "VEC2") ? 2 : !strcmp(t, "VEC3") ? 3 : !strcmp(t, "VEC4") ? 4 : !strcmp(t, "MAT4") ? 16 : 0; }
static const char g_bd_bad[] = "export the model again as GLB, or leave \"model\" out";
static void bd_acc_part(BdGlb *g, int bv, double off, int ct, int nc, int norm, int count, double *out, const int *where) {
    const BdJ *v = bj_at(bj_get(g->root, "bufferViews"), bv); if (!v) bd_fail(g_bd_bad, "\"model\": bufferView %d does not exist", bv);
    const int sz = ct == 5120 || ct == 5121 ? 1 : ct == 5122 || ct == 5123 ? 2 : ct == 5125 || ct == 5126 ? 4 : 0;
    const double st = bj_d(v, "byteStride", 0) > 0 ? bj_d(v, "byteStride", 0) : sz * nc, base = bj_d(v, "byteOffset", 0) + off;
    if (!sz || base < 0 || (count && base + st * (count - 1) + sz * nc > (double)g->bin.n)) bd_fail(g_bd_bad, "\"model\": an accessor points outside the buffer");
    for (int i = 0; i < count; i++) for (int c = 0; c < nc; c++) {
        const unsigned char *p = (const unsigned char *)g->bin.p + (size_t)(base + st * i) + (size_t)(sz * c); double x;
        if (ct == 5126) { float f; memcpy(&f, p, 4); x = f; if (!bd_finite(x)) bd_fail(g_bd_bad, "\"model\": NaN or infinity in the data"); }
        else if (ct == 5125) x = bd_u32(p); else if (ct == 5123) x = p[0] | p[1] << 8; else if (ct == 5122) x = (int16_t)(p[0] | p[1] << 8); else if (ct == 5121) x = p[0]; else x = (int8_t)p[0];
        if (norm && ct != 5126) x = ct == 5121 ? x / 255 : ct == 5123 ? x / 65535 : ct == 5120 ? bd_clamp(x / 127, -1, 1) : ct == 5122 ? bd_clamp(x / 32767, -1, 1) : x;
        out[(where ? where[i] : i) * nc + c] = x;
    }
}
static double *bd_acc_read(BdGlb *g, int idx, int want, int *count) {
    const BdJ *a = bj_at(bj_get(g->root, "accessors"), idx); if (!a) bd_fail(g_bd_bad, "\"model\": accessor %d does not exist", idx);
    const int nc = bd_ncomp(bj_s(a, "type", "")), n = bj_i(a, "count", 0), ct = bj_i(a, "componentType", 0), norm = bj_d(a, "normalized", 0) != 0;
    if (nc != want || n < 0 || n > 20000000) bd_fail(g_bd_bad, "\"model\": accessor %d has %d components, expected %d", idx, nc, want);
    double *d = BD_NEW(double, (size_t)n * (size_t)nc); if (bj_get(a, "bufferView")) bd_acc_part(g, bj_i(a, "bufferView", -1), bj_d(a, "byteOffset", 0), ct, nc, norm, n, d, NULL);
    const BdJ *s = bj_get(a, "sparse");
    if (s) {
        const int c = bj_i(s, "count", 0); const BdJ *si = bj_get(s, "indices"), *sv = bj_get(s, "values"); if (c < 0 || c > n) bd_fail(g_bd_bad, "\"model\": bad sparse accessor");
        double *di = BD_NEW(double, c); int *w = BD_NEW(int, c); bd_acc_part(g, bj_i(si, "bufferView", -1), bj_d(si, "byteOffset", 0), bj_i(si, "componentType", 0), 1, 0, c, di, NULL);
        for (int i = 0; i < c; i++) { if (di[i] >= n) bd_fail(g_bd_bad, "\"model\": bad sparse accessor"); w[i] = (int)di[i]; }
        bd_acc_part(g, bj_i(sv, "bufferView", -1), bj_d(sv, "byteOffset", 0), ct, nc, norm, c, d, w); bd_free(di); bd_free(w);
    }
    *count = n; return d;
}
static int bd_view_add(BdGlb *g, const void *d, size_t n, int target) {
    while (g->bin.n & 3) bb_put(&g->bin, "", 1);
    BdJ *v = bj_new(BJ_OBJ); bj_set(v, "buffer", bj_num(0)); bj_set(v, "byteOffset", bj_num((double)g->bin.n)); bj_set(v, "byteLength", bj_num((double)n)); if (target) bj_set(v, "target", bj_num(target));
    bb_put(&g->bin, d, n); BdJ *a = bj_need(g->root, "bufferViews", BJ_ARR); bj_push(a, v); return a->nv - 1;
}
/* componentType 5126 (float), 5125 (uint32), 5123 (uint16); target 34962 vertices, 34963 indices, 0 outros */
static int bd_acc_add(BdGlb *g, const double *d, int n, const char *type, int ct, int target, int minmax) {
    const int nc = bd_ncomp(type); BdBuf b = {0}; double lo[16], hi[16]; for (int c = 0; c < nc; c++) { lo[c] = 1e30; hi[c] = -1e30; }
    for (int i = 0; i < n * nc; i++) {
        if (!bd_finite(d[i])) bd_fail("change the seed or remove \"simulate\"", "internal: a non-finite number reached the output");
        if (ct == 5126) { const float f = (float)d[i]; bb_put(&b, &f, 4); if (f < lo[i % nc]) lo[i % nc] = f; if (f > hi[i % nc]) hi[i % nc] = f; }
        else if (ct == 5125) { const uint32_t u = (uint32_t)d[i]; bb_put(&b, &u, 4); } else { const uint16_t u = (uint16_t)d[i]; bb_put(&b, &u, 2); }
        if (ct != 5126) { if (d[i] < lo[i % nc]) lo[i % nc] = d[i]; if (d[i] > hi[i % nc]) hi[i % nc] = d[i]; }
    }
    BdJ *a = bj_new(BJ_OBJ); bj_set(a, "bufferView", bj_num(bd_view_add(g, b.p ? b.p : "", b.n, target))); bj_set(a, "componentType", bj_num(ct)); bj_set(a, "count", bj_num(n)); bj_set(a, "type", bj_str(type));
    if (minmax) { bj_set(a, "min", bj_darr(lo, nc)); bj_set(a, "max", bj_darr(hi, nc)); }
    bd_free(b.p); BdJ *arr = bj_need(g->root, "accessors", BJ_ARR); bj_push(arr, a); return arr->nv - 1;
}
static int bd_acc_v3(BdGlb *g, const BdV *p, int n, int minmax) { return bd_acc_add(g, (const double *)p, n, "VEC3", 5126, 34962, minmax); }
static int bd_node_add(BdGlb *g, BdJ *node, int parent) {    /* parent -1: raiz da cena */
    BdJ *a = bj_need(g->root, "nodes", BJ_ARR); bj_push(a, node); const int id = a->nv - 1;
    if (parent >= 0) bj_push(bj_need(a->v[parent], "children", BJ_ARR), bj_num(id));
    else { BdJ *sc = bj_need(g->root, "scenes", BJ_ARR); if (!sc->nv) bj_push(sc, bj_new(BJ_OBJ)); BdJ *s = bj_at(sc, bj_i(g->root, "scene", 0)); bj_push(bj_need(s ? s : sc->v[0], "nodes", BJ_ARR), bj_num(id)); }
    return id;
}
static void bd_uses(BdGlb *g, const char *ext) { BdJ *a = bj_need(g->root, "extensionsUsed", BJ_ARR); for (int i = 0; i < a->nv; i++) if (a->v[i]->t == BJ_STR && !strcmp(a->v[i]->s, ext)) return; bj_push(a, bj_str(ext)); }

/* ----- PNG sem compressao (deflate com blocos guardados, RFC 1951; PNG, ISO/IEC 15948) ----- */
static uint32_t bd_crc(const unsigned char *p, size_t n) { uint32_t c = ~0u; for (size_t i = 0; i < n; i++) { c ^= p[i]; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); } return ~c; }
static void bd_png_chunk(BdBuf *o, const char *tag, const BdBuf *d) {
    BdBuf t = {0}; bb_put(&t, tag, 4); if (d->n) bb_put(&t, d->p, d->n);
    const uint32_t n = (uint32_t)d->n, c = bd_crc((unsigned char *)t.p, t.n); const unsigned char a[4] = {n >> 24, n >> 16, n >> 8, n}, b[4] = {c >> 24, c >> 16, c >> 8, c};
    bb_put(o, a, 4); bb_put(o, t.p, t.n); bb_put(o, b, 4); bd_free(t.p);
}
static int bd_png_add(BdGlb *g, const unsigned char *px, int w, int h, int ch) {        /* devolve o indice da textura (repete nos dois eixos) */
    BdBuf raw = {0}, z = {0}, o = {0}, e = {0}; for (int y = 0; y < h; y++) { bb_put(&raw, "", 1); bb_put(&raw, px + (size_t)y * w * ch, (size_t)w * ch); }
    bb_put(&z, "\x78\x01", 2); uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw.n; i++) { a = (a + (unsigned char)raw.p[i]) % 65521; b = (b + a) % 65521; }
    for (size_t i = 0; i < raw.n; i += 65535) { const unsigned l = (unsigned)(raw.n - i < 65535 ? raw.n - i : 65535); const unsigned char hd[5] = {i + l >= raw.n, l & 255, l >> 8, ~l & 255, (~l >> 8) & 255}; bb_put(&z, hd, 5); bb_put(&z, raw.p + i, l); }
    const unsigned char ad[4] = {b >> 8, b, a >> 8, a}; bb_put(&z, ad, 4); bb_put(&o, "\x89PNG\r\n\x1a\n", 8);
    const unsigned char ih[13] = {0, 0, w >> 8, w, 0, 0, h >> 8, h, 8, ch == 4 ? 6 : 2, 0, 0, 0}; BdBuf H = {0}; bb_put(&H, ih, 13);
    bd_png_chunk(&o, "IHDR", &H); bd_png_chunk(&o, "IDAT", &z); bd_png_chunk(&o, "IEND", &e);
    BdJ *im = bj_new(BJ_OBJ); bj_set(im, "bufferView", bj_num(bd_view_add(g, o.p, o.n, 0))); bj_set(im, "mimeType", bj_str("image/png"));
    BdJ *ims = bj_need(g->root, "images", BJ_ARR), *sm = bj_need(g->root, "samplers", BJ_ARR), *tx = bj_need(g->root, "textures", BJ_ARR); bj_push(ims, im);
    BdJ *s = bj_push(sm, bj_new(BJ_OBJ)); bj_set(s, "magFilter", bj_num(9729)); bj_set(s, "minFilter", bj_num(9987)); bj_set(s, "wrapS", bj_num(10497)); bj_set(s, "wrapT", bj_num(10497));
    BdJ *t = bj_push(tx, bj_new(BJ_OBJ)); bj_set(t, "sampler", bj_num(sm->nv - 1)); bj_set(t, "source", bj_num(ims->nv - 1));
    bd_free(raw.p); bd_free(z.p); bd_free(o.p); bd_free(H.p); return tx->nv - 1;
}
