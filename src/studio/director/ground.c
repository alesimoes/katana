/* ---------- studio/director/ground.c: o chao de um lugar ----------
 * De um .glb saem a colisao (triangulos, em ladrilhos) e a malha de pontos onde uma pessoa consegue estar a partir do ponto de partida: degraus,
 * portas, terracos e andares, com marcas de rua e de vao para carro. A mesma malha escolhe posicoes, prova que os objetivos sao alcancaveis e
 * guia inimigos e o jogador automatico no jogo (data/director/godot/scripts/ground.gd le o mesmo arquivo).
 * Um lugar feito pelo estudio diz o que e solido em extras.world da raiz (docs/studio/world.md); de um modelo sem isso, vale a malha inteira. */
enum { DG_ROAD = 1, DG_CAR = 2, DG_WIDE = 4, DG_ROOF = 8, DG_NODES = 300000 };      /* CAR: cabe um carro; WIDE: cabe com folga; ROOF: coberto */
#define DG_TILE 32.0
typedef struct { float cell, x0, z0, spawn[3]; int w, h, nn, ntri; int *at, *link, *start, *comp; float *y; unsigned char *fl; StJ *info; } DrGround;      /* at: celula de cada ponto; link: 4 por ponto, -1 = nao passa */
typedef struct { float (*t)[9]; unsigned char *road; long n, cap; } DrTris;
static void dg_free(DrGround *g) { free(g->at); free(g->link); free(g->start); free(g->comp); free(g->y); free(g->fl); sj_free(g->info); memset(g, 0, sizeof *g); }
static void dg_tri(DrTris *s, const double *a, const double *b, const double *c, int road) {
    if (s->n == s->cap) { s->cap = s->cap * 2 + 1024; s->t = realloc(s->t, (size_t)s->cap * sizeof *s->t); s->road = realloc(s->road, (size_t)s->cap); if (!s->t || !s->road) abort(); }
    for (int k = 0; k < 3; k++) { s->t[s->n][k] = (float)a[k]; s->t[s->n][3 + k] = (float)b[k]; s->t[s->n][6 + k] = (float)c[k]; } s->road[s->n++] = (unsigned char)road;
}
static int dg_isroad(const char *w) { return strstr(w, "asphalt") || strstr(w, "road") || strstr(w, "street") || strstr(w, "gravel") || !strcmp(w, "dirt") || strstr(w, "paint"); }

