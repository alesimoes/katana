/* ---------- math/core.c: base da ferramenta AdvancedMath (docs/math.md) ----------
 * Tudo o que a matematica avancada aloca passa por xm_alloc: cada bloco fica numa lista, a memoria viva e contada contra um teto
 * e o fim do pedido (normal ou abortado) solta o que sobrou. O prazo e conferido por xm_tick() nos lacos longos; estourar o prazo
 * ou o teto volta por longjmp ate a entrada da ferramenta, com uma mensagem que diz o que tentar em seguida.
 * Nada aqui depende do resto do katana: o modulo compila sozinho (tools/mathtest/build.sh). */
#include <setjmp.h>
#include <stdarg.h>
#include <limits.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/time.h>
#endif

typedef struct XmBlk { struct XmBlk *prev, *next; size_t n; size_t pad; } XmBlk;
static struct {
    XmBlk head; int init;
    size_t live, peak, cap;
    double t0, deadline, wall_deadline;
    jmp_buf jb; int armed;
    unsigned tick;
    char err[900];
    const char *stage, *hint;           /* o que esta rodando e o que fazer se o prazo acabar */
} g_xm;

/* o prazo conta tempo de CPU da thread (maquina carregada nao corta a conta no meio); o relogio de parede vale 4x como teto */
#ifdef _WIN32
static double xm_wall(void) { return (double)GetTickCount64() * 1e-3; }
#else
static double xm_wall(void) { struct timeval tv; gettimeofday(&tv, NULL); return (double)tv.tv_sec + tv.tv_usec * 1e-6; }
#endif
#ifdef _WIN32
static double xm_now(void) {
    FILETIME c, e, k, u;
    if (!GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u)) return xm_wall();
    const unsigned long long t = ((unsigned long long)u.dwHighDateTime << 32 | u.dwLowDateTime) + ((unsigned long long)k.dwHighDateTime << 32 | k.dwLowDateTime);
    return (double)t * 1e-7;
}
#else
static double xm_now(void) { struct timespec ts; if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts)) return xm_wall(); return (double)ts.tv_sec + ts.tv_nsec * 1e-9; }
#endif
/* testes de NaN e infinito pelos bits: o katana compila com -ffast-math, que deixa isnan/isinf sem efeito */
static int xm_isnan(double x) { uint64_t b; memcpy(&b, &x, 8); return (b & 0x7ff0000000000000ull) == 0x7ff0000000000000ull && (b & 0x000fffffffffffffull); }
static int xm_isinf(double x) { uint64_t b; memcpy(&b, &x, 8); return (b & 0x7fffffffffffffffull) == 0x7ff0000000000000ull; }
static int xm_finite(double x) { uint64_t b; memcpy(&b, &x, 8); return (b & 0x7ff0000000000000ull) != 0x7ff0000000000000ull; }
static void xm_fail(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));
static void xm_fail(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(g_xm.err, sizeof g_xm.err, fmt, ap); va_end(ap);
    if (g_xm.armed) longjmp(g_xm.jb, 1);
    fprintf(stderr, "math: %s\n", g_xm.err); abort();
}
static void xm_stage(const char *stage, const char *hint) { g_xm.stage = stage; g_xm.hint = hint; }
static double xm_elapsed_ms(void) { return (xm_now() - g_xm.t0) * 1000.0; }
static void xm_check_time(void) {
    if (g_xm.deadline > 0 && (xm_now() > g_xm.deadline || xm_wall() > g_xm.wall_deadline))
        xm_fail("time limit reached after %.0f ms%s%s. %s", xm_elapsed_ms(), g_xm.stage ? " during " : "", g_xm.stage ? g_xm.stage : "",
                g_xm.hint ? g_xm.hint : "Pass a larger time_ms (up to 120000) or a smaller input.");
}
static inline void xm_tick(void) { if ((++g_xm.tick & 255u) == 0) xm_check_time(); }

