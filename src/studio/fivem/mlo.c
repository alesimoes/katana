/* ---------- studio/fivem/mlo.c: uma construcao vira interior (MLO) ----------
 * Entra o .glb de StudioWorld: a malha, os comodos (extras.world.spaces), os vaos (openings), os solidos (colliders) e as portas (nos door_N).
 * A malha e cortada pela caixa de cada comodo: cada sala fica com o seu desenho, e o resto (fachada, telhado, terreno) e a casca de fora, um
 * objeto comum do mapa que se ve de longe. O interior todo fica nas coordenadas da construcao; so o .ymap sabe onde ela esta no mundo. */
#define FVI_GROW .06f      /* a caixa do comodo entra na parede: menos que a metade da parede interna e da laje, entao duas salas nao se tocam */
typedef struct { char name[32]; float lo[3], hi[3]; int floor, levels, faces; } FviRoom;
typedef struct { int from, to, door, lift; float c[4][3]; } FviHole;
typedef struct { FvSrc s; float lo[3], hi[3]; int lift; } FviLeaf;
typedef struct { int leaf, hole; float at[3], yaw; } FviDoor;
typedef struct { float p[3][3]; uint64_t mat; } FviTri;
typedef struct { FviTri *t; int n, cap; } FviTris;
typedef struct { float p[3], range, cd; int room; } FviLamp;      /* lampada do .glb (KHR_lights_punctual) */
typedef struct {
    FvSrc g, part[FVM_ROOMS]; FviRoom r[FVM_ROOMS]; int nr; FviHole *h; int nh; FviLeaf leaf[64]; int nl; FviDoor *d; int nd; FviTris col[FVM_ROOMS]; FviLamp *la; int nla; float spawn[3], lo[3], hi[3]; double area;
} FviPlan;
typedef struct { double x, y, z, yaw; } FviAt;      /* yaw em radianos */
typedef struct { FvVx v[16]; int n, room; } FviPoly;
#define FVI_POLYS 2048
static void fvi_free(FviPlan *p) { for (int i = 0; i < FVM_ROOMS; i++) { p->part[i].m = NULL; fs_free(&p->part[i]); free(p->col[i].t); } for (int i = 0; i < p->nl; i++) { p->leaf[i].s.m = NULL; fs_free(&p->leaf[i].s); } fs_free(&p->g); free(p->h); free(p->d); free(p->la); memset(p, 0, sizeof *p); }
static double fvi_area(const float *a, const float *b, const float *c) { float u[3], w[3], n[3]; for (int k = 0; k < 3; k++) { u[k] = b[k] - a[k]; w[k] = c[k] - a[k]; } f3_cross(u, w, n); return sqrtf(f3_dot(n, n)) / 2; }
static void fvi_zero(float *lo, float *hi) { for (int k = 0; k < 3; k++) { lo[k] = 1e9f; hi[k] = -1e9f; } }
static void fvi_wide(float *lo, float *hi, const float *p) { for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], p[k]); hi[k] = fmaxf(hi[k], p[k]); } }
static int fvi_in(const float *lo, const float *hi, const float *p, float e) { for (int k = 0; k < 3; k++) if (p[k] < lo[k] - e || p[k] > hi[k] + e) return 0; return 1; }
static int fvi_where(const FviPlan *p, const float *q) { for (int i = 1; i < p->nr; i++) if (fvi_in(p->r[i].lo, p->r[i].hi, q, FVI_GROW)) return i; return 0; }
static void fvi_turn(double a, const float *p, float *o) { const float c = (float)cos(a), s = (float)sin(a), x = p[0], y = p[1]; o[0] = c * x - s * y; o[1] = s * x + c * y; o[2] = p[2]; }

/* ---- corte: um poligono convexo contra as caixas das salas ---- */
static void fvi_half(const FviPoly *p, int ax, float at, float sg, FviPoly *o) {      /* o lado em que sg * (x - at) >= 0 */
    o->n = 0; o->room = p->room;
    for (int i = 0; i < p->n; i++) {
        const FvVx *a = &p->v[i], *b = &p->v[(i + 1) % p->n]; const float da = sg * (a->p[ax] - at), db = sg * (b->p[ax] - at); if (da >= 0 && o->n < 16) o->v[o->n++] = *a;
        if (((da > 0 && db < 0) || (da < 0 && db > 0)) && o->n < 16) { FvVx *q = &o->v[o->n++]; const float t = da / (da - db); for (int k = 0; k < 3; k++) { q->p[k] = a->p[k] + t * (b->p[k] - a->p[k]); q->n[k] = a->n[k] + t * (b->n[k] - a->n[k]); q->t[k] = a->t[k] + t * (b->t[k] - a->t[k]); } q->p[ax] = at; q->t[3] = a->t[3]; for (int k = 0; k < 2; k++) q->uv[k] = a->uv[k] + t * (b->uv[k] - a->uv[k]); f3_norm(q->n); f3_norm(q->t); }
    }
    double s = 0; for (int i = 2; i < o->n; i++) s += fvi_area(o->v[0].p, o->v[i - 1].p, o->v[i].p); if (o->n < 3 || s < 1e-9) o->n = 0;
}
/* devolve os pedacos em out, cada um com a sua sala (0 = fora de todas) */
static int fvi_carve(const FviPlan *p, const FvVx *a, const FvVx *b, const FvVx *c, FviPoly *out) {
    static FviPoly rest[FVI_POLYS], tmp[FVI_POLYS]; int nr = 1, no = 0; rest[0].v[0] = *a; rest[0].v[1] = *b; rest[0].v[2] = *c; rest[0].n = 3; rest[0].room = 0;
    for (int k = 1; k < p->nr && nr; k++) {
        float L[3], H[3]; for (int x = 0; x < 3; x++) { L[x] = p->r[k].lo[x] - FVI_GROW; H[x] = p->r[k].hi[x] + FVI_GROW; } int m = 0;
        for (int i = 0; i < nr; i++) {
            float lo[3], hi[3]; fvi_zero(lo, hi); for (int v = 0; v < rest[i].n; v++) fvi_wide(lo, hi, rest[i].v[v].p); int far = 0; for (int x = 0; x < 3; x++) far |= lo[x] >= H[x] || hi[x] <= L[x];
            if (far || m + 7 > FVI_POLYS / 2 || no >= FVI_POLYS / 2) { tmp[m++] = rest[i]; continue; }
            FviPoly in = rest[i], q; const int m0 = m; for (int s = 0; s < 6 && in.n; s++) { const float at = s & 1 ? H[s / 2] : L[s / 2], sg = s & 1 ? -1 : 1; if (s & 1 ? hi[s / 2] <= at : lo[s / 2] >= at) continue; fvi_half(&in, s / 2, at, -sg, &q); if (q.n) tmp[m++] = q; fvi_half(&in, s / 2, at, sg, &q); in = q; }
            if (in.n) { in.room = k; out[no++] = in; } else { m = m0; tmp[m++] = rest[i]; }
        }
        memcpy(rest, tmp, (size_t)m * sizeof *rest); nr = m;
    }
    for (int i = 0; i < nr && no < FVI_POLYS; i++) out[no++] = rest[i]; return no;
}
typedef struct { FvPrim p; uint32_t cv, ci, *to; } FviPrim;
static uint32_t fvi_vx(FviPrim *o, const FvVx *v) { if (o->p.nv == o->cv) { o->cv = o->cv * 2 + 64; o->p.v = realloc(o->p.v, o->cv * sizeof *o->p.v); if (!o->p.v) abort(); } o->p.v[o->p.nv] = *v; return o->p.nv++; }
static void fvi_ix(FviPrim *o, uint32_t a, uint32_t b, uint32_t c) { if (o->p.ni + 3 > o->ci) { o->ci = o->ci * 2 + 96; o->p.ix = realloc(o->p.ix, o->ci * sizeof *o->p.ix); if (!o->p.ix) abort(); } o->p.ix[o->p.ni++] = a; o->p.ix[o->p.ni++] = b; o->p.ix[o->p.ni++] = c; }
static void fvi_push(FvSrc *g, const FvPrim *p) { if (g->np == g->cp) { g->cp = g->cp * 2 + 32; g->p = realloc(g->p, (size_t)g->cp * sizeof *g->p); if (!g->p) abort(); } g->p[g->np++] = *p; }
static void fvi_split(FviPlan *p, const FvPrim *q, FviPoly *buf) {      /* uma malha para as salas em que ela esta */
    FviPrim o[FVM_ROOMS]; memset(o, 0, sizeof o);
    for (uint32_t t = 0; t + 2 < q->ni; t += 3) {
        const uint32_t *ix = q->ix + t; const FvVx *v[3] = {&q->v[ix[0]], &q->v[ix[1]], &q->v[ix[2]]}; const double ar = fvi_area(v[0]->p, v[1]->p, v[2]->p); if (ar < 1e-9) continue; p->area += ar;
        const int n = fvi_carve(p, v[0], v[1], v[2], buf);
        for (int i = 0; i < n; i++) {
            const FviPoly *y = &buf[i]; FviPrim *x = &o[y->room]; uint32_t id[16];
            if (n == 1) { if (!x->to) { x->to = malloc(((size_t)q->nv + 1) * 4); if (!x->to) abort(); memset(x->to, 255, ((size_t)q->nv + 1) * 4); } for (int c = 0; c < 3; c++) { if (x->to[ix[c]] == UINT32_MAX) x->to[ix[c]] = fvi_vx(x, v[c]); id[c] = x->to[ix[c]]; } fvi_ix(x, id[0], id[1], id[2]); continue; }
            for (int c = 0; c < y->n; c++) id[c] = fvi_vx(x, &y->v[c]); for (int c = 2; c < y->n; c++) if (fvi_area(y->v[0].p, y->v[c - 1].p, y->v[c].p) > 1e-10) fvi_ix(x, id[0], id[c - 1], id[c]);
        }
    }
    for (int i = 0; i < p->nr; i++) { free(o[i].to); if (!o[i].p.ni) { free(o[i].p.v); free(o[i].p.ix); continue; } o[i].p.mat = q->mat; o[i].p.uv = q->uv; o[i].p.tan = q->tan; fvi_push(&p->part[i], &o[i].p); }
}