/* ---- .glb: nos com matriz do mundo e malhas ---- */
typedef struct { char *f; size_t n, nbin; const uint8_t *bin; StJ *j, **nd, **ms, **ac, **bv, **mt; int nnd, nms, nac, nbv, nmt; double (*m)[12]; char *on; } DrGlb;      /* m: 3 x 4, linha a linha */
static StJ **dg_arr(const StJ *j, const char *k, int *n) { const StJ *a = sj_get(j, k); *n = a && a->t == SJ_ARR ? (int)sj_len(a) : 0; StJ **v = dr_new((size_t)*n, sizeof *v); int i = 0; for (StJ *c = *n ? a->kid : NULL; c; c = c->next) v[i++] = c; return v; }
static void dg_close(DrGlb *g) { free(g->f); sj_free(g->j); free(g->nd); free(g->ms); free(g->ac); free(g->bv); free(g->mt); free(g->m); free(g->on); memset(g, 0, sizeof *g); }
static void dg_mat(const StJ *n, double *o) {
    const StJ *m = sj_get(n, "matrix"); double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
    if (sj_len(m) == 16) { double v[16]; int i = 0; for (const StJ *c = m->kid; c; c = c->next) v[i++] = c->n; for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) o[r * 4 + c] = v[c * 4 + r]; return; }
    const struct { const char *k; double *d; int n; } K[3] = {{"translation", t, 3}, {"rotation", q, 4}, {"scale", s, 3}}; for (int k = 0; k < 3; k++) { const StJ *a = sj_get(n, K[k].k); int i = 0; if (sj_len(a) == K[k].n) for (const StJ *c = a->kid; c; c = c->next) K[k].d[i++] = c->n; }
    const double x = q[0], y = q[1], z = q[2], w = q[3], R[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)};
    for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) o[r * 4 + c] = R[r * 3 + c] * s[c]; o[r * 4 + 3] = t[r]; }
}
static void dg_mul(const double *a, const double *b, double *o) { for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) o[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + (c == 3 ? a[r * 4 + 3] : 0); }
static void dg_put(const double *m, const double *p, double *o) { for (int r = 0; r < 3; r++) o[r] = m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + m[r * 4 + 3]; }
static void dg_walk(DrGlb *g, int i, const double *up, int d) {
    if (i < 0 || i >= g->nnd || g->on[i] || d > 200) return; double l[12]; g->on[i] = 1; dg_mat(g->nd[i], l); dg_mul(up, l, g->m[i]);
    const StJ *k = sj_get(g->nd[i], "children"); for (const StJ *c = k ? k->kid : NULL; c; c = c->next) dg_walk(g, (int)c->n, g->m[i], d + 1);
}
static int dg_open(DrGlb *g, const char *path, char *er, size_t cap) {
    memset(g, 0, sizeof *g); g->f = stu_slurp(path, &g->n); if (!g->f) { snprintf(er, cap, "cannot read %.300s", path); return 0; }
    const uint8_t *b = (const uint8_t *)g->f; char e[200] = ""; if (g->n < 20 || sg_u32(b) != 0x46546c67 || sg_u32(b + 16) != 0x4e4f534a || sg_u32(b + 12) > g->n - 20) { snprintf(er, cap, "%.300s is not a .glb", path); dg_close(g); return 0; }
    const size_t jn = sg_u32(b + 12); if (!(g->j = sj_parse(g->f + 20, jn, e, sizeof e))) { snprintf(er, cap, "%.200s: %.150s", path, e); dg_close(g); return 0; }
    if (g->n >= 28 + jn) { g->bin = b + 28 + jn; g->nbin = sg_u32(b + 20 + jn); if (g->nbin > g->n - 28 - jn) g->nbin = g->n - 28 - jn; }
    g->nd = dg_arr(g->j, "nodes", &g->nnd); g->ms = dg_arr(g->j, "meshes", &g->nms); g->ac = dg_arr(g->j, "accessors", &g->nac); g->bv = dg_arr(g->j, "bufferViews", &g->nbv); g->mt = dg_arr(g->j, "materials", &g->nmt);
    g->m = dr_new((size_t)g->nnd, sizeof *g->m); g->on = dr_new((size_t)g->nnd, 1); static const double I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    const StJ *sc = sj_at(sj_get(g->j, "scenes"), (long)sj_d(g->j, "scene", 0)), *r = sj_get(sc, "nodes"); for (const StJ *c = r ? r->kid : NULL; c; c = c->next) dg_walk(g, (int)c->n, I, 0);
    return 1;
}
static const uint8_t *dg_acc(const DrGlb *g, int i, int comp, long *n, int *step, int *type) {      /* dados de um accessor, conferidos contra o fim do arquivo */
    if (i < 0 || i >= g->nac) return NULL; const StJ *a = g->ac[i]; const int v = (int)sj_d(a, "bufferView", -1); if (v < 0 || v >= g->nbv) return NULL; *type = (int)sj_d(a, "componentType", 0); *n = (long)sj_d(a, "count", 0);
    const int sz = *type == 5126 || *type == 5125 ? 4 : *type == 5123 || *type == 5122 ? 2 : 1; *step = (int)sj_d(g->bv[v], "byteStride", 0); if (*step <= 0) *step = sz * comp;
    const double at = sj_d(g->bv[v], "byteOffset", 0) + sj_d(a, "byteOffset", 0); if (at < 0 || *n < 1 || at + (double)(*n - 1) * *step + sz * comp > (double)g->nbin) return NULL; return g->bin + (size_t)at;
}
static void dg_mesh(const DrGlb *g, int node, DrTris *s, double *lo, double *hi) {      /* triangulos de um no em s (NULL: so a caixa) */
    const int mi = (int)sj_d(g->nd[node], "mesh", -1); if (mi < 0 || mi >= g->nms) return; const StJ *pr = sj_get(g->ms[mi], "primitives");
    for (const StJ *p = pr ? pr->kid : NULL; p; p = p->next) {
        long nv, ni = 0; int sv, si = 0, tv, ti = 0; if (sj_d(p, "mode", 4) != 4) continue; const uint8_t *v = dg_acc(g, (int)sj_d(sj_get(p, "attributes"), "POSITION", -1), 3, &nv, &sv, &tv); if (!v || tv != 5126) continue; const uint8_t *x = sj_get(p, "indices") ? dg_acc(g, (int)sj_d(p, "indices", -1), 1, &ni, &si, &ti) : NULL;
        const int mt = (int)sj_d(p, "material", -1); const StJ *mat = mt >= 0 && mt < g->nmt ? g->mt[mt] : NULL; char nm[80]; dr_slug(sj_s(sj_get(mat, "extras"), "surface", sj_s(mat, "name", "")), nm, sizeof nm); const int road = dg_isroad(nm);
        const long n = x ? ni : nv; double q[3][3];
        for (long i = 0; i + 2 < n; i += 3) { int ok = 1; for (int k = 0; k < 3; k++) { uint32_t id = (uint32_t)(i + k); if (x) { const uint8_t *e = x + (size_t)(i + k) * (size_t)si; id = ti == 5125 ? sg_u32(e) : ti == 5123 ? (uint32_t)(e[0] | e[1] << 8) : e[0]; } if (id >= (uint32_t)nv) { ok = 0; break; } float f[3]; memcpy(f, v + (size_t)id * (size_t)sv, 12); const double d[3] = {f[0], f[1], f[2]}; dg_put(g->m[node], d, q[k]); for (int c = 0; c < 3; c++) { if (q[k][c] < lo[c]) lo[c] = q[k][c]; if (q[k][c] > hi[c]) hi[c] = q[k][c]; } }
            if (ok && s) dg_tri(s, q[0], q[1], q[2], road); }
    }
}
/* forma simples de extras.world.colliders: ["box", centro, meias medidas, quaternio, superficie]; a casca convexa vira triangulos */
static void dg_collider(const StJ *c, const double *m, DrTris *s) {
    double v[10]; const char *sh = c->kid && c->kid->t == SJ_STR ? c->kid->s : ""; int n = 0; const StJ *q = c->kid ? c->kid->next : NULL; for (; q && n < 10; q = q->next) v[n++] = q->n; if (n < 10) return;
    const int road = q && q->t == SJ_STR && dg_isroad(q->s); const double x = v[3], y = v[4], z = v[5]; double p[20][3], w[20][3]; int np = 0; int f[32][3], nf = 0;
#define P(a, b, c_) (p[np][0] = (a), p[np][1] = (b), p[np][2] = (c_), np++)
#define F(a, b, c_) (f[nf][0] = (a), f[nf][1] = (b), f[nf][2] = (c_), nf++)
    int ring = 0; double rx[8], rz[8];
    if (!strcmp(sh, "gable")) { P(-x, -y, z); P(x, -y, z); P(0, y, z); P(-x, -y, -z); P(x, -y, -z); P(0, y, -z); F(0, 1, 2); F(4, 3, 5); F(1, 4, 5); F(1, 5, 2); F(3, 0, 2); F(3, 2, 5); F(3, 4, 1); F(3, 1, 0); }
    else if (!strcmp(sh, "wedge")) { P(-x, -y, -z); P(x, -y, -z); P(-x, y, z); P(x, y, z); P(-x, -y, z); P(x, -y, z); F(0, 2, 3); F(0, 3, 1); F(4, 5, 3); F(4, 3, 2); F(1, 3, 5); F(0, 4, 2); F(0, 1, 5); F(0, 5, 4); }
    else if (!strcmp(sh, "blob")) { P(0, y, 0); P(0, -y, 0); P(x, 0, 0); P(-x, 0, 0); P(0, 0, z); P(0, 0, -z); F(0, 4, 2); F(0, 3, 4); F(0, 5, 3); F(0, 2, 5); F(1, 2, 4); F(1, 4, 3); F(1, 3, 5); F(1, 5, 2); }
    else if (!strcmp(sh, "cylinder")) { ring = 8; for (int i = 0; i < 8; i++) { rx[i] = x * cos(i * M_PI / 4); rz[i] = z * sin(i * M_PI / 4); } }
    else if (!strcmp(sh, "quarter")) { ring = 8; rx[0] = -x; rz[0] = -z; for (int i = 0; i < 7; i++) { rx[i + 1] = -x + 2 * x * cos(i * M_PI / 12); rz[i + 1] = -z + 2 * z * sin(i * M_PI / 12); } }
    else if (!strcmp(sh, "box")) { ring = 4; const double X[4] = {-x, x, x, -x}, Z[4] = {-z, -z, z, z}; for (int i = 0; i < 4; i++) { rx[i] = X[i]; rz[i] = Z[i]; } }
    if (ring) { for (int e = 0; e < 2; e++) for (int i = 0; i < ring; i++) P(rx[i], e ? y : -y, rz[i]); for (int i = 0; i < ring; i++) { const int k = (i + 1) % ring; F(i, ring + i, ring + k); F(i, ring + k, k); } for (int i = 2; i < ring; i++) { F(0, i - 1, i); F(ring, ring + i, ring + i - 1); } }
#undef P
#undef F
    const double a = v[6], b = v[7], g = v[8], h = v[9], R[12] = {1 - 2 * (b * b + g * g), 2 * (a * b - h * g), 2 * (a * g + h * b), v[0], 2 * (a * b + h * g), 1 - 2 * (a * a + g * g), 2 * (b * g - h * a), v[1], 2 * (a * g - h * b), 2 * (b * g + h * a), 1 - 2 * (a * a + b * b), v[2]}; double M[12]; dg_mul(m, R, M);
    for (int i = 0; i < np; i++) dg_put(M, p[i], w[i]);
    for (int i = 0; i < nf; i++) dg_tri(s, w[f[i][0]], w[f[i][1]], w[f[i][2]], road);
}
/* triangulos solidos do lugar; spawn preenchido e 1 se o arquivo diz de onde se parte; info: pontos com nome */
static int dg_solid(const DrGlb *g, DrTris *s, double *spawn, StJ *info) {
    int has = 0, said = 0; double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < g->nnd; i++) if (g->on[i]) { const StJ *ex = sj_get(g->nd[i], "extras"), *w = sj_get(ex, "world"); const StJ *so = sj_get(ex, "solid");
        if (so) { said = 1; if (so->n) dg_mesh(g, i, s, lo, hi); }
        if (!w) continue;
        const StJ *c = sj_get(w, "colliders"), *sp = sj_get(w, "spawn"), *names = sj_get(w, "spots"); for (const StJ *q = c && c->t == SJ_ARR ? c->kid : NULL; q; q = q->next) if (q->t == SJ_ARR) { dg_collider(q, g->m[i], s); said = 1; }
        if (sj_len(sp) == 3) { const double d[3] = {sp->kid->n, sp->kid->next->n, sp->last->n}; dg_put(g->m[i], d, spawn); has = 1; }
        for (const StJ *q = names && names->t == SJ_OBJ ? names->kid : NULL; q; q = q->next) if (sj_len(q) >= 2) { double d[3] = {q->kid->n, sj_len(q) == 3 ? q->kid->next->n : 0, q->last->n}, o[3]; dg_put(g->m[i], d, o); StJ *a = sj_new(SJ_ARR); for (int k = 0; k < 3; k++) sj_push(a, sj_num(o[k])); sj_set(info, q->k, a); }
    }
    if (!said || !s->n) for (int i = 0; i < g->nnd; i++) if (g->on[i]) dg_mesh(g, i, s, lo, hi);
    return has;
}

