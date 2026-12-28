/* ---------- body/motion_base.c: vetor, quaternio, transformacao rigida ---------- */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <float.h>
#include <setjmp.h>
#include <stdarg.h>
#include <ctype.h>
#define MO_PI 3.14159265358979323846
#define MO_G  9.81
#define MO_DEG (MO_PI / 180.0)
#define MO_INF 1e300

typedef struct { double x, y, z; } MoV;
typedef struct { double x, y, z, w; } MoQ;          /* unitario; mesma ordem do glTF */
typedef struct { MoQ q; MoV p; } MoX;               /* rotacao e depois translacao */

static inline MoV mo_v(double x, double y, double z) { MoV r = {x, y, z}; return r; }
static inline MoV mo_add(MoV a, MoV b) { return mo_v(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline MoV mo_sub(MoV a, MoV b) { return mo_v(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline MoV mo_mul(MoV a, double s) { return mo_v(a.x * s, a.y * s, a.z * s); }
static inline MoV mo_mad(MoV a, MoV b, double s) { return mo_v(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline MoV mo_neg(MoV a) { return mo_v(-a.x, -a.y, -a.z); }
static inline double mo_dot(MoV a, MoV b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline MoV mo_cross(MoV a, MoV b) { return mo_v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline double mo_len2(MoV a) { return mo_dot(a, a); }
static inline double mo_len(MoV a) { return sqrt(mo_dot(a, a)); }
static inline MoV mo_norm(MoV a) { const double l = mo_len(a); return l > 0 ? mo_mul(a, 1 / l) : a; }
static inline MoV mo_lerp(MoV a, MoV b, double t) { return mo_add(mo_mul(a, 1 - t), mo_mul(b, t)); }
static inline double mo_clamp(double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline double mo_axis(MoV a, int i) { return i == 0 ? a.x : i == 1 ? a.y : a.z; }
static inline void mo_set(MoV *a, int i, double v) { if (i == 0) a->x = v; else if (i == 1) a->y = v; else a->z = v; }
/* um vetor unitario perpendicular a n (n unitario) */
static MoV mo_perp(MoV n) { return mo_norm(fabs(n.x) < 0.6 ? mo_cross(n, mo_v(1, 0, 0)) : mo_cross(n, mo_v(0, 1, 0))); }

static const MoQ mo_qid = {0, 0, 0, 1};
static inline MoQ mo_qmul(MoQ a, MoQ b) {
    MoQ r = {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
    return r;
}
static inline MoQ mo_qconj(MoQ q) { MoQ r = {-q.x, -q.y, -q.z, q.w}; return r; }
static inline double mo_qdot(MoQ a, MoQ b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
static MoQ mo_qnorm(MoQ q) {
    const double l = sqrt(mo_qdot(q, q));
    if (!(l > 0)) return mo_qid;
    q.x /= l; q.y /= l; q.z /= l; q.w /= l;
    return q;
}
static inline MoV mo_rot(MoQ q, MoV v) {
    const MoV u = mo_v(q.x, q.y, q.z), t = mo_mul(mo_cross(u, v), 2);
    return mo_add(mo_mad(v, t, q.w), mo_cross(u, t));
}
static inline MoV mo_unrot(MoQ q, MoV v) { return mo_rot(mo_qconj(q), v); }
static MoQ mo_qaxis(MoV axis, double ang) {
    const MoV a = mo_norm(axis); const double s = sin(ang / 2);
    MoQ q = {a.x * s, a.y * s, a.z * s, cos(ang / 2)};
    return q;
}
/* menor rotacao que leva a direcao a na direcao b (unitarias) */
static MoQ mo_qfromto(MoV a, MoV b) {
    const double d = mo_dot(a, b);
    if (d < -1 + 1e-12) return mo_qaxis(mo_perp(a), MO_PI);
    const MoV c = mo_cross(a, b);
    MoQ q = {c.x, c.y, c.z, 1 + d};
    return mo_qnorm(q);
}
/* rotacao que leva a base (dir0, aux0) na base (dir1, aux1); so a parte de aux perpendicular a dir conta */
static MoQ mo_qbasis(MoV d0, MoV a0, MoV d1, MoV a1) {
    d0 = mo_norm(d0); d1 = mo_norm(d1);
    const MoQ q = mo_qfromto(d0, d1);
    MoV p0 = mo_rot(q, a0); p0 = mo_mad(p0, d1, -mo_dot(p0, d1));
    const MoV p1 = mo_mad(a1, d1, -mo_dot(a1, d1));
    if (mo_len(p0) < 1e-9 || mo_len(p1) < 1e-9) return q;
    const double ang = atan2(mo_dot(mo_cross(p0, p1), d1), mo_dot(p0, p1));
    return mo_qnorm(mo_qmul(mo_qaxis(d1, ang), q));
}
static inline MoV mo_xp(MoX x, MoV v) { return mo_add(mo_rot(x.q, v), x.p); }
static inline MoV mo_xinv(MoX x, MoV v) { return mo_unrot(x.q, mo_sub(v, x.p)); }
static inline MoX mo_xat(MoV p) { MoX x = {{0, 0, 0, 1}, p}; return x; }

/* gerador proprio (splitmix64): os testes sao repetiveis */
static uint64_t g_mo_seed = 1;
static double mo_rand(void) {
    uint64_t z = (g_mo_seed += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (double)((z ^ (z >> 31)) >> 11) / 9007199254740992.0;
}
static double mo_rr(double a, double b) { return a + (b - a) * mo_rand(); }
static MoV mo_rv(double r) { const double x = mo_rr(-r, r), y = mo_rr(-r, r), z = mo_rr(-r, r); return mo_v(x, y, z); }
static MoQ mo_rq(void) {
    for (;;) {
        MoQ q; q.x = mo_rr(-1, 1); q.y = mo_rr(-1, 1); q.z = mo_rr(-1, 1); q.w = mo_rr(-1, 1);
        const double l = mo_qdot(q, q);
        if (l > 0.01 && l < 1) return mo_qnorm(q);
    }
}
/* falta de memoria: volta ao maker, que devolve o erro; o modulo nunca encerra o processo */
static jmp_buf g_mo_jb; static int g_mo_armed;
static void *mo_grow(void *p, int *cap, int need, size_t sz) {
    if (need <= *cap) return p;
    int c = *cap ? *cap : 64;
    while (c < need) c *= 2;
    p = realloc(p, (size_t)c * sz);
    if (!p) { if (g_mo_armed) longjmp(g_mo_jb, 1); abort(); }
    *cap = c;
    return p;
}