/* ---- colisao: os solidos do .glb em triangulos; o que e piso leva o numero da sala, e e por ele que o jogo sabe onde o jogador esta ---- */
static int fvi_surface(const char *s) {      /* o material do jogo de cada superficie: som de passo, marca de tiro */
    static const struct { const char *s; int id; } T[] = {{"soil", 43}, {"grass", 47}, {"rock", 9}, {"asphalt", 4}, {"concrete", 1}, {"stone", 9}, {"plaster", 101}, {"brick", 13}, {"ceramic", 81}, {"metal", 55}, {"wood", 70}, {"glass", 112}, {"fabric", 100}, {"plastic", 86}, {"rubber", 93}};
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(s, T[i].s)) return T[i].id; return 0;
}
static void fvi_tri(FviTris *o, const float *a, const float *b, const float *c, uint64_t mat) { if (fvi_area(a, b, c) < 1e-7) return; if (o->n == o->cap) { o->cap = o->cap * 2 + 256; o->t = realloc(o->t, (size_t)o->cap * sizeof *o->t); if (!o->t) abort(); } FviTri *t = &o->t[o->n++]; memcpy(t->p[0], a, 12); memcpy(t->p[1], b, 12); memcpy(t->p[2], c, 12); t->mat = mat; }
static void fvi_solid(FviPlan *p, const float *a, const float *b, const float *c, int mat, FviPoly *buf) {
    float u[3], w[3], n[3], mid[3]; for (int k = 0; k < 3; k++) { u[k] = b[k] - a[k]; w[k] = c[k] - a[k]; mid[k] = (a[k] + b[k] + c[k]) / 3; } f3_cross(u, w, n); if (f3_norm(n) < 1e-9f) return;
    if (n[2] < .5f) { fvi_tri(&p->col[fvi_where(p, mid)], a, b, c, (uint64_t)mat); return; }
    FvVx v[3]; memset(v, 0, sizeof v); memcpy(v[0].p, a, 12); memcpy(v[1].p, b, 12); memcpy(v[2].p, c, 12); const int m = fvi_carve(p, &v[0], &v[1], &v[2], buf);
    for (int i = 0; i < m; i++) { const int r = buf[i].room; for (int j = 2; j < buf[i].n; j++) fvi_tri(&p->col[r], buf[i].v[0].p, buf[i].v[j - 1].p, buf[i].v[j].p, (uint64_t)mat | (uint64_t)r << 16); p->r[r].faces++; }
}
static void fvi_shape(FviPlan *p, const StJ *q, FviPoly *buf) {      /* [forma, centro, meias medidas, quaternio, superficie], em glTF */
    double v[10]; for (int i = 0; i < 10; i++) { const StJ *x = sj_at(q, i + 1); if (!x) return; v[i] = x->n; } const char *sh = sj_at(q, 0) && sj_at(q, 0)->s ? sj_at(q, 0)->s : "box", *sf = sj_at(q, 11) && sj_at(q, 11)->s ? sj_at(q, 11)->s : ""; if (!strcmp(sf, "water") || !strcmp(sf, "foliage")) return;
    float P[32][3]; int F[60][3], np = 0, nf = 0; const float x = (float)v[3], y = (float)v[4], z = (float)v[5];
#define FVI_P(a, b, c) (P[np][0] = (a), P[np][1] = (b), P[np][2] = (c), np++)
#define FVI_F(a, b, c) (F[nf][0] = (a), F[nf][1] = (b), F[nf][2] = (c), nf++)
#define FVI_Q(a, b, c, d) (FVI_F(a, b, c), FVI_F(a, c, d))
    if (!strcmp(sh, "cylinder")) { for (int i = 0; i < 12; i++) { const float a = (float)i * .52359878f; FVI_P(cosf(a) * x, -y, sinf(a) * z); FVI_P(cosf(a) * x, y, sinf(a) * z); } for (int i = 0; i < 12; i++) { const int a = 2 * i, b = 2 * ((i + 1) % 12); FVI_Q(a, a + 1, b + 1, b); if (i > 1) { FVI_F(0, 2 * i - 2, 2 * i); FVI_F(1, 2 * i + 1, 2 * i - 1); } } }
    else if (!strcmp(sh, "blob")) { FVI_P(x, 0, 0); FVI_P(-x, 0, 0); FVI_P(0, y, 0); FVI_P(0, -y, 0); FVI_P(0, 0, z); FVI_P(0, 0, -z); for (int i = 0; i < 8; i++) { const int a = i & 1, b = 2 + (i >> 1 & 1), c = 4 + (i >> 2); if ((a + b + c) & 1) FVI_F(a, c, b); else FVI_F(a, b, c); } }
    else if (!strcmp(sh, "gable")) { FVI_P(-x, -y, z); FVI_P(x, -y, z); FVI_P(0, y, z); FVI_P(-x, -y, -z); FVI_P(x, -y, -z); FVI_P(0, y, -z); FVI_F(0, 1, 2); FVI_F(4, 3, 5); FVI_Q(1, 4, 5, 2); FVI_Q(3, 0, 2, 5); FVI_Q(3, 4, 1, 0); }
    else if (!strcmp(sh, "wedge")) { FVI_P(-x, -y, -z); FVI_P(x, -y, -z); FVI_P(-x, -y, z); FVI_P(x, -y, z); FVI_P(-x, y, z); FVI_P(x, y, z); FVI_Q(0, 4, 5, 1); FVI_Q(2, 3, 5, 4); FVI_F(0, 2, 4); FVI_F(1, 5, 3); FVI_Q(0, 1, 3, 2); }
    else { for (int i = 0; i < 8; i++) FVI_P(i & 1 ? x : -x, i & 2 ? y : -y, i & 4 ? z : -z); FVI_Q(1, 3, 7, 5); FVI_Q(0, 4, 6, 2); FVI_Q(2, 6, 7, 3); FVI_Q(0, 1, 5, 4); FVI_Q(4, 5, 7, 6); FVI_Q(0, 2, 3, 1); }
#undef FVI_P
#undef FVI_F
#undef FVI_Q
    const double X = v[6], Y = v[7], Z = v[8], W = v[9]; const double R[3][3] = {{1 - 2 * (Y * Y + Z * Z), 2 * (X * Y + Z * W), 2 * (X * Z - Y * W)}, {2 * (X * Y - Z * W), 1 - 2 * (X * X + Z * Z), 2 * (Y * Z + X * W)}, {2 * (X * Z + Y * W), 2 * (Y * Z - X * W), 1 - 2 * (X * X + Y * Y)}};
    for (int i = 0; i < np; i++) { double w[3]; for (int k = 0; k < 3; k++) w[k] = v[k] + P[i][0] * R[0][k] + P[i][1] * R[1][k] + P[i][2] * R[2][k]; P[i][0] = (float)w[0]; P[i][1] = (float)-w[2]; P[i][2] = (float)w[1]; }
    const int mat = fvi_surface(sf); for (int i = 0; i < nf; i++) fvi_solid(p, P[F[i][0]], P[F[i][1]], P[F[i][2]], mat, buf);
}
/* junta os triangulos em solidos do formato: pontos iguais a 1 mm viram um so */
static void fvi_mesh(const FviTris *t, int box, FvSols *o) {
    for (int at = 0; at < t->n;) {
        const int n = t->n - at < 10000 ? t->n - at : 10000; FbKey *q = malloc((size_t)n * 3 * sizeof *q); FvSol b; memset(&b, 0, sizeof b); b.v = malloc((size_t)n * 3 * sizeof *b.v); b.t = malloc((size_t)n * sizeof *b.t); b.tm = malloc((size_t)n * sizeof *b.tm); int *to = malloc((size_t)n * 3 * sizeof *to); if (!q || !b.v || !b.t || !b.tm || !to) abort();
        for (int i = 0; i < 3 * n; i++) { const float *p = t->t[at + i / 3].p[i % 3]; for (int k = 0; k < 3; k++) q[i].k[k] = (int)floorf(p[k] * 1000 + .5f); q[i].i = i; } qsort(q, (size_t)n * 3, sizeof *q, fb_cmp); fvi_zero(b.lo, b.hi);
        for (int i = 0; i < 3 * n; i++) { if (!i || memcmp(q[i].k, q[i - 1].k, sizeof q[i].k)) { const float *p = t->t[at + q[i].i / 3].p[q[i].i % 3]; memcpy(b.v[b.nv++], p, 12); fvi_wide(b.lo, b.hi, p); } to[q[i].i] = b.nv - 1; }
        for (int i = 0; i < n; i++) { const int *c = to + 3 * i; if (c[0] == c[1] || c[1] == c[2] || c[0] == c[2]) continue; memcpy(b.t[b.nt], c, 12); b.tm[b.nt++] = t->t[at + i].mat; } free(q); free(to); at += n; if (!b.nt) { free(b.v); free(b.t); free(b.tm); continue; }
        for (int k = 0; k < 3; k++) b.c[k] = (b.lo[k] + b.hi[k]) / 2; b.bvh = !box; b.margin = box ? .02f : .005f; b.mat = (int)(b.tm[0] & 255); b.name = ""; fb_mass(&b);
        if (o->n == o->cap) { o->cap = o->cap * 2 + 32; o->s = realloc(o->s, (size_t)o->cap * sizeof *o->s); if (!o->s) abort(); } o->s[o->n++] = b;
    }
}

