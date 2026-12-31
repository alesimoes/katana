/* ---------- studio/phys/make.c: pecas que a fisica faz para a espinha (contrato em studio/api.h) ----------
 * O modelo descreve ("shatter", material, quantos pedacos); a simulacao roda aqui e o GLB sai com um no por pedaco e a animacao gravada.
 * No instante zero a peca esta inteira e parada: serve tambem como modelo sem animacao. */
typedef struct { char *p; size_t n, c; } GpBuf;
static void gp_bytes(GpBuf *b, const void *p, size_t n) { if (b->n + n + 1 > b->c) { b->c = (b->n + n) * 3 / 2 + 256; b->p = gp_grow(b->p, b->c); } if (n) memcpy(b->p + b->n, p, n); b->n += n; b->p[b->n] = 0; }
#define gp_text(b, ...) do { char t_[400]; const int n_ = snprintf(t_, sizeof t_, __VA_ARGS__); gp_bytes((b), t_, n_ < (int)sizeof t_ ? (size_t)n_ : sizeof t_ - 1); } while (0)

/* ---- leitura do pedido ---- */
static const char *gp_js_ws(const char *p) { while (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r') p++; return p; }
static const char *gp_js_skip(const char *p) {      /* fim do valor; NULL se nao fecha */
    p = gp_js_ws(p); if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; return *p ? p + 1 : NULL; }
    if (*p == '{' || *p == '[') { int d = 0; for (; *p; p++) { if (*p == '"') { p = gp_js_skip(p); if (!p) return NULL; p--; } else if (*p == '{' || *p == '[') d++; else if (*p == '}' || *p == ']') { if (!--d) return p + 1; } } return NULL; }
    const char *s = p; while (*p && !strchr(",]} \n\t\r", *p)) p++; return p > s ? p : NULL;
}
#include "studio/asked.c"
static const char *gp_js_get(const char *o, const char *key) {      /* valor de uma chave do objeto de fora */
    if (!o) return NULL;
    o = gp_js_ws(o); if (*o != '{') return NULL;
    const size_t n = strlen(key); for (o = gp_js_ws(o + 1); *o == '"';) { const char *e = gp_js_skip(o); if (!e) return NULL; const int hit = (size_t)(e - o) == n + 2 && !memcmp(o + 1, key, n); o = gp_js_ws(e); if (*o != ':') return NULL; o = gp_js_ws(o + 1); if (hit) { asked_got(key); return o; } o = gp_js_skip(o); if (!o) return NULL; o = gp_js_ws(o); if (*o == ',') o = gp_js_ws(o + 1); }
    return NULL;
}
typedef struct { const StAsk *a; StGot *g; int bad; } GpAsk;
static void gp_fail(GpAsk *a, const char *err, const char *next) { if (a->bad) return; a->bad = 1; snprintf(a->g->error, sizeof a->g->error, "%s", err); snprintf(a->g->next, sizeof a->g->next, "%s", next); }
static double gp_want(GpAsk *a, const char *key, double def, double lo, double hi) {
    const char *p = gp_js_get(a->a->spec, key); if (!p || !strncmp(p, "null", 4)) return def;
    char *e = NULL; const double v = strtod(*p == '"' ? p + 1 : p, &e); char m[160], n[160];
    if (e == p + (*p == '"') || !(v >= lo && v <= hi)) { snprintf(m, sizeof m, "%s must be a number from %g to %g", key, lo, hi); snprintf(n, sizeof n, "set \"%s\": %g", key, def); gp_fail(a, m, n); return def; } return v;
}
static int gp_pick(GpAsk *a, const char *key, const char *const *opt, int def) {
    const char *p = gp_js_get(a->a->spec, key); if (!p || !strncmp(p, "null", 4)) return def;
    const char *e = *p == '"' ? gp_js_skip(p) : NULL; if (e) for (int i = 0; opt[i]; i++) if (strlen(opt[i]) == (size_t)(e - p - 2) && !memcmp(opt[i], p + 1, (size_t)(e - p - 2))) return i;
    char m[240], n[160]; int k = snprintf(m, sizeof m, "%s must be one of", key); for (int i = 0; opt[i] && k < 200; i++) k += snprintf(m + k, sizeof m - (size_t)k, "%s %s", i ? "," : "", opt[i]); snprintf(n, sizeof n, "set \"%s\": \"%s\"", key, opt[def]); gp_fail(a, m, n); return def;
}
static GpV gp_want3(GpAsk *a, const char *key, GpV def, double lim) {
    const char *p = gp_js_get(a->a->spec, key); if (!p || !strncmp(p, "null", 4)) return def;
    double v[3]; int k = 0; if (*p == '[') { p = gp_js_ws(p + 1); for (; k < 3; k++) { char *e; v[k] = strtod(p, &e); if (e == p || !(fabs(v[k]) <= lim)) break; p = gp_js_ws(e); if (*p == ',') p = gp_js_ws(p + 1); } if (k == 3 && *p != ']') k = 0; }
    if (k == 3) return gp_v(v[0], v[1], v[2]);
    char m[160], n[160]; snprintf(m, sizeof m, "%s must be three numbers from %g to %g", key, -lim, lim); snprintf(n, sizeof n, "set \"%s\": [%g, %g, %g]", key, def.x, def.y, def.z); gp_fail(a, m, n); return def;
}
static int gp_color(GpAsk *a, int def) {
    const char *p = gp_js_get(a->a->spec, "color"); if (!p || !strncmp(p, "null", 4)) return def; int v = 0, k = 0; if (p[0] == '"' && p[1] == '#') for (; k < 6; k++) { const char c = p[2 + k]; const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d < 0) break; v = v * 16 + d; }
    if (k == 6 && p[8] == '"') return v; char n[80]; snprintf(n, sizeof n, "set \"color\": \"#%06x\"", def); gp_fail(a, "color must be like \"#66ccff\"", n); return def;
}

