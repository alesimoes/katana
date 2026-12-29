/* ---------- studio/city/photo.c: fotografa a cidade pronta ----------
 * Le o proprio .glb gravado (com as texturas, as cores e os modelos repetidos por referencia) e o fotografa pelo tracado de caminhos de studio/tech:
 * sol, ceu com nuvens, sombra e luz que rebate. A foto mostra o que esta no arquivo. Prefixo cph_. */
typedef struct { int w[12], h[12], nl; uint8_t *px[12]; } CphTex;
typedef struct { float base[3], metal, rough, ns, emit[3]; int col, mr, nr, glass, leaf, water; } CphMat;
static struct { CphTex *tx; int ntx; CphMat *m; int nm; uint16_t (*c)[3]; const TqMesh *g; float pix, lamp; } g_cph;      /* lamp: quanto a chama brilha na foto */
static TqV cph_texel(const CphTex *t, int l, float u, float v, int lin) {
    const int w = t->w[l], h = t->h[l]; u = (u - floorf(u)) * w - .5f; v = (v - floorf(v)) * h - .5f; const int x = (int)floorf(u), y = (int)floorf(v); const float fx = u - x, fy = v - y; TqV c = {0};
    for (int k = 0; k < 4; k++) { const int X = ((x + (k & 1)) % w + w) % w, Y = ((y + (k >> 1)) % h + h) % h; const uint8_t *q = t->px[l] + 3 * ((size_t)Y * w + X); const TqV e = tq_v(q[0] / 255.f, q[1] / 255.f, q[2] / 255.f); c = tq_mad(c, lin ? e : tq_vlinear(e), (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy)); }
    return c;
}
static TqV cph_sample(int ti, const TqPoint *p, int lin) {
    const CphTex *t = &g_cph.tx[ti]; const float per = tq_len(p->dpdu), f = log2f(fmaxf(1e-6f, p->t * g_cph.pix * t->w[0] / fmaxf(per, 1e-3f))) + .35f; const int a = (int)tq_clamp(floorf(f), 0, t->nl - 1), b = a + 1 < t->nl ? a + 1 : a;
    const TqV x = cph_texel(t, a, p->uv[0], p->uv[1], lin); if (f <= 0 || a == b) return x;
    return tq_mix(x, cph_texel(t, b, p->uv[0], p->uv[1], lin), f - floorf(f));
}
static void cph_shade(const TqMat *m, const TqPoint *p, TqSurf *s) {
    const CphMat *q = &g_cph.m[(int)m->a[0]]; const TqMesh *g = g_cph.g; const int *t = g->t[p->id]; const float w[3] = {1 - p->u - p->v, p->u, p->v}; TqV c = {0}; for (int k = 0; k < 3; k++) c = tq_mad(c, tq_v(g_cph.c[t[k]][0], g_cph.c[t[k]][1], g_cph.c[t[k]][2]), w[k] / 16384.f);
    s->base = tq_had(tq_v(q->base[0], q->base[1], q->base[2]), c); s->metal = q->metal; s->rough = q->rough;
    if (q->col >= 0) s->base = tq_had(s->base, cph_sample(q->col, p, 0));
    if (q->mr >= 0) { const TqV r = cph_sample(q->mr, p, 1); s->rough *= r.y; s->metal *= r.z; }
    if (q->nr >= 0) {
        const TqV e = cph_sample(q->nr, p, 1), a = g->p[t[0]], d1 = tq_sub(g->p[t[1]], a), d2 = tq_sub(g->p[t[2]], a); const float u1 = g->uv[t[1]][0] - g->uv[t[0]][0], v1 = g->uv[t[1]][1] - g->uv[t[0]][1], u2 = g->uv[t[2]][0] - g->uv[t[0]][0], v2 = g->uv[t[2]][1] - g->uv[t[0]][1], det = u1 * v2 - u2 * v1;
        if (fabsf(det) > 1e-14f) { const TqV pv = tq_mul(tq_sub(tq_mul(d2, u1), tq_mul(d1, u2)), 1 / det); TqV T = tq_norm(tq_mad(p->dpdu, s->n, -tq_dot(p->dpdu, s->n))), B = tq_cross(s->n, T); if (tq_dot(B, pv) < 0) B = tq_mul(B, -1); s->n = tq_norm(tq_add(tq_add(tq_mul(T, (e.x * 2 - 1) * q->ns), tq_mul(B, -(e.y * 2 - 1) * q->ns)), tq_mul(s->n, fmaxf(.05f, e.z * 2 - 1)))); }
    }
    s->rough = fmaxf(s->rough, .04f); if (q->glass) { s->base = q->glass == 2 ? tq_v(sqrtf(q->base[0]), sqrtf(q->base[1]), sqrtf(q->base[2])) : tq_v(.86f, .9f, .89f); s->rough = .02f; s->metal = 0; s->trans = .92f; s->thin = 1; s->ior = 1.5f; }
    if (q->water) { s->base = tq_v(.02f, .05f, .045f); s->rough = .06f; s->n = tq_norm(tq_v(.05f * tq_fbm(tq_mul(p->p, 1.3f), 3), 1, .05f * tq_fbm(tq_mul(tq_add(p->p, tq_g(9)), 1.3f), 3))); }
    if (q->emit[0] > 0) s->emit = tq_mul(tq_v(q->emit[0], q->emit[1], q->emit[2]), g_cph.lamp);
    s->coat_n = s->n;
}
static int cph_texture(const MtlGlb *g, int ti) {      /* textura do arquivo -> niveis; cada imagem uma vez */
    const MtlJ *im = mtl_jat(mtl_jget(g->j, "images"), (int)mtl_jnum(mtl_jat(mtl_jget(g->j, "textures"), ti), "source", -1)), *bv = im ? mtl_jat(mtl_jget(g->j, "bufferViews"), (int)mtl_jnum(im, "bufferView", -1)) : NULL; if (!bv) return -1;
    const size_t off = (size_t)mtl_jnum(bv, "byteOffset", 0), n = (size_t)mtl_jnum(bv, "byteLength", 0); if (off + n > g->bin.n) return -1;
    Img im2; char e[200]; memset(&im2, 0, sizeof im2); if (!img_decode(g->bin.p + off, n, &im2, 0, e, sizeof e)) return -1;
    g_cph.tx = tq_grow(g_cph.tx, (size_t)g_cph.ntx + 1, sizeof *g_cph.tx); CphTex *t = &g_cph.tx[g_cph.ntx]; memset(t, 0, sizeof *t); t->w[0] = im2.w; t->h[0] = im2.h; t->px[0] = im2.rgb; t->nl = 1; free(im2.alpha);
    while (t->nl < 12 && t->w[t->nl - 1] > 1 && t->h[t->nl - 1] > 1) { const int l = t->nl, w = t->w[l - 1] / 2, h = t->h[l - 1] / 2, W = t->w[l - 1]; const uint8_t *s = t->px[l - 1]; uint8_t *d = xalloc((size_t)w * h, 3); for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) { const size_t a = ((size_t)(2 * y) * W + 2 * x) * 3 + (size_t)c; d[((size_t)y * w + x) * 3 + c] = (uint8_t)((s[a] + s[a + 3] + s[a + 3 * (size_t)W] + s[a + 3 * (size_t)W + 3] + 2) / 4); } t->w[l] = w; t->h[l] = h; t->px[l] = d; t->nl++; }
    return g_cph.ntx++;
}
static void cph_free(void) { for (int i = 0; i < g_cph.ntx; i++) for (int l = 0; l < g_cph.tx[i].nl; l++) free(g_cph.tx[i].px[l]); free(g_cph.tx); free(g_cph.m); free(g_cph.c); memset(&g_cph, 0, sizeof g_cph); }
static void cph_mats(const MtlGlb *g) {
    const MtlJ *ma = mtl_jget(g->j, "materials"); const int n = mtl_jlen(ma), nt = mtl_jlen(mtl_jget(g->j, "textures")); int *seen = xalloc((size_t)nt + 1, sizeof *seen); for (int i = 0; i < nt; i++) seen[i] = -2; g_cph.m = xalloc((size_t)n + 1, sizeof *g_cph.m); g_cph.nm = n + 1;
    int i = 0; for (const MtlJ *m = ma ? ma->c : NULL; m; m = m->next, i++) {
        CphMat *q = &g_cph.m[i]; const MtlJ *p = mtl_jget(m, "pbrMetallicRoughness"), *b = mtl_jget(p, "baseColorFactor"); for (int k = 0; k < 3; k++) q->base[k] = (float)mtl_jval(mtl_jat(b, k), 1); q->metal = (float)mtl_jnum(p, "metallicFactor", 1); q->rough = (float)mtl_jnum(p, "roughnessFactor", 1); q->ns = (float)mtl_jnum(mtl_jget(m, "normalTexture"), "scale", 1);
        int *to[3] = {&q->col, &q->mr, &q->nr}; const MtlJ *tx[3] = {mtl_jget(p, "baseColorTexture"), mtl_jget(p, "metallicRoughnessTexture"), mtl_jget(m, "normalTexture")}; for (int k = 0; k < 3; k++) { *to[k] = -1; const int t = (int)mtl_jnum(tx[k], "index", -1); if (t < 0 || t >= nt) continue; if (seen[t] == -2) seen[t] = cph_texture(g, t); *to[k] = seen[t]; }
        const MtlJ *nm = mtl_jget(m, "name"); q->glass = nm && mtl_streq(nm, "glass") ? 1 : nm && nm->s && !strncmp(nm->s, "stained_", 8) ? 2 : 0; { const MtlJ *em = mtl_jget(m, "emissiveFactor"); const double st = mtl_jnum(mtl_jget(mtl_jget(m, "extensions"), "KHR_materials_emissive_strength"), "emissiveStrength", 1); for (int k = 0; k < 3; k++) q->emit[k] = mtl_jget(m, "emissiveTexture") ? 0 : (float)(mtl_jval(mtl_jat(em, k), 0) * st); } q->water = nm && mtl_streq(nm, "water"); q->leaf = nm && (mtl_streq(nm, "foliage") || mtl_streq(nm, "foliage_light") || mtl_streq(nm, "needles") || mtl_streq(nm, "palm_leaf"));
    }
    g_cph.m[n] = (CphMat){{.6f, .6f, .6f}, 0, .8f, 1, {0, 0, 0}, -1, -1, -1, 0, 0, 0}; free(seen);
}
typedef struct { TqMesh m; int cv, ct; } CphFlat;
static void cph_prim(CphFlat *o, const MtlGlb *g, const MtlJ *p, const WdM *w, double dist) {
    const MtlJ *at = mtl_jget(p, "attributes"); const int ip = (int)mtl_jnum(at, "POSITION", -1), in = (int)mtl_jnum(at, "NORMAL", -1), iu = (int)mtl_jnum(at, "TEXCOORD_0", -1), ic = (int)mtl_jnum(at, "COLOR_0", -1), ix = (int)mtl_jnum(p, "indices", -1); MtlAcc P, N, U, C, I; int mi = (int)mtl_jnum(p, "material", -1); if (mi < 0 || mi >= g_cph.nm) mi = g_cph.nm - 1;
    if (ip < 0 || in < 0 || !mtl_acc_get(g, ip, &P) || !mtl_acc_get(g, in, &N) || (ix >= 0 && !mtl_acc_get(g, ix, &I)) || P.ct != 5126 || N.ct != 5126) return;
    if (ix < 0) { memset(&I, 0, sizeof I); I.n = P.n / 3 * 3; }      /* sem indices: cada tres vertices, um triangulo */
    const int hu = iu >= 0 && mtl_acc_get(g, iu, &U) && U.ct == 5126, hc = ic >= 0 && mtl_acc_get(g, ic, &C) && (C.ct == 5126 || C.ct == 5123);
    /* folha longe: uma em cada st, maior, com a mesma area de copa */
    const int leaf = g_cph.m[mi].leaf && P.n > 4000 && P.n % 4 == 0 && I.n == P.n / 4 * 6, st = !leaf ? 1 : dist > 140 ? 16 : dist > 60 ? 4 : 1; const float grow = sqrtf((float)st);
    const int nv = st == 1 ? P.n : P.n / 4 / st * 4, nt = st == 1 ? I.n / 3 : nv / 2, v0 = o->m.nv, t0 = o->m.nt;
    if (v0 + nv > o->cv) { o->cv = (v0 + nv) + (v0 + nv) / 2 + 1024; o->m.p = tq_grow(o->m.p, (size_t)o->cv, sizeof(TqV)); o->m.n = tq_grow(o->m.n, (size_t)o->cv, sizeof(TqV)); o->m.uv = tq_grow(o->m.uv, (size_t)o->cv, sizeof *o->m.uv); g_cph.c = tq_grow(g_cph.c, (size_t)o->cv, sizeof *g_cph.c); }
    if (t0 + nt > o->ct) { o->ct = (t0 + nt) + (t0 + nt) / 2 + 1024; o->m.t = tq_grow(o->m.t, (size_t)o->ct, sizeof *o->m.t); o->m.m = tq_grow(o->m.m, (size_t)o->ct, 2); }
    for (int i = 0; i < nv; i++) {
        const int s = st == 1 ? i : i / 4 * st * 4 + i % 4; float a[3], n[3], c[3] = {1, 1, 1}; memcpy(a, P.p + (size_t)P.stride * (size_t)s, 12); memcpy(n, N.p + (size_t)N.stride * (size_t)s, 12); if (st > 1 && i % 4) { float b[3]; memcpy(b, P.p + (size_t)P.stride * (size_t)(s - i % 4), 12); for (int k = 0; k < 3; k++) a[k] = b[k] + (a[k] - b[k]) * grow; } if (hc && C.ct == 5126) memcpy(c, C.p + (size_t)C.stride * (size_t)s, 12); else if (hc) { uint16_t e[3]; memcpy(e, C.p + (size_t)C.stride * (size_t)s, 6); for (int k = 0; k < 3; k++) c[k] = e[k] / 65535.f; }
        float x[3], y[3]; for (int r = 0; r < 3; r++) { x[r] = (float)(w->m[r] * a[0] + w->m[4 + r] * a[1] + w->m[8 + r] * a[2] + w->m[12 + r]); y[r] = (float)(w->m[r] * n[0] + w->m[4 + r] * n[1] + w->m[8 + r] * n[2]); }
        o->m.p[v0 + i] = tq_v(x[0], x[1], x[2]); o->m.n[v0 + i] = tq_norm(tq_v(y[0], y[1], y[2])); if (hu) memcpy(o->m.uv[v0 + i], U.p + (size_t)U.stride * (size_t)s, 8); else o->m.uv[v0 + i][0] = o->m.uv[v0 + i][1] = 0;
        for (int k = 0; k < 3; k++) g_cph.c[v0 + i][k] = (uint16_t)tq_clamp(c[k] * 16384.f, 0, 65535);
    }
    for (int i = 0; i < nt; i++) { for (int k = 0; k < 3; k++) { static const int Q[6] = {0, 1, 2, 0, 2, 3}; o->m.t[t0 + i][k] = v0 + (ix < 0 ? i * 3 + k : st == 1 ? (int)mtl_idx(&I, i * 3 + k) : i / 2 * 4 + Q[i % 2 * 3 + k]); if (o->m.t[t0 + i][k] >= v0 + nv || o->m.t[t0 + i][k] < v0) o->m.t[t0 + i][k] = v0; } o->m.m[t0 + i] = (uint16_t)mi; }
    o->m.nv += nv; o->m.nt += nt;
}
static void cph_walk(CphFlat *o, const MtlGlb *g, const MtlJ *const *nd, int nn, int i, WdM up, int depth, TqV eye) {
    if (i < 0 || i >= nn || depth > 32) return;
    const WdM l = wd_node(nd[i]); const WdM w = wd_mul(&up, &l); const int me = (int)mtl_jnum(nd[i], "mesh", -1); const double D = mtl_jget(nd[i], "matrix") ? hypot(w.m[12] - eye.x, w.m[14] - eye.z) : 0; if (me >= 0 && D < 420) MTL_FOR(p, mtl_jat(mtl_jget(g->j, "meshes"), me), "primitives") cph_prim(o, g, p, &w, D);
    MTL_FOR(c, nd[i], "children") cph_walk(o, g, nd, nn, (int)mtl_jval(c, -1), w, depth + 1, eye);
}
/* lampadas e fogo do arquivo (KHR_lights_punctual): as 16 que mais iluminam o que se ve */
#define CPH_CD .002f      /* candela -> unidade da foto, onde o sol vale cerca de 4 */
static void cph_lamps(TqScene *s, const MtlGlb *g, const MtlJ *const *nd, int nn, TqV eye, TqV at) {
    const MtlJ *ls = mtl_jget(mtl_jget(mtl_jget(g->j, "extensions"), "KHR_lights_punctual"), "lights"); if (!ls) return; float best[16]; int n = 0; const TqV mid = tq_mix(eye, at, .5f);
    for (int i = 0; i < nn; i++) {
        const MtlJ *x = mtl_jget(mtl_jget(nd[i], "extensions"), "KHR_lights_punctual"), *l = x ? mtl_jat(ls, (int)mtl_jnum(x, "light", -1)) : NULL, *co = mtl_jget(l, "color"); if (!l) continue;
        const WdM w = wd_world(nd, nn, i); const TqV c = tq_v((float)w.m[12], (float)w.m[13], (float)w.m[14]); const float cd = (float)mtl_jnum(l, "intensity", 1), d = fminf(tq_len(tq_sub(c, eye)), tq_len(tq_sub(c, mid))), k = cd / fmaxf(1, d * d); if (d > 60) continue;
        int p = n < 16 ? n : 0; if (n == 16) { for (int q = 1; q < 16; q++) if (best[q] < best[p]) p = q; if (best[p] >= k) continue; } else n++;
        const float r = .07f, L = cd * CPH_CD / (TQ_PI * r * r); best[p] = k; TqLight *o = &s->light[p]; memset(o, 0, sizeof *o); o->c = c; o->r = r; o->hide = 1; o->L = tq_v(L * (float)mtl_jval(mtl_jat(co, 0), 1), L * (float)mtl_jval(mtl_jat(co, 1), 1), L * (float)mtl_jval(mtl_jat(co, 2), 1));
    }
    s->nlight = n;
}
/* por dentro o olho se acostuma ao escuro: a exposicao sobe ate o meio da imagem ficar visivel */
static float cph_adapt(TqScene *S, TqV eye, TqV at, float fov, float exposure) {
    enum { W = 80, H = 45 }; const TqCam c = tq_camera(eye, at, fov, W, H); g_cph.pix = 1 / c.k; TqImg m = tq_img(W, H); tq_draw(S, &c, &m, 12); double s = 0; for (int i = 0; i < W * H; i++) s += log(1e-4 + tq_lum(m.c[i])); tq_img_free(&m); const float mean = (float)exp(s / (W * H)); return mean > .11f ? exposure : fminf(exposure * tq_lerp(.30f, .11f, mean / .11f) / mean, 34);
}
/* limpeza do grao na foto de interior: divide pela cor da superficie, alisa so a luz em passos que dobram (a-trous) sem atravessar quina, plano ou borda de sombra, e devolve a cor */
typedef struct { const TqScene *s; const TqCam *c; TqV *al, *nm; } CphGuide;
static void cph_guide_row(void *v, int y) {
    CphGuide *G = v; const TqCam *c = G->c; enum { N = 8 };
    for (int x = 0; x < c->w; x++) {
        TqV a = {0}, n = {0}; for (int i = 0; i < N; i++) {
            const float u = (i + .5f) / N * 2 - 1, w = fmodf(i * .618034f + .25f, 1) * 2 - 1; const TqRay r = {c->eye, tq_norm(tq_add(tq_mul(c->F, c->k), tq_add(tq_mul(c->R, x + .5f + .8f * u - .5f * c->w), tq_mul(c->U, .5f * c->h - y - .5f - .8f * w)))), 0, TQ_BIG};
            TqTouch h; if (!tq_touch(G->s, r, 1, &h) || h.light) { a = tq_add(a, tq_g(1)); continue; }
            TqSurf q; tq_surface(G->s, &h, &q); a = tq_add(a, q.trans > 0 || tq_vmaxc(q.emit) > 0 ? tq_g(1) : q.base); n = tq_add(n, q.n);
        }
        const size_t i = (size_t)y * c->w + x; G->al[i] = tq_add(tq_mul(a, 1.f / N), tq_g(.03f)); G->nm[i] = tq_dot(n, n) > 1e-6f ? tq_norm(n) : tq_v(0, 1, 0);
    }
}
typedef struct { const TqImg *m; const TqV *nm, *in; TqV *out; const float *sd; int step; float k; } CphSoft;
static void cph_soft_row(void *v, int y) {
    CphSoft *D = v; const int w = D->m->w, h = D->m->h, s = D->step; static const float K[3] = {.375f, .25f, .0625f};
    for (int x = 0; x < w; x++) {
        const size_t i = (size_t)y * w + x; const float z = D->m->z[i], l = tq_lum(D->in[i]); if (z >= TQ_BIG) { D->out[i] = D->in[i]; continue; } TqV a = {0}; float W = 0;
        const int gx = x > 0 && x < w - 1 && D->m->z[i + 1] < TQ_BIG && D->m->z[i - 1] < TQ_BIG, gy = y > 0 && y < h - 1 && D->m->z[i + w] < TQ_BIG && D->m->z[i - w] < TQ_BIG; float dx = gx ? .5f * (D->m->z[i + 1] - D->m->z[i - 1]) : 0, dy = gy ? .5f * (D->m->z[i + w] - D->m->z[i - w]) : 0; const float lim = .03f * z; dx = tq_clamp(dx, -lim, lim); dy = tq_clamp(dy, -lim, lim);
        for (int q = -2; q <= 2; q++) for (int p = -2; p <= 2; p++) {
            const int X = x + p * s, Y = y + q * s; if (X < 0 || Y < 0 || X >= w || Y >= h) continue; const size_t j = (size_t)Y * w + X; if (D->m->z[j] >= TQ_BIG) continue;
            const float dz = fabsf(D->m->z[j] - z - dx * p * s - dy * q * s) / (.016f * z + .6f * (fabsf(dx * p) + fabsf(dy * q)) * s + 1e-4f), nn = tq_sat(tq_dot(D->nm[i], D->nm[j])), dl = fabsf(tq_lum(D->in[j]) - l) / (D->k * D->sd[i] + 1e-4f);
            const float e = K[abs(p)] * K[abs(q)] * powf(nn, 24) * expf(-dz - dl); a = tq_mad(a, D->in[j], e); W += e;
        }
        D->out[i] = W > 1e-6f ? tq_mul(a, 1 / W) : D->in[i];
    }
}
static void cph_smooth(const TqScene *S, const TqCam *c, TqImg *m) {
    const int w = m->w, h = m->h; const size_t n = (size_t)w * h; TqV *al = xalloc(n, sizeof *al), *nm = xalloc(n, sizeof *nm), *a = xalloc(n, sizeof *a), *b = xalloc(n, sizeof *b); float *sd = xalloc(n, 4); CphGuide G = {S, c, al, nm}; tq_par(h, cph_guide_row, &G);
    for (size_t i = 0; i < n; i++) b[i] = tq_v(m->c[i].x / al[i].x, m->c[i].y / al[i].y, m->c[i].z / al[i].z);
    for (int it = 0; it < 2; it++) {      /* ponto solto: nao passa do dobro da media dos vizinhos; chama e vidro ficam como estao */
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const size_t i = (size_t)y * w + x; a[i] = b[i]; if (al[i].x > .99f && al[i].z > .99f) continue; float sum = 0, top = 0; int k = 0; for (int q = -2; q <= 2; q++) for (int p = -2; p <= 2; p++) { if ((!p && !q) || x + p < 0 || y + q < 0 || x + p >= w || y + q >= h) continue; const float l = tq_lum(b[(size_t)(y + q) * w + x + p]); sum += l; top = fmaxf(top, l); k++; }
            const float l = tq_lum(b[i]), cap = 2 * (sum - top) / (float)(k > 1 ? k - 1 : 1); if (l > cap && l > 0) a[i] = tq_mul(b[i], cap / l);
        }
        TqV *t = a; a = b; b = t;
    }
    { TqV *t = a; a = b; b = t; }
    for (int s = 1, it = 0; it < 5; it++, s *= 2) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { double u = 0, v = 0; int k = 0; for (int q = -2; q <= 2; q++) for (int p = -2; p <= 2; p++) { const int X = x + p, Y = y + q; if (X < 0 || Y < 0 || X >= w || Y >= h) continue; const float l = tq_lum(a[(size_t)Y * w + X]); u += l; v += (double)l * l; k++; } u /= k; sd[(size_t)y * w + x] = (float)sqrt(fmax(0, v / k - u * u)); }
        CphSoft D = {m, nm, a, b, sd, s, 2.2f}; tq_par(h, cph_soft_row, &D); TqV *t = a; a = b; b = t;
    }
    for (size_t i = 0; i < n; i++) if (m->z[i] < TQ_BIG) m->c[i] = tq_had(a[i], al[i]);
    free(al); free(nm); free(a); free(b); free(sd);
}
static void cph_sky(TqScene *s, float el, float az, float cloud) {      /* o ceu de studio/tech mais nuvens de tempo bom; a energia do sol nao muda */
    tq_env_sky(s, el, az, 1.6f, 1, .45f); TqEnv o = s->env, *e = &s->env; memset(e, 0, sizeof *e); e->w = 1536; e->h = 768; e->c = xalloc((size_t)e->w * e->h, sizeof(TqV)); const TqV sd = s->sun_d; const float up = tq_lum(tq_env_at(&o, tq_v(0, 1, 0)));
    for (int i = 0; i < e->w * e->h; i++) {
        const TqV d = tq_env_dir(e, (float)(i % e->w) + .5f, (float)(i / e->w) + .5f); TqV c = tq_env_at(&o, d.y < .012f ? tq_norm(tq_v(d.x, .012f, d.z)) : d); if (d.y < 0) c = tq_mul(c, tq_lerp(1, .3f, tq_step(-.05f, -.5f, d.y)));      /* o mapa acaba: dali em diante, bruma */
        if (d.y > .015f && cloud > 0) { const float k = 1.6f / (d.y + .09f); const TqV q = tq_v(d.x * k, 3.7f, d.z * k); const float f = tq_fbm(q, 6) + .35f * tq_fbm(tq_mul(q, .37f), 3), a = tq_step(.02f, .30f, f + (cloud - .5f) * .5f) * tq_step(.015f, .14f, d.y), f2 = tq_fbm(tq_mad(q, tq_v(sd.x, 0, sd.z), .12f), 4), lit = tq_clamp(.95f + 1.3f * (f - f2), .5f, 1.35f), g = powf(tq_sat(tq_dot(d, sd)), 24); c = tq_mix(c, tq_mul(tq_v(1.02f, 1, .985f), (4.6f * lit + 5 * g) * up), .9f * a); }
        e->c[i] = c;
    }
    tq_env_done(e); free(o.c); free(o.cdf); free(o.row);
}
static int g_cph_try;      /* 1: antes da foto, uma olhada pequena; ponto tapado ou dentro de construcao nao vira previa */
static int cph_blocked(TqScene *S, TqV eye, TqV at, float fov) {
    enum { W = 64, H = 36 }; const TqCam c = tq_camera(eye, at, fov, W, H); g_cph.pix = 1 / c.k; TqImg m = tq_img(W, H); tq_draw(S, &c, &m, 6); double lum = 0; int near = 0; for (int i = 0; i < W * H; i++) { lum += fmin(1, tq_lum(m.c[i])); near += m.z[i] < 2.2f; } tq_img_free(&m); return lum < 0.035 * W * H || near * 2 > W * H;
}
/* eye at: metros, no sistema do arquivo. 1 = gravou */
static int cph_photo(const MtlGlb *g, TqV eye, TqV at, float fov, int w, int h, int spp, float sun_el, float sun_az, float exposure, const char *out) {
    const MtlJ *ns = mtl_jget(g->j, "nodes"), *sc = mtl_jat(mtl_jget(g->j, "scenes"), (int)mtl_jnum(g->j, "scene", 0)); const int nn = mtl_jlen(ns); const MtlJ **nd = xalloc((size_t)nn + 1, sizeof *nd); { int i = 0; for (const MtlJ *n = ns ? ns->c : NULL; n; n = n->next) nd[i++] = n; }
    CphFlat o; memset(&o, 0, sizeof o); if (!g_cph.m) cph_mats(g);
    MTL_FOR(c, sc, "nodes") cph_walk(&o, g, nd, nn, (int)mtl_jval(c, -1), WD_ID, 0, eye);
    if (!o.m.nt) { free(nd); tq_mesh_free(&o.m); return 0; }
    TqScene S; tq_scene_init(&S); o.m.k = xalloc((size_t)o.m.nv + 1, 4); S.mesh = o.m; for (int i = 0; i < g_cph.nm; i++) { TqMat q = {0}; q.fn = cph_shade; q.ior = 1.5f; q.rough = .6f; q.a[0] = (float)i; tq_scene_mat(&S, &q); }
    cph_lamps(&S, g, nd, nn, eye, at); free(nd); g_cph.lamp = .12f; cph_sky(&S, sun_el, sun_az, .5f); const TqCam cam = tq_camera(eye, at, fov, w, h); g_cph.g = &S.mesh; S.clamp = 5; S.depth = 7; if (g_cph_try && cph_blocked(&S, eye, at, fov)) { tq_scene_free(&S); free(g_cph.c); g_cph.c = NULL; return 0; } const float was = exposure; exposure = cph_adapt(&S, eye, at, fov, exposure); S.clamp = 5 * was / exposure; g_cph.lamp *= fmaxf(.25f, was / exposure); g_cph.pix = 1 / cam.k; TqImg m = tq_img(w, h); tq_draw(&S, &cam, &m, spp); if (exposure > was * 1.2f) cph_smooth(&S, &cam, &m);
    for (int i = 0; i < w * h; i++) if (m.z[i] < TQ_BIG) { const float f = m.a[i] * (1 - expf(-m.z[i] / 2600.f)); m.c[i] = tq_mix(m.c[i], tq_v(.30f, .36f, .44f), f * .6f); }      /* ar entre a camera e o longe */
    const int ok = tq_img_png(&m, out, exposure, 1); tq_img_free(&m); tq_scene_free(&S); free(g_cph.c); g_cph.c = NULL; return ok;
}
