/* ---------- compute/phys_core.c: base da ferramenta Physics ----------
 * Memoria por chamada (tudo e solto no fim, tambem quando ha erro), leitura da entrada JSON, expressoes, algebra linear,
 * integrador adaptativo e minimizador. As partes phys_*.c usam so isto. Docs: docs/physics.md.
 * O programa e compilado com -ffast-math: nada aqui testa NaN por comparacao (ph_finite olha os bits). */
#include <setjmp.h>
typedef double _Complex PhC;
#define PH_C(r, i) __builtin_complex((double)(r), (double)(i))
#define PH_PI 3.14159265358979323846
typedef struct { const char *a, *z; } PhV;             /* um valor JSON dentro do texto da entrada */
typedef struct PhBlk { struct PhBlk *next; size_t n; } PhBlk;
typedef struct {
    char *out; size_t cap, n;
    jmp_buf jb; char err[400];
    PhBlk *mem; size_t used;
    PhV in;                                            /* o objeto da entrada */
    double t0, tmax;                                   /* prazo da conta, em segundos */
    uint64_t rng;
} Ph;
#define PH_MEMMAX ((size_t)768 << 20)

static double ph_clock(void) {
#ifdef _WIN32
    return (double)GetTickCount64() * 1e-3;
#else
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
#endif
}
static _Noreturn void ph_fail(Ph *p, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(p->err, sizeof p->err, fmt, ap); va_end(ap);
    longjmp(p->jb, 1);
}
static void ph_p(Ph *p, const char *fmt, ...) {
    if (p->n + 1 >= p->cap) return;
    va_list ap; va_start(ap, fmt); const int k = vsnprintf(p->out + p->n, p->cap - p->n, fmt, ap); va_end(ap);
    if (k > 0) p->n += (size_t)k < p->cap - p->n ? (size_t)k : p->cap - p->n - 1;
}
static void *ph_new(Ph *p, size_t n, size_t sz) {      /* zerado */
    if (sz && n > PH_MEMMAX / sz) ph_fail(p, "the problem is too large (memory)");
    const size_t b = n * sz + sizeof(PhBlk) + 16;
    if (p->used + b > PH_MEMMAX) ph_fail(p, "the problem is too large (over %zu MB)", PH_MEMMAX >> 20);
    PhBlk *k = (PhBlk *)calloc(1, b); if (!k) ph_fail(p, "out of memory");
    k->next = p->mem; k->n = b; p->mem = k; p->used += b;
    return (char *)k + ((sizeof(PhBlk) + 15) & ~(size_t)15);
}
#define PH_NEW(p, T, n) ((T *)ph_new((p), (size_t)(n), sizeof(T)))
/* marca e volta: solta o que foi alocado depois da marca (lacos longos) */
static PhBlk *ph_mark(Ph *p) { return p->mem; }
static void ph_release(Ph *p, PhBlk *m) { while (p->mem != m) { PhBlk *k = p->mem; p->mem = k->next; p->used -= k->n; free(k); } }
static int ph_late(const Ph *p) { return ph_clock() - p->t0 > p->tmax; }
static void ph_deadline(Ph *p) { if (ph_late(p)) ph_fail(p, "time limit of %.0f s reached; use a smaller problem or a larger \"seconds\"", p->tmax); }
static int ph_finite(double x) { uint64_t u; memcpy(&u, &x, 8); return ((u >> 52) & 0x7ff) != 0x7ff; }
static double ph_check(Ph *p, double x, const char *what) { if (!ph_finite(x)) ph_fail(p, "%s is not a finite number (overflow or division by zero)", what); return x; }

