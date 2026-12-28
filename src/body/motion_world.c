/* ---------- body/motion_world.c: cenario estatico e consultas ----------
 * Tres consultas, as mesmas de qualquer motor: raio, varredura de forma e sobreposicao. Cada triangulo da malha e um
 * convexo na arvore; malha detalhada custa mais que caixas, por isso o cenario aceita os dois. */
typedef struct { MoShape s; MoX x; int surf; } MoBody;
typedef struct { MoBody *b; int n, cap; MoTree tree; } MoWorld;
typedef struct { double t; MoV p, n, fn; int id; int start; } MoTrace;     /* n: contato; fn: face do triangulo ou n */

static void mo_world_init(MoWorld *w) { memset(w, 0, sizeof *w); mo_tree_init(&w->tree, 0); }
static void mo_world_free(MoWorld *w) { free(w->b); mo_tree_free(&w->tree); memset(w, 0, sizeof *w); }
static int mo_world_add(MoWorld *w, MoShape s, MoX x, int surf) {
    w->b = mo_grow(w->b, &w->cap, w->n + 1, sizeof *w->b);
    MoBody *b = &w->b[w->n]; b->s = s; b->x = x; b->surf = surf;
    mo_tree_add(&w->tree, mo_bounds(&s, x), w->n);
    return w->n++;
}
static void mo_world_tri(MoWorld *w, MoV a, MoV b, MoV c, int surf) { mo_world_add(w, mo_triangle(a, b, c), mo_xat(mo_v(0, 0, 0)), surf); }
static void mo_world_quad(MoWorld *w, MoV a, MoV b, MoV c, MoV d, int surf) { mo_world_tri(w, a, b, c, surf); mo_world_tri(w, a, c, d, surf); }
static inline int mo_is_tri(const MoBody *b) { return b->s.kind == MO_HULL && !b->s.pts; }
static MoV mo_tri_normal(const MoBody *b, MoV side) {
    const MoV n = mo_rot(b->x.q, mo_norm(mo_cross(mo_sub(b->s.tri[1], b->s.tri[0]), mo_sub(b->s.tri[2], b->s.tri[0]))));
    return mo_dot(n, side) < 0 ? mo_neg(n) : n;
}

typedef struct { const MoWorld *w; const MoShape *s; MoX x; MoV o, d; MoTrace best; int hit; } MoQueryCtx;
static double mo_ray_cb(void *u, int id, double tmax) {
    MoQueryCtx *q = u; const MoBody *b = &q->w->b[id]; double t; MoV n;
    if (mo_is_tri(b)) {
        if (!mo_ray_tri(mo_xinv(b->x, q->o), mo_unrot(b->x.q, q->d), b->s.tri, &t) || t > tmax) return tmax;
        n = mo_tri_normal(b, mo_neg(q->d));
    } else {
        const MoShape pt = mo_sphere(0); MoCast c;
        if (!mo_sweep(&pt, mo_xat(q->o), mo_mul(q->d, tmax), &b->s, b->x, &c)) return tmax;
        t = c.t * tmax; n = c.n;
    }
    q->hit = 1; q->best.t = t; q->best.p = mo_mad(q->o, q->d, t); q->best.n = q->best.fn = n; q->best.id = id;
    return t;
}
/* raio de o ate o + d; t em [0, 1] */
static int mo_world_ray(const MoWorld *w, MoV o, MoV d, MoTrace *out) {
    MoQueryCtx q; memset(&q, 0, sizeof q); q.w = w; q.o = o; q.d = d;
    mo_tree_ray(&w->tree, o, d, 1, mo_ray_cb, &q);
    if (q.hit) *out = q.best;
    return q.hit;
}
static int mo_sweep_cb(void *u, int id) {
    MoQueryCtx *q = u; const MoBody *b = &q->w->b[id]; MoCast c;
    if (!mo_sweep(q->s, q->x, q->d, &b->s, b->x, &c)) return 1;
    /* empate (emenda de triangulos): fica o contato mais de frente */
    if (q->hit && (c.t > q->best.t + 1e-9 || (c.t > q->best.t - 1e-9 && mo_dot(c.n, q->d) >= mo_dot(q->best.n, q->d)))) return 1;
    q->hit = 1; q->best.t = c.t; q->best.p = c.p; q->best.n = c.n; q->best.id = id; q->best.start = c.start;
    q->best.fn = mo_is_tri(b) ? mo_tri_normal(b, c.n) : c.n;
    return 1;
}
static int mo_world_sweep(const MoWorld *w, const MoShape *s, MoX x, MoV d, MoTrace *out) {
    MoQueryCtx q; memset(&q, 0, sizeof q); q.w = w; q.s = s; q.x = x; q.d = d;
    mo_tree_query(&w->tree, mo_bb_fat(mo_bb_sweep(mo_bounds(s, x), d), 1e-4), mo_sweep_cb, &q);
    if (q.hit) *out = q.best;
    return q.hit;
}
typedef struct { const MoWorld *w; const MoShape *s; MoX x; MoHit h; int id; } MoDeep;
static int mo_deep_cb(void *u, int id) {
    MoDeep *d = u; const MoBody *b = &d->w->b[id]; const MoHit h = mo_collide(d->s, d->x, &b->s, b->x);
    if (d->id < 0 || h.dist < d->h.dist) { d->h = h; d->id = id; }
    return 1;
}
/* objeto mais fundo (ou mais proximo dentro de margin); -1 se nenhum */
static int mo_world_deepest(const MoWorld *w, const MoShape *s, MoX x, double margin, MoHit *h) {
    MoDeep d; memset(&d, 0, sizeof d); d.w = w; d.s = s; d.x = x; d.id = -1;
    mo_tree_query(&w->tree, mo_bb_fat(mo_bounds(s, x), margin), mo_deep_cb, &d);
    if (d.id < 0 || d.h.dist > margin) return -1;
    *h = d.h;
    return d.id;
}

