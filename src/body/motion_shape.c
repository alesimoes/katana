/* ---------- body/motion_shape.c: formas convexas ----------
 * Cada forma e um nucleo (ponto, segmento, caixa ou pontos) inflado por um raio r. O GJK trabalha so no nucleo e o raio
 * entra depois: esferas e capsulas ficam exatas e o contato raso nao precisa do EPA. */
typedef enum { MO_SPHERE, MO_CAPSULE, MO_BOX, MO_HULL } MoKind;
typedef struct {
    MoKind kind;
    double r;            /* raio (esfera, capsula) ou arredondamento */
    double h;            /* capsula: meia altura do segmento, no eixo Y */
    MoV e;               /* caixa: meias medidas */
    const MoV *pts; int n;   /* casco: pontos locais (triangulo = 3 pontos) */
    MoV tri[3];          /* guarda propria do triangulo, quando pts == NULL */
} MoShape;
typedef struct { MoV lo, hi; } MoBB;

static MoShape mo_sphere(double r) { MoShape s; memset(&s, 0, sizeof s); s.kind = MO_SPHERE; s.r = r; return s; }
/* altura total do personagem = 2 * (h + r) */
static MoShape mo_capsule(double r, double h) { MoShape s; memset(&s, 0, sizeof s); s.kind = MO_CAPSULE; s.r = r; s.h = h; return s; }
static MoShape mo_box(double ex, double ey, double ez) { MoShape s; memset(&s, 0, sizeof s); s.kind = MO_BOX; s.e = mo_v(ex, ey, ez); return s; }
static MoShape mo_hull(const MoV *p, int n) { MoShape s; memset(&s, 0, sizeof s); s.kind = MO_HULL; s.pts = p; s.n = n; return s; }
static MoShape mo_triangle(MoV a, MoV b, MoV c) { MoShape s; memset(&s, 0, sizeof s); s.kind = MO_HULL; s.n = 3; s.tri[0] = a; s.tri[1] = b; s.tri[2] = c; return s; }
static inline const MoV *mo_points(const MoShape *s) { return s->pts ? s->pts : s->tri; }

/* ponto do nucleo mais distante na direcao d (local) */
static MoV mo_support(const MoShape *s, MoV d) {
    switch (s->kind) {
    case MO_SPHERE: return mo_v(0, 0, 0);
    case MO_CAPSULE: return mo_v(0, d.y >= 0 ? s->h : -s->h, 0);
    case MO_BOX: return mo_v(d.x >= 0 ? s->e.x : -s->e.x, d.y >= 0 ? s->e.y : -s->e.y, d.z >= 0 ? s->e.z : -s->e.z);
    default: {
        const MoV *p = mo_points(s); int b = 0; double bd = mo_dot(p[0], d);
        for (int i = 1; i < s->n; i++) { const double t = mo_dot(p[i], d); if (t > bd) { bd = t; b = i; } }
        return p[b]; }
    }
}
static inline MoV mo_support_w(const MoShape *s, MoX x, MoV d) { return mo_xp(x, mo_support(s, mo_unrot(x.q, d))); }

