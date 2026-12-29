/* ---------- estudio, ver: leitura de GLB e glTF 2.0 (docs/studio/view.md) ----------
 * Entra: .glb, ou .gltf com os dados embutidos (data:) ou em arquivos da mesma pasta. Le malhas, materiais de metal e rugosidade,
 * texturas PNG e JPEG, nos, peles, formas (morph targets) e animacoes. O arquivo e dado de fora: todo indice e todo tamanho e conferido
 * antes do uso, e um numero que nao e finito vira zero e e contado. O que nao e entendido vira aviso em texto, nunca silencio.
 * O leitor de JSON e o de app/convert.c; as imagens, os de vision/. */
#define VW_MAXV 8000000L      /* vertices e triangulos por parte: teto para um arquivo estragado nao pedir a memoria toda */

typedef struct { int w, h, nl; uint8_t *px[16]; int lw[16], lh[16]; } VwTex;      /* RGBA8 com os niveis menores (mipmaps) */
typedef struct { int tex, uv, wrap[2], nearest, xf; float off[2], scl[2], cs, sn; } VwSlot;      /* uso de uma textura por um material; wrap: 0 repete, 1 prende, 2 espelha */
enum { VW_OPAQUE, VW_MASK, VW_BLEND };
typedef struct {
    char name[64]; float base[4], emis[3], metal, rough, cutoff, nscale, occ; int mode, dbl, unlit;
    VwSlot sb, smr, sn, so, se;
} VwMat;
typedef struct {
    int nv, nt, mat, nmorph;
    float *pos, *nrm, *tan, *uv[2], *col, *wgt; uint16_t *jnt; uint32_t *idx;
    float **mpos, **mnrm;
} VwPrim;
typedef struct { char name[64]; int p0, np, nmorph; float *w0; } VwMesh;
typedef struct { char name[64]; int parent, mesh, skin, hasm, is_joint; float t[3], q[4], s[3]; VwM4 m; float *w; int nw; } VwNode;
typedef struct { int n, *joint; VwM4 *ibm; } VwSkin;
typedef struct { int node, path, mode, n, comp; float *t, *v; } VwChan;      /* path: 0 translacao, 1 rotacao, 2 escala, 3 pesos; mode: 0 linear, 1 degrau, 2 cubico */
typedef struct { char name[64]; float t0, t1; int n; VwChan *c; } VwAnim;
typedef struct { int node; float c[3], range; } VwLight;      /* lampada: candelas por cor */
typedef struct {
    JV js; uint8_t *file; size_t filen; char dir[4096];
    int nbuf; uint8_t **buf; size_t *bufn; int *bufown;
    int nprim, nmesh, nnode, nord, nskin, nanim, nmat, ntex;
    VwPrim *prim; VwMesh *mesh; VwNode *node; VwSkin *skin; VwAnim *anim; VwMat *mat; VwTex *tex; VwLight *lum; int nlum;
    int *order, *live;           /* nos com o pai antes do filho (nord deles); no faz parte da cena */
    long badf; int nwarn; char warn[24][240]; char err[300];
} VwScene;

static void vw_warn(VwScene *s, const char *fmt, ...) {
    char b[240]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    for (int i = 0; i < s->nwarn; i++) if (!strcmp(s->warn[i], b)) return;
    if (s->nwarn < 24) memcpy(s->warn[s->nwarn++], b, sizeof b);
}
static int vw_fail(VwScene *s, const char *fmt, ...) { if (!s->err[0]) { va_list a; va_start(a, fmt); vsnprintf(s->err, sizeof s->err, fmt, a); va_end(a); } return 0; }
static int vw_arrn(const JV *o, const char *k) { const JV *v = jget(o, k); return v && v->t == J_ARR && v->n < 4000000 ? (int)v->n : 0; }
static const JV *vw_at(const VwScene *s, const char *k, int i) { const JV *v = jget(&s->js, k); return v && v->t == J_ARR && i >= 0 && (size_t)i < v->n && v->v[i].t == J_OBJ ? &v->v[i] : NULL; }
static int vw_int(const JV *o, const char *k, int def) { const JV *v = jget(o, k); return v && v->t == J_NUM && v->num >= -2147483000.0 && v->num <= 2147483000.0 ? (int)v->num : def; }
static double vw_num(const JV *o, const char *k, double def) { const JV *v = jget(o, k); return v && v->t == J_NUM && v->num > -1e18 && v->num < 1e18 ? v->num : def; }
static int vw_bool(const JV *o, const char *k) { const JV *v = jget(o, k); return v && v->t == J_BOOL && v->i; }
static void vw_floats(const JV *o, const char *k, float *out, int n) {
    const JV *v = jget(o, k);
    if (v && v->t == J_ARR && v->n == (size_t)n) for (int i = 0; i < n; i++) if (v->v[i].t == J_NUM && v->v[i].num > -1e18 && v->v[i].num < 1e18) out[i] = (float)v->v[i].num;
}
static void vw_name(char *d, size_t cap, const JV *o, const char *pre, int i) {
    const char *n = jstr(o, "name");
    if (!n || !*n) { snprintf(d, cap, "%s%d", pre, i); return; }
    snprintf(d, cap, "%s", n);
    for (char *c = d; *c; c++) if ((unsigned char)*c < 32 || *c == 127) *c = '?';      /* o nome vai para o texto que o modelo le */
}

