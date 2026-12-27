/* ---------- studio/glb.c: conferencia de um GLB (glTF 2.0) feito por qualquer modulo ----------
 * Quem faz a peca nao e quem confere. Le o arquivo como o jogo le e aponta o primeiro defeito de cada tipo, com o numero dele.
 * O katana e compilado com -ffast-math: NaN e infinito sao vistos pelos bits, nunca por isnan. */
typedef struct { long tris, verts; int prims, mats, skins, anims, images; double lo[3], hi[3]; int nerr, nwarn; char err[8][220], warn[8][220]; } StGlb;
typedef struct { const uint8_t *p; long n; int comp, type, stride, norm; } StAcc;      /* comp: codigo do componente; type: quantos por elemento */

__attribute__((format(printf, 3, 4))) static void sg_say(StGlb *g, int bad, const char *f, ...) {
    char t[220]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a);
    char (*v)[220] = bad ? g->err : g->warn; int *n = bad ? &g->nerr : &g->nwarn;
    if (*n < 8) memcpy(v[*n], t, sizeof t);
    (*n)++;
}
static uint32_t sg_u32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int sg_fbad(const uint8_t *p) { return (sg_u32(p) >> 23 & 255) == 255; }
static float sg_f(const uint8_t *p) { const uint32_t u = sg_u32(p); float f; memcpy(&f, &u, 4); return f; }
static int sg_csize(int c) { return c == 5120 || c == 5121 ? 1 : c == 5122 || c == 5123 ? 2 : c == 5125 || c == 5126 ? 4 : 0; }
static double sg_val(const StAcc *a, long i, int k) {
    const uint8_t *p = a->p + i * a->stride + k * sg_csize(a->comp);
    switch (a->comp) {
        case 5120: return a->norm ? (int8_t)p[0] / 127.0 : (int8_t)p[0];
        case 5121: return a->norm ? p[0] / 255.0 : p[0];
        case 5122: { const int16_t v = (int16_t)(p[0] | p[1] << 8); return a->norm ? v / 32767.0 : v; }
        case 5123: { const int v = p[0] | p[1] << 8; return a->norm ? v / 65535.0 : v; }
        case 5125: return sg_u32(p);
        default: return sg_f(p);
    }
}
static int sg_acc(StGlb *g, const StJ *root, const uint8_t *bin, size_t nbin, const StJ *idx, const char *what, StAcc *o) {
    memset(o, 0, sizeof *o);
    if (!idx || idx->t != SJ_NUM) return 0;
    const StJ *a = sj_at(sj_get(root, "accessors"), (long)idx->n);
    if (!a) { sg_say(g, 1, "%s points at accessor %ld, which does not exist", what, (long)idx->n); return 0; }
    static const struct { const char *n; int k; } T[] = {{"SCALAR", 1}, {"VEC2", 2}, {"VEC3", 3}, {"VEC4", 4}, {"MAT2", 4}, {"MAT3", 9}, {"MAT4", 16}};
    const char *ty = sj_s(a, "type", ""); for (int i = 0; i < 7; i++) if (!strcmp(ty, T[i].n)) o->type = T[i].k;
    o->comp = (int)sj_d(a, "componentType", 0); const double cn = sj_d(a, "count", 0); o->norm = sj_d(a, "normalized", 0) != 0;
    if (!o->type || !sg_csize(o->comp) || !(cn >= 1 && cn < 1e8)) { sg_say(g, 1, "%s: the accessor has a bad type, componentType or count", what); return 0; }
    o->n = (long)cn;
    if (sj_get(a, "sparse")) { sg_say(g, 1, "%s uses a sparse accessor, which the studio does not read: write the full array", what); return 0; }
    const StJ *vi = sj_get(a, "bufferView"), *v = vi && vi->t == SJ_NUM ? sj_at(sj_get(root, "bufferViews"), (long)vi->n) : NULL;
    if (!v) { sg_say(g, 1, "%s has no bufferView", what); return 0; }
    if (sj_d(v, "buffer", 0) != 0) { sg_say(g, 1, "%s is in another buffer: a studio file has only the one inside the GLB", what); return 0; }
    const double off = sj_d(v, "byteOffset", 0), len = sj_d(v, "byteLength", 0), ao = sj_d(a, "byteOffset", 0); const int es = o->type * sg_csize(o->comp), st = (int)sj_d(v, "byteStride", es);
    if (!(off >= 0 && len >= 0 && ao >= 0 && off + len <= (double)nbin) || st < es || st > 252 + es || ao + (double)st * (o->n - 1) + es > len) { sg_say(g, 1, "%s reads outside the buffer", what); return 0; }
    if (((long)off + (long)ao) % sg_csize(o->comp)) { sg_say(g, 1, "%s is not aligned to %d bytes", what, sg_csize(o->comp)); return 0; }
    o->p = bin + (size_t)off + (size_t)ao; o->stride = st;
    if (o->comp == 5126) for (long i = 0; i < o->n; i++) for (int k = 0; k < o->type; k++) if (sg_fbad(o->p + i * st + 4 * k)) { sg_say(g, 1, "%s has NaN or infinity at element %ld", what, i); o->p = NULL; return 0; }
    return 1;
}
static void sg_m4(const StJ *n, double *m) {      /* matriz do no, por colunas */
    const StJ *mt = sj_get(n, "matrix"); for (int i = 0; i < 16; i++) m[i] = i % 5 == 0;
    if (mt && sj_len(mt) == 16) { for (int i = 0; i < 16; i++) m[i] = sj_at(mt, i)->n; return; }
    double t[3] = {0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1}; const StJ *v;
    if ((v = sj_get(n, "translation")) && sj_len(v) == 3) for (int i = 0; i < 3; i++) t[i] = sj_at(v, i)->n;
    if ((v = sj_get(n, "rotation")) && sj_len(v) == 4) for (int i = 0; i < 4; i++) q[i] = sj_at(v, i)->n;
    if ((v = sj_get(n, "scale")) && sj_len(v) == 3) for (int i = 0; i < 3; i++) s[i] = sj_at(v, i)->n;
    const double x = q[0], y = q[1], z = q[2], w = q[3], r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
    for (int c = 0; c < 3; c++) { for (int i = 0; i < 3; i++) m[4 * c + i] = r[3 * c + i] * s[c]; m[12 + c] = t[c]; }
}
static void sg_mesh(StGlb *g, const StJ *root, const uint8_t *bin, size_t nbin, long mi, const double *M, int count, int skinned) {
    const StJ *mesh = sj_at(sj_get(root, "meshes"), mi), *pr = sj_get(mesh, "primitives"); char w[80];
    if (!mesh || !pr || !pr->kid) { sg_say(g, 1, "mesh %ld does not exist or has no primitives", mi); return; }
    int pi = 0;
    for (const StJ *p = pr->kid; p; p = p->next, pi++) {
        const StJ *at = sj_get(p, "attributes"); StAcc pos, nor, ix = {0}, uv, wt, jt;
        if (sj_d(p, "mode", 4) != 4) { sg_say(g, 1, "mesh %ld primitive %d is not made of triangles (mode 4)", mi, pi); continue; }
        snprintf(w, sizeof w, "mesh %ld primitive %d POSITION", mi, pi);
        if (!sj_get(at, "POSITION")) { sg_say(g, 1, "%s is missing", w); continue; }
        if (!sg_acc(g, root, bin, nbin, sj_get(at, "POSITION"), w, &pos)) continue;
        if (pos.type != 3 || pos.comp != 5126) { sg_say(g, 1, "%s must be VEC3 of float", w); continue; }
        const int first = count; if (first) { g->prims++; g->verts += pos.n; }
        double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
        for (long i = 0; i < pos.n; i++) {
            double v[3]; for (int k = 0; k < 3; k++) { v[k] = sg_val(&pos, i, k); if (v[k] < lo[k]) lo[k] = v[k]; if (v[k] > hi[k]) hi[k] = v[k]; }
            for (int k = 0; k < 3; k++) { const double q = M[k] * v[0] + M[4 + k] * v[1] + M[8 + k] * v[2] + M[12 + k]; if (q < g->lo[k]) g->lo[k] = q; if (q > g->hi[k]) g->hi[k] = q; }
        }
        const StJ *ac = sj_at(sj_get(root, "accessors"), (long)sj_get(at, "POSITION")->n), *mn = sj_get(ac, "min"), *mx = sj_get(ac, "max");
        if (sj_len(mn) != 3 || sj_len(mx) != 3) sg_say(g, 1, "%s has no min and max", w);
        else for (int k = 0; k < 3; k++) { const double e = 1e-4 + 1e-4 * (hi[k] - lo[k]); if (fabs(sj_at(mn, k)->n - lo[k]) > e || fabs(sj_at(mx, k)->n - hi[k]) > e) { sg_say(g, 1, "%s: min or max does not match the vertices on axis %c", w, "xyz"[k]); break; } }
        snprintf(w, sizeof w, "mesh %ld primitive %d NORMAL", mi, pi);
        if (!sj_get(at, "NORMAL")) sg_say(g, 1, "%s is missing", w);
        else if (sg_acc(g, root, bin, nbin, sj_get(at, "NORMAL"), w, &nor)) {
            long bad = 0; if (nor.n != pos.n || nor.type != 3) sg_say(g, 1, "%s has %ld elements for %ld vertices", w, nor.n, pos.n);
            else { for (long i = 0; i < nor.n; i++) { double l = 0; for (int k = 0; k < 3; k++) { const double v = sg_val(&nor, i, k); l += v * v; } if (fabs(l - 1) > 0.02) bad++; } if (bad) sg_say(g, 1, "%s: %ld of %ld normals do not have length 1", w, bad, nor.n); }
        }
        snprintf(w, sizeof w, "mesh %ld primitive %d TEXCOORD_0", mi, pi);
        if (sj_get(at, "TEXCOORD_0") && sg_acc(g, root, bin, nbin, sj_get(at, "TEXCOORD_0"), w, &uv) && uv.n != pos.n) sg_say(g, 1, "%s has %ld elements for %ld vertices", w, uv.n, pos.n);
        const StJ *mat = sj_get(p, "material");
        if (mat && !sj_at(sj_get(root, "materials"), (long)mat->n)) sg_say(g, 1, "mesh %ld primitive %d uses material %ld, which does not exist", mi, pi, (long)mat->n);
        else if (mat && sj_get(sj_get(sj_at(sj_get(root, "materials"), (long)mat->n), "pbrMetallicRoughness"), "baseColorTexture") && !sj_get(at, "TEXCOORD_0")) sg_say(g, 1, "mesh %ld primitive %d has a texture but no TEXCOORD_0", mi, pi);
        long ni = pos.n; const StJ *ij = sj_get(p, "indices"); snprintf(w, sizeof w, "mesh %ld primitive %d indices", mi, pi);
        if (ij) {
            if (!sg_acc(g, root, bin, nbin, ij, w, &ix)) continue;
            if (ix.type != 1 || (ix.comp != 5121 && ix.comp != 5123 && ix.comp != 5125)) { sg_say(g, 1, "%s must be SCALAR of unsigned integers", w); continue; }
            ni = ix.n; long out = 0; for (long i = 0; i < ni; i++) if (sg_val(&ix, i, 0) >= pos.n) out++;
            if (out) { sg_say(g, 1, "%s: %ld of %ld point past the last vertex (%ld)", w, out, ni, pos.n - 1); continue; }
        }
        if (ni % 3) sg_say(g, 1, "mesh %ld primitive %d has %ld corners, not a multiple of 3", mi, pi, ni);
        long flat = 0, against = 0; const double ex = hi[0] - lo[0] + hi[1] - lo[1] + hi[2] - lo[2]; const int hn = sj_get(at, "NORMAL") && nor.p && nor.n == pos.n && nor.type == 3;
        for (long i = 0; i + 2 < ni; i += 3) {
            long a[3]; double v[3][3], e[2][3], c[3]; for (int q = 0; q < 3; q++) { a[q] = ij ? (long)sg_val(&ix, i + q, 0) : i + q; for (int k = 0; k < 3; k++) v[q][k] = sg_val(&pos, a[q], k); }
            for (int k = 0; k < 3; k++) { e[0][k] = v[1][k] - v[0][k]; e[1][k] = v[2][k] - v[0][k]; }
            for (int k = 0; k < 3; k++) c[k] = e[0][(k + 1) % 3] * e[1][(k + 2) % 3] - e[0][(k + 2) % 3] * e[1][(k + 1) % 3];
            if (sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) <= 1e-12 * ex * ex) { flat++; continue; }
            if (hn) { double d = 0; for (int q = 0; q < 3; q++) for (int k = 0; k < 3; k++) d += sg_val(&nor, a[q], k) * c[k]; if (d < 0) against++; }
        }
        const long nt = ni / 3; if (first) g->tris += nt;
        if (flat * 50 > nt) sg_say(g, 1, "mesh %ld primitive %d: %ld of %ld triangles have no area", mi, pi, flat, nt); else if (flat) sg_say(g, 0, "mesh %ld primitive %d: %ld triangles have no area", mi, pi, flat);
        if (against * 20 > nt) sg_say(g, 1, "mesh %ld primitive %d: %ld of %ld triangles face against their normals: swap two corners of each (counter-clockwise from outside)", mi, pi, against, nt);
        const StJ *jw = sj_get(at, "WEIGHTS_0"), *jj = sj_get(at, "JOINTS_0");
        if (!jw != !jj) sg_say(g, 1, "mesh %ld primitive %d needs JOINTS_0 and WEIGHTS_0 together", mi, pi);
        if (jw && jj) {
            snprintf(w, sizeof w, "mesh %ld primitive %d WEIGHTS_0", mi, pi); int maxj = -1; const int ok = sg_acc(g, root, bin, nbin, jw, w, &wt);
            snprintf(w, sizeof w, "mesh %ld primitive %d JOINTS_0", mi, pi);
            if (ok && sg_acc(g, root, bin, nbin, jj, w, &jt)) {
                if (wt.n != pos.n || jt.n != pos.n || wt.type != 4 || jt.type != 4) sg_say(g, 1, "%s and WEIGHTS_0 need 4 values for each vertex", w);
                else { long bad = 0; for (long i = 0; i < wt.n; i++) { double s = 0; for (int k = 0; k < 4; k++) { const double v = sg_val(&wt, i, k); s += v; if (v < -1e-6) s += 9; if (v > 0 && sg_val(&jt, i, k) > maxj) maxj = (int)sg_val(&jt, i, k); } if (fabs(s - 1) > 0.01) bad++; }
                    if (bad) sg_say(g, 1, "mesh %ld primitive %d: the weights of %ld of %ld vertices do not add up to 1", mi, pi, bad, wt.n);
                    long nj = 1L << 30; for (const StJ *n = sj_get(root, "nodes") ? sj_get(root, "nodes")->kid : NULL; n; n = n->next) if (sj_get(n, "skin") && sj_d(n, "mesh", -1) == mi) nj = sj_len(sj_get(sj_at(sj_get(root, "skins"), (long)sj_d(n, "skin", -1)), "joints"));
                    if (maxj >= nj) sg_say(g, 1, "%s: joint %d is used but the skin has %ld", w, maxj, nj); }
            }
            if (!skinned) sg_say(g, 0, "mesh %ld has weights but its node has no skin", mi);
        }
    }
}
static void sg_node(StGlb *g, const StJ *root, const uint8_t *bin, size_t nbin, long i, const double *P, int depth, int *left) {
    const StJ *n = sj_at(sj_get(root, "nodes"), i);
    if (!n) { sg_say(g, 1, "node %ld does not exist", i); return; }
    if (depth > 200 || --*left < 0) { if (*left == -1 || depth > 200) sg_say(g, 1, "the nodes form a loop"); return; }
    double L[16], M[16]; sg_m4(n, L);
    for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) { M[4 * c + r] = 0; for (int k = 0; k < 4; k++) M[4 * c + r] += P[4 * k + r] * L[4 * c + k]; }
    const int sk = sj_get(n, "skin") != NULL; static const double I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (sj_get(n, "mesh")) sg_mesh(g, root, bin, nbin, (long)sj_d(n, "mesh", -1), sk ? I : M, 1, sk);      /* malha com esqueleto: a transformacao do no nao vale */
    const StJ *ch = sj_get(n, "children"); if (ch) for (const StJ *c = ch->kid; c; c = c->next) sg_node(g, root, bin, nbin, (long)c->n, M, depth + 1, left);
}
/* 1 = pode entrar no jogo. max_tris 0 = sem teto */
static int stu_glb_check(const uint8_t *b, size_t n, long max_tris, StGlb *g) {
    memset(g, 0, sizeof *g); for (int k = 0; k < 3; k++) { g->lo[k] = 1e30; g->hi[k] = -1e30; }
    if (n < 20 || sg_u32(b) != 0x46546c67) { sg_say(g, 1, "not a GLB file"); return 0; }
    if (sg_u32(b + 4) != 2) { sg_say(g, 1, "glTF version %u; 2 is expected", sg_u32(b + 4)); return 0; }
    if (sg_u32(b + 8) != n) { sg_say(g, 1, "the header says %u bytes and the file has %zu", sg_u32(b + 8), n); return 0; }
    const size_t jn = sg_u32(b + 12); if (sg_u32(b + 16) != 0x4e4f534a || jn > n - 20) { sg_say(g, 1, "the JSON chunk is missing or cut"); return 0; }
    const uint8_t *bin = NULL; size_t nbin = 0;
    if (n - 20 - jn >= 8) { const uint8_t *q = b + 20 + jn; nbin = sg_u32(q); if (sg_u32(q + 4) != 0x004e4942 || nbin > n - 28 - jn) { sg_say(g, 1, "the binary chunk is cut"); return 0; } bin = q + 8; }
    char er[200] = ""; StJ *r = sj_parse((const char *)b + 20, jn, er, sizeof er);
    if (!r || r->t != SJ_OBJ) { sg_say(g, 1, "the JSON chunk cannot be read: %s", er); sj_free(r); return 0; }
    if (strcmp(sj_s(sj_get(r, "asset"), "version", ""), "2.0")) sg_say(g, 1, "asset.version must be \"2.0\"");
    const StJ *rq = sj_get(r, "extensionsRequired"); if (rq && rq->kid) sg_say(g, 1, "it requires the extension %s; the studio uses none", rq->kid->s ? rq->kid->s : "?");
    const StJ *im = sj_get(r, "images"), *bu = sj_get(r, "buffers");
    if (im) for (const StJ *c = im->kid; c; c = c->next) if (!sj_get(c, "bufferView") && strncmp(sj_s(c, "uri", ""), "data:", 5)) sg_say(g, 1, "an image is outside the file: embed it");
    if (bu && bu->kid && (bu->kid->next || sj_get(bu->kid, "uri"))) sg_say(g, 1, "it must have one buffer, inside the file");
    if (bu && bu->kid && sj_d(bu->kid, "byteLength", 0) > (double)nbin) sg_say(g, 1, "the buffer is shorter than its byteLength");
    g->mats = (int)sj_len(sj_get(r, "materials")); g->skins = (int)sj_len(sj_get(r, "skins")); g->anims = (int)sj_len(sj_get(r, "animations")); g->images = (int)sj_len(im);
    static const double I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; int left = 20000;
    const StJ *sc = sj_at(sj_get(r, "scenes"), (long)sj_d(r, "scene", 0)), *ns = sj_get(sc, "nodes");
    if (!ns || !ns->kid) sg_say(g, 1, "it has no scene with nodes");
    else for (const StJ *c = ns->kid; c; c = c->next) sg_node(g, r, bin, nbin, (long)c->n, I, 0, &left);
    const StJ *an = sj_get(r, "animations"); int ai = 0;
    if (an) for (const StJ *a = an->kid; a; a = a->next, ai++) {
        const StJ *ss = sj_get(a, "samplers"), *ch = sj_get(a, "channels"); int si = 0; if (!sj_get(a, "name")) sg_say(g, 0, "animation %d has no name", ai);
        if (ss) for (const StJ *s = ss->kid; s; s = s->next, si++) {
            char w[80]; StAcc in, out; snprintf(w, sizeof w, "animation %d sampler %d", ai, si);
            if (!sg_acc(g, r, bin, nbin, sj_get(s, "input"), w, &in) || !sg_acc(g, r, bin, nbin, sj_get(s, "output"), w, &out)) continue;
            for (long i = 1; i < in.n; i++) if (sg_val(&in, i, 0) <= sg_val(&in, i - 1, 0)) { sg_say(g, 1, "%s: the times do not increase at key %ld", w, i); break; }
        }
        if (ch) for (const StJ *c = ch->kid; c; c = c->next) { const StJ *tn = sj_get(sj_get(c, "target"), "node"); if (!sj_at(ss, (long)sj_d(c, "sampler", -1)) || (tn && !sj_at(sj_get(r, "nodes"), (long)tn->n))) { sg_say(g, 1, "animation %d has a channel without sampler or node", ai); break; } }
    }
    if (!g->nerr && !g->tris) sg_say(g, 1, "it has no triangles");
    if (g->tris) { double m = 0; for (int k = 0; k < 3; k++) if (g->hi[k] - g->lo[k] > m) m = g->hi[k] - g->lo[k]; if (m < 0.01 || m > 1000) sg_say(g, 1, "the largest side is %.4g m: the unit is the metre, from 0.01 to 1000", m); }
    if (max_tris && g->tris > max_tris) sg_say(g, 1, "%ld triangles, over the limit of %ld", g->tris, max_tris);
    sj_free(r);
    return g->nerr == 0;
}
