/* ---------- studio/phys/base.c: contas de base ----------
 * So usa + - * / raiz, floor e ldexp, que o padrao IEEE define bit a bit; seno, exponencial etc. sao daqui, porque os da libm
 * mudam de versao para versao. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif
#define GP_PI 3.14159265358979323846
#define GP_G 9.80665
typedef struct { double x, y, z; } GpV;
typedef struct { double x, y, z, w; } GpQ;
typedef struct { double m[9]; } GpM;             /* por linhas */
typedef struct { GpV p; GpQ q; } GpX;            /* posicao e giro */

/* -ffast-math liga, na partida do programa, o modo que zera os numeros minusculos: o resultado mudaria entre binarios */
static unsigned gp_fp_enter(void) {
#if defined(__SSE2__) || defined(_M_X64)
    const unsigned s = _mm_getcsr(); _mm_setcsr(s & ~0xE040u); return s;
#else
    return 0;
#endif
}
static void gp_fp_leave(unsigned s) {
#if defined(__SSE2__) || defined(_M_X64)
    _mm_setcsr(s);
#else
    (void)s;
#endif
}

static void *gp_grow(void *p, size_t n) {
    void *q = realloc(p, n ? n : 1); if (!q) { fprintf(stderr, "katana: sem memoria na fisica do estudio (%zu bytes)\n", n); abort(); } return q;
}
static void *gp_zero(size_t n) { void *p = gp_grow(NULL, n); memset(p, 0, n ? n : 1); return p; }
/* vetor que cresce: a (ponteiro), n (usados), c (capacidade) */
#define GP_ROOM(a, n, c, more) do { if ((n) + (more) > (c)) { (c) = ((n) + (more)) * 3 / 2 + 8; (a) = gp_grow((a), sizeof *(a) * (size_t)(c)); } } while (0)

static double gp_min(double a, double b) { return a < b ? a : b; }
static double gp_max(double a, double b) { return a > b ? a : b; }
static double gp_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static GpV gp_v(double x, double y, double z) { GpV r = {x, y, z}; return r; }
static GpV gp_add(GpV a, GpV b) { return gp_v(a.x + b.x, a.y + b.y, a.z + b.z); }
static GpV gp_sub(GpV a, GpV b) { return gp_v(a.x - b.x, a.y - b.y, a.z - b.z); }
static GpV gp_mul(GpV a, double s) { return gp_v(a.x * s, a.y * s, a.z * s); }
static GpV gp_mad(GpV a, GpV b, double s) { return gp_v(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static GpV gp_neg(GpV a) { return gp_v(-a.x, -a.y, -a.z); }
static double gp_dot(GpV a, GpV b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static GpV gp_cross(GpV a, GpV b) { return gp_v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double gp_len(GpV a) { return sqrt(gp_dot(a, a)); }
static GpV gp_norm(GpV a) { const double l = gp_len(a); return l > 1e-300 ? gp_mul(a, 1 / l) : gp_v(0, 1, 0); }
static double gp_at(GpV a, int i) { return i == 0 ? a.x : i == 1 ? a.y : a.z; }
static GpV gp_vmin(GpV a, GpV b) { return gp_v(gp_min(a.x, b.x), gp_min(a.y, b.y), gp_min(a.z, b.z)); }
static GpV gp_vmax(GpV a, GpV b) { return gp_v(gp_max(a.x, b.x), gp_max(a.y, b.y), gp_max(a.z, b.z)); }
/* um vetor perpendicular, sempre o mesmo para a mesma entrada */
static GpV gp_perp(GpV n) { return gp_norm(fabs(n.x) > 0.57735 ? gp_v(n.y, -n.x, 0) : gp_v(0, n.z, -n.y)); }

/* seno e cosseno: reducao a pi/4 e polinomios (erro perto de 1e-16 para |a| ate milhoes) */
static void gp_sincos(double a, double *s, double *c) {
    const double k = floor(a * (2 / GP_PI) + 0.5), r = (a - k * 1.57079632673412561417e+00) - k * 6.07710050650619224932e-11, z = r * r;
    const double sn = r + r * z * (-1.66666666666666324348e-01 + z * (8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 + z * (2.75573137070700676789e-06 + z * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10)))));
    const double cs = 1 - 0.5 * z + z * z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * (2.48015872894767294178e-05 + z * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11)))));
    const int q = (int)((long long)k & 3);
    *s = q == 0 ? sn : q == 1 ? cs : q == 2 ? -sn : -cs; *c = q == 0 ? cs : q == 1 ? -sn : q == 2 ? -cs : sn;
}
static double gp_sin(double a) { double s, c; gp_sincos(a, &s, &c); return s; }
static double gp_cos(double a) { double s, c; gp_sincos(a, &s, &c); return c; }
static double gp_atan(double x) {
    const double a = fabs(x); double t = a, base = 0;
    if (a > 2.414213562373095) { t = -1 / a; base = GP_PI / 2; } else if (a > 0.4142135623730951) { t = (a - 1) / (a + 1); base = GP_PI / 4; }
    /* duas metades de angulo deixam |t| < 0.105 e a serie curta */
    t = t / (1 + sqrt(1 + t * t)); t = t / (1 + sqrt(1 + t * t));
    const double z = t * t; double s = 0; for (int k = 15; k >= 0; k--) s = s * -z + 1.0 / (2 * k + 1);
    const double r = base + 4 * t * s; return x < 0 ? -r : r;
}
static double gp_atan2(double y, double x) {
    if (x > 0) return gp_atan(y / x);
    if (x < 0) return y >= 0 ? gp_atan(y / x) + GP_PI : gp_atan(y / x) - GP_PI;
    return y > 0 ? GP_PI / 2 : y < 0 ? -GP_PI / 2 : 0;
}
static double gp_acos(double c) { c = gp_clamp(c, -1, 1); return gp_atan2(sqrt((1 - c) * (1 + c)), c); }
static double gp_exp(double x) {
    if (x > 700) x = 700; if (x < -700) return 0;
    const double k = floor(x * 1.44269504088896338700 + 0.5), r = (x - k * 6.93147180369123816490e-01) - k * 1.90821492927058770002e-10;
    double s = 1; for (int i = 14; i >= 1; i--) s = 1 + s * r / i;
    return ldexp(s, (int)k);
}
static double gp_log(double x) {
    if (!(x > 0)) return -745;
    int e; double m = frexp(x, &e); if (m < 0.70710678118654752) { m *= 2; e--; }
    const double t = (m - 1) / (m + 1), z = t * t; double s = 0; for (int k = 12; k >= 0; k--) s = s * z + 1.0 / (2 * k + 1);
    return 2 * t * s + e * 0.69314718055994530942;
}
static double gp_pow(double a, double b) { return a > 0 ? gp_exp(b * gp_log(a)) : 0; }