/* ======== arquivo, buffers ======== */
static uint8_t *vw_slurp(const char *path, size_t *n) {
    struct stat st; if (stat(path, &st) != 0 || (st.st_mode & S_IFMT) != S_IFREG || st.st_size < 1 || (long long)st.st_size > (512LL << 20)) return NULL;
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    uint8_t *b = xalloc((size_t)st.st_size + 1, 1); *n = fread(b, 1, (size_t)st.st_size, f); fclose(f);
    return b;
}
static int vw_b64c(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; }
/* uri: data: em base64, ou um arquivo da mesma pasta (caminho relativo que nao sobe) */
static uint8_t *vw_uri(VwScene *s, const char *u, size_t *n) {
    if (!strncmp(u, "data:", 5)) {
        const char *c = strstr(u, ";base64,"); if (!c) return NULL;
        c += 8; uint8_t *o = xalloc(strlen(c) / 4 * 3 + 4, 1); size_t k = 0; uint32_t acc = 0; int nb = 0;
        for (; *c; c++) { const int v = vw_b64c((unsigned char)*c); if (v < 0) continue; acc = acc << 6 | (uint32_t)v; nb += 6; if (nb >= 8) { nb -= 8; o[k++] = (uint8_t)(acc >> nb); } }
        *n = k; return o;
    }
    char rel[2048], p[6200]; size_t k = 0;
    for (const char *c = u; *c && k < sizeof rel - 1; c++) {
        int h, l;
        if (*c == '%' && c[1] && (h = hex_val(c[1])) >= 0 && (l = hex_val(c[2])) >= 0) { rel[k++] = (char)(h * 16 + l); c += 2; } else rel[k++] = *c;
    }
    rel[k] = 0;
    if (rel[0] == '/' || rel[0] == '\\' || strstr(rel, "..") || strstr(rel, "://") || (rel[0] && rel[1] == ':')) { vw_warn(s, "file outside the model folder ignored: %.80s", rel); return NULL; }
    snprintf(p, sizeof p, "%s%s", s->dir, rel);
    return vw_slurp(p, n);
}
static const uint8_t *vw_view(const VwScene *s, int i, size_t *n, int *stride) {
    const JV *v = vw_at(s, "bufferViews", i); if (!v) return NULL;
    const int b = vw_int(v, "buffer", -1); const double off = vw_num(v, "byteOffset", 0), len = vw_num(v, "byteLength", 0);
    if (b < 0 || b >= s->nbuf || !s->buf[b] || off < 0 || len < 0 || off + len > (double)s->bufn[b]) return NULL;
    *n = (size_t)len; if (stride) *stride = vw_int(v, "byteStride", 0);
    return s->buf[b] + (size_t)off;
}

