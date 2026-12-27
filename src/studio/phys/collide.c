/* ---------- studio/phys/collide.c: formas e contatos ----------
 * O solucionador precisa de manifolds (ate 4 pontos com identidade estavel entre passos), nao de uma distancia: por isso caixa e casco
 * usam eixos separadores com recorte da face, e esfera e capsula sao um segmento com raio. GJK e EPA nao estao aqui: sao do movimento de
 * personagens (src/body/motion_*). Uma forma que so sabe responder "qual o ponto mais longe nesta direcao" entra por GP_OUTSIDE com
 * gp_outside, que recebe o par e devolve o manifold; nada mais do modulo muda. */
enum { GP_ROUND, GP_HULL, GP_PLANE, GP_TERRAIN, GP_MESH, GP_OUTSIDE };
typedef struct { GpV lo, hi; int left, right, first, n; } GpBvh;
typedef struct {
    int refs, nx, nz; double cell, *h;                   /* terreno: alturas h[z * nx + x], no plano XZ a partir da origem local */
    GpV *v; int nv, *t, nt; GpBvh *b; int nb, *order;    /* malha: triangulos anti-horarios vistos de fora */
    double thick;                                        /* espessura para dentro: quem afundou menos que isso e empurrado para fora */
    GpV lo, hi;
} GpGround;
typedef struct {
    int type, body, chunk, dead; GpX at;                 /* at: em relacao ao centro de massa do corpo */
    double r, hh;                                        /* GP_ROUND: raio e meia altura do segmento no eixo Y (0 = esfera) */
    GpHull *hull; GpGround *ground; const void *user;
    double friction, rest, roll, density; uint32_t group, mask; int rgb;
    GpV lo, hi;                                          /* caixa no mundo, com folga */
} GpShape;
typedef struct { GpV p; double sep; uint32_t id; double jn, load, sum; GpV jt; double vn; GpV la, lb, oa, ob; } GpPoint;      /* p no meio dos dois; jn e jt por subpasso, sum no passo inteiro */
typedef struct { int a, b, sub; GpV n; int np; GpPoint p[4]; int edge, touch; GpV q, tn; double td; GpV jr; } GpMan;      /* n vai de a para b */
typedef struct { GpMan *m; int n, c; } GpMans;
typedef struct { double t; GpV p, n; int shape, body; } GpHit;
typedef int (*GpOutside)(const GpShape *a, GpX xa, const GpShape *b, GpX xb, double margin, GpMan *out);
static GpOutside gp_outside;                             /* colisor de fora: devolve 1 se preencheu n, np e p[].p, .sep, .id */

static GpMan *gp_man(GpMans *o, int sub, GpV n) { GP_ROOM(o->m, o->n, o->c, 1); GpMan *m = &o->m[o->n++]; memset(m, 0, sizeof *m); m->sub = sub; m->n = n; return m; }
static void gp_pt(GpMan *m, GpV p, double sep, uint32_t id) { GpPoint *q = &m->p[m->np++]; memset(q, 0, sizeof *q); q->p = p; q->sep = sep; q->id = id; }

/* pontos mais proximos de dois segmentos: p = a0 + s (a1 - a0), q = b0 + t (b1 - b0) */
static double gp_segseg(GpV a0, GpV a1, GpV b0, GpV b1, GpV *p, GpV *q) {
    const GpV u = gp_sub(a1, a0), v = gp_sub(b1, b0), w = gp_sub(a0, b0); const double a = gp_dot(u, u), e = gp_dot(v, v), f = gp_dot(v, w), c = gp_dot(u, w), b = gp_dot(u, v), k = a * e - b * b; double s, t;
    if (a < 1e-20 && e < 1e-20) s = t = 0;
    else if (a < 1e-20) { s = 0; t = gp_clamp(f / e, 0, 1); }
    else if (e < 1e-20) { t = 0; s = gp_clamp(-c / a, 0, 1); }
    else { s = k > 1e-12 * a * e ? gp_clamp((b * f - c * e) / k, 0, 1) : 0.5; t = (b * s + f) / e; if (t < 0) { t = 0; s = gp_clamp(-c / a, 0, 1); } else if (t > 1) { t = 1; s = gp_clamp((b - c) / a, 0, 1); } }
    *p = gp_mad(a0, u, s); *q = gp_mad(b0, v, t); return gp_len(gp_sub(*p, *q));
}
static void gp_seg(const GpShape *s, GpX x, GpV *a, GpV *b) { const GpV h = gp_rot(x.q, gp_v(0, s->hh, 0)); *a = gp_sub(x.p, h); *b = gp_add(x.p, h); }

