/* ---------- studio/shape.c: pecas de formas simples (o modulo de pecas da propria espinha) ----------
 * Cada peca e uma lista de solidos com cor; os tipos de `look` sem modulo proprio caem aqui, e toda peca que falha tambem.
 * Forma propria: {"kind":"shape","parts":[{"kind":"ball","at":[0,0.5,0],"size":[1,1,1],"color":"#ff8800"}]}, em metros. */
typedef struct { float *v; long nv, cv; uint32_t *ix; long ni, ci; struct { uint32_t rgb; int glow; long i0, n; } run[64]; int nr; } StMesh;
static long sm_v(StMesh *m, double x, double y, double z, double a, double b, double c) {
    if (m->nv == m->cv) { m->cv = m->cv * 2 + 256; m->v = realloc(m->v, (size_t)m->cv * 24); if (!m->v) abort(); }
    const double l = sqrt(a * a + b * b + c * c), k = l > 0 ? 1 / l : 0; float *p = m->v + 6 * m->nv;
    p[0] = (float)x; p[1] = (float)y; p[2] = (float)z; p[3] = (float)(a * k); p[4] = (float)(b * k); p[5] = (float)(c * k);
    return m->nv++;
}
static void sm_t(StMesh *m, long a, long b, long c) {      /* ignora triangulo sem area; corrige o lado pela normal */
    const float *A = m->v + 6 * a, *B = m->v + 6 * b, *C = m->v + 6 * c; double e[3], f[3], n[3], d = 0, l = 0;
    for (int k = 0; k < 3; k++) { e[k] = B[k] - A[k]; f[k] = C[k] - A[k]; }
    for (int k = 0; k < 3; k++) { n[k] = e[(k + 1) % 3] * f[(k + 2) % 3] - e[(k + 2) % 3] * f[(k + 1) % 3]; d += n[k] * (A[3 + k] + B[3 + k] + C[3 + k]); l += n[k] * n[k]; }
    if (l < 1e-16) return;
    if (m->ni + 3 > m->ci) { m->ci = m->ci * 2 + 768; m->ix = realloc(m->ix, (size_t)m->ci * 4); if (!m->ix) abort(); }
    m->ix[m->ni++] = (uint32_t)a; m->ix[m->ni++] = (uint32_t)(d < 0 ? c : b); m->ix[m->ni++] = (uint32_t)(d < 0 ? b : c);
}
/* solido de revolucao com perfil de n pontos (raio, altura) de 0 a 1; flat = uma normal por face */
static void sm_lathe(StMesh *m, const double (*pf)[2], int n, int seg, int flat, const double *at, const double *sz) {
    for (int i = 0; i + 1 < n; i++) {
        const double dr = pf[i + 1][0] - pf[i][0], dy = pf[i + 1][1] - pf[i][1]; if (fabs(dr) + fabs(dy) < 1e-9) continue;
        for (int s = 0; s < seg; s++) {
            long id[4]; for (int q = 0; q < 4; q++) {
                const double ang = 2 * 3.14159265358979 * (s + (q & 1)) / seg, na = flat ? 2 * 3.14159265358979 * (s + 0.5) / seg : ang; const double *P = pf[i + (q >> 1)];
                id[q] = sm_v(m, at[0] + sz[0] * 0.5 * P[0] * cos(ang), at[1] + sz[1] * P[1], at[2] + sz[2] * 0.5 * P[0] * sin(ang), cos(na) * dy * sz[1] / sz[0], -dr * 0.5, sin(na) * dy * sz[1] / sz[2]);
            }
            sm_t(m, id[0], id[1], id[2]); sm_t(m, id[1], id[3], id[2]);
        }
    }
}
static int sm_solid(StMesh *m, const char *kind, const double *at, const double *sz, uint32_t rgb, int glow) {
    if (m->nr == 64) return 0;
    const long i0 = m->ni;
    if (!strcmp(kind, "box")) {
        for (int ax = 0; ax < 3; ax++) for (int s = -1; s <= 1; s += 2) {
            long id[4]; for (int q = 0; q < 4; q++) { double p[3], nn[3] = {0}; p[ax] = s * 0.5; p[(ax + 1) % 3] = (q & 1) - 0.5; p[(ax + 2) % 3] = (q >> 1) - 0.5; nn[ax] = s; id[q] = sm_v(m, at[0] + p[0] * sz[0], at[1] + (p[1] + 0.5) * sz[1], at[2] + p[2] * sz[2], nn[0], nn[1], nn[2]); }
            sm_t(m, id[0], id[1], id[2]); sm_t(m, id[1], id[3], id[2]);
        }
    } else if (!strcmp(kind, "ball")) {
        enum { R = 10, S = 18 }; const long b = m->nv;
        for (int r = 0; r <= R; r++) for (int s = 0; s <= S; s++) { const double a = 3.14159265358979 * r / R, c = 2 * 3.14159265358979 * s / S, x = sin(a) * cos(c), y = -cos(a), z = sin(a) * sin(c); sm_v(m, at[0] + x * sz[0] / 2, at[1] + (y + 1) * sz[1] / 2, at[2] + z * sz[2] / 2, x / sz[0], y / sz[1], z / sz[2]); }
        for (int r = 0; r < R; r++) for (int s = 0; s < S; s++) { const long k = b + r * (S + 1) + s; sm_t(m, k, k + 1, k + S + 1); sm_t(m, k + 1, k + S + 2, k + S + 1); }
    } else if (!strcmp(kind, "cylinder")) { static const double p[][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}}; sm_lathe(m, p, 4, 20, 0, at, sz); }
    else if (!strcmp(kind, "cone")) { static const double p[][2] = {{0, 0}, {1, 0}, {0, 1}}; sm_lathe(m, p, 3, 16, 0, at, sz); }
    else if (!strcmp(kind, "gem")) { static const double p[][2] = {{0, 0}, {1, 0.6}, {0.65, 1}, {0, 1}}; sm_lathe(m, p, 4, 7, 1, at, sz); }
    else if (!strcmp(kind, "ring")) {
        enum { R = 24, S = 10 }; const long b = m->nv; const double t = 0.13;      /* anel em pe, de frente para +Z */
        for (int r = 0; r <= R; r++) for (int s = 0; s <= S; s++) { const double a = 2 * 3.14159265358979 * r / R, c = 2 * 3.14159265358979 * s / S, q = 0.5 - t + t * cos(c); sm_v(m, at[0] + sz[0] * q * cos(a), at[1] + sz[1] * (0.5 + q * sin(a)), at[2] + sz[2] * 0.5 * sin(c), cos(c) * cos(a) / sz[0], cos(c) * sin(a) / sz[1], sin(c) * 2 * t / sz[2]); }
        for (int r = 0; r < R; r++) for (int s = 0; s < S; s++) { const long k = b + r * (S + 1) + s; sm_t(m, k, k + 1, k + S + 1); sm_t(m, k + 1, k + S + 2, k + S + 1); }
    } else return 0;
    m->run[m->nr].rgb = rgb; m->run[m->nr].glow = glow; m->run[m->nr].i0 = i0; m->run[m->nr++].n = m->ni - i0;
    return 1;
}
static int stu_color(const char *s, uint32_t *c) { char *e; if (!s || *s != '#' || strlen(s) != 7) return 0; const long v = strtol(s + 1, &e, 16); if (*e) return 0; *c = (uint32_t)v; return 1; }
static double stu_lin(int c) { const double v = c / 255.0; return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); }
static void sm_put32(StB *b, uint32_t v) { const uint8_t t[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)}; sb_add(b, t, 4); }
static int sm_glb(const StMesh *m, const char *out) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; const size_t nv = (size_t)m->nv * 24, nb = nv + (size_t)m->ni * 4;
    for (long i = 0; i < m->nv; i++) for (int k = 0; k < 3; k++) { const float v = m->v[6 * i + k]; if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; }
    StB j = {0}, f = {0};
    sb_s(&j, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana studio\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],\"meshes\":[{\"primitives\":[");
    for (int r = 0; r < m->nr; r++) sb_f(&j, "%s{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":%d,\"material\":%d}", r ? "," : "", r + 2, r);
    sb_s(&j, "]}],\"materials\":[");
    for (int r = 0; r < m->nr; r++) {
        const uint32_t c = m->run[r].rgb; const double k[3] = {stu_lin(c >> 16 & 255), stu_lin(c >> 8 & 255), stu_lin(c & 255)};
        sb_f(&j, "%s{\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.5f,%.5f,%.5f,1],\"metallicFactor\":0,\"roughnessFactor\":0.6}", r ? "," : "", k[0], k[1], k[2]);
        if (m->run[r].glow) sb_f(&j, ",\"emissiveFactor\":[%.5f,%.5f,%.5f]", k[0] * 0.7, k[1] * 0.7, k[2] * 0.7);
        sb_s(&j, "}");
    }
    sb_f(&j, "],\"buffers\":[{\"byteLength\":%zu}],\"bufferViews\":[{\"buffer\":0,\"byteLength\":%zu,\"byteStride\":24,\"target\":34962},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34963}],\"accessors\":[", nb, nv, nv, nb - nv);
    sb_f(&j, "{\"bufferView\":0,\"componentType\":5126,\"count\":%ld,\"type\":\"VEC3\",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]},{\"bufferView\":0,\"byteOffset\":12,\"componentType\":5126,\"count\":%ld,\"type\":\"VEC3\"}", m->nv, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], m->nv);
    for (int r = 0; r < m->nr; r++) sb_f(&j, ",{\"bufferView\":1,\"byteOffset\":%ld,\"componentType\":5125,\"count\":%ld,\"type\":\"SCALAR\"}", m->run[r].i0 * 4, m->run[r].n);
    sb_s(&j, "]}"); while (j.n % 4) sb_s(&j, " ");
    sm_put32(&f, 0x46546c67); sm_put32(&f, 2); sm_put32(&f, (uint32_t)(28 + j.n + nb)); sm_put32(&f, (uint32_t)j.n); sm_put32(&f, 0x4e4f534a); sb_add(&f, j.p, j.n);
    sm_put32(&f, (uint32_t)nb); sm_put32(&f, 0x004e4942); sb_add(&f, m->v, nv); sb_add(&f, m->ix, nb - nv);
    const int ok = stu_save(out, f.p, f.n); free(j.p); free(f.p);
    return ok;
}
/* tipos prontos: solidos dentro da caixa 1 x 1 x 1 (base no chao), cor 0 = a pedida, 1 = clara, 2 = escura, 3 = quase preta */
typedef struct { const char *kind, *solid; double at[3], sz[3]; int col, glow; } StPre;
static const StPre SM_PRE[] = {
    {"figure", "cylinder", {0, 0, 0}, {0.62, 0.5, 0.5}, 2, 0}, {"figure", "ball", {0, 0.3, 0}, {0.8, 0.6, 0.66}, 0, 0}, {"figure", "ball", {0, 0.6, 0}, {0.6, 0.4, 0.6}, 1, 0},
    {"figure", "ball", {-0.13, 0.75, 0.24}, {0.1, 0.12, 0.1}, 3, 0}, {"figure", "ball", {0.13, 0.75, 0.24}, {0.1, 0.12, 0.1}, 3, 0},
    {"blob", "ball", {0, 0, 0}, {1, 0.85, 1}, 0, 0}, {"blob", "ball", {-0.2, 0.42, 0.34}, {0.2, 0.26, 0.2}, 1, 1}, {"blob", "ball", {0.2, 0.42, 0.34}, {0.2, 0.26, 0.2}, 1, 1},
    {"blob", "cone", {-0.24, 0.72, 0}, {0.2, 0.28, 0.2}, 2, 0}, {"blob", "cone", {0.24, 0.72, 0}, {0.2, 0.28, 0.2}, 2, 0},
    {"spikes", "box", {0, 0, 0}, {1, 0.08, 1}, 2, 0}, {"spikes", "cone", {-0.28, 0.08, -0.28}, {0.36, 0.92, 0.36}, 0, 0}, {"spikes", "cone", {0.28, 0.08, -0.28}, {0.36, 0.92, 0.36}, 0, 0},
    {"spikes", "cone", {-0.28, 0.08, 0.28}, {0.36, 0.92, 0.36}, 0, 0}, {"spikes", "cone", {0.28, 0.08, 0.28}, {0.36, 0.92, 0.36}, 0, 0},
    {"key", "ring", {0, 0.5, 0}, {0.7, 0.5, 0.5}, 0, 1}, {"key", "box", {0, 0, 0}, {0.16, 0.55, 0.3}, 0, 1}, {"key", "box", {0.18, 0.03, 0}, {0.26, 0.1, 0.3}, 0, 1}, {"key", "box", {0.15, 0.2, 0}, {0.2, 0.1, 0.3}, 0, 1},
    {"cross", "box", {0, 0.02, 0}, {0.34, 0.96, 0.34}, 0, 1}, {"cross", "box", {0, 0.34, 0}, {0.96, 0.32, 0.34}, 0, 1},
    {"gate", "box", {0, 0, 0}, {1, 1, 1}, 0, 0}, {"gate", "box", {0, 0.2, 0}, {0.6, 0.6, 1.04}, 2, 0}, {"gate", "ball", {0, 0.4, 0}, {0.24, 0.2, 1.16}, 1, 1},
    {"portal", "cylinder", {0, 0, 0}, {1, 0.1, 1}, 2, 0}, {"portal", "ring", {0, 0.1, 0}, {0.9, 0.9, 0.3}, 0, 1},
    {NULL, NULL, {0}, {0}, 0, 0}};