/* ======== acessores ======== */
static int vw_csize(int t) { return t == 5120 || t == 5121 ? 1 : t == 5122 || t == 5123 ? 2 : t == 5125 || t == 5126 ? 4 : 0; }
static int vw_ncomp(const char *t) { return !t ? 0 : !strcmp(t, "SCALAR") ? 1 : !strcmp(t, "VEC2") ? 2 : !strcmp(t, "VEC3") ? 3 : !strcmp(t, "VEC4") ? 4 : !strcmp(t, "MAT4") ? 16 : 0; }
static double vw_comp(VwScene *s, const uint8_t *p, int t, int norm) {
    switch (t) {
        case 5120: { const double v = (int8_t)p[0]; return norm ? (v < -127 ? -1 : v / 127) : v; }
        case 5121: return norm ? p[0] / 255.0 : p[0];
        case 5122: { int16_t v; memcpy(&v, p, 2); return norm ? (v < -32767 ? -1 : v / 32767.0) : v; }
        case 5123: { uint16_t v; memcpy(&v, p, 2); return norm ? v / 65535.0 : v; }
        case 5125: { uint32_t v; memcpy(&v, p, 4); return v; }
        case 5126: { float v; memcpy(&v, p, 4); return vw_fin(v, &s->badf); }
    }
    return 0;
}
/* onde estao n elementos de um tipo: ponteiro ja conferido, ou NULL */
static const uint8_t *vw_span(const VwScene *s, int view, double off, int n, int ct, int nc, int *stride) {
    size_t len; int st = 0; const uint8_t *p = vw_view(s, view, &len, &st); const int el = vw_csize(ct) * nc;
    if (!p || !el || off < 0) return NULL;
    if (st <= 0) st = el;
    if (n > 0 && off + (double)st * (n - 1) + el > (double)len) return NULL;
    *stride = st; return p + (size_t)off;
}
/* le um acessor como float, want componentes por elemento (faltando, 0, e o quarto 1). want_n < 0: qualquer quantidade */
static float *vw_acc_f(VwScene *s, int i, int want, long want_n, int *count) {
    const JV *a = vw_at(s, "accessors", i); if (!a) return NULL;
    const int n = vw_int(a, "count", -1), ct = vw_int(a, "componentType", 0), nc = vw_ncomp(jstr(a, "type")), norm = vw_bool(a, "normalized");
    if (n < 1 || n > VW_MAXV || !nc || !vw_csize(ct) || (want_n >= 0 && n != want_n)) return NULL;
    const int bv = vw_int(a, "bufferView", -1), use = nc < want ? nc : want, cs = vw_csize(ct); int st = 0;
    const JV *sp = jget(a, "sparse"); const uint8_t *p = NULL;
    if (bv >= 0 && !(p = vw_span(s, bv, vw_num(a, "byteOffset", 0), n, ct, nc, &st))) return NULL;
    if (!p && !sp) return NULL;
    float *o = xalloc((size_t)n * (size_t)want, sizeof(float));
    if (want == 4 && nc < 4) for (int k = 0; k < n; k++) o[(size_t)k * 4 + 3] = 1;
    if (p) for (int k = 0; k < n; k++) for (int c = 0; c < use; c++) o[(size_t)k * want + c] = (float)vw_comp(s, p + (size_t)k * (size_t)st + c * cs, ct, norm);
    if (sp) {
        const JV *si = jget(sp, "indices"), *sv = jget(sp, "values"); const int m = vw_int(sp, "count", 0), it = vw_int(si, "componentType", 0); int s1 = 0, s2 = 0;
        const uint8_t *pi = m > 0 && m <= n && it != 5126 ? vw_span(s, vw_int(si, "bufferView", -1), vw_num(si, "byteOffset", 0), m, it, 1, &s1) : NULL;
        const uint8_t *pv = pi ? vw_span(s, vw_int(sv, "bufferView", -1), vw_num(sv, "byteOffset", 0), m, ct, nc, &s2) : NULL;
        if (!pv) { if (m) vw_warn(s, "sparse accessor %d is invalid and was ignored", i); }
        else for (int k = 0; k < m; k++) {
            const double id = vw_comp(s, pi + (size_t)k * s1, it, 0);
            if (id >= 0 && id < n) for (int c = 0; c < use; c++) o[(size_t)id * want + c] = (float)vw_comp(s, pv + (size_t)k * s2 + c * cs, ct, norm);
        }
    }
    if (count) *count = n;
    return o;
}
static uint32_t *vw_acc_u(VwScene *s, int i, int *count) {
    const JV *a = vw_at(s, "accessors", i); int st; if (!a) return NULL;
    const int n = vw_int(a, "count", -1), ct = vw_int(a, "componentType", 0);
    if (n < 1 || n > 3 * VW_MAXV || vw_ncomp(jstr(a, "type")) != 1 || (ct != 5121 && ct != 5123 && ct != 5125)) return NULL;
    const uint8_t *p = vw_span(s, vw_int(a, "bufferView", -1), vw_num(a, "byteOffset", 0), n, ct, 1, &st); if (!p) return NULL;
    uint32_t *o = xalloc((size_t)n, 4);
    for (int k = 0; k < n; k++) o[k] = (uint32_t)vw_comp(s, p + (size_t)k * (size_t)st, ct, 0);
    *count = n; return o;
}