/* ---- leitura da construcao ---- */
static float fvi_num(const StJ *a, int i) { const StJ *x = sj_at(a, i); return x ? (float)x->n : 0; }
static int fvi_rooms(FviPlan *p, const StJ *sp, FvSay *s) {      /* a escada e o elevador de todos os andares sao uma sala so, de alto a baixo */
    int left = 0, kind = 0; p->nr = 1; snprintf(p->r[0].name, 32, "limbo");
    for (const StJ *q = sp ? sp->kid : NULL; q; q = q->next) {
        const char *ty = sj_at(q, 0) && sj_at(q, 0)->s ? sj_at(q, 0)->s : "room"; const float lo[3] = {fvi_num(q, 1), -fvi_num(q, 6), fvi_num(q, 3)}, hi[3] = {fvi_num(q, 2), -fvi_num(q, 5), fvi_num(q, 4)}; int j = 0; const int up = !strncmp(ty, "stair", 5) || !strncmp(ty, "elev", 4) || !strncmp(ty, "lift", 4);
        if (up) for (j = p->nr - 1; j > 0; j--) if (!strncmp(p->r[j].name, ty, strlen(ty)) && fabsf(p->r[j].lo[0] - lo[0]) + fabsf(p->r[j].lo[1] - lo[1]) + fabsf(p->r[j].hi[0] - hi[0]) + fabsf(p->r[j].hi[1] - hi[1]) < .1f && fabsf(p->r[j].hi[2] - lo[2]) < .6f) break;
        if (up && j > 0) { p->r[j].hi[2] = hi[2]; p->r[j].levels++; continue; } if (p->nr == FVM_ROOMS) { left++; continue; }
        FviRoom *r = &p->r[p->nr++]; snprintf(r->name, sizeof r->name, "%.18s_%d", ty, ++kind); memcpy(r->lo, lo, 12); memcpy(r->hi, hi, 12); r->levels = 1;
    }
    for (int i = 1; i < p->nr; i++) { int f = 0; for (int j = 1; j < p->nr; j++) { int first = p->r[j].lo[2] < p->r[i].lo[2] - .5f; for (int k = 1; k < j && first; k++) first = fabsf(p->r[k].lo[2] - p->r[j].lo[2]) > .5f; f += first; } p->r[i].floor = f; }
    if (left) fv_say(s, 2, "%d rooms: the floor of the game can name %d. Make a building with fewer storeys or rooms", p->nr - 1 + left, FVM_ROOMS - 1); return !left;
}
static void fvi_holes(FviPlan *p, const StJ *op) {
    p->h = calloc((size_t)sj_len(op) + 1, sizeof *p->h); if (!p->h) abort();
    for (const StJ *q = op ? op->kid : NULL; q; q = q->next) {
        const char *ty = sj_at(q, 0) && sj_at(q, 0)->s ? sj_at(q, 0)->s : ""; const float a[3] = {fvi_num(q, 1), -fvi_num(q, 3), fvi_num(q, 2)}, b[3] = {fvi_num(q, 4), -fvi_num(q, 6), fvi_num(q, 5)}, l = hypotf(b[0] - a[0], b[1] - a[1]); if (l < .05f || b[2] - a[2] < .05f) continue;
        const float n[3] = {(b[1] - a[1]) / l, (a[0] - b[0]) / l, 0}; float side[2][3]; for (int k = 0; k < 3; k++) { const float m = (a[k] + b[k]) / 2; side[0][k] = m - .2f * n[k]; side[1][k] = m + .2f * n[k]; } const int A = fvi_where(p, side[0]), B = fvi_where(p, side[1]); if (A == B) continue;
        const float c[4][3] = {{a[0], a[1], a[2]}, {b[0], b[1], a[2]}, {b[0], b[1], b[2]}, {a[0], a[1], b[2]}}; FviHole *h = &p->h[p->nh]; int dup = 0; for (int i = 0; i < 4; i++) memcpy(h->c[A ? i : 3 - i], c[i], 12);      /* de dentro para fora: a sala de fora e sempre o destino */
        h->from = A ? A : B; h->to = A ? B : A; h->door = !strcmp(ty, "door") || !strcmp(ty, "entry") || !strcmp(ty, "lift"); h->lift = !strcmp(ty, "lift"); for (int i = 0; i < p->nh; i++) dup |= !memcmp(p->h[i].c, h->c, sizeof h->c); p->nh += !dup;
    }
}
static int fvi_same(const FvSrc *a, const FvSrc *b) { if (a->np != b->np) return 0; for (int i = 0; i < a->np; i++) { if (a->p[i].mat != b->p[i].mat || a->p[i].nv != b->p[i].nv || a->p[i].ni != b->p[i].ni) return 0; for (uint32_t v = 0; v < a->p[i].nv; v++) for (int k = 0; k < 3; k++) if (fabsf(a->p[i].v[v].p[k] - b->p[i].v[v].p[k]) > .002f) return 0; } return 1; }
static void fvi_door(FviPlan *p, const FvModel *m, int node, FvSay *s) {      /* a folha passa a sair da dobradica para +X; folhas iguais viram um modelo so */
    const FvXf w = fx_node(m->n[node].m); float lo[3], hi[3]; FviLeaf o; memset(&o, 0, sizeof o); fvi_zero(lo, hi); fvi_zero(o.lo, o.hi);
    for (int i = 0; i < p->g.np; i++) if (p->g.p[i].node == node) for (uint32_t v = 0; v < p->g.p[i].nv; v++) { float q[3]; fx_inv(&w, p->g.p[i].v[v].p, q); fvi_wide(lo, hi, q); } if (lo[0] > hi[0]) return;
    const float cx = lo[0] + hi[0], cy = lo[1] + hi[1]; const double a = fabsf(cx) >= fabsf(cy) ? (cx >= 0 ? 0 : 3.14159265358979) : cy >= 0 ? 1.5707963267949 : -1.5707963267949;
    for (int i = 0; i < p->g.np; i++) if (p->g.p[i].node == node) { FvPrim q = p->g.p[i]; q.v = malloc(((size_t)q.nv + 1) * sizeof *q.v); q.ix = malloc(((size_t)q.ni + 1) * 4); if (!q.v || !q.ix) abort(); memcpy(q.ix, p->g.p[i].ix, (size_t)q.ni * 4); for (uint32_t v = 0; v < q.nv; v++) { FvVx x = p->g.p[i].v[v]; fx_inv(&w, x.p, x.p); fx_inv_dir(&w, x.n, x.n); fx_inv_dir(&w, x.t, x.t); fvi_turn(-a, x.p, x.p); fvi_turn(-a, x.n, x.n); fvi_turn(-a, x.t, x.t); q.v[v] = x; fvi_wide(o.lo, o.hi, x.p); } fvi_push(&o.s, &q); }
    FviDoor *d = &p->d[p->nd]; memset(d, 0, sizeof *d); memcpy(d->at, w.t, 12); d->yaw = (float)(atan2(w.r[0][1], w.r[0][0]) + a); d->hole = -1; float mid[3] = {(o.lo[0] + o.hi[0]) / 2, (o.lo[1] + o.hi[1]) / 2, (o.lo[2] + o.hi[2]) / 2}, best = .5f; fvi_turn(d->yaw, mid, mid); for (int k = 0; k < 3; k++) mid[k] += d->at[k];
    for (int i = 0; i < p->nh; i++) if (p->h[i].door) { float e = 0; for (int k = 0; k < 3; k++) { const float x = (p->h[i].c[0][k] + p->h[i].c[2][k]) / 2 - mid[k]; e += x * x; } if (sqrtf(e) < best) { best = sqrtf(e); d->hole = i; } }
    if (d->hole < 0) { fv_say(s, 2, "%s is in no opening between two rooms", m->n[node].name); fs_free(&o.s); return; } o.lift = p->h[d->hole].lift;
    for (d->leaf = 0; d->leaf < p->nl; d->leaf++) if (p->leaf[d->leaf].lift == o.lift && fvi_same(&p->leaf[d->leaf].s, &o.s)) { fs_free(&o.s); p->nd++; return; }
    if (p->nl == 64) { fv_say(s, 2, "more than 64 different doors"); fs_free(&o.s); return; } o.s.nm = p->g.nm; o.s.m = p->g.m; p->leaf[p->nl++] = o; p->nd++;
}
/* as lampadas do arquivo, cada uma na sua sala; as do mesmo lustre (a menos de 0,7 m) viram uma */
static void fvi_lamps(FviPlan *p, const FvModel *m, const StJ *r) {
    const StJ *no = sj_get(r, "nodes"), *li = sj_get(sj_get(sj_get(r, "extensions"), "KHR_lights_punctual"), "lights"); p->la = calloc((size_t)m->nn + 1, sizeof *p->la); if (!p->la) abort(); int i = 0;
    for (const StJ *q = no ? no->kid : NULL; q && i < m->nn; q = q->next, i++) {
        const StJ *x = sj_get(sj_get(sj_get(q, "extensions"), "KHR_lights_punctual"), "light"), *l = x ? sj_at(li, (int)x->n) : NULL, *v; if (!l) continue; const FvXf w = fx_node(m->n[i].m); const int room = fvi_where(p, w.t); if (!room) continue;
        const float cd = (v = sj_get(l, "intensity")) ? (float)v->n : 1, range = (v = sj_get(l, "range")) ? (float)v->n : 6; int j = 0; if (cd <= 0) continue;
        for (; j < p->nla; j++) { const float d[3] = {p->la[j].p[0] - w.t[0], p->la[j].p[1] - w.t[1], p->la[j].p[2] - w.t[2]}; if (p->la[j].room == room && f3_dot(d, d) < .49f) break; }
        FviLamp *a = &p->la[j]; if (j == p->nla) { p->nla++; memcpy(a->p, w.t, 12); a->room = room; } else for (int k = 0; k < 3; k++) a->p[k] += (w.t[k] - a->p[k]) * cd / (a->cd + cd); a->cd += cd; a->range = fmaxf(a->range, range);
    }
}
static int fvi_load(const char *glb, FviPlan *p, FvSay *s) {
    memset(p, 0, sizeof *p); FvModel m; if (!fv_load(glb, &m, s)) return 0; size_t n; char *f = stu_slurp(glb, &n), er[200] = ""; StJ *r = f ? sj_parse(f + 20, sg_u32((const uint8_t *)f + 12), er, sizeof er) : NULL; const StJ *no = sj_get(r, "nodes"), *w = NULL; const int bad = s->bad;
    for (const StJ *q = no ? no->kid : NULL; q && !w; q = q->next) w = sj_get(sj_get(q, "extras"), "world");
    if (!sj_len(sj_get(w, "spaces"))) fv_say(s, 2, "this .glb does not say where its rooms are: an interior starts from a building of StudioWorld (katana studio part house, shop, apartments or barn; one made by an older version has to be made again)");
    else if (fvi_rooms(p, sj_get(w, "spaces"), s) && fs_load(glb, NULL, 0, 1, &p->g, s)) {
        fvi_lamps(p, &m, r); fvi_holes(p, sj_get(w, "openings")); p->d = calloc((size_t)m.nn + 1, sizeof *p->d); FviPoly *buf = malloc(FVI_POLYS * sizeof *buf); if (!p->d || !buf) abort(); fvi_zero(p->lo, p->hi); for (int i = 0; i < FVM_ROOMS; i++) { p->part[i].m = p->g.m; p->part[i].nm = p->g.nm; }
        int *mat = calloc((size_t)p->g.nm + 1, sizeof *mat); if (!mat) abort(); for (int i = 0; i < p->g.nm; i++) mat[i] = fvi_surface(sj_s(sj_get(sj_at(sj_get(r, "materials"), i), "extras"), "surface", ""));
        for (int i = 0; i < p->g.np; i++) {
            const FvPrim *q = &p->g.p[i]; for (uint32_t v = 0; v < q->nv; v++) fvi_wide(p->lo, p->hi, q->v[v].p); if (!strncmp(m.n[q->node].name, "door_", 5)) continue; fvi_split(p, q, buf);
            const StJ *so = sj_get(sj_get(sj_at(no, q->node), "extras"), "solid"); if (so && so->t == SJ_BOOL && so->n) for (uint32_t t = 0; t + 2 < q->ni; t += 3) fvi_solid(p, q->v[q->ix[t]].p, q->v[q->ix[t + 1]].p, q->v[q->ix[t + 2]].p, mat[q->mat], buf);
        }
        for (int i = 0; i < m.nn; i++) if (m.n[i].mesh >= 0 && !strncmp(m.n[i].name, "door_", 5)) fvi_door(p, &m, i, s);
        const StJ *co = sj_get(w, "colliders"), *sp = sj_get(w, "spawn"); for (const StJ *q = co ? co->kid : NULL; q; q = q->next) fvi_shape(p, q, buf); p->spawn[0] = fvi_num(sp, 0); p->spawn[1] = -fvi_num(sp, 2); p->spawn[2] = fvi_num(sp, 1); free(buf); free(mat); memcpy(p->r[0].lo, p->lo, 12); memcpy(p->r[0].hi, p->hi, 12);
        int out = 0; for (int i = 0; i < p->nh; i++) out += !p->h[i].to; fv_say(s, 0, "building: %d rooms, %d openings between them (%d to the outside), %d doors of %d models, %.1f x %.1f x %.1f m", p->nr - 1, p->nh, out, p->nd, p->nl, p->hi[0] - p->lo[0], p->hi[1] - p->lo[1], p->hi[2] - p->lo[2]);
        for (int i = 1; i < p->nr; i++) if (!p->r[i].faces) fv_say(s, 2, "the room %s has no floor to stand on", p->r[i].name); if (p->nh > 250) fv_say(s, 2, "%d openings: at most 250", p->nh);
    }
    sj_free(r); free(f); fv_free(&m); return s->bad == bad;
}