#define SM_KINDS "shape|box|ball|cylinder|cone|gem|ring|figure|blob|spikes|key|cross|gate|portal"
static uint32_t sm_tone(uint32_t c, int t) {
    if (t == 3) return 0x15151c;
    int o[3]; for (int k = 0; k < 3; k++) { const int v = c >> (16 - 8 * k) & 255; o[k] = t == 1 ? v + (255 - v) * 6 / 10 : t == 2 ? v * 55 / 100 : v; }
    return (uint32_t)(o[0] << 16 | o[1] << 8 | o[2]);
}
static int stu_vec3(const StJ *a, double *o) { if (!a || a->t != SJ_ARR || sj_len(a) != 3) return 0; int i = 0; for (const StJ *c = a->kid; c; c = c->next) { if (c->t != SJ_NUM) return 0; o[i++] = c->n; } return 1; }
static int shape_make(const StAsk *a, StGot *g) {
    StJ *j = sj_parse(a->spec, strlen(a->spec), NULL, 0); StMesh m = {0}; uint32_t rgb = 0xc0c8d8; int ok = 0;
    const double u[3] = {a->size[0] > 0 ? a->size[0] : 1, a->size[1] > 0 ? a->size[1] : 1, a->size[2] > 0 ? a->size[2] : 1};
    const StJ *c = sj_get(j, "color");
    if (c && !(c->t == SJ_STR && stu_color(c->s, &rgb))) { snprintf(g->error, sizeof g->error, "look.color must be six hex digits"); snprintf(g->next, sizeof g->next, "use \"color\":\"#66ccff\""); goto end; }
    if (!strcmp(a->kind, "shape")) {
        const StJ *ps = sj_get(j, "parts"); int i = 0;
        if (!ps || ps->t != SJ_ARR || !ps->kid || sj_len(ps) > 64) { snprintf(g->error, sizeof g->error, "look.kind shape needs \"parts\", a list of 1 to 64 solids"); snprintf(g->next, sizeof g->next, "use \"parts\":[{\"kind\":\"ball\",\"at\":[0,0,0],\"size\":[1,1,1],\"color\":\"#ff8800\"}]"); goto end; }
        for (const StJ *p = ps->kid; p; p = p->next, i++) {
            double at[3] = {0, 0, 0}, sz[3] = {1, 1, 1}; uint32_t cc = rgb; const char *k = sj_s(p, "kind", "");
            if ((sj_get(p, "at") && !stu_vec3(sj_get(p, "at"), at)) || (sj_get(p, "size") && !stu_vec3(sj_get(p, "size"), sz)) || !(sz[0] > 0 && sz[1] > 0 && sz[2] > 0)) { snprintf(g->error, sizeof g->error, "look.parts[%d]: at and size are lists of 3 numbers in metres, size above 0", i); snprintf(g->next, sizeof g->next, "use \"at\":[0,0,0],\"size\":[1,1,1]"); goto end; }
            if (sj_get(p, "color") && !stu_color(sj_s(p, "color", NULL), &cc)) { snprintf(g->error, sizeof g->error, "look.parts[%d].color must be six hex digits", i); snprintf(g->next, sizeof g->next, "use \"color\":\"#ff8800\""); goto end; }
            if (!sm_solid(&m, k, at, sz, cc, sj_d(p, "glow", 0) != 0)) { snprintf(g->error, sizeof g->error, "look.parts[%d].kind \"%.30s\" is not a solid", i, k); snprintf(g->next, sizeof g->next, "use box, ball, cylinder, cone, gem or ring"); goto end; }
        }
    } else {
        int n = 0;
        for (const StPre *p = SM_PRE; p->kind; p++) if (!strcmp(p->kind, a->kind)) { double at[3], sz[3]; for (int k = 0; k < 3; k++) { at[k] = p->at[k] * u[k]; sz[k] = p->sz[k] * u[k]; } sm_solid(&m, p->solid, at, sz, sm_tone(rgb, p->col), p->glow); n++; }
        const double z[3] = {0, 0, 0}; if (!n) sm_solid(&m, a->kind, z, u, rgb, sj_d(j, "glow", 0) != 0);
    }
    if (a->max_tris > 0 && m.ni / 3 > a->max_tris) { snprintf(g->error, sizeof g->error, "%ld triangles, over the limit of %ld", m.ni / 3, a->max_tris); snprintf(g->next, sizeof g->next, "use fewer balls and rings; a box has 12 triangles"); goto end; }
    ok = m.ni > 0 && sm_glb(&m, a->out);
    if (ok) snprintf(g->note, sizeof g->note, "%s, %ld triangles", a->kind, m.ni / 3); else { snprintf(g->error, sizeof g->error, "could not write %.200s", a->out); snprintf(g->next, sizeof g->next, "check the folder and the free space"); }
end:
    sj_free(j); free(m.v); free(m.ix);
    return ok;
}