/* ======== texturas ======== */
static void vw_mips(VwTex *t) {
    t->nl = 1; t->lw[0] = t->w; t->lh[0] = t->h;
    while (t->nl < 16 && (t->lw[t->nl - 1] > 1 || t->lh[t->nl - 1] > 1)) {
        const int k = t->nl, pw = t->lw[k - 1], ph = t->lh[k - 1], w = pw > 1 ? pw / 2 : 1, h = ph > 1 ? ph / 2 : 1;
        uint8_t *o = xalloc((size_t)w * h, 4); const uint8_t *p = t->px[k - 1];
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const int x0 = x * 2 < pw ? x * 2 : pw - 1, x1 = x0 + 1 < pw ? x0 + 1 : x0, y0 = y * 2 < ph ? y * 2 : ph - 1, y1 = y0 + 1 < ph ? y0 + 1 : y0;
            const uint8_t *a = p + ((size_t)y0 * pw + x0) * 4, *b = p + ((size_t)y0 * pw + x1) * 4, *c = p + ((size_t)y1 * pw + x0) * 4, *d = p + ((size_t)y1 * pw + x1) * 4;
            for (int q = 0; q < 4; q++) o[((size_t)y * w + x) * 4 + q] = (uint8_t)((a[q] + b[q] + c[q] + d[q] + 2) >> 2);
        }
        t->px[k] = o; t->lw[k] = w; t->lh[k] = h; t->nl++;
    }
}
static void vw_load_image(VwScene *s, int i) {
    const JV *im = vw_at(s, "images", i); if (!im) return;
    size_t n = 0; const uint8_t *p = NULL; uint8_t *own = NULL; const char *u = jstr(im, "uri");
    if (u) p = own = vw_uri(s, u, &n); else p = vw_view(s, vw_int(im, "bufferView", -1), &n, NULL);
    char nm[64], er[200] = ""; vw_name(nm, sizeof nm, im, "image", i);
    if (!p || n < 4) { vw_warn(s, "image %s was not found: drawn as plain colour", nm); free(own); return; }
    Img g; memset(&g, 0, sizeof g);
    im_want_alpha = 1; const int ok = img_decode(p, n, &g, 0, er, sizeof er); im_want_alpha = 0;
    free(own);
    if (!ok || !g.rgb) { vw_warn(s, "image %s could not be read (%.90s): drawn as plain colour", nm, er[0] ? er : "PNG and JPEG only"); free(g.rgb); free(g.alpha); return; }
    VwTex *t = &s->tex[i]; t->w = g.w; t->h = g.h; t->px[0] = xalloc((size_t)g.w * g.h, 4);
    for (size_t k = 0, m = (size_t)g.w * g.h; k < m; k++) { memcpy(t->px[0] + k * 4, g.rgb + k * 3, 3); t->px[0][k * 4 + 3] = g.alpha ? g.alpha[k] : 255; }
    free(g.rgb); free(g.alpha); vw_mips(t);
}
static VwSlot vw_slot(VwScene *s, const JV *ti) {
    VwSlot r; memset(&r, 0, sizeof r); r.tex = -1; r.scl[0] = r.scl[1] = 1; r.cs = 1;
    const JV *t = ti ? vw_at(s, "textures", vw_int(ti, "index", -1)) : NULL; if (!t) return r;
    const int src = vw_int(t, "source", -1);
    if (src < 0 || src >= s->ntex) { vw_warn(s, "a texture without a PNG or JPEG source was ignored (WebP and KTX2 are not read)"); return r; }
    if (s->tex[src].nl) r.tex = src;
    r.uv = vw_int(ti, "texCoord", 0);
    const JV *sm = vw_at(s, "samplers", vw_int(t, "sampler", -1));
    for (int k = 0; k < 2; k++) { const int w = vw_int(sm, k ? "wrapT" : "wrapS", 10497); r.wrap[k] = w == 33071 ? 1 : w == 33648 ? 2 : 0; }
    r.nearest = vw_int(sm, "magFilter", 9729) == 9728;
    const JV *x = jget(jget(ti, "extensions"), "KHR_texture_transform");
    if (x) { r.xf = 1; vw_floats(x, "offset", r.off, 2); vw_floats(x, "scale", r.scl, 2); const float a = (float)vw_num(x, "rotation", 0); r.cs = cosf(a); r.sn = sinf(a); r.uv = vw_int(x, "texCoord", r.uv); }
    if (r.uv < 0 || r.uv > 1) { vw_warn(s, "only the first two UV sets are read"); r.uv = 0; }
    return r;
}
static void vw_mat_def(VwMat *m) {
    memset(m, 0, sizeof *m); snprintf(m->name, sizeof m->name, "(no material)");
    m->base[0] = m->base[1] = m->base[2] = m->base[3] = 1; m->metal = 1; m->rough = 1; m->cutoff = 0.5f; m->nscale = 1; m->occ = 1;
    m->sb.tex = m->smr.tex = m->sn.tex = m->so.tex = m->se.tex = -1;
}
static void vw_load_mats(VwScene *s) {
    const int n = vw_arrn(&s->js, "materials"); s->nmat = n + 1; s->mat = xalloc((size_t)n + 1, sizeof *s->mat);
    for (int i = 0; i < n; i++) {
        VwMat *m = &s->mat[i]; vw_mat_def(m); const JV *j = vw_at(s, "materials", i), *b; if (!j) continue;
        vw_name(m->name, sizeof m->name, j, "material", i);
        const JV *p = jget(j, "pbrMetallicRoughness");
        if (p) {
            vw_floats(p, "baseColorFactor", m->base, 4); m->metal = vw_clampf((float)vw_num(p, "metallicFactor", 1), 0, 1); m->rough = vw_clampf((float)vw_num(p, "roughnessFactor", 1), 0, 1);
            m->sb = vw_slot(s, jget(p, "baseColorTexture")); m->smr = vw_slot(s, jget(p, "metallicRoughnessTexture"));
        }
        b = jget(j, "normalTexture"); m->sn = vw_slot(s, b); m->nscale = (float)vw_num(b, "scale", 1);
        b = jget(j, "occlusionTexture"); m->so = vw_slot(s, b); m->occ = vw_clampf((float)vw_num(b, "strength", 1), 0, 1);
        m->se = vw_slot(s, jget(j, "emissiveTexture")); vw_floats(j, "emissiveFactor", m->emis, 3);
        const JV *x = jget(j, "extensions"); const float es = (float)vw_num(jget(x, "KHR_materials_emissive_strength"), "emissiveStrength", 1);
        for (int c = 0; c < 3; c++) m->emis[c] *= es;
        m->unlit = jget(x, "KHR_materials_unlit") != NULL; m->dbl = vw_bool(j, "doubleSided");
        const char *am = jstr(j, "alphaMode"); m->mode = am && !strcmp(am, "MASK") ? VW_MASK : am && !strcmp(am, "BLEND") ? VW_BLEND : VW_OPAQUE;
        m->cutoff = (float)vw_num(j, "alphaCutoff", 0.5);
    }
    vw_mat_def(&s->mat[n]); s->mat[n].metal = 0; s->mat[n].rough = 0.8f; s->mat[n].base[0] = s->mat[n].base[1] = s->mat[n].base[2] = 0.6f;      /* sem material: cinza fosco, para a forma aparecer */
}