static GpQ gp_q1(void) { GpQ q = {0, 0, 0, 1}; return q; }
static GpQ gp_qaxis(GpV axis, double ang) { double s, c; gp_sincos(ang * 0.5, &s, &c); axis = gp_norm(axis); GpQ q = {axis.x * s, axis.y * s, axis.z * s, c}; return q; }
static GpQ gp_qmul(GpQ a, GpQ b) {
    GpQ r = {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z}; return r;
}
static GpQ gp_qconj(GpQ q) { GpQ r = {-q.x, -q.y, -q.z, q.w}; return r; }
static GpQ gp_qnorm(GpQ q) { const double l = sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); if (!(l > 1e-300)) return gp_q1(); GpQ r = {q.x / l, q.y / l, q.z / l, q.w / l}; return r; }
static GpV gp_rot(GpQ q, GpV v) { const GpV u = gp_v(q.x, q.y, q.z), t = gp_mul(gp_cross(u, v), 2); return gp_add(gp_mad(v, t, q.w), gp_cross(u, t)); }
static GpV gp_unrot(GpQ q, GpV v) { return gp_rot(gp_qconj(q), v); }
/* menor giro que leva a em b (unitarios) */
static GpQ gp_qbetween(GpV a, GpV b) {
    const double d = gp_dot(a, b); if (d < -0.9999999) return gp_qaxis(gp_perp(a), GP_PI);
    const GpV c = gp_cross(a, b); GpQ q = {c.x, c.y, c.z, 1 + d}; return gp_qnorm(q);
}
static GpM gp_qmat(GpQ q) {
    const double x = q.x, y = q.y, z = q.z, w = q.w;
    GpM m = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
              2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}}; return m;
}
/* giro cuja base e x, y, z (ortonormal, mao direita) */
static GpQ gp_qbasis(GpV x, GpV y, GpV z) {
    const double t = x.x + y.y + z.z; GpQ q;
    if (t > 0) { const double s = sqrt(t + 1) * 2; q.w = s / 4; q.x = (y.z - z.y) / s; q.y = (z.x - x.z) / s; q.z = (x.y - y.x) / s; }
    else if (x.x > y.y && x.x > z.z) { const double s = sqrt(1 + x.x - y.y - z.z) * 2; q.w = (y.z - z.y) / s; q.x = s / 4; q.y = (y.x + x.y) / s; q.z = (z.x + x.z) / s; }
    else if (y.y > z.z) { const double s = sqrt(1 + y.y - x.x - z.z) * 2; q.w = (z.x - x.z) / s; q.x = (y.x + x.y) / s; q.y = s / 4; q.z = (z.y + y.z) / s; }
    else { const double s = sqrt(1 + z.z - x.x - y.y) * 2; q.w = (x.y - y.x) / s; q.x = (z.x + x.z) / s; q.y = (z.y + y.z) / s; q.z = s / 4; }
    return gp_qnorm(q);
}
static GpQ gp_qx(GpV x) { x = gp_norm(x); const GpV y = gp_perp(x); return gp_qbasis(x, y, gp_cross(x, y)); }      /* eixo X local em x */