/* escolhe 4 de n pontos: o mais fundo, o mais longe dele e os dois que mais abrem a area */
static void gp_reduce(GpMan *m, const GpV *p, const double *sep, const uint32_t *id, int n) {
    int k[4], nk = 0;
    if (n <= 4) { for (int i = 0; i < n; i++) gp_pt(m, p[i], sep[i], id[i]); return; }
    int b = 0; for (int i = 1; i < n; i++) if (sep[i] < sep[b] - 1e-6) b = i; k[nk++] = b;
    double best = -1; int w = 0; for (int i = 0; i < n; i++) { const GpV d = gp_sub(p[i], p[b]); const double l = gp_dot(d, d); if (l > best + 1e-9) { best = l; w = i; } } k[nk++] = w;
    double hi = 1e-9, lo = -1e-9; int ih = -1, il = -1; const GpV u = gp_sub(p[w], p[b]);
    for (int i = 0; i < n; i++) { const double a = gp_dot(m->n, gp_cross(u, gp_sub(p[i], p[b]))); if (a > hi + 1e-9) { hi = a; ih = i; } if (a < lo - 1e-9) { lo = a; il = i; } }
    if (ih >= 0) k[nk++] = ih;
    if (il >= 0) k[nk++] = il;
    for (int i = 0; i < nk; i++) gp_pt(m, p[k[i]], sep[k[i]], id[k[i]]);
}
#define GP_CLIP 96
/* recorta o poligono pelo semi-espaco dot(n, x) <= d, guardando de onde veio cada vertice */
static int gp_clip(GpV *p, uint32_t *id, int n, GpV k, double d, uint32_t side) {
    GpV q[GP_CLIP]; uint32_t j[GP_CLIP]; int m = 0;
    for (int i = 0; i < n && m + 2 < GP_CLIP; i++) {
        const int w = i + 1 < n ? i + 1 : 0; const double a = gp_dot(k, p[i]) - d, b = gp_dot(k, p[w]) - d;
        if (a <= 0) { q[m] = p[i]; j[m++] = id[i]; }
        if ((a <= 0) != (b <= 0)) { q[m] = gp_mad(p[i], gp_sub(p[w], p[i]), a / (a - b)); j[m++] = ((side + 1) << 12) | ((a <= 0 ? id[i] : id[w]) & 0xFFF) | (a <= 0 ? 0x800u : 0); }
    }
    memcpy(p, q, sizeof(GpV) * (size_t)m); memcpy(id, j, sizeof(uint32_t) * (size_t)m); return m;
}
static double gp_hull_faces(const GpHull *a, const GpV *bv, int bn, int *face) {      /* maior separacao pelas faces de a; bv no espaco de a */
    double best = -1e300; for (int f = 0; f < a->nf; f++) { double s = 1e300; for (int i = 0; i < bn; i++) s = gp_min(s, gp_dot(a->fn[f], bv[i])); s -= a->fd[f]; if (s > best + 1e-9) { best = s; *face = f; } }
    return best;
}
static int gp_antiface(const GpHull *h, GpV n) { int k = 0; double best = 1e300; for (int f = 0; f < h->nf; f++) { const double d = gp_dot(h->fn[f], n); if (d < best - 1e-9) { best = d; k = f; } } return k; }
static void gp_hull_hull(const GpHull *a, GpX xa, const GpHull *b, GpX xb, double margin, GpMans *out) {
    const GpX ab = {gp_xinv(xa, xb.p), gp_qmul(gp_qconj(xa.q), xb.q)}, ba = {gp_xinv(xb, xa.p), gp_qmul(gp_qconj(xb.q), xa.q)}; GpV small[128], *bv = b->nv + a->nv <= 128 ? small : gp_grow(NULL, sizeof(GpV) * (size_t)(a->nv + b->nv)), *av = bv + b->nv;
    for (int i = 0; i < b->nv; i++) bv[i] = gp_xp(ab, b->v[i]);
    for (int i = 0; i < a->nv; i++) av[i] = gp_xp(ba, a->v[i]);
    int fa = 0, fb = 0, ea = -1, eb = -1; const double sa = gp_hull_faces(a, bv, b->nv, &fa), sb = sa > margin ? 0 : gp_hull_faces(b, av, a->nv, &fb); double se = -1e300; GpV ne = {0, 0, 0};
    if (sa > margin || sb > margin) goto done;
    {   GpV sn[64], *bn = b->nf <= 64 ? sn : gp_grow(NULL, sizeof(GpV) * (size_t)b->nf); for (int f = 0; f < b->nf; f++) bn[f] = gp_neg(gp_rot(ab.q, b->fn[f]));
        for (int i = 0; i < a->ne; i++) { const GpEdge *x = &a->e[i]; const GpV A = a->fn[x->f], B = a->fn[x->g], ba_ = gp_cross(B, A);
            for (int j = 0; j < b->ne; j++) { const GpEdge *y = &b->e[j]; const GpV C = bn[y->f], D = bn[y->g]; const double cba = gp_dot(C, ba_), dba = gp_dot(D, ba_); if (cba * dba >= 0) continue;
                const GpV dc = gp_cross(D, C); const double adc = gp_dot(A, dc), bdc = gp_dot(B, dc); if (adc * bdc >= 0 || cba * bdc <= 0) continue;
                const GpV u = gp_sub(a->v[x->b], a->v[x->a]), v = gp_sub(bv[y->b], bv[y->a]); GpV n = gp_cross(u, v); const double l = gp_len(n); if (l < 1e-6 * gp_len(u) * gp_len(v)) continue;
                n = gp_mul(n, 1 / l); if (gp_dot(n, gp_sub(a->v[x->a], a->mid)) < 0) n = gp_neg(n);
                const double s = gp_dot(n, gp_sub(bv[y->a], a->v[x->a])); if (s > se + 1e-9) { se = s; ea = i; eb = j; ne = n; } } }
        if (bn != sn) free(bn); }
    if (se > margin) goto done;
    {   const int flip = sb > sa + 1e-3; const double sf = flip ? sb : sa; int ok = 0;
        if (ea < 0 || se <= sf + 1e-3) {      /* contato de face: recorta a face incidente */
            const GpHull *r = flip ? b : a, *c = flip ? a : b; const GpX xr = flip ? xb : xa, rc = flip ? ba : ab; const int f = flip ? fb : fa; const GpV n = r->fn[f];
            const int g = gp_antiface(c, gp_unrot(rc.q, n)); GpV p[GP_CLIP]; uint32_t id[GP_CLIP]; int m = 0; for (int i = c->fs[g]; i < c->fs[g + 1] && m < GP_CLIP / 2; i++) { p[m] = gp_xp(rc, c->v[c->fi[i]]); id[m++] = (uint32_t)c->fi[i]; }
            for (int i = r->fs[f]; i < r->fs[f + 1] && m; i++) { const GpV u = r->v[r->fi[i]], w = r->v[r->fi[i + 1 < r->fs[f + 1] ? i + 1 : r->fs[f]]], k = gp_norm(gp_cross(gp_sub(w, u), n)); m = gp_clip(p, id, m, k, gp_dot(k, u), (uint32_t)(i - r->fs[f])); }
            double sep[GP_CLIP]; int k = 0; for (int i = 0; i < m; i++) { const double s = gp_dot(n, p[i]) - r->fd[f]; if (s > margin) continue; p[k] = gp_xp(xr, gp_mad(p[i], n, -0.5 * s)); id[k] = id[i] | (flip ? 0x80000000u : 0); sep[k++] = s; }
            if (k) { const GpV w = gp_rot(xr.q, n); gp_reduce(gp_man(out, 0, flip ? gp_neg(w) : w), p, sep, id, k); ok = 1; }
        }
        if (!ok && ea >= 0) { GpV p, q; const GpEdge *x = &a->e[ea], *y = &b->e[eb]; gp_segseg(a->v[x->a], a->v[x->b], bv[y->a], bv[y->b], &p, &q); gp_pt(gp_man(out, 0, gp_rot(xa.q, ne)), gp_xp(xa, gp_mul(gp_add(p, q), 0.5)), se, 0x40000000u | (uint32_t)(ea << 12) | (uint32_t)eb); } }
done:
    if (bv != small) free(bv);
}
/* casco (a) contra segmento com raio (b) */
static void gp_hull_round(const GpHull *h, GpX xh, const GpShape *b, GpX xb, double margin, GpMans *out) {
    GpV s0, s1; gp_seg(b, xb, &s0, &s1); s0 = gp_xinv(xh, s0); s1 = gp_xinv(xh, s1); const GpV u = gp_sub(s1, s0); const double r = b->r;
    double t0 = 0, t1 = 1, sf = -1e300; int face = 0, hit = 1;
    for (int f = 0; f < h->nf; f++) { const double a = gp_dot(h->fn[f], s0) - h->fd[f], c = gp_dot(h->fn[f], s1) - h->fd[f], m = gp_min(a, c); if (m > sf + 1e-9) { sf = m; face = f; } if (a > 0 && c > 0) hit = 0; else if (a > 0) t0 = gp_max(t0, a / (a - c)); else if (c > 0) t1 = gp_min(t1, a / (a - c)); }
    if (sf > r + margin) return;
    GpV n = h->fn[face], pp = {0, 0, 0}; double sep = sf - r;
    if (!hit || t0 >= t1) {      /* o segmento esta fora: distancia exata, por faces e arestas */
        double best = 1e300; GpV on = {0, 0, 0}, at = s0;
        for (int f = 0; f < h->nf; f++) for (int e = 0; e < (b->hh > 0 ? 2 : 1); e++) {
            const GpV c = e ? s1 : s0; const double d = gp_dot(h->fn[f], c) - h->fd[f]; if (d < 0 || d >= best) continue; int in = 1;
            for (int i = h->fs[f]; i < h->fs[f + 1] && in; i++) { const GpV v = h->v[h->fi[i]], w = h->v[h->fi[i + 1 < h->fs[f + 1] ? i + 1 : h->fs[f]]]; in = gp_dot(gp_cross(gp_sub(w, v), h->fn[f]), gp_sub(c, v)) <= 0; }
            if (in) { best = d; at = c; on = gp_mad(c, h->fn[f], -d); } }
        for (int i = 0; i < h->ne; i++) { GpV p, q; const double d = gp_segseg(h->v[h->e[i].a], h->v[h->e[i].b], s0, s1, &p, &q); if (d < best - 1e-12) { best = d; on = p; at = q; } }
        if (best > r + margin) return;
        if (best > 1e-9) n = gp_norm(gp_sub(at, on));
        sep = best - r; pp = gp_mad(on, n, sep * 0.5);
        double al = -2; for (int f = 0; f < h->nf; f++) { const double d = gp_dot(h->fn[f], n); if (d > al) { al = d; face = f; } }
        if (al < 0.9998 || b->hh <= 0) { gp_pt(gp_man(out, 0, gp_rot(xh.q, n)), gp_xp(xh, pp), sep, 1); return; }
        n = h->fn[face];
    } else {
        for (int i = 0; i < h->ne && b->hh > 0; i++) { const GpV w = gp_sub(h->v[h->e[i].b], h->v[h->e[i].a]); GpV k = gp_cross(w, u); const double l = gp_len(k); if (l < 1e-6 * gp_len(w) * gp_len(u)) continue; k = gp_mul(k, 1 / l); if (gp_dot(k, gp_sub(h->v[h->e[i].a], h->mid)) < 0) k = gp_neg(k);
            double top = -1e300; for (int j = 0; j < h->nv; j++) top = gp_max(top, gp_dot(k, h->v[j])); const double s = gp_dot(k, s0) - top; if (s > sf + 1e-3) { sf = s; n = k; face = -1; GpV p, q; gp_segseg(h->v[h->e[i].a], h->v[h->e[i].b], s0, s1, &p, &q); pp = p; } }
        sep = sf - r; if (face < 0) { gp_pt(gp_man(out, 0, gp_rot(xh.q, n)), gp_xp(xh, pp), sep, 2); return; }
    }
    /* sobre uma face: ate dois pontos, o segmento recortado pelos lados */
    double a = 0, c = 1; if (b->hh > 0) for (int i = h->fs[face]; i < h->fs[face + 1]; i++) { const GpV v = h->v[h->fi[i]], w = h->v[h->fi[i + 1 < h->fs[face + 1] ? i + 1 : h->fs[face]]], k = gp_cross(gp_sub(w, v), n); const double x = gp_dot(k, gp_sub(s0, v)), y = gp_dot(k, gp_sub(s1, v)); if (x > 0 && y > 0) c = -1; else if (x > 0) a = gp_max(a, x / (x - y)); else if (y > 0) c = gp_min(c, x / (x - y)); }
    if (c < a) a = c = gp_dot(n, u) > 0 ? 0 : 1;
    GpMan *m = NULL; for (int e = 0; e < (b->hh > 0 && c > a ? 2 : 1); e++) { const GpV p = gp_mad(s0, u, e ? c : a); const double s = gp_dot(n, p) - h->fd[face] - r; if (s > margin) continue; if (!m) m = gp_man(out, 0, gp_rot(xh.q, n)); gp_pt(m, gp_xp(xh, gp_mad(p, n, -r - 0.5 * s)), s, 3 + (uint32_t)e); }
}
static void gp_round_round(const GpShape *a, GpX xa, const GpShape *b, GpX xb, double margin, GpMans *out) {
    GpV a0, a1, b0, b1, p, q; gp_seg(a, xa, &a0, &a1); gp_seg(b, xb, &b0, &b1); const double d = gp_segseg(a0, a1, b0, b1, &p, &q), sep = d - a->r - b->r; if (sep > margin) return;
    const GpV n = d > 1e-9 ? gp_mul(gp_sub(q, p), 1 / d) : gp_perp(a->hh > 0 ? gp_sub(a1, a0) : gp_v(1, 0, 0)); GpMan *m = gp_man(out, 0, n);
    const GpV u = gp_sub(a1, a0), v = gp_sub(b1, b0); const double lu = gp_dot(u, u), lv = gp_dot(v, v);
    if (lu > 0 && lv > 0) { const GpV c = gp_cross(u, v); if (gp_dot(c, c) < 1e-3 * lu * lv) {      /* deitadas lado a lado: dois pontos */
        const double x = gp_dot(gp_sub(b0, a0), u) / lu, y = gp_dot(gp_sub(b1, a0), u) / lu, lo = gp_clamp(gp_min(x, y), 0, 1), hi = gp_clamp(gp_max(x, y), 0, 1);
        if (hi - lo > 0.05) { for (int e = 0; e < 2; e++) { const GpV s = gp_mad(a0, u, e ? hi : lo); GpV f, g; gp_segseg(s, s, b0, b1, &f, &g); const double z = gp_dot(gp_sub(g, s), n) - a->r - b->r; gp_pt(m, gp_mad(s, n, a->r + 0.5 * z), z, 1 + (uint32_t)e); } return; } } }
    gp_pt(m, gp_mad(p, n, a->r + 0.5 * sep), sep, 0);
}
static void gp_plane_any(GpX xa, const GpShape *b, GpX xb, double margin, GpMans *out) {      /* plano: tudo com y local <= 0 */
    const GpV n = gp_rot(xa.q, gp_v(0, 1, 0)); const double d = gp_dot(n, xa.p); GpV p[256]; double s[256]; uint32_t id[256]; int k = 0;
    if (b->type == GP_ROUND) { GpV e[2]; gp_seg(b, xb, &e[0], &e[1]); for (int i = 0; i < (b->hh > 0 ? 2 : 1); i++) { const double z = gp_dot(n, e[i]) - d - b->r; if (z <= margin) { p[k] = gp_mad(e[i], n, -b->r - 0.5 * z); s[k] = z; id[k++] = (uint32_t)i; } } }
    else if (b->type == GP_HULL) for (int i = 0; i < b->hull->nv && k < 256; i++) { const GpV v = gp_xp(xb, b->hull->v[i]); const double z = gp_dot(n, v) - d; if (z <= margin) { p[k] = gp_mad(v, n, -0.5 * z); s[k] = z; id[k++] = (uint32_t)i; } }
    if (k) gp_reduce(gp_man(out, 0, n), p, s, id, k);
}