static uint64_t ph_rand(Ph *p) { uint64_t z = (p->rng += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
static double ph_u(Ph *p) { return (double)(ph_rand(p) >> 11) * 0x1p-53; }

static inline PhC ph_conj(PhC z) { return PH_C(__real__ z, -__imag__ z); }
static inline double ph_abs2(PhC z) { return __real__ z * __real__ z + __imag__ z * __imag__ z; }
static inline double ph_cabs(PhC z) { return hypot(__real__ z, __imag__ z); }
static inline double ph_carg(PhC z) { return atan2(__imag__ z, __real__ z); }
static PhC ph_cexp(PhC z) { const double r = exp(__real__ z); return PH_C(r * cos(__imag__ z), r * sin(__imag__ z)); }
static PhC ph_csqrt(PhC z) {
    const double r = ph_cabs(z), a = __real__ z, b = __imag__ z;
    if (r == 0) return 0;
    const double u = sqrt((r + fabs(a)) / 2), v = b / (2 * u);
    return a >= 0 ? PH_C(u, v) : PH_C(fabs(v), b < 0 ? -u : u);
}
static void ph_pc(Ph *p, PhC z) {      /* complexo legivel */
    double r = __real__ z, i = __imag__ z;
    if (fabs(r) < 5e-13) r = 0;
    if (fabs(i) < 5e-13) i = 0;
    if (i == 0) ph_p(p, "%.8g", r); else if (r == 0) ph_p(p, "%.8gi", i); else ph_p(p, "%.8g%+.8gi", r, i);
}
static double ph_zap(double x, double scale) { return fabs(x) < 1e-13 * (fabs(scale) + 1e-300) ? 0 : x; }

/* ---------- expressoes: texto -> pilha; usadas em potenciais, equacoes de movimento e numeros escritos como "pi/2" ---------- */
enum { PX_NUM, PX_VAR, PX_ADD, PX_SUB, PX_MUL, PX_DIV, PX_POW, PX_NEG, PX_F1, PX_F2 };
typedef struct { int op, arg; double v; } PhIns;
typedef struct { PhIns *c; int n; } PhExpr;
#define PX_MAX 400
static double ph_f_step(double x) { return x > 0 ? 1 : x < 0 ? 0 : 0.5; }
static double ph_f_sign(double x) { return (x > 0) - (x < 0); }
static double ph_f_min(double a, double b) { return a < b ? a : b; }
static double ph_f_max(double a, double b) { return a > b ? a : b; }
static const struct { const char *name; double (*f)(double); } PX_FN1[] = {
    {"sin", sin}, {"cos", cos}, {"tan", tan}, {"asin", asin}, {"acos", acos}, {"atan", atan}, {"sinh", sinh}, {"cosh", cosh}, {"tanh", tanh},
    {"exp", exp}, {"log", log}, {"ln", log}, {"log10", log10}, {"sqrt", sqrt}, {"abs", fabs}, {"erf", erf}, {"floor", floor}, {"step", ph_f_step}, {"sign", ph_f_sign},
};
static const struct { const char *name; double (*f)(double, double); } PX_FN2[] = { {"atan2", atan2}, {"pow", pow}, {"min", ph_f_min}, {"max", ph_f_max}, {"hypot", hypot} };
typedef struct { Ph *p; const char *s, *all; PhIns *c; int n, depth, sp; const char *const *vars; int nv; const char *const *pn; const double *pv; int np; } PhXp;
static void px_emit(PhXp *x, int op, int arg, double v) { if (x->n >= PX_MAX) ph_fail(x->p, "expression too long"); x->c[x->n++] = (PhIns){op, arg, v}; }
static void px_ws(PhXp *x) { while (isspace((unsigned char)*x->s)) x->s++; }
static void px_sum(PhXp *x);
static void px_unary(PhXp *x);
static _Noreturn void px_bad(PhXp *x) { ph_fail(x->p, "cannot read the expression '%.120s' near '%.20s'", x->all, x->s); }
static void px_atom(PhXp *x) {
    if (++x->depth > 60) ph_fail(x->p, "expression nested too deep");
    px_ws(x);
    if (*x->s == '(') { x->s++; px_sum(x); px_ws(x); if (*x->s != ')') px_bad(x); x->s++; }
    else if (isdigit((unsigned char)*x->s) || *x->s == '.') {
        char *e; const double v = strtod(x->s, &e); if (e == x->s) px_bad(x);
        x->s = e; px_emit(x, PX_NUM, 0, v);
    } else if (isalpha((unsigned char)*x->s) || *x->s == '_') {
        const char *b = x->s; while (isalnum((unsigned char)*x->s) || *x->s == '_') x->s++;
        const size_t l = (size_t)(x->s - b); px_ws(x);
        if (*x->s == '(') {
            for (size_t i = 0; i < sizeof PX_FN1 / sizeof *PX_FN1; i++) if (strlen(PX_FN1[i].name) == l && !memcmp(PX_FN1[i].name, b, l)) {
                x->s++; px_sum(x); px_ws(x); if (*x->s != ')') px_bad(x);
                x->s++; px_emit(x, PX_F1, (int)i, 0); x->depth--; return;
            }
            for (size_t i = 0; i < sizeof PX_FN2 / sizeof *PX_FN2; i++) if (strlen(PX_FN2[i].name) == l && !memcmp(PX_FN2[i].name, b, l)) {
                x->s++; px_sum(x); px_ws(x); if (*x->s != ',') px_bad(x);
                x->s++; px_sum(x); px_ws(x); if (*x->s != ')') px_bad(x);
                x->s++; px_emit(x, PX_F2, (int)i, 0); x->depth--; return;
            }
            ph_fail(x->p, "unknown function '%.*s' in '%.120s'", (int)l, b, x->all);
        }
        for (int i = 0; i < x->nv; i++) if (strlen(x->vars[i]) == l && !memcmp(x->vars[i], b, l)) { px_emit(x, PX_VAR, i, 0); x->depth--; return; }
        for (int i = 0; i < x->np; i++) if (strlen(x->pn[i]) == l && !memcmp(x->pn[i], b, l)) { px_emit(x, PX_NUM, 0, x->pv[i]); x->depth--; return; }
        if (l == 2 && !memcmp(b, "pi", 2)) px_emit(x, PX_NUM, 0, PH_PI);
        else if (l == 1 && *b == 'e') px_emit(x, PX_NUM, 0, 2.71828182845904523536);
        else ph_fail(x->p, "unknown name '%.*s' in '%.120s'", (int)l, b, x->all);
    } else px_bad(x);
    x->depth--;
}
static void px_pow(PhXp *x) {
    px_atom(x); px_ws(x);
    if (*x->s == '^' || (x->s[0] == '*' && x->s[1] == '*')) { x->s += *x->s == '^' ? 1 : 2; px_unary(x); px_emit(x, PX_POW, 0, 0); }
}
static void px_unary(PhXp *x) {
    px_ws(x);
    if (++x->depth > 60) ph_fail(x->p, "expression nested too deep");
    if (*x->s == '-') { x->s++; px_unary(x); px_emit(x, PX_NEG, 0, 0); } else if (*x->s == '+') { x->s++; px_unary(x); } else px_pow(x);
    x->depth--;
}
static void px_term(PhXp *x) {
    px_unary(x);
    for (;;) {
        px_ws(x);
        if (*x->s == '*' && x->s[1] != '*') { x->s++; px_unary(x); px_emit(x, PX_MUL, 0, 0); }
        else if (*x->s == '/') { x->s++; px_unary(x); px_emit(x, PX_DIV, 0, 0); }
        else return;
    }
}
static void px_sum(PhXp *x) {
    px_term(x);
    for (;;) {
        px_ws(x);
        if (*x->s == '+') { x->s++; px_term(x); px_emit(x, PX_ADD, 0, 0); }
        else if (*x->s == '-') { x->s++; px_term(x); px_emit(x, PX_SUB, 0, 0); }
        else return;
    }
}
static PhExpr ph_compile(Ph *p, const char *s, const char *const *vars, int nv, const char *const *pn, const double *pv, int np) {
    PhXp x = {p, s, s, PH_NEW(p, PhIns, PX_MAX), 0, 0, 0, vars, nv, pn, pv, np};
    px_sum(&x); px_ws(&x); if (*x.s) px_bad(&x);
    return (PhExpr){x.c, x.n};
}
static double ph_eval(const PhExpr *e, const double *vars) {
    double st[PX_MAX / 2 + 4]; int n = 0;
    for (int i = 0; i < e->n; i++) {
        const PhIns *c = &e->c[i];
        switch (c->op) {
            case PX_NUM: st[n++] = c->v; break;
            case PX_VAR: st[n++] = vars[c->arg]; break;
            case PX_ADD: n--; st[n - 1] += st[n]; break;
            case PX_SUB: n--; st[n - 1] -= st[n]; break;
            case PX_MUL: n--; st[n - 1] *= st[n]; break;
            case PX_DIV: n--; st[n - 1] /= st[n]; break;
            case PX_POW: n--; st[n - 1] = st[n] == 2 ? st[n - 1] * st[n - 1] : pow(st[n - 1], st[n]); break;
            case PX_NEG: st[n - 1] = -st[n - 1]; break;
            case PX_F1: st[n - 1] = PX_FN1[c->arg].f(st[n - 1]); break;
            default: n--; st[n - 1] = PX_FN2[c->arg].f(st[n - 1], st[n]);
        }
    }
    return st[0];
}

/* ---------- entrada JSON ---------- */
static PhV ph_trim(PhV v) { while (v.a < v.z && isspace((unsigned char)*v.a)) v.a++; while (v.z > v.a && isspace((unsigned char)v.z[-1])) v.z--; return v; }
static int ph_get(PhV o, const char *key, PhV *v) {
    if (o.a >= o.z || *o.a != '{') return 0;
    const size_t kl = strlen(key);
    for (const char *q = o.a + 1; q < o.z;) {
        while (q < o.z && (isspace((unsigned char)*q) || *q == ',')) q++;
        if (q >= o.z || *q != '"') return 0;
        const char *ks = q + 1, *ke = ct_skip(q, o.z); if (!ke) return 0;
        q = ke; while (q < o.z && (isspace((unsigned char)*q) || *q == ':')) q++;
        const char *e = ct_skip(q, o.z); if (!e || e == q) return 0;
        if ((size_t)(ke - 1 - ks) == kl && !memcmp(ks, key, kl)) { *v = (PhV){q, e}; return !(e - q == 4 && !memcmp(q, "null", 4)); }
        q = e;
    }
    return 0;
}
/* pares chave: valor de um objeto (keys na memoria da chamada) */
static int ph_pairs(Ph *p, PhV o, char ***keys, PhV **vals) {
    if (o.a >= o.z || *o.a != '{') ph_fail(p, "expected a JSON object at '%.*s'", (int)(o.z - o.a < 40 ? o.z - o.a : 40), o.a);
    int cap = 1; for (const char *q = o.a; q < o.z; q++) cap += *q == ':';
    *keys = PH_NEW(p, char *, cap); *vals = PH_NEW(p, PhV, cap);
    int n = 0;
    for (const char *q = o.a + 1; q < o.z && n < cap;) {
        while (q < o.z && (isspace((unsigned char)*q) || *q == ',')) q++;
        if (q >= o.z || *q != '"') break;
        const char *ke = ct_skip(q, o.z); if (!ke) break;
        char *k = PH_NEW(p, char, ke - q); memcpy(k, q + 1, (size_t)(ke - q - 2));
        q = ke; while (q < o.z && (isspace((unsigned char)*q) || *q == ':')) q++;
        const char *e = ct_skip(q, o.z); if (!e || e == q) break;
        (*keys)[n] = k; (*vals)[n++] = (PhV){q, e}; q = e;
    }
    return n;
}
static PhV *ph_items(Ph *p, PhV v, int *n, const char *what) {
    if (v.a >= v.z || *v.a != '[') ph_fail(p, "%s must be an array", what);
    int cap = 1, k = 0; for (const char *q = v.a; q < v.z; q++) cap += *q == ',';
    PhV *it = PH_NEW(p, PhV, cap);
    for (const char *q = v.a + 1; q < v.z && k < cap;) {
        while (q < v.z && (isspace((unsigned char)*q) || *q == ',')) q++;
        if (q >= v.z || *q == ']') break;
        const char *e = ct_skip(q, v.z); if (!e || e == q) ph_fail(p, "%s: broken JSON array", what);
        it[k++] = (PhV){q, e}; q = e;
    }
    *n = k; return it;
}
static char *ph_text(Ph *p, PhV v) {      /* texto (ou o proprio numero como texto) */
    if (v.a < v.z && *v.a == '"') { char *t = ct_unquote(v.a, v.z, NULL), *o = PH_NEW(p, char, strlen(t) + 1); strcpy(o, t); free(t); return o; }
    char *o = PH_NEW(p, char, v.z - v.a + 1); memcpy(o, v.a, (size_t)(v.z - v.a)); return o;
}
static double ph_dbl(Ph *p, PhV v, const char *what) {
    if (v.a < v.z && *v.a == '"') {
        const char *t = ph_text(p, v); const PhExpr e = ph_compile(p, t, NULL, 0, NULL, NULL, 0);
        return ph_check(p, ph_eval(&e, NULL), what);
    }
    char b[80]; snprintf(b, sizeof b, "%.*s", (int)(v.z - v.a < 79 ? v.z - v.a : 79), v.a);
    char *e; const double x = strtod(b, &e);
    if (e == b || *e || !(isdigit((unsigned char)*b) || *b == '-' || *b == '.' || *b == '+')) ph_fail(p, "%s must be a number, got '%.40s'", what, b);
    return ph_check(p, x, what);
}
static PhC ph_cx(Ph *p, PhV v, const char *what) {     /* numero, [re, im], ou "a+bi" */
    if (v.a < v.z && *v.a == '[') {
        int n; PhV *it = ph_items(p, v, &n, what); if (n != 2) ph_fail(p, "%s: a complex number is [re, im]", what);
        return PH_C(ph_dbl(p, it[0], what), ph_dbl(p, it[1], what));
    }
    if (v.a < v.z && *v.a == '"') {
        const char *t = ph_text(p, v); const size_t l = strlen(t);
        if (l && (t[l - 1] == 'i' || t[l - 1] == 'j') && !(l > 1 && t[l - 2] == 'p')) {      /* "pi" e o numero; o resto termina em i ou j */
            const char *vn[] = {"i", "j"}; const PhExpr e = ph_compile(p, t[l - 1] == 'i' && l > 1 && (isdigit((unsigned char)t[l - 2]) || t[l - 2] == '.') ? ({ char *u = PH_NEW(p, char, l + 3); memcpy(u, t, l - 1); u[l - 1] = '*'; u[l] = 'i'; u; }) : t, vn, 2, NULL, NULL, 0);
            const double z[2] = {0, 0}, o[2] = {1, 1}; const double r = ph_eval(&e, z);      /* afim em i: parte real em 0, imaginaria pela diferenca */
            return PH_C(ph_check(p, r, what), ph_check(p, ph_eval(&e, o) - r, what));
        }
    }
    return PH_C(ph_dbl(p, v, what), 0);
}
static int ph_has(Ph *p, const char *k) { PhV v; return ph_get(p->in, k, &v); }
static double ph_numo(Ph *p, PhV o, const char *k, double def) { PhV v; return ph_get(o, k, &v) ? ph_dbl(p, v, k) : def; }
static double ph_num(Ph *p, const char *k, double def) { return ph_numo(p, p->in, k, def); }
static double ph_need(Ph *p, const char *k) { if (!ph_has(p, k)) ph_fail(p, "missing \"%s\"", k); return ph_num(p, k, 0); }
static double ph_pos(Ph *p, const char *k, double def) {      /* positivo; def <= 0 = obrigatorio */
    const double x = def > 0 ? ph_num(p, k, def) : ph_need(p, k);
    if (!(x > 0)) ph_fail(p, "\"%s\" must be positive", k);
    return x;
}
static int ph_int(Ph *p, const char *k, int def, int lo, int hi) {
    const double x = ph_num(p, k, def);
    if (x != floor(x) || x < lo || x > hi) ph_fail(p, "\"%s\" must be an integer from %d to %d", k, lo, hi);
    return (int)x;
}
static int ph_flag(Ph *p, const char *k, int def) { PhV v; if (!ph_get(p->in, k, &v)) return def; if (*v.a == '"') v.a++; return *v.a == 't' || *v.a == 'T' || *v.a == '1'; }
static const char *ph_str(Ph *p, const char *k, const char *def) { PhV v; return ph_get(p->in, k, &v) ? ph_text(p, v) : def; }
static double *ph_vecv(Ph *p, PhV v, int *n, const char *what) {
    PhV *it = ph_items(p, v, n, what); double *x = PH_NEW(p, double, *n + 1);
    for (int i = 0; i < *n; i++) x[i] = ph_dbl(p, it[i], what);
    return x;
}
static double *ph_vec(Ph *p, const char *k, int *n) { PhV v; if (!ph_get(p->in, k, &v)) { *n = 0; return NULL; } return ph_vecv(p, v, n, k); }
static double *ph_vecn(Ph *p, PhV o, const char *k, int n, double *def) {      /* vetor de tamanho fixo */
    PhV v; if (!ph_get(o, k, &v)) { if (!def) ph_fail(p, "missing \"%s\" (array of %d numbers)", k, n); return def; }
    int m; double *x = ph_vecv(p, v, &m, k); if (m != n) ph_fail(p, "\"%s\" must have %d numbers", k, n);
    return x;
}
static PhC *ph_matv(Ph *p, PhV v, int *rows, int *cols, const char *what, int max) {      /* linhas de complexos */
    int r, c = 0; PhV *rw = ph_items(p, v, &r, what); PhC *m = NULL;
    if (!r || r > max) ph_fail(p, "%s must have 1 to %d rows", what, max);
    for (int i = 0; i < r; i++) {
        int k; PhV *it = ph_items(p, rw[i], &k, what);
        if (!i) { c = k; if (!c || c > max) ph_fail(p, "%s must have 1 to %d columns", what, max); m = PH_NEW(p, PhC, r * c); }
        if (k != c) ph_fail(p, "%s: rows of different length", what);
        for (int j = 0; j < c; j++) m[i * c + j] = ph_cx(p, it[j], what);
    }
    *rows = r; *cols = c; return m;
}
static PhC *ph_sqmat(Ph *p, const char *k, int *n, int max) {
    PhV v; if (!ph_get(p->in, k, &v)) ph_fail(p, "missing \"%s\" (square matrix)", k);
    int r, c; PhC *m = ph_matv(p, v, &r, &c, k, max); if (r != c) ph_fail(p, "\"%s\" must be square", k);
    *n = r; return m;
}
static void ph_herm(Ph *p, const PhC *a, int n, const char *k) {
    double mx = 0; for (int i = 0; i < n * n; i++) mx = fmax(mx, ph_cabs(a[i]));
    for (int i = 0; i < n; i++) for (int j = 0; j <= i; j++) if (ph_cabs(a[i * n + j] - ph_conj(a[j * n + i])) > 1e-9 * mx) ph_fail(p, "\"%s\" must be Hermitian (entry %d,%d)", k, i, j);
}
/* arestas [[u, v, peso?], ...] com nos inteiros; devolve o numero de nos em *nn */
typedef struct { int u, v; double w; } PhEdge;
static PhEdge *ph_edges(Ph *p, const char *k, int *ne, int *nn, int maxn) {
    PhV v; if (!ph_get(p->in, k, &v)) ph_fail(p, "missing \"%s\" ([[u, v, weight?], ...])", k);
    PhV *it = ph_items(p, v, ne, k); PhEdge *e = PH_NEW(p, PhEdge, *ne + 1); int top = 0;
    for (int i = 0; i < *ne; i++) {
        int m; double *x = ph_vecv(p, it[i], &m, k);
        if (m < 2 || m > 3 || x[0] < 0 || x[1] < 0 || x[0] != floor(x[0]) || x[1] != floor(x[1]) || x[0] >= maxn || x[1] >= maxn || x[0] == x[1])
            ph_fail(p, "\"%s\" item %d must be [u, v, weight?] with distinct nodes from 0 to %d", k, i, maxn - 1);
        e[i] = (PhEdge){(int)x[0], (int)x[1], m > 2 ? x[2] : 1};
        if (e[i].u >= top) top = e[i].u + 1;
        if (e[i].v >= top) top = e[i].v + 1;
    }
    *nn = top; return e;
}

/* ---------- algebra linear ---------- */
/* autovalores (crescentes) e autovetores (colunas de a) de matriz real simetrica: Householder e QL implicito */
static void ph_tql(Ph *p, int n, double *d, double *e, double *z, int nz) {      /* e[i]: subdiagonal entre i-1 e i; z: nz linhas x n colunas ou NULL */
    for (int i = 1; i < n; i++) e[i - 1] = e[i];
    if (n) e[n - 1] = 0;
    for (int l = 0; l < n; l++) for (int it = 0;; it++) {
        int m = l; for (; m < n - 1; m++) if (fabs(e[m]) <= 1e-16 * (fabs(d[m]) + fabs(d[m + 1]))) break;
        if (m == l) break;
        if (it > 200) ph_fail(p, "eigenvalue iteration did not converge");
        double g = (d[l + 1] - d[l]) / (2 * e[l]), r = hypot(g, 1);
        g = d[m] - d[l] + e[l] / (g + (g >= 0 ? r : -r));
        double s = 1, c = 1, q = 0; int i = m - 1;
        for (; i >= l; i--) {
            double f = s * e[i]; const double b = c * e[i];
            e[i + 1] = r = hypot(f, g);
            if (r == 0) { d[i + 1] -= q; e[m] = 0; break; }
            s = f / r; c = g / r; g = d[i + 1] - q; r = (d[i] - g) * s + 2 * c * b; q = s * r; d[i + 1] = g + q; g = c * r - b;
            for (int k = 0; z && k < nz; k++) { double *zk = z + (size_t)k * n; f = zk[i + 1]; zk[i + 1] = s * zk[i] + c * f; zk[i] = c * zk[i] - s * f; }
        }
        if (r == 0 && i >= l) continue;
        d[l] -= q; e[l] = g; e[m] = 0;
    }
    for (int i = 0; i < n; i++) {      /* ordena */
        int k = i; for (int j = i + 1; j < n; j++) if (d[j] < d[k]) k = j;
        if (k == i) continue;
        double t = d[i]; d[i] = d[k]; d[k] = t;
        for (int r = 0; z && r < nz; r++) { t = z[(size_t)r * n + i]; z[(size_t)r * n + i] = z[(size_t)r * n + k]; z[(size_t)r * n + k] = t; }
    }
}
static void ph_symeig(Ph *p, int n, double *a, double *w) {      /* a (n x n, por linhas) vira os autovetores nas colunas */
    PhBlk *mk = ph_mark(p);
    double *e = PH_NEW(p, double, n + 1), *u = PH_NEW(p, double, n + 1), *q = PH_NEW(p, double, n + 1);
    double *H = PH_NEW(p, double, (size_t)n * n);      /* refletores */
    for (int k = n - 1; k > 0; k--) {      /* zera a linha k antes da subdiagonal */
        double sc = 0; for (int j = 0; j < k; j++) sc += a[(size_t)k * n + j] * a[(size_t)k * n + j];
        double al = sqrt(sc); if (a[(size_t)k * n + k - 1] > 0) al = -al;
        e[k] = al;
        double off = 0; for (int j = 0; j < k - 1; j++) off += fabs(a[(size_t)k * n + j]);
        if (off == 0) { e[k] = a[(size_t)k * n + k - 1]; continue; }
        for (int j = 0; j < k; j++) u[j] = a[(size_t)k * n + j];
        u[k - 1] -= al;
        double nn = 0; for (int j = 0; j < k; j++) nn += u[j] * u[j];
        nn = sqrt(nn); for (int j = 0; j < k; j++) { u[j] /= nn; H[(size_t)k * n + j] = u[j]; }
        double uq = 0;
        for (int i = 0; i < k; i++) { double s = 0; const double *ai = a + (size_t)i * n; for (int j = 0; j < k; j++) s += ai[j] * u[j]; q[i] = 2 * s; uq += u[i] * q[i]; }
        for (int i = 0; i < k; i++) q[i] -= uq * u[i];
        for (int i = 0; i < k; i++) { double *ai = a + (size_t)i * n; for (int j = 0; j < k; j++) ai[j] -= u[i] * q[j] + q[i] * u[j]; }
    }
    for (int i = 0; i < n; i++) w[i] = a[(size_t)i * n + i];
    /* Q = produto dos refletores, formado de baixo para cima */
    memset(a, 0, sizeof(double) * (size_t)n * n); for (int i = 0; i < n; i++) a[(size_t)i * n + i] = 1;
    for (int k = 1; k < n; k++) {
        const double *v = H + (size_t)k * n; memset(q, 0, sizeof(double) * (size_t)n);
        for (int i = 0; i < k; i++) if (v[i] != 0) { const double *ai = a + (size_t)i * n; for (int j = 0; j < n; j++) q[j] += v[i] * ai[j]; }
        for (int i = 0; i < k; i++) if (v[i] != 0) { double *ai = a + (size_t)i * n; for (int j = 0; j < n; j++) ai[j] -= 2 * v[i] * q[j]; }
    }
    ph_tql(p, n, w, e, a, n);
    ph_release(p, mk);
}
/* matriz hermitiana complexa: Jacobi; a e destruida, colunas de v = autovetores */
static void ph_hermeig(Ph *p, int n, PhC *a, double *w, PhC *v) {
    for (int i = 0; i < n * n; i++) v[i] = 0;
    for (int i = 0; i < n; i++) v[i * n + i] = 1;
    double tot = 0; for (int i = 0; i < n * n; i++) tot += ph_abs2(a[i]);
    for (int sw = 0; sw < 60; sw++) {
        double off = 0; for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) off += ph_abs2(a[i * n + j]);
        if (off <= 1e-31 * tot) break;
        ph_deadline(p);
        for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
            const PhC h = a[i * n + j]; const double m = ph_cabs(h);
            if (m * m <= 1e-34 * tot) continue;
            const PhC ph = h / m; const double th = (__real__ a[j * n + j] - __real__ a[i * n + i]) / (2 * m);
            const double t = (th >= 0 ? 1 : -1) / (fabs(th) + sqrt(th * th + 1)), c = 1 / sqrt(t * t + 1), s = t * c;
            const PhC sp = s * ph, sc = s * ph_conj(ph);
            for (int k = 0; k < n; k++) { const PhC x = a[k * n + i], y = a[k * n + j]; a[k * n + i] = c * x - sc * y; a[k * n + j] = sp * x + c * y; }
            for (int k = 0; k < n; k++) { const PhC x = a[i * n + k], y = a[j * n + k]; a[i * n + k] = c * x - sp * y; a[j * n + k] = sc * x + c * y; }
            for (int k = 0; k < n; k++) { const PhC x = v[k * n + i], y = v[k * n + j]; v[k * n + i] = c * x - sc * y; v[k * n + j] = sp * x + c * y; }
        }
    }
    for (int i = 0; i < n; i++) w[i] = __real__ a[i * n + i];
    for (int i = 0; i < n; i++) {
        int k = i; for (int j = i + 1; j < n; j++) if (w[j] < w[k]) k = j;
        if (k == i) continue;
        const double t = w[i]; w[i] = w[k]; w[k] = t;
        for (int r = 0; r < n; r++) { const PhC x = v[r * n + i]; v[r * n + i] = v[r * n + k]; v[r * n + k] = x; }
    }
}
/* resolve A x = b (complexo, pivo parcial; a e b destruidos, solucao em b); 0 = singular */
static int ph_csolve(int n, PhC *a, PhC *b) {
    double mx = 0; for (int i = 0; i < n * n; i++) mx = fmax(mx, ph_cabs(a[i]));
    for (int k = 0; k < n; k++) {
        int q = k; for (int i = k + 1; i < n; i++) if (ph_abs2(a[(size_t)i * n + k]) > ph_abs2(a[(size_t)q * n + k])) q = i;
        if (ph_cabs(a[(size_t)q * n + k]) <= 1e-13 * mx) return 0;
        if (q != k) { for (int j = k; j < n; j++) { const PhC t = a[(size_t)k * n + j]; a[(size_t)k * n + j] = a[(size_t)q * n + j]; a[(size_t)q * n + j] = t; } const PhC t = b[k]; b[k] = b[q]; b[q] = t; }
        const PhC iv = 1 / a[(size_t)k * n + k];
        for (int i = k + 1; i < n; i++) { const PhC f = a[(size_t)i * n + k] * iv; if (ph_abs2(f) == 0) continue; for (int j = k + 1; j < n; j++) a[(size_t)i * n + j] -= f * a[(size_t)k * n + j]; b[i] -= f * b[k]; }
    }
    for (int i = n - 1; i >= 0; i--) { PhC s = b[i]; for (int j = i + 1; j < n; j++) s -= a[(size_t)i * n + j] * b[j]; b[i] = s / a[(size_t)i * n + i]; }
    return 1;
}
/* SVD complexa por Jacobi de um lado: a (m x n) = U diag(s) V^H; k = min(m, n); u m x k, vh k x n */
static int ph_svd(Ph *p, int m, int n, const PhC *a, PhC *u, double *s, PhC *vh) {
    PhBlk *mk = ph_mark(p);
    const int tr = m < n, M = tr ? n : m, N = tr ? m : n;      /* trabalha com colunas guardadas em linhas */
    PhC *c = PH_NEW(p, PhC, (size_t)N * M), *v = PH_NEW(p, PhC, (size_t)N * N);
    for (int j = 0; j < N; j++) { v[j * N + j] = 1; for (int i = 0; i < M; i++) c[j * M + i] = tr ? ph_conj(a[j * n + i]) : a[i * n + j]; }
    for (int sw = 0; sw < 60; sw++) {
        int rot = 0;
        for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) {
            PhC *x = c + (size_t)i * M, *y = c + (size_t)j * M; double aa = 0, bb = 0, hr = 0, hi = 0;
            for (int k = 0; k < M; k++) { aa += ph_abs2(x[k]); bb += ph_abs2(y[k]); hr += __real__ x[k] * __real__ y[k] + __imag__ x[k] * __imag__ y[k]; hi += __real__ x[k] * __imag__ y[k] - __imag__ x[k] * __real__ y[k]; }
            const double h = hypot(hr, hi); if (h <= 1e-15 * sqrt(aa * bb) || h < 1e-300) continue;
            rot = 1;
            const double th = (bb - aa) / (2 * h), t = (th >= 0 ? 1 : -1) / (fabs(th) + sqrt(th * th + 1)), cs = 1 / sqrt(t * t + 1), sn = t * cs;
            const PhC e = PH_C(hr / h, hi / h), se = sn * e, sc = sn * ph_conj(e);
            for (int k = 0; k < M; k++) { const PhC X = x[k], Y = y[k]; x[k] = cs * X - sc * Y; y[k] = se * X + cs * Y; }
            PhC *vi = v + (size_t)i * N, *vj = v + (size_t)j * N;
            for (int k = 0; k < N; k++) { const PhC X = vi[k], Y = vj[k]; vi[k] = cs * X - sc * Y; vj[k] = se * X + cs * Y; }
        }
        if (!rot) break;
    }
    double *nr = PH_NEW(p, double, N); int *ix = PH_NEW(p, int, N);
    for (int j = 0; j < N; j++) { double t = 0; for (int k = 0; k < M; k++) t += ph_abs2(c[(size_t)j * M + k]); nr[j] = sqrt(t); ix[j] = j; }
    for (int i = 1; i < N; i++) { const int t = ix[i]; int j = i; for (; j > 0 && nr[ix[j - 1]] < nr[t]; j--) ix[j] = ix[j - 1]; ix[j] = t; }
    for (int r = 0; r < N; r++) {      /* c = (colunas) W S, com V acumulado nas linhas de v */
        const int j = ix[r]; const double iv = nr[j] > 0 ? 1 / nr[j] : 0; s[r] = nr[j];
        for (int i = 0; i < M; i++) { const PhC z = c[(size_t)j * M + i] * iv; if (tr) vh[r * n + i] = ph_conj(z); else u[i * N + r] = z; }
        for (int i = 0; i < N; i++) { const PhC z = v[(size_t)j * N + i]; if (tr) u[i * N + r] = z; else vh[r * n + i] = ph_conj(z); }
    }
    ph_release(p, mk);
    return N;
}
/* Lanczos com reortogonalizacao e reinicio: k menores autovalores de um operador real simetrico dado por apply (y += H x com y zerado antes).
 * vecs: k vetores de tamanho n (saida). Devolve o maior residuo. */