static GpV gp_mv(const GpM *a, GpV v) { const double *m = a->m; return gp_v(m[0] * v.x + m[1] * v.y + m[2] * v.z, m[3] * v.x + m[4] * v.y + m[5] * v.z, m[6] * v.x + m[7] * v.y + m[8] * v.z); }
static GpM gp_mm(const GpM *a, const GpM *b) { GpM r; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[i * 3 + j] = a->m[i * 3] * b->m[j] + a->m[i * 3 + 1] * b->m[3 + j] + a->m[i * 3 + 2] * b->m[6 + j]; return r; }
static GpM gp_mt(const GpM *a) { GpM r; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[i * 3 + j] = a->m[j * 3 + i]; return r; }
static GpM gp_rotate_tensor(GpQ q, const GpM *i) { const GpM r = gp_qmat(q), t = gp_mt(&r), a = gp_mm(&r, i); return gp_mm(&a, &t); }
static GpM gp_minv(const GpM *a) {
    const double *m = a->m, A = m[4] * m[8] - m[5] * m[7], B = m[5] * m[6] - m[3] * m[8], C = m[3] * m[7] - m[4] * m[6], d = m[0] * A + m[1] * B + m[2] * C;
    GpM r; if (!(fabs(d) > 1e-300)) { memset(&r, 0, sizeof r); return r; }
    const double k = 1 / d; r.m[0] = A * k; r.m[1] = (m[2] * m[7] - m[1] * m[8]) * k; r.m[2] = (m[1] * m[5] - m[2] * m[4]) * k; r.m[3] = B * k; r.m[4] = (m[0] * m[8] - m[2] * m[6]) * k;
    r.m[5] = (m[2] * m[3] - m[0] * m[5]) * k; r.m[6] = C * k; r.m[7] = (m[1] * m[6] - m[0] * m[7]) * k; r.m[8] = (m[0] * m[4] - m[1] * m[3]) * k; return r;
}
static GpV gp_xp(GpX x, GpV p) { return gp_add(x.p, gp_rot(x.q, p)); }
static GpV gp_xinv(GpX x, GpV p) { return gp_unrot(x.q, gp_sub(p, x.p)); }
static GpX gp_xmul(GpX a, GpX b) { GpX r = {gp_xp(a, b.p), gp_qmul(a.q, b.q)}; return r; }

typedef struct { uint64_t s; } GpRng;
static uint64_t gp_next(GpRng *r) { uint64_t z = (r->s += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
static double gp_u(GpRng *r) { return (double)(gp_next(r) >> 11) * (1.0 / 9007199254740992.0); }
static double gp_range(GpRng *r, double a, double b) { return a + (b - a) * gp_u(r); }
static GpV gp_dir(GpRng *r) { const double z = gp_range(r, -1, 1), a = gp_range(r, 0, 2 * GP_PI), k = sqrt(gp_max(0, 1 - z * z)); return gp_v(k * gp_cos(a), k * gp_sin(a), z); }
static uint64_t gp_fnv(uint64_t h, const void *p, size_t n) { const unsigned char *b = p; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001B3ull; return h; }
#define GP_HASH0 0xCBF29CE484222325ull