/* ---- gravacao ---- */
static void fvi_put_quat(FvmEnt *e, double yaw, int inverse) { e->rot[0] = e->rot[1] = 0; e->rot[2] = (float)(sin(yaw / 2) * (inverse ? -1 : 1)); e->rot[3] = (float)cos(yaw / 2); }      /* o interior guarda o giro como e; qualquer outro objeto, o inverso */
static void fvi_ball(FvmArch *a) { float d = 0; for (int k = 0; k < 3; k++) { a->c[k] = (a->lo[k] + a->hi[k]) / 2; d += (a->hi[k] - a->c[k]) * (a->hi[k] - a->c[k]); } a->rad = sqrtf(d); }
/* um dicionario so para a casa toda, ate 16 MB na placa: o tamanho de cada textura sai de quantos metros ela cobre (um tecido que se repete a
 * cada 16 cm nao precisa dos pontos de uma parede), e a densidade desce ate caber. Relevo e brilho ficam com a metade da cor */
static void fvi_fit(const FviPlan *p, const FvUse *u, FvTexs *tx, FvSay *s) {
    double *m = calloc((size_t)tx->n + 1, sizeof *m); int *w = calloc((size_t)tx->n + 1, sizeof *w), *h = calloc((size_t)tx->n + 1, sizeof *h); if (!m || !w || !h) abort();
    for (int i = 0; i < p->g.nm; i++) {
        double a = 0, b = 0; for (int j = 0; j < p->g.np; j++) if (p->g.p[j].mat == i) { const FvPrim *q = &p->g.p[j]; for (uint32_t t = 0; t + 2 < q->ni; t += 3) { const FvVx *x = &q->v[q->ix[t]], *y = &q->v[q->ix[t + 1]], *z = &q->v[q->ix[t + 2]]; a += fvi_area(x->p, y->p, z->p); b += fabs((double)(y->uv[0] - x->uv[0]) * (z->uv[1] - x->uv[1]) - (double)(y->uv[1] - x->uv[1]) * (z->uv[0] - x->uv[0])) / 2; } }
        const char *n[3] = {u[i].diff, u[i].bump, u[i].spec}; const double len = b > 1e-9 ? sqrt(a / b) : 0; for (int k = 0; k < 3; k++) { const int t = a > 0 && n[k][0] ? ft_find(tx, n[k]) : -1; if (t >= 0) m[t] = fmax(m[t], len); }
    }
    double size = 0, was = 0, d = 1024; for (int go = 0; go < 24; go++, d *= .84) {
        size = was = 0; for (int i = 0; i < tx->n; i++) { const FvTex *t = &tx->t[i]; int cut = 0; const double want = d * m[i] * (t->linear ? .5 : 1); if (m[i] > 0) while ((t->w >> (cut + 1)) >= 64 && (t->h >> (cut + 1)) >= 64 && (t->w >> cut) > want * 1.42) cut++; w[i] = t->w >> cut; h[i] = t->h >> cut; size += (double)ft_size(w[i], h[i], t->alpha) * 4 / 3; was += (double)ft_size(t->w, t->h, t->alpha) * 4 / 3; }
        if (size < 14.0 * (1 << 20)) break;
    }
    for (int i = 0; i < tx->n; i++) { FvTex *t = &tx->t[i]; if (w[i] == t->w && h[i] == t->h) continue; uint8_t *px = malloc((size_t)w[i] * (size_t)h[i] * 4); if (!px) abort(); ft_scale(t->px, t->w, t->h, px, w[i], h[i], t->linear); free(t->px); t->px = px; t->w = w[i]; t->h = h[i]; }
    fv_say(s, 0, "textures: %d, about %.0f points per metre, %.1f MB (%.1f MB in the .glb sizes)", tx->n, d, size / 1048576, was / 1048576); free(m); free(w); free(h);
}
enum { FVI_DOOR = 7, FVI_DOOR_FLAGS = 1 << 17 | 1 << 26, FVI_STILL = 32, FVI_SHADOW = 0x180000 };      /* porta que gira: atributo 7, objeto dinamico, fisica de porta */
static int fvi_write(FviPlan *p, const char *dir, const char *name, const FviAt *at, FvTexs *tx, FvSay *s) {
    char q[90], nm[40], er[200] = ""; const int bad = s->bad; FvmTypes t; memset(&t, 0, sizeof t); FvUse *u = calloc((size_t)p->g.nm + 1, sizeof *u); int *none = calloc((size_t)p->g.nm + 1, sizeof *none); t.a = calloc(FVM_ROOMS + 64, sizeof *t.a); t.e = calloc((size_t)(FVM_ROOMS + p->nd), sizeof *t.e); t.p = calloc((size_t)p->nh + 1, sizeof *t.p); if (!u || !none || !t.a || !t.e || !t.p) abort();
    fh_uses(&p->g, name, 0, NULL, u, tx, s); fvi_fit(p, u, tx, s); snprintf(q, sizeof q, "stream/%s.ytd", name); if (!ft_dict(tx, stu_path(dir, q), er, sizeof er)) fv_say(s, 2, "%s: %s", q, er);
    float big = 0; for (int k = 0; k < 3; k++) big += (p->hi[k] - p->lo[k]) * (p->hi[k] - p->lo[k]); big = sqrtf(big) / 2; const float near = fminf(150, 40 + 2 * big), far = fmaxf(150, fminf(500, 40 * big)); const uint32_t id = fr_hash(name); size_t bytes = 0; int files = 0, lights = 0;
    for (int i = 0; i < p->nr + p->nl; i++) {      /* a casca, as salas, as portas */
        const int leaf = i - p->nr; FvSrc *g = leaf >= 0 ? &p->leaf[leaf].s : &p->part[i]; if (!g->np) continue; if (leaf >= 0) snprintf(nm, sizeof nm, "%s_d%d", name, leaf + 1); else if (i) snprintf(nm, sizeof nm, "%s_r%d", name, i); else snprintf(nm, sizeof nm, "%s_ext", name);
        const FviRoom *r = &p->r[i < p->nr ? i : 0]; float o[3] = {0}, li[16][5]; FgMore more; memset(&more, 0, sizeof more); if (leaf < 0 && i) { o[0] = (r->lo[0] + r->hi[0]) / 2; o[1] = (r->lo[1] + r->hi[1]) / 2; o[2] = r->lo[2]; }
        for (int j = 0; j < g->np; j++) for (uint32_t v = 0; v < g->p[j].nv; v++) for (int k = 0; k < 3; k++) g->p[j].v[v].p[k] -= o[k];
        if (leaf < 0 && i) {      /* as lampadas do arquivo; sem elas, uma no teto a cada 5 m; na escada, uma por andar. A forca somada da sala e a mesma nos dois casos */
            const float w[2] = {r->hi[0] - r->lo[0], r->hi[1] - r->lo[1]}, hz = (r->hi[2] - r->lo[2]) / (float)r->levels; int c[2]; for (int k = 0; k < 2; k++) c[k] = (int)fminf(2, fmaxf(1, ceilf(w[k] / 5 - .2f)));
            float cd = 0; int at[16]; for (int l = 0; l < p->nla; l++) if (p->la[l].room == i) { int j = more.nl; if (j == 16) { for (int x = j = 0; x < 16; x++) if (p->la[at[x]].cd < p->la[at[j]].cd) j = x; if (p->la[at[j]].cd >= p->la[l].cd) continue; } else more.nl++; at[j] = l; }      /* cabem 16: ficam as mais fortes */
            for (int j = 0; j < more.nl; j++) cd += p->la[at[j]].cd;
            for (int j = 0; j < more.nl; j++) { const FviLamp *a = &p->la[at[j]]; for (int k = 0; k < 3; k++) li[j][k] = a->p[k] - o[k]; li[j][3] = fminf(12, fmaxf(4, a->range)); li[j][4] = 4 * (float)(c[0] * c[1] * r->levels) * a->cd / cd; }
            if (!more.nl) for (int l = 0; l < r->levels; l++) for (int x = 0; x < c[0]; x++) for (int y = 0; y < c[1] && more.nl < 16; y++) { float *z = li[more.nl++]; z[0] = w[0] * (((float)x + .5f) / (float)c[0] - .5f); z[1] = w[1] * (((float)y + .5f) / (float)c[1] - .5f); z[2] = hz * (float)(l + 1) - .35f; z[3] = fminf(12, fmaxf(4, 1.3f * hypotf(hypotf(w[0] / (float)c[0], w[1] / (float)c[1]) / 2, hz))); z[4] = 4; } more.li = (const float (*)[5])li; lights += more.nl;
        }
        FvLod l[4]; memset(l, 0, sizeof l); fdl_make(g, NULL, 0, -1, NULL, none, &l[0]); FvSols c = {0}; FvBone bone; FvSkel sk = {&bone, 1}; const int swing = leaf >= 0 && !p->leaf[leaf].lift;
        if (leaf >= 0) { const FviLeaf *b = &p->leaf[leaf]; FviTris bt = {0}; float P[8][3]; for (int k = 0; k < 8; k++) { P[k][0] = k & 1 ? b->hi[0] : b->lo[0]; P[k][1] = k & 2 ? .025f : -.025f; P[k][2] = k & 4 ? b->hi[2] : b->lo[2]; } static const int F[12][3] = {{1, 3, 7}, {1, 7, 5}, {0, 4, 6}, {0, 6, 2}, {2, 6, 7}, {2, 7, 3}, {0, 1, 5}, {0, 5, 4}, {4, 5, 7}, {4, 7, 6}, {0, 2, 3}, {0, 3, 1}};
            for (int k = 0; k < 12; k++) fvi_tri(&bt, P[F[k][0]], P[F[k][1]], P[F[k][2]], (uint64_t)(b->lift ? 55 : 70)); fvi_mesh(&bt, 1, &c); free(bt.t); memset(&bone, 0, sizeof bone); snprintf(bone.name, sizeof bone.name, "door"); bone.parent = -1; bone.flags = 7; bone.w = bone.l = fx_id(); more.k = &sk; }
        FvmArch *a = &t.a[t.na]; FgDone d; const float D = leaf < 0 && !i ? far : near, dist[4] = {D, D, D, D}; snprintf(q, sizeof q, "stream/%s.ydr", nm); if (!fg_ydr(stu_path(dir, q), nm, g, u, l, &c, dist, &more, a->lo, a->hi, &d, er, sizeof er)) fv_say(s, 2, "%s: %s", q, er); bytes += d.bytes; files++; fdl_free(&l[0]); fb_free(&c);
        t.na++; a->name = a->asset = fr_hash(nm); a->txd = id; a->type = 2; a->lod = D; a->flags = swing ? FVI_DOOR_FLAGS : FVI_STILL; a->special = swing ? FVI_DOOR : 0; a->phys = leaf >= 0 ? a->name : 0; fvi_ball(a);
        if (leaf < 0 && i) { FvmEnt *e = &t.e[t.ne]; e->arch = a->name; e->flags = FVI_SHADOW | 32; memcpy(e->pos, o, 12); e->rot[3] = 1; e->lod = D; t.r[i].at = malloc(4); if (!t.r[i].at) abort(); t.r[i].at[0] = (uint32_t)t.ne++; t.r[i].nat = 1; }
        for (int j = 0; leaf >= 0 && j < p->nd; j++) if (p->d[j].leaf == leaf) { FvmEnt *e = &t.e[t.ne]; FvmPortal *h = &t.p[p->d[j].hole]; e->arch = a->name; e->flags = FVI_SHADOW; memcpy(e->pos, p->d[j].at, 12); fvi_put_quat(e, p->d[j].yaw, 1); e->lod = D; if (h->nat < 8) h->at[h->nat++] = (uint32_t)t.ne++; }
    }
    for (int i = 0; i < t.ne; i++) { snprintf(nm, sizeof nm, "%s:%d", name, i); t.e[i].guid = fr_hash(nm) | 1; }
    /* salas, vaos, o interior */
    t.nr = p->nr; for (int i = 0; i < p->nr; i++) { FvmRoom *r = &t.r[i]; snprintf(r->name, sizeof r->name, "%s", p->r[i].name); memcpy(r->lo, p->r[i].lo, 12); memcpy(r->hi, p->r[i].hi, 12); r->flags = i ? 96 : 0; r->floor = p->r[i].floor; }
    FvmMap m; memset(&m, 0, sizeof m); t.np = p->nh; for (int i = 0; i < p->nh; i++) { t.p[i].from = p->h[i].from; t.p[i].to = p->h[i].to; memcpy(t.p[i].c, p->h[i].c, sizeof t.p[i].c); t.r[p->h[i].from].portals++; t.r[p->h[i].to].portals++; m.exits += !p->h[i].to; }
    t.has = 1; t.name = id; t.mlo.name = t.mlo.asset = id; t.mlo.type = 4; t.mlo.flags = FVI_STILL; t.mlo.lod = near; memcpy(t.mlo.lo, p->lo, 12); memcpy(t.mlo.hi, p->hi, 12); fvi_ball(&t.mlo);
    snprintf(q, sizeof q, "stream/%s.ytyp", name); if (!fvm_ytyp(&t, stu_path(dir, q), er, sizeof er)) fv_say(s, 2, "%s: %s", q, er);
    snprintf(nm, sizeof nm, "%s_milo", name); m.name = fr_hash(nm); m.content = 9; m.ne = 1; m.mlo[0] = 1; m.e[0] = (FvmEnt){.arch = id, .flags = FVI_SHADOW | 8, .guid = id | 1, .lod = near}; fvi_put_quat(&m.e[0], at->yaw, 0); if (p->part[0].np) { snprintf(nm, sizeof nm, "%s_ext", name); m.ne = 2; m.e[1] = (FvmEnt){.arch = fr_hash(nm), .flags = FVI_SHADOW | 32, .guid = fr_hash(nm) | 1, .lod = far}; fvi_put_quat(&m.e[1], at->yaw, 1); }
    fvi_zero(m.lo, m.hi); for (int i = 0; i < 8; i++) { float c[3] = {i & 1 ? p->hi[0] : p->lo[0], i & 2 ? p->hi[1] : p->lo[1], i & 4 ? p->hi[2] : p->lo[2]}; fvi_turn(at->yaw, c, c); c[0] += (float)at->x; c[1] += (float)at->y; c[2] += (float)at->z; fvi_wide(m.lo, m.hi, c); }
    for (int i = 0; i < m.ne; i++) { m.e[i].pos[0] = (float)at->x; m.e[i].pos[1] = (float)at->y; m.e[i].pos[2] = (float)at->z; } const float D = m.ne > 1 ? far : near; for (int k = 0; k < 3; k++) { m.slo[k] = m.lo[k] - D; m.shi[k] = m.hi[k] + D; }
    snprintf(q, sizeof q, "stream/%s_milo.ymap", name); if (!fvm_ymap(&m, stu_path(dir, q), er, sizeof er)) fv_say(s, 2, "%s: %s", q, er);
    { char mp[40]; snprintf(mp, sizeof mp, "%s_milo", name); const char *maps[1] = {mp}, *types[1] = {name}; const int in[1] = {1}; if (!fvm_ymf(maps, in, 1, types, 1, name, stu_path(dir, "stream/_manifest.ymf"))) fv_say(s, 2, "stream/_manifest.ymf cannot be written"); }
    FvSols c = {0}; int tris = 0; for (int i = 0; i < p->nr; i++) { fvi_mesh(&p->col[i], 0, &c); tris += p->col[i].n; } snprintf(q, sizeof q, "stream/%s.ybn", name); if (!c.n) fv_say(s, 2, "the building has no solids: nobody could stand in it"); else { FrOut r = {0}; fb_all(&r, &c, NULL, 0, NULL, NULL); if (!fr_save(&r, 43, stu_path(dir, q), er, sizeof er)) fv_say(s, 2, "%s: %s", q, er); fr_free(&r); }
    fv_say(s, 0, "interior: %d models in %.1f MB, %d objects, %d lights, collision of %d faces in %d solids", files, bytes / 1048576.0, t.ne, lights, tris, c.n); fb_free(&c); fvm_drop(&t); free(u); free(none); return s->bad == bad;
}
static void fvi_scripts(const FviPlan *p, const char *dir, const char *n, const FviAt *at, FvSay *s) {
    StB b = {0}; float g[3]; fvi_turn(at->yaw, p->spawn, g); sb_f(&b, "fx_version 'cerulean'\ngame 'gta5'\n\nname '%s'\ndescription 'Interior %s'\nversion '1.0.0'\n\nthis_is_a_map 'yes'\n\ndata_file 'DLC_ITYP_REQUEST' 'stream/%s.ytyp'\n\nclient_script 'interior.lua'\n", n, n, n); fv_put(dir, "fxmanifest.lua", &b, s);
    sb_f(&b, "-- /%s in the chat takes the player to the building and says what the game loaded there\nRegisterCommand('%s', function()\n    local ped = PlayerPedId()\n    local x, y, z = %.3f, %.3f, %.3f\n    RequestCollisionAtCoord(x, y, z)\n    SetEntityCoords(ped, x, y, z + 0.2, false, false, false, false)\n", n, n, g[0] + at->x, g[1] + at->y, g[2] + at->z);
    sb_f(&b, "    FreezeEntityPosition(ped, true)\n    local till = GetGameTimer() + 5000\n    while not HasCollisionLoadedAroundEntity(ped) and GetGameTimer() < till do Wait(0) end\n    FreezeEntityPosition(ped, false)\nend, false)\n\n-- /%s_room says the interior and the room of the player: 0 outside; inside, both must be other numbers\nRegisterCommand('%s_room', function()\n    local ped = PlayerPedId()\n    print(('interior %%d, room %%d'):format(GetInteriorFromEntity(ped), GetRoomKeyFromEntity(ped)))\nend, false)\n", n, n); fv_put(dir, "interior.lua", &b, s);
}

