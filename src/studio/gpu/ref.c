/* ---------- studio/gpu/ref.c: desenho de referencia do cabelo, na CPU (docs/studio/hair.md) ----------
 * Lento e exato: todos os fragmentos de cada pixel sao guardados e ordenados. A placa e comparada com isto. */
#include <pthread.h>
#define SG_THREADS 4
static double sg_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
typedef struct { void (*fn)(void *, int); void *c; int n, *next; } SgPar;
static void *sg_par_run(void *p) { SgPar *a = p; for (;;) { const int i = __atomic_fetch_add(a->next, 1, __ATOMIC_RELAXED); if (i >= a->n) return NULL; a->fn(a->c, i); } }
static void sg_par(int n, void (*fn)(void *, int), void *c) {
    int next = 0, k = 0; SgPar a = {fn, c, n, &next}; pthread_t t[SG_THREADS]; for (; k < SG_THREADS - 1; k++) if (pthread_create(&t[k], NULL, sg_par_run, &a)) break;
    sg_par_run(&a); while (k--) pthread_join(t[k], NULL);
}
static void sg_camera(SgFrame *f, VwV3 eye, VwV3 at, float fov, int w, int h) {
    const VwV3 F = vw3_norm(vw3_sub(at, eye)), R = vw3_norm(vw3_cross(F, vw_v3(0, 1, 0))), U = vw3_cross(R, F); const float k = (float)h * .5f / tanf(fov * SG_PI / 360);
    const float a[4][4] = {{eye.x, eye.y, eye.z, 0}, {R.x, R.y, R.z, (float)w * .5f}, {U.x, U.y, U.z, (float)h * .5f}, {F.x, F.y, F.z, k}}; memcpy(f->eye, a[0], 16); memcpy(f->R, a[1], 16); memcpy(f->U, a[2], 16); memcpy(f->F, a[3], 16); f->w = w; f->h = h;
}
static void sg_project(const SgFrame *f, VwV3 p, float o[3]) {
    const VwV3 q = vw_v3(p.x - f->eye[0], p.y - f->eye[1], p.z - f->eye[2]); const float z = q.x * f->F[0] + q.y * f->F[1] + q.z * f->F[2], k = f->F[3] / (fabsf(z) < 1e-5f ? 1e-5f : z);
    o[0] = f->R[3] + (q.x * f->R[0] + q.y * f->R[1] + q.z * f->R[2]) * k; o[1] = f->U[3] - (q.x * f->U[0] + q.y * f->U[1] + q.z * f->U[2]) * k; o[2] = z;
}
/* tudo o que um penteado precisa para ser desenhado num quadro */
typedef struct { const SgGroom *g; const SgSdf *sdf; float (*pt)[4]; float (*col)[3]; SgVol vol; SgDom dom[SG_NLIGHT]; SgMass mass; SgFrame f; } SgHair;
static void sg_exp_job(void *c, int b) { SgHair *h = c; for (int i = b * 256; i < (b + 1) * 256 && i < h->g->ns; i++) sg_expand(h->g, (const float (*)[4])h->g->gp, h->sdf, i, h->pt + (size_t)i * h->g->st.np); }
static VwV3 sg_tan(const float (*p)[4], int k, int np) { const float *a = p[k ? k - 1 : 0], *b = p[k + 1 < np ? k + 1 : np - 1]; return vw3_norm(vw_v3(b[0] - a[0], b[1] - a[1], b[2] - a[2])); }
static VwV3 sg_shade_at(const SgHair *h, VwV3 p, VwV3 T, float jit) {
    const SgFrame *f = &h->f; const VwV3 V = vw3_norm(vw_v3(f->eye[0] - p.x, f->eye[1] - p.y, f->eye[2] - p.z)); const float so = vw_clampf(vw3_dot(V, T), -.999f, .999f), co = sqrtf(1 - so * so); SgAp ap; sg_ap(f, so, co, jit, &ap);
    VwV3 c = sg_fiber_amb(f, &h->vol, p, T);
    for (int l = 0; l < f->nlight; l++) { const SgLight *L = &f->light[l]; c = vw3_add(c, vw3_had(vw_v3(L->col[0], L->col[1], L->col[2]), sg_fiber_light(f, &ap, T, V, so, co, vw_v3(L->dir[0], L->dir[1], L->dir[2]), sg_dom_at(f, L, &h->dom[l], p)))); }
    return c;
}
static void sg_shade_job(void *c, int b) {
    SgHair *h = c; const int np = h->g->st.np;
    for (int i = b * 256; i < (b + 1) * 256 && i < h->g->ns; i++) { const float (*p)[4] = (const float (*)[4])h->pt + (size_t)i * np; for (int k = 0; k < np; k++) { const VwV3 q = sg_shade_at(h, vw_v3(p[k][0], p[k][1], p[k][2]), sg_tan(p, k, np), sg_rnd(h->g->s[i].seed, 40)); float *o = h->col[(size_t)i * np + k]; o[0] = q.x; o[1] = q.y; o[2] = q.z; } }
}
static void sg_hair_free(SgHair *h) { free(h->pt); free(h->col); sg_vol_free(&h->vol); for (int l = 0; l < SG_NLIGHT; l++) { free(h->dom[l].z); free(h->dom[l].l); } sg_mass_free(&h->mass); memset(h, 0, sizeof *h); }
static void sg_frame_hair(SgFrame *f, const SgGroom *g) {      /* partes por trecho: o bastante para a curva nao mostrar quina */
    const VwV3 e = vw_v3(f->eye[0], f->eye[1], f->eye[2]), p = vw_v3(g->s[0].root[0], g->s[0].root[1], g->s[0].root[2]); const float px = f->F[3] * g->st.len / (float)(g->st.np - 1) / fmaxf(vw3_len(vw3_sub(e, p)), .05f);
    f->ns = g->ns; f->np = g->st.np; f->sub = (int)vw_clampf(ceilf(px / 5), 1, 6); f->wscale = 1;
}
/* fios -> densidade -> massa -> mapas de luz -> cor. As lampadas ja estao em f (dir e col) */
static void sg_hair_build(SgHair *h, const SgGroom *g, const SgSdf *sdf, const SgFrame *f, VwV3 blo, VwV3 bhi, float deep) {
    memset(h, 0, sizeof *h); h->g = g; h->sdf = sdf; h->f = *f; const size_t n = (size_t)g->ns * g->st.np; h->pt = xalloc(n, sizeof *h->pt); h->col = xalloc(n, sizeof *h->col);
    sg_par(g->ns / 256 + 1, sg_exp_job, h); sg_vol_make(&h->vol, (const float (*)[4])h->pt, g->ns, g->st.np, sdf, .004f); if (deep > 0) sg_mass_make(&h->mass, &h->vol, sdf, deep);
    sg_fiber_setup(&h->f, &g->st); const SgVol *v = &h->vol; VwV3 lo = vw3_min(v->o, blo), hi = vw3_max(vw_v3(v->o.x + v->h * v->n[0], v->o.y + v->h * v->n[1], v->o.z + v->h * v->n[2]), bhi);
    h->f.alpha[2] = .20f; h->f.alpha[3] = v->h; h->f.grid[0] = v->o.x; h->f.grid[1] = v->o.y; h->f.grid[2] = v->o.z; for (int k = 0; k < 3; k++) h->f.gdim[k] = v->n[k];
    if (!h->f.dom) h->f.dom = 1024;
    sg_frame_hair(&h->f, g);
    for (int l = 0; l < f->nlight; l++) { SgLight *L = &h->f.light[l]; sg_light_make(L, vw_v3(L->dir[0], L->dir[1], L->dir[2]), vw_v3(L->col[0], L->col[1], L->col[2]), lo, hi); sg_dom_make(&h->f, L, &h->dom[l], (const float (*)[4])h->pt, g->ns, g->st.np, h->f.wscale); }
    sg_par(g->ns / 256 + 1, sg_shade_job, h);
}