/* ---- GLB com nos animados ---- */
typedef struct { int mesh; char name[24]; GpV scale; float *t, *q, *s; } GpNode;      /* trilhas: 3, 4 e 3 numeros por quadro; NULL = parada */
typedef struct { GpBuf bin, view, acc, mesh, mat; int nview, nacc, nmesh, nmat; long tris; GpNode *n; int nn, cn; } GpGlb;
static int gp_glb_acc(GpGlb *g, const void *p, int count, int comp, const char *type, int elem, int target, const char *extra) {
    while (g->bin.n & 3) gp_bytes(&g->bin, "", 1);
    gp_text(&g->view, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu", g->nview ? "," : "", g->bin.n, (size_t)count * (size_t)elem); if (target) gp_text(&g->view, ",\"target\":%d", target); gp_text(&g->view, "}"); gp_bytes(&g->bin, p, (size_t)count * (size_t)elem);
    gp_text(&g->acc, "%s{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"%s}", g->nacc ? "," : "", g->nview, comp, count, type, extra ? extra : ""); g->nview++; return g->nacc++;
}
static int gp_glb_mat(GpGlb *g, const char *name, int rgb, double rough, double alpha, double glow) {
    double c[3]; for (int i = 0; i < 3; i++) { const double s = ((rgb >> (16 - 8 * i)) & 255) / 255.0; c[i] = s <= 0.04045 ? s / 12.92 : gp_pow((s + 0.055) / 1.055, 2.4); }
    gp_text(&g->mat, "%s{\"name\":\"%s\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.6g,%.6g,%.6g,%.6g],\"metallicFactor\":0,\"roughnessFactor\":%.4g}", g->nmat ? "," : "", name, c[0], c[1], c[2], alpha, rough); if (alpha < 1) gp_text(&g->mat, ",\"alphaMode\":\"BLEND\""); if (glow > 0) gp_text(&g->mat, ",\"emissiveFactor\":[%.6g,%.6g,%.6g]", c[0] * glow, c[1] * glow, c[2] * glow); gp_text(&g->mat, "}"); return g->nmat++;
}
typedef struct { float *p, *n; uint32_t *t; int nv, cv, nt, ct; } GpTris;
static int gp_tv(GpTris *m, GpV p, GpV n) { if (m->nv + 1 > m->cv) { m->cv = m->cv * 2 + 64; m->p = gp_grow(m->p, 12 * (size_t)m->cv); m->n = gp_grow(m->n, 12 * (size_t)m->cv); } float *a = m->p + 3 * m->nv, *b = m->n + 3 * m->nv; a[0] = (float)p.x; a[1] = (float)p.y; a[2] = (float)p.z; b[0] = (float)n.x; b[1] = (float)n.y; b[2] = (float)n.z; return m->nv++; }
static void gp_tt(GpTris *m, int a, int b, int c) { if (m->nt + 1 > m->ct) { m->ct = m->ct * 2 + 64; m->t = gp_grow(m->t, 12 * (size_t)m->ct); } uint32_t *t = m->t + 3 * m->nt++; t[0] = (uint32_t)a; t[1] = (uint32_t)b; t[2] = (uint32_t)c; }
static void gp_mesh_hull(GpTris *m, const GpHull *h, GpX at, int side) {      /* side 0: faces de fora; 1: de dentro da quebra; 2: todas */
    for (int f = 0; f < h->nf; f++) { if (side != 2 && (h->tag[f] >= 0) != side) continue; const GpV n = gp_rot(at.q, h->fn[f]); int id[GP_CLIP], k = 0; const double eps = 1e-5 * gp_len(gp_sub(h->hi, h->lo)); GpV last = {1e300, 0, 0}, first = {0, 0, 0};
        for (int i = h->fs[f]; i < h->fs[f + 1] && k < GP_CLIP; i++) { const GpV p = gp_xp(at, h->v[h->fi[i]]); if (k && (gp_len(gp_sub(p, last)) < eps || (i + 1 == h->fs[f + 1] && gp_len(gp_sub(p, first)) < eps))) continue; if (!k) first = p; last = p; id[k++] = gp_tv(m, p, n); }
        for (int i = 1; i + 1 < k; i++) { const float *a = m->p + 3 * id[0], *b = m->p + 3 * id[i], *c = m->p + 3 * id[i + 1]; const GpV u = gp_v(b[0] - a[0], b[1] - a[1], b[2] - a[2]), v = gp_v(c[0] - a[0], c[1] - a[1], c[2] - a[2]); if (gp_dot(gp_cross(u, v), n) > eps * eps) gp_tt(m, id[0], id[i], id[i + 1]); } }
}
static void gp_mesh_round(GpTris *m, double r, double hh, GpX at, int seg) {      /* esfera ou capsula lisa; seg lados */
    const int ring = seg / 2 + (seg & 1); int prev = 0;
    const int rows = 2 * ring + (hh > 0 ? 1 : 0), top = gp_tv(m, gp_xp(at, gp_v(0, hh + r, 0)), gp_rot(at.q, gp_v(0, 1, 0)));
    for (int k = 1; k < rows; k++) { const int low = hh > 0 ? k > ring : 0, q = low ? k - 1 : k; double s, c; gp_sincos(GP_PI * q / (2 * ring), &s, &c); const int base = m->nv; for (int i = 0; i < seg; i++) { double a, b; gp_sincos(2 * GP_PI * i / seg, &a, &b); const GpV n = gp_v(s * b, c, s * a); gp_tv(m, gp_xp(at, gp_v(r * n.x, r * n.y + (hh > 0 ? (low ? -hh : hh) : 0), r * n.z)), gp_rot(at.q, n)); }
        for (int i = 0; i < seg; i++) { const int j = (i + 1) % seg; if (k == 1) gp_tt(m, top, base + j, base + i); else { gp_tt(m, prev + i, prev + j, base + i); gp_tt(m, prev + j, base + j, base + i); } } prev = base; }
    const int bot = gp_tv(m, gp_xp(at, gp_v(0, -hh - r, 0)), gp_rot(at.q, gp_v(0, -1, 0))); for (int i = 0; i < seg; i++) gp_tt(m, prev + i, prev + (i + 1) % seg, bot);
}
static int gp_glb_mesh(GpGlb *g, const char *name, GpTris *m, const int *mat, int n) {      /* uma malha com ate n partes; solta as listas */
    int k = 0; for (int i = 0; i < n; i++) k += m[i].nt > 0; if (k) gp_text(&g->mesh, "%s{\"name\":\"%s\",\"primitives\":[", g->nmesh ? "," : "", name); int first = 1;
    for (int i = 0; i < n; i++) { if (m[i].nt) { float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; for (int v = 0; v < m[i].nv; v++) for (int c = 0; c < 3; c++) { const float x = m[i].p[3 * v + c]; if (x < lo[c]) lo[c] = x; if (x > hi[c]) hi[c] = x; } char e[200]; snprintf(e, sizeof e, ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
            const int p = gp_glb_acc(g, m[i].p, m[i].nv, 5126, "VEC3", 12, 34962, e), q = gp_glb_acc(g, m[i].n, m[i].nv, 5126, "VEC3", 12, 34962, NULL), t = gp_glb_acc(g, m[i].t, m[i].nt * 3, 5125, "SCALAR", 4, 34963, NULL); gp_text(&g->mesh, "%s{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d},\"indices\":%d,\"material\":%d}", first ? "" : ",", p, q, t, mat[i]); first = 0; }
        free(m[i].p); free(m[i].n); free(m[i].t); memset(&m[i], 0, sizeof m[i]); }
    if (k) gp_text(&g->mesh, "]}"); return k ? g->nmesh++ : -1;
}
static long gp_tris_of(const GpTris *m, int n) { long t = 0; for (int i = 0; i < n; i++) t += m[i].nt; return t; }
static GpNode *gp_glb_node(GpGlb *g, const char *name, int mesh, int frames, int scaled) { GP_ROOM(g->n, g->nn, g->cn, 1); GpNode *n = &g->n[g->nn++]; memset(n, 0, sizeof *n); snprintf(n->name, sizeof n->name, "%s", name); n->mesh = mesh; n->scale = gp_v(1, 1, 1); n->t = gp_zero(12 * (size_t)frames); n->q = gp_zero(16 * (size_t)frames); if (scaled) n->s = gp_zero(12 * (size_t)frames); return n; }
static void gp_key(GpNode *n, int f, GpX x) {
    n->t[3 * f] = (float)x.p.x; n->t[3 * f + 1] = (float)x.p.y; n->t[3 * f + 2] = (float)x.p.z; double s = 1; if (f) { const float *o = n->q + 4 * (f - 1); if (o[0] * x.q.x + o[1] * x.q.y + o[2] * x.q.z + o[3] * x.q.w < 0) s = -1; }      /* mesmo lado da esfera: a interpolacao vai pelo caminho curto */
    n->q[4 * f] = (float)(s * x.q.x); n->q[4 * f + 1] = (float)(s * x.q.y); n->q[4 * f + 2] = (float)(s * x.q.z); n->q[4 * f + 3] = (float)(s * x.q.w);
}
static int gp_glb_save(GpGlb *g, const char *path, const char *id, const char *anim, int frames, double fps, GpV size, double mass, const char *shape) {
    float *tm = gp_grow(NULL, 4 * (size_t)frames); for (int i = 0; i < frames; i++) tm[i] = (float)(i / fps);
    char e[80]; snprintf(e, sizeof e, ",\"min\":[0],\"max\":[%.9g]", tm[frames - 1]); const int time = gp_glb_acc(g, tm, frames, 5126, "SCALAR", 4, 0, e); GpBuf ch = {0}, sm = {0}, nd = {0}, j = {0}; int ns = 0;
    for (int i = 0; i < g->nn; i++) { GpNode *n = &g->n[i]; gp_text(&nd, ",{\"name\":\"%s\",\"mesh\":%d,\"translation\":[%.9g,%.9g,%.9g],\"rotation\":[%.9g,%.9g,%.9g,%.9g]", n->name, n->mesh, n->t[0], n->t[1], n->t[2], n->q[0], n->q[1], n->q[2], n->q[3]); if (n->s) gp_text(&nd, ",\"scale\":[%.9g,%.9g,%.9g]", n->s[0], n->s[1], n->s[2]); gp_text(&nd, "}");
        const float *tr[3] = {n->t, n->q, n->s}; static const char *const pn[3] = {"translation", "rotation", "scale"}; for (int c = 0; c < 3; c++) { const int w = c == 1 ? 4 : 3; if (!tr[c]) continue; int moves = 0; for (int f = w; f < frames * w && !moves; f++) moves = tr[c][f] != tr[c][f % w]; if (!moves) continue; const int a = gp_glb_acc(g, tr[c], frames, 5126, w == 4 ? "VEC4" : "VEC3", 4 * w, 0, NULL); gp_text(&sm, "%s{\"input\":%d,\"output\":%d,\"interpolation\":\"LINEAR\"}", ns ? "," : "", time, a); gp_text(&ch, "%s{\"sampler\":%d,\"target\":{\"node\":%d,\"path\":\"%s\"}}", ns ? "," : "", ns, i + 1, pn[c]); ns++; } }
    gp_text(&j, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana studio\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"name\":\"%s\",\"children\":[", id); for (int i = 0; i < g->nn; i++) gp_text(&j, "%s%d", i ? "," : "", i + 1);
    gp_text(&j, "],\"extras\":{\"collision\":{\"shape\":\"%s\",\"size\":[%.6g,%.6g,%.6g],\"mass\":%.6g}}}", shape, size.x, size.y, size.z, mass); gp_bytes(&j, nd.p, nd.n); gp_text(&j, "],\"meshes\":["); gp_bytes(&j, g->mesh.p, g->mesh.n); gp_text(&j, "],\"materials\":["); gp_bytes(&j, g->mat.p, g->mat.n);
    if (ns) { gp_text(&j, "],\"animations\":[{\"name\":\"%s\",\"channels\":[", anim); gp_bytes(&j, ch.p, ch.n); gp_text(&j, "],\"samplers\":["); gp_bytes(&j, sm.p, sm.n); gp_text(&j, "]}"); }
    gp_text(&j, "],\"accessors\":["); gp_bytes(&j, g->acc.p, g->acc.n); gp_text(&j, "],\"bufferViews\":["); gp_bytes(&j, g->view.p, g->view.n); while (g->bin.n & 3) gp_bytes(&g->bin, "", 1); gp_text(&j, "],\"buffers\":[{\"byteLength\":%zu}]}", g->bin.n); while (j.n & 3) gp_bytes(&j, " ", 1);
    const uint32_t hd[5] = {0x46546C67u, 2, (uint32_t)(28 + j.n + g->bin.n), (uint32_t)j.n, 0x4E4F534Au}, bh[2] = {(uint32_t)g->bin.n, 0x004E4942u}; FILE *f = fopen(path, "wb"); int ok = f != NULL;
    if (f) { ok = fwrite(hd, 1, 20, f) == 20 && fwrite(j.p, 1, j.n, f) == j.n && fwrite(bh, 1, 8, f) == 8 && fwrite(g->bin.p, 1, g->bin.n, f) == g->bin.n; ok = !fclose(f) && ok; } free(tm); free(ch.p); free(sm.p); free(nd.p); free(j.p); return ok;
}
static void gp_glb_free(GpGlb *g) { for (int i = 0; i < g->nn; i++) { free(g->n[i].t); free(g->n[i].q); free(g->n[i].s); } free(g->n); free(g->bin.p); free(g->view.p); free(g->acc.p); free(g->mesh.p); free(g->mat.p); }

#define GP_FPS 30
#define GP_SUBSTEP 4                /* passos de 1/120 s por quadro gravado */
static GpV gp_ask_size(const StAsk *a, GpV def) { double s = 0; int n = 0; const double d[3] = {def.x, def.y, def.z}; for (int i = 0; i < 3; i++) if (a->size[i] > 0) { s += a->size[i] / d[i]; n++; } s = n ? s / n : 1; return gp_v(a->size[0] > 0 ? a->size[0] : d[0] * s, a->size[1] > 0 ? a->size[1] : d[1] * s, a->size[2] > 0 ? a->size[2] : d[2] * s); }
static int gp_budget(GpAsk *a, long tris, const char *key, int now) { if (a->a->max_tris <= 0 || tris <= a->a->max_tris) return 1; char m[160], n[120]; snprintf(m, sizeof m, "%ld triangles do not fit in the limit of %ld", tris, a->a->max_tris); if (key) snprintf(n, sizeof n, "set \"%s\": %d", key, (int)gp_max(2, floor(0.8 * now * (double)a->a->max_tris / (double)tris))); else snprintf(n, sizeof n, "allow at least %ld triangles for this part", tris); gp_fail(a, m, n); return 0; }
static const char *const gp_stuff_names[] = {"glass", "stone", "concrete", "brick", "wood", "ice", "clay", NULL};
/* roda o mundo e grava um no por forma viva */
static void gp_bake(GpWorld *w, GpGlb *g, const int *shape, int n, int first, int frames) {
    for (int f = 0; f < frames; f++) { for (int i = 0; i < n; i++) { const GpShape *s = &w->s[shape[i]]; gp_key(&g->n[first + i], f, gp_xmul(w->b[s->body].x, s->at)); } if (f + 1 < frames) for (int k = 0; k < GP_SUBSTEP; k++) gp_step(w, 1.0 / GP_FPS / GP_SUBSTEP); }
}
static int gp_make_shatter(GpAsk *a, GpGlb *g, char *note, size_t cap, GpV *size, double *mass, int frames) {
    static const char *const shapes[] = {"box", "cylinder", "cone", NULL}; const int sh = gp_pick(a, "shape", shapes, 0), mt = gp_pick(a, "material", gp_stuff_names, 1), n = (int)gp_want(a, "pieces", 14, 2, 80); const double force = gp_want(a, "force", 2, 0, 30); const GpV hit = gp_want3(a, "hit", gp_v(0, 0.2, 1), 1); GpStuff st = gp_stuffs[mt].s; st.rgb = gp_color(a, st.rgb); if (a->bad) return 0;
    const GpV s = *size = gp_ask_size(a->a, gp_v(1, 1, 1)); GpPoly p; if (sh == 0) p = gp_poly_box(gp_v(-s.x / 2, 0, -s.z / 2), gp_v(s.x / 2, s.y, s.z / 2)); else { p = gp_poly_prism(16, 0.5, sh == 2 ? 0.02 : 0.5, 1); for (int i = 0; i < p.nv; i++) p.v[i] = gp_v(p.v[i].x * s.x, (p.v[i].y + 0.5) * s.y, p.v[i].z * s.z); }
    GpWorld *w = gp_world(); gp_plane(w, gp_v(0, 0, 0), gp_v(0, 1, 0))->friction = 0.8; const GpV hp = gp_v(hit.x * s.x / 2, (hit.y + 1) * s.y / 2, hit.z * s.z / 2); int id; const GpX at = {{0, 0, 0}, {0, 0, 0, 1}}; GpFract *f = gp_fract(w, &p, at, st, gp_stuffs[mt].rough, gp_stuffs[mt].cut, hp, n, NULL, a->a->seed + 1, &id); *mass = w->b[id].m;
    const int out = gp_glb_mat(g, "outside", st.rgb, gp_stuffs[mt].rough, mt == 0 ? 0.45 : 1, 0), in = gp_glb_mat(g, "broken", ((st.rgb >> 1) & 0x7F7F7F) + ((st.rgb >> 2) & 0x3F3F3F), 0.95, mt == 0 ? 0.6 : 1, 0), mats[2] = {out, in}; int *sp = gp_grow(NULL, sizeof(int) * (size_t)(f->nc + 1)), k = 0;
    for (int i = 0; i < f->nc; i++) { const GpShape *q = &w->s[f->c[i].shape]; GpTris m[2]; memset(m, 0, sizeof m); GpX z = {gp_neg(q->hull->mid), {0, 0, 0, 1}}; gp_mesh_hull(&m[0], q->hull, z, 0); gp_mesh_hull(&m[1], q->hull, z, 1); g->tris += gp_tris_of(m, 2); char nm[24]; snprintf(nm, sizeof nm, "piece%d", i + 1); const int me = gp_glb_mesh(g, nm, m, mats, 2); if (me < 0) continue; gp_glb_node(g, nm, me, frames, 0); sp[k++] = f->c[i].shape; }
    const int ok = gp_budget(a, g->tris, "pieces", n); if (ok) {
        /* o no fica no centro do pedaco: a malha foi deslocada, a forma do mundo nao */
        for (int fr = 0; fr < frames; fr++) { for (int i = 0; i < k; i++) { const GpShape *q = &w->s[sp[i]]; GpX x = gp_xmul(w->b[q->body].x, q->at); x.p = gp_xp(x, q->hull->mid); gp_key(&g->n[i], fr, x); }
            if (!fr) { f->spill = 0.5 * *mass * force * force * 0.2; gp_fract_strike(w, f, hp, 1e9); const GpV push = gp_mul(gp_norm(gp_sub(gp_v(0, s.y / 2, 0), hp)), force); for (int b = 1; b < w->nb; b++) if (w->b[b].type == GP_DYN) { const GpV d = gp_sub(w->b[b].x.p, hp); w->b[b].v = gp_mad(w->b[b].v, push, gp_exp(-gp_dot(d, d) / (0.3 * gp_dot(s, s)))); } }
            for (int q = 0; q < GP_SUBSTEP; q++) gp_step(w, 1.0 / GP_FPS / GP_SUBSTEP); }
        snprintf(note, cap, "%s %s, %.3g kg, breaks into %d pieces", gp_stuff_names[mt], shapes[sh], *mass, k); }
    free(sp); gp_fract_free(f); gp_world_free(w); return ok;
}
static int gp_make_collapse(GpAsk *a, GpGlb *g, char *note, size_t cap, GpV *size, double *mass, int frames) {
    const int mt = gp_pick(a, "material", gp_stuff_names, 3), rows = (int)gp_want(a, "rows", 6, 1, 14), cols = (int)gp_want(a, "columns", 4, 1, 12); const double force = gp_want(a, "force", 6, 0, 40); const int rgb = gp_color(a, gp_stuffs[mt].s.rgb); if (a->bad) return 0;
    const GpV s = *size = gp_ask_size(a->a, gp_v(2, 1.5, 0.4)), u = gp_v(s.x / cols, s.y / rows, s.z); GpWorld *w = gp_world(); gp_plane(w, gp_v(0, 0, 0), gp_v(0, 1, 0)); int *sp = gp_grow(NULL, sizeof(int) * (size_t)(rows * (cols + 1))), k = 0; const int m = gp_glb_mat(g, "block", rgb, gp_stuffs[mt].rough, 1, 0); int mesh[2]; const GpX zero = {{0, 0, 0}, {0, 0, 0, 1}};
    for (int h = 0; h < 2; h++) { const GpV e = gp_v(u.x * (h ? 0.5 : 1) * 0.49, u.y * 0.5, u.z * 0.5); GpPoly p = gp_poly_box(gp_neg(e), e); GpHull *q = gp_hull_make(&p); GpTris t; memset(&t, 0, sizeof t); gp_mesh_hull(&t, q, zero, 2); mesh[h] = gp_glb_mesh(g, h ? "half" : "block", &t, &m, 1); gp_hull_free(q); gp_poly_free(&p); }
    for (int r = 0; r < rows; r++) { const int odd = r & 1 && cols > 1; for (int c = 0; c < cols + odd; c++) { const int half = odd && (c == 0 || c == cols); const double x = odd ? (c == 0 ? 0.25 : c == cols ? cols - 0.25 : c) : c + 0.5; const GpV p = gp_v(-s.x / 2 + x * u.x, (r + 0.5) * u.y, 0); const int id = gp_body(w, GP_DYN, p, gp_q1()); gp_box(w, id, zero, gp_v(u.x * (half ? 0.5 : 1) * 0.98, u.y, u.z), gp_stuffs[mt].s.density); w->s[w->ns - 1].friction = 0.6; gp_ready(w, id, 0); *mass += w->b[id].m; sp[k++] = w->ns - 1; char nm[24]; snprintf(nm, sizeof nm, "block%d", k); gp_glb_node(g, nm, mesh[half], frames, 0); g->tris += 12; } }
    const int ok = gp_budget(a, g->tris, "rows", rows); if (ok) { const int id = gp_body(w, GP_DYN, gp_v(0, s.y * 0.6, s.z * 0.5 + 0.12 * s.y + 0.02), gp_q1()); gp_ball(w, id, gp_v(0, 0, 0), 0.12 * s.y, 1000); gp_ready(w, id, *mass * 0.15); w->b[id].v = gp_v(0, 0, -force); if (!(force > 0)) gp_remove(w, id); gp_bake(w, g, sp, k, 0, frames); int fell = 0; for (int i = 0; i < k; i++) { const float *t = g->n[i].t; const double dx = t[3 * (frames - 1)] - t[0], dy = t[3 * (frames - 1) + 1] - t[1], dz = t[3 * (frames - 1) + 2] - t[2]; fell += sqrt(dx * dx + dy * dy + dz * dz) > 0.5 * u.y; }
        snprintf(note, cap, "wall of %d blocks, %.3g kg, hit by a ball at %.3g m/s: %d blocks moved", k, *mass, force, fell); }
    free(sp); gp_world_free(w); return ok;
}
static int gp_make_ragdoll(GpAsk *a, GpGlb *g, char *note, size_t cap, GpV *size, double *mass, int frames) {
    static const char *const who[] = {"man", "woman", "dog", "horse", "cat", NULL}; const int k = gp_pick(a, "body", who, 0); static const double hh[5] = {1.75, 1.62, 0.6, 1.6, 0.25}, len[5] = {0, 0, 0.7, 1.7, 0.32}, kg[5] = {75, 62, 28, 480, 4.2};
    const double H = a->a->size[1] > 0 ? a->a->size[1] : hh[k], r = H / hh[k], M = gp_want(a, "mass", kg[k] * r * r * r, 0.01, 1e5), tone = gp_want(a, "stiffness", 0.15, 0, 5); const GpV push = gp_want3(a, "push", gp_v(0, 0, -1.2), 50); const int rgb = gp_color(a, 0xC8A48A); if (a->bad) return 0;
    GpBone b[40]; const int n = k < 2 ? GP_HUMAN : GP_QUAD; if (k < 2) gp_human(b, H, M, k); else gp_quadruped(b, len[k] * r, H, M);
    GpWorld *w = gp_world(); gp_plane(w, gp_v(0, 0, 0), gp_v(0, 1, 0)); GpRag rag; const GpX at = {{0, 0, 0}, {0, 0, 0, 1}}; gp_ragdoll(w, b, n, at, 1, &rag); gp_ragdoll_tone(w, &rag, 1.5, tone); const int m = gp_glb_mat(g, "body", rgb, 0.7, 1, 0); int sp[40]; GpV lo = gp_v(1e9, 1e9, 1e9), hi = gp_v(-1e9, -1e9, -1e9);
    for (int i = 0; i < n; i++) { for (int s = 0; s < w->ns; s++) if (w->s[s].body == rag.body[i]) sp[i] = s; const GpShape *s = &w->s[sp[i]]; GpV l, h; gp_box_of(s, gp_xmul(w->b[s->body].x, s->at), &l, &h); lo = gp_vmin(lo, l); hi = gp_vmax(hi, h); GpTris t; memset(&t, 0, sizeof t); gp_mesh_round(&t, s->r, s->hh, at, 10); g->tris += t.nt; const int me = gp_glb_mesh(g, b[i].name, &t, &m, 1); gp_glb_node(g, b[i].name, me, frames, 0); w->b[rag.body[i]].v = gp_mul(push, gp_clamp(w->b[rag.body[i]].x.p.y / H, 0, 1)); }
    const int ok = gp_budget(a, g->tris, NULL, 0); if (ok) { for (int f = 0; f < frames; f++) { GpX x[40]; gp_ragdoll_pose(w, &rag, x); for (int i = 0; i < n; i++) gp_key(&g->n[i], f, gp_xmul(x[i], w->s[sp[i]].at)); for (int q = 0; q < GP_SUBSTEP && f + 1 < frames; q++) gp_step(w, 1.0 / GP_FPS / GP_SUBSTEP); }
        *size = gp_v(hi.x - lo.x, hi.y, hi.z - lo.z); *mass = M; double top = 0; for (int i = 0; i < n; i++) top = gp_max(top, w->b[rag.body[i]].x.p.y); snprintf(note, cap, "%s of %.3g m and %.3g kg falls: %d bones, highest one ends at %.2f m", who[k], H, M, n, top); }
    gp_world_free(w); return ok;
}
typedef struct { GpCar *c; double amp, t, T; double z[4]; } GpBump;
static void gp_bump(GpWorld *w, void *ctx, double dt) { GpBump *b = ctx; (void)w; b->t += dt; for (int i = 0; i < b->c->nw; i++) if (b->c->w[i].ground) { const double ph = 2 * GP_PI * (b->t / b->T - (i < 2 ? 0 : 0.37)); b->c->w[i].top += b->amp * (gp_sin(ph + (i & 1)) + 0.5 * gp_sin(2 * ph + 1 + 2 * (i & 1))); } }
static int gp_make_car(GpAsk *a, GpGlb *g, char *note, size_t cap, GpV *size, double *mass, int *frames) {
    const double M = gp_want(a, "mass", 1300, 20, 40000), speed = gp_want(a, "speed", 12, 1, 80), bump = gp_want(a, "bumps", 0.012, 0, 0.1); const int rgb = gp_color(a, 0xB3261E); if (a->bad) return 0;
    const GpV s = *size = gp_ask_size(a->a, gp_v(1.8, 1.45, 4.3)); GpWorld *w = gp_world(); gp_plane(w, gp_v(0, 0, 0), gp_v(0, 1, 0)); w->sleep = 0; GpX at = {{0, 0, 0}, {0, 0, 0, 1}}; const int from = w->ns; GpCar *c = gp_car(w, at, s, M); const int id = c->body, per = 30, F = per + 1; *frames = F; *mass = M; GpBump bp = {c, bump * s.y / 1.45, 0, 1, {0}}; gp_hook(w, gp_bump, &bp, 0);
    const int body = gp_glb_mat(g, "paint", rgb, 0.35, 1, 0), glass = gp_glb_mat(g, "glass", 0x202830, 0.1, 1, 0), tyre = gp_glb_mat(g, "tyre", 0x1A1A1A, 0.9, 1, 0), bm[2] = {body, glass}; GpTris t[2]; memset(t, 0, sizeof t); for (int i = 0; i < 2; i++) gp_mesh_hull(&t[i], w->s[from + i].hull, w->s[from + i].at, 2); g->tris += gp_tris_of(t, 2); const int me = gp_glb_mesh(g, "chassis", t, bm, 2); gp_glb_node(g, "chassis", me, F, 0);
    { GpPoly p = gp_poly_prism(20, c->w[0].r, c->w[0].r, c->w[0].width); GpHull *h = gp_hull_make(&p); const GpX x = {{0, 0, 0}, gp_qaxis(gp_v(0, 0, 1), GP_PI / 2)}; GpTris q; memset(&q, 0, sizeof q); gp_mesh_hull(&q, h, x, 2); g->tris += 4 * q.nt; const int wm = gp_glb_mesh(g, "wheel", &q, &tyre, 1); static const char *const nm[4] = {"wheel.FL", "wheel.FR", "wheel.RL", "wheel.RR"}; for (int i = 0; i < 4; i++) gp_glb_node(g, nm[i], wm, F, 0); gp_hull_free(h); gp_poly_free(&p); }
    const int ok = gp_budget(a, g->tris, NULL, 0); if (ok) {
        GpBody *b = &w->b[id]; b->v = gp_v(0, 0, speed); for (int i = 0; i < 4; i++) c->w[i].omega = speed / c->w[i].r; const double turns = gp_max(1, floor(speed / (2 * GP_PI * c->w[0].r) + 0.5));
        for (int k = 0; k < 4 * per; k++) for (int q = 0; q < GP_SUBSTEP; q++) { c->throttle = gp_clamp((speed - b->v.z) * 0.5, 0, 1); gp_step(w, 1.0 / GP_FPS / GP_SUBSTEP); }      /* quatro voltas para o balanco virar periodico */
        for (int f = 0; f < F; f++) { const GpV o = gp_origin(b); GpX x = b->x; x.p.x -= o.x; x.p.z -= o.z; gp_key(&g->n[0], f, x); for (int i = 0; i < 4; i++) { const GpWheel *q = &c->w[i]; GpX y; y.p = gp_xp(x, gp_sub(q->at, gp_v(0, q->rest - q->sag, 0))); y.q = gp_qmul(x.q, gp_qaxis(gp_v(1, 0, 0), 2 * GP_PI * turns * f / per)); gp_key(&g->n[1 + i], f, y); } for (int q = 0; q < GP_SUBSTEP; q++) { c->throttle = gp_clamp((speed - b->v.z) * 0.5, 0, 1); gp_step(w, 1.0 / GP_FPS / GP_SUBSTEP); } }
        for (int i = 0; i < 5; i++) { GpNode *n = &g->n[i]; float *l = n->q + 4 * per; double e[3], sg = l[0] * n->q[0] + l[1] * n->q[1] + l[2] * n->q[2] + l[3] * n->q[3] < 0 ? -1 : 1; for (int k = 0; k < 3; k++) e[k] = n->t[3 * per + k] - n->t[k]; for (int f = 0; f <= per; f++) for (int k = 0; k < 3; k++) n->t[3 * f + k] -= (float)(e[k] * f / per); for (int k = 0; k < 3; k++) n->t[3 * per + k] = n->t[k]; for (int k = 0; k < 4; k++) l[k] = (float)(sg * n->q[k]); }      /* fecha a volta: o resto de milimetros se espalha */
        double lo = 1e9, hi = -1e9; for (int f = 0; f < F; f++) { lo = gp_min(lo, g->n[0].t[3 * f + 1]); hi = gp_max(hi, g->n[0].t[3 * f + 1]); } snprintf(note, cap, "car of %.4g kg at %.3g m/s in place: wheels turn %g times per second, body moves %.1f mm on the springs", M, speed, turns, 1000 * (hi - lo)); }
    free(c); gp_world_free(w); return ok;
}
static int gp_make_splash(GpAsk *a, GpGlb *g, char *note, size_t cap, GpV *size, double *mass, int frames) {
    const int n = (int)gp_want(a, "drops", 160, 10, 600); const int rgb = gp_color(a, 0x4AA3D8); if (a->bad) return 0; const GpV s = *size = gp_ask_size(a->a, gp_v(1, 1, 1)); g->tris = 20L * n; if (!gp_budget(a, 8L * n, "drops", n)) return 0;
    const double dx = gp_max(s.x, gp_max(s.y, s.z)) / 18; GpGrid *q = gp_grid((int)gp_max(4, ceil(s.x / dx)), (int)gp_max(4, ceil(s.y * 1.5 / dx)), (int)gp_max(4, ceil(s.z / dx)), dx, gp_v(-0.5 * dx * gp_max(4, ceil(s.x / dx)), 0, -0.5 * dx * gp_max(4, ceil(s.z / dx)))); GpRng r = {a->a->seed + 7}; q->open = 8;
    const double W = q->nx * dx, D = q->nz * dx, pool = 0.15 * s.y; gp_water_fill(q, q->o, gp_v(q->o.x + W, pool, q->o.z + D), &r); const int np = q->np; const double b = 0.18 * gp_min(W, D); gp_water_fill(q, gp_v(-b, s.y * 0.75 - b, -b), gp_v(b, s.y * 0.75 + b, b), &r); int k = np; for (int p = np; p < q->np; p++) { const GpV d = gp_sub(q->pp[p], gp_v(0, s.y * 0.75, 0)); if (gp_dot(d, d) < b * b) { q->pp[k] = q->pp[p]; q->pv[k] = gp_v(0, -sqrt(GP_G * s.y), 0); q->pc[k] = q->pc[p]; k++; } } q->np = k;
    const int m = gp_glb_mat(g, "water", rgb, 0.05, 0.75, 0); GpTris t; memset(&t, 0, sizeof t); gp_mesh_round(&t, 0.5, 0, (GpX){{0, 0, 0}, {0, 0, 0, 1}}, 4); g->tris = (long)n * t.nt; const int me = gp_glb_mesh(g, "drop", &t, &m, 1); int *id = gp_grow(NULL, sizeof(int) * (size_t)n); double top = 0; const double sz = gp_pow((double)k / n, 1.0 / 3) * dx * 0.62;
    for (int i = 0; i < n; i++) { const int half = i < n / 2; id[i] = half ? np + (int)((double)(k - np) * i / gp_max(1, n / 2)) : (int)((double)np * (i - n / 2) / gp_max(1, n - n / 2)); char nm[24]; snprintf(nm, sizeof nm, "drop%d", i + 1); gp_glb_node(g, nm, me, frames, 1); }
    for (int f = 0; f < frames; f++) { for (int i = 0; i < n; i++) { GpNode *d = &g->n[i]; const GpV v = q->pv[id[i]]; const double sp = gp_len(v), st = 1 + gp_min(1, sp / (4 * sqrt(GP_G * s.y))); GpX x; x.p = q->pp[id[i]]; x.q = sp > 1e-3 ? gp_qbetween(gp_v(0, 1, 0), gp_mul(v, 1 / sp)) : gp_q1(); gp_key(d, f, x); d->s[3 * f] = d->s[3 * f + 2] = (float)(sz / sqrt(st)); d->s[3 * f + 1] = (float)(sz * st); if (f) top = gp_max(top, i < n / 2 ? x.p.y * (v.y > 0) : x.p.y); } if (f + 1 < frames) for (int u = 0; u < 2; u++) gp_water_step(q, NULL, 0.5 / GP_FPS); }
    *mass = k * 1000 * dx * dx * dx / 8; snprintf(note, cap, "water drop into a pool: %d particles simulated, %d shown, splash reaches %.2f m", k, n, top); free(id); gp_grid_free(q); return 1;
}
static int gp_make_smoke(GpAsk *a, GpGlb *g, char *note, size_t cap, GpV *size, double *mass, int *frames) {
    const int n = (int)gp_want(a, "puffs", 24, 4, 200); const double heat = gp_want(a, "heat", 40, 0, 1000), wind = gp_want(a, "wind", 0, 0, 20); const int rgb = gp_color(a, 0x8A8A8A); if (a->bad) return 0; const GpV s = *size = gp_ask_size(a->a, gp_v(1, 2, 1)); const int per = *frames - 1, F = *frames; const double T = (double)per / GP_FPS;
    const double dx = gp_max(s.x, gp_max(s.y, s.z)) / 20; const int nx = (int)gp_max(6, ceil(s.x / dx)), ny = (int)gp_max(6, ceil(s.y / dx)), nz = (int)gp_max(6, ceil(s.z / dx)); GpGrid *q = gp_grid(nx, ny, nz, dx, gp_v(-0.5 * nx * dx, 0, -0.5 * nz * dx)); q->open = 1 | 2 | 8 | 16 | 32; q->buoy = GP_G / 300; q->swirl = 0.3; q->weight = 0; GpRng r = {a->a->seed + 3}; const double R = 0.12 * gp_min(s.x, s.z);
    const int m = gp_glb_mat(g, "smoke", rgb, 1, 0.35, 0); GpTris t; memset(&t, 0, sizeof t); gp_mesh_round(&t, 0.5, 0, (GpX){{0, 0, 0}, {0, 0, 0, 1}}, 8); g->tris = (long)n * t.nt; const int me = gp_glb_mesh(g, "puff", &t, &m, 1); if (!gp_budget(a, g->tris, "puffs", n)) { gp_grid_free(q); return 0; }
    GpV *p = gp_grow(NULL, sizeof(GpV) * (size_t)n); int *born = gp_grow(NULL, sizeof(int) * (size_t)n); for (int i = 0; i < n; i++) { born[i] = i * per / n; const double u = gp_range(&r, 0, 2 * GP_PI), d = R * sqrt(gp_u(&r)); p[i] = gp_v(d * gp_cos(u), 0.5 * dx + 0.03 * s.y, d * gp_sin(u)); char nm[24]; snprintf(nm, sizeof nm, "puff%d", i + 1); gp_glb_node(g, nm, me, F, 1); }
    const int warm = per; double top = 0; for (int f = 0; f < warm + 2 * per; f++) {      /* esquenta a coluna; depois cada tufo nasce na sua hora e vive uma volta */
        GP_EACH(q) { const GpV c = gp_mad(q->o, gp_v(i + 0.5, j + 0.5, k + 0.5), dx); if (j < 2 && c.x * c.x + c.z * c.z < R * R) { q->heat[GP_C(q, i, j, k)] = heat; q->smoke[GP_C(q, i, j, k)] = 1; } if (wind > 0) q->u[GP_FU(q, i, j, k)] += (wind * gp_min(1, c.y / s.y) - q->u[GP_FU(q, i, j, k)]) * 0.05; }
        for (int i = 0; i < n; i++) { const int age = f - warm - born[i]; if (age < 0 || age >= per) continue; const double x = (double)age / per, sz = R * 2 * (0.5 + 2 * x) * gp_min(1, 8 * x) * gp_min(1, 3 * (1 - x)); GpNode *d = &g->n[i]; const int at = f - warm >= per ? f - warm - per : f - warm; GpX k = {p[i], {0, 0, 0, 1}}; gp_key(d, at, k); for (int e = 0; e < 3; e++) d->s[3 * at + e] = (float)gp_max(sz, 1e-4); top = gp_max(top, p[i].y); const GpV v = gp_grid_vel(q, p[i]); p[i] = gp_mad(p[i], gp_grid_vel(q, gp_mad(p[i], v, 0.5 / GP_FPS)), 1.0 / GP_FPS); }
        gp_smoke_step(q, NULL, 1.0 / GP_FPS); }
    for (int i = 0; i < n; i++) { GpNode *d = &g->n[i]; for (int e = 0; e < 3; e++) { d->t[3 * per + e] = d->t[e]; d->s[3 * per + e] = d->s[e]; } for (int f = 0; f <= per; f++) d->q[4 * f + 3] = 1; }
    *mass = 0; snprintf(note, cap, "smoke column %.3g degrees hotter than the air, %d puffs, rises %.2f m, loops every %.3g s", heat, n, top, T); free(p); free(born); gp_grid_free(q); return 1;
}
static int gp_make_burst(GpAsk *a, GpGlb *g, char *note, size_t cap, GpV *size, double *mass, int frames) {
    const int n = (int)gp_want(a, "count", 60, 3, 500); const GpV s = gp_ask_size(a->a, gp_v(1, 1, 1)); const double sp = gp_want(a, "speed", 2.2 * sqrt(GP_G * s.y / 2), 0.1, 100), grav = gp_want(a, "gravity", 1, -2, 4), drag = gp_want(a, "drag", 0.8, 0, 20), cone = gp_want(a, "spread", 70, 0, 180); const int rgb = gp_color(a, 0xFFB347); if (a->bad) return 0; *size = s;
    GpWorld *w = gp_world(); gp_plane(w, gp_v(0, 0, 0), gp_v(0, 1, 0)); const double T = (double)(frames - 1) / GP_FPS; GpEmit e; memset(&e, 0, sizeof e); e.p = gp_v(0, 0.06 * s.y, 0); e.dir = gp_v(0, 1, 0); e.radius = 0.02 * s.y; e.cone = cone * GP_PI / 180; e.speed0 = 0.4 * sp; e.speed1 = sp; e.life0 = 0.5 * T; e.life1 = T; e.size0 = 0.02 * s.y; e.size1 = 0.05 * s.y; e.burst = n; e.gravity = grav; e.drag = drag; e.bounce = 0.4; e.slide = 0.3; e.hit = 1; GpDust d; gp_dust_init(&d, e, n, a->a->seed + 11);
    const int m = gp_glb_mat(g, "spark", rgb, 0.5, 1, 1); GpTris t; memset(&t, 0, sizeof t); gp_mesh_round(&t, 0.5, 0, (GpX){{0, 0, 0}, {0, 0, 0, 1}}, 4); g->tris = (long)n * t.nt; const int me = gp_glb_mesh(g, "spark", &t, &m, 1); const int ok = gp_budget(a, g->tris, "count", n); double far = 0;
    if (ok) { for (int i = 0; i < n; i++) { char nm[24]; snprintf(nm, sizeof nm, "spark%d", i + 1); GpNode *q = gp_glb_node(g, nm, me, frames, 1); for (int f = 0; f < frames; f++) { q->q[4 * f + 3] = 1; for (int k = 0; k < 3; k++) q->s[3 * f + k] = 1e-4f; } }
        for (int f = 0; f < frames; f++) { gp_dust_step(&d, w, NULL, 0, f ? 1.0 / GP_FPS : 0); for (int i = 0; i < d.n; i++) { const GpDot *o = &d.d[i]; GpNode *q = &g->n[o->id]; GpX x = {o->p, gp_qaxis(gp_v(1, 1, 0), o->spin * o->age)}; gp_key(q, f, x); const float z = (float)gp_max(1e-4, o->size * gp_min(1, 3 * (1 - o->age / o->life))); for (int k = f; k < frames; k++) { if (k > f) { memcpy(q->t + 3 * k, q->t + 3 * f, 12); memcpy(q->q + 4 * k, q->q + 4 * f, 16); } for (int c = 0; c < 3; c++) q->s[3 * k + c] = k > f ? 1e-4f : z; } far = gp_max(far, sqrt(o->p.x * o->p.x + o->p.z * o->p.z)); } }
        *mass = 0; snprintf(note, cap, "burst of %d sparks at up to %.3g m/s, reaches %.2f m from the centre", n, sp, far); }
    free(d.d); gp_world_free(w); return ok;
}
static int gp_make(const StAsk *ask, StGot *got) {
    GpAsk a = {ask, got, 0}; GpGlb g; memset(&g, 0, sizeof g); got->note[0] = got->error[0] = got->next[0] = 0; const char *k = ask->kind ? ask->kind : ""; const unsigned fp = gp_fp_enter(); char note[200] = ""; GpV size = {1, 1, 1}; double mass = 0; int ok = 0;
    if (ask->spec && *gp_js_ws(ask->spec) && (*gp_js_ws(ask->spec) != '{' || !gp_js_skip(ask->spec))) gp_fail(&a, "the description is not a complete JSON object", "close every brace and quote, like {\"kind\":\"shatter\",\"pieces\":12}");
    for (int i = 0; i < 3; i++) if (!(ask->size[i] >= 0 && ask->size[i] <= 1000) || (ask->size[i] > 0 && ask->size[i] < 0.01)) gp_fail(&a, "size must be three numbers from 0.01 to 1000 metres", "set \"size\": [1, 1, 1]");
    const int loop = !strcmp(k, "smoke"); const double sec = gp_want(&a, "seconds", loop ? 3 : 2, 0.2, 10); int frames = (int)floor(sec * GP_FPS + 0.5) + 1; const char *anim = loop ? "idle" : !strcmp(k, "splash") || !strcmp(k, "burst") ? "hit" : "die";
    if (a.bad) ok = 0;
    else if (!strcmp(k, "shatter")) ok = gp_make_shatter(&a, &g, note, sizeof note, &size, &mass, frames);
    else if (!strcmp(k, "collapse")) ok = gp_make_collapse(&a, &g, note, sizeof note, &size, &mass, frames);
    else if (!strcmp(k, "ragdoll")) ok = gp_make_ragdoll(&a, &g, note, sizeof note, &size, &mass, frames);
    else if (!strcmp(k, "car")) { anim = "run"; ok = gp_make_car(&a, &g, note, sizeof note, &size, &mass, &frames); }
    else if (!strcmp(k, "splash")) ok = gp_make_splash(&a, &g, note, sizeof note, &size, &mass, frames);
    else if (loop) ok = gp_make_smoke(&a, &g, note, sizeof note, &size, &mass, &frames);
    else if (!strcmp(k, "burst")) ok = gp_make_burst(&a, &g, note, sizeof note, &size, &mass, frames);
    else gp_fail(&a, "unknown kind for the physics module", "use one of: shatter, collapse, ragdoll, car, splash, smoke, burst");
    if (ok && !gp_glb_save(&g, ask->out, ask->id ? ask->id : "part", anim, frames, GP_FPS, size, mass, "box")) { ok = 0; gp_fail(&a, "could not write the output file", "check that the folder exists and has free space"); }
    if (ok) snprintf(got->note, sizeof got->note, "%.120s; %ld triangles, animation %s of %.3g s", note, g.tris, anim, (double)(frames - 1) / GP_FPS);
    gp_glb_free(&g); gp_fp_leave(fp); return ok;
}