/* ======== malhas ======== */
static void vw_prim_free(VwPrim *p) {
    free(p->pos); free(p->nrm); free(p->tan); free(p->uv[0]); free(p->uv[1]); free(p->col); free(p->wgt); free(p->jnt); free(p->idx);
    for (int k = 0; k < p->nmorph; k++) { free(p->mpos[k]); free(p->mnrm[k]); }
    free(p->mpos); free(p->mnrm); memset(p, 0, sizeof *p);
}
static int vw_load_prim(VwScene *s, const JV *j, VwPrim *p, const char *mname) {
    const JV *at = jget(j, "attributes"); const int mode = vw_int(j, "mode", 4);
    if (jget(jget(j, "extensions"), "KHR_draco_mesh_compression")) { vw_warn(s, "mesh %s uses Draco compression, which is not read", mname); return 0; }
    if (mode < 4 || mode > 6) { vw_warn(s, "mesh %s has points or lines, which are not drawn", mname); return 0; }
    p->pos = vw_acc_f(s, vw_int(at, "POSITION", -1), 3, -1, &p->nv);
    if (!p->pos) { vw_warn(s, "mesh %s has a part with no readable positions", mname); return 0; }
    const int nv = p->nv; int ni = nv; uint32_t *ix = NULL; long badi = 0;
    if (jget(j, "indices") && !(ix = vw_acc_u(s, vw_int(j, "indices", -1), &ni))) { vw_warn(s, "mesh %s has unreadable indices", mname); return 0; }
    const int nt = mode == 4 ? ni / 3 : ni > 2 ? ni - 2 : 0;
    p->idx = xalloc((size_t)nt * 3 + 3, 4);
    for (int i = 0; i < nt; i++) {
        uint32_t a, b, c;
        if (mode == 4) { a = (uint32_t)i * 3; b = a + 1; c = a + 2; } else if (mode == 5) { a = (uint32_t)i; b = a + 1 + (i & 1); c = a + 2 - (i & 1); } else { a = 0; b = (uint32_t)i + 1; c = b + 1; }
        if (ix) { a = ix[a]; b = ix[b]; c = ix[c]; }
        if (a >= (uint32_t)nv || b >= (uint32_t)nv || c >= (uint32_t)nv) { badi++; continue; }
        uint32_t *o = p->idx + (size_t)p->nt++ * 3; o[0] = a; o[1] = b; o[2] = c;
    }
    free(ix);
    if (badi) vw_warn(s, "mesh %s has %ld triangle(s) pointing to vertices that do not exist", mname, badi);
    p->mat = vw_int(j, "material", -1); if (p->mat < 0 || p->mat >= s->nmat - 1) p->mat = s->nmat - 1;
    p->nrm = vw_acc_f(s, vw_int(at, "NORMAL", -1), 3, nv, NULL);
    p->tan = vw_acc_f(s, vw_int(at, "TANGENT", -1), 4, nv, NULL);
    p->uv[0] = vw_acc_f(s, vw_int(at, "TEXCOORD_0", -1), 2, nv, NULL); p->uv[1] = vw_acc_f(s, vw_int(at, "TEXCOORD_1", -1), 2, nv, NULL);
    p->col = vw_acc_f(s, vw_int(at, "COLOR_0", -1), 4, nv, NULL);
    p->wgt = vw_acc_f(s, vw_int(at, "WEIGHTS_0", -1), 4, nv, NULL);
    if (jget(at, "JOINTS_1")) vw_warn(s, "mesh %s has more than four bones per vertex: only the first four are used", mname);
    float *jf = vw_acc_f(s, vw_int(at, "JOINTS_0", -1), 4, nv, NULL);
    if (jf && p->wgt) { p->jnt = xalloc((size_t)nv * 4, 2); for (long i = 0; i < (long)nv * 4; i++) p->jnt[i] = (uint16_t)vw_clampf(jf[i], 0, 65535); }
    free(jf);
    if (!p->nrm) {      /* sem normais: media das faces por vertice (faces com vertices proprios continuam planas) */
        p->nrm = xalloc((size_t)nv * 3, sizeof(float));
        for (int t = 0; t < p->nt; t++) {
            const uint32_t *v = p->idx + (size_t)t * 3; const float *a = p->pos + (size_t)v[0] * 3, *b = p->pos + (size_t)v[1] * 3, *c = p->pos + (size_t)v[2] * 3;
            const VwV3 n = vw3_cross(vw_v3(b[0] - a[0], b[1] - a[1], b[2] - a[2]), vw_v3(c[0] - a[0], c[1] - a[1], c[2] - a[2]));
            for (int k = 0; k < 3; k++) { float *d = p->nrm + (size_t)v[k] * 3; d[0] += n.x; d[1] += n.y; d[2] += n.z; }
        }
        for (int i = 0; i < nv; i++) { float *d = p->nrm + (size_t)i * 3; const VwV3 n = vw3_norm(vw_v3(d[0], d[1], d[2])); d[0] = n.x; d[1] = n.y; d[2] = n.z; }
        vw_warn(s, "mesh %s has no normals: computed from the faces", mname);
    }
    const JV *tg = jget(j, "targets"); const int nm = vw_arrn(j, "targets");
    if (nm && nm < 1024) {
        p->nmorph = nm; p->mpos = xalloc((size_t)nm, sizeof *p->mpos); p->mnrm = xalloc((size_t)nm, sizeof *p->mnrm);
        for (int k = 0; k < nm; k++) { p->mpos[k] = vw_acc_f(s, vw_int(&tg->v[k], "POSITION", -1), 3, nv, NULL); p->mnrm[k] = vw_acc_f(s, vw_int(&tg->v[k], "NORMAL", -1), 3, nv, NULL); }
    }
    const VwMat *m = &s->mat[p->mat];
    if ((m->sb.tex >= 0 && !p->uv[m->sb.uv]) || (m->sn.tex >= 0 && !p->uv[m->sn.uv])) vw_warn(s, "mesh %s has a textured material (%s) but no UV coordinates", mname, m->name);
    return p->nt > 0;
}
static int vw_load_meshes(VwScene *s) {
    const int n = vw_arrn(&s->js, "meshes"); size_t tot = 0;
    for (int i = 0; i < n; i++) tot += (size_t)vw_arrn(vw_at(s, "meshes", i), "primitives");
    s->mesh = xalloc((size_t)n + 1, sizeof *s->mesh); s->prim = xalloc(tot + 1, sizeof *s->prim); s->nmesh = n;
    for (int i = 0; i < n; i++) {
        const JV *j = vw_at(s, "meshes", i), *pa = jget(j, "primitives"); VwMesh *m = &s->mesh[i]; m->p0 = s->nprim; vw_name(m->name, sizeof m->name, j, "mesh", i);
        for (int k = 0; k < vw_arrn(j, "primitives"); k++) {
            VwPrim *p = &s->prim[s->nprim];
            if (!vw_load_prim(s, &pa->v[k], p, m->name)) { vw_prim_free(p); continue; }
            if (p->nmorph > m->nmorph) m->nmorph = p->nmorph;
            s->nprim++; m->np++;
        }
        m->w0 = xalloc((size_t)m->nmorph + 1, sizeof(float)); vw_floats(j, "weights", m->w0, m->nmorph);
    }
    return s->nprim > 0;
}