/* ---- o rasterizador ---- */
/* area do pixel coberta por um trecho reto: largura vezes comprimento, os dois contra um pixel de lado 1 girado com o fio */
static float sg_cover(float px, float py, const float *a, const float *b, float ha, float hb, float *t) {
    const float ex = b[0] - a[0], ey = b[1] - a[1], L = sqrtf(ex * ex + ey * ey); if (L < 1e-4f) { *t = 0; return 0; }
    const float ux = ex / L, uy = ey / L, rx = px - a[0], ry = py - a[1], s = rx * ux + ry * uy, d = fabsf(rx * uy - ry * ux); *t = vw_clampf(s / L, 0, 1); const float hw = ha + (hb - ha) * *t;
    const float w = vw_clampf(d + hw, -.5f, .5f) - vw_clampf(d - hw, -.5f, .5f), l = vw_clampf(L - s, -.5f, .5f) + vw_clampf(s, -.5f, .5f); return l > 0 ? w * l : 0;
}
static void sg_cr(const float (*p)[4], int k, int np, float t, float o[4]) {      /* Catmull-Rom entre k e k + 1 */
    const float *a = p[k ? k - 1 : 0], *b = p[k], *c = p[k + 1], *d = p[k + 2 < np ? k + 2 : np - 1]; const float t2 = t * t, t3 = t2 * t;
    for (int i = 0; i < 4; i++) o[i] = (2 * t3 - 3 * t2 + 1) * b[i] + (t3 - 2 * t2 + t) * .5f * (c[i] - a[i]) + (3 * t2 - 2 * t3) * c[i] + (t3 - t2) * .5f * (d[i] - b[i]);
}
typedef struct { float a[3], b[3], ha, hb; } SgSeg;
static int sg_seg(const SgHair *h, uint32_t id, SgSeg *s) {
    const SgFrame *f = &h->f; const uint32_t per = (uint32_t)(f->np - 1) * (uint32_t)f->sub, i = id / per, r = id % per; const int k = (int)(r / (uint32_t)f->sub), j = (int)(r % (uint32_t)f->sub); const float (*p)[4] = (const float (*)[4])h->pt + (size_t)i * f->np; float u[4], v[4];
    sg_cr(p, k, f->np, (float)j / (float)f->sub, u); sg_cr(p, k, f->np, (float)(j + 1) / (float)f->sub, v); sg_project(f, vw_v3(u[0], u[1], u[2]), s->a); sg_project(f, vw_v3(v[0], v[1], v[2]), s->b); if (s->a[2] < f->zn || s->b[2] < f->zn) return 0;
    s->ha = u[3] * f->wscale * f->F[3] / s->a[2]; s->hb = v[3] * f->wscale * f->F[3] / s->b[2]; return 1;
}
typedef struct { float z, a, c[3]; int px; } SgFrag;
typedef struct { const SgHair *h; const float *depth; float *out; int tw, th; uint32_t *start, *ids; int64_t frags; } SgRast;      /* out: rgb ja pesado por alfa, e transmitancia */
#define SG_RT 32
static int sg_frag_cmp(const void *a, const void *b) { const SgFrag *x = a, *y = b; return x->px != y->px ? (x->px < y->px ? -1 : 1) : x->z < y->z ? -1 : x->z > y->z; }
static void sg_tile_job(void *ctx, int t) {
    SgRast *r = ctx; const SgHair *h = r->h; const SgFrame *f = &h->f; const int X0 = t % r->tw * SG_RT, Y0 = t / r->tw * SG_RT, X1 = X0 + SG_RT < f->w ? X0 + SG_RT : f->w, Y1 = Y0 + SG_RT < f->h ? Y0 + SG_RT : f->h; size_t n = 0, cap = 4096; SgFrag *fr = xalloc(cap, sizeof *fr); const uint32_t per = (uint32_t)(f->np - 1) * (uint32_t)f->sub;
    for (uint32_t q = r->start[t]; q < r->start[t + 1]; q++) {
        const uint32_t id = r->ids[q]; SgSeg s; if (!sg_seg(h, id, &s)) continue; const float m = fmaxf(s.ha, s.hb) + .75f; const uint32_t i = id / per, k = id % per; const float *c0 = h->col[(size_t)i * f->np + k / (uint32_t)f->sub], *c1 = c0 + 3; const float u0 = (float)(k % (uint32_t)f->sub) / (float)f->sub, du = 1.f / (float)f->sub;
        int x0 = (int)floorf(fminf(s.a[0], s.b[0]) - m), x1 = (int)floorf(fmaxf(s.a[0], s.b[0]) + m), y0 = (int)floorf(fminf(s.a[1], s.b[1]) - m), y1 = (int)floorf(fmaxf(s.a[1], s.b[1]) + m); if (x0 < X0) x0 = X0; if (y0 < Y0) y0 = Y0; if (x1 >= X1) x1 = X1 - 1; if (y1 >= Y1) y1 = Y1 - 1;
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            float tt; const float a = sg_cover((float)x + .5f, (float)y + .5f, s.a, s.b, s.ha, s.hb, &tt); if (a < 1e-4f) continue; const float z = s.a[2] + (s.b[2] - s.a[2]) * tt; if (r->depth && z > r->depth[(size_t)y * f->w + x]) continue;
            if (n == cap) { cap *= 2; fr = realloc(fr, cap * sizeof *fr); if (!fr) abort(); }
            const float u = u0 + du * tt; const SgFrag g = {z, a, {c0[0] + (c1[0] - c0[0]) * u, c0[1] + (c1[1] - c0[1]) * u, c0[2] + (c1[2] - c0[2]) * u}, (y - Y0) * SG_RT + x - X0}; fr[n++] = g;
        }
    }
    qsort(fr, n, sizeof *fr, sg_frag_cmp); __atomic_fetch_add(&r->frags, (int64_t)n, __ATOMIC_RELAXED);
    for (size_t i = 0; i < n; i++) { float *o = r->out + ((size_t)(Y0 + fr[i].px / SG_RT) * f->w + X0 + fr[i].px % SG_RT) * 4; for (int c = 0; c < 3; c++) o[c] += o[3] * fr[i].a * fr[i].c[c]; o[3] *= 1 - fr[i].a; }
    free(fr);
}
/* out: w * h * 4, pre-multiplicado, out[3] = quanto do fundo passa. depth: profundidade do que e solido (ou NULL) */
static int64_t sg_hair_raster(const SgHair *h, const float *depth, float *out) {
    const SgFrame *f = &h->f; SgRast r = {h, depth, out, (f->w + SG_RT - 1) / SG_RT, (f->h + SG_RT - 1) / SG_RT, NULL, NULL, 0}; const int nt = r.tw * r.th; const uint32_t N = (uint32_t)f->ns * (uint32_t)(f->np - 1) * (uint32_t)f->sub; r.start = xalloc((size_t)nt + 2, 4);
    for (long i = 0; i < (long)f->w * f->h; i++) { out[i * 4] = out[i * 4 + 1] = out[i * 4 + 2] = 0; out[i * 4 + 3] = 1; }
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t id = 0; id < N; id++) {
            SgSeg s; if (!sg_seg(h, id, &s)) continue; const float m = fmaxf(s.ha, s.hb) + .75f; int x0 = (int)floorf((fminf(s.a[0], s.b[0]) - m) / SG_RT), x1 = (int)floorf((fmaxf(s.a[0], s.b[0]) + m) / SG_RT), y0 = (int)floorf((fminf(s.a[1], s.b[1]) - m) / SG_RT), y1 = (int)floorf((fmaxf(s.a[1], s.b[1]) + m) / SG_RT);
            if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= r.tw) x1 = r.tw - 1; if (y1 >= r.th) y1 = r.th - 1;
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { const int t = y * r.tw + x; if (!pass) r.start[t + 2]++; else r.ids[r.start[t + 1]++] = id; }
        }
        if (!pass) { for (int t = 0; t < nt; t++) r.start[t + 2] += r.start[t + 1]; r.ids = xalloc((size_t)r.start[nt + 1] + 1, 4); }
    }
    sg_par(nt, sg_tile_job, &r); free(r.start); free(r.ids); return r.frags;
}