typedef void (*PhApply)(void *ctx, const double *x, double *y);
static double ph_dot(size_t n, const double *a, const double *b) { double s = 0; for (size_t i = 0; i < n; i++) s += a[i] * b[i]; return s; }
static double ph_lanczos(Ph *p, size_t n, PhApply ap, void *ctx, int k, double *w, double *vecs, const double *guess, int m, double tol, int maxre) {
    PhBlk *mk = ph_mark(p);
    if ((size_t)m > n) m = (int)n;
    double *V = PH_NEW(p, double, (size_t)(m + 1) * n), *d = PH_NEW(p, double, m + 1), *e = PH_NEW(p, double, m + 2), *Z = PH_NEW(p, double, (size_t)m * m), *x = PH_NEW(p, double, n);
    double worst = 0;
    for (int s = 0; s < k; s++) {
        if (guess && !s) memcpy(x, guess, n * sizeof *x); else for (size_t i = 0; i < n; i++) x[i] = ph_u(p) - 0.5;
        double res = 0;
        for (int re = 0;; re++) {
            int j = 0; double *v0 = V; memcpy(v0, x, n * sizeof *x);
            for (int t = 0; t < 2; t++) for (int q = 0; q < s; q++) { const double c = ph_dot(n, vecs + (size_t)q * n, v0); for (size_t i = 0; i < n; i++) v0[i] -= c * vecs[(size_t)q * n + i]; }
            double nr = sqrt(ph_dot(n, v0, v0)); if (nr < 1e-12) { for (size_t i = 0; i < n; i++) x[i] = ph_u(p) - 0.5; if (re > maxre) break; continue; }
            for (size_t i = 0; i < n; i++) v0[i] /= nr;
            double beta = 0;
            for (; j < m; j++) {
                double *vj = V + (size_t)j * n, *y = vj + n; memset(y, 0, n * sizeof *y);
                ap(ctx, vj, y); d[j] = ph_dot(n, vj, y);
                for (int t = 0; t < 2; t++) {
                    for (int q = 0; q < s; q++) { const double *b = vecs + (size_t)q * n, c = ph_dot(n, b, y); for (size_t i = 0; i < n; i++) y[i] -= c * b[i]; }
                    for (int q = 0; q <= j; q++) { const double *b = V + (size_t)q * n, c = ph_dot(n, b, y); for (size_t i = 0; i < n; i++) y[i] -= c * b[i]; }
                }
                beta = sqrt(ph_dot(n, y, y)); e[j + 1] = beta;
                if (beta < 1e-13 * (1 + fabs(d[j])) || ((size_t)(j + 1 + s) >= n)) { j++; beta = 0; break; }
                for (size_t i = 0; i < n; i++) y[i] /= beta;
                if (!(j & 7)) ph_deadline(p);
            }
            for (int i = 0; i < j * j; i++) Z[i] = 0;
            for (int i = 0; i < j; i++) Z[i * j + i] = 1;
            double *dd = PH_NEW(p, double, j + 1), *ee = PH_NEW(p, double, j + 1);
            memcpy(dd, d, (size_t)j * sizeof *dd); for (int i = 1; i < j; i++) ee[i] = e[i];
            ph_tql(p, j, dd, ee, Z, j);
            memset(x, 0, n * sizeof *x);
            for (int q = 0; q < j; q++) { const double c = Z[q * j], *b = V + (size_t)q * n; for (size_t i = 0; i < n; i++) x[i] += c * b[i]; }
            w[s] = dd[0]; res = fabs(beta * Z[(j - 1) * j]);
            if (res <= tol * (1 + fabs(w[s])) || re >= maxre) break;
        }
        const double nr = sqrt(ph_dot(n, x, x)); for (size_t i = 0; i < n; i++) vecs[(size_t)s * n + i] = x[i] / nr;
        worst = fmax(worst, res);
    }
    for (int i = 0; i < k; i++) for (int j = i + 1; j < k; j++) if (w[j] < w[i]) {      /* a deflacao pode achar um nivel fora de ordem */
        double t = w[i]; w[i] = w[j]; w[j] = t;
        for (size_t q = 0; q < n; q++) { t = vecs[(size_t)i * n + q]; vecs[(size_t)i * n + q] = vecs[(size_t)j * n + q]; vecs[(size_t)j * n + q] = t; }
    }
    ph_release(p, mk);
    return worst;
}