static void xm_list_init(void) { if (!g_xm.init) { g_xm.head.prev = g_xm.head.next = &g_xm.head; g_xm.init = 1; } }
static void *xm_alloc(size_t n) {
    xm_list_init();
    if (g_xm.cap && g_xm.live + n > g_xm.cap)
        xm_fail("memory limit of %zu MB reached%s%s. The input is too large for this method: use a smaller input, or raise KATANA_MATH_MB.",
                g_xm.cap >> 20, g_xm.stage ? " during " : "", g_xm.stage ? g_xm.stage : "");
    XmBlk *b = (XmBlk *)calloc(1, sizeof(XmBlk) + (n ? n : 1));
    if (!b) xm_fail("out of memory (%zu bytes). Use a smaller input.", n);
    b->n = n; b->next = g_xm.head.next; b->prev = &g_xm.head; g_xm.head.next->prev = b; g_xm.head.next = b;
    g_xm.live += n; if (g_xm.live > g_xm.peak) g_xm.peak = g_xm.live;
    return b + 1;
}
static void xm_free(void *p) {
    if (!p) return;
    XmBlk *b = (XmBlk *)p - 1;
    b->prev->next = b->next; b->next->prev = b->prev; g_xm.live -= b->n; free(b);
}
static void *xm_realloc(void *p, size_t n) {
    if (!p) return xm_alloc(n);
    XmBlk *b = (XmBlk *)p - 1;
    if (n <= b->n) return p;
    void *q = xm_alloc(n); memcpy(q, p, b->n); xm_free(p);
    return q;
}
static char *xm_strdup(const char *s) { size_t n = strlen(s); char *d = (char *)xm_alloc(n + 1); memcpy(d, s, n + 1); return d; }
static char *xm_strndup(const char *s, size_t n) { char *d = (char *)xm_alloc(n + 1); memcpy(d, s, n); d[n] = 0; return d; }
static void xm_free_all(void) {
    xm_list_init();
    for (XmBlk *b = g_xm.head.next; b != &g_xm.head;) { XmBlk *n = b->next; free(b); b = n; }
    g_xm.head.prev = g_xm.head.next = &g_xm.head; g_xm.live = 0;
}

