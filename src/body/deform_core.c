/* ---------- body/deform_core.c: base da deformacao de corpos (docs/body/deform.md) ----------
 * Vetores, quaternios, matrizes 3x4, alocador do pedido (tudo solto no fim, erro volta por longjmp), JSON em arvore, texto.
 * Metros, segundos, quilos; Y para cima, +Z e a frente do corpo e +X e o lado esquerdo dele (glTF 2.0).
 * Nada aqui depende do resto do katana: o modulo compila sozinho (tools/deformtest/build.sh). */
#include <ctype.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>

#define BD_PI 3.14159265358979323846
#define BD_K 8                              /* influencias por vertice na leitura (JOINTS_0 e JOINTS_1); a escrita usa 4 */

/* ----- memoria e erro do pedido ----- */
typedef struct BdBlk { struct BdBlk *prev, *next; size_t n, pad; } BdBlk;
static struct { BdBlk head; int init, armed; size_t live, cap; double t0, limit; jmp_buf jb; char err[300], next[200]; unsigned rng; } g_bd;

static double bd_now(void) { return (double)clock() / CLOCKS_PER_SEC; }
/* next: a proxima acao concreta, com um valor que funciona (contrato do estudio); fmt: o que esta errado */
static void bd_fail(const char *next, const char *fmt, ...) __attribute__((noreturn, format(printf, 2, 3)));
static void bd_fail(const char *next, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(g_bd.err, sizeof g_bd.err, fmt, ap); va_end(ap);
    snprintf(g_bd.next, sizeof g_bd.next, "%s", next);
    if (g_bd.armed) longjmp(g_bd.jb, 1);
    fprintf(stderr, "body: %s\n", g_bd.err); abort();
}
static void bd_tick(const char *stage) {
    if (g_bd.limit > 0 && bd_now() - g_bd.t0 > g_bd.limit) bd_fail("set \"cell\":0.03 or remove \"simulate\"", "time limit of %.0f s of CPU reached during %s", g_bd.limit, stage);
}
static void *bd_alloc(size_t n) {           /* sempre zerado */
    if (!g_bd.init) { g_bd.head.prev = g_bd.head.next = &g_bd.head; g_bd.init = 1; }
    if (g_bd.cap && (n > g_bd.cap || g_bd.live + n > g_bd.cap)) bd_fail("set \"cell\":0.03", "memory limit of %zu MB reached", g_bd.cap >> 20);
    BdBlk *b = calloc(1, sizeof *b + n);
    if (!b) bd_fail("set \"cell\":0.03", "out of memory (%zu bytes)", n);
    b->n = n; b->next = g_bd.head.next; b->prev = &g_bd.head; b->next->prev = b; g_bd.head.next = b; g_bd.live += n;
    return b + 1;
}
static void bd_free(void *p) {
    if (!p) return;
    BdBlk *b = (BdBlk *)p - 1; b->prev->next = b->next; b->next->prev = b->prev; g_bd.live -= b->n; free(b);
}
static void bd_free_all(void) { if (g_bd.init) while (g_bd.head.next != &g_bd.head) bd_free(g_bd.head.next + 1); }
static void *bd_realloc(void *p, size_t n) {
    if (!p) return bd_alloc(n);
    const size_t o = ((BdBlk *)p - 1)->n; void *q = bd_alloc(n);
    memcpy(q, p, o < n ? o : n); bd_free(p); return q;
}
#define BD_NEW(T, n) ((T *)bd_alloc(sizeof(T) * (size_t)((n) > 0 ? (n) : 1)))
#define BD_PUSH(arr, n, cap) do { if ((n) >= (cap)) { (cap) = (cap) ? (cap) * 2 : 64; (arr) = bd_realloc((arr), sizeof *(arr) * (size_t)(cap)); } } while (0)