/* ---- chao de triangulos: terreno em grade e malha com arvore de caixas ---- */
static void gp_ground_free(GpGround *g) { if (g && --g->refs <= 0) { free(g->h); free(g->v); free(g->t); free(g->b); free(g->order); free(g); } }
static void gp_tri(const GpShape *s, int i, GpV *p) {
    const GpGround *g = s->ground;
    if (s->type == GP_MESH) { for (int k = 0; k < 3; k++) p[k] = g->v[g->t[i * 3 + k]]; return; }
    const int c = i / 2, x = c % (g->nx - 1), z = c / (g->nx - 1);
#define GP_HP(X, Z) gp_v((X) * g->cell, g->h[(Z) * g->nx + (X)], (Z) * g->cell)
    if (i & 1) { p[0] = GP_HP(x + 1, z); p[1] = GP_HP(x, z + 1); p[2] = GP_HP(x + 1, z + 1); } else { p[0] = GP_HP(x, z); p[1] = GP_HP(x, z + 1); p[2] = GP_HP(x + 1, z); }
}
typedef struct { int *a, n, c; } GpInts;
static void gp_tris_in(const GpShape *s, GpV lo, GpV hi, GpInts *o) {
    const GpGround *g = s->ground; o->n = 0;
    if (s->type == GP_TERRAIN) {
        const int x0 = (int)gp_clamp(floor(lo.x / g->cell), 0, g->nx - 1), x1 = (int)gp_clamp(floor(hi.x / g->cell), -1, g->nx - 2), z0 = (int)gp_clamp(floor(lo.z / g->cell), 0, g->nz - 1), z1 = (int)gp_clamp(floor(hi.z / g->cell), -1, g->nz - 2);
        for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) { const int c = z * (g->nx - 1) + x; if (lo.y > gp_max(gp_max(g->h[z * g->nx + x], g->h[z * g->nx + x + 1]), gp_max(g->h[(z + 1) * g->nx + x], g->h[(z + 1) * g->nx + x + 1]))) continue; GP_ROOM(o->a, o->n, o->c, 2); o->a[o->n++] = 2 * c; o->a[o->n++] = 2 * c + 1; }
        return;
    }
    int st[64], k = 0; if (g->nb) st[k++] = 0;
    while (k) { const GpBvh *b = &g->b[st[--k]]; if (b->lo.x > hi.x || b->hi.x < lo.x || b->lo.y > hi.y || b->hi.y < lo.y || b->lo.z > hi.z || b->hi.z < lo.z) continue; if (b->n) { GP_ROOM(o->a, o->n, o->c, b->n); for (int i = 0; i < b->n; i++) o->a[o->n++] = g->order[b->first + i]; } else { st[k++] = b->right; st[k++] = b->left; } }
}
typedef struct { double k; int i; } GpKey;
static int gp_key_cmp(const void *a, const void *b) { const GpKey *x = a, *y = b; return x->k < y->k ? -1 : x->k > y->k ? 1 : (x->i > y->i) - (x->i < y->i); }
static int gp_bvh_node(GpGround *g, int first, int n) {
    int id = g->nb++; GpV lo = gp_v(1e300, 1e300, 1e300), hi = gp_v(-1e300, -1e300, -1e300);
    for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) { const GpV p = g->v[g->t[g->order[first + i] * 3 + k]]; lo = gp_vmin(lo, p); hi = gp_vmax(hi, p); }
    GpBvh b = {lo, hi, 0, 0, first, n};
    if (n > 4) { const GpV e = gp_sub(hi, lo); const int ax = e.x >= e.y && e.x >= e.z ? 0 : e.y >= e.z ? 1 : 2; GpKey *k = gp_grow(NULL, sizeof(GpKey) * (size_t)n);
        for (int i = 0; i < n; i++) { const int t = g->order[first + i]; k[i].i = t; k[i].k = gp_at(g->v[g->t[t * 3]], ax) + gp_at(g->v[g->t[t * 3 + 1]], ax) + gp_at(g->v[g->t[t * 3 + 2]], ax); }
        qsort(k, (size_t)n, sizeof *k, gp_key_cmp); for (int i = 0; i < n; i++) g->order[first + i] = k[i].i; free(k);
        b.n = 0; b.left = gp_bvh_node(g, first, n / 2); b.right = gp_bvh_node(g, first + n / 2, n - n / 2); }
    g->b[id] = b; return id;
}
static GpGround *gp_ground_mesh(const GpV *v, int nv, const int *t, int nt, double thick) {
    GpGround *g = gp_zero(sizeof *g); g->refs = 1; g->nv = nv; g->nt = nt; g->thick = thick; g->v = gp_grow(NULL, sizeof(GpV) * (size_t)nv); memcpy(g->v, v, sizeof(GpV) * (size_t)nv);
    g->t = gp_grow(NULL, sizeof(int) * 3 * (size_t)nt); memcpy(g->t, t, sizeof(int) * 3 * (size_t)nt); g->order = gp_grow(NULL, sizeof(int) * (size_t)nt); for (int i = 0; i < nt; i++) g->order[i] = i;
    g->b = gp_grow(NULL, sizeof(GpBvh) * (size_t)(2 * nt + 1)); if (nt) { gp_bvh_node(g, 0, nt); g->lo = g->b[0].lo; g->hi = g->b[0].hi; } return g;
}
static GpGround *gp_ground_terrain(int nx, int nz, double cell, const double *h) {
    GpGround *g = gp_zero(sizeof *g); g->refs = 1; g->nx = nx; g->nz = nz; g->cell = cell; g->thick = 1e3; g->h = gp_grow(NULL, sizeof(double) * (size_t)nx * (size_t)nz); memcpy(g->h, h, sizeof(double) * (size_t)nx * (size_t)nz);
    double lo = 1e300, hi = -1e300; for (int i = 0; i < nx * nz; i++) { lo = gp_min(lo, h[i]); hi = gp_max(hi, h[i]); } g->lo = gp_v(0, lo, 0); g->hi = gp_v((nx - 1) * cell, hi, (nz - 1) * cell); return g;
}
/* um triangulo (local) contra casco ou segmento com raio (x no espaco do chao). So a frente empurra: a emenda entre triangulos vizinhos
 * nao vira degrau */
