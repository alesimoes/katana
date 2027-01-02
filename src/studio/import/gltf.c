/* ---------- studio/import/gltf.c: leitura de glTF 2.0 (.glb e .gltf) e escrita de .glb ----------
 * O arquivo vem de fora: todo indice, tamanho e deslocamento e conferido antes de usar. Os nos sao resolvidos: a malha sai no espaco do
 * modelo, na pose de descanso; varias peles viram um esqueleto so. Formas (morph targets) sao deixadas de fora, com aviso. */
/* quem pede poe aqui a largura: linhas (fios de cabelo) entram como fitas dessa largura, e o material delas fica em g_si_line_mat. 0 = ficam de fora */
static double g_si_lines; static char g_si_line_mat[64];
typedef struct { SiJ j; uint8_t **buf; size_t *bn; int nb; int *acc, na, *view, nv; } SiG;
static uint8_t *si_b64(const char *s, size_t *n) {      /* base64 -> bytes novos; para no primeiro sinal de fim */
    uint8_t *o = xalloc(strlen(s) / 4 * 3 + 4, 1); size_t k = 0; uint32_t a = 0; int b = 0;
    for (; *s && *s != '=' && *s != '"'; s++) {
        const char c = *s; const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) continue;
        a = a << 6 | (uint32_t)v; b += 6; if (b >= 8) { b -= 8; o[k++] = (uint8_t)(a >> b); }
    }
    *n = k; return o;
}
static uint8_t *si_uri(const char *uri, const char *dir, size_t *n) {
    if (!strncmp(uri, "data:", 5)) { const char *c = strstr(uri, ";base64,"); if (!c) return NULL; return si_b64(c + 8, n); }
    char u[600]; size_t k = 0; for (const char *s = uri; *s && k + 1 < sizeof u; s++) { unsigned x; if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2]) && sscanf(s + 1, "%2x", &x) == 1) { u[k++] = (char)x; s += 2; } else u[k++] = *s; } u[k] = 0;
    if (u[0] == '/' || strstr(u, "..") || strchr(u, ':')) { si_fail("use a file with everything inside (.glb)", "the file points outside its folder: %.80s", u); return NULL; }
    char p[1800]; snprintf(p, sizeof p, "%s/%s", dir, u); return si_read(p, n, (size_t)1 << 30);
}
/* ponteiro para os dados de uma vista, com o tamanho; NULL se nao cabe */
static const uint8_t *si_view(const SiG *g, int v, size_t *n, int *stride) {
    if (v < 0 || v >= g->nv) return NULL; const int o = g->view[v]; const int b = si_jint(&g->j, o, "buffer", -1); const double off = si_jnum(&g->j, o, "byteOffset", 0), len = si_jnum(&g->j, o, "byteLength", -1);
    if (b < 0 || b >= g->nb || off < 0 || len < 0 || off + len > (double)g->bn[b]) return NULL;
    *n = (size_t)len; if (stride) *stride = si_jint(&g->j, o, "byteStride", 0); return g->buf[b] + (size_t)off;
}
static int si_csize(int ct) { return ct == 5120 || ct == 5121 ? 1 : ct == 5122 || ct == 5123 ? 2 : ct == 5125 || ct == 5126 ? 4 : 0; }
static double si_comp(const uint8_t *p, int ct, int norm) {
    if (ct == 5126) { float f; memcpy(&f, p, 4); return si_fin(f) ? f : 0; } if (ct == 5125) { uint32_t u; memcpy(&u, p, 4); return u; }
    if (ct == 5123) { uint16_t u; memcpy(&u, p, 2); return norm ? u / 65535.0 : u; } if (ct == 5122) { int16_t s; memcpy(&s, p, 2); return norm ? si_max(s / 32767.0, -1) : s; }
    if (ct == 5121) return norm ? *p / 255.0 : *p; return norm ? si_max((int8_t)*p / 127.0, -1) : (int8_t)*p;
}
static int si_ncomp(const char *t) { return !strcmp(t, "SCALAR") ? 1 : !strcmp(t, "VEC2") ? 2 : !strcmp(t, "VEC3") ? 3 : !strcmp(t, "VEC4") ? 4 : !strcmp(t, "MAT4") ? 16 : 0; }
/* le um acessor inteiro como double; *n elementos, *w componentes; NULL com o erro */
static double *si_acc(const SiG *g, int a, int *n, int *w) {
    if (a < 0 || a >= g->na) { si_fail("export the model again", "accessor %d does not exist", a); return NULL; }
    const int o = g->acc[a], ct = si_jint(&g->j, o, "componentType", 0), cs = si_csize(ct), norm = (int)si_jnum(&g->j, o, "normalized", 0); const double cnt = si_jnum(&g->j, o, "count", 0); *w = si_ncomp(si_jtxt(&g->j, o, "type", ""));
    if (!cs || !*w || cnt < 1 || cnt > 60e6) { si_fail("export the model again", "accessor %d has an invalid type or count", a); return NULL; }
    *n = (int)cnt; double *r = xalloc((size_t)*n * (size_t)*w, sizeof *r); const int bv = si_jint(&g->j, o, "bufferView", -1);
    if (bv >= 0) {
        size_t len; int st; const uint8_t *p = si_view(g, bv, &len, &st); const double off = si_jnum(&g->j, o, "byteOffset", 0); if (!st) st = cs * *w;
        if (!p || off < 0 || st < 0 || off + (double)st * (*n - 1) + cs * *w > (double)len) { free(r); si_fail("export the model again: the file is cut or damaged", "accessor %d goes past the end of the data", a); return NULL; }
        p += (size_t)off; for (int i = 0; i < *n; i++) for (int k = 0; k < *w; k++) r[(size_t)i * *w + k] = si_comp(p + (size_t)i * st + k * cs, ct, norm);
    }
    const int sp = si_jget(&g->j, o, "sparse");
    if (sp >= 0) {
        const int c = si_jint(&g->j, sp, "count", 0), si = si_jget(&g->j, sp, "indices"), sv = si_jget(&g->j, sp, "values"), it = si_jint(&g->j, si, "componentType", 0), is = si_csize(it); size_t l1, l2; const uint8_t *p = si_view(g, si_jint(&g->j, si, "bufferView", -1), &l1, NULL), *q = si_view(g, si_jint(&g->j, sv, "bufferView", -1), &l2, NULL); const double o1 = si_jnum(&g->j, si, "byteOffset", 0), o2 = si_jnum(&g->j, sv, "byteOffset", 0);
        if (!p || !q || !is || c < 0 || o1 < 0 || o2 < 0 || o1 + (double)c * is > (double)l1 || o2 + (double)c * cs * *w > (double)l2) { free(r); si_fail("export the model again", "accessor %d has damaged sparse data", a); return NULL; }
        for (int i = 0; i < c; i++) { const double id = si_comp(p + (size_t)o1 + (size_t)i * is, it, 0); if (id < 0 || id >= *n) continue; for (int k = 0; k < *w; k++) r[(size_t)id * *w + k] = si_comp(q + (size_t)o2 + ((size_t)i * *w + k) * cs, ct, norm); }
    }
    return r;
}
static int si_texref(SiG *g, SiModel *m, int mat, const char *k, const int *tex, int nt, int *imgs, int ni) {      /* textura do material -> imagem */
    const int o = si_jget(&g->j, mat, k); if (o < 0) return -1; const int t = si_jint(&g->j, o, "index", -1); if (t < 0 || t >= nt) return -1;
    if (si_jint(&g->j, o, "texCoord", 0)) si_note(m, "texture %s uses the second UV set, which is not kept: it may look wrong", k);
    const int ex = si_jget(&g->j, o, "extensions"); if (si_jget(&g->j, ex, "KHR_texture_transform") >= 0) si_note(m, "texture %s has a UV transform, which is not applied", k);
    int s = si_jint(&g->j, tex[t], "source", -1); if (s < 0) { const int e = si_jget(&g->j, tex[t], "extensions"), w = si_jget(&g->j, e, "EXT_texture_webp"); s = si_jint(&g->j, w >= 0 ? w : si_jget(&g->j, e, "KHR_texture_basisu"), "source", -1); }
    return s >= 0 && s < ni ? imgs[s] : -1;
}
/* extensoes KHR_materials_* do material, so os numeros: as texturas delas nao sao lidas (1 = havia alguma) */
static int si_matext(const SiJ *j, int e, char *out, size_t cap) {
    int lost = 0; CyBuf b = {0}; if (e < 0 || j->v[e].t != 'o') return 0;
    for (int x = j->v[e].kid; x >= 0; x = j->v[x].next) {
        if (strncmp(j->v[x].k, "KHR_materials_", 14) || j->v[x].t != 'o' || !strcmp(j->v[x].k, "KHR_materials_pbrSpecularGlossiness")) continue;
        si_pf(&b, "%s", b.n ? "," : ""); si_jesc(&b, j->v[x].k); cy_str(&b, ":{"); int n = 0;
        for (int q = j->v[x].kid; q >= 0; q = j->v[q].next) {
            int num = j->v[q].t == 'a'; for (int c = num ? j->v[q].kid : -1; c >= 0; c = j->v[c].next) num &= j->v[c].t == 'n';
            if (j->v[q].t != 'n' && !num) { lost = 1; continue; }
            if (n++) cy_put(&b, ','); si_jesc(&b, j->v[q].k); cy_put(&b, ':');
            if (!num) { si_pf(&b, "%.7g", j->v[q].n); continue; }
            cy_put(&b, '['); for (int c = j->v[q].kid, i = 0; c >= 0; c = j->v[c].next) si_pf(&b, "%s%.7g", i++ ? "," : "", j->v[c].n); cy_put(&b, ']');
        }
        cy_put(&b, '}');
    }
    if (b.n && b.n < cap) { memcpy(out, b.p, b.n); out[b.n] = 0; } else if (b.n) lost = 1;
    cy_free(&b); return lost;
}
static int si_gltf_mats(SiG *g, SiModel *m, const char *dir) {
    int ni, nt, nm, *im = si_jlist(&g->j, si_jget(&g->j, 0, "images"), &ni), *tx = si_jlist(&g->j, si_jget(&g->j, 0, "textures"), &nt), *mt = si_jlist(&g->j, si_jget(&g->j, 0, "materials"), &nm);
    for (int i = 0; i < ni; i++) {
        const int bv = si_jint(&g->j, im[i], "bufferView", -1); uint8_t *p = NULL; size_t n = 0; char nm2[64];
        if (bv >= 0) { const uint8_t *s = si_view(g, bv, &n, NULL); if (s) { p = xalloc(n + 1, 1); memcpy(p, s, n); } } else { const char *u = si_jtxt(&g->j, im[i], "uri", ""); if (*u) p = si_uri(u, dir, &n); }
        snprintf(nm2, sizeof nm2, "%s", si_jtxt(&g->j, im[i], "name", "")); if (!nm2[0]) snprintf(nm2, sizeof nm2, "image_%d", i);
        if (!p) { si_note(m, "image %s is missing: %s", nm2, g_si_err[0] ? g_si_err : "no data"); g_si_err[0] = 0; im[i] = -1; continue; }
        im[i] = si_iadd(m, p, n, nm2);
    }
    int lext = 0; for (int i = 0; i < nm; i++) {
        SiMat x = si_mat0(si_jtxt(&g->j, mt[i], "name", "material")); const int pb = si_jget(&g->j, mt[i], "pbrMetallicRoughness"); float f[4];
        x.metal = 1; if (pb < 0 && si_jget(&g->j, si_jget(&g->j, mt[i], "extensions"), "KHR_materials_pbrSpecularGlossiness") >= 0) si_note(m, "material %s uses the old specular-glossiness model: its colors are lost", x.name);
        if (si_jarr(&g->j, pb, "baseColorFactor", f, 4)) memcpy(x.base, f, sizeof x.base); x.metal = (float)si_jnum(&g->j, pb, "metallicFactor", 1); x.rough = (float)si_jnum(&g->j, pb, "roughnessFactor", 1); if (si_jarr(&g->j, mt[i], "emissiveFactor", f, 3)) memcpy(x.emis, f, 12);
        const char *al = si_jtxt(&g->j, mt[i], "alphaMode", "OPAQUE"); x.alpha = !strcmp(al, "MASK") ? 1 : !strcmp(al, "BLEND") ? 2 : 0; x.cut = (float)si_jnum(&g->j, mt[i], "alphaCutoff", 0.5); x.two = (int)si_jnum(&g->j, mt[i], "doubleSided", 0);
        x.tb = si_texref(g, m, pb, "baseColorTexture", tx, nt, im, ni); x.tmr = si_texref(g, m, pb, "metallicRoughnessTexture", tx, nt, im, ni); x.tn = si_texref(g, m, mt[i], "normalTexture", tx, nt, im, ni); x.to = si_texref(g, m, mt[i], "occlusionTexture", tx, nt, im, ni); x.te = si_texref(g, m, mt[i], "emissiveTexture", tx, nt, im, ni); x.nscale = (float)si_jnum(&g->j, si_jget(&g->j, mt[i], "normalTexture"), "scale", 1);
        lext |= si_matext(&g->j, si_jget(&g->j, mt[i], "extensions"), x.ext, sizeof x.ext);
        { const int k = si_jget(&g->j, si_jget(&g->j, mt[i], "extras"), "katana"); static const char *const T[3] = {"class", "technique", "also"}; CyBuf b = {0}; for (int q = 0; q < 3; q++) { const char *v = si_jtxt(&g->j, k, T[q], NULL); if (v) { si_pf(&b, "%s\"%s\":", b.n ? "," : "", T[q]); si_jesc(&b, v); } } if (b.n && b.n < sizeof x.part) { memcpy(x.part, b.p, b.n); x.part[b.n] = 0; } cy_free(&b); }
        si_madd(m, x);
    }
    if (lext) si_note(m, "some material extensions had textures of their own: only their numbers were kept"); free(im); free(tx); free(mt); return 1;
}
static SiV si_f3d(const double *d) { return si_v(d[0], d[1], d[2]); }
static SiV si_mdir(const SiM *a, SiV d) { return si_sub(si_mp(a, d), si_mp(a, si_v(0, 0, 0))); }      /* vetor: sem a translacao */
static void si_mname(SiModel *m, const char *s, int k) { (void)k; char d[48]; snprintf(d, sizeof d, "%s", s); for (int i = 0; i < m->nmo; i++) if (!strcmp(m->mon[i], d)) return; m->mon = realloc(m->mon, (size_t)(m->nmo + 1) * sizeof *m->mon); if (!m->mon) die("out of memory"); memcpy(m->mon[m->nmo++], d, sizeof d); }
static int si_gltf_body(SiG *g, SiModel *m) {
    const SiJ *j = &g->j; int nn, nme, nsk, na, ok = 0, *no = si_jlist(j, si_jget(j, 0, "nodes"), &nn), *me = si_jlist(j, si_jget(j, 0, "meshes"), &nme), *sk = si_jlist(j, si_jget(j, 0, "skins"), &nsk), *an = si_jlist(j, si_jget(j, 0, "animations"), &na);
    int *par = xalloc((size_t)nn + 1, sizeof *par), *ord = xalloc((size_t)nn + 1, sizeof *ord), *bone = xalloc((size_t)nn + 1, sizeof *bone), k = 0; SiM *G = xalloc((size_t)nn + 1, sizeof *G); SiBone *L = xalloc((size_t)nn + 1, sizeof *L);
    SiM **ibm = xalloc((size_t)nsk + 1, sizeof *ibm); int **jl = xalloc((size_t)nsk + 1, sizeof *jl), *jn = xalloc((size_t)nsk + 1, sizeof *jn);
    for (int i = 0; i < nn; i++) par[i] = -1;
    for (int i = 0; i < nn; i++) { const int c = si_jget(j, no[i], "children"); if (c >= 0) for (int q = j->v[c].kid; q >= 0; q = j->v[q].next) { const int x = (int)j->v[q].n; if (x < 0 || x >= nn || x == i || par[x] >= 0) { si_fail("export the model again", "the node tree is damaged at node %d", i); goto out; } par[x] = i; } }
    for (int i = 0; i < nn; i++) if (par[i] < 0) ord[k++] = i;
    for (int h = 0; h < k; h++) for (int c = si_jget(j, no[ord[h]], "children"), q = c >= 0 ? j->v[c].kid : -1; q >= 0; q = j->v[q].next) ord[k++] = (int)j->v[q].n;
    if (k != nn) { si_fail("export the model again", "the node tree has a cycle"); goto out; }
    for (int h = 0; h < nn; h++) {
        const int i = ord[h]; SiBone *b = &L[i]; snprintf(b->name, sizeof b->name, "%s", si_jtxt(j, no[i], "name", "")); if (!b->name[0]) snprintf(b->name, sizeof b->name, "node_%d", i); float mt[16]; b->q[3] = b->s[0] = b->s[1] = b->s[2] = 1;
        if (si_jarr(j, no[i], "matrix", mt, 16)) { SiM x; for (int q = 0; q < 16; q++) x.m[q] = mt[q]; si_untrs(&x, b->t, b->q, b->s); G[i] = x; } else { si_jarr(j, no[i], "translation", b->t, 3); si_jarr(j, no[i], "rotation", b->q, 4); si_jarr(j, no[i], "scale", b->s, 3); G[i] = si_trs(b->t, b->q, b->s); }
        if (par[i] >= 0) G[i] = si_mm(G[par[i]], G[i]);
    }
    for (int s = 0; s < nsk; s++) {
        jl[s] = si_jlist(j, si_jget(j, sk[s], "joints"), &jn[s]); ibm[s] = xalloc((size_t)jn[s] + 1, sizeof **ibm); int n = 0, w = 0; double *d = NULL; const int ia = si_jint(j, sk[s], "inverseBindMatrices", -1);
        if (ia >= 0) { d = si_acc(g, ia, &n, &w); if (!d) goto out; }
        for (int i = 0; i < jn[s]; i++) { jl[s][i] = (int)j->v[jl[s][i]].n; if (jl[s][i] < 0 || jl[s][i] >= nn) { free(d); si_fail("export the model again", "skin %d names a node that does not exist", s); goto out; } ibm[s][i] = si_mid(); if (d && w == 16 && i < n) memcpy(ibm[s][i].m, d + 16 * i, 16 * sizeof(double)); for (int q = jl[s][i]; q >= 0; q = par[q]) bone[q] = 1; }
        free(d);
    }
    for (int h = 0; h < nn; h++) { const int i = ord[h]; if (!bone[i]) { bone[i] = -1; continue; } m->B = realloc(m->B, (size_t)(m->nb + 1) * sizeof *m->B); m->B[m->nb] = L[i]; m->B[m->nb].parent = par[i] >= 0 ? bone[par[i]] : -1; bone[i] = m->nb++; }
    if (m->nb > 60000) { si_fail("use fewer bones", "%d bones", m->nb); goto out; }
    for (int i = 0; i < nme; i++) {      /* nomes das formas, uma lista so para o modelo: a mesma forma em duas malhas (boca e dentes) continua uma */
        int n = 0; for (int q = si_jget(j, si_jget(j, me[i], "extras"), "targetNames") >= 0 ? j->v[si_jget(j, si_jget(j, me[i], "extras"), "targetNames")].kid : -1; q >= 0; q = j->v[q].next) if (j->v[q].t == 's') si_mname(m, j->v[q].s, n++);
        for (int p = si_jget(j, me[i], "primitives"), q = p >= 0 ? j->v[p].kid : -1; q >= 0; q = j->v[q].next) for (int k = n; k < si_jlen(j, si_jget(j, q, "targets")); k++) { char d[48]; snprintf(d, sizeof d, "shape_%d", k); si_mname(m, d, k); }
    }
    if (m->nmo > 400) { si_note(m, "%d shape keys: not kept (the limit is 400)", m->nmo); m->nmo = 0; }
    int mat0 = -1, more4 = 0; m->has_n = m->has_uv = 0;
    for (int h = 0; h < nn; h++) {
        const int i = ord[h], mi = si_jint(j, no[i], "mesh", -1), s = si_jint(j, no[i], "skin", -1); if (mi < 0) continue; if (mi >= nme || s >= nsk) { si_fail("export the model again", "node %d names a mesh or skin that does not exist", i); goto out; }
        const int obj = si_oadd(m, L[i].name), pr = si_jget(j, me[mi], "primitives"); if (s < 0) si_put3(m->O[obj].piv, si_col(&G[i], 3)); int hold = 0; for (int q = i; q >= 0; q = par[q]) if (bone[q] >= 0) { hold = bone[q]; break; }
        for (int q = pr >= 0 ? j->v[pr].kid : -1; q >= 0; q = j->v[q].next) {
            const int mode = si_jint(j, q, "mode", 4), at = si_jget(j, q, "attributes"); const int strand = mode == 1 && g_si_lines > 0; if ((mode < 4 || mode > 6) && !strand) { si_note(m, "%s: lines and points are not kept", m->O[obj].name); continue; }
            if (si_jget(j, si_jget(j, q, "extensions"), "KHR_draco_mesh_compression") >= 0) { si_fail("export it without Draco compression", "the mesh is compressed with Draco, which this reader does not open"); goto out; }
            int n = 0, w = 0, n2 = 0, w2 = 0; double *P = si_acc(g, si_jint(j, at, "POSITION", -1), &n, &w), *A[5] = {0}, *ix = NULL; if (!P) goto out; if (w != 3) { free(P); si_fail("export the model again", "positions are not 3D"); goto out; }
            static const char *AN[5] = {"NORMAL", "TEXCOORD_0", "COLOR_0", "JOINTS_0", "WEIGHTS_0"}; int aw[5] = {0}, bad = 0;
            for (int e = 0; e < 5; e++) { const int a = si_jint(j, at, AN[e], -1); if (a < 0) continue; A[e] = si_acc(g, a, &n2, &aw[e]); if (!A[e] || n2 != n || (e == 0 && aw[e] != 3) || (e == 1 && aw[e] != 2) || (e == 2 && aw[e] < 3) || (e > 2 && aw[e] != 4)) { bad = 1; if (A[e]) si_fail("export the model again", "%s does not match the positions", AN[e]); } }
            double *MR[2] = {0}; static const char *MN[2] = {"_METALLIC", "_ROUGHNESS"};      /* atributos proprios de katana trellis: o material por vertice */
            for (int e = 0; e < 2 && !bad; e++) { const int a = si_jint(j, at, MN[e], -1); if (a < 0) continue; MR[e] = si_acc(g, a, &n2, &w2); if (!MR[e] || n2 != n || w2 != 1) { free(MR[e]); MR[e] = NULL; g_si_err[0] = 0; } } if (!MR[0] || !MR[1]) { free(MR[0]); free(MR[1]); MR[0] = MR[1] = NULL; }
            const int ia = si_jint(j, q, "indices", -1); int ni = n; if (!bad && ia >= 0) { ix = si_acc(g, ia, &ni, &w2); if (!ix || w2 != 1) bad = 1; }
            int mat = si_jint(j, q, "material", -1); if (mat < 0 || mat >= m->nm) { if (mat0 < 0) { SiMat x = si_mat0("default"); x.rough = 0.8f; mat0 = -2; mat0 = si_madd(m, x); } mat = mat0; }
            if (!bad) {
                const int base = m->nv; if (A[0]) m->has_n = 1; if (A[1]) m->has_uv = 1; if (si_jget(j, at, "JOINTS_1") >= 0) more4 = 1; if (A[2]) m->has_c = 1; const int skin = s >= 0 && A[3] && A[4], flip = !skin && si_det(&G[i]) < 0; SiM *K = NULL;
                if (skin) { K = xalloc((size_t)jn[s] + 1, sizeof *K); for (int b = 0; b < jn[s]; b++) K[b] = si_mm(G[jl[s][b]], ibm[s][b]); }
                const int tg = m->nmo ? si_jget(j, q, "targets") : -1, ntg = si_jlen(j, tg), tnm = si_jget(j, si_jget(j, me[mi], "extras"), "targetNames"); double **D = xalloc(2 * (size_t)ntg + 1, sizeof *D); int *Dk = xalloc((size_t)ntg + 1, sizeof *Dk), any = 0;
                for (int k = 0, z = ntg ? j->v[tg].kid : -1, y = tnm >= 0 ? j->v[tnm].kid : -1; z >= 0; k++, z = j->v[z].next) {
                    char d[48]; snprintf(d, sizeof d, "shape_%d", k); if (y >= 0) { if (j->v[y].t == 's') snprintf(d, sizeof d, "%s", j->v[y].s); y = j->v[y].next; } Dk[k] = -1; for (int c = 0; c < m->nmo; c++) if (!strcmp(m->mon[c], d)) Dk[k] = c;
                    for (int c = 0; c < 2; c++) { const int a = si_jint(j, z, c ? "NORMAL" : "POSITION", -1); int dn = 0, dw = 0; if (a < 0 || Dk[k] < 0) continue; D[2 * k + c] = si_acc(g, a, &dn, &dw); if (D[2 * k + c] && (dn != n || dw != 3)) { free(D[2 * k + c]); D[2 * k + c] = NULL; } any |= D[2 * k + c] != NULL; }
                }
                { const int wt = si_jget(j, me[mi], "weights"); int k = 0; for (int z = wt >= 0 ? j->v[wt].kid : -1; z >= 0 && k < ntg; z = j->v[z].next, k++) if (Dk[k] >= 0) m->mow[Dk[k]] = (float)j->v[z].n; }
                g_si_err[0] = 0;
                for (int v = 0; v < n; v++) {
                    SiVx x = si_vx0(); if (any) x.mid = si_mrow(m); SiV p = si_v(P[3 * v], P[3 * v + 1], P[3 * v + 2]), nr = A[0] ? si_v(A[0][3 * v], A[0][3 * v + 1], A[0][3 * v + 2]) : si_v(0, 0, 0);
                    if (A[1]) { x.t[0] = (float)A[1][2 * v]; x.t[1] = (float)A[1][2 * v + 1]; } if (A[2]) for (int c = 0; c < aw[2] && c < 4; c++) x.c[c] = (uint16_t)(si_clamp(A[2][aw[2] * v + c], 0, 1) * 65535 + 0.5);
                    for (int c = 0; c < 2; c++) if (MR[c]) x.mr[c] = (uint16_t)(si_clamp(MR[c][v], 0, 1) * 65534 + 0.5);
                    if (skin) { double sum = 0; for (int c = 0; c < 4; c++) { const int b = (int)A[3][4 * v + c]; double ww = si_max(0, A[4][4 * v + c]); if (b < 0 || b >= jn[s]) ww = 0; x.j[c] = ww > 0 ? (uint16_t)bone[jl[s][b]] : 0; x.w[c] = (float)ww; sum += ww; }
                        if (sum <= 0) { x.w[0] = 1; x.j[0] = (uint16_t)bone[jl[s][0]]; sum = 1; } SiV q3 = {0, 0, 0}, n3 = {0, 0, 0}; for (int c = 0; c < 4; c++) if (x.w[c] > 0) { x.w[c] = (float)(x.w[c] / sum); int b = (int)A[3][4 * v + c]; if (b < 0 || b >= jn[s]) b = 0; q3 = si_add(q3, si_mul(si_mp(&K[b], p), x.w[c])); n3 = si_add(n3, si_mul(si_mnorm(&K[b], nr), x.w[c])); } p = q3; nr = si_unit(n3);
                        for (int k = 0; any && k < 2 * ntg; k++) if (D[k]) { const SiV d = si_f3d(D[k] + 3 * v); SiV o = {0, 0, 0}; for (int c = 0; c < 4; c++) if (x.w[c] > 0) { int b = (int)A[3][4 * v + c]; if (b < 0 || b >= jn[s]) b = 0; o = si_add(o, si_mul(si_mdir(&K[b], d), x.w[c])); } si_put3(m->mod + ((size_t)x.mid * m->nmo + Dk[k / 2]) * 6 + 3 * (k & 1), o); } }
                    else { for (int k = 0; any && k < 2 * ntg; k++) if (D[k]) si_put3(m->mod + ((size_t)x.mid * m->nmo + Dk[k / 2]) * 6 + 3 * (k & 1), si_mdir(&G[i], si_f3d(D[k] + 3 * v))); p = si_mp(&G[i], p); nr = si_mnorm(&G[i], nr); if (m->nb) { x.w[0] = 1; x.j[0] = (uint16_t)hold; } }
                    si_put3(x.p, p); si_put3(x.n, nr); si_vadd(m, &x);
                }
                for (int k = 0; k < 2 * ntg; k++) free(D[k]);
                free(D); free(Dk); free(K); const int cnt = strand ? 0 : mode == 4 ? ni / 3 : ni - 2; long out_ = 0;
                if (strand) { snprintf(g_si_line_mat, sizeof g_si_line_mat, "%s", m->M[mat].name); for (int t = 0; t + 1 < ni; t += 2) {      /* cada pedaco de fio vira uma fita deitada na superficie do cabelo */
                    const double x0 = ix ? ix[t] : t, x1 = ix ? ix[t + 1] : t + 1; if (x0 < 0 || x1 < 0 || x0 >= n || x1 >= n) { out_++; continue; } SiVx e[2] = {m->V[base + (int)x0], m->V[base + (int)x1]}; const SiV d = si_sub(si_f3(e[1].p), si_f3(e[0].p)); SiV o = si_unit(si_cross(d, si_f3(e[0].n))); if (si_len(o) < .5) o = si_unit(si_cross(d, si_v(0, 0, 1))); if (si_len(o) < .5) continue;
                    const int b = m->nv; for (int c = 0; c < 4; c++) { SiVx v = e[c >> 1]; si_put3(v.p, si_add(si_f3(v.p), si_mul(o, (c & 1 ? .5 : -.5) * g_si_lines))); si_vadd(m, &v); } si_tadd(m, b, b + 1, b + 2, mat, obj); si_tadd(m, b + 1, b + 3, b + 2, mat, obj); } }
                for (int t = 0; t < cnt; t++) { int e[3]; if (mode == 4) { e[0] = 3 * t; e[1] = e[0] + 1; e[2] = e[0] + 2; } else if (mode == 5) { e[0] = t; e[1] = t + 1 + (t & 1); e[2] = t + 2 - (t & 1); } else { e[0] = 0; e[1] = t + 1; e[2] = t + 2; }
                    double x[3]; int in = 1; for (int c = 0; c < 3; c++) { x[c] = ix ? ix[e[c]] : e[c]; if (x[c] < 0 || x[c] >= n) in = 0; } if (!in) { out_++; continue; } si_tadd(m, base + (int)x[0], base + (int)x[flip ? 2 : 1], base + (int)x[flip ? 1 : 2], mat, obj); }
                if (out_) si_note(m, "%s: %ld triangles pointed to vertices that do not exist and were dropped", m->O[obj].name, out_);
            }
            free(P); free(ix); free(MR[0]); free(MR[1]); for (int e = 0; e < 5; e++) free(A[e]); if (bad) goto out; if (m->nt > 20000000) { si_fail("reduce it before importing", "over 20 million triangles"); goto out; }
        }
    }
    if (more4) si_note(m, "some vertices have more than four bones: the first four were kept");
    for (int a = 0; a < na && m->nb; a++) {
        SiClip c; memset(&c, 0, sizeof c); snprintf(c.name, sizeof c.name, "%s", si_jtxt(j, an[a], "name", "animation")); int ns, *sm = si_jlist(j, si_jget(j, an[a], "samplers"), &ns); const int ch = si_jget(j, an[a], "channels"); int lost = 0;
        for (int q = ch >= 0 ? j->v[ch].kid : -1; q >= 0; q = j->v[q].next) {
            const int tg = si_jget(j, q, "target"), nd = si_jint(j, tg, "node", -1), sp = si_jint(j, q, "sampler", -1); const char *pa = si_jtxt(j, tg, "path", ""); const int path = !strcmp(pa, "translation") ? 0 : !strcmp(pa, "rotation") ? 1 : !strcmp(pa, "scale") ? 2 : -1, w = path == 1 ? 4 : 3;
            if (nd < 0 || nd >= nn || bone[nd] < 0 || path < 0 || sp < 0 || sp >= ns) { lost++; continue; }
            int n1, w1, n2, w2; double *tm = si_acc(g, si_jint(j, sm[sp], "input", -1), &n1, &w1), *vl = tm ? si_acc(g, si_jint(j, sm[sp], "output", -1), &n2, &w2) : NULL; const int cub = !strcmp(si_jtxt(j, sm[sp], "interpolation", "LINEAR"), "CUBICSPLINE");
            if (!tm || !vl || w1 != 1 || w2 != w || n2 != n1 * (cub ? 3 : 1)) { free(tm); free(vl); lost++; g_si_err[0] = 0; continue; }
            SiTrack r = {bone[nd], path, n1, !strcmp(si_jtxt(j, sm[sp], "interpolation", ""), "STEP"), xalloc((size_t)n1, 4), xalloc((size_t)n1 * (size_t)w, 4)}; for (int e = 0; e < n1; e++) { r.tm[e] = (float)tm[e]; if (tm[e] > c.dur) c.dur = tm[e]; for (int z = 0; z < w; z++) r.val[e * w + z] = (float)vl[(size_t)(cub ? 3 * e + 1 : e) * w + z]; }
            free(tm); free(vl); c.tr = realloc(c.tr, (size_t)(c.n + 1) * sizeof *c.tr); c.tr[c.n++] = r;
        }
        free(sm); if (lost) si_note(m, "animation %s: %d channels were not kept", c.name, lost); if (!c.n) { si_clipfree(&c); continue; } m->C = realloc(m->C, (size_t)(m->nc + 1) * sizeof c); m->C[m->nc++] = c;
    }
    if (na && !m->nb) si_note(m, "animations of parts without a skeleton are not kept");
    ok = m->nt > 0 ? 1 : si_fail("check the export options of the program that wrote it", "the file has no triangles");
out:
    for (int s = 0; s < nsk; s++) { free(ibm[s]); free(jl[s]); } free(ibm); free(jl); free(jn); free(no); free(me); free(sk); free(an); free(par); free(ord); free(bone); free(G); free(L); return ok;
}
static int si_gltf_read(const uint8_t *f, size_t n, const char *dir, SiModel *m) {
    SiG g; memset(&g, 0, sizeof g); const uint8_t *js = f, *bin = NULL; size_t jn = n, bn = 0; int ok = 0;
    if (n >= 12 && !memcmp(f, "glTF", 4)) {
        if (im_le32(f + 4) != 2) return si_fail("export it as glTF 2.0", "this is glTF version %u", im_le32(f + 4)); js = NULL;
        for (size_t o = 12; o + 8 <= n;) { const size_t l = im_le32(f + o); if (l > n - o - 8) return si_fail("copy or download the file again", "the file is cut: a block of %zu bytes does not fit", l); if (!memcmp(f + o + 4, "JSON", 4) && !js) { js = f + o + 8; jn = l; } else if (!memcmp(f + o + 4, "BIN\0", 4) && !bin) { bin = f + o + 8; bn = l; } o += 8 + ((l + 3) & ~(size_t)3); }
        if (!js) return si_fail("copy or download the file again", "the GLB has no JSON block");
    }
    if (!si_jopen(&g.j, (const char *)js, jn) || g.j.v[0].t != 'o') { si_jclose(&g.j); return si_fail("export the model again", "the JSON of the glTF is damaged"); }
    const int rq = si_jget(&g.j, 0, "extensionsRequired"); static const char *OKX[] = {"KHR_mesh_quantization", "KHR_texture_transform", "KHR_materials_unlit", "EXT_texture_webp", "KHR_materials_pbrSpecularGlossiness"};
    for (int q = rq >= 0 ? g.j.v[rq].kid : -1; q >= 0; q = g.j.v[q].next) { int have = 0; for (int i = 0; i < 5; i++) if (!strcmp(OKX[i], g.j.v[q].s)) have = 1; if (!have) { si_fail("export it without compression and extensions", "the file requires %.60s, which this reader does not have", g.j.v[q].s); goto out; } }
    int nb, *b = si_jlist(&g.j, si_jget(&g.j, 0, "buffers"), &nb); g.buf = xalloc((size_t)nb + 1, sizeof *g.buf); g.bn = xalloc((size_t)nb + 1, sizeof *g.bn); int fine = 1;
    for (int i = 0; i < nb && fine; i++) { const char *u = si_jtxt(&g.j, b[i], "uri", ""); size_t l = 0; uint8_t *p; if (*u) p = si_uri(u, dir, &l); else { p = NULL; if (bin) { p = xalloc(bn + 1, 1); memcpy(p, bin, bn); l = bn; } } if (!p) { if (!g_si_err[0]) si_fail("export the model again", "the data of the model is missing"); fine = 0; } g.buf[i] = p; g.bn[i] = l; g.nb = i + 1; }
    free(b); g.acc = si_jlist(&g.j, si_jget(&g.j, 0, "accessors"), &g.na); g.view = si_jlist(&g.j, si_jget(&g.j, 0, "bufferViews"), &g.nv);
    if (fine) { si_gltf_mats(&g, m, dir); ok = si_gltf_body(&g, m); m->unit = 0; m->up = 'y'; }
out:
    for (int i = 0; i < g.nb; i++) free(g.buf[i]); free(g.buf); free(g.bn); free(g.acc); free(g.view); si_jclose(&g.j); return ok;
}