/* ---------- integrador Dormand-Prince 5(4) com passo adaptativo ---------- */
typedef void (*PhRhs)(void *ctx, double t, const double *y, double *dy);
static long ph_ode(Ph *p, int n, PhRhs f, void *ctx, double t, double t1, double *y, double *h0, double tol) {
    PhBlk *mk = ph_mark(p);
    double *k[7], *yt = PH_NEW(p, double, n), *yn = PH_NEW(p, double, n); for (int i = 0; i < 7; i++) k[i] = PH_NEW(p, double, n);
    static const double A[6][6] = {{1. / 5}, {3. / 40, 9. / 40}, {44. / 45, -56. / 15, 32. / 9}, {19372. / 6561, -25360. / 2187, 64448. / 6561, -212. / 729},
        {9017. / 3168, -355. / 33, 46732. / 5247, 49. / 176, -5103. / 18656}, {35. / 384, 0, 500. / 1113, 125. / 192, -2187. / 6784, 11. / 84}};
    static const double C[6] = {1. / 5, 3. / 10, 4. / 5, 8. / 9, 1, 1}, E[7] = {71. / 57600, 0, -71. / 16695, 71. / 1920, -17253. / 339200, 22. / 525, -1. / 40};
    const double dir = t1 >= t ? 1 : -1; double h = *h0 > 0 ? *h0 : fabs(t1 - t) / 100; long steps = 0;
    if (t1 != t) f(ctx, t, y, k[0]);
    while ((t1 - t) * dir > 0) {
        if (h > fabs(t1 - t)) h = fabs(t1 - t);
        const double H = h * dir;
        for (int s = 0; s < 6; s++) {
            double *dst = s == 5 ? yn : yt;
            for (int i = 0; i < n; i++) { double a = 0; for (int j = 0; j <= s; j++) a += A[s][j] * k[j][i]; dst[i] = y[i] + H * a; }
            f(ctx, t + C[s] * H, dst, k[s + 1]);
        }
        double er = 0;
        for (int i = 0; i < n; i++) { double a = 0; for (int j = 0; j < 7; j++) a += E[j] * k[j][i]; a = fabs(H * a) / (tol * (1e-3 + fmax(fabs(y[i]), fabs(yn[i])))); if (a > er || !ph_finite(a)) er = ph_finite(a) ? a : 1e10; }
        if (!(++steps & 1023)) ph_deadline(p);
        if (er <= 1) { t = h == fabs(t1 - t) ? t1 : t + H; memcpy(y, yn, (size_t)n * sizeof *y); double *q = k[0]; k[0] = k[6]; k[6] = q; }
        const double g = er > 0 ? 0.9 * pow(er, -0.2) : 5; const double hn = h * (g < 0.2 ? 0.2 : g > 5 ? 5 : g);
        if ((t1 - t) * dir > 0 || er > 1) h = hn;
        if (er > 1 && h < 1e-14 * (fabs(t) + fabs(t1 - t) + 1e-300)) ph_fail(p, "the integration stopped at t = %.8g: the solution blows up or is too stiff there", t);
        if (er <= 1) *h0 = hn > h ? hn : h;
    }
    ph_release(p, mk);
    return steps;
}

