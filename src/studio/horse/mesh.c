/* ---------- studio/horse/mesh.c: do campo a malha com pele ---------- */
static SiV hz_si(GV3 a) { return si_v(a.x, a.y, a.z); }
static GV3 hz_gv(SiV a) { return gv(a.x, a.y, a.z); }
/* longe da pele so o sinal importa: uma grade grossa responde por esses pontos */
#define HZ_CO 0.036
typedef struct { const HzField *f; int nx, ny, nz; GV3 lo; float *v; } HzCoarse;
static double hz_fast(GV3 p, void *u) {
    const HzCoarse *c = (const HzCoarse *)u; const int i = (int)floor((p.x - c->lo.x) / HZ_CO + 0.5), j = (int)floor((p.y - c->lo.y) / HZ_CO + 0.5), k = (int)floor((p.z - c->lo.z) / HZ_CO + 0.5);
    if (i >= 0 && j >= 0 && k >= 0 && i < c->nx && j < c->ny && k < c->nz) { const double d = c->v[((size_t)k * c->ny + j) * c->nx + i]; if (fabs(d) > 2.2 * HZ_CO) return d; } return hz_eval(c->f, p, NULL);
}
typedef struct { void (*fn)(void *u, int i); void *u; int n, *next; } HzJob;
static void *hz_worker(void *a) { HzJob *j = (HzJob *)a; for (;;) { const int i = __atomic_fetch_add(j->next, 1, __ATOMIC_RELAXED); if (i >= j->n) return NULL; j->fn(j->u, i); } }
static void hz_par(void (*fn)(void *, int), void *u, int n) { enum { T = 8 }; pthread_t t[T]; int at = 0, on[T]; HzJob j = {fn, u, n, &at}; for (int i = 1; i < T; i++) on[i] = !pthread_create(&t[i], NULL, hz_worker, &j); hz_worker(&j); for (int i = 1; i < T; i++) if (on[i]) pthread_join(t[i], NULL); }
static void hz_coarse_row(void *u, int k) { HzCoarse *c = (HzCoarse *)u; for (int j = 0; j < c->ny; j++) for (int i = 0; i < c->nx; i++) c->v[((size_t)k * c->ny + j) * c->nx + i] = (float)hz_eval(c->f, gv(c->lo.x + i * HZ_CO, c->lo.y + j * HZ_CO, c->lo.z + k * HZ_CO), NULL); }
static GeoMesh *hz_skin(const HzField *f, double cell, int target) {
    const GV3 lo = gv(-0.46, -0.02, -1.0), hi = gv(0.46, 2.36, 1.70); HzCoarse c = {f, (int)((hi.x - lo.x) / HZ_CO) + 2, (int)((hi.y - lo.y) / HZ_CO) + 2, (int)((hi.z - lo.z) / HZ_CO) + 2, lo, NULL}; c.v = xalloc((size_t)c.nx * c.ny * c.nz, sizeof *c.v); hz_par(hz_coarse_row, &c, c.nz);
    GeoMesh *g = geo_from_field(hz_fast, &c, lo, hi, cell); free(c.v); if (!g) return NULL;
    const GeoSimplify o = {target, 0.004, 0, 0.09}; geo_simplify(g, &o, NULL); geo_compact(g); return g;
}
/* ---- pele no formato do arquivo ---- */
static void hz_put_w(SiVx *v, const HzW *w) {      /* os quatro ossos que mais pesam */
    double s = 0; int id[4] = {0, 0, 0, 0}; double x[4] = {0, 0, 0, 0}; for (int b = 0; b < HB_N; b++) for (int k = 0; k < 4; k++) if (w->w[b] > x[k]) { for (int q = 3; q > k; q--) { x[q] = x[q - 1]; id[q] = id[q - 1]; } x[k] = w->w[b]; id[k] = b; break; }
    for (int k = 0; k < 4; k++) s += x[k]; for (int k = 0; k < 4; k++) { v->w[k] = (float)(x[k] / s); v->j[k] = (uint16_t)(x[k] > 0 ? id[k] : 0); }
}
static void hz_one_w(HzW *w, int b) { memset(w, 0, sizeof *w); w->w[b] = 1; }
static void hz_mix_w(HzW *a, const HzW *b, double t) { for (int i = 0; i < HB_N; i++) a->w[i] = a->w[i] * (1 - t) + b->w[i] * t; }
typedef struct { const HzField *f; const GeoMesh *g; HzW *w; GV3 *n; } HzWj;
static void hz_wj(void *u, int i) { HzWj *j = (HzWj *)u; const int a = i * 256, b = a + 256 < j->g->nv ? a + 256 : j->g->nv; for (int v = a; v < b; v++) { hz_weights(j->f, j->g->p[v], 0.016, &j->w[v]); j->n[v] = hz_grad(j->f, j->g->p[v], 0.003); } }
/* pesos e normais de cada ponto; os pesos sao alisados pela malha para a pele nao dobrar em quina */
static void hz_skinning(const HzField *f, const GeoMesh *g, HzW **ow, GV3 **on) {
    HzWj j = {f, g, xalloc((size_t)g->nv, sizeof(HzW)), xalloc((size_t)g->nv, sizeof(GV3))}; hz_par(hz_wj, &j, (g->nv + 255) / 256); HzW *t = xalloc((size_t)g->nv, sizeof *t); float *c = xalloc((size_t)g->nv, sizeof *c);
    for (int r = 0; r < 5; r++) { memset(t, 0, (size_t)g->nv * sizeof *t); memset(c, 0, (size_t)g->nv * sizeof *c); for (int i = 0; i < g->nt; i++) for (int k = 0; k < 3; k++) { const int a = g->t[i][k], b = g->t[i][(k + 1) % 3]; c[a] += 1; c[b] += 1; for (int q = 0; q < HB_N; q++) { t[a].w[q] += j.w[b].w[q]; t[b].w[q] += j.w[a].w[q]; } } for (int v = 0; v < g->nv; v++) if (g->p[v].y > 0.11) for (int q = 0; q < HB_N; q++) j.w[v].w[q] = 0.5 * j.w[v].w[q] + 0.5 * t[v].w[q] / c[v]; }
    free(t); free(c); *ow = j.w; *on = j.n;
}
/* contorno em texto: de lado (0) ou de frente (1), um caractere por cell metros */
static void hz_ascii(const HzField *f, int front, double cell) {
    for (double y = 2.3; y > 0; y -= cell * 2) { char l[400]; int n = 0; for (double a = front ? 0.5 : -1.0; front ? a > -0.5 : a < 1.7; a += front ? -cell : cell) { double d = 9; for (double b = front ? -1 : 0; b < (front ? 1.65 : 0.35); b += 0.02) d = fmin(d, hz_eval(f, front ? gv(a, y, b) : gv(b, y, a), NULL)); l[n++] = d < 0 ? '#' : ' '; } l[n] = 0; printf("%4.2f %s\n", y, l); }
}