/* ======== escrita ======== */
typedef struct { CyBuf bin, views, accs; int nv, na; } SiW;
static int si_wview(SiW *w, const void *p, size_t n, int target) { while (w->bin.n & 3) cy_put(&w->bin, 0); si_pf(&w->views, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu", w->nv ? "," : "", w->bin.n, n); if (target) si_pf(&w->views, ",\"target\":%d", target); cy_put(&w->views, '}'); cy_add(&w->bin, p, n); return w->nv++; }
static int si_wacc(SiW *w, const void *p, int count, int ct, const char *type, int target, const char *extra) { const int v = si_wview(w, p, (size_t)count * (size_t)si_csize(ct) * (size_t)si_ncomp(type), target); si_pf(&w->accs, "%s{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"%s}", w->na ? "," : "", v, ct, count, type, extra ? extra : ""); return w->na++; }
static void si_wprim(SiW *w, const SiModel *m, int obj, int mat, CyBuf *out, int *first, const char *mk) {      /* mk: formas que este objeto usa */
    int *map = xalloc((size_t)m->nv + 1, sizeof *map), nv = 0, ni = 0, *vs = xalloc((size_t)m->nv + 1, sizeof *vs); uint32_t *ix = xalloc(3 * (size_t)m->nt + 1, 4); const SiV pv = m->nb ? si_v(0, 0, 0) : si_f3(m->O[obj].piv);
    for (int t = 0; t < m->nt; t++) if (m->T[t].obj == obj && m->T[t].mat == mat) for (int k = 0; k < 3; k++) { const int v = m->T[t].v[k]; if (!map[v]) { vs[nv++] = v; map[v] = nv; } ix[ni++] = (uint32_t)map[v] - 1; }
    if (ni) {
        float *f = xalloc((size_t)nv * 4, 4), lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; char ex[300];
        for (int i = 0; i < nv; i++) for (int k = 0; k < 3; k++) { const float x = m->V[vs[i]].p[k] - (float)(k == 0 ? pv.x : k == 1 ? pv.y : pv.z); f[3 * i + k] = x; if (x < lo[k]) lo[k] = x; if (x > hi[k]) hi[k] = x; }
        snprintf(ex, sizeof ex, ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
        si_pf(out, "%s{\"mode\":4,\"material\":%d,\"attributes\":{\"POSITION\":%d", *first ? "" : ",", mat, si_wacc(w, f, nv, 5126, "VEC3", 34962, ex)); *first = 0;
        for (int i = 0; i < nv; i++) memcpy(f + 3 * i, m->V[vs[i]].n, 12); si_pf(out, ",\"NORMAL\":%d", si_wacc(w, f, nv, 5126, "VEC3", 34962, NULL));
        int uv = 0; for (int i = 0; i < nv && !uv; i++) uv = m->V[vs[i]].t[0] != 0 || m->V[vs[i]].t[1] != 0;
        if (uv) { for (int i = 0; i < nv; i++) memcpy(f + 2 * i, m->V[vs[i]].t, 8); si_pf(out, ",\"TEXCOORD_0\":%d", si_wacc(w, f, nv, 5126, "VEC2", 34962, NULL)); }
        if (m->has_c) { uint16_t *c = (uint16_t *)f; for (int i = 0; i < nv; i++) memcpy(c + 4 * i, m->V[vs[i]].c, 8); si_pf(out, ",\"COLOR_0\":%d", si_wacc(w, c, nv, 5123, "VEC4", 34962, ",\"normalized\":true")); }
        int mr = nv > 0; for (int i = 0; i < nv && mr; i++) mr = m->V[vs[i]].mr[0] != 65535; for (int c = 0; mr && c < 2; c++) { for (int i = 0; i < nv; i++) f[i] = (float)m->V[vs[i]].mr[c] / 65534; si_pf(out, c ? ",\"_ROUGHNESS\":%d" : ",\"_METALLIC\":%d", si_wacc(w, f, nv, 5126, "SCALAR", 34962, NULL)); }
        if (m->nb) { uint16_t *q = (uint16_t *)f; for (int i = 0; i < nv; i++) memcpy(q + 4 * i, m->V[vs[i]].j, 8); si_pf(out, ",\"JOINTS_0\":%d", si_wacc(w, q, nv, 5123, "VEC4", 34962, NULL)); for (int i = 0; i < nv; i++) memcpy(f + 4 * i, m->V[vs[i]].w, 16); si_pf(out, ",\"WEIGHTS_0\":%d", si_wacc(w, f, nv, 5126, "VEC4", 34962, NULL)); }
        int ia; if (nv < 65535) { uint16_t *s = (uint16_t *)ix; for (int i = 0; i < ni; i++) s[i] = (uint16_t)ix[i]; ia = si_wacc(w, s, ni, 5123, "SCALAR", 34963, NULL); } else ia = si_wacc(w, ix, ni, 5125, "SCALAR", 34963, NULL);
        si_pf(out, "},\"indices\":%d", ia);
        for (int k = 0, first2 = 1; mk && k < m->nmo; k++) if (mk[k]) {
            for (int c = 0; c < 2; c++) {
                for (int a = 0; a < 3; a++) { lo[a] = 1e30f; hi[a] = -1e30f; } for (int i = 0; i < nv; i++) for (int a = 0; a < 3; a++) { const int id = m->V[vs[i]].mid; const float x = id ? m->mod[((size_t)id * m->nmo + k) * 6 + 3 * c + a] : 0; f[3 * i + a] = x; if (x < lo[a]) lo[a] = x; if (x > hi[a]) hi[a] = x; }
                snprintf(ex, sizeof ex, ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]); const int a = si_wacc(w, f, nv, 5126, "VEC3", 34962, c ? NULL : ex); if (!c) si_pf(out, "%s{\"POSITION\":%d", first2 ? ",\"targets\":[" : ",", a); else si_pf(out, ",\"NORMAL\":%d}", a);
            }
            first2 = 0;
        }
        int mx = 0; for (int k = 0; mk && k < m->nmo; k++) mx |= mk[k]; cy_str(out, mx ? "]}" : "}"); free(f);
    }
    free(map); free(vs); free(ix);
}
/* grava um GLB: raiz `name` com `extras` (objeto JSON ou NULL); com esqueleto, uma malha por objeto presa aos ossos */
static int si_glb_write(const SiModel *m, const char *name, const char *extras, const char *path) {
    SiW w; memset(&w, 0, sizeof w); CyBuf nodes = {0}, meshes = {0}, kids = {0}, mats = {0}, imgs = {0}, tex = {0}, anim = {0}, js = {0}; int nn = 1, nmesh = 0;      /* no 0 = raiz */
    int *at = xalloc((size_t)m->no + 1, sizeof *at); char *shape = xalloc((size_t)m->no * (size_t)m->nmo + 1, 1);      /* o no de cada objeto e as formas que ele leva, para as trilhas de peso */
    const int b0 = 1; for (int i = 0; i < m->nb; i++) {
        const SiBone *b = &m->B[i]; cy_str(&nodes, ",{\"name\":"); si_jesc(&nodes, b->name); si_pf(&nodes, ",\"translation\":[%.9g,%.9g,%.9g],\"rotation\":[%.9g,%.9g,%.9g,%.9g]", b->t[0], b->t[1], b->t[2], b->q[0], b->q[1], b->q[2], b->q[3]); if (b->s[0] != 1 || b->s[1] != 1 || b->s[2] != 1) si_pf(&nodes, ",\"scale\":[%.9g,%.9g,%.9g]", b->s[0], b->s[1], b->s[2]);
        int c = 0; for (int k = i + 1; k < m->nb; k++) if (m->B[k].parent == i) si_pf(&nodes, "%s%d", c++ ? "," : ",\"children\":[", b0 + k); cy_str(&nodes, c ? "]}" : "}"); if (b->parent < 0) si_pf(&kids, "%s%d", kids.n ? "," : "", b0 + i); nn++;
    }
    for (int o = 0; o < m->no; o++) {
        CyBuf pr = {0}; int first = 1; char *mk = xalloc((size_t)m->nmo + 1, 1), mx = 0; for (int t = 0; m->nmo && t < m->nt; t++) if (m->T[t].obj == o) for (int c = 0; c < 3; c++) { const int id = m->V[m->T[t].v[c]].mid; if (id) for (int k = 0; k < m->nmo; k++) if (!mk[k]) { const float *d = m->mod + ((size_t)id * m->nmo + k) * 6; if (d[0] != 0 || d[1] != 0 || d[2] != 0) mx = mk[k] = 1; } }
        char *has = xalloc((size_t)m->nm + 1, 1); for (int t = 0; t < m->nt; t++) if (m->T[t].obj == o) has[m->T[t].mat] = 1; for (int k = 0; k < m->nm; k++) if (has[k]) si_wprim(&w, m, o, k, &pr, &first, mk); free(has); if (first) { cy_free(&pr); free(mk); continue; } at[o] = nn; if (m->nmo) memcpy(shape + (size_t)o * (size_t)m->nmo, mk, (size_t)m->nmo);
        si_pf(&meshes, "%s{\"name\":", nmesh ? "," : ""); si_jesc(&meshes, m->O[o].name); cy_str(&meshes, ",\"primitives\":["); cy_add(&meshes, pr.p, pr.n); cy_put(&meshes, ']'); cy_free(&pr);
        if (mx) { for (int z = 0; z < 2; z++) { int c = 0; cy_str(&meshes, z ? "],\"extras\":{\"targetNames\":[" : ",\"weights\":["); for (int k = 0; k < m->nmo; k++) if (mk[k]) { if (c++) cy_put(&meshes, ','); if (z) si_jesc(&meshes, m->mon[k]); else si_pf(&meshes, "%.4g", m->mow[k]); } } cy_str(&meshes, "]}"); } cy_put(&meshes, '}'); free(mk);
        cy_str(&nodes, ",{\"name\":"); si_jesc(&nodes, m->O[o].name); si_pf(&nodes, ",\"mesh\":%d", nmesh++); if (m->nb) cy_str(&nodes, ",\"skin\":0"); else if (m->O[o].piv[0] != 0 || m->O[o].piv[1] != 0 || m->O[o].piv[2] != 0) si_pf(&nodes, ",\"translation\":[%.9g,%.9g,%.9g]", m->O[o].piv[0], m->O[o].piv[1], m->O[o].piv[2]); cy_put(&nodes, '}'); si_pf(&kids, "%s%d", kids.n ? "," : "", nn++);
    }
    char *used = xalloc((size_t)m->ni + 1, 1); int *im = xalloc((size_t)m->ni + 1, sizeof *im), ni = 0; char *mu = xalloc((size_t)m->nm + 1, 1); for (int t = 0; t < m->nt; t++) mu[m->T[t].mat] = 1;
    for (int i = 0; i < m->nm; i++) if (mu[i]) { const SiMat *a = &m->M[i]; const int r[5] = {a->tb, a->tmr, a->tn, a->to, a->te}; for (int k = 0; k < 5; k++) if (r[k] >= 0) used[r[k]] = 1; } free(mu);
    int webp = 0, mext = 0; for (int i = 0; i < m->ni; i++) if (used[i]) { im[i] = ni; const int v = si_wview(&w, m->I[i].p, m->I[i].n, 0), wp = !strcmp(m->I[i].mime, "image/webp"); webp |= wp; si_pf(&imgs, "%s{\"bufferView\":%d,\"mimeType\":\"%s\",\"name\":", ni ? "," : "", v, m->I[i].mime); si_jesc(&imgs, m->I[i].name); cy_put(&imgs, '}'); if (wp) si_pf(&tex, "%s{\"sampler\":0,\"extensions\":{\"EXT_texture_webp\":{\"source\":%d}}}", ni ? "," : "", ni); else si_pf(&tex, "%s{\"sampler\":0,\"source\":%d}", ni ? "," : "", ni); ni++; }
    for (int i = 0; i < m->nm; i++) {
        const SiMat *a = &m->M[i]; si_pf(&mats, "%s{\"name\":", i ? "," : ""); si_jesc(&mats, a->name); si_pf(&mats, ",\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.6g,%.6g,%.6g,%.6g],\"metallicFactor\":%.6g,\"roughnessFactor\":%.6g", a->base[0], a->base[1], a->base[2], a->base[3], a->metal, a->rough);
#define SI_T(x) ((x) >= 0 && used[x])
        if (SI_T(a->tb)) si_pf(&mats, ",\"baseColorTexture\":{\"index\":%d}", im[a->tb]); if (SI_T(a->tmr)) si_pf(&mats, ",\"metallicRoughnessTexture\":{\"index\":%d}", im[a->tmr]); cy_put(&mats, '}');
        if (SI_T(a->tn)) si_pf(&mats, ",\"normalTexture\":{\"index\":%d,\"scale\":%.4g}", im[a->tn], a->nscale); if (SI_T(a->to)) si_pf(&mats, ",\"occlusionTexture\":{\"index\":%d}", im[a->to]); if (SI_T(a->te)) si_pf(&mats, ",\"emissiveTexture\":{\"index\":%d}", im[a->te]);
#undef SI_T
        if (a->emis[0] > 0 || a->emis[1] > 0 || a->emis[2] > 0) si_pf(&mats, ",\"emissiveFactor\":[%.6g,%.6g,%.6g]", a->emis[0], a->emis[1], a->emis[2]); if (a->alpha == 1) si_pf(&mats, ",\"alphaMode\":\"MASK\",\"alphaCutoff\":%.4g", a->cut); if (a->alpha == 2) cy_str(&mats, ",\"alphaMode\":\"BLEND\""); if (a->two) cy_str(&mats, ",\"doubleSided\":true"); if (a->part[0]) si_pf(&mats, ",\"extras\":{\"katana\":{%s}}", a->part); if (a->ext[0]) { si_pf(&mats, ",\"extensions\":{%s}", a->ext); mext = 1; } cy_put(&mats, '}');
    }
    free(used); free(im); int ib = -1;
    if (m->nb) { SiM *g = xalloc((size_t)m->nb, sizeof *g); float *f = xalloc((size_t)m->nb * 16, 4); si_globals(m, g); for (int i = 0; i < m->nb; i++) { const SiM q = si_minv(g[i]); for (int k = 0; k < 16; k++) f[16 * i + k] = (float)q.m[k]; } ib = si_wacc(&w, f, m->nb, 5126, "MAT4", 0, NULL); free(g); free(f); }
    for (int c = 0; c < m->nc && m->nb; c++) {
        CyBuf ch = {0}, sm = {0}; si_pf(&anim, "%s{\"name\":", c ? "," : ""); si_jesc(&anim, m->C[c].name); const float *last = NULL; int lacc = -1, ln = 0, nt = 0;
        for (int i = 0; i < m->C[c].n; i++) { const SiTrack *r = &m->C[c].tr[i]; if (r->path == 3 && !at[r->bone]) continue; char ex[80]; if (!(last && ln == r->n && !memcmp(last, r->tm, (size_t)ln * 4))) { snprintf(ex, sizeof ex, ",\"min\":[%.9g],\"max\":[%.9g]", r->tm[0], r->tm[r->n - 1]); lacc = si_wacc(&w, r->tm, r->n, 5126, "SCALAR", 0, ex); last = r->tm; ln = r->n; }
            int o, node = b0 + r->bone; if (r->path == 3) { const char *mk = shape + (size_t)r->bone * (size_t)m->nmo; float *f = xalloc((size_t)r->n * (size_t)m->nmo + 1, 4); int k = 0; for (int e = 0; e < r->n; e++) for (int z = 0; z < m->nmo; z++) if (mk[z]) f[k++] = r->val[(size_t)e * (size_t)m->nmo + (size_t)z]; o = si_wacc(&w, f, k, 5126, "SCALAR", 0, NULL); free(f); node = at[r->bone]; } else o = si_wacc(&w, r->val, r->n, 5126, r->path == 1 ? "VEC4" : "VEC3", 0, NULL);
            si_pf(&sm, "%s{\"input\":%d,\"output\":%d,\"interpolation\":\"%s\"}", nt ? "," : "", lacc, o, r->step ? "STEP" : "LINEAR"); si_pf(&ch, "%s{\"sampler\":%d,\"target\":{\"node\":%d,\"path\":\"%s\"}}", nt ? "," : "", nt, node, r->path == 0 ? "translation" : r->path == 1 ? "rotation" : r->path == 2 ? "scale" : "weights"); nt++; }
        cy_str(&anim, ",\"channels\":["); cy_add(&anim, ch.p, ch.n); cy_str(&anim, "],\"samplers\":["); cy_add(&anim, sm.p, sm.n); cy_str(&anim, "]}"); cy_free(&ch); cy_free(&sm);
    }
    free(at); free(shape); while (w.bin.n & 3) cy_put(&w.bin, 0);
    cy_str(&js, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana studio import\"},"); if (webp || mext) {
        cy_str(&js, "\"extensionsUsed\":["); int n = 0; if (webp) { cy_str(&js, "\"EXT_texture_webp\""); n = 1; }
        static const char *const X[] = {"anisotropy", "clearcoat", "dispersion", "emissive_strength", "ior", "iridescence", "sheen", "specular", "transmission", "unlit", "volume"};
        for (size_t x = 0; x < sizeof X / sizeof *X; x++) { char k[60]; snprintf(k, sizeof k, "\"KHR_materials_%s\":", X[x]); int on = 0; for (int i = 0; i < m->nm; i++) on |= strstr(m->M[i].ext, k) != NULL; if (on) si_pf(&js, "%s\"KHR_materials_%s\"", n++ ? "," : "", X[x]); }
        cy_str(&js, webp ? "],\"extensionsRequired\":[\"EXT_texture_webp\"]," : "],");
    } cy_str(&js, "\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"name\":"); si_jesc(&js, name); cy_str(&js, ",\"children\":["); cy_add(&js, kids.p, kids.n); cy_put(&js, ']'); if (extras) { cy_str(&js, ",\"extras\":"); cy_str(&js, extras); } cy_put(&js, '}'); if (nodes.n) cy_add(&js, nodes.p, nodes.n);
    cy_str(&js, "],\"meshes\":["); cy_add(&js, meshes.p, meshes.n); cy_str(&js, "],\"materials\":["); cy_add(&js, mats.p, mats.n); cy_put(&js, ']');
    if (ni) { cy_str(&js, ",\"images\":["); cy_add(&js, imgs.p, imgs.n); cy_str(&js, "],\"textures\":["); cy_add(&js, tex.p, tex.n); cy_str(&js, "],\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}]"); }
    if (m->nb) { si_pf(&js, ",\"skins\":[{\"inverseBindMatrices\":%d,\"skeleton\":%d,\"joints\":[", ib, b0); for (int i = 0; i < m->nb; i++) si_pf(&js, "%s%d", i ? "," : "", b0 + i); cy_str(&js, "]}]"); }
    if (anim.n) { cy_str(&js, ",\"animations\":["); cy_add(&js, anim.p, anim.n); cy_put(&js, ']'); }
    cy_str(&js, ",\"accessors\":["); cy_add(&js, w.accs.p, w.accs.n); cy_str(&js, "],\"bufferViews\":["); cy_add(&js, w.views.p, w.views.n); si_pf(&js, "],\"buffers\":[{\"byteLength\":%zu}]}", w.bin.n); while (js.n & 3) cy_put(&js, ' ');
    CyBuf o = {0}; uint32_t h[3] = {0x46546C67, 2, (uint32_t)(28 + js.n + w.bin.n)}, c1[2] = {(uint32_t)js.n, 0x4E4F534A}, c2[2] = {(uint32_t)w.bin.n, 0x004E4942}; cy_add(&o, h, 12); cy_add(&o, c1, 8); cy_add(&o, js.p, js.n); cy_add(&o, c2, 8); cy_add(&o, w.bin.p, w.bin.n);
    const int ok = si_write(path, o.p, o.n); cy_free(&o); cy_free(&js); cy_free(&nodes); cy_free(&meshes); cy_free(&kids); cy_free(&mats); cy_free(&imgs); cy_free(&tex); cy_free(&anim); cy_free(&w.bin); cy_free(&w.views); cy_free(&w.accs); return ok;
}