static MoBB mo_bounds(const MoShape *s, MoX x) {
    MoBB b;
    for (int i = 0; i < 3; i++) {
        MoV d = mo_v(i == 0, i == 1, i == 2);
        mo_set(&b.hi, i, mo_axis(mo_support_w(s, x, d), i) + s->r);
        mo_set(&b.lo, i, mo_axis(mo_support_w(s, x, mo_neg(d)), i) - s->r);
    }
    return b;
}
/* maior distancia da origem local a um ponto da forma (limite do deslocamento por rotacao) */
static double mo_reach(const MoShape *s) {
    double m = 0;
    if (s->kind == MO_CAPSULE) m = s->h;
    else if (s->kind == MO_BOX) m = mo_len(s->e);
    else if (s->kind == MO_HULL) for (int i = 0; i < s->n; i++) { const double l = mo_len(mo_points(s)[i]); if (l > m) m = l; }
    return m + s->r;
}
static double mo_volume(const MoShape *s) {
    if (s->kind == MO_SPHERE) return 4.0 / 3 * MO_PI * s->r * s->r * s->r;
    if (s->kind == MO_CAPSULE) return MO_PI * s->r * s->r * (2 * s->h + 4.0 / 3 * s->r);
    if (s->kind == MO_BOX) return 8 * s->e.x * s->e.y * s->e.z;
    return 0;
}
/* momentos principais de inercia, nos eixos locais; casco usa a caixa envolvente */
static MoV mo_inertia(const MoShape *s, double m) {
    if (s->kind == MO_SPHERE) { const double i = 0.4 * m * s->r * s->r; return mo_v(i, i, i); }
    if (s->kind == MO_CAPSULE) {
        const double r2 = s->r * s->r, L = 2 * s->h, vc = r2 * L, vs = 4.0 / 3 * r2 * s->r, mc = m * vc / (vc + vs), ms = m - mc;
        const double iy = mc * r2 / 2 + ms * 0.4 * r2;
        const double ix = mc * (r2 / 4 + L * L / 12) + ms * (0.4 * r2 + L * L / 4 + 3.0 / 8 * L * s->r);
        return mo_v(ix, iy, ix);
    }
    MoV e = s->e;
    if (s->kind == MO_HULL) { const MoBB b = mo_bounds(s, mo_xat(mo_v(0, 0, 0))); e = mo_mul(mo_sub(b.hi, b.lo), 0.5); }
    return mo_v(m / 3 * (e.y * e.y + e.z * e.z), m / 3 * (e.x * e.x + e.z * e.z), m / 3 * (e.x * e.x + e.y * e.y));
}
static inline int mo_bb_hit(MoBB a, MoBB b) {
    return a.lo.x <= b.hi.x && b.lo.x <= a.hi.x && a.lo.y <= b.hi.y && b.lo.y <= a.hi.y && a.lo.z <= b.hi.z && b.lo.z <= a.hi.z;
}
static inline MoBB mo_bb_join(MoBB a, MoBB b) {
    MoBB r = {{fmin(a.lo.x, b.lo.x), fmin(a.lo.y, b.lo.y), fmin(a.lo.z, b.lo.z)}, {fmax(a.hi.x, b.hi.x), fmax(a.hi.y, b.hi.y), fmax(a.hi.z, b.hi.z)}};
    return r;
}
static inline MoBB mo_bb_fat(MoBB a, double m) { a.lo = mo_sub(a.lo, mo_v(m, m, m)); a.hi = mo_add(a.hi, mo_v(m, m, m)); return a; }
/* caixa que cobre a forma durante o deslocamento d */
static inline MoBB mo_bb_sweep(MoBB a, MoV d) { MoBB b = {mo_add(a.lo, d), mo_add(a.hi, d)}; return mo_bb_join(a, b); }
static inline double mo_bb_area(MoBB a) { const MoV d = mo_sub(a.hi, a.lo); return 2 * (d.x * d.y + d.y * d.z + d.z * d.x); }
static inline int mo_bb_in(MoBB o, MoBB i) {
    return o.lo.x <= i.lo.x && o.lo.y <= i.lo.y && o.lo.z <= i.lo.z && o.hi.x >= i.hi.x && o.hi.y >= i.hi.y && o.hi.z >= i.hi.z;
}
/* raio o + t d, t em [0, tmax], contra a caixa (metodo das fatias); devolve 1 e a entrada */
static int mo_bb_ray(MoBB b, MoV o, MoV d, double tmax, double *tin) {
    double t0 = 0, t1 = tmax;
    for (int i = 0; i < 3; i++) {
        const double oi = mo_axis(o, i), di = mo_axis(d, i), lo = mo_axis(b.lo, i), hi = mo_axis(b.hi, i);
        if (fabs(di) < 1e-300) { if (oi < lo || oi > hi) return 0; continue; }
        double a = (lo - oi) / di, c = (hi - oi) / di;
        if (a > c) { const double t = a; a = c; c = t; }
        if (a > t0) t0 = a;
        if (c < t1) t1 = c;
        if (t0 > t1) return 0;
    }
    if (tin) *tin = t0;
    return 1;
}