/* ---- triangulos -> pontos ---- */
typedef struct { float lo, hi, y; int next; unsigned char fl; } DgSpan;      /* o que um triangulo ocupa numa celula; fl: 1 = da para pisar no centro dela, 2 = rua */
static int dg_clip(double (*p)[3], int n, int ax, double at, int less) {      /* corta o poligono convexo pelo plano */
    double o[12][3]; int k = 0; for (int i = 0; i < n; i++) { const double *a = p[i], *b = p[(i + 1) % n]; const double da = less ? at - a[ax] : a[ax] - at, db = less ? at - b[ax] : b[ax] - at; if (da >= 0 && k < 11) memcpy(o[k++], a, 24); if ((da >= 0) != (db >= 0) && k < 11) { const double t = da / (da - db); for (int c = 0; c < 3; c++) o[k][c] = a[c] + t * (b[c] - a[c]); k++; } }
    memcpy(p, o, (size_t)k * 24); return k;
}
static int dg_near(const DrGround *g, double x, double z, double y, int useful, double max, int flag, int comp) {      /* ponto mais perto; useful = 0: a altura nao importa */
    int best = -1; double bd = 1e18; const int r = (int)ceil(max / g->cell) + 1, cx = (int)floor((x - g->x0) / g->cell), cz = (int)floor((z - g->z0) / g->cell);
    for (int k = 0; k <= r; k++) { if (best >= 0 && (k - 1) * g->cell * (k - 1) * g->cell > bd) break; for (int dz = -k; dz <= k; dz++) for (int dx = -k; dx <= k; dx += abs(dz) == k ? 1 : 2 * k) {
        const int a = cx + dx, b = cz + dz; if (a >= 0 && b >= 0 && a < g->w && b < g->h) for (int i = g->start[b * g->w + a]; i < g->start[b * g->w + a + 1]; i++) { if (flag && !(g->fl[i] & flag)) continue; if (comp >= 0 && g->comp[i] != comp) continue; const double ex = g->x0 + (a + .5) * g->cell - x, ez = g->z0 + (b + .5) * g->cell - z, d = ex * ex + ez * ez + (useful ? 4 * (g->y[i] - y) * (g->y[i] - y) : 0.0001 * fabs(g->y[i])); if (d < bd) { bd = d; best = i; } }
        if (!k) break; } }
    return best >= 0 && bd <= max * max * (useful ? 4 : 1) + 1 ? best : -1;
}
static void dg_pos(const DrGround *g, int i, double *o) { o[0] = g->x0 + (g->at[i] % g->w + .5) * g->cell; o[1] = g->y[i]; o[2] = g->z0 + (g->at[i] / g->w + .5) * g->cell; }
static int dg_flood(const DrGround *g, int from, int mark, int *lab, int *q, int flag) { int a = 0, b = 0; lab[from] = mark; q[b++] = from; while (a < b) { const int i = q[a++]; for (int k = 0; k < 4; k++) { const int j = g->link[4 * i + k]; if (j >= 0 && lab[j] < 0 && (!flag || (g->fl[j] & flag))) { lab[j] = mark; q[b++] = j; } } } return b; }
static int dg_make(DrGround *g, const DrTris *s, const double *spawn, int has) {      /* 0 = nao ha onde pisar */
    double lo[2] = {1e18, 1e18}, hi[2] = {-1e18, -1e18}; for (long i = 0; i < s->n; i++) for (int k = 0; k < 9; k += 3) for (int c = 0; c < 2; c++) { const double v = s->t[i][k + 2 * c]; if (v < lo[c]) lo[c] = v; if (v > hi[c]) hi[c] = v; }
    if (!s->n) return 0; static const double C[] = {.25, .5, 1, 2, 3, 4, 6, 8, 12, 16}; int ci = 0; while (ci < 9 && (hi[0] - lo[0]) * (hi[1] - lo[1]) / (C[ci] * C[ci]) > DG_NODES) ci++; const double c = C[ci];
    g->cell = (float)c; g->x0 = (float)lo[0]; g->z0 = (float)lo[1]; g->w = (int)((hi[0] - lo[0]) / c) + 1; g->h = (int)((hi[1] - lo[1]) / c) + 1; const int nc = g->w * g->h; int *head = dr_new((size_t)nc, sizeof(int)); for (int i = 0; i < nc; i++) head[i] = -1;
    DgSpan *sp = NULL; int ns = 0, cap = 0;
    for (long i = 0; i < s->n; i++) {
        const float *t = s->t[i]; const double u[3] = {t[3] - t[0], t[4] - t[1], t[5] - t[2]}, v[3] = {t[6] - t[0], t[7] - t[1], t[8] - t[2]}, nx = u[1] * v[2] - u[2] * v[1], ny = u[2] * v[0] - u[0] * v[2], nz = u[0] * v[1] - u[1] * v[0], l = sqrt(nx * nx + ny * ny + nz * nz); if (l < 1e-9) continue; const int up = fabs(ny) / l > .64;
        const int a0 = (int)((fminf(t[0], fminf(t[3], t[6])) - g->x0) / c), a1 = (int)((fmaxf(t[0], fmaxf(t[3], t[6])) - g->x0) / c), b0 = (int)((fminf(t[2], fminf(t[5], t[8])) - g->z0) / c), b1 = (int)((fmaxf(t[2], fmaxf(t[5], t[8])) - g->z0) / c);
        for (int b = b0 < 0 ? 0 : b0; b <= b1 && b < g->h; b++) for (int a = a0 < 0 ? 0 : a0; a <= a1 && a < g->w; a++) {
            const double x = g->x0 + a * c, z = g->z0 + b * c; double p[12][3] = {{t[0], t[1], t[2]}, {t[3], t[4], t[5]}, {t[6], t[7], t[8]}}; int n = dg_clip(p, 3, 0, x, 0); if (n) n = dg_clip(p, n, 0, x + c, 1); if (n) n = dg_clip(p, n, 2, z, 0); if (n) n = dg_clip(p, n, 2, z + c, 1); if (!n) continue;
            if (ns == cap) { cap = cap * 2 + 4096; sp = realloc(sp, (size_t)cap * sizeof *sp); if (!sp) abort(); }
            DgSpan *o = &sp[ns]; *o = (DgSpan){1e30f, -1e30f, 0, head[b * g->w + a], (unsigned char)(s->road[i] ? 2 : 0)}; for (int k = 0; k < n; k++) { if (p[k][1] < o->lo) o->lo = (float)p[k][1]; if (p[k][1] > o->hi) o->hi = (float)p[k][1]; }
            if (up) { const double mx = x + c / 2, mz = z + c / 2; int in = 1, sg = 0; for (int k = 0; k < 3; k++) { const float *e = t + 3 * k, *f = t + 3 * ((k + 1) % 3); const double r = (f[0] - e[0]) * (mz - e[2]) - (f[2] - e[2]) * (mx - e[0]); if (r > 1e-7) { if (sg < 0) in = 0; sg = 1; } else if (r < -1e-7) { if (sg > 0) in = 0; sg = -1; } } if (in) { o->fl |= 1; o->y = (float)(t[1] - (nx * (mx - t[0]) + nz * (mz - t[2])) / ny); } }
            head[b * g->w + a] = ns++;
        }
    }
    const double lift = .5 + (c > .5 ? (c - .5) * .25 : 0), rise = .35 + .5 * (c - .25); const int rad = c < .6 ? (int)ceil((.3 - c / 2) / c) : 0; int nn = 0, ncap = 0, *lk; g->start = dr_new((size_t)nc + 1, sizeof(int));
    for (int i = 0; i < nc; i++) {
        g->start[i] = nn; float f[24]; unsigned char fr[24]; int nf = 0;
        for (int k = head[i]; k >= 0; k = sp[k].next) if (sp[k].fl & 1) { const float y = sp[k].y; const unsigned char r = sp[k].fl >> 1; int j = 0; while (j < nf && fabsf(f[j] - y) > .25f) j++; if (j < nf) { if (y > f[j]) f[j] = y; fr[j] |= r; } else if (nf < 24) { f[nf] = y; fr[nf++] = r; } }
        for (int j = 0; j < nf; j++) {
            int ok = 1; for (int dz = -rad; dz <= rad && ok; dz++) for (int dx = -rad; dx <= rad && ok; dx++) { const int a = i % g->w + dx, b = i / g->w + dz; if (a < 0 || b < 0 || a >= g->w || b >= g->h) continue; for (int k = head[b * g->w + a]; k >= 0 && ok; k = sp[k].next) ok = !(sp[k].hi > f[j] + lift && sp[k].lo < f[j] + 1.75); }
            if (!ok) continue; if (nn == ncap) { ncap = ncap * 2 + 4096; g->at = realloc(g->at, (size_t)ncap * sizeof(int)); g->y = realloc(g->y, (size_t)ncap * sizeof(float)); g->fl = realloc(g->fl, (size_t)ncap); if (!g->at || !g->y || !g->fl) abort(); }
            int roof = 0; for (int k = head[i]; k >= 0 && !roof; k = sp[k].next) roof = sp[k].lo >= f[j] + 1.75;
            g->at[nn] = i; g->y[nn] = f[j]; g->fl[nn++] = (unsigned char)((fr[j] ? DG_ROAD : 0) | (roof ? DG_ROOF : 0));
        }
    }
    g->start[nc] = nn; g->nn = nn; free(head); free(sp); if (!nn) return 0;
    lk = g->link = dr_new((size_t)nn * 4, sizeof(int)); static const int DX[4] = {1, 0, -1, 0}, DZ[4] = {0, 1, 0, -1};
    for (int i = 0; i < nn; i++) for (int k = 0; k < 4; k++) { const int a = g->at[i] % g->w + DX[k], b = g->at[i] / g->w + DZ[k]; int best = -1; if (a >= 0 && b >= 0 && a < g->w && b < g->h) for (int j = g->start[b * g->w + a]; j < g->start[b * g->w + a + 1]; j++) if (fabs(g->y[j] - g->y[i]) <= rise && (best < 0 || fabsf(g->y[j] - g->y[i]) < fabsf(g->y[best] - g->y[i]))) best = j; lk[4 * i + k] = best; }
    /* de onde se parte: o ponto do arquivo; sem ele, o meio da maior regiao */
    int *lab = dr_new((size_t)nn, sizeof(int)), *q = dr_new((size_t)nn, sizeof(int)), from = -1; for (int i = 0; i < nn; i++) lab[i] = -1;
    if (has) from = dg_near(g, spawn[0], spawn[2], spawn[1], 1, 6, 0, -1);
    if (from >= 0 && dg_flood(g, from, 0, lab, q, 0) < 40) { from = -1; for (int i = 0; i < nn; i++) lab[i] = -1; }
    if (from < 0) { int big = 0, id = 0, m = 0; for (int i = 0; i < nn; i++) if (lab[i] < 0) { const int k = dg_flood(g, i, m, lab, q, 0); if (k > big) big = k, id = m; m++; } double bd = 1e30; for (int i = 0; i < nn; i++) { if (lab[i] != id) { lab[i] = -1; continue; } lab[i] = 0; const double dx = g->at[i] % g->w - g->w / 2., dz = g->at[i] / g->w - g->h / 2., d = dx * dx + dz * dz; if (d < bd) bd = d, from = i; } }
    int *to = q, k = 0; for (int i = 0; i < nn; i++) to[i] = lab[i] == 0 ? k++ : -1;      /* so fica o que se alcanca a pe */
    { double o[3]; dg_pos(g, from, o); for (int i = 0; i < 3; i++) g->spawn[i] = (float)o[i]; }
    for (int i = 0; i < nn; i++) if (to[i] >= 0) { const int j = to[i]; g->at[j] = g->at[i]; g->y[j] = g->y[i]; g->fl[j] = g->fl[i]; for (int e = 0; e < 4; e++) { const int l = lk[4 * i + e]; lk[4 * j + e] = l < 0 ? -1 : to[l]; } }
    g->nn = k; free(lab); free(q); return k > 0;
}
static void dg_index(DrGround *g) {      /* celula -> pontos, vaos de carro e as regioes por onde um carro circula */
    const int nc = g->w * g->h; free(g->start); g->start = dr_new((size_t)nc + 1, sizeof(int)); for (int i = 0; i < g->nn; i++) g->start[g->at[i] + 1]++; for (int i = 0; i < nc; i++) g->start[i + 1] += g->start[i];
    static const struct { double r; int f; } R[2] = {{1.3, DG_CAR}, {2.4, DG_WIDE}};
    for (int e = 0; e < 2; e++) { const int r = (int)ceil((R[e].r - g->cell * .5) / g->cell); for (int i = 0; i < g->nn; i++) { int ok = 1; const int x = g->at[i] % g->w, z = g->at[i] / g->w; for (int dz = -r; dz <= r && ok; dz++) for (int dx = -r; dx <= r && ok; dx++) { const double d = sqrt(dx * dx + dz * dz) * g->cell; if (d > R[e].r + g->cell * .5) continue; const int a = x + dx, b = z + dz; ok = 0; if (a >= 0 && b >= 0 && a < g->w && b < g->h) for (int j = g->start[b * g->w + a]; j < g->start[b * g->w + a + 1] && !ok; j++) ok = fabs(g->y[j] - g->y[i]) <= .22 + .35 * d; } g->fl[i] = (unsigned char)(ok ? g->fl[i] | R[e].f : g->fl[i] & ~R[e].f); } }
    free(g->comp); g->comp = dr_new((size_t)g->nn, sizeof(int)); int *q = dr_new((size_t)g->nn, sizeof(int)), m = 0; for (int i = 0; i < g->nn; i++) g->comp[i] = -1; for (int i = 0; i < g->nn; i++) if ((g->fl[i] & DG_CAR) && g->comp[i] < 0) dg_flood(g, i, m++, g->comp, q, DG_CAR); free(q);
}

