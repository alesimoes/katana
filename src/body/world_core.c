/* ---------- body/world_core.c: memoria contada, erro com salto, aleatorio por semente, ruido ---------- */
#include <setjmp.h>
#include <stdarg.h>
typedef struct { double x, y, z; } WoV;
typedef struct WoBlk { struct WoBlk *next, *prev; size_t n, pad; } WoBlk;
static struct { WoBlk head; size_t live, cap; jmp_buf jb; char err[300], next[200]; } g_wo;

static void wo_next_step(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void wo_next_step(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(g_wo.next, sizeof g_wo.next, fmt, ap); va_end(ap); }
static void wo_fail(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
static void wo_fail(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(g_wo.err, sizeof g_wo.err, fmt, ap); va_end(ap);
    longjmp(g_wo.jb, 1);
}
static void wo_mem_begin(size_t cap) { g_wo.head.next = g_wo.head.prev = &g_wo.head; g_wo.live = 0; g_wo.cap = cap; }
static void *wo_alloc(size_t n) {
    WoBlk *b = g_wo.live + n > g_wo.cap ? NULL : (WoBlk *)calloc(1, sizeof(WoBlk) + n);
    if (!b) { wo_next_step("ask for a smaller size, like \"size\":[120,0,120]"); wo_fail("size: this scene needs more than the %zu MB allowed", g_wo.cap >> 20); }
    b->n = n; b->next = g_wo.head.next; b->prev = &g_wo.head; b->next->prev = b; g_wo.head.next = b; g_wo.live += n;
    return b + 1;
}
static void wo_free(void *p) { if (!p) return; WoBlk *b = (WoBlk *)p - 1; b->prev->next = b->next; b->next->prev = b->prev; g_wo.live -= b->n; free(b); }
static void *wo_grow(void *p, size_t used, size_t want) {      /* vetor que dobra: devolve um bloco com ao menos want bytes */
    if (p && ((WoBlk *)p - 1)->n >= want) return p;
    size_t c = p ? ((WoBlk *)p - 1)->n * 2 : 256;
    while (c < want) c *= 2;
    void *q = wo_alloc(c);
    if (p) { memcpy(q, p, used); wo_free(p); }
    return q;
}
#define WO_PUSH(arr, n) (arr = wo_grow(arr, (size_t)(n) * sizeof *(arr), (size_t)((n) + 1) * sizeof *(arr)), &(arr)[(n)++])
static void wo_mem_end(void) {
    for (WoBlk *b = g_wo.head.next; b && b != &g_wo.head;) { WoBlk *n = b->next; free(b); b = n; }
    g_wo.head.next = g_wo.head.prev = &g_wo.head; g_wo.live = 0;
}

/* splitmix64: um fluxo por assunto (semente e rotulo), para que mudar uma parte da cena nao embaralhe as outras */
typedef struct { uint64_t s; } WoRng;
static uint64_t wo_mix(uint64_t z) { z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull; z = (z ^ (z >> 27)) * 0x94d049bb133111ebull; return z ^ (z >> 31); }
static WoRng wo_rng(uint64_t seed, uint64_t label) { WoRng r = {wo_mix(seed + 0x9e3779b97f4a7c15ull) ^ wo_mix(label * 0x9e3779b97f4a7c15ull + 77)}; return r; }
static uint64_t wo_rand(WoRng *r) { r->s += 0x9e3779b97f4a7c15ull; return wo_mix(r->s); }
static double wo_u(WoRng *r) { return (double)(wo_rand(r) >> 11) * (1.0 / 9007199254740992.0); }
static double wo_r(WoRng *r, double a, double b) { return a + (b - a) * wo_u(r); }
static int wo_i(WoRng *r, int a, int b) { return a + (int)(wo_rand(r) % (uint64_t)(b - a + 1)); }      /* a..b, os dois incluidos */
static int wo_chance(WoRng *r, double p) { return wo_u(r) < p; }

static double wo_clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double wo_min(double a, double b) { return a < b ? a : b; }
static double wo_max(double a, double b) { return a > b ? a : b; }
static double wo_lerp(double a, double b, double t) { return a + (b - a) * t; }
static double wo_smooth(double a, double b, double x) { const double t = wo_clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static WoV wo_v(double x, double y, double z) { WoV v = {x, y, z}; return v; }
static WoV wo_add(WoV a, WoV b) { return wo_v(a.x + b.x, a.y + b.y, a.z + b.z); }
static WoV wo_sub(WoV a, WoV b) { return wo_v(a.x - b.x, a.y - b.y, a.z - b.z); }
static WoV wo_mul(WoV a, double k) { return wo_v(a.x * k, a.y * k, a.z * k); }
static WoV wo_cross(WoV a, WoV b) { return wo_v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double wo_dot(WoV a, WoV b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static double wo_len(WoV a) { return sqrt(wo_dot(a, a)); }
static WoV wo_norm(WoV a) { const double l = wo_len(a); return l > 1e-12 ? wo_mul(a, 1 / l) : wo_v(0, 1, 0); }

/* ruido de gradiente 2D em malha inteira, gradientes tirados da semente */
static double wo_grad(uint64_t seed, int ix, int iz, double dx, double dz) {
    const uint64_t h = wo_mix(seed ^ ((uint64_t)(uint32_t)ix << 32 | (uint32_t)iz) * 0x9e3779b97f4a7c15ull);
    const double a = (double)(h & 0xffff) * (6.283185307179586 / 65536);
    return cos(a) * dx + sin(a) * dz;
}
static double wo_noise(uint64_t seed, double x, double z) {
    const int ix = (int)floor(x), iz = (int)floor(z); const double fx = x - ix, fz = z - iz;
    const double u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fz * fz * fz * (fz * (fz * 6 - 15) + 10);
    return 1.45 * wo_lerp(wo_lerp(wo_grad(seed, ix, iz, fx, fz), wo_grad(seed, ix + 1, iz, fx - 1, fz), u),
                          wo_lerp(wo_grad(seed, ix, iz + 1, fx, fz - 1), wo_grad(seed, ix + 1, iz + 1, fx - 1, fz - 1), u), v);
}
static double wo_fbm(uint64_t seed, double x, double z, int oct) {
    double s = 0, a = 0.5;
    for (int i = 0; i < oct; i++) { s += a * wo_noise(seed + (uint64_t)i * 101, x, z); const double t = 1.6 * x + 1.2 * z; z = 1.6 * z - 1.2 * x; x = t; a *= 0.5; }
    return s;
}