/* ======== nos, peles, animacoes ======== */
static int vw_ref(const JV *arr, int i, int n) { const double v = arr->v[i].t == J_NUM ? arr->v[i].num : -1; return v >= 0 && v < n ? (int)v : -1; }
static void vw_load_nodes(VwScene *s) {
    const int n = vw_arrn(&s->js, "nodes"), ns = vw_arrn(&s->js, "skins"); s->nnode = n;
    s->node = xalloc((size_t)n + 1, sizeof *s->node); s->order = xalloc((size_t)n + 1, sizeof(int)); s->live = xalloc((size_t)n + 1, sizeof(int));
    for (int i = 0; i < n; i++) s->node[i].parent = -1;
    for (int i = 0; i < n; i++) {
        const JV *j = vw_at(s, "nodes", i); VwNode *d = &s->node[i]; vw_name(d->name, sizeof d->name, j, "node", i);
        d->q[3] = 1; d->s[0] = d->s[1] = d->s[2] = 1; d->m = vwm_id();
        vw_floats(j, "translation", d->t, 3); vw_floats(j, "rotation", d->q, 4); vw_floats(j, "scale", d->s, 3); vw_qnorm(d->q);
        if (jget(j, "matrix")) { d->hasm = 1; vw_floats(j, "matrix", d->m.m, 16); }
        d->mesh = vw_int(j, "mesh", -1); if (d->mesh < 0 || d->mesh >= s->nmesh) d->mesh = -1;
        d->skin = vw_int(j, "skin", -1); if (d->skin < 0 || d->skin >= ns) d->skin = -1;
        if (d->mesh >= 0) { const VwMesh *m = &s->mesh[d->mesh]; d->nw = m->nmorph; d->w = xalloc((size_t)d->nw + 1, sizeof(float)); memcpy(d->w, m->w0, (size_t)d->nw * sizeof(float)); vw_floats(j, "weights", d->w, d->nw); }
        for (int k = 0; k < vw_arrn(j, "children"); k++) { const int v = vw_ref(jget(j, "children"), k, n); if (v >= 0 && v != i && s->node[v].parent < 0) s->node[v].parent = i; }
    }
    /* pai antes do filho; um no que nunca entra esta num ciclo */
    int k = 0, *head = xalloc((size_t)n + 1, sizeof(int)), *next = xalloc((size_t)n + 1, sizeof(int));
    for (int i = 0; i <= n; i++) head[i] = -1;
    for (int i = n - 1; i >= 0; i--) { const int p = s->node[i].parent; if (p >= 0) { next[i] = head[p]; head[p] = i; } else s->order[k++] = i; }
    for (int a = 0; a < k; a++) for (int c = head[s->order[a]]; c >= 0; c = next[c]) s->order[k++] = c;
    if (k < n) vw_warn(s, "%d node(s) are in a parent cycle and were ignored", n - k);
    s->nord = k; free(head); free(next);
    const JV *sc = vw_at(s, "scenes", vw_int(&s->js, "scene", 0));      /* a cena padrao; sem cena, tudo */
    for (int i = 0; i < vw_arrn(sc, "nodes"); i++) { const int v = vw_ref(jget(sc, "nodes"), i, n); if (v >= 0) s->live[v] = 1; }
    for (int a = 0; a < k; a++) { const int i = s->order[a], p = s->node[i].parent; if (!sc || (p >= 0 && s->live[p])) s->live[i] = 1; }
}
static void vw_load_skins(VwScene *s) {
    const int n = vw_arrn(&s->js, "skins"); s->nskin = n; s->skin = xalloc((size_t)n + 1, sizeof *s->skin);
    for (int i = 0; i < n; i++) {
        const JV *j = vw_at(s, "skins", i); VwSkin *k = &s->skin[i]; const int nj = vw_arrn(j, "joints");
        k->n = nj; k->joint = xalloc((size_t)nj + 1, sizeof(int)); k->ibm = xalloc((size_t)nj + 1, sizeof(VwM4));
        float *ib = vw_acc_f(s, vw_int(j, "inverseBindMatrices", -1), 16, nj, NULL);
        if (!ib && jget(j, "inverseBindMatrices")) vw_warn(s, "skin %d has unreadable bind matrices: it will look wrong", i);
        for (int q = 0; q < nj; q++) {
            k->joint[q] = vw_ref(jget(j, "joints"), q, s->nnode); if (k->joint[q] >= 0) s->node[k->joint[q]].is_joint = 1;
            if (ib) memcpy(k->ibm[q].m, ib + (size_t)q * 16, 64); else k->ibm[q] = vwm_id();
        }
        free(ib);
    }
}
static void vw_load_anims(VwScene *s) {
    const int n = vw_arrn(&s->js, "animations"); s->nanim = n; s->anim = xalloc((size_t)n + 1, sizeof *s->anim);
    for (int i = 0; i < n; i++) {
        const JV *j = vw_at(s, "animations", i), *ch = jget(j, "channels"), *sa = jget(j, "samplers"); VwAnim *a = &s->anim[i]; const int nc = vw_arrn(j, "channels"), ns = vw_arrn(j, "samplers");
        vw_name(a->name, sizeof a->name, j, "animation", i); a->c = xalloc((size_t)nc + 1, sizeof *a->c); int bad = 0; a->t0 = 1e18f; a->t1 = 0;
        for (int k = 0; k < nc; k++) {
            const JV *t = jget(&ch->v[k], "target"); const char *ph = jstr(t, "path"); const int nd = vw_int(t, "node", -1), si = vw_int(&ch->v[k], "sampler", -1);
            if (nd < 0) continue;
            const int path = !ph ? -1 : !strcmp(ph, "translation") ? 0 : !strcmp(ph, "rotation") ? 1 : !strcmp(ph, "scale") ? 2 : !strcmp(ph, "weights") ? 3 : -1;
            if (path < 0 || nd >= s->nnode || si < 0 || si >= ns) { bad++; continue; }
            VwChan *c = &a->c[a->n]; c->node = nd; c->path = path; c->comp = path == 1 ? 4 : path == 3 ? s->node[nd].nw : 3;
            const JV *sm = &sa->v[si]; const char *ip = jstr(sm, "interpolation"); c->mode = !ip ? 0 : !strcmp(ip, "STEP") ? 1 : !strcmp(ip, "CUBICSPLINE") ? 2 : 0;
            c->t = c->comp ? vw_acc_f(s, vw_int(sm, "input", -1), 1, -1, &c->n) : NULL;
            const long need = (long)c->n * (c->mode == 2 ? 3 : 1) * (path == 3 ? c->comp : 1);
            c->v = c->t && need < VW_MAXV ? vw_acc_f(s, vw_int(sm, "output", -1), path == 3 ? 1 : c->comp, need, NULL) : NULL;
            if (!c->v) { free(c->t); memset(c, 0, sizeof *c); bad++; continue; }
            if (c->t[0] < a->t0) a->t0 = c->t[0];
            if (c->t[c->n - 1] > a->t1) a->t1 = c->t[c->n - 1];
            a->n++;
        }
        if (a->t0 > a->t1) a->t0 = a->t1;
        if (bad) vw_warn(s, "animation %s has %d channel(s) that could not be read", a->name, bad);
    }
}

