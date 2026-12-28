/* ---------- studio/fivem/bnd.c: solidos de colisao ----------
 * Peca de veiculo: um solido convexo por malha do _col.glb (geometria com margem), ou um disco para as rodas. Cenario: qualquer malha, com
 * arvore de caixas. A raiz e sempre um conjunto (composite) com uma matriz por filho. */
typedef struct { int bone, mat, disc, bvh; float (*v)[3]; int nv; int (*t)[3]; int nt; uint64_t *tm; float lo[3], hi[3], c[3], cg[3], inert[3], vol, margin, mass; const char *name; } FvSol;      /* pontos em relacao ao osso; tm: material (e sala) de cada face, ou NULL para um so */
typedef struct { FvSol *s; int n, cap; } FvSols;
static const struct { const char *n; int i; } FB_MAT[] = {{"DEFAULT", 0}, {"CONCRETE", 1}, {"METAL_SOLID_SMALL", 55}, {"WOOD_SOLID_MEDIUM", 70}, {"PLASTIC", 86}, {"RUBBER", 93}, {"LEATHER", 109}, {"CAR_METAL", 116}, {"CAR_PLASTIC", 117}, {"CAR_SOFTTOP", 118}, {"CAR_GLASS_WEAK", 120}, {"CAR_GLASS_MEDIUM", 121}, {"CAR_GLASS_STRONG", 122}, {"CAR_GLASS_BULLETPROOF", 123}, {"CAR_GLASS_OPAQUE", 124}};
static int fb_mat(const char *n, int def) { for (size_t i = 0; i < sizeof FB_MAT / sizeof *FB_MAT; i++) if (!strcmp(FB_MAT[i].n, n)) return FB_MAT[i].i; return def; }
static void fb_free(FvSols *s) { for (int i = 0; i < s->n; i++) { free(s->s[i].v); free(s->s[i].t); free(s->s[i].tm); } free(s->s); memset(s, 0, sizeof *s); }
typedef struct { int k[3], i; } FbKey;
static int fb_cmp(const void *a, const void *b) { const FbKey *x = a, *y = b; for (int i = 0; i < 3; i++) if (x->k[i] != y->k[i]) return x->k[i] < y->k[i] ? -1 : 1; return x->i - y->i; }
/* volume, centro e inercia por unidade de massa (em volta do centro), por tetraedros; malha aberta ou fina demais usa a caixa */
static void fb_mass(FvSol *s) {
    double V = 0, c[3] = {0}, d[3] = {0}; const float *o = s->v[0]; double box = 1; for (int k = 0; k < 3; k++) box *= fmax(1e-3, s->hi[k] - s->lo[k]);
    for (int i = 0; i < s->nt; i++) { double p[3][3]; for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) p[j][k] = (double)s->v[s->t[i][j]][k] - o[k]; const double v = (p[0][0] * (p[1][1] * p[2][2] - p[1][2] * p[2][1]) - p[0][1] * (p[1][0] * p[2][2] - p[1][2] * p[2][0]) + p[0][2] * (p[1][0] * p[2][1] - p[1][1] * p[2][0])) / 6; V += v; for (int k = 0; k < 3; k++) { c[k] += v * (p[0][k] + p[1][k] + p[2][k]) / 4; d[k] += v / 10 * (p[0][k] * p[0][k] + p[1][k] * p[1][k] + p[2][k] * p[2][k] + p[0][k] * p[1][k] + p[1][k] * p[2][k] + p[0][k] * p[2][k]); } }
    if (V > .05 * box && V <= 1.001 * box) { double q[3]; for (int k = 0; k < 3; k++) { const double m = c[k] / V; s->cg[k] = (float)(m + o[k]); q[k] = fmax(1e-6, d[k] / V - m * m); } for (int k = 0; k < 3; k++) s->inert[k] = (float)(q[(k + 1) % 3] + q[(k + 2) % 3]); s->vol = (float)V; }
    else { double e[3]; for (int k = 0; k < 3; k++) { s->cg[k] = s->c[k]; e[k] = s->hi[k] - s->lo[k]; } for (int k = 0; k < 3; k++) s->inert[k] = (float)fmax(1e-5, (e[(k + 1) % 3] * e[(k + 1) % 3] + e[(k + 2) % 3] * e[(k + 2) % 3]) / 12); s->vol = (float)box; }
}
/* solda os pontos a 1 mm; uma malha por no do arquivo */
static void fb_solids(const FvSrc *g, const FvSkel *k, int vehicle, int bvh, FvSols *o, FvSay *s) {
    memset(o, 0, sizeof *o);
    for (int i = 0; i < g->np; i++) {
        const FvPrim *p = &g->p[i]; const FvXf id = fx_id(), *w = k ? &k->b[p->bone].w : &id; const FvMat *m = &g->m[p->mat]; const char *bn = k ? k->b[p->bone].name : ""; const int wheel = vehicle && !strncmp(bn, "wheel_", 6);
        FbKey *q = malloc(((size_t)p->nv + 1) * sizeof *q); int *to = malloc(((size_t)p->nv + 1) * sizeof *to); float (*v)[3] = malloc(((size_t)p->nv + 1) * sizeof *v); if (!q || !to || !v) abort(); int nv = 0;
        for (uint32_t j = 0; j < p->nv; j++) { fx_inv(w, p->v[j].p, v[j]); for (int a = 0; a < 3; a++) q[j].k[a] = (int)floorf(v[j][a] * 1000 + .5f); q[j].i = (int)j; }
        qsort(q, p->nv, sizeof *q, fb_cmp); float (*u)[3] = malloc(((size_t)p->nv + 1) * sizeof *u); if (!u) abort();
        for (uint32_t j = 0; j < p->nv; j++) { if (!j || memcmp(q[j].k, q[j - 1].k, sizeof q[j].k)) memcpy(u[nv++], v[q[j].i], 12); to[q[j].i] = nv - 1; }
        uint32_t t = 0; while (t < p->ni) {      /* corta em pedacos quando a malha passa do indice de 15 bits */
            if (o->n == o->cap) { o->cap = o->cap * 2 + 32; o->s = realloc(o->s, (size_t)o->cap * sizeof *o->s); if (!o->s) abort(); }
            FvSol *b = &o->s[o->n]; memset(b, 0, sizeof *b); int *re = malloc(((size_t)nv + 1) * sizeof *re); b->v = malloc(((size_t)nv + 1) * sizeof *b->v); b->t = malloc(((size_t)(p->ni - t) / 3 + 1) * sizeof *b->t); if (!re || !b->v || !b->t) abort(); for (int a = 0; a < nv; a++) re[a] = -1;
            for (; t < p->ni && b->nv < 32000 && b->nt < 32000; t += 3) { int a[3]; for (int c = 0; c < 3; c++) a[c] = to[p->ix[t + (uint32_t)c]]; if (a[0] == a[1] || a[1] == a[2] || a[0] == a[2]) continue; for (int c = 0; c < 3; c++) { if (re[a[c]] < 0) { re[a[c]] = b->nv; memcpy(b->v[b->nv++], u[a[c]], 12); } b->t[b->nt][c] = re[a[c]]; } b->nt++; }
            free(re); if (!b->nt) { free(b->v); free(b->t); memset(b, 0, sizeof *b); continue; }
            b->bone = p->bone; b->name = k ? bn : m->name; b->bvh = bvh; const int glass = !strncmp(bn, "window_", 7) || !strncmp(bn, "windscreen", 10); b->mat = fb_mat(m->col, wheel ? 93 : glass ? 121 : vehicle ? 116 : 0); b->margin = bvh ? .005f : .025f;
            for (int a = 0; a < 3; a++) { b->lo[a] = 1e9f; b->hi[a] = -1e9f; } for (int j = 0; j < b->nv; j++) for (int a = 0; a < 3; a++) { b->lo[a] = fminf(b->lo[a], b->v[j][a]); b->hi[a] = fmaxf(b->hi[a], b->v[j][a]); } for (int a = 0; a < 3; a++) b->c[a] = (b->lo[a] + b->hi[a]) / 2;
            if (wheel) { const float rr = fmaxf(b->hi[1] - b->lo[1], b->hi[2] - b->lo[2]) / 2, hw = (b->hi[0] - b->lo[0]) / 2; b->disc = 1; b->margin = hw; b->lo[1] = b->c[1] - rr; b->hi[1] = b->c[1] + rr; b->lo[2] = b->c[2] - rr; b->hi[2] = b->c[2] + rr; memcpy(b->cg, b->c, 12); b->vol = 3.14159265f * rr * rr * 2 * hw; b->inert[0] = rr * rr / 2; b->inert[1] = b->inert[2] = (3 * rr * rr + 4 * hw * hw) / 12; }
            else {
                fb_mass(b); if (!bvh) { float out = 0; for (int f = 0; f < b->nt; f++) { float e[3], h[3], n[3]; for (int a = 0; a < 3; a++) { e[a] = b->v[b->t[f][1]][a] - b->v[b->t[f][0]][a]; h[a] = b->v[b->t[f][2]][a] - b->v[b->t[f][0]][a]; } f3_cross(e, h, n); if (f3_norm(n) < 1e-9f) continue; for (int j = 0; j < b->nv; j++) { float d = 0; for (int a = 0; a < 3; a++) d += (b->v[j][a] - b->v[b->t[f][0]][a]) * n[a]; out = fmaxf(out, d); } }
                    if (out > .03f) fv_say(s, 1, "collision on %s: a solid is not convex (%.0f mm out); the game fills the hollow, so split it in convex pieces", bn[0] ? bn : m->name, out * 1000); if (b->nv > 255) fv_say(s, 1, "collision on %s: a solid with %d points; a few dozen are enough", bn[0] ? bn : m->name, b->nv); }
            }
            o->n++;
        }
        free(q); free(to); free(v); free(u);
    }
}
static void fb_base(FrOut *r, int b, uint32_t vft, int type, const float *lo, const float *hi, const float *c, const float *cg, const float *in, double vol, double margin, double rad, int mat, int refs) {
    fr_head(r, b, vft); fr_u8(r, b, 0x10, (unsigned)type); fr_f(r, b, 0x14, rad); fr_v3(r, b, 0x20, hi); fr_f(r, b, 0x2C, margin); fr_v3(r, b, 0x30, lo); fr_u32(r, b, 0x3C, (uint32_t)refs); fr_v3(r, b, 0x40, c); fr_u8(r, b, 0x4C, (unsigned)mat); fr_v3(r, b, 0x50, cg); fr_v3(r, b, 0x60, in); fr_f(r, b, 0x6C, vol);
}
/* ---- arvore de caixas: nos em pre-ordem, 16 bytes; folha = ate leaf itens seguidos ---- */
typedef struct { float lo[3], hi[3]; int id; } FbItem;
typedef struct { int16_t lo[3], hi[3], id, n; } FbNode;
typedef struct { FbNode *n; int nn; const float *c; float q[3]; int leaf, axis; } FbTree;
static int fb_ax; static int fb_icmp(const void *a, const void *b) { const FbItem *x = a, *y = b; const float p = x->lo[fb_ax] + x->hi[fb_ax], q = y->lo[fb_ax] + y->hi[fb_ax]; return p < q ? -1 : p > q ? 1 : x->id - y->id; }
static void fb_split(FbTree *t, FbItem *it, int at, int n) {
    const int me = t->nn++; float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; for (int i = at; i < at + n; i++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], it[i].lo[k]); hi[k] = fmaxf(hi[k], it[i].hi[k]); }
    for (int k = 0; k < 3; k++) { const float a = floorf((lo[k] - t->c[k]) / t->q[k]), b = ceilf((hi[k] - t->c[k]) / t->q[k]); t->n[me].lo[k] = (int16_t)fmaxf(-32767, a); t->n[me].hi[k] = (int16_t)fminf(32767, b); }
    if (n <= t->leaf) { t->n[me].id = (int16_t)(t->leaf == 1 ? it[at].id : at); t->n[me].n = (int16_t)n; return; }
    int ax = 0; for (int k = 1; k < 3; k++) if (hi[k] - lo[k] > hi[ax] - lo[ax]) ax = k; fb_ax = ax; qsort(it + at, (size_t)n, sizeof *it, fb_icmp);
    int h = n / 2; if (t->leaf > 1) h = (h + t->leaf - 1) / t->leaf * t->leaf; if (h >= n) h = n / 2; fb_split(t, it, at, h); fb_split(t, it, at + h, n - h); t->n[me].id = (int16_t)(t->nn - me); t->n[me].n = 0;
}
static int fb_bvh(FrOut *r, FbItem *it, int n, int leaf, const float *lo, const float *hi) {
    float c[3]; FbTree t = {.leaf = leaf, .c = c}; for (int k = 0; k < 3; k++) { c[k] = (lo[k] + hi[k]) / 2; t.q[k] = fmaxf(1e-6f, (hi[k] - lo[k]) / 2) / 32767; } t.n = calloc((size_t)n * 2 + 2, sizeof *t.n); if (!t.n) abort(); fb_split(&t, it, 0, n);
    const int room = leaf == 1 ? n * 2 + 1 : t.nn, b = fr_new(r, 0x80, 0), nb = fr_new(r, 16 * (size_t)room, 0), tb = fr_new(r, 16 * (size_t)(t.nn + 1), 0); fr_put(r, nb, 0, t.n, 16 * (size_t)t.nn); for (int i = t.nn; i < room; i++) fr_u16(r, nb, 16 * (size_t)i + 12, 1);
    int nt = 0; for (int i = 0; i < t.nn; ) { const int len = t.n[i].n ? 1 : (uint16_t)t.n[i].id; if (len > 127) { i++; continue; } fr_put(r, tb, 16 * (size_t)nt, &t.n[i], 12); fr_u16(r, tb, 16 * (size_t)nt + 12, (unsigned)i); fr_u16(r, tb, 16 * (size_t)nt + 14, (unsigned)(i + len)); nt++; i += len; }
    fr_ptr(r, b, 0, nb, 0); fr_u32(r, b, 8, (uint32_t)t.nn); fr_u32(r, b, 12, (uint32_t)room); fr_v3w(r, b, 0x20, lo, FR_NAN); fr_v3w(r, b, 0x30, hi, FR_NAN); fr_v3w(r, b, 0x40, c, FR_NAN); for (int k = 0; k < 3; k++) { fr_f(r, b, 0x50 + 4 * (size_t)k, 1 / t.q[k]); fr_f(r, b, 0x60 + 4 * (size_t)k, t.q[k]); } fr_u32(r, b, 0x5C, FR_NAN); fr_u32(r, b, 0x6C, FR_NAN); fr_list(r, b, 0x70, tb, 0, nt); free(t.n); return b;
}
/* encolhe o solido pela margem: cada ponto entra ate ficar a essa distancia de todas as faces dele. 0 = alguma face virou */
static int fb_shrink(const FvSol *s, float m, float (*o)[3]) {
    for (int v = 0; v < s->nv; v++) {
        float N[16][3]; int nn = 0; for (int f = 0; f < s->nt && nn < 16; f++) if (s->t[f][0] == v || s->t[f][1] == v || s->t[f][2] == v) { float a[3], b[3], n[3]; for (int k = 0; k < 3; k++) { a[k] = s->v[s->t[f][1]][k] - s->v[s->t[f][0]][k]; b[k] = s->v[s->t[f][2]][k] - s->v[s->t[f][0]][k]; } f3_cross(a, b, n); if (f3_norm(n) < 1e-9f) continue; int dup = 0; for (int j = 0; j < nn; j++) dup |= f3_dot(N[j], n) > .99f; if (!dup) memcpy(N[nn++], n, 12); }
        double A[3][4] = {{1e-3, 0, 0, 0}, {0, 1e-3, 0, 0}, {0, 0, 1e-3, 0}}; for (int j = 0; j < nn; j++) for (int a = 0; a < 3; a++) { for (int b = 0; b < 3; b++) A[a][b] += N[j][a] * N[j][b]; A[a][3] -= m * N[j][a]; }
        for (int a = 0; a < 3; a++) { int p = a; for (int b = a + 1; b < 3; b++) if (fabs(A[b][a]) > fabs(A[p][a])) p = b; for (int c = 0; c < 4; c++) { const double t = A[a][c]; A[a][c] = A[p][c]; A[p][c] = t; } for (int b = 0; b < 3; b++) if (b != a) { const double q = A[b][a] / A[a][a]; for (int c = a; c < 4; c++) A[b][c] -= q * A[a][c]; } }
        for (int a = 0; a < 3; a++) o[v][a] = s->v[v][a] + (float)(A[a][3] / A[a][a]);
    }
    for (int f = 0; f < s->nt; f++) { float e[2][3], h[2][3], n[2][3]; for (int k = 0; k < 3; k++) { e[0][k] = s->v[s->t[f][1]][k] - s->v[s->t[f][0]][k]; h[0][k] = s->v[s->t[f][2]][k] - s->v[s->t[f][0]][k]; e[1][k] = o[s->t[f][1]][k] - o[s->t[f][0]][k]; h[1][k] = o[s->t[f][2]][k] - o[s->t[f][0]][k]; } for (int j = 0; j < 2; j++) f3_cross(e[j], h[j], n[j]); if (f3_dot(n[0], n[1]) <= 0 && f3_dot(n[0], n[0]) > 1e-14f) return 0; }
    return 1;
}
static void fb_pack(const FvSol *s, const float (*v)[3], const float *q, FrOut *r, int b) { for (int i = 0; i < s->nv; i++) for (int k = 0; k < 3; k++) { const float x = (v[i][k] - s->c[k]) / q[k]; fr_u16(r, b, 6 * (size_t)i + 2 * (size_t)k, (unsigned)(int)fmaxf(-32767, fminf(32767, floorf(x + .5f))) & 0xFFFF); } }
typedef struct { int a, b, f, e; } FbEdge;
static int fb_ecmp(const void *a, const void *b) { const FbEdge *x = a, *y = b; return x->a != y->a ? x->a - y->a : x->b != y->b ? x->b - y->b : x->f - y->f; }
static int fb_one(FrOut *r, FvSol *s, int refs) {
    float lo[3], hi[3], d = 0; for (int k = 0; k < 3; k++) d += (s->hi[k] - s->c[k]) * (s->hi[k] - s->c[k]);
    if (s->disc) { const int b = fr_new(r, 0x80, 0); fb_base(r, b, 1080229960, 12, s->lo, s->hi, s->c, s->cg, s->inert, s->vol, s->margin, s->hi[1] - s->c[1], s->mat, refs); return b; }
    float (*sh)[3] = NULL; if (!s->bvh) { sh = malloc((size_t)s->nv * sizeof *sh); if (!sh) abort(); for (int k = 0; k < 3; k++) s->margin = fminf(s->margin, fmaxf(.001f, (s->hi[k] - s->lo[k]) / 4)); while (!fb_shrink(s, s->margin, sh)) { s->margin /= 2; if (s->margin < 1e-4f) { memcpy(sh, s->v, (size_t)s->nv * sizeof *sh); break; } } }
    for (int k = 0; k < 3; k++) { lo[k] = s->lo[k] - s->margin; hi[k] = s->hi[k] + s->margin; } int *ord = malloc((size_t)s->nt * sizeof *ord), tree = -1; if (!ord) abort(); for (int i = 0; i < s->nt; i++) ord[i] = i;
    if (s->bvh) { FbItem *it = malloc((size_t)s->nt * sizeof *it); if (!it) abort(); for (int i = 0; i < s->nt; i++) { it[i].id = i; for (int k = 0; k < 3; k++) { const float a = s->v[s->t[i][0]][k], b = s->v[s->t[i][1]][k], c = s->v[s->t[i][2]][k]; it[i].lo[k] = fminf(a, fminf(b, c)) - s->margin; it[i].hi[k] = fmaxf(a, fmaxf(b, c)) + s->margin; } } tree = fb_bvh(r, it, s->nt, 4, lo, hi); for (int i = 0; i < s->nt; i++) ord[i] = it[i].id; free(it); }
    const int b = fr_new(r, s->bvh ? 0x150 : 0x130, 0); fb_base(r, b, s->bvh ? 1080228536 : 1080226408, s->bvh ? 8 : 4, lo, hi, s->c, s->cg, s->inert, s->vol, s->margin, sqrtf(d) + s->margin, s->mat, refs);
    float q[3]; for (int k = 0; k < 3; k++) q[k] = fmaxf(1e-7f, (s->hi[k] - s->lo[k]) / 2 / 32767); const int vb = fr_new(r, 6 * (size_t)s->nv, 0), pb = fr_new(r, 16 * (size_t)s->nt, 0), mb = fr_new(r, 32, 0), ib = fr_new(r, (size_t)s->nt, 0); fb_pack(s, (const float (*)[3])s->v, q, r, vb); int nm = 1; if (!s->tm) fr_u32(r, mb, 0, (uint32_t)s->mat);
    else { uint64_t M[255]; nm = 0; for (int i = 0; i < s->nt; i++) { const uint64_t m = s->tm[ord[i]]; int k = 0; while (k < nm && M[k] != m) k++; if (k == nm) { if (nm == 255) k = 0; else { M[nm++] = m; fr_u32(r, mb, 8 * (size_t)k, (uint32_t)m); fr_u32(r, mb, 8 * (size_t)k + 4, (uint32_t)(m >> 32)); } } fr_u8(r, ib, (size_t)i, (unsigned)k); } }
    FbEdge *e = malloc((size_t)s->nt * 3 * sizeof *e); if (!e) abort();
    for (int i = 0; i < s->nt; i++) {
        const int *t = s->t[ord[i]]; float u[3], w[3], n[3]; for (int k = 0; k < 3; k++) { u[k] = s->v[t[1]][k] - s->v[t[0]][k]; w[k] = s->v[t[2]][k] - s->v[t[0]][k]; } f3_cross(u, w, n); const float ar = sqrtf(f3_dot(n, n)) / 2; uint32_t a; memcpy(&a, &ar, 4); fr_u32(r, pb, 16 * (size_t)i, a & ~7u);
        for (int k = 0; k < 3; k++) { const int x = t[k], y = t[(k + 1) % 3]; fr_u16(r, pb, 16 * (size_t)i + 4 + 2 * (size_t)k, (unsigned)x); fr_u16(r, pb, 16 * (size_t)i + 10 + 2 * (size_t)k, 0xFFFF); e[3 * i + k] = (FbEdge){x < y ? x : y, x < y ? y : x, i, k}; }
    }
    qsort(e, (size_t)s->nt * 3, sizeof *e, fb_ecmp); for (int i = 0; i + 1 < s->nt * 3; i++) if (e[i].a == e[i + 1].a && e[i].b == e[i + 1].b) { fr_u16(r, pb, 16 * (size_t)e[i].f + 10 + 2 * (size_t)e[i].e, (unsigned)e[i + 1].f); fr_u16(r, pb, 16 * (size_t)e[i + 1].f + 10 + 2 * (size_t)e[i + 1].e, (unsigned)e[i].f); i++; }
    free(e); free(ord);
    fr_u32(r, b, 0x84, (uint32_t)s->nv); fr_ptr(r, b, 0x88, pb, 0); fr_v3(r, b, 0x90, q); fr_v3(r, b, 0xA0, s->c); fr_ptr(r, b, 0xB0, vb, 0); fr_u32(r, b, 0xD0, (uint32_t)s->nv); fr_u32(r, b, 0xD4, (uint32_t)s->nt); fr_ptr(r, b, 0xF0, mb, 0); fr_ptr(r, b, 0x118, ib, 0); fr_u8(r, b, 0x120, (unsigned)nm);
    if (tree >= 0) fr_ptr(r, b, 0x130, tree, 0);
    if (sh) {      /* pontos encolhidos, e quais deles sao extremos em cada um dos 8 cantos: a busca do ponto mais longe do jogo */
        const int sb = fr_new(r, 6 * (size_t)s->nv, 0), oc = fr_new(r, 96, 0); fb_pack(s, (const float (*)[3])sh, q, r, sb); fr_ptr(r, b, 0x78, sb, 0); size_t at = 96;
        for (int o = 0; o < 8; o++) {
            const float g[3] = {o & 1 ? -1 : 1, o & 2 ? -1 : 1, o & 4 ? -1 : 1}; int n = 0; const size_t st = at;
            for (int i = 0; i < s->nv; i++) { int out = 0; for (int j = 0; j < s->nv && !out; j++) if (j != i) { int ge = 1, gt = 0; for (int k = 0; k < 3; k++) { const float dd = (sh[j][k] - sh[i][k]) * g[k]; ge &= dd >= 0; gt |= dd > 0; } out = ge && (gt || j < i); } if (!out) { fr_u32(r, oc, at, (uint32_t)i); at += 4; n++; } }
            fr_u32(r, oc, 4 * (size_t)o, (uint32_t)n); fr_ptr(r, oc, 32 + 8 * (size_t)o, oc, st);
        }
        fr_grow(r, oc, at + 32); fr_ptr(r, b, 0xC0, oc, 0); fr_ptr(r, b, 0xC8, oc, 32); free(sh);
    }
    return b;
}
/* o conjunto. frag: dentro de um .yft (sem mascaras por filho). cg: centro de massa ja pesado, ou NULL para calcular pelo volume */
static int fb_all(FrOut *r, FvSols *o, const FvSkel *k, int frag, const float *cg, const float *inert) {
    const int n = o->n, b = fr_new(r, 0xB0, 0), ch = fr_new(r, 8 * (size_t)n, 0), mx = fr_new(r, 64 * (size_t)n, 0), bx = fr_new(r, 32 * (size_t)n, 0), fl = frag ? -1 : fr_new(r, 8 * (size_t)n, 0); float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, c[3], g[3] = {0}, in[3] = {0}, d = 0; double V = 0; FbItem *it = calloc((size_t)n, sizeof *it); if (!it) abort();
    for (int i = 0; i < n; i++) {
        FvSol *s = &o->s[i]; const FvXf id = fx_id(), *w = k ? &k->b[s->bone].w : &id; fr_ptr(r, ch, 8 * (size_t)i, fb_one(r, s, frag ? 2 : 1), 0);
        for (int a = 0; a < 4; a++) { fr_v3(r, mx, 64 * (size_t)i + 16 * (size_t)a, a < 3 ? w->r[a] : w->t); fr_u32(r, mx, 64 * (size_t)i + 16 * (size_t)a + 12, frag ? FR_INF : a == 1 || a == 2 ? 1 : 0); }
        const float e = s->disc ? 0 : s->margin; float l[3], h[3]; for (int a = 0; a < 3; a++) { l[a] = s->lo[a] - e; h[a] = s->hi[a] + e; } fr_v3(r, bx, 32 * (size_t)i, l); fr_u32(r, bx, 32 * (size_t)i + 12, 1); fr_v3(r, bx, 32 * (size_t)i + 16, h); fr_f(r, bx, 32 * (size_t)i + 28, s->margin);
        it[i].id = i; for (int a = 0; a < 3; a++) { it[i].lo[a] = 1e9f; it[i].hi[a] = -1e9f; } for (int q = 0; q < 8; q++) { float p[3] = {q & 1 ? h[0] : l[0], q & 2 ? h[1] : l[1], q & 4 ? h[2] : l[2]}; fx_ap(w, p, p); for (int a = 0; a < 3; a++) { it[i].lo[a] = fminf(it[i].lo[a], p[a]); it[i].hi[a] = fmaxf(it[i].hi[a], p[a]); } }
        for (int a = 0; a < 3; a++) { lo[a] = fminf(lo[a], it[i].lo[a]); hi[a] = fmaxf(hi[a], it[i].hi[a]); } float p[3]; fx_ap(w, s->cg, p); for (int a = 0; a < 3; a++) g[a] += p[a] * s->vol; V += s->vol;
        if (!frag) { fr_u32(r, fl, 8 * (size_t)i, 62); fr_u32(r, fl, 8 * (size_t)i + 4, 0x40 | 0x80 | 0x200 | 0x400 | 0x2000 | 0x10000 | 0x20000 | 0x200000 | 0x400000 | 0x800000 | 0x1000000); }
    }
    for (int a = 0; a < 3; a++) { g[a] = (float)(g[a] / V); c[a] = (lo[a] + hi[a]) / 2; d += (hi[a] - c[a]) * (hi[a] - c[a]); }
    for (int a = 0; a < 3; a++) { const float x = hi[(a + 1) % 3] - lo[(a + 1) % 3], y = hi[(a + 2) % 3] - lo[(a + 2) % 3]; in[a] = (x * x + y * y) / 12; }
    fb_base(r, b, 1080212136, 10, lo, hi, c, cg ? cg : g, inert ? inert : in, V, 0, sqrtf(d), 0, frag ? 2 : 1); fr_ptr(r, b, 0x70, ch, 0); fr_ptr(r, b, 0x78, mx, 0); fr_ptr(r, b, 0x80, mx, 0); fr_ptr(r, b, 0x88, bx, 0); if (fl >= 0) { fr_ptr(r, b, 0x90, fl, 0); fr_ptr(r, b, 0x98, fl, 0); } fr_u16(r, b, 0xA0, (unsigned)n); fr_u16(r, b, 0xA2, (unsigned)n);
    if (n > 5) fr_ptr(r, b, 0xA8, fb_bvh(r, it, n, 1, lo, hi), 0);
    free(it); return b;
}