/* ---- solidos na CPU (corpo e massa), so para a imagem de referencia: profundidade, triangulo e pesos ---- */
typedef struct { int w, h; float *z, (*b)[2]; int *id; } SgGbuf;      /* id: -1 vazio; t = corpo; -2 - t = massa */
static void sg_solid(const SgFrame *f, const VwV3 *p, const uint32_t *ix, int nt, int mass, SgGbuf *g) {
    for (int t = 0; t < nt; t++) {
        float s[3][3]; const uint32_t *x = ix + (size_t)t * 3; for (int k = 0; k < 3; k++) sg_project(f, p[x[k]], s[k]); if (s[0][2] < f->zn || s[1][2] < f->zn || s[2][2] < f->zn) continue;
        const float A = (s[1][0] - s[0][0]) * (s[2][1] - s[0][1]) - (s[1][1] - s[0][1]) * (s[2][0] - s[0][0]); if (fabsf(A) < 1e-9f) continue;
        int x0 = (int)fminf(s[0][0], fminf(s[1][0], s[2][0])), x1 = (int)fmaxf(s[0][0], fmaxf(s[1][0], s[2][0])) + 1, y0 = (int)fminf(s[0][1], fminf(s[1][1], s[2][1])), y1 = (int)fmaxf(s[0][1], fmaxf(s[1][1], s[2][1])) + 1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= f->w) x1 = f->w - 1; if (y1 >= f->h) y1 = f->h - 1;
        for (int Y = y0; Y <= y1; Y++) for (int X = x0; X <= x1; X++) {
            const float px = (float)X + .5f, py = (float)Y + .5f; float b[3]; b[2] = ((s[1][0] - s[0][0]) * (py - s[0][1]) - (s[1][1] - s[0][1]) * (px - s[0][0])) / A; b[1] = ((px - s[0][0]) * (s[2][1] - s[0][1]) - (py - s[0][1]) * (s[2][0] - s[0][0])) / A; b[0] = 1 - b[1] - b[2]; if (b[0] < 0 || b[1] < 0 || b[2] < 0) continue;
            const float z = 1 / (b[0] / s[0][2] + b[1] / s[1][2] + b[2] / s[2][2]); const size_t i = (size_t)Y * f->w + X; if (z >= g->z[i]) continue; g->z[i] = z; g->id[i] = mass ? -2 - t : t; g->b[i][0] = b[1] * z / s[1][2]; g->b[i][1] = b[2] * z / s[2][2];
        }
    }
}
static VwV3 sg_lerp3(const VwV3 *a, const uint32_t *x, const float *b) { return vw3_add(vw3_mul(a[x[0]], 1 - b[0] - b[1]), vw3_add(vw3_mul(a[x[1]], b[0]), vw3_mul(a[x[2]], b[1]))); }
static float sg_film(float x) { x = fmaxf(x, 0); return vw_clampf((x * (2.51f * x + .03f)) / (x * (2.43f * x + .59f) + .14f), 0, 1); }      /* curva de filme (ajuste de Narkowicz 2015) */
static uint8_t sg_srgb(float x, float r) { x = x <= .0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - .055f; return (uint8_t)(vw_clampf(x + r, 0, 1) * 255 + .5f); }      /* r: ruido de um nivel, contra faixas no fundo liso */
/* cor de um ponto do corpo: textura, difusa, brilho e a sombra do cabelo. Simples de proposito: a imagem boa da pele e da placa */
static VwV3 sg_body_shade(const SgHair *h, const SgChar *c, int t, const float *b, VwV3 p, VwV3 V) {
    const SgFrame *q = &h->f; const uint32_t *x = c->all.ix + (size_t)t * 3; VwV3 n = vw3_norm(sg_lerp3(c->all.n, x, b)), alb = vw_v3(.42f, .30f, .24f), o = vw_v3(0, 0, 0); float rough = .5f; if (vw3_dot(n, V) < 0) n = vw3_mul(n, -1);
    if (c->on) {
        const VwTri *tr = &c->g.tri[c->tri[t]]; const VwInst *in = &c->g.inst[tr->inst]; const VwPrim *pr = &c->s.prim[in->prim]; const VwMat *m = &c->s.mat[pr->mat]; alb = vw_v3(m->base[0], m->base[1], m->base[2]); rough = vw_clampf(m->rough, .3f, 1);
        if (m->sb.tex >= 0 && pr->uv[m->sb.uv]) { float uv[6], col[4]; const float *U = pr->uv[m->sb.uv]; for (int k = 0; k < 2; k++) uv[k] = uv[k + 2] = uv[k + 4] = U[(tr->v[0] - in->v0) * 2 + k] * (1 - b[0] - b[1]) + U[(tr->v[1] - in->v0) * 2 + k] * b[0] + U[(tr->v[2] - in->v0) * 2 + k] * b[1]; vw_tex(&c->s, &m->sb, uv, 1, col); alb = vw3_had(alb, vw_v3(col[0], col[1], col[2])); }
    }
    { const float r = (c->root[x[0]] * (1 - b[0] - b[1]) + c->root[x[1]] * b[0] + c->root[x[2]] * b[1]) * .9f; const VwV3 hc = vw_v3(.05f + .16f * expf(-.7f * q->sigma[0]), .05f + .15f * expf(-.7f * q->sigma[1]), .05f + .13f * expf(-.7f * q->sigma[2])); alb = sg_mix(alb, hc, r); }      /* a raiz dos fios escurece a pele */
    float nn[6]; sg_vol_dir(&h->vol, vw3_add(p, vw3_mul(n, 2.2f * h->vol.h)), nn, 0);
    for (int d = 0; d < 6; d++) { const float w = fmaxf(0, n.x * SG_AX[d][0] + n.y * SG_AX[d][1] + n.z * SG_AX[d][2]); o = vw3_add(o, vw3_mul(vw3_had(alb, sg_env(q, vw_v3(SG_AX[d][0], SG_AX[d][1], SG_AX[d][2]))), w * w * expf(-nn[d]))); }
    for (int l = 0; l < q->nlight; l++) {
        const SgLight *L = &q->light[l]; const VwV3 ld = vw_v3(L->dir[0], L->dir[1], L->dir[2]), hv = vw3_norm(vw3_add(ld, V)); const float nl = vw3_dot(n, ld); if (nl <= 0) continue;
        const float nh = fmaxf(0, vw3_dot(n, hv)), a = rough * rough, dd = nh * nh * (a * a - 1) + 1, sp = .04f * a * a / (SG_PI * dd * dd) / (4 * fmaxf(.1f, vw3_dot(hv, ld) * vw3_dot(hv, ld)) * (rough + .5f)); o = vw3_add(o, vw3_mul(vw3_had(vw_v3(L->col[0], L->col[1], L->col[2]), vw3_add(vw3_mul(alb, 1 / SG_PI), vw_v3(sp, sp, sp))), nl * sg_dom_soft(q, L, &h->dom[l], p)));
    }
    return o;
}
typedef struct { SgHair *h; const SgChar *c; int nh; SgGbuf g; float **o; int ss, show, W; const SgFrame *f; uint8_t *rgba; float *lin; } SgRefJob;
static void sg_ref_row(void *ctx, int y) {
    SgRefJob *J = ctx; SgHair *h = J->h; const SgFrame *q = &h->f, *f = J->f; const int ss = J->ss;
    for (int x = 0; x < J->W; x++) {
        VwV3 s = vw_v3(0, 0, 0);
        for (int j = 0; j < ss; j++) for (int i = 0; i < ss; i++) {
            const int X = x * ss + i, Y = y * ss + j; const size_t c = (size_t)Y * q->w + X; VwV3 b = sg_mix(vw_v3(.30f, .32f, .35f), vw_v3(.13f, .14f, .16f), (float)Y / (float)q->h); const int id = J->g.id[c]; float T = 1; VwV3 a = vw_v3(0, 0, 0);
            for (int k = 0; k < J->nh; k++) { const float *e = J->o[k] + c * 4; a = vw3_add(a, vw3_mul(vw_v3(e[0], e[1], e[2]), T)); T *= e[3]; }
            if (J->show == 2) { s = vw3_add(s, vw_v3(1 - T, 1 - T, 1 - T)); continue; }
            if (id != -1 && T > .002f) {
                const float z = J->g.z[c], sx = ((float)X + .5f - q->R[3]) / q->F[3] * z, sy = (q->U[3] - (float)Y - .5f) / q->F[3] * z; const VwV3 p = vw_v3(q->eye[0] + q->F[0] * z + q->R[0] * sx + q->U[0] * sy, q->eye[1] + q->F[1] * z + q->R[1] * sx + q->U[1] * sy, q->eye[2] + q->F[2] * z + q->R[2] * sx + q->U[2] * sy);
                if (id < -1) { const uint32_t *t = h->mass.ix + (size_t)(-2 - id) * 3; b = J->show == 1 ? vw_v3(4, 0, 4) : sg_shade_at(h, p, vw3_norm(sg_lerp3(h->mass.t, t, J->g.b[c])), .5f); } else b = sg_body_shade(h, J->c, id, J->g.b[c], p, vw3_norm(vw_v3(q->eye[0] - p.x, q->eye[1] - p.y, q->eye[2] - p.z)));
            }
            s = vw3_add(s, vw3_add(a, vw3_mul(b, T)));
        }
        s = vw3_mul(s, 1.f / (float)(ss * ss)); if (J->lin) { float *d = J->lin + ((size_t)y * J->W + x) * 3; d[0] = s.x; d[1] = s.y; d[2] = s.z; } uint8_t *d = J->rgba + ((size_t)y * J->W + x) * 4; const float e = f->sky[3], r = (sg_rnd((uint32_t)x * 7919u, (uint32_t)y) - .5f) / 255;
        if (J->show == 2) d[0] = d[1] = d[2] = sg_srgb(s.x, 0); else { d[0] = sg_srgb(sg_film(s.x * e), r); d[1] = sg_srgb(sg_film(s.y * e), r); d[2] = sg_srgb(sg_film(s.z * e), r); }
        d[3] = 255;
    }
}
/* imagem inteira de referencia; h[0] e o cabelo, os outros (sobrancelha, cilios) ficam atras dele. show: 0 normal, 1 massa em rosa vivo, 2 so a cobertura dos fios */
static void sg_ref_image(SgHair *h, int nh, const SgChar *c, int ss, int show, uint8_t *rgba, float *lin) {
    const SgFrame f = h->f; SgRefJob J = {.h = h, .c = c, .nh = nh, .ss = ss, .show = show, .W = f.w, .f = &f, .rgba = rgba, .lin = lin}; float *o[8];
    for (int k = 0; k < nh; k++) { SgFrame *q = &h[k].f; q->w *= ss; q->h *= ss; q->R[3] *= (float)ss; q->U[3] *= (float)ss; q->F[3] *= (float)ss; sg_frame_hair(q, h[k].g); }
    const SgFrame *q = &h->f; const size_t N = (size_t)q->w * q->h; SgGbuf g = {q->w, q->h, xalloc(N, 4), xalloc(N, 8), xalloc(N, 4)}; for (size_t i = 0; i < N; i++) { g.z[i] = 1e9f; g.id[i] = -1; }
    sg_solid(q, c->all.p, c->all.ix, c->all.nt, 0, &g); if (h->mass.nt) sg_solid(q, h->mass.p, h->mass.ix, h->mass.nt, 1, &g);
    for (int k = 0; k < nh; k++) { o[k] = xalloc(N * 4, 4); sg_hair_raster(&h[k], g.z, o[k]); } J.g = g; J.o = o; sg_par(f.h, sg_ref_row, &J);
    for (int k = 0; k < nh; k++) { free(o[k]); SgFrame *r = &h[k].f; r->w = f.w; r->h = f.h; r->R[3] = f.R[3]; r->U[3] = f.U[3]; r->F[3] = f.F[3]; sg_frame_hair(r, h[k].g); } free(g.z); free(g.b); free(g.id);
}