/* ---- arquivo .ground: cabecalho de 64 bytes, colisao em ladrilhos, pontos (docs/studio/director.md) ---- */
typedef struct { char magic[4]; uint32_t key; int32_t ntile, nfloat, nn; float cell, x0, z0; int32_t w, h, njson; float spawn[3]; int32_t zero[2]; } DgHead;
static const DrTris *g_dg_t; static double g_dg_x0, g_dg_z0;
static long dg_tileof(long i) { const float *t = g_dg_t->t[i]; const long a = (long)(((t[0] + t[3] + t[6]) / 3 - g_dg_x0) / DG_TILE), b = (long)(((t[2] + t[5] + t[8]) / 3 - g_dg_z0) / DG_TILE); return b * 100000 + a; }
static int dg_bytile(const void *a, const void *b) { const long p = *(const long *)a, q = *(const long *)b, x = dg_tileof(p), y = dg_tileof(q); return x < y ? -1 : x > y ? 1 : p < q ? -1 : p > q; }
static int dg_save(const DrGround *g, const DrTris *s, uint32_t key, const char *path) {
    long *o = dr_new((size_t)s->n, sizeof *o); for (long i = 0; i < s->n; i++) o[i] = i; g_dg_t = s; g_dg_x0 = g->x0; g_dg_z0 = g->z0; qsort(o, (size_t)s->n, sizeof *o, dg_bytile);
    StB tile = {0}, b = {0}, js = {0}; int nt = 0; for (long i = 0; i < s->n; ) { long e = i; const long t = dg_tileof(o[i]); while (e < s->n && dg_tileof(o[e]) == t) e++; const int32_t k = (int32_t)(e - i) * 9; sb_add(&tile, &k, 4); nt++; i = e; }
    sj_write(&js, g->info, -1); while (js.n & 3) sb_s(&js, " ");
    DgHead h; memset(&h, 0, sizeof h); memcpy(h.magic, "KGR1", 4); h.key = key; h.ntile = nt; h.nfloat = (int32_t)(s->n * 9); h.nn = g->nn; h.cell = g->cell; h.x0 = g->x0; h.z0 = g->z0; h.w = g->w; h.h = g->h; h.njson = (int32_t)js.n; memcpy(h.spawn, g->spawn, 12);
    sb_add(&b, &h, sizeof h); sb_add(&b, tile.p, tile.n); for (long i = 0; i < s->n; i++) sb_add(&b, s->t[o[i]], 36);
    sb_add(&b, g->at, (size_t)g->nn * 4); sb_add(&b, g->y, (size_t)g->nn * 4); sb_add(&b, g->link, (size_t)g->nn * 16); sb_add(&b, js.p, js.n); sb_add(&b, g->fl, (size_t)g->nn);
    const int ok = stu_save(path, b.p, b.n); free(o); free(tile.p); free(b.p); free(js.p); return ok;
}
static int dg_load(DrGround *g, const char *path, uint32_t key) {      /* 0 = nao existe ou e de outro modelo */
    memset(g, 0, sizeof *g); size_t n; char *f = stu_slurp(path, &n); DgHead h; if (!f) return 0; if (n < sizeof h || (memcpy(&h, f, sizeof h), memcmp(h.magic, "KGR1", 4)) || h.key != key || h.nn < 1 || h.w < 1 || h.h < 1 || h.ntile < 0 || h.nfloat < 0 || h.njson < 2) { free(f); return 0; }
    const size_t pts = sizeof h + (size_t)h.ntile * 4 + (size_t)h.nfloat * 4, nn = (size_t)h.nn; if (n != pts + nn * 25 + (size_t)h.njson) { free(f); return 0; }
    g->cell = h.cell; g->x0 = h.x0; g->z0 = h.z0; g->w = h.w; g->h = h.h; g->nn = h.nn; g->ntri = h.nfloat / 9; memcpy(g->spawn, h.spawn, 12); g->at = dr_new(nn, 4); g->y = dr_new(nn, 4); g->link = dr_new(nn, 16); g->fl = dr_new(nn, 1);
    const char *q = f + pts; memcpy(g->at, q, nn * 4); q += nn * 4; memcpy(g->y, q, nn * 4); q += nn * 4; memcpy(g->link, q, nn * 16); q += nn * 16; char er[200]; g->info = sj_parse(q, (size_t)h.njson, er, sizeof er); q += h.njson; memcpy(g->fl, q, nn); free(f); if (!g->info) g->info = sj_new(SJ_OBJ);
    for (size_t i = 0; i < nn; i++) { int ok = g->at[i] >= 0 && g->at[i] < g->w * g->h; for (int k = 0; k < 4; k++) ok = ok && g->link[i * 4 + k] >= -1 && g->link[i * 4 + k] < g->nn; if (!ok) { dg_free(g); return 0; } }      /* arquivo estragado: refaz */
    dg_index(g); return 1;
}
/* o chao de um lugar, do cache quando o modelo nao mudou. glb NULL: um piso liso, para jogar a historia antes de o lugar existir */
static int dr_ground(DrGround *g, const char *glb, const char *cache, char *er, size_t cap) {
    struct stat st; memset(&st, 0, sizeof st); if (glb && stat(glb, &st)) { snprintf(er, cap, "cannot read %.300s", glb); return 0; }
    const int64_t k[4] = {(int64_t)st.st_size, (int64_t)st.st_mtime, glb != NULL, 5}; const uint64_t hh = stu_hash(k, sizeof k); const uint32_t key = (uint32_t)(hh ^ hh >> 32); if (dg_load(g, cache, key)) return 1;
    DrTris s = {0}; double sp[3] = {0, 0, 0}; int has = 0, ok; memset(g, 0, sizeof *g); StJ *info = sj_new(SJ_OBJ);
    if (glb) { DrGlb m; if (!dg_open(&m, glb, er, cap)) { sj_free(info); return 0; } has = dg_solid(&m, &s, sp, info); dg_close(&m); }
    else { const double a[4][3] = {{-120, 0, -120}, {120, 0, -120}, {120, 0, 120}, {-120, 0, 120}}; dg_tri(&s, a[0], a[2], a[1], 1); dg_tri(&s, a[0], a[3], a[2], 1); }
    ok = dg_make(g, &s, sp, has); g->info = info; if (!ok) snprintf(er, cap, "%.300s has no floor where a person can stand", glb ? glb : "the ground");
    else { dg_index(g); if (!(ok = dg_save(g, &s, key, cache))) snprintf(er, cap, "cannot write %.300s", cache); g->ntri = (int)s.n; }
    free(s.t); free(s.road); if (!ok) dg_free(g); return ok;
}