/* ---- conferencia: so com o que esta na pasta; p (quando acabou de gravar) da as medidas da construcao para comparar ---- */
typedef struct { char f[600][64]; int n; } FviDir;
static void fvi_list(const char *dir, FviDir *o) { o->n = 0; DIR *d = opendir(stu_path(dir, "stream")); if (!d) return; for (struct dirent *e; (e = readdir(d)) && o->n < 600;) if (e->d_name[0] != '.' && strlen(e->d_name) < 64) strcpy(o->f[o->n++], e->d_name); closedir(d); }
static const char *fvi_find(const FviDir *d, uint32_t h, const char *ext) { for (int i = 0; i < d->n; i++) { char b[64]; strcpy(b, d->f[i]); char *e = strrchr(b, '.'); if (!e || strcmp(e, ext)) continue; *e = 0; if (fr_hash(b) == h) return d->f[i]; } return NULL; }
static void fvi_only(FvSay *s, FvSay *q) { char *a = q->out.p; while (a && *a) { char *e = strchr(a, '\n'); const size_t n = e ? (size_t)(e - a) + 1 : strlen(a); if (!strncmp(a, "warning: ", 9) || !strncmp(a, "DEFECT: ", 8)) sb_add(&s->out, a, n); a += n; } s->bad += q->bad; s->warn += q->warn; free(q->out.p); memset(q, 0, sizeof *q); }      /* sao dezenas de arquivos: so o que esta errado */
/* poe as malhas de um modelo no lugar do objeto; o giro no arquivo e o inverso. Devolve a area */
static double fvi_place(FiGot *all, FiGot *g, const FvmEnt *e, float *lo, float *hi) {
    double ar = 0; const float *r = e->rot; fvi_zero(lo, hi);
    for (int i = 0; i < g->nm; i++) {
        FiMesh o = g->m[i]; o.p = malloc(((size_t)o.nv + 1) * 12); o.n = malloc(((size_t)o.nv + 1) * 12); o.uv = malloc(((size_t)o.nv + 1) * 8); o.ix = malloc(((size_t)o.ni + 1) * 4); if (!o.p || !o.n || !o.uv || !o.ix) abort(); memcpy(o.uv, g->m[i].uv, (size_t)o.nv * 8); memcpy(o.ix, g->m[i].ix, (size_t)o.ni * 4);
        for (uint32_t v = 0; v < o.nv; v++) for (int w = 0; w < 2; w++) { const float *a = w ? g->m[i].n[v] : g->m[i].p[v], q[3] = {-r[0], -r[1], -r[2]}; float c[3], d[3], *z = w ? o.n[v] : o.p[v]; f3_cross(q, a, c); for (int k = 0; k < 3; k++) c[k] += r[3] * a[k]; f3_cross(q, c, d); for (int k = 0; k < 3; k++) z[k] = a[k] + 2 * d[k] + (w ? 0 : e->pos[k]); if (!w) fvi_wide(lo, hi, z); }
        for (uint32_t t = 0; t + 2 < o.ni; t += 3) ar += fvi_area(o.p[o.ix[t]], o.p[o.ix[t + 1]], o.p[o.ix[t + 2]]);
        if (all) { if (all->nm == all->cm) { all->cm = all->cm * 2 + 64; all->m = realloc(all->m, (size_t)all->cm * sizeof *all->m); if (!all->m) abort(); } all->m[all->nm++] = o; } else { free(o.p); free(o.n); free(o.uv); free(o.ix); }
    }
    return ar;
}
static void fvi_portals(const FvmTypes *t, FvSay *s) {      /* a grade de salas: numeros, sentido, caminho ate a rua */
    int cnt[FVM_ROOMS] = {0}, seen[FVM_ROOMS] = {1}, *at = calloc((size_t)t->ne + 1, sizeof *at); if (!at) abort(); if (!t->nr || strcasecmp(t->r[0].name, "limbo")) fv_say(s, 2, "the first room is not limbo, the outside");
    for (int i = 0; i < t->np; i++) {
        const FvmPortal *p = &t->p[i]; if (p->from < 0 || p->to < 0 || p->from >= t->nr || p->to >= t->nr || p->from == p->to) { fv_say(s, 2, "the portal %d joins the rooms %d and %d of %d", i, p->from, p->to, t->nr); continue; } cnt[p->from]++; cnt[p->to]++;
        float a[3], b[3], n[3], m[3], x[3], y[3], off = 0; for (int k = 0; k < 3; k++) { a[k] = p->c[1][k] - p->c[0][k]; b[k] = p->c[2][k] - p->c[0][k]; m[k] = (p->c[0][k] + p->c[1][k] + p->c[2][k] + p->c[3][k]) / 4; } f3_cross(a, b, n); if (f3_norm(n) < .01f) { fv_say(s, 2, "the portal %d has no area", i); continue; }
        for (int k = 0; k < 3; k++) { off += (p->c[3][k] - p->c[0][k]) * n[k]; x[k] = m[k] - .2f * n[k]; y[k] = m[k] + .2f * n[k]; } if (fabsf(off) > .01f) fv_say(s, 2, "the portal %d is not flat (%.0f mm)", i, fabsf(off) * 1000);
        if (!p->from) { fv_say(s, 2, "the portal %d goes from the outside to %s: it must go from the room to limbo", i, t->r[p->to].name); continue; }
        const FvmRoom *F = &t->r[p->from], *T = &t->r[p->to]; const int ok = fvi_in(F->lo, F->hi, x, .1f) && (!p->to || fvi_in(T->lo, T->hi, y, .1f)), turned = fvi_in(F->lo, F->hi, y, .1f) && !fvi_in(F->lo, F->hi, x, .1f);
        if (turned) fv_say(s, 2, "the corners of the portal %d turn the wrong way: it looks from %s to %s", i, T->name, F->name); else if (!ok) fv_say(s, 1, "the portal %d is not between the boxes of %s and %s", i, F->name, T->name);
    }
    for (int go = 1; go;) { go = 0; for (int i = 0; i < t->np; i++) { const FvmPortal *p = &t->p[i]; if (p->from >= 0 && p->to >= 0 && p->from < t->nr && p->to < t->nr && seen[p->from] != seen[p->to]) { seen[p->from] = seen[p->to] = 1; go = 1; } } }
    for (int i = 0; i < t->nr; i++) { const FvmRoom *r = &t->r[i]; if (cnt[i] != r->portals) fv_say(s, 2, "%s says it has %d portals and has %d", r->name, r->portals, cnt[i]); if (!seen[i]) fv_say(s, 2, "no chain of portals leads from %s to the outside: the room would never be drawn", r->name); for (int k = 0; k < 3; k++) if (r->lo[k] >= r->hi[k]) { fv_say(s, 2, "the box of %s is turned inside out", r->name); break; } for (int k = 0; k < r->nat; k++) { if (r->at[k] >= (uint32_t)t->ne) fv_say(s, 2, "%s holds the object %u of %d", r->name, r->at[k], t->ne); else at[r->at[k]]++; } }
    for (int i = 0; i < t->np; i++) for (int k = 0; k < t->p[i].nat; k++) { if (t->p[i].at[k] >= (uint32_t)t->ne) fv_say(s, 2, "the portal %d holds the object %u of %d", i, t->p[i].at[k], t->ne); else at[t->p[i].at[k]]++; }
    for (int i = 0; i < t->ne; i++) if (at[i] != 1) fv_say(s, 2, "the object %d is in %d rooms and portals: it must be in one", i, at[i]); free(at);
}
/* all: guarda tudo no lugar, para abrir num .glb. Devolve 1 se havia um interior para conferir */
static int fvi_check(const char *dir, const char *types, const FviPlan *p, FiGot *all, FvTexs *tx, FvSay *s) {
    FviDir *d = calloc(1, sizeof *d); FvmTypes t; FvmMap m, one; FvmManifest f; char q[90], (*nm)[64] = calloc(512, 64); if (!d || !nm) abort(); fvi_list(dir, d); memset(&m, 0, sizeof m); memset(&f, 0, sizeof f); if (!fvm_rtyp(stu_path(dir, types), types, &t, s) || !t.has) { fv_say(s, 2, "%s holds no interior", types); fvm_drop(&t); free(d); free(nm); return 0; }
    fvi_portals(&t, s); int nmap = 0; uint32_t mapn = 0;
    for (int i = 0; i < d->n; i++) { const char *e = strrchr(d->f[i], '.'); if (!e || strcmp(e, ".ymap")) continue; snprintf(q, sizeof q, "stream/%s", d->f[i]); if (!fvm_rmap(stu_path(dir, q), q, &one, s)) continue; char b[64]; snprintf(b, sizeof b, "%.*s", (int)(e - d->f[i]), d->f[i]); if (one.name != fr_hash(b)) fv_say(s, 2, "%s carries the name of another map", q); for (int k = 0; k < one.ne; k++) if (one.mlo[k] && one.e[k].arch == t.mlo.name) { m = one; mapn = one.name; nmap++; } }
    if (!nmap) fv_say(s, 2, "no .ymap puts the interior in the world");
    else {
        int exits = 0, k = 0; for (int i = 0; i < t.np; i++) exits += !t.p[i].to; while (!m.mlo[k]) k++; if ((int)m.exits != exits) fv_say(s, 2, "the map says %u portals lead outside and %d do", m.exits, exits); if (!(m.content & 8)) fv_say(s, 2, "the map does not say it holds an interior"); if (t.mlo.type != 4) fv_say(s, 2, "the interior is not marked as made of parts only");
        const FvmEnt *I = &m.e[k]; float lo[3], hi[3]; fvi_zero(lo, hi); for (int i = 0; i < 8; i++) { FvmEnt e = *I; const float c[3] = {i & 1 ? t.mlo.hi[0] : t.mlo.lo[0], i & 2 ? t.mlo.hi[1] : t.mlo.lo[1], i & 4 ? t.mlo.hi[2] : t.mlo.lo[2]}; float a[3], b[3], o[3]; f3_cross(e.rot, c, a); for (int x = 0; x < 3; x++) a[x] += e.rot[3] * c[x]; f3_cross(e.rot, a, b); for (int x = 0; x < 3; x++) o[x] = c[x] + 2 * b[x] + e.pos[x]; fvi_wide(lo, hi, o); }
        int out = 0; for (int x = 0; x < 3; x++) out |= lo[x] < m.lo[x] - .1f || hi[x] > m.hi[x] + .1f || m.slo[x] > m.lo[x] - I->lod + .5f || m.shi[x] < m.hi[x] + I->lod - .5f; if (out) fv_say(s, 2, "the building is outside the box of its map: it would load late or never");
        for (int i = 0; i < m.ne; i++) if (!m.mlo[i]) { float e = fabsf(m.e[i].rot[3] - I->rot[3]); for (int x = 0; x < 3; x++) e += fabsf(m.e[i].rot[x] + I->rot[x]) + fabsf(m.e[i].pos[x] - I->pos[x]); int own = 0; for (int a = 0; a < t.na; a++) own |= t.a[a].name == m.e[i].arch; if (own && e > .01f) fv_say(s, 2, "the outside of the building and the interior are not in the same place or turned the same way"); }
        for (int i = 0; i < m.ne; i++) { const float *r = m.e[i].rot; if (fabsf(f3_dot(r, r) + r[3] * r[3] - 1) > .001f) fv_say(s, 2, "an object of the map has a rotation that is not a rotation"); }
    }
    /* modelos: cada objeto tem descricao, arquivo, texturas */
    int nt = 0, seenytd = 0; double area = 0; long tris = 0; int files = 0, doors = 0, lights = 0; float LO[3], HI[3]; fvi_zero(LO, HI);
    for (int i = 0; i < t.na; i++) if (t.a[i].txd && (!i || t.a[i].txd != t.a[i - 1].txd)) { const char *y = fvi_find(d, t.a[i].txd, ".ytd"); if (!y) { if (!seenytd++) fv_say(s, 1, "a texture dictionary of the models is not in stream/ (fine only if it is one of the game)"); continue; } snprintf(q, sizeof q, "stream/%s", y); const int k = fi_ytd(stu_path(dir, q), q, tx, nm + nt, 512 - nt, s); nt += k > 0 ? k : 0; }
    const int ne = t.ne + m.ne; int *used = calloc((size_t)t.na + 1, sizeof *used); if (!used) abort();
    for (int i = 0; i < ne; i++) { const FvmEnt *e = i < t.ne ? &t.e[i] : &m.e[i - t.ne]; if (i >= t.ne && m.mlo[i - t.ne]) continue; int a = 0; while (a < t.na && t.a[a].name != e->arch) a++; if (a == t.na) fv_say(s, 1, "an object uses the model %08x, which %s does not describe (fine only if it is one of the game)", e->arch, types); else used[a]++; if (fabsf(f3_dot(e->rot, e->rot) + e->rot[3] * e->rot[3] - 1) > .001f) fv_say(s, 2, "the object %d has a rotation that is not a rotation", i); }
    for (int a = 0; a < t.na; a++) {
        const FvmArch *A = &t.a[a]; const char *y = A->type == 2 ? fvi_find(d, A->asset, ".ydr") : NULL; if (A->type != 2) { fv_say(s, 1, "the model %08x is of a kind that is not checked here", A->name); continue; } if (!y) { fv_say(s, 2, "the model %08x has no .ydr in stream/", A->asset); continue; } if (!used[a]) fv_say(s, 1, "%s is used by no object", y);
        FiGot g; memset(&g, 0, sizeof g); g.inside = 1; FvSay z = {{0}, 0, 0}; const int ok = fi_check(stu_path(dir, (snprintf(q, sizeof q, "stream/%s", y), q)), y, 1, &g, &z); if (ok) fi_needs(&g, nm, nt, y, &z); fvi_only(s, &z); if (!ok) { fi_drop(&g); continue; } files++; tris += g.tris[0]; lights += g.lights;
        for (int k = 0; k < 3; k++) if (g.lo[k] < A->lo[k] - .01f || g.hi[k] > A->hi[k] + .01f) { fv_say(s, 2, "%s is larger than its box in %s", y, types); break; }
        if (A->special == FVI_DOOR) { doors += used[a]; if (!g.skel || !g.childs || A->phys != A->name || (A->flags & FVI_DOOR_FLAGS) != FVI_DOOR_FLAGS) fv_say(s, 2, "%s is a door without %s: it would not turn", y, !g.skel ? "a bone" : !g.childs || A->phys != A->name ? "collision" : "the flags of a door"); if (g.lo[0] < -.1f || g.hi[0] < .3f) fv_say(s, 1, "%s does not have its hinge at the origin", y); }
        for (int i = 0; i < ne; i++) {
            FvmEnt e = i < t.ne ? t.e[i] : m.e[i - t.ne]; if (e.arch != A->name || (i >= t.ne && m.mlo[i - t.ne])) continue; if (i >= t.ne) { memset(e.pos, 0, 12); memset(e.rot, 0, 12); e.rot[3] = 1; } float lo[3], hi[3]; const double ar = fvi_place(all, &g, &e, lo, hi); fvi_wide(LO, HI, lo); fvi_wide(LO, HI, hi); if (!A->special && !A->phys) area += ar;
            for (int h = 0; i < t.ne && h < t.np; h++) for (int k = 0; k < t.p[h].nat; k++) if (t.p[h].at[k] == (uint32_t)i) { float mid[3]; for (int x = 0; x < 3; x++) mid[x] = (lo[x] + hi[x]) / 2 - (t.p[h].c[0][x] + t.p[h].c[2][x]) / 2; if (sqrtf(f3_dot(mid, mid)) > .2f) fv_say(s, 2, "the door on the portal %d is %.2f m away from it: turned or moved", h, sqrtf(f3_dot(mid, mid))); }
        }
        fi_drop(&g);
    }
    free(used); fv_say(s, 0, "stream/*.ydr read back: %d models, %ld triangles, %d doors that swing, %d lights", files, tris, doors, lights);
    if (p) { float e = 0; for (int k = 0; k < 3; k++) e = fmaxf(e, fmaxf(fabsf(LO[k] - p->lo[k]), fabsf(HI[k] - p->hi[k]))); const double x = p->area > 0 ? fabs(area - p->area) / p->area : 0; const int bad = x > .001 || e > .01f; fv_say(s, bad ? 2 : 0, "put together again: %.1f m2 of surface against %.1f m2 in the .glb, corners within %.1f mm%s", area, p->area, e * 1000, bad ? ": something was lost or moved" : ""); if (t.nr != p->nr || t.np != p->nh || t.ne != p->nd + files - p->nl - (p->part[0].np > 0)) fv_say(s, 2, "rooms, portals or objects were lost on the way"); }
    /* colisao e o indice do recurso */
    if (!fvm_rmf(stu_path(dir, "stream/_manifest.ymf"), "stream/_manifest.ymf", &f, s)) fv_say(s, 2, "stream/_manifest.ymf is missing: the game would not load the collision of the interior");
    else {
        int dep = 0, in = -1; for (int i = 0; i < f.nm; i++) dep |= f.map[i] == mapn && f.types[i][0] == t.name && f.flags[i] & 1; for (int i = 0; i < f.ni; i++) if (f.in[i] == t.mlo.name) in = i; if (nmap && !dep) fv_say(s, 2, "_manifest.ymf does not tie the map to %s", types); const char *y = in < 0 ? NULL : fvi_find(d, f.ybn[in], ".ybn"); if (!y) fv_say(s, 2, in < 0 ? "_manifest.ymf does not name the collision of the interior" : "the collision that _manifest.ymf names is not in stream/");
        else {
            FiGot g; memset(&g, 0, sizeof g); snprintf(q, sizeof q, "stream/%s", y); for (int i = 0; i < 32; i++) fvi_zero(g.rl[i], g.rh[i]);
            if (fi_check(stu_path(dir, q), q, 0, &g, s)) for (int i = 1; i < 32; i++) { const int has = g.rl[i][0] <= g.rh[i][0]; if (i >= t.nr) { if (has) fv_say(s, 2, "%s has floor of the room %d, which does not exist", q, i); continue; } if (!has) { fv_say(s, 2, "%s has no floor of the room %s: the game would not know the player is in it", q, t.r[i].name); continue; } if (!fvi_in(t.r[i].lo, t.r[i].hi, g.rl[i], .1f) || !fvi_in(t.r[i].lo, t.r[i].hi, g.rh[i], .1f)) fv_say(s, 2, "%s: the floor of %s is outside its box", q, t.r[i].name); }
            fi_drop(&g);
        }
    }
    fvm_drop(&t); free(d); free(nm); return 1;
}
