/* ---------- studio/geo/glb.c: cena, leitura e escrita de GLB (glTF 2.0) ---------- */
/* ---- JSON: arvore pequena, com copia propria do texto ---- */
typedef struct GJ { char t; char *k, *s; double n; struct GJ *c, *next; int cnt; } GJ;      /* t: o a s n b(0/1) z */
typedef struct { const char *p, *e; int bad; } GjIn;
static void gj_free(GJ *j) { while (j) { GJ *n = j->next; gj_free(j->c); free(j->k); free(j->s); free(j); j = n; } }
static void gj_ws(GjIn *i) { while (i->p < i->e && (*i->p == ' ' || *i->p == '\n' || *i->p == '\t' || *i->p == '\r')) i->p++; }
static int gj_hex(GjIn *i) { int v = 0; for (int k = 0; k < 4; k++) { char c = i->p < i->e ? *i->p++ : 0; int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d < 0) { i->bad = 1; return 0; } v = v * 16 + d; } return v; }
static char *gj_str(GjIn *i) {
    if (i->p >= i->e || *i->p != '"') { i->bad = 1; return NULL; }
    const char *q = ++i->p; while (q < i->e && *q != '"') q += *q == '\\' ? 2 : 1;
    if (q >= i->e) { i->bad = 1; return NULL; }
    char *o = (char *)geo_realloc(NULL, (size_t)(q - i->p) + 4); size_t n = 0;
    while (i->p < i->e && *i->p != '"') {
        char c = *i->p++; if (c != '\\') { o[n++] = c; continue; }
        c = *i->p++; if (c == 'n') c = '\n'; else if (c == 't') c = '\t'; else if (c == 'r') c = '\r'; else if (c == 'b') c = '\b'; else if (c == 'f') c = '\f';
        else if (c == 'u') {
            unsigned u = (unsigned)gj_hex(i); if (u >= 0xD800 && u < 0xDC00 && i->p + 1 < i->e && i->p[0] == '\\' && i->p[1] == 'u') { i->p += 2; unsigned l = (unsigned)gj_hex(i); u = 0x10000 + ((u - 0xD800) << 10) + ((l - 0xDC00) & 0x3FF); }
            if (!u) u = '?';
            if (u < 0x80) o[n++] = (char)u; else if (u < 0x800) { o[n++] = (char)(0xC0 | u >> 6); o[n++] = (char)(0x80 | (u & 63)); } else if (u < 0x10000) { o[n++] = (char)(0xE0 | u >> 12); o[n++] = (char)(0x80 | (u >> 6 & 63)); o[n++] = (char)(0x80 | (u & 63)); } else { o[n++] = (char)(0xF0 | u >> 18); o[n++] = (char)(0x80 | (u >> 12 & 63)); o[n++] = (char)(0x80 | (u >> 6 & 63)); o[n++] = (char)(0x80 | (u & 63)); }
            continue;
        }
        o[n++] = c;
    }
    i->p++; o[n] = 0; return o;
}
static GJ *gj_val(GjIn *i, int depth) {
    gj_ws(i); GJ *j = GEO_NEW(GJ, 1); if (i->p >= i->e || depth > 100) { i->bad = 1; return j; }
    char c = *i->p;
    if (c == '{' || c == '[') {
        char end = c == '{' ? '}' : ']'; j->t = c == '{' ? 'o' : 'a'; i->p++; GJ **tail = &j->c; gj_ws(i); if (i->p < i->e && *i->p == end) { i->p++; return j; }
        while (!i->bad) {
            char *k = NULL; gj_ws(i); if (end == '}') { k = gj_str(i); gj_ws(i); if (i->p >= i->e || *i->p != ':') i->bad = 1; else i->p++; }
            GJ *v = gj_val(i, depth + 1); v->k = k; *tail = v; tail = &v->next; j->cnt++; gj_ws(i);
            if (i->p >= i->e) { i->bad = 1; break; } if (*i->p == ',') { i->p++; continue; } if (*i->p == end) { i->p++; break; } i->bad = 1;
        }
        return j;
    }
    if (c == '"') { j->t = 's'; j->s = gj_str(i); return j; }
    if (i->e - i->p >= 4 && !memcmp(i->p, "true", 4)) { j->t = 'b'; j->n = 1; i->p += 4; return j; }
    if (i->e - i->p >= 5 && !memcmp(i->p, "false", 5)) { j->t = 'b'; i->p += 5; return j; }
    if (i->e - i->p >= 4 && !memcmp(i->p, "null", 4)) { j->t = 'z'; i->p += 4; return j; }
    char b[64]; int n = 0; while (i->p < i->e && n < 63 && strchr("+-.0123456789eE", *i->p) && *i->p) b[n++] = *i->p++;
    b[n] = 0; char *e; j->t = 'n'; j->n = strtod(b, &e); if (!n || *e || !geo_finite(j->n)) { i->bad = 1; j->n = 0; }
    return j;
}
static GJ *gj_parse(const char *s, size_t n) { GjIn i = {s, s + n, 0}; GJ *j = gj_val(&i, 0); gj_ws(&i); while (i.p < i.e && !*i.p) i.p++; if (i.bad || i.p < i.e) { geo_fail("bad JSON near byte %ld", (long)(i.p - s)); gj_free(j); return NULL; } return j; }
static const GJ *gj_get(const GJ *o, const char *k) { if (o && o->t == 'o') for (const GJ *c = o->c; c; c = c->next) if (c->k && !strcmp(c->k, k)) return c; return NULL; }
static double gj_num(const GJ *o, const char *k, double d) { const GJ *v = gj_get(o, k); return v && (v->t == 'n' || v->t == 'b') ? v->n : d; }
static int gj_int(const GJ *o, const char *k, int d) { double v = gj_num(o, k, d); return v >= -2147483647.0 && v <= 2147483647.0 ? (int)v : d; }
static int gj_floats(const GJ *a, double *o, int n) { int c = 0; if (a && a->t == 'a') for (const GJ *v = a->c; v && c < n; v = v->next) if (v->t == 'n') o[c++] = v->n; return c; }
static const GJ **gj_index(const GJ *a, int *n) { *n = a && a->t == 'a' ? a->cnt : 0; const GJ **r = GEO_NEW(const GJ *, *n); int i = 0; if (*n) for (const GJ *v = a->c; v; v = v->next) r[i++] = v; return r; }