/* sorteio deterministico (xorshift32): o mesmo pedido da sempre os mesmos bytes */
static double bd_rand(void) { unsigned x = g_bd.rng ? g_bd.rng : 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; g_bd.rng = x; return (x >> 1) / 2147483648.0; }
static double bd_hash01(unsigned a) { a ^= a >> 16; a *= 0x7feb352du; a ^= a >> 15; a *= 0x846ca68bu; a ^= a >> 16; return (a >> 1) / 2147483648.0; }
static double bd_clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static double bd_smooth(double a, double b, double x) { const double t = bd_clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static int bd_finite(double x) { uint64_t b; memcpy(&b, &x, 8); return (b & 0x7ff0000000000000ull) != 0x7ff0000000000000ull; }

/* ----- vetor ----- */
typedef struct { double x, y, z; } BdV;
static inline BdV bv(double x, double y, double z) { return (BdV){x, y, z}; }
static inline BdV bv_add(BdV a, BdV b) { return bv(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline BdV bv_sub(BdV a, BdV b) { return bv(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline BdV bv_mul(BdV a, double s) { return bv(a.x * s, a.y * s, a.z * s); }
static inline BdV bv_mad(BdV a, BdV b, double s) { return bv(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline double bv_dot(BdV a, BdV b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline BdV bv_cross(BdV a, BdV b) { return bv(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline double bv_len(BdV a) { return sqrt(bv_dot(a, a)); }
static inline double bv_dist(BdV a, BdV b) { return bv_len(bv_sub(a, b)); }
static inline BdV bv_lerp(BdV a, BdV b, double t) { return bv(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static inline BdV bv_norm(BdV a) { const double l = bv_len(a); return l > 1e-30 ? bv_mul(a, 1 / l) : bv(0, 1, 0); }
static BdV bv_perp(BdV a) { return bv_norm(bv_cross(a, fabs(a.x) < 0.6 * bv_len(a) ? bv(1, 0, 0) : bv(0, 1, 0))); }
static inline double *bv_at(BdV *a, int k) { return k == 0 ? &a->x : k == 1 ? &a->y : &a->z; }

/* ----- quaternio (w, x, y, z) ----- */
typedef struct { double w, x, y, z; } BdQ;
static inline BdQ bq(double w, double x, double y, double z) { return (BdQ){w, x, y, z}; }
static inline BdQ bq_mul(BdQ a, BdQ b) {
    return bq(a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
              a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w);
}
static inline BdQ bq_conj(BdQ a) { return bq(a.w, -a.x, -a.y, -a.z); }
static inline double bq_dot(BdQ a, BdQ b) { return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z; }
static inline BdQ bq_mad(BdQ a, BdQ b, double s) { return bq(a.w + b.w * s, a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline BdQ bq_norm(BdQ a) { const double l = sqrt(bq_dot(a, a)); return l > 1e-30 ? bq(a.w / l, a.x / l, a.y / l, a.z / l) : bq(1, 0, 0, 0); }
static inline BdV bq_rot(BdQ q, BdV v) {
    const BdV u = bv(q.x, q.y, q.z), t = bv_mul(bv_cross(u, v), 2);
    return bv_add(bv_mad(v, t, q.w), bv_cross(u, t));
}
static BdQ bq_axis(BdV ax, double ang) { ax = bv_norm(ax); const double s = sin(ang / 2); return bq(cos(ang / 2), ax.x * s, ax.y * s, ax.z * s); }
static BdQ bq_slerp(BdQ a, BdQ b, double t) {
    double d = bq_dot(a, b); if (d < 0) { b = bq(-b.w, -b.x, -b.y, -b.z); d = -d; }
    if (d > 0.9995) return bq_norm(bq_mad(bq(a.w * (1 - t), a.x * (1 - t), a.y * (1 - t), a.z * (1 - t)), b, t));
    const double th = acos(d), s = sin(th), u = sin((1 - t) * th) / s, v = sin(t * th) / s;
    return bq_norm(bq(a.w * u + b.w * v, a.x * u + b.x * v, a.y * u + b.y * v, a.z * u + b.z * v));
}
static BdQ bq_between(BdV a, BdV b) {       /* menor rotacao que leva a em b (unitarios) */
    const double d = bv_dot(a, b);
    if (d < -0.999999) { const BdV p = bv_perp(a); return bq(0, p.x, p.y, p.z); }
    const BdV c = bv_cross(a, b); return bq_norm(bq(1 + d, c.x, c.y, c.z));
}

/* ----- matriz afim 3x4, por linhas ----- */
typedef struct { double m[12]; } BdM;
static BdM bm_id(void) { return (BdM){{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}}; }
static BdM bm_mul(const BdM *a, const BdM *b) {
    BdM r;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++)
        r.m[i * 4 + j] = a->m[i * 4] * b->m[j] + a->m[i * 4 + 1] * b->m[4 + j] + a->m[i * 4 + 2] * b->m[8 + j] + (j == 3 ? a->m[i * 4 + 3] : 0);
    return r;
}
static inline BdV bm_dir(const BdM *a, BdV p) {
    const double *m = a->m;
    return bv(m[0] * p.x + m[1] * p.y + m[2] * p.z, m[4] * p.x + m[5] * p.y + m[6] * p.z, m[8] * p.x + m[9] * p.y + m[10] * p.z);
}
static inline BdV bm_pt(const BdM *a, BdV p) { return bv_add(bm_dir(a, p), bv(a->m[3], a->m[7], a->m[11])); }
static inline BdV bm_tdir(const BdM *a, BdV p) {          /* transposta vezes vetor */
    const double *m = a->m;
    return bv(m[0] * p.x + m[4] * p.y + m[8] * p.z, m[1] * p.x + m[5] * p.y + m[9] * p.z, m[2] * p.x + m[6] * p.y + m[10] * p.z);
}
static double bm_det(const BdM *a) {
    const double *m = a->m;
    return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
}
static int bm_inv(const BdM *a, BdM *r) {
    const double *m = a->m, d = bm_det(a);
    if (fabs(d) < 1e-9) { *r = bm_id(); return 0; }
    const double k = 1 / d;
    r->m[0] = (m[5] * m[10] - m[6] * m[9]) * k; r->m[1] = (m[2] * m[9] - m[1] * m[10]) * k; r->m[2] = (m[1] * m[6] - m[2] * m[5]) * k;
    r->m[4] = (m[6] * m[8] - m[4] * m[10]) * k; r->m[5] = (m[0] * m[10] - m[2] * m[8]) * k; r->m[6] = (m[2] * m[4] - m[0] * m[6]) * k;
    r->m[8] = (m[4] * m[9] - m[5] * m[8]) * k; r->m[9] = (m[1] * m[8] - m[0] * m[9]) * k; r->m[10] = (m[0] * m[5] - m[1] * m[4]) * k;
    for (int i = 0; i < 3; i++) r->m[i * 4 + 3] = -(r->m[i * 4] * m[3] + r->m[i * 4 + 1] * m[7] + r->m[i * 4 + 2] * m[11]);
    return 1;
}
static BdM bm_trs(BdV t, BdQ q, BdV s) {
    BdM r; const BdV a = bv_mul(bq_rot(q, bv(1, 0, 0)), s.x), b = bv_mul(bq_rot(q, bv(0, 1, 0)), s.y), c = bv_mul(bq_rot(q, bv(0, 0, 1)), s.z);
    r.m[0] = a.x; r.m[4] = a.y; r.m[8] = a.z; r.m[1] = b.x; r.m[5] = b.y; r.m[9] = b.z; r.m[2] = c.x; r.m[6] = c.y; r.m[10] = c.z;
    r.m[3] = t.x; r.m[7] = t.y; r.m[11] = t.z; return r;
}
static BdV bm_scale(const BdM *a) { return bv(bv_len(bv(a->m[0], a->m[4], a->m[8])), bv_len(bv(a->m[1], a->m[5], a->m[9])), bv_len(bv(a->m[2], a->m[6], a->m[10]))); }
static BdQ bm_quat(const BdM *a) {          /* rotacao da matriz, com as colunas ortonormalizadas */
    BdV x = bv_norm(bv(a->m[0], a->m[4], a->m[8])), y = bv(a->m[1], a->m[5], a->m[9]);
    y = bv_norm(bv_mad(y, x, -bv_dot(x, y))); const BdV z = bv_cross(x, y);
    const double tr = x.x + y.y + z.z; BdQ q;
    if (tr > 0) { const double s = sqrt(tr + 1) * 2; q = bq(s / 4, (y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s); }
    else if (x.x > y.y && x.x > z.z) { const double s = sqrt(1 + x.x - y.y - z.z) * 2; q = bq((y.z - z.y) / s, s / 4, (y.x + x.y) / s, (z.x + x.z) / s); }
    else if (y.y > z.z) { const double s = sqrt(1 + y.y - x.x - z.z) * 2; q = bq((z.x - x.z) / s, (y.x + x.y) / s, s / 4, (z.y + y.z) / s); }
    else { const double s = sqrt(1 + z.z - x.x - y.y) * 2; q = bq((x.y - y.x) / s, (z.x + x.z) / s, (z.y + y.z) / s, s / 4); }
    return bq_norm(q);
}

/* ----- texto e bytes ----- */
typedef struct { char *p; size_t n, cap; } BdBuf;
static void bb_put(BdBuf *b, const void *s, size_t n) {
    if (b->n + n + 1 > b->cap) { size_t c = b->cap ? b->cap * 2 : 256; while (c < b->n + n + 1) c *= 2; b->p = bd_realloc(b->p, c); b->cap = c; }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void bb_str(BdBuf *b, const char *s) { bb_put(b, s, strlen(s)); }
static void bb_fmt(BdBuf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void bb_fmt(BdBuf *b, const char *fmt, ...) { char t[1200]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap); bb_str(b, t); }

/* ----- JSON em arvore ----- */
enum { BJ_NULL, BJ_BOOL, BJ_NUM, BJ_STR, BJ_ARR, BJ_OBJ };
#include "studio/asked.c"
typedef struct BdJ { int t, nv, cap; double n; char *s, *key; struct BdJ **v; } BdJ;
static BdJ *bj_new(int t) { BdJ *j = BD_NEW(BdJ, 1); j->t = t; return j; }
static char *bd_strdup(const char *s) { const size_t n = strlen(s); char *r = bd_alloc(n + 1); memcpy(r, s, n); return r; }
static BdJ *bj_num(double x) { BdJ *j = bj_new(BJ_NUM); j->n = x; return j; }
static BdJ *bj_str(const char *s) { BdJ *j = bj_new(BJ_STR); j->s = bd_strdup(s); return j; }
static BdJ *bj_bool(int v) { BdJ *j = bj_new(BJ_BOOL); j->n = v; return j; }
static BdJ *bj_push(BdJ *a, BdJ *v) { if (a->nv >= a->cap) { a->cap = a->cap ? a->cap * 2 : 4; a->v = bd_realloc(a->v, sizeof(BdJ *) * (size_t)a->cap); } a->v[a->nv++] = v; return v; }
static BdJ *bj_get(const BdJ *o, const char *k) { if (o && o->t == BJ_OBJ) for (int i = 0; i < o->nv; i++) if (!strcmp(o->v[i]->key, k)) { asked_got(k); return o->v[i]; } return NULL; }
static BdJ *bj_at(const BdJ *a, int i) { return a && a->t == BJ_ARR && i >= 0 && i < a->nv ? a->v[i] : NULL; }
static void bj_del(BdJ *o, const char *k) { for (int i = 0; i < o->nv; i++) if (!strcmp(o->v[i]->key, k)) { memmove(o->v + i, o->v + i + 1, sizeof(BdJ *) * (size_t)(o->nv - i - 1)); o->nv--; return; } }
static BdJ *bj_set(BdJ *o, const char *k, BdJ *v) { bj_del(o, k); v->key = bd_strdup(k); return bj_push(o, v); }
static BdJ *bj_need(BdJ *o, const char *k, int t) { BdJ *v = bj_get(o, k); if (v && v->t == t) return v; return bj_set(o, k, bj_new(t)); }
static double bj_d(const BdJ *o, const char *k, double def) { const BdJ *v = bj_get(o, k); return v && (v->t == BJ_NUM || v->t == BJ_BOOL) ? v->n : def; }
static int bj_i(const BdJ *o, const char *k, int def) { const double d = bj_d(o, k, def); return d > 2e9 || d < -2e9 ? def : (int)d; }
static const char *bj_s(const BdJ *o, const char *k, const char *def) { const BdJ *v = bj_get(o, k); return v && v->t == BJ_STR ? v->s : def; }
static int bj_nums(const BdJ *a, double *out, int max) { int n = 0; if (a && a->t == BJ_ARR) for (; n < a->nv && n < max; n++) { if (a->v[n]->t != BJ_NUM) return n; out[n] = a->v[n]->n; } return n; }
static BdV bj_v3(const BdJ *o, const char *k, BdV def) { double d[3]; return bj_nums(bj_get(o, k), d, 3) == 3 ? bv(d[0], d[1], d[2]) : def; }
static BdJ *bj_darr(const double *d, int n) { BdJ *a = bj_new(BJ_ARR); for (int i = 0; i < n; i++) bj_push(a, bj_num(d[i])); return a; }

typedef struct { const char *p, *e; int depth; const char *what; } BdJP;
static void bjp_ws(BdJP *j) { while (j->p < j->e && (*j->p == ' ' || *j->p == '\n' || *j->p == '\t' || *j->p == '\r')) j->p++; }
static void __attribute__((noreturn)) bjp_bad(BdJP *j, const char *m) { bd_fail("send one JSON object, like {\"kind\":\"dressed\",\"wear\":[\"shirt\"]}", "%s: invalid JSON, %s near \"%.24s\"", j->what, m, j->p < j->e ? j->p : "(end)"); }
static int bjp_hex4(BdJP *j) {
    int u = 0; if (j->e - j->p < 4) bjp_bad(j, "bad \\u escape");
    for (int k = 0; k < 4; k++, j->p++) { const char c = *j->p; const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d < 0) bjp_bad(j, "bad \\u escape"); u = u * 16 + d; }
    return u;
}
static char *bjp_string(BdJP *j) {
    BdBuf b = {0}; bb_put(&b, "", 0); j->p++;
    while (j->p < j->e && *j->p != '"') {
        if (*j->p != '\\') { const char *s = j->p; while (j->p < j->e && *j->p != '"' && *j->p != '\\') j->p++; bb_put(&b, s, (size_t)(j->p - s)); continue; }
        if (++j->p >= j->e) break;
        char c = *j->p++;
        if (c == 'u') {
            int u = bjp_hex4(j);
            if (u >= 0xD800 && u < 0xDC00 && j->e - j->p >= 6 && j->p[0] == '\\' && j->p[1] == 'u') { j->p += 2; const int l = bjp_hex4(j); u = 0x10000 + ((u - 0xD800) << 10) + ((l - 0xDC00) & 0x3ff); }
            char o[4]; int n = 0;
            if (u < 0x80) o[n++] = (char)u; else if (u < 0x800) { o[n++] = (char)(0xC0 | u >> 6); o[n++] = (char)(0x80 | (u & 63)); }
            else if (u < 0x10000) { o[n++] = (char)(0xE0 | u >> 12); o[n++] = (char)(0x80 | (u >> 6 & 63)); o[n++] = (char)(0x80 | (u & 63)); }
            else { o[n++] = (char)(0xF0 | u >> 18); o[n++] = (char)(0x80 | (u >> 12 & 63)); o[n++] = (char)(0x80 | (u >> 6 & 63)); o[n++] = (char)(0x80 | (u & 63)); }
            bb_put(&b, o, (size_t)n);
        } else { c = c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c; bb_put(&b, &c, 1); }
    }
    if (j->p >= j->e) bjp_bad(j, "unterminated string");
    j->p++; return b.p;
}
static BdJ *bjp_value(BdJP *j) {
    bjp_ws(j); if (j->p >= j->e) bjp_bad(j, "missing value");
    const char c = *j->p;
    if (c == '{' || c == '[') {
        if (++j->depth > 64) bjp_bad(j, "too deep");
        BdJ *o = bj_new(c == '{' ? BJ_OBJ : BJ_ARR); const char close = c == '{' ? '}' : ']'; j->p++; bjp_ws(j);
        if (j->p < j->e && *j->p == close) { j->p++; j->depth--; return o; }
        for (;;) {
            char *k = NULL; bjp_ws(j);
            if (c == '{') { if (j->p >= j->e || *j->p != '"') bjp_bad(j, "expected a key"); k = bjp_string(j); bjp_ws(j); if (j->p >= j->e || *j->p != ':') bjp_bad(j, "expected ':'"); j->p++; }
            BdJ *v = bjp_value(j); v->key = k; bj_push(o, v); bjp_ws(j);
            if (j->p < j->e && *j->p == ',') { j->p++; continue; }
            if (j->p < j->e && *j->p == close) { j->p++; j->depth--; return o; }
            bjp_bad(j, "expected ',' or the closing bracket");
        }
    }
    if (c == '"') { BdJ *s = bj_new(BJ_STR); s->s = bjp_string(j); return s; }
    if (j->e - j->p >= 4 && !strncmp(j->p, "true", 4)) { j->p += 4; return bj_bool(1); }
    if (j->e - j->p >= 5 && !strncmp(j->p, "false", 5)) { j->p += 5; return bj_bool(0); }
    if (j->e - j->p >= 4 && !strncmp(j->p, "null", 4)) { j->p += 4; return bj_new(BJ_NULL); }
    char t[64]; int n = 0;
    while (j->p + n < j->e && n < 63 && j->p[n] && strchr("+-0123456789.eE", j->p[n])) { t[n] = j->p[n]; n++; }
    t[n] = 0; char *end; const double d = strtod(t, &end);
    if (!n || *end || !bd_finite(d)) bjp_bad(j, "bad number");
    j->p += n; return bj_num(d);
}
static BdJ *bj_parse(const char *s, size_t n, const char *what) { BdJP j = {s, s + n, 0, what}; BdJ *v = bjp_value(&j); bjp_ws(&j); if (j.p < j.e && *j.p) bjp_bad(&j, "text after the value"); return v; }
static void bj_quote(BdBuf *b, const char *s) {
    bb_put(b, "\"", 1);
    for (; *s; s++) { const unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') { bb_put(b, "\\", 1); bb_put(b, s, 1); } else if (c < 32) bb_fmt(b, "\\u%04x", c); else bb_put(b, s, 1); }
    bb_put(b, "\"", 1);
}
static void bj_write(BdBuf *b, const BdJ *j) {
    switch (j->t) {
        case BJ_NULL: bb_str(b, "null"); break;
        case BJ_BOOL: bb_str(b, j->n ? "true" : "false"); break;
        case BJ_NUM: if (!bd_finite(j->n)) bd_fail("change the seed or remove \"simulate\"", "internal: a non-finite number reached the output"); if (j->n == floor(j->n) && fabs(j->n) < 1e15) bb_fmt(b, "%.0f", j->n); else bb_fmt(b, "%.9g", j->n); break;
        case BJ_STR: bj_quote(b, j->s); break;
        default: bb_str(b, j->t == BJ_OBJ ? "{" : "[");
            for (int i = 0; i < j->nv; i++) { if (i) bb_str(b, ","); if (j->t == BJ_OBJ) { bj_quote(b, j->v[i]->key); bb_str(b, ":"); } bj_write(b, j->v[i]); }
            bb_str(b, j->t == BJ_OBJ ? "}" : "]");
    }
}