static void gp_tri_any(const GpV *t, int sub, double thick, const GpShape *b, GpX x, double margin, GpMans *out) {
    GpV n = gp_cross(gp_sub(t[1], t[0]), gp_sub(t[2], t[0])); const double l = gp_len(n); if (l < 1e-14) return; n = gp_mul(n, 1 / l); const double d = gp_dot(n, t[0]); GpV side[3]; for (int i = 0; i < 3; i++) side[i] = gp_norm(gp_cross(gp_sub(t[(i + 1) % 3], t[i]), n));
    if (b->type == GP_ROUND) {
        GpV s[2]; gp_seg(b, x, &s[0], &s[1]); GpMan *m = NULL;
        for (int e = 0; e < (b->hh > 0 ? 2 : 1); e++) { const double z = gp_dot(n, s[e]) - d; int in = z > -thick && z <= b->r + margin; for (int i = 0; i < 3 && in; i++) in = gp_dot(side[i], gp_sub(s[e], t[i])) <= 1e-9;
            if (in) { if (!m) { m = gp_man(out, sub, n); m->tn = n; m->td = d; } gp_pt(m, gp_mad(s[e], n, -b->r - 0.5 * (z - b->r)), z - b->r, (uint32_t)e); } }
        if (m) return;
        double best = 1e300; GpV on = {0, 0, 0}, at = {0, 0, 0}; for (int i = 0; i < 3; i++) { GpV p, q; const double k = gp_segseg(t[i], t[(i + 1) % 3], s[0], s[1], &p, &q); if (k < best) { best = k; on = p; at = q; } }
        if (best > b->r + margin || best < 1e-9 || gp_dot(n, gp_sub(at, on)) < 0) return;
        const GpV k = gp_mul(gp_sub(at, on), 1 / best); m = gp_man(out, sub, k); m->edge = 1; m->q = on; gp_pt(m, gp_mad(on, k, 0.5 * (best - b->r)), best - b->r, 7); return;
    }
    const GpHull *h = b->hull; double lo = 1e300, hi = -1e300; for (int i = 0; i < h->nv; i++) { const double z = gp_dot(n, gp_xp(x, h->v[i])) - d; lo = gp_min(lo, z); hi = gp_max(hi, z); }
    if (lo > margin || hi < -thick || gp_dot(n, gp_xp(x, h->mid)) - d < -thick) return;
    for (int f = 0; f < h->nf; f++) { const GpV k = gp_rot(x.q, h->fn[f]); double s = 1e300; for (int i = 0; i < 3; i++) s = gp_min(s, gp_dot(k, gp_sub(t[i], x.p))); s = gp_min(s, s - gp_min(thick, 1e3) * gp_dot(k, n)); if (s > h->fd[f] + margin) return; }
    const int g = gp_antiface(h, gp_unrot(x.q, n)); GpV p[GP_CLIP]; uint32_t id[GP_CLIP]; double sep[GP_CLIP]; int m = 0, k = 0; for (int i = h->fs[g]; i < h->fs[g + 1] && m < GP_CLIP / 2; i++) { p[m] = gp_xp(x, h->v[h->fi[i]]); id[m++] = (uint32_t)h->fi[i]; }
    for (int i = 0; i < 3 && m; i++) m = gp_clip(p, id, m, side[i], gp_dot(side[i], t[i]), (uint32_t)i);
    for (int i = 0; i < m; i++) { const double s = gp_dot(n, p[i]) - d; if (s > margin) continue; p[k] = gp_mad(p[i], n, -0.5 * s); id[k] = id[i]; sep[k++] = s; }
    if (k) { GpMan *q = gp_man(out, sub, n); q->tn = n; q->td = d; gp_reduce(q, p, sep, id, k); }
}
static void gp_box_of(const GpShape *s, GpX x, GpV *lo, GpV *hi) {
    if (s->type == GP_PLANE) { *lo = gp_v(-1e300, -1e300, -1e300); *hi = gp_v(1e300, 1e300, 1e300); return; }
    if (s->type == GP_ROUND || s->type == GP_OUTSIDE) { GpV a, b; gp_seg(s, x, &a, &b); const GpV r = gp_v(s->r, s->r, s->r); *lo = gp_sub(gp_vmin(a, b), r); *hi = gp_add(gp_vmax(a, b), r); return; }
    const GpV l = s->type == GP_HULL ? s->hull->lo : s->ground->lo, h = s->type == GP_HULL ? s->hull->hi : s->ground->hi, c = gp_xp(x, gp_mul(gp_add(l, h), 0.5)), e = gp_mul(gp_sub(h, l), 0.5); const GpM m = gp_qmat(x.q);
    const GpV r = gp_v(fabs(m.m[0]) * e.x + fabs(m.m[1]) * e.y + fabs(m.m[2]) * e.z, fabs(m.m[3]) * e.x + fabs(m.m[4]) * e.y + fabs(m.m[5]) * e.z, fabs(m.m[6]) * e.x + fabs(m.m[7]) * e.y + fabs(m.m[8]) * e.z); *lo = gp_sub(c, r); *hi = gp_add(c, r);
}
static void gp_ground_any(const GpShape *a, GpX xa, const GpShape *b, GpX xb, double margin, GpMans *out) {
    const GpX x = {gp_xinv(xa, xb.p), gp_qmul(gp_qconj(xa.q), xb.q)}; GpV lo, hi; gp_box_of(b, x, &lo, &hi); const GpV pad = gp_v(margin, margin, margin); lo = gp_sub(lo, pad); hi = gp_add(hi, pad); if (a->type == GP_MESH) lo = gp_sub(lo, pad);
    GpInts o = {0}; gp_tris_in(a, lo, hi, &o); const int from = out->n;
    for (int i = 0; i < o.n; i++) { GpV t[3]; gp_tri(a, o.a[i], t); gp_tri_any(t, o.a[i], a->ground->thick, b, x, margin, out); }
    free(o.a); int k = from;
    for (int i = from; i < out->n; i++) { GpMan *m = &out->m[i]; int drop = 0;      /* contato de aresta que um triangulo vizinho ja sustenta de frente */
        if (m->edge) for (int j = from; j < out->n && !drop; j++) { const GpMan *f = &out->m[j]; if (j == i) continue; if (!f->edge) drop = fabs(gp_dot(f->tn, m->q) - f->td) < 1e-4; else if (j < i) { const GpV d = gp_sub(f->q, m->q); drop = gp_dot(d, d) < 1e-10; } }
        if (drop) { m->np = -1; continue; } }
    /* triangulos no mesmo plano viram um contato so, com os 4 pontos de fora: menos conta e o peso nao fica pulando entre dezenas de pontos */
    for (int i = from; i < out->n; i++) { GpMan *m = &out->m[i]; if (m->np <= 0 || m->edge) continue; GpV p[256]; double s[256]; uint32_t id[256]; int n = 0, more = 0; for (int j = 0; j < m->np; j++) { p[n] = m->p[j].p; s[n] = m->p[j].sep; id[n++] = m->p[j].id ^ (uint32_t)m->sub << 16; }
        for (int j = i + 1; j < out->n; j++) { GpMan *q = &out->m[j]; if (q->np <= 0 || q->edge || gp_dot(q->n, m->n) < 0.9999 || fabs(q->td - m->td) > 1e-3 || n + 4 > 256) continue; for (int e = 0; e < q->np; e++) { p[n] = q->p[e].p; s[n] = q->p[e].sep; id[n++] = q->p[e].id ^ (uint32_t)q->sub << 16; } q->np = 0; more = 1; }
        if (more) { m->np = 0; gp_reduce(m, p, s, id, n); } }
    for (int i = from; i < out->n; i++) if (out->m[i].np > 0) { GpMan m = out->m[i]; m.n = gp_rot(xa.q, m.n); for (int j = 0; j < m.np; j++) m.p[j].p = gp_xp(xa, m.p[j].p); out->m[k++] = m; }
    out->n = k;
}
/* contatos de a com b; normais de a para b */
static void gp_collide(const GpShape *a, GpX xa, const GpShape *b, GpX xb, double margin, GpMans *out) {
    const int from = out->n; const GpShape *p = a, *q = b; GpX xj = xa, xk = xb; int flip = 0;
    if (a->type == GP_OUTSIDE || b->type == GP_OUTSIDE) { GpMan m; memset(&m, 0, sizeof m); if (gp_outside && gp_outside(a, xa, b, xb, margin, &m) && m.np > 0 && m.np <= 4) *gp_man(out, 0, m.n) = m; return; }
    if (b->type > a->type) { p = b; q = a; xj = xb; xk = xa; flip = 1; }      /* p e o tipo de numero maior */
    if (p->type == GP_ROUND) gp_round_round(p, xj, q, xk, margin, out);
    else if (p->type == GP_HULL) { if (q->type == GP_ROUND) gp_hull_round(p->hull, xj, q, xk, margin, out); else gp_hull_hull(p->hull, xj, q->hull, xk, margin, out); }
    else if (q->type > GP_HULL) return;
    else if (p->type == GP_PLANE) gp_plane_any(xj, q, xk, margin, out);
    else gp_ground_any(p, xj, q, xk, margin, out);
    if (flip) for (int i = from; i < out->n; i++) out->m[i].n = gp_neg(out->m[i].n);
}
/* raio contra uma forma: origem o, direcao unitaria d, ate t. 1 = acertou, com t e a normal */
static int gp_ray_shape(const GpShape *s, GpX x, GpV o, GpV d, double tmax, double *t, GpV *n) {
    o = gp_xinv(x, o); d = gp_unrot(x.q, d); double best = tmax; GpV bn = {0, 0, 0}; int hit = 0;
    if (s->type == GP_PLANE) { if (d.y < 0 && o.y >= 0 && -o.y / d.y <= best) { best = -o.y / d.y; bn = gp_v(0, 1, 0); hit = 1; } }
    else if (s->type == GP_ROUND || s->type == GP_OUTSIDE) {
        const double a = d.x * d.x + d.z * d.z, b = o.x * d.x + o.z * d.z, c = o.x * o.x + o.z * o.z - s->r * s->r;
        if (a > 1e-18 && s->hh > 0) { const double q = b * b - a * c; if (q >= 0) { const double k = (-b - sqrt(q)) / a, y = o.y + k * d.y; if (k >= 0 && k <= best && fabs(y) <= s->hh) { best = k; bn = gp_v((o.x + k * d.x) / s->r, 0, (o.z + k * d.z) / s->r); hit = 1; } } }
        for (int e = 0; e < (s->hh > 0 ? 2 : 1); e++) { const GpV m = gp_sub(o, gp_v(0, e ? -s->hh : s->hh, 0)); const double u = gp_dot(m, d), q = u * u - gp_dot(m, m) + s->r * s->r; if (q < 0) continue; const double k = -u - sqrt(q); if (k >= 0 && k <= best) { const GpV p = gp_mad(m, d, k); if (s->hh > 0 && (e ? p.y > 1e-12 : p.y < -1e-12)) continue; best = k; bn = gp_mul(p, 1 / s->r); hit = 1; } }
    } else if (s->type == GP_HULL) {
        double in = 0, ou = best; int f0 = -1; const GpHull *h = s->hull; for (int f = 0; f < h->nf; f++) { const double z = h->fd[f] - gp_dot(h->fn[f], o), v = gp_dot(h->fn[f], d); if (fabs(v) < 1e-15) { if (z < 0) return 0; } else if (v < 0) { if (z / v > in) { in = z / v; f0 = f; } } else ou = gp_min(ou, z / v); }
        if (f0 >= 0 && in <= ou) { best = in; bn = h->fn[f0]; hit = 1; }
    } else {
        GpInts l = {0}; const double step = gp_max(tmax / 64, s->type == GP_TERRAIN ? s->ground->cell * 4 : gp_len(gp_sub(s->ground->hi, s->ground->lo)) / 32);
        for (double a = 0; a < tmax && !hit; a += step) { const GpV p = gp_mad(o, d, a), q = gp_mad(o, d, gp_min(tmax, a + step)); gp_tris_in(s, gp_vmin(p, q), gp_vmax(p, q), &l);
            for (int i = 0; i < l.n; i++) { GpV v[3]; gp_tri(s, l.a[i], v); const GpV e1 = gp_sub(v[1], v[0]), e2 = gp_sub(v[2], v[0]), c = gp_cross(e1, e2); const double k = gp_dot(c, d); if (k >= -1e-300) continue; const double z = gp_dot(c, gp_sub(v[0], o)) / k; if (z < 0 || z > best) continue; const GpV w = gp_sub(gp_mad(o, d, z), v[0]); const double cc = gp_dot(c, c), u1 = gp_dot(gp_cross(w, e2), c) / cc, u2 = gp_dot(gp_cross(e1, w), c) / cc; if (u1 < -1e-9 || u2 < -1e-9 || u1 + u2 > 1 + 1e-9) continue; best = z; bn = gp_norm(c); hit = 1; } }
        free(l.a);
    }
    if (hit) { *t = best; *n = gp_rot(x.q, bn); } return hit;
}