/* ---------- minimizador BFGS ---------- */
typedef double (*PhFg)(void *ctx, const double *x, double *g);
static double ph_bfgs(Ph *p, int n, double *x, PhFg fg, void *ctx, int maxit, int *its) {
    PhBlk *mk = ph_mark(p);
    double *g = PH_NEW(p, double, n), *gn = PH_NEW(p, double, n), *xn = PH_NEW(p, double, n), *d = PH_NEW(p, double, n), *B = PH_NEW(p, double, (size_t)n * n), *Hy = PH_NEW(p, double, n);
    double f = fg(ctx, x, g); int reset = 1, it = 0;
    for (; it < maxit; it++) {
        double gg = ph_dot((size_t)n, g, g); if (gg < 1e-20) break;
        if (ph_late(p)) break;
        if (reset) { memset(B, 0, sizeof(double) * (size_t)n * n); for (int i = 0; i < n; i++) B[i * n + i] = 1; }
        for (int i = 0; i < n; i++) d[i] = -ph_dot((size_t)n, B + (size_t)i * n, g);
        double sl = ph_dot((size_t)n, d, g); if (sl >= 0) { if (reset) break; reset = 1; continue; }
        double st = reset ? fmin(1, 0.3 / sqrt(gg)) : 1, fn = 0; int ok = 0;
        for (int t = 0; t < 40; t++, st *= 0.4) { for (int i = 0; i < n; i++) xn[i] = x[i] + st * d[i]; fn = fg(ctx, xn, gn); if (fn <= f + 1e-4 * st * sl) { ok = 1; break; } }
        if (!ok) { if (reset) break; reset = 1; continue; }
        double sy = 0; for (int i = 0; i < n; i++) sy += (xn[i] - x[i]) * (gn[i] - g[i]);
        if (sy > 1e-14) {
            if (reset) { double yy = 0; for (int i = 0; i < n; i++) yy += (gn[i] - g[i]) * (gn[i] - g[i]); for (int i = 0; i < n; i++) B[i * n + i] = sy / yy; }
            for (int i = 0; i < n; i++) { Hy[i] = 0; for (int j = 0; j < n; j++) Hy[i] += B[i * n + j] * (gn[j] - g[j]); }
            double yHy = 0; for (int i = 0; i < n; i++) yHy += (gn[i] - g[i]) * Hy[i];
            for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { const double si = xn[i] - x[i], sj = xn[j] - x[j]; B[i * n + j] += (1 + yHy / sy) * si * sj / sy - (Hy[i] * sj + si * Hy[j]) / sy; }
            reset = 0;
        } else reset = 1;
        const double df = f - fn; f = fn; memcpy(x, xn, (size_t)n * sizeof *x); memcpy(g, gn, (size_t)n * sizeof *g);
        if (df < 1e-14 * (1 + fabs(f)) && ph_dot((size_t)n, g, g) < 1e-14) break;
    }
    if (its) *its = it;
    ph_release(p, mk);
    return f;
}
/* tabela de amostras: indice da amostra i de ns em 0..n-1 */
static double ph_elk(double k) { double a = 1, b = sqrt((1 - k) * (1 + k)); while (fabs(a - b) > 1e-15 * a) { const double t = (a + b) / 2; b = sqrt(a * b); a = t; } return PH_PI / (2 * a); }      /* K(k), k = modulo */