/* ======== o arquivo ======== */
/* lampadas do arquivo (KHR_lights_punctual). As de feixe sao lidas como pontos; as de sol, nao: a vista tem o seu */
static void vw_load_lights(VwScene *s) {
    const JV *l = jget(jget(jget(&s->js, "extensions"), "KHR_lights_punctual"), "lights"); if (!l || l->t != J_ARR) return; s->lum = xalloc((size_t)s->nnode + 1, sizeof *s->lum);
    for (int i = 0; i < s->nnode && s->nlum < 4096; i++) {
        const int k = vw_int(jget(jget(vw_at(s, "nodes", i), "extensions"), "KHR_lights_punctual"), "light", -1); if (k < 0 || (size_t)k >= l->n || l->v[k].t != J_OBJ || !s->live[i]) continue;
        const char *ty = jstr(&l->v[k], "type"); if (!ty || !strcmp(ty, "directional")) continue; float c[3] = {1, 1, 1}; vw_floats(&l->v[k], "color", c, 3); const float cd = (float)vw_num(&l->v[k], "intensity", 1);
        VwLight *o = &s->lum[s->nlum++]; o->node = i; o->range = (float)vw_num(&l->v[k], "range", 0); for (int e = 0; e < 3; e++) o->c[e] = c[e] * cd;
    }
}
static int vw_load(VwScene *s, const char *path) {
    memset(s, 0, sizeof *s);
    snprintf(s->dir, sizeof s->dir, "%s", path); { char *sl = strrchr(s->dir, '/'); if (sl) sl[1] = 0; else s->dir[0] = 0; }
    s->file = vw_slurp(path, &s->filen); if (!s->file) return vw_fail(s, "cannot open %.200s (missing, empty or over 512 MB)", path);
    const uint8_t *f = s->file, *bin = NULL; size_t n = s->filen, binn = 0, jn = n; const char *js = (const char *)f;
    if (n >= 12 && !memcmp(f, "glTF", 4)) {
        if (im_le32(f + 4) != 2) return vw_fail(s, "GLB version %u: only version 2 is read", im_le32(f + 4));
        size_t p = 12; js = NULL;
        while (p + 8 <= n) {
            const size_t l = im_le32(f + p), t = im_le32(f + p + 4); p += 8;
            if (l > n - p) return vw_fail(s, "the GLB file is cut short: a block says %zu bytes and only %zu are left", l, n - p);
            if (t == 0x4E4F534A && !js) { js = (const char *)f + p; jn = l; } else if (t == 0x004E4942 && !bin) { bin = f + p; binn = l; }
            p += (l + 3) & ~(size_t)3;
        }
        if (!js) return vw_fail(s, "the GLB file has no JSON block");
    } else { size_t k = 0; while (k < n && isspace(f[k])) k++; if (k == n || f[k] != '{') return vw_fail(s, "not a GLB or glTF file"); }
    JP jp = { js, js + jn, 0 }; jp_value(&jp, &s->js, 0);
    if (jp.err || s->js.t != J_OBJ) return vw_fail(s, "the JSON inside the file is broken");
    static const char *const known[] = { "KHR_texture_transform", "KHR_materials_unlit", "KHR_materials_emissive_strength", "KHR_mesh_quantization", "KHR_lights_punctual", NULL };
    for (int r = 1; r >= 0; r--) {
        const char *key = r ? "extensionsRequired" : "extensionsUsed";
        for (int i = 0; i < vw_arrn(&s->js, key); i++) {
            const JV *e = &jget(&s->js, key)->v[i]; int ok = e->t != J_STR; for (int k = 0; known[k] && !ok; k++) ok = !strcmp(known[k], e->s);
            if (!ok && r) return vw_fail(s, "the file requires the extension %.80s, which is not read", e->s);
            if (!ok) vw_warn(s, "extension %.80s is not drawn", e->s);
        }
    }
    s->nbuf = vw_arrn(&s->js, "buffers"); s->buf = xalloc((size_t)s->nbuf + 1, sizeof *s->buf); s->bufn = xalloc((size_t)s->nbuf + 1, sizeof *s->bufn); s->bufown = xalloc((size_t)s->nbuf + 1, sizeof(int));
    for (int i = 0; i < s->nbuf; i++) {
        const char *u = jstr(vw_at(s, "buffers", i), "uri");
        if (u) { s->buf[i] = vw_uri(s, u, &s->bufn[i]); s->bufown[i] = 1; } else if (i == 0 && bin) { s->buf[0] = (uint8_t *)bin; s->bufn[0] = binn; }
        if (!s->buf[i]) return vw_fail(s, "the data of buffer %d was not found (a .gltf needs its .bin file beside it)", i);
    }
    s->ntex = vw_arrn(&s->js, "images"); s->tex = xalloc((size_t)s->ntex + 1, sizeof *s->tex);
    for (int i = 0; i < s->ntex; i++) vw_load_image(s, i);
    vw_load_mats(s);
    if (!vw_load_meshes(s)) return vw_fail(s, "the file has no triangles to draw%s%s", s->nwarn ? ": " : "", s->nwarn ? s->warn[s->nwarn - 1] : "");
    vw_load_nodes(s); vw_load_skins(s); vw_load_anims(s); vw_load_lights(s);
    if (s->badf) vw_warn(s, "%ld number(s) are NaN, infinite or absurd: read as zero", s->badf);
    return 1;
}
static void vw_free(VwScene *s) {
    for (int i = 0; i < s->nprim; i++) vw_prim_free(&s->prim[i]);
    if (s->mesh) for (int i = 0; i < s->nmesh; i++) free(s->mesh[i].w0);
    for (int i = 0; i < s->nnode; i++) free(s->node[i].w);
    for (int i = 0; i < s->nskin; i++) { free(s->skin[i].joint); free(s->skin[i].ibm); }
    for (int i = 0; i < s->nanim; i++) { for (int k = 0; k < s->anim[i].n; k++) { free(s->anim[i].c[k].t); free(s->anim[i].c[k].v); } free(s->anim[i].c); }
    if (s->tex) for (int i = 0; i < s->ntex; i++) for (int k = 0; k < s->tex[i].nl; k++) free(s->tex[i].px[k]);
    if (s->buf) for (int i = 0; i < s->nbuf; i++) if (s->bufown[i]) free(s->buf[i]);
    free(s->prim); free(s->mesh); free(s->node); free(s->skin); free(s->anim); free(s->tex); free(s->mat); free(s->lum); free(s->buf); free(s->bufn); free(s->bufown); free(s->order); free(s->live); free(s->file); jv_free(&s->js);
    memset(s, 0, sizeof *s);
}
