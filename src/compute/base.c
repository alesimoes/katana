/* ---------- compute: base ----------
 * Motor de calculo exato e numerico do katana (docs/compute.md). Este arquivo: memoria em arena com teto, prazo, erro por
 * longjmp e texto que cresce. Nada aqui conhece o agente: a porta de entrada e kc_run (eval.c), a ferramenta e tools/calc.c.
 * Tudo que a conta aloca sai da arena, solta de uma vez no fim; um erro em qualquer ponto volta para kc_run sem vazar. */
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
/* o binario e compilado com -ffast-math; aqui NaN, infinito e a ordem das somas importam */
#pragma GCC push_options
#pragma GCC optimize ("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"

#define KC_MEM_MAX   ((size_t)384 << 20)      /* teto de memoria de uma chamada */
#define KC_MS_DEF    10000                    /* prazo padrao, ms */
#define KC_MS_MAX    120000
#define KC_MAXBITS   4000000L                 /* maior inteiro: cerca de 1,2 milhao de digitos */
#define KC_MAXDIGITS 10000                    /* maior precisao decimal pedida */
#define KC_DEPTH     400                      /* aninhamento de expressao e de funcoes do usuario */

typedef struct KcChunk { struct KcChunk *prev; size_t cap, used; } KcChunk;
typedef struct { KcChunk *top; size_t total; } KcArena;
typedef struct { KcChunk *top; size_t used; } KcMark;
typedef struct {
    KcArena ar;
    jmp_buf jb;
    char err[900], note[600];
    double t_end; unsigned tick; int ms;
    int depth, digits;                        /* digits > 0: funcoes em ponto flutuante grande com tantos digitos */
    long prec;                                /* bits do ponto flutuante grande */
    uint64_t rng[4];
} KcCtx;
static __thread KcCtx kc;

static double kc_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6; }
__attribute__((noreturn, format(printf, 1, 2))) static void kc_fail(const char *f, ...) {
    va_list a; va_start(a, f); vsnprintf(kc.err, sizeof kc.err, f, a); va_end(a);
    longjmp(kc.jb, 1);
}
__attribute__((format(printf, 1, 2))) static void kc_note(const char *f, ...) {      /* aviso que acompanha o resultado; o mesmo nao se repete */
    char b[300]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    if (strstr(kc.note, b)) return;
    const size_t l = strlen(kc.note);
    if (l + strlen(b) + 4 < sizeof kc.note) snprintf(kc.note + l, sizeof kc.note - l, "%s%s", l ? "; " : "", b);
}
static void kc_clock(void) {
    if (kc_now() > kc.t_end) kc_fail("the calculation passed the time limit of %.1f s and was stopped. Next: use smaller numbers or fewer points, pass timeout_ms (up to %d), or run a script with Bash", kc.ms / 1e3, KC_MS_MAX);
}
static inline void kc_tick(void) { if (!(++kc.tick & 1023)) kc_clock(); }
static inline void kc_tickn(unsigned n) { kc.tick += n; if (kc.tick > 4000000) { kc.tick = 0; kc_clock(); } }
static void *kc_alloc(size_t n) {
    n = (n + 15) & ~(size_t)15;
    KcChunk *c = kc.ar.top;
    if (!c || c->cap - c->used < n) {
        const size_t cap = n > ((size_t)1 << 20) ? n : (size_t)1 << 20;
        if (n > KC_MEM_MAX || kc.ar.total + cap > KC_MEM_MAX) kc_fail("the calculation needs more than %d MB of memory and was stopped. Next: use smaller numbers, lists or matrices, or split the calculation", (int)(KC_MEM_MAX >> 20));
        c = (KcChunk *)malloc(sizeof *c + 16 + cap);
        if (!c) kc_fail("out of memory. Next: use smaller numbers or lists");
        c->prev = kc.ar.top; c->cap = cap; c->used = 0; kc.ar.top = c; kc.ar.total += cap;
    }
    void *p = (char *)(((uintptr_t)(c + 1) + 15) & ~(uintptr_t)15) + c->used;
    c->used += n;
    return p;
}
static void *kc_zero(size_t n) { return memset(kc_alloc(n ? n : 1), 0, n ? n : 1); }
static double *kc_dbl(size_t n) { return (double *)kc_zero(n * sizeof(double)); }
static KcMark kc_mark(void) { KcMark m = {kc.ar.top, kc.ar.top ? kc.ar.top->used : 0}; return m; }
static void kc_release(KcMark m) {
    while (kc.ar.top != m.top) { KcChunk *c = kc.ar.top; kc.ar.top = c->prev; kc.ar.total -= c->cap; free(c); }
    if (kc.ar.top) kc.ar.top->used = m.used;
}
static char *kc_strn(const char *s, size_t n) { char *o = (char *)kc_alloc(n + 1); memcpy(o, s, n); o[n] = 0; return o; }
static char *kc_str(const char *s) { return kc_strn(s, strlen(s)); }

/* texto que cresce, na arena */
typedef struct { char *p; size_t n, cap; } KcS;
static void ks_add(KcS *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap * 2 : 128; while (c < b->n + n + 1) c *= 2;
        char *p = (char *)kc_alloc(c); if (b->n) memcpy(p, b->p, b->n);
        b->p = p; b->cap = c;
    }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void ks_put(KcS *b, const char *s) { ks_add(b, s, strlen(s)); }
__attribute__((format(printf, 2, 3))) static void ks_fmt(KcS *b, const char *f, ...) {
    char t[400], *p = t; va_list a; va_start(a, f); const int n = vsnprintf(t, sizeof t, f, a); va_end(a);
    if (n >= (int)sizeof t) { p = (char *)kc_alloc((size_t)n + 1); va_start(a, f); vsnprintf(p, (size_t)n + 1, f, a); va_end(a); }
    ks_put(b, p);
}

/* finito de verdade, pelos bits (isfinite some com -ffast-math) */
static int kc_fin(double x) { uint64_t u; memcpy(&u, &x, 8); return ((u >> 52) & 0x7ff) != 0x7ff; }
static double kc_nan(void) { const uint64_t u = 0x7ff8000000000000ull; double x; memcpy(&x, &u, 8); return x; }

/* gerador xoshiro256**: a mesma semente da a mesma conta */
static void kc_seed(uint64_t s) {
    for (int i = 0; i < 4; i++) { s += 0x9e3779b97f4a7c15ull; uint64_t z = s; z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull; z = (z ^ (z >> 27)) * 0x94d049bb133111ebull; kc.rng[i] = z ^ (z >> 31); }
}
static uint64_t kc_rand64(void) {
    uint64_t *s = kc.rng; const uint64_t m = s[1] * 5, r = ((m << 7) | (m >> 57)) * 9, t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3]; s[2] ^= t; s[3] = (s[3] << 45) | (s[3] >> 19);
    return r;
}
static double kc_rand01(void) { return ((double)(kc_rand64() >> 11) + 0.5) * 0x1p-53; }
static double kc_randn(void) {
    double u, v, s; do { u = 2 * kc_rand01() - 1; v = 2 * kc_rand01() - 1; s = u * u + v * v; } while (s >= 1 || s == 0);
    return u * sqrt(-2 * log(s) / s);
}