/* ---- escolher um ponto ---- */
typedef struct { double p[64][3]; int n; } DrUsed;      /* pontos ja tomados num lugar, para nada nascer em cima de nada */
static uint64_t dr_seedof(const char *a, const char *b, int k) { uint64_t h = stu_hash(a, strlen(a)); h ^= stu_hash(b, strlen(b)) * 31 + (uint64_t)k * 7919; stu_rand(&h); return h; }
static int dg_choose(const DrGround *g, uint64_t seed, int car, const DrUsed *u, const double *around, double near_, double far_) {
    int best = -1; double bs = -1e18; const double ext = (g->w < g->h ? g->w : g->h) * g->cell; if (!around) { far_ = fmin(far_, ext * .45); near_ = fmin(near_, far_ * .3); } int big = -1; if (car) { int *c = dr_new((size_t)g->nn, sizeof(int)), bn = 0; for (int i = 0; i < g->nn; i++) if (g->comp[i] >= 0 && ++c[g->comp[i]] > bn) bn = c[g->comp[i]], big = g->comp[i]; free(c); if (big < 0) return -1; }
    const double cx = around ? around[0] : g->spawn[0], cy = around ? around[1] : g->spawn[1], cz = around ? around[2] : g->spawn[2];
    for (int t = 0; t < 6000; t++) {
        const int i = (int)(stu_rand(&seed) % (uint64_t)g->nn); if (car && g->comp[i] != big) continue; double p[3]; dg_pos(g, i, p); const double d = hypot(p[0] - cx, p[2] - cz); double s = (double)(stu_rand(&seed) & 1023) / 1023 * 2;
        s -= d < near_ ? (near_ - d) * 2 : d > far_ ? (d - far_) * .5 : 0; if (around) s -= fabs(p[1] - cy) * 3; if (car) s += g->fl[i] & DG_ROAD ? 8 : 0; else { s -= (g->fl[i] & DG_ROAD ? 4 : 0) + (!around && (g->fl[i] & DG_ROOF) ? 9 : 0); s += g->fl[i] & DG_CAR ? 2 : 0; }
        for (int k = 0; u && k < u->n; k++) { const double e = hypot(p[0] - u->p[k][0], p[2] - u->p[k][2]), w = car ? 7 : 2.5; if (e < w) s -= (w - e) * 6; } if (s > bs) bs = s, best = i;
    }
    return best;
}
static double dg_heading(const DrGround *g, int i) {      /* carro parado: o lado com mais rua livre a frente; graus em torno de Y, 0 = para -Z */
    double p[3], best = 0, bs = -1; dg_pos(g, i, p); for (int k = 0; k < 24; k++) { const double a = k * M_PI / 12; double s = 0; for (int e = -1; e <= 1; e += 2) for (double d = g->cell; d < 24; d += g->cell) { const int j = dg_near(g, p[0] - sin(a) * d * e, p[2] - cos(a) * d * e, 0, 0, g->cell * .6, DG_CAR, g->comp[i]); if (j < 0) break; s += e > 0 ? 1 : .6; s += g->fl[j] & DG_ROAD ? .5 : 0; } if (s > bs + 1e-6) bs = s, best = a * 180 / M_PI; }
    return best;
}