/* ---- saida ---- */
static struct { char *p; size_t n, cap; int cut; } g_xo;
static void xm_p(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void xm_p(const char *fmt, ...) {
    if (g_xo.cut || !g_xo.p) return;
    va_list ap; va_start(ap, fmt);
    const int w = vsnprintf(g_xo.p + g_xo.n, g_xo.cap - g_xo.n, fmt, ap);
    va_end(ap);
    if (w < 0 || (size_t)w >= g_xo.cap - g_xo.n) {
        static const char note[] = "\n[output cut at the size limit: ask for less (smaller limit, fewer terms)]";
        if (g_xo.cap > sizeof note) { memcpy(g_xo.p + g_xo.cap - sizeof note, note, sizeof note); g_xo.n = g_xo.cap - 1; }
        g_xo.cut = 1; return;
    }
    g_xo.n += (size_t)w;
}
static void xm_ps(const char *s) { xm_p("%s", s); }

/* texto que cresce, para montar resultados antes de imprimir */
typedef struct { char *p; size_t n, cap; } XmS;
static void xs_add(XmS *s, const char *t, size_t n) {
    if (s->n + n + 1 > s->cap) { size_t c = s->cap ? s->cap * 2 : 128; while (c < s->n + n + 1) c *= 2; s->p = (char *)xm_realloc(s->p, c); s->cap = c; }
    memcpy(s->p + s->n, t, n); s->n += n; s->p[s->n] = 0;
}
static void xs_puts(XmS *s, const char *t) { xs_add(s, t, strlen(t)); }
static void xs_printf(XmS *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void xs_printf(XmS *s, const char *fmt, ...) {
    char tmp[512]; va_list ap; va_start(ap, fmt); int w = vsnprintf(tmp, sizeof tmp, fmt, ap); va_end(ap);
    if (w < 0) return;
    if ((size_t)w < sizeof tmp) { xs_add(s, tmp, (size_t)w); return; }
    char *big = (char *)xm_alloc((size_t)w + 1); va_start(ap, fmt); vsnprintf(big, (size_t)w + 1, fmt, ap); va_end(ap);
    xs_add(s, big, (size_t)w); xm_free(big);
}
static const char *xs_str(XmS *s) { return s->p ? s->p : ""; }

/* ---- JSON: arvore pequena dos argumentos (numeros ficam como texto, para virarem inteiros exatos) ---- */
enum { XJ_NULL, XJ_BOOL, XJ_NUM, XJ_STR, XJ_ARR, XJ_OBJ };
typedef struct XJ { int t; char *s; int n; struct XJ **v; char **k; } XJ;
static const char *xj_ws(const char *p, const char *e) { while (p < e && isspace((unsigned char)*p)) p++; return p; }
static XJ *xj_parse(const char **pp, const char *e, int depth);
static char *xj_string(const char **pp, const char *e) {
    const char *p = *pp + 1; XmS s = {0};
    while (p < e && *p != '"') {
        if (*p == '\\' && p + 1 < e) {
            p++;
            char c = *p;
            if (c == 'n') xs_add(&s, "\n", 1); else if (c == 't') xs_add(&s, "\t", 1); else if (c == 'r') xs_add(&s, "\r", 1);
            else if (c == 'b' || c == 'f') {}
            else if (c == 'u' && p + 4 < e) {
                char h[5] = {p[1], p[2], p[3], p[4], 0}; unsigned cp = (unsigned)strtoul(h, NULL, 16); p += 4;
                char u[4]; int k = 0;
                if (cp < 0x80) u[k++] = (char)cp;
                else if (cp < 0x800) { u[k++] = (char)(0xC0 | (cp >> 6)); u[k++] = (char)(0x80 | (cp & 63)); }
                else { u[k++] = (char)(0xE0 | (cp >> 12)); u[k++] = (char)(0x80 | ((cp >> 6) & 63)); u[k++] = (char)(0x80 | (cp & 63)); }
                xs_add(&s, u, (size_t)k);
            } else xs_add(&s, &c, 1);
            p++; continue;
        }
        xs_add(&s, p, 1); p++;
    }
    *pp = p < e ? p + 1 : p;
    if (!s.p) return xm_strdup("");
    return s.p;
}
static XJ *xj_new(int t) { XJ *j = (XJ *)xm_alloc(sizeof *j); j->t = t; return j; }
static void xj_push(XJ *j, char *k, XJ *v) {
    if ((j->n & 7) == 0) { j->v = (XJ **)xm_realloc(j->v, sizeof(XJ *) * (size_t)(j->n + 8)); j->k = (char **)xm_realloc(j->k, sizeof(char *) * (size_t)(j->n + 8)); }
    j->k[j->n] = k; j->v[j->n++] = v;
}
static XJ *xj_parse(const char **pp, const char *e, int depth) {
    const char *p = xj_ws(*pp, e);
    if (p >= e || depth > 60) { *pp = p; return NULL; }
    XJ *j = NULL;
    if (*p == '{' || *p == '[') {
        const int obj = *p == '{'; j = xj_new(obj ? XJ_OBJ : XJ_ARR); p++;
        for (;;) {
            p = xj_ws(p, e);
            if (p < e && *p == (obj ? '}' : ']')) { p++; break; }
            if (p >= e) break;
            char *k = NULL;
            if (obj) {
                if (*p != '"') break;
                k = xj_string(&p, e); p = xj_ws(p, e);
                if (p < e && *p == ':') p++;
            }
            XJ *v = xj_parse(&p, e, depth + 1);
            if (!v) break;
            xj_push(j, k, v);
            p = xj_ws(p, e);
            if (p < e && *p == ',') p++;
        }
    } else if (*p == '"') { j = xj_new(XJ_STR); j->s = xj_string(&p, e); }
    else if (!strncmp(p, "true", 4) || !strncmp(p, "false", 5)) { j = xj_new(XJ_BOOL); j->n = *p == 't'; p += *p == 't' ? 4 : 5; }
    else if (!strncmp(p, "null", 4)) { j = xj_new(XJ_NULL); p += 4; }
    else {
        const char *q = p; while (q < e && *q != ',' && *q != '}' && *q != ']' && !isspace((unsigned char)*q)) q++;
        if (q == p) { *pp = p; return NULL; }
        j = xj_new(XJ_NUM); j->s = xm_strndup(p, (size_t)(q - p)); p = q;
    }
    *pp = p; return j;
}
static XJ *xj_get(const XJ *o, const char *k) {
    if (!o || o->t != XJ_OBJ) return NULL;
    for (int i = 0; i < o->n; i++) if (o->k[i] && !strcmp(o->k[i], k)) return o->v[i];
    return NULL;
}
/* texto de um valor simples (texto ou numero); NULL para o resto */
static const char *xj_text(const XJ *j) { return j && (j->t == XJ_STR || j->t == XJ_NUM) ? j->s : NULL; }

/* argumentos do pedido: chave no primeiro nivel ou dentro de "input" (texto com JSON dentro tambem vale) */
static XJ *g_xargs, *g_xin;
static XJ *xa(const char *k) {
    XJ *v = xj_get(g_xargs, k);
    if (!v || v->t == XJ_NULL) v = xj_get(g_xin, k);
    return v && v->t != XJ_NULL ? v : NULL;
}
static const char *xa_str(const char *k, const char *def) { const char *t = xj_text(xa(k)); return t ? t : def; }
static long long xa_int(const char *k, long long def) {
    XJ *v = xa(k);
    if (!v) return def;
    if (v->t == XJ_BOOL) return v->n;
    const char *t = xj_text(v); if (!t || !*t) return def;
    char *e; long long x = strtoll(t, &e, 10);
    if (*e && *e != '.') xm_fail("argument %s must be an integer, got \"%s\". Pass a plain integer.", k, t);
    return x;
}
static double xa_num(const char *k, double def) {
    const char *t = xj_text(xa(k)); if (!t || !*t) return def;
    char *e; double x = strtod(t, &e);
    if (e == t) xm_fail("argument %s must be a number, got \"%s\".", k, t);
    return x;
}
static int xa_flag(const char *k) {
    XJ *v = xa(k); if (!v) return 0;
    if (v->t == XJ_BOOL) return v->n;
    const char *t = xj_text(v); return t && (!strcmp(t, "1") || !strcasecmp(t, "true") || !strcasecmp(t, "yes"));
}
/* o texto principal: expr, ou um dos nomes alternativos */
static const char *xa_main(const char *const *names) {
    for (int i = 0; names[i]; i++) { const char *t = xa_str(names[i], NULL); if (t && *t) return t; }
    return NULL;
}
static const char *xa_need(const char *k, const char *what) {
    const char *t = xa_str(k, NULL);
    if (!t || !*t) xm_fail("missing %s: pass %s (%s).", k, k, what);
    return t;
}
static double *xj_dvec(const XJ *j, int *n) {
    *n = 0;
    if (!j) return NULL;
    double *v = NULL; int c = 0;
    if (j->t == XJ_ARR) {
        v = (double *)xm_alloc(sizeof *v * (size_t)(j->n + 1));
        for (int i = 0; i < j->n; i++) {
            const char *t = xj_text(j->v[i]);
            if (!t) xm_fail("expected a list of numbers; item %d is not a number.", i);
            if (strchr(t, '/')) { char *e; double a = strtod(t, &e); double b = strtod(e + 1, NULL); v[c++] = b ? a / b : 0; }
            else v[c++] = strtod(t, NULL);
        }
    } else if (xj_text(j)) {
        const char *t = xj_text(j); v = (double *)xm_alloc(sizeof *v * (strlen(t) + 2));
        for (const char *p = t; *p;) {
            while (*p && !(isdigit((unsigned char)*p) || *p == '-' || *p == '.')) p++;
            if (!*p) break;
            char *e; v[c++] = strtod(p, &e); if (e == p) break; p = e;
        }
    }
    *n = c; return v;
}
/* gerador pseudoaleatorio deterministico (testes reproduziveis): xorshift64* */
static uint64_t g_xm_rng = 0x9E3779B97F4A7C15ull;
static uint64_t xm_rand(void) { uint64_t x = g_xm_rng; x ^= x >> 12; x ^= x << 25; x ^= x >> 27; g_xm_rng = x; return x * 2685821657736338717ull; }
static double xm_randd(void) { return (double)(xm_rand() >> 11) * (1.0 / 9007199254740992.0); }