typedef struct { char *p; size_t n, c; } GSb;
static void gs_add(GSb *b, const void *s, size_t n) { if (b->n + n + 1 > b->c) { b->c = (b->n + n + 1) * 2; b->p = (char *)geo_realloc(b->p, b->c); } if (n) memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0; }
__attribute__((format(printf, 2, 3))) static void gs_f(GSb *b, const char *f, ...) { char t[600]; va_list a; va_start(a, f); int n = vsnprintf(t, sizeof t, f, a); va_end(a); gs_add(b, t, (size_t)(n < (int)sizeof t ? n : (int)sizeof t - 1)); }
static void gs_str(GSb *b, const char *s) { gs_add(b, "\"", 1); for (; s && *s; s++) { unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') { char q[2] = {'\\', (char)c}; gs_add(b, q, 2); } else if (c < 32) gs_f(b, "\\u%04x", c); else gs_add(b, s, 1); } gs_add(b, "\"", 1); }

/* ---- cena ---- */
#define GROW(arr, n) { if (!((n) & ((n) - 1))) *(void **)&(arr) = geo_realloc(arr, sizeof *(arr) * (size_t)((n) ? 2 * (n) : 1)); memset(&(arr)[n], 0, sizeof *(arr)); }
static char *geo_dup(const char *s) { if (!s) s = ""; size_t n = strlen(s) + 1; char *r = (char *)geo_realloc(NULL, n); memcpy(r, s, n); return r; }
GEO_API GeoScene *geo_scene(void) { return GEO_NEW(GeoScene, 1); }
GEO_API void geo_scene_free(GeoScene *s) {
    if (!s) return;
    for (int i = 0; i < s->nmesh; i++) { geo_free(s->mesh[i]); free(s->mesh_name[i]); }
    for (int i = 0; i < s->nnode; i++) { free(s->node[i].name); free(s->node[i].extras); }
    for (int i = 0; i < s->nimg; i++) free(s->img[i].data);
    for (int i = 0; i < s->nskin; i++) { free(s->skin[i].name); free(s->skin[i].joint); free(s->skin[i].ibm); }
    for (int i = 0; i < s->nanim; i++) { for (int k = 0; k < s->anim[i].nc; k++) { free(s->anim[i].ch[k].time); free(s->anim[i].ch[k].val); } free(s->anim[i].ch); free(s->anim[i].name); }
    free(s->mesh); free(s->mesh_name); free(s->node); free(s->mat); free(s->img); free(s->skin); free(s->anim); free(s);
}
GEO_API int geo_scene_mesh(GeoScene *s, GeoMesh *m, const char *name) { GROW(s->mesh, s->nmesh) GROW(s->mesh_name, s->nmesh) s->mesh[s->nmesh] = m; s->mesh_name[s->nmesh] = geo_dup(name); return s->nmesh++; }
GEO_API int geo_scene_node(GeoScene *s, const char *name, int parent, int mesh) { GROW(s->node, s->nnode) GeoNode *n = &s->node[s->nnode]; n->name = geo_dup(name); n->q[3] = n->s[0] = n->s[1] = n->s[2] = 1; n->parent = parent; n->mesh = mesh; n->skin = -1; return s->nnode++; }
GEO_API int geo_scene_mat(GeoScene *s, const char *name, const float c[4], float mt, float rg) {
    GROW(s->mat, s->nmat) GeoMat *m = &s->mat[s->nmat]; snprintf(m->name, sizeof m->name, "%s", name ? name : ""); for (int i = 0; i < 4; i++) m->base[i] = c ? c[i] : 1;
    m->metallic = mt; m->roughness = rg; m->normal_scale = 1; m->cutoff = .5f; m->alpha = m->base[3] < 1 ? 2 : 0; m->tex_base = m->tex_mr = m->tex_normal = m->tex_occ = m->tex_emis = -1; return s->nmat++;
}
GEO_API int geo_scene_image(GeoScene *s, const void *d, size_t n, const char *mime) { GROW(s->img, s->nimg) GeoImage *g = &s->img[s->nimg]; g->data = (uint8_t *)geo_realloc(NULL, n); memcpy(g->data, d, n); g->len = n; snprintf(g->mime, sizeof g->mime, "%s", mime ? mime : "image/png"); return s->nimg++; }
GEO_API int geo_scene_skin(GeoScene *s, const char *name, const int *j, const float (*ibm)[16], int nj) { GROW(s->skin, s->nskin) GeoSkin *k = &s->skin[s->nskin]; k->name = geo_dup(name); k->nj = nj; k->joint = GEO_NEW(int, nj); memcpy(k->joint, j, sizeof(int) * (size_t)nj); k->ibm = (float (*)[16])geo_zalloc(64 * (size_t)nj); for (int i = 0; i < nj; i++) if (ibm) memcpy(k->ibm[i], ibm[i], 64); else for (int c = 0; c < 4; c++) k->ibm[i][5 * c] = 1; return s->nskin++; }
GEO_API int geo_scene_anim(GeoScene *s, const char *name) { GROW(s->anim, s->nanim) s->anim[s->nanim].name = geo_dup(name); return s->nanim++; }
GEO_API int geo_anim_chan(GeoScene *s, int a, int node, int path, int step, const float *t, const float *v, int nk) {
    if (a < 0 || a >= s->nanim || nk < 1 || path < 0 || path > 2) { geo_fail("bad animation channel"); return -1; }
    GeoAnim *A = &s->anim[a]; int d = path == 1 ? 4 : 3; GROW(A->ch, A->nc) GeoChan *c = &A->ch[A->nc]; c->node = node; c->path = path; c->step = step; c->nk = nk; c->time = (float *)geo_realloc(NULL, 4 * (size_t)nk); c->val = (float *)geo_realloc(NULL, 4 * (size_t)(nk * d)); memcpy(c->time, t, 4 * (size_t)nk); memcpy(c->val, v, 4 * (size_t)(nk * d)); return A->nc++;
}

/* ---- escrita ---- */
typedef struct { GSb bin, bv, ac; int nbv, nac; } GwOut;
static int gw_view(GwOut *w, const void *d, size_t n, int target) {
    while (w->bin.n & 3) gs_add(&w->bin, "", 1);
    gs_f(&w->bv, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu", w->nbv ? "," : "", w->bin.n, n); if (target) gs_f(&w->bv, ",\"target\":%d", target);
    gs_f(&w->bv, "}"); gs_add(&w->bin, d, n); return w->nbv++;
}
static int gw_acc(GwOut *w, const void *d, int cnt, int ncomp, int ctype, int target, int minmax) {
    int size = ctype == 5123 ? 2 : 4, v = gw_view(w, d, (size_t)cnt * (size_t)(ncomp * size), target); const char *T = ncomp == 1 ? "SCALAR" : ncomp == 2 ? "VEC2" : ncomp == 3 ? "VEC3" : ncomp == 4 ? "VEC4" : "MAT4";
    gs_f(&w->ac, "%s{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"", w->nac ? "," : "", v, ctype, cnt, T);
    if (minmax) { const float *f = (const float *)d; for (int hi = 0; hi < 2; hi++) { gs_f(&w->ac, ",\"%s\":[", hi ? "max" : "min"); for (int c = 0; c < ncomp; c++) { float x = f[c]; for (int i = 1; i < cnt; i++) { float y = f[i * ncomp + c]; if (hi ? y > x : y < x) x = y; } gs_f(&w->ac, "%s%.9g", c ? "," : "", (double)x); } gs_f(&w->ac, "]"); } }
    gs_f(&w->ac, "}"); return w->nac++;
}
static void gw_tex(GSb *b, const char *k, int img, const char *extra) { if (img >= 0) gs_f(b, ",\"%s\":{\"index\":%d%s}", k, img, extra ? extra : ""); }
GEO_API uint8_t *geo_glb_mem(const GeoScene *s, size_t *len) {
    GwOut w; memset(&w, 0, sizeof w); GSb j = {0}, me = {0}; int bad = 0;
    for (int i = 0; i < s->nmesh && !bad; i++) {
        const GeoMesh *m = s->mesh[i]; GeoMesh *tmp = NULL; if (!m->nt) { bad = 1; geo_fail("mesh '%s' has no triangles", s->mesh_name[i]); break; }
        if (!m->nr) { tmp = geo_copy(m); geo_normals(tmp, 40); m = tmp; }
        int maxm = 0; for (int t = 0; t < m->nt; t++) { if (m->mat[t] < 0) bad = 1; if (m->mat[t] > maxm) maxm = m->mat[t]; } if (bad || maxm > 100000) { bad = 1; geo_fail("mesh '%s' has a bad material index", s->mesh_name[i]); geo_free(tmp); break; }
        gs_f(&me, "%s{\"name\":", i ? "," : ""); gs_str(&me, s->mesh_name[i]); gs_f(&me, ",\"primitives\":["); int np = 0;
        int *cid = GEO_NEW(int, 3 * (size_t)m->nt), *next = GEO_NEW(int, 3 * (size_t)m->nt), *src = GEO_NEW(int, 3 * (size_t)m->nt); uint32_t *ix = GEO_NEW(uint32_t, 3 * (size_t)m->nt);
        for (int mt = 0; mt <= maxm && !bad; mt++) {
            int nv = 0, ni = 0; GeoMap g; gm_init(&g, 64);
            for (int t = 0; t < m->nt; t++) if (m->mat[t] == mt) {
                float P[3][3]; for (int k = 0; k < 3; k++) { GV3 p = m->p[m->t[t][k]]; P[k][0] = (float)p.x; P[k][1] = (float)p.y; P[k][2] = (float)p.z; for (int c = 0; c < 3; c++) if (!geo_finite(P[k][c])) bad = 1; }
                if (!memcmp(P[0], P[1], 12) || !memcmp(P[1], P[2], 12) || !memcmp(P[0], P[2], 12)) continue;      /* some no arredondamento para float */
                for (int k = 0; k < 3; k++) {
                    int h = 3 * t + k, nw; uint64_t q = (uint64_t)m->t[t][k]; uint32_t f[9] = {0}; if (m->uv) memcpy(f, m->uv[h], 8); memcpy(f + 2, m->nr[h], 12); if (m->tg) memcpy(f + 5, m->tg[h], 16);
                    for (int c = 0; c < 9; c++) q = geo_mix(q * 31 + f[c]);
                    if (q == ~0ull) q = 0;
                    int *hd = gm_put(&g, q, &nw), r = -1; for (int o = *hd; o >= 0; o = next[o]) if (m->t[o / 3][o % 3] == m->t[t][k] && (!m->uv || !memcmp(m->uv[o], m->uv[h], 8)) && !memcmp(m->nr[o], m->nr[h], 12) && (!m->tg || !memcmp(m->tg[o], m->tg[h], 16))) { r = o; break; }
                    if (r < 0) { next[h] = *hd; *hd = h; cid[h] = nv; src[nv++] = h; r = h; }
                    ix[ni++] = (uint32_t)cid[r];
                }
            }
            gm_free(&g); if (bad) geo_fail("mesh '%s' has a coordinate that is not a number", s->mesh_name[i]);
            if (!ni || bad) continue;
            float *f = (float *)geo_zalloc(16 * (size_t)nv); int a;
#define SRC int h = src[v], x = m->t[h / 3][h % 3]; (void)x; (void)h;
            for (int v = 0; v < nv; v++) { SRC f[3 * v] = (float)m->p[x].x; f[3 * v + 1] = (float)m->p[x].y; f[3 * v + 2] = (float)m->p[x].z; }
            a = gw_acc(&w, f, nv, 3, 5126, 34962, 1); gs_f(&me, "%s{\"attributes\":{\"POSITION\":%d", np++ ? "," : "", a);
            for (int v = 0; v < nv; v++) { SRC GV3 n = gv_norm(gv(m->nr[h][0], m->nr[h][1], m->nr[h][2])); f[3 * v] = (float)n.x; f[3 * v + 1] = (float)n.y; f[3 * v + 2] = (float)n.z; }
            gs_f(&me, ",\"NORMAL\":%d", gw_acc(&w, f, nv, 3, 5126, 34962, 0));
            if (m->tg) { for (int v = 0; v < nv; v++) { SRC memcpy(f + 4 * v, m->tg[h], 16); } gs_f(&me, ",\"TANGENT\":%d", gw_acc(&w, f, nv, 4, 5126, 34962, 0)); }
            if (m->uv) { for (int v = 0; v < nv; v++) { SRC memcpy(f + 2 * v, m->uv[h], 8); } gs_f(&me, ",\"TEXCOORD_0\":%d", gw_acc(&w, f, nv, 2, 5126, 34962, 0)); }
            if (m->col) { for (int v = 0; v < nv; v++) { SRC memcpy(f + 4 * v, m->col[x], 16); } gs_f(&me, ",\"COLOR_0\":%d", gw_acc(&w, f, nv, 4, 5126, 34962, 0)); }
            if (m->jn) {
                uint16_t *q = GEO_NEW(uint16_t, 4 * (size_t)nv); for (int v = 0; v < nv; v++) { SRC double sm = 0; for (int k = 0; k < 4; k++) sm += m->wt[x][k]; for (int k = 0; k < 4; k++) { f[4 * v + k] = sm > 0 ? (float)(m->wt[x][k] / sm) : k == 0; q[4 * v + k] = f[4 * v + k] > 0 ? m->jn[x][k] : 0; } }
                gs_f(&me, ",\"JOINTS_0\":%d", gw_acc(&w, q, nv, 4, 5123, 34962, 0)); gs_f(&me, ",\"WEIGHTS_0\":%d", gw_acc(&w, f, nv, 4, 5126, 34962, 0)); free(q);
            }
#undef SRC
            free(f); if (nv < 65535) { uint16_t *q = GEO_NEW(uint16_t, ni); for (int k = 0; k < ni; k++) q[k] = (uint16_t)ix[k]; a = gw_acc(&w, q, ni, 1, 5123, 34963, 0); free(q); } else a = gw_acc(&w, ix, ni, 1, 5125, 34963, 0);
            gs_f(&me, "},\"indices\":%d", a); if (mt < s->nmat) gs_f(&me, ",\"material\":%d", mt);
            gs_f(&me, "}");
        }
        gs_f(&me, "]}"); free(cid); free(next); free(src); free(ix); geo_free(tmp); if (!np && !bad) { bad = 1; geo_fail("mesh '%s' vanishes in 32-bit floats", s->mesh_name[i]); }
    }
    for (int i = 0; i < s->nnode && !bad; i++) { const GeoNode *n = &s->node[i]; if (n->parent >= s->nnode || n->parent == i || n->mesh >= s->nmesh || n->skin >= s->nskin) { bad = 1; geo_fail("node '%s' points to something that does not exist", n->name); } int d = 0; for (int p = n->parent; p >= 0 && d <= s->nnode; p = s->node[p].parent) d++; if (d > s->nnode) { bad = 1; geo_fail("the nodes form a loop"); } }
    if (!s->nnode && !bad) { bad = 1; geo_fail("the scene has no node"); }
    if (bad) { free(w.bin.p); free(w.bv.p); free(w.ac.p); free(me.p); return NULL; }
    gs_f(&j, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana\"},\"scene\":0,\"scenes\":[{\"nodes\":["); int c = 0; for (int i = 0; i < s->nnode; i++) if (s->node[i].parent < 0) gs_f(&j, "%s%d", c++ ? "," : "", i);
    gs_f(&j, "]}],\"nodes\":["); int *hd = GEO_NEW(int, s->nnode), *nx = GEO_NEW(int, s->nnode); memset(hd, 0xff, sizeof(int) * (size_t)s->nnode); for (int i = s->nnode - 1; i >= 0; i--) if (s->node[i].parent >= 0) { nx[i] = hd[s->node[i].parent]; hd[s->node[i].parent] = i; }
    for (int i = 0; i < s->nnode; i++) {
        const GeoNode *n = &s->node[i]; gs_f(&j, "%s{\"name\":", i ? "," : ""); gs_str(&j, n->name); if (n->mesh >= 0) gs_f(&j, ",\"mesh\":%d", n->mesh); if (n->skin >= 0) gs_f(&j, ",\"skin\":%d", n->skin);
        if (n->t[0] != 0 || n->t[1] != 0 || n->t[2] != 0) gs_f(&j, ",\"translation\":[%.9g,%.9g,%.9g]", n->t[0], n->t[1], n->t[2]);
        double q = sqrt(n->q[0] * n->q[0] + n->q[1] * n->q[1] + n->q[2] * n->q[2] + n->q[3] * n->q[3]); if (q > 0 && (n->q[0] != 0 || n->q[1] != 0 || n->q[2] != 0)) gs_f(&j, ",\"rotation\":[%.9g,%.9g,%.9g,%.9g]", n->q[0] / q, n->q[1] / q, n->q[2] / q, n->q[3] / q);
        if (n->s[0] != 1 || n->s[1] != 1 || n->s[2] != 1) gs_f(&j, ",\"scale\":[%.9g,%.9g,%.9g]", n->s[0], n->s[1], n->s[2]);
        if (hd[i] >= 0) { gs_f(&j, ",\"children\":["); for (int k = hd[i]; k >= 0; k = nx[k]) gs_f(&j, "%s%d", k == hd[i] ? "" : ",", k); gs_f(&j, "]"); }
        if (n->extras) { gs_f(&j, ",\"extras\":"); gs_add(&j, n->extras, strlen(n->extras)); }
        gs_f(&j, "}");
    }
    free(hd); free(nx); gs_f(&j, "]"); { int coat = 0, glow = 0; for (int i = 0; i < s->nmat; i++) { coat |= s->mat[i].coat > 0; glow |= s->mat[i].glow > 0; } if (coat || glow) gs_f(&j, ",\"extensionsUsed\":[%s%s%s]", coat ? "\"KHR_materials_clearcoat\"" : "", coat && glow ? "," : "", glow ? "\"KHR_materials_emissive_strength\"" : ""); }
    if (s->nmesh) { gs_f(&j, ",\"meshes\":["); gs_add(&j, me.p, me.n); gs_f(&j, "]"); } free(me.p);
    if (s->nmat) {
        gs_f(&j, ",\"materials\":["); for (int i = 0; i < s->nmat; i++) {
            const GeoMat *m = &s->mat[i]; gs_f(&j, "%s{\"name\":", i ? "," : ""); gs_str(&j, m->name); gs_f(&j, ",\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.6g,%.6g,%.6g,%.6g],\"metallicFactor\":%.6g,\"roughnessFactor\":%.6g", m->base[0], m->base[1], m->base[2], m->base[3], m->metallic, m->roughness);
            gw_tex(&j, "baseColorTexture", m->tex_base, NULL); gw_tex(&j, "metallicRoughnessTexture", m->tex_mr, NULL); gs_f(&j, "}"); char x[48]; snprintf(x, sizeof x, ",\"scale\":%.6g", m->normal_scale); gw_tex(&j, "normalTexture", m->tex_normal, x); gw_tex(&j, "occlusionTexture", m->tex_occ, NULL); gw_tex(&j, "emissiveTexture", m->tex_emis, NULL);
            if (m->emissive[0] > 0 || m->emissive[1] > 0 || m->emissive[2] > 0) gs_f(&j, ",\"emissiveFactor\":[%.6g,%.6g,%.6g]", fmin(1, m->emissive[0]), fmin(1, m->emissive[1]), fmin(1, m->emissive[2]));
            if (m->alpha == 1) gs_f(&j, ",\"alphaMode\":\"MASK\",\"alphaCutoff\":%.6g", m->cutoff); else if (m->alpha == 2) gs_f(&j, ",\"alphaMode\":\"BLEND\"");
            if (m->double_sided) gs_f(&j, ",\"doubleSided\":true");
            if (m->coat > 0 || m->glow > 0) { gs_f(&j, ",\"extensions\":{"); if (m->coat > 0) gs_f(&j, "\"KHR_materials_clearcoat\":{\"clearcoatFactor\":%.6g,\"clearcoatRoughnessFactor\":%.6g}", m->coat, m->coat_rough); if (m->glow > 0) gs_f(&j, "%s\"KHR_materials_emissive_strength\":{\"emissiveStrength\":%.6g}", m->coat > 0 ? "," : "", m->glow); gs_f(&j, "}"); }
            if (m->extras[0]) { gs_f(&j, ",\"extras\":"); gs_add(&j, m->extras, strlen(m->extras)); }
            gs_f(&j, "}"); }
        gs_f(&j, "]");
    }
    if (s->nimg) { gs_f(&j, ",\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}],\"textures\":["); for (int i = 0; i < s->nimg; i++) gs_f(&j, "%s{\"sampler\":0,\"source\":%d}", i ? "," : "", i); gs_f(&j, "],\"images\":["); for (int i = 0; i < s->nimg; i++) { gs_f(&j, "%s{\"bufferView\":%d,\"mimeType\":", i ? "," : "", gw_view(&w, s->img[i].data, s->img[i].len, 0)); gs_str(&j, s->img[i].mime); gs_f(&j, "}"); } gs_f(&j, "]"); }
    if (s->nskin) { gs_f(&j, ",\"skins\":["); for (int i = 0; i < s->nskin; i++) { const GeoSkin *k = &s->skin[i]; gs_f(&j, "%s{\"name\":", i ? "," : ""); gs_str(&j, k->name); gs_f(&j, ",\"inverseBindMatrices\":%d,\"joints\":[", gw_acc(&w, k->ibm, k->nj, 16, 5126, 0, 0)); for (int a = 0; a < k->nj; a++) gs_f(&j, "%s%d", a ? "," : "", k->joint[a]); gs_f(&j, "]}"); } gs_f(&j, "]"); }
    int na = 0; for (int i = 0; i < s->nanim; i++) if (s->anim[i].nc) {
        const GeoAnim *a = &s->anim[i]; GSb sm = {0}; gs_f(&j, "%s{\"name\":", na++ ? "," : ",\"animations\":["); gs_str(&j, a->name); gs_f(&j, ",\"channels\":[");
        for (int k = 0; k < a->nc; k++) { static const char *P[3] = {"translation", "rotation", "scale"}; const GeoChan *q = &a->ch[k]; gs_f(&j, "%s{\"sampler\":%d,\"target\":{\"node\":%d,\"path\":\"%s\"}}", k ? "," : "", k, q->node, P[q->path]); int in = gw_acc(&w, q->time, q->nk, 1, 5126, 0, 1), o = gw_acc(&w, q->val, q->nk, q->path == 1 ? 4 : 3, 5126, 0, 0); gs_f(&sm, "%s{\"input\":%d,\"output\":%d,\"interpolation\":\"%s\"}", k ? "," : "", in, o, q->step ? "STEP" : "LINEAR"); }
        gs_f(&j, "],\"samplers\":["); gs_add(&j, sm.p, sm.n); gs_f(&j, "]}"); free(sm.p);
    }
    if (na) gs_f(&j, "]");
    while (w.bin.n & 3) gs_add(&w.bin, "", 1);
    if (w.nac) { gs_f(&j, ",\"accessors\":["); gs_add(&j, w.ac.p, w.ac.n); gs_f(&j, "]"); }
    if (w.nbv) { gs_f(&j, ",\"bufferViews\":["); gs_add(&j, w.bv.p, w.bv.n); gs_f(&j, "],\"buffers\":[{\"byteLength\":%zu}]", w.bin.n); }
    gs_f(&j, "}"); while (j.n & 3) gs_add(&j, " ", 1);
    size_t tot = 12 + 8 + j.n + (w.bin.n ? 8 + w.bin.n : 0); uint8_t *o = NULL;
    if (tot > 0xFFFFFFFFull) geo_fail("the GLB would pass 4 GB"); else {
        o = (uint8_t *)geo_realloc(NULL, tot); uint32_t h[5] = {0x46546C67, 2, (uint32_t)tot, (uint32_t)j.n, 0x4E4F534A}, b[2] = {(uint32_t)w.bin.n, 0x004E4942}; memcpy(o, h, 20); memcpy(o + 20, j.p, j.n); if (w.bin.n) { memcpy(o + 20 + j.n, b, 8); memcpy(o + 28 + j.n, w.bin.p, w.bin.n); }
        *len = tot;
    }
    free(j.p); free(w.bin.p); free(w.bv.p); free(w.ac.p); return o;
}
GEO_API int geo_glb_save(const GeoScene *s, const char *path) {
    size_t n; uint8_t *d = geo_glb_mem(s, &n); if (!d) return 0;
    FILE *f = fopen(path, "wb"); if (!f) { free(d); return geo_fail("cannot write %s", path); }
    size_t w = fwrite(d, 1, n, f); int e = fclose(f); free(d); return w == n && !e ? 1 : geo_fail("cannot write %s", path);
}

/* ---- leitura ---- */
typedef struct { const uint8_t *bin; size_t nbin; const GJ **bv, **ac; int nbv, nac; } GrIn;
static const uint8_t *gr_view(const GrIn *g, int i, size_t *len, int *stride) {
    if (i < 0 || i >= g->nbv) { geo_fail("buffer view %d does not exist", i); return NULL; }
    double o = gj_num(g->bv[i], "byteOffset", 0), n = gj_num(g->bv[i], "byteLength", -1); if (gj_int(g->bv[i], "buffer", 0) != 0) { geo_fail("the file points to an external buffer"); return NULL; }
    if (o < 0 || n < 0 || o + n > (double)g->nbin) { geo_fail("buffer view %d leaves the buffer", i); return NULL; }
    *len = (size_t)n; *stride = gj_int(g->bv[i], "byteStride", 0); return g->bin + (size_t)o;
}
static int gr_size(int c) { return c == 5120 || c == 5121 ? 1 : c == 5122 || c == 5123 ? 2 : c == 5125 || c == 5126 ? 4 : 0; }
static double gr_one(const uint8_t *p, int c, int norm) {
    if (c == 5126) { float f; memcpy(&f, p, 4); return f; }
    if (c == 5125) { uint32_t u; memcpy(&u, p, 4); return u; }
    if (c == 5123) { uint16_t u; memcpy(&u, p, 2); return norm ? u / 65535.0 : u; }
    if (c == 5122) { int16_t u; memcpy(&u, p, 2); return norm ? fmax(-1, u / 32767.0) : u; }
    if (c == 5121) return norm ? p[0] / 255.0 : p[0];
    return norm ? fmax(-1, (int8_t)p[0] / 127.0) : (int8_t)p[0];
}
/* le o acessor inteiro como double; want = componentes esperados (0 = qualquer), devolvidos em *nc */
static double *gr_read(const GrIn *g, int i, int want, int *cnt, int *nc) {
    if (i < 0 || i >= g->nac) { geo_fail("accessor %d does not exist", i); return NULL; }
    const GJ *a = g->ac[i], *ty = gj_get(a, "type"); const char *T = ty && ty->s ? ty->s : ""; int c = gj_int(a, "componentType", 0), n = gj_int(a, "count", -1), z = gr_size(c), norm = gj_num(a, "normalized", 0) != 0, k = !strcmp(T, "SCALAR") ? 1 : !strcmp(T, "VEC2") ? 2 : !strcmp(T, "VEC3") ? 3 : !strcmp(T, "VEC4") ? 4 : !strcmp(T, "MAT4") ? 16 : 0;
    if (!z || !k || n < 0 || n > 200000000 || (want && k != want)) { geo_fail("accessor %d has an unexpected type or count", i); return NULL; }
    double *o = NULL; int v = gj_int(a, "bufferView", -1);
    if (v >= 0) {
        size_t len; int st; const uint8_t *p = gr_view(g, v, &len, &st); if (!p) return NULL; double off = gj_num(a, "byteOffset", 0); if (st <= 0) st = z * k;
        if (off < 0 || (n && off + (double)st * (n - 1) + z * k > (double)len)) { geo_fail("accessor %d leaves its buffer view", i); return NULL; }
        o = GEO_NEW(double, (size_t)n * (size_t)k + 1); for (int e = 0; e < n; e++) for (int q = 0; q < k; q++) { o[(size_t)e * k + q] = gr_one(p + (size_t)off + (size_t)st * e + (size_t)(q * z), c, norm); if (!geo_finite(o[(size_t)e * k + q])) { free(o); geo_fail("accessor %d has a value that is not a number", i); return NULL; } }
    } else { if (n > 20000000) { geo_fail("accessor %d has no data", i); return NULL; } o = GEO_NEW(double, (size_t)n * (size_t)k + 1); }
    const GJ *sp = gj_get(a, "sparse"); if (sp) {
        const GJ *si = gj_get(sp, "indices"), *sv = gj_get(sp, "values"); int m = gj_int(sp, "count", 0), ic = gj_int(si, "componentType", 0), iz = gr_size(ic); size_t l1, l2; int s1, s2; const uint8_t *p = gr_view(g, gj_int(si, "bufferView", -1), &l1, &s1), *q = p ? gr_view(g, gj_int(sv, "bufferView", -1), &l2, &s2) : NULL; double o1 = gj_num(si, "byteOffset", 0), o2 = gj_num(sv, "byteOffset", 0);
        if (!q || !iz || m < 0 || o1 < 0 || o2 < 0 || o1 + (double)m * iz > (double)l1 || o2 + (double)m * z * k > (double)l2) { free(o); if (q) geo_fail("accessor %d has bad sparse data", i); return NULL; }
        for (int e = 0; e < m; e++) { double id = gr_one(p + (size_t)o1 + (size_t)(e * iz), ic, 0); if (id < 0 || id >= n) continue; for (int r = 0; r < k; r++) o[(size_t)id * k + r] = gr_one(q + (size_t)o2 + (size_t)e * (size_t)(z * k) + (size_t)(r * z), c, norm); }
    }
    *cnt = n; if (nc) *nc = k;
    return o;
}
static int gr_prim(const GrIn *g, const GJ *p, GeoMesh *m, int mat) {
    const GJ *at = gj_get(p, "attributes"); int mode = gj_int(p, "mode", 4), nv, n; if (mode < 4 || mode > 6) return 1;      /* pontos e linhas ficam de fora */
    double *P = gr_read(g, gj_int(at, "POSITION", -1), 3, &nv, NULL); if (!P) return 0;
    static const char *N[6] = {"NORMAL", "TANGENT", "TEXCOORD_0", "COLOR_0", "JOINTS_0", "WEIGHTS_0"}; static const int K[6] = {3, 4, 2, 0, 4, 4}; double *A[6] = {0}; int nc[6] = {0}, ok = 1;
    for (int i = 0; i < 6 && ok; i++) if (gj_get(at, N[i])) { A[i] = gr_read(g, gj_int(at, N[i], -1), K[i], &n, &nc[i]); if (!A[i]) ok = 0; else if (n != nv) { geo_fail("%s has %d entries, POSITION has %d", N[i], n, nv); ok = 0; } }
    double *I = NULL; int ni = nv; if (ok && gj_get(p, "indices")) { I = gr_read(g, gj_int(p, "indices", -1), 1, &ni, NULL); if (!I) ok = 0; else for (int i = 0; i < ni; i++) if (I[i] < 0 || I[i] >= nv) { geo_fail("index %g is outside the %d vertices", I[i], nv); ok = 0; break; } }
    if (ok) {
        int b = m->nv; geo_attr(m, (A[0] ? GEO_NR : 0) | (A[1] ? GEO_TG : 0) | (A[2] ? GEO_UV : 0) | (A[4] && A[5] ? GEO_SKIN : 0)); if (A[3] && !m->col) { geo_attr(m, GEO_COL); for (int i = 0; i < m->nv; i++) for (int k = 0; k < 4; k++) m->col[i][k] = 1; }
        for (int i = 0; i < nv; i++) { int v = geo_vert(m, gv(P[3 * i], P[3 * i + 1], P[3 * i + 2])); if (A[3]) for (int k = 0; k < nc[3] && k < 4; k++) m->col[v][k] = (float)A[3][i * nc[3] + k]; if (A[4] && A[5]) for (int k = 0; k < 4; k++) { m->jn[v][k] = (uint16_t)A[4][4 * i + k]; m->wt[v][k] = (float)A[5][4 * i + k]; } }
#define IX(i) (I ? (int)I[i] : (i))
        int nt = mode == 4 ? ni / 3 : ni - 2; for (int i = 0; i < nt; i++) {
            int a[3]; if (mode == 4) { a[0] = IX(3 * i); a[1] = IX(3 * i + 1); a[2] = IX(3 * i + 2); } else if (mode == 5) { a[0] = IX(i); a[1] = IX(i + 1 + (i & 1)); a[2] = IX(i + 2 - (i & 1)); } else { a[0] = IX(0); a[1] = IX(i + 1); a[2] = IX(i + 2); }
            int t = geo_tri(m, b + a[0], b + a[1], b + a[2], mat); for (int k = 0; k < 3; k++) { for (int c = 0; c < 3 && A[0]; c++) m->nr[3 * t + k][c] = (float)A[0][3 * a[k] + c]; for (int c = 0; c < 4 && A[1]; c++) m->tg[3 * t + k][c] = (float)A[1][4 * a[k] + c]; for (int c = 0; c < 2 && A[2]; c++) m->uv[3 * t + k][c] = (float)A[2][2 * a[k] + c]; }
        }
#undef IX
    }
    free(P); free(I); for (int i = 0; i < 6; i++) free(A[i]);
    return ok;
}
static int gr_tex(const GJ *root, const GJ *o, const char *k, int nimg) { int t = gj_int(gj_get(o, k), "index", -1), i = 0; const GJ *a = gj_get(root, "textures"); if (t < 0 || !a) return -1; for (const GJ *x = a->c; x; x = x->next, i++) if (i == t) { int s = gj_int(x, "source", -1); return s >= 0 && s < nimg ? s : -1; } return -1; }
static char *gj_text(const GJ *j) {                 /* de volta a texto (extras) */
    GSb b = {0}; if (j->t == 'o' || j->t == 'a') { gs_f(&b, j->t == 'o' ? "{" : "["); for (const GJ *c = j->c; c; c = c->next) { if (c != j->c) gs_f(&b, ","); if (j->t == 'o') { gs_str(&b, c->k); gs_f(&b, ":"); } char *s = gj_text(c); gs_add(&b, s, strlen(s)); free(s); } gs_f(&b, j->t == 'o' ? "}" : "]"); }
    else if (j->t == 's') gs_str(&b, j->s); else if (j->t == 'n') gs_f(&b, "%.15g", j->n); else gs_f(&b, j->t == 'z' ? "null" : j->n != 0 ? "true" : "false");
    return b.p;
}
static const char *gr_name(const GJ *o) { const GJ *n = gj_get(o, "name"); return n && n->s ? n->s : ""; }
GEO_API GeoScene *geo_glb_parse(const uint8_t *d, size_t n) {
    uint32_t h[5]; if (n < 20) { geo_fail("not a GLB file (too short)"); return NULL; }
    memcpy(h, d, 20); if (h[0] != 0x46546C67 || h[1] != 2 || h[4] != 0x4E4F534A) { geo_fail("not a glTF 2.0 binary file"); return NULL; }
    if (h[2] > n || h[3] > h[2] || 20 + (size_t)h[3] > h[2]) { geo_fail("the file is truncated: the header says %u bytes, the file has %zu", h[2], n); return NULL; }
    GJ *r = gj_parse((const char *)d + 20, h[3]); if (!r) return NULL;
    GrIn g; memset(&g, 0, sizeof g); size_t at = 20 + (size_t)h[3]; at = (at + 3) & ~(size_t)3; if (at + 8 <= h[2]) { uint32_t b[2]; memcpy(b, d + at, 8); if (b[1] == 0x004E4942 && at + 8 + b[0] <= h[2]) { g.bin = d + at + 8; g.nbin = b[0]; } }
    GeoScene *s = geo_scene(); int ok = 1; const GJ *rx = gj_get(r, "extensionsRequired"); if (rx && rx->c) for (const GJ *x = rx->c; x; x = x->next) if (x->s && strcmp(x->s, "KHR_texture_transform") && strncmp(x->s, "KHR_materials_", 14)) { geo_fail("the file needs the extension %s, which is not supported: export it without compression", x->s); ok = 0; }
    g.bv = gj_index(gj_get(r, "bufferViews"), &g.nbv); g.ac = gj_index(gj_get(r, "accessors"), &g.nac); const GJ *a;
    if (ok && (a = gj_get(r, "images"))) for (const GJ *x = a->c; x && ok; x = x->next) { size_t l; int st; const GJ *mt = gj_get(x, "mimeType"); if (!gj_get(x, "bufferView")) { geo_fail("the file points to an external image"); ok = 0; break; } const uint8_t *p = gr_view(&g, gj_int(x, "bufferView", -1), &l, &st); if (!p) ok = 0; else geo_scene_image(s, p, l, mt ? mt->s : NULL); }
    if (ok && (a = gj_get(r, "materials"))) for (const GJ *x = a->c; x; x = x->next) {
        const GJ *p = gj_get(x, "pbrMetallicRoughness"); double c[4] = {1, 1, 1, 1}, e[3] = {0, 0, 0}; gj_floats(gj_get(p, "baseColorFactor"), c, 4); gj_floats(gj_get(x, "emissiveFactor"), e, 3); float f[4]; for (int i = 0; i < 4; i++) f[i] = (float)c[i];
        int id = geo_scene_mat(s, gr_name(x), f, (float)gj_num(p, "metallicFactor", 1), (float)gj_num(p, "roughnessFactor", 1)); GeoMat *m = &s->mat[id]; for (int i = 0; i < 3; i++) m->emissive[i] = (float)e[i];
        m->tex_base = gr_tex(r, p, "baseColorTexture", s->nimg); m->tex_mr = gr_tex(r, p, "metallicRoughnessTexture", s->nimg); m->tex_normal = gr_tex(r, x, "normalTexture", s->nimg); m->tex_occ = gr_tex(r, x, "occlusionTexture", s->nimg); m->tex_emis = gr_tex(r, x, "emissiveTexture", s->nimg); m->normal_scale = (float)gj_num(gj_get(x, "normalTexture"), "scale", 1);
        const GJ *am = gj_get(x, "alphaMode"); m->alpha = am && am->s ? (!strcmp(am->s, "MASK") ? 1 : !strcmp(am->s, "BLEND") ? 2 : 0) : 0; m->cutoff = (float)gj_num(x, "alphaCutoff", .5); m->double_sided = gj_num(x, "doubleSided", 0) != 0;
        { const GJ *xt = gj_get(x, "extensions"), *cc = gj_get(xt, "KHR_materials_clearcoat"); m->coat = (float)gj_num(cc, "clearcoatFactor", 0); m->coat_rough = (float)gj_num(cc, "clearcoatRoughnessFactor", 0); m->glow = (float)gj_num(gj_get(xt, "KHR_materials_emissive_strength"), "emissiveStrength", 0); if (gj_get(x, "extras")) { char *q = gj_text(gj_get(x, "extras")); if (q && strlen(q) < sizeof m->extras) snprintf(m->extras, sizeof m->extras, "%s", q); free(q); } }
    }
    int nmat = s->nmat, defmat = -1;
    if (ok && (a = gj_get(r, "meshes"))) for (const GJ *x = a->c; x && ok; x = x->next) {
        GeoMesh *m = geo_new(); const GJ *p = gj_get(x, "primitives"); geo_scene_mesh(s, m, gr_name(x));
        for (p = p ? p->c : NULL; p && ok; p = p->next) { int mt = gj_int(p, "material", -1); if (mt < 0 || mt >= nmat) { if (defmat < 0) defmat = geo_scene_mat(s, "default", NULL, 0, .8f); mt = defmat; } ok = gr_prim(&g, p, m, mt); }
        if (ok && m->nt) { geo_weld(m, 0); GeoCheck c = geo_check(m, 0); if (c.nonmanifold_edges || c.nonmanifold_verts) geo_split_nonmanifold(m); }
    }
    int nn = 0; if (ok && (a = gj_get(r, "nodes"))) {
        for (const GJ *x = a->c; x; x = x->next) {
            int id = geo_scene_node(s, gr_name(x), -1, gj_int(x, "mesh", -1)); GeoNode *o = &s->node[id]; double M[16]; if (o->mesh >= s->nmesh) o->mesh = -1;
            o->skin = gj_int(x, "skin", -1); gj_floats(gj_get(x, "translation"), o->t, 3); gj_floats(gj_get(x, "rotation"), o->q, 4); gj_floats(gj_get(x, "scale"), o->s, 3); if (gj_get(x, "extras")) o->extras = gj_text(gj_get(x, "extras"));
            if (gj_floats(gj_get(x, "matrix"), M, 16) == 16) {      /* matriz -> posicao, rotacao, escala */
                GV3 c[3]; for (int i = 0; i < 3; i++) { c[i] = gv(M[4 * i], M[4 * i + 1], M[4 * i + 2]); o->t[i] = M[12 + i]; o->s[i] = gv_len(c[i]); c[i] = gv_norm(c[i]); } if (gv_dot(c[0], gv_cross(c[1], c[2])) < 0) { o->s[0] = -o->s[0]; c[0] = gv_mul(c[0], -1); }
                double tr = c[0].x + c[1].y + c[2].z, *q = o->q; if (tr > 0) { double k = sqrt(tr + 1) * 2; q[3] = k / 4; q[0] = (c[1].z - c[2].y) / k; q[1] = (c[2].x - c[0].z) / k; q[2] = (c[0].y - c[1].x) / k; } else if (c[0].x > c[1].y && c[0].x > c[2].z) { double k = sqrt(1 + c[0].x - c[1].y - c[2].z) * 2; q[3] = (c[1].z - c[2].y) / k; q[0] = k / 4; q[1] = (c[1].x + c[0].y) / k; q[2] = (c[2].x + c[0].z) / k; } else if (c[1].y > c[2].z) { double k = sqrt(1 + c[1].y - c[0].x - c[2].z) * 2; q[3] = (c[2].x - c[0].z) / k; q[0] = (c[1].x + c[0].y) / k; q[1] = k / 4; q[2] = (c[2].y + c[1].z) / k; } else { double k = sqrt(1 + c[2].z - c[0].x - c[1].y) * 2; q[3] = (c[0].y - c[1].x) / k; q[0] = (c[2].x + c[0].z) / k; q[1] = (c[2].y + c[1].z) / k; q[2] = k / 4; }
            }
        }
        nn = s->nnode; int i = 0; for (const GJ *x = a->c; x; x = x->next, i++) { const GJ *c = gj_get(x, "children"); if (c) for (const GJ *k = c->c; k; k = k->next) { int q = k->t == 'n' && k->n >= 0 && k->n < nn ? (int)k->n : -1; if (q < 0 || q == i || s->node[q].parent >= 0) { geo_fail("node %d has a bad child", i); ok = 0; } else s->node[q].parent = i; } }
        for (i = 0; i < nn && ok; i++) { int dd = 0; for (int p = i; p >= 0 && dd <= nn; p = s->node[p].parent) dd++; if (dd > nn) { geo_fail("the nodes form a loop"); ok = 0; } }
    }
    if (ok && (a = gj_get(r, "skins"))) for (const GJ *x = a->c; x && ok; x = x->next) { const GJ *jt = gj_get(x, "joints"); int c = 0, q, *J = GEO_NEW(int, (jt ? jt->cnt : 0) + 1); if (jt) for (const GJ *k = jt->c; k; k = k->next) { J[c] = k->n >= 0 && k->n < nn ? (int)k->n : -1; if (J[c++] < 0) { geo_fail("a skin uses a joint that does not exist"); ok = 0; } } float (*B)[16] = NULL; if (ok && gj_get(x, "inverseBindMatrices")) { double *v = gr_read(&g, gj_int(x, "inverseBindMatrices", -1), 16, &q, NULL); if (!v || q < c) { if (v) geo_fail("a skin has fewer matrices than joints"); ok = 0; } else { B = (float (*)[16])geo_zalloc(64 * (size_t)c); for (int i = 0; i < 16 * c; i++) ((float *)B)[i] = (float)v[i]; } free(v); } if (ok) geo_scene_skin(s, gr_name(x), J, (const float (*)[16])B, c); free(J); free(B); }
    for (int i = 0; i < s->nnode; i++) if (s->node[i].skin >= s->nskin) s->node[i].skin = -1;
    if (ok && (a = gj_get(r, "animations"))) for (const GJ *x = a->c; x && ok; x = x->next) {
        int id = geo_scene_anim(s, gr_name(x)), ns; const GJ **sm = gj_index(gj_get(x, "samplers"), &ns), *c = gj_get(x, "channels");
        for (c = c ? c->c : NULL; c && ok; c = c->next) {
            const GJ *tg = gj_get(c, "target"), *pt = gj_get(tg, "path"); int k = gj_int(c, "sampler", -1), nd = gj_int(tg, "node", -1), path = pt && pt->s ? (!strcmp(pt->s, "translation") ? 0 : !strcmp(pt->s, "rotation") ? 1 : !strcmp(pt->s, "scale") ? 2 : -1) : -1; if (path < 0 || nd < 0 || nd >= nn || k < 0 || k >= ns) continue;
            int nk, no, dm = path == 1 ? 4 : 3; double *t = gr_read(&g, gj_int(sm[k], "input", -1), 1, &nk, NULL), *v = t ? gr_read(&g, gj_int(sm[k], "output", -1), dm, &no, NULL) : NULL; const GJ *ip = gj_get(sm[k], "interpolation"); int cub = ip && ip->s && !strcmp(ip->s, "CUBICSPLINE");
            if (!v || nk < 1 || no < nk * (cub ? 3 : 1)) { if (v) geo_fail("an animation has fewer values than keys"); ok = 0; } else { float *T = GEO_NEW(float, nk), *V = GEO_NEW(float, nk * dm); for (int i = 0; i < nk; i++) { T[i] = (float)t[i]; for (int e = 0; e < dm; e++) V[i * dm + e] = (float)v[(cub ? 3 * i + 1 : i) * dm + e]; } geo_anim_chan(s, id, nd, path, ip && ip->s && !strcmp(ip->s, "STEP"), T, V, nk); free(T); free(V); }
            free(t); free(v);
        }
        free(sm);
    }
    free(g.bv); free(g.ac); gj_free(r); if (!ok) { geo_scene_free(s); return NULL; }
    return s;
}
GEO_API GeoScene *geo_glb_load(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) { geo_fail("cannot open %s", path); return NULL; }
    GSb b = {0}; char *t = (char *)geo_realloc(NULL, 1 << 16); size_t n; while ((n = fread(t, 1, 1 << 16, f)) > 0) gs_add(&b, t, n);
    fclose(f); free(t); GeoScene *s = b.p ? geo_glb_parse((uint8_t *)b.p, b.n) : NULL; if (!b.p) geo_fail("%s is empty", path);
    free(b.p); return s;
}
GEO_API GeoMesh *geo_flatten(const GeoScene *s) {
    GeoMesh *m = geo_new(); for (int i = 0; i < s->nnode; i++) if (s->node[i].mesh >= 0) {
        GeoXf x = geo_xf_id(); if (s->node[i].skin < 0) for (int p = i; p >= 0; p = s->node[p].parent) { const GeoNode *n = &s->node[p]; x = geo_xf_mul(geo_xf_trs(gv(n->t[0], n->t[1], n->t[2]), n->q, gv(n->s[0], n->s[1], n->s[2])), x); }
        geo_append(m, s->mesh[s->node[i].mesh], &x);
    }
    return m;
}