/* ---- cenarios de estudo, ao longo de +Z ---- */
/* perfil: pontos (z, y) crescentes em z (degrau = dois pontos com o mesmo z); hw = meia largura em X */
static void mo_world_profile(MoWorld *w, const double (*zy)[2], int n, double hw, int surf) {
    for (int i = 0; i + 1 < n; i++)
        mo_world_quad(w, mo_v(-hw, zy[i][1], zy[i][0]), mo_v(-hw, zy[i + 1][1], zy[i + 1][0]),
                      mo_v(hw, zy[i + 1][1], zy[i + 1][0]), mo_v(hw, zy[i][1], zy[i][0]), surf);
}
/* "flat", "slope:10" (graus), "stairs:0.17x0.29" (altura x piso), "waves:0.1x3" (amplitude x comprimento) */
static int mo_world_ground(MoWorld *w, const char *spec, double z0, double z1, double start, int surf) {
    double a = 0, b = 0; char x = 0;
    enum { MO_CAP = 2048 }; double p[MO_CAP][2]; int n = 0;
    #define MO_PT(z, y) do { if (n < MO_CAP) { p[n][0] = (z); p[n][1] = (y); n++; } } while (0)
    MO_PT(z0, 0);
    if (!strcmp(spec, "flat")) MO_PT(z1, 0);
    else if (sscanf(spec, "slope:%lf", &a) == 1 && fabs(a) <= 60) { MO_PT(start, 0); MO_PT(z1, (z1 - start) * tan(a * MO_DEG)); }
    else if (sscanf(spec, "stairs:%lf%c%lf", &a, &x, &b) == 3 && x == 'x' && b >= 0.05 && fabs(a) <= 1) {
        double y = 0; for (double z = start; z < z1 && n < MO_CAP - 3; z += b) { MO_PT(z, y); y += a; MO_PT(z, y); }
        MO_PT(z1, y);
    } else if (sscanf(spec, "waves:%lf%c%lf", &a, &x, &b) == 3 && x == 'x' && b >= 0.2 && fabs(a) <= b) {
        const double st = fmax(b / 24, (z1 - start) / (MO_CAP - 8));
        for (double z = start; z < z1; z += st) MO_PT(z, a * (1 - cos(2 * MO_PI * (z - start) / b)) / 2);
        MO_PT(z1, a * (1 - cos(2 * MO_PI * (z1 - start) / b)) / 2);
    } else return 0;
    #undef MO_PT
    mo_world_profile(w, p, n, 4, surf);
    return 1;
}
