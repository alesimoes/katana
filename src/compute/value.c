/* ---------- compute: valores e aritmetica ----------
 * Torre: inteiro < racional < ponto flutuante grande (so com digits) < double < complexo. Um literal decimal e um racional
 * exato (0.1 + 0.2 = 0.3); so funcoes transcendentes e metodos numericos produzem aproximacao. */
enum { KT_INT, KT_RAT, KT_BIG, KT_DBL, KT_CPX, KT_BOOL, KT_STR, KT_LIST, KT_QTY, KT_DATE, KT_SYM, KT_SPARSE };
typedef struct KcV KcV; typedef struct KcN KcN;
typedef struct { int rows, cols, nz; int *rp, *ci; double *x; } KcSp;      /* CSR */
struct KcV {
    int t, dg;                                                 /* dg: digitos a mostrar (N(x, d)); -1: inteiro por extenso (full) */
    union {
        struct { Kb *n, *d; } q;                               /* INT (d = 1) e RAT (d > 1, reduzido) */
        Kf f; double x; struct { double re, im; } c; int b; char *s;
        struct { KcV **v; int n; const char *const *names; } l;
        struct { KcV *v; const char *disp; KcV *dv; signed char u[8]; } u;      /* valor na base do SI; disp/dv: unidade e valor de exibicao */
        struct { int64_t t; int hms; } d;
        KcN *y; KcSp *sp;
    };
};
static const char *const kv_tn[] = {"an integer", "a fraction", "a number", "a number", "a complex number", "true/false", "a text", "a list", "a quantity with a unit", "a date", "a symbolic expression", "a sparse matrix"};

static KcV *kv_new(int t) { KcV *v = (KcV *)kc_zero(sizeof *v); v->t = t; return v; }
static Kb *kc_one(void) { static __thread uint32_t w = 1; static __thread Kb o; o.neg = 0; o.n = 1; o.d = &w; return &o; }
static KcV *kv_b(const Kb *b) { KcV *v = kv_new(KT_INT); v->q.n = (Kb *)b; v->q.d = kc_one(); return v; }
static KcV *kv_i(int64_t i) { return kv_b(kb_i64(i)); }
static KcV *kv_q(const Kb *n, const Kb *d) {
    if (!d->n) kc_fail("division by zero. Next: check the divisor and call again");
    if (!kb_is1(d)) { const Kb *g = kb_gcd(n, d); if (!kb_is1(g)) { n = kb_div(n, g); d = kb_div(d, g); } if (d->neg) { n = kb_neg(n); d = kb_neg(d); } }
    KcV *v = kv_b(n); if (!kb_is1(d)) { v->t = KT_RAT; v->q.d = (Kb *)d; } return v;
}
static KcV *kv_ii(int64_t a, int64_t b) { return kv_q(kb_i64(a), kb_i64(b)); }
static KcV *kv_d(double x) {
    if (!kc_fin(x)) kc_fail(x != x ? "the result is not defined (0/0 or a function outside its domain). Next: check the arguments" : "the result is infinite or larger than 1.8e308. Next: pass digits=30 (its exponent has no such limit) or work with logarithms");
    KcV *v = kv_new(KT_DBL); v->x = x; return v;
}
static KcV *kv_f(Kf f) { KcV *v = kv_new(KT_BIG); v->f = f; return v; }
static KcV *kv_c(double re, double im) { if (!kc_fin(re) || !kc_fin(im)) kv_d(re + im); if (im == 0) return kv_d(re); KcV *v = kv_new(KT_CPX); v->c.re = re; v->c.im = im; return v; }
static KcV *kv_bool(int b) { KcV *v = kv_new(KT_BOOL); v->b = !!b; return v; }
static KcV *kv_s(const char *s) { KcV *v = kv_new(KT_STR); v->s = kc_str(s); return v; }
static KcV *kv_list(int n) { KcV *v = kv_new(KT_LIST); v->l.n = n; v->l.v = (KcV **)kc_zero((size_t)(n > 0 ? n : 1) * sizeof(KcV *)); return v; }
static KcV *kv_rec(const char *const *names, int n, KcV **x) { KcV *l = kv_list(n); memcpy(l->l.v, x, (size_t)n * sizeof *x); l->l.names = names; return l; }
#define KV_REC(names, ...) kv_rec(names, (int)(sizeof((KcV *[]){__VA_ARGS__}) / sizeof(KcV *)), (KcV *[]){__VA_ARGS__})
static KcV *kv_sym(KcN *n) { KcV *v = kv_new(KT_SYM); v->y = n; return v; }

static int kv_exact(const KcV *a) { return a->t == KT_INT || a->t == KT_RAT; }
static int kv_real(const KcV *a) { return a->t <= KT_DBL; }
static int kv_num(const KcV *a) { return a->t <= KT_CPX; }
static int kv_is0(const KcV *a) { return kv_exact(a) ? !a->q.n->n : a->t == KT_BIG ? kf_is0(a->f) : a->t == KT_DBL ? a->x == 0 : a->t == KT_CPX ? a->c.re == 0 && a->c.im == 0 : 0; }
static int kv_isint(const KcV *a, int64_t i) { return a->t == KT_INT && kb_fits64(a->q.n) && kb_i(a->q.n) == i; }
static double kq_dbl(const Kb *n, const Kb *d) {      /* n/d com um so arredondamento */
    if (kb_is1(d)) return kb_dbl(n, 0);
    long s = 66 - (kb_bits(n) - kb_bits(d)); Kb *q, *r;
    kb_divt(s > 0 ? kb_shl(n, s) : n, s < 0 ? kb_shl(d, -s) : d, &q, &r);
    if (r->n) { q = kb_shl(q, 1); q = kb_copy(q); q->d[0] |= 1; s++; }
    return kb_dbl(q, -s);
}
static double kv_x(const KcV *a) {      /* real -> double */
    switch (a->t) {
        case KT_INT: case KT_RAT: return kq_dbl(a->q.n, a->q.d);
        case KT_BIG: return kf_dbl(a->f);
        case KT_DBL: return a->x;
        case KT_BOOL: return a->b;
        case KT_CPX: kc_fail("a real number is needed here and the value is complex. Next: use re(x), im(x) or abs(x)");
        case KT_QTY: kc_fail("a plain number is needed here and the value has a unit. Next: convert it first, e.g. num(x, \"m\")");
        case KT_SYM: kc_fail("a number is needed here and the expression still has a free variable. Next: give it a value first (x = 2) or use subst(f, x, 2)");
        default: kc_fail("a number is needed here, not %s. Next: check the argument", kv_tn[a->t]);
    }
}
static Kf kv_kf(const KcV *a) { return kv_exact(a) ? kf_rat(a->q.n, a->q.d) : a->t == KT_BIG ? a->f : kf_d(kv_x(a)); }
static void kv_cx(const KcV *a, double *re, double *im) { if (a->t == KT_CPX) { *re = a->c.re; *im = a->c.im; } else { *re = kv_x(a); *im = 0; } }

/* ---- texto ---- */
static char *kc_dtext(double x) {      /* o menor texto que volta ao mesmo double */
    char b[40]; for (int p = 15; p <= 17; p++) { snprintf(b, sizeof b, "%.*g", p, x); if (strtod(b, NULL) == x) break; }
    return kc_str(b);
}
#define KC_SHOWDIG 3000
static char *kb_repr(const Kb *a, int full) {      /* inteiro muito longo: comeco, fim e quantos digitos */
    const long nd = kb_bits(a) < 8000 ? 0 : kb_ndig(a);
    if (nd <= (full ? 90000 : KC_SHOWDIG)) return kb_text(a, 10);
    Kb *lo; kb_divt(a, kb_ten(60), NULL, &lo); Kb *hi = kb_div(a, kb_ten(nd - 60));
    KcS s = {0}; char *l = kb_text(kb_abs(lo), 10);
    ks_fmt(&s, "%s...", kb_text(hi, 10)); for (size_t i = strlen(l); i < 60; i++) ks_put(&s, "0");
    ks_fmt(&s, "%s (%ld digits; the first and last 60 shown%s)", l, nd, full || nd > 90000 ? "" : "; full(x) writes them all"); return s.p;
}
/* denominador 2^a 5^b: casas decimais exatas, ou -1 */
static int kq_places(const Kb *d) {
    if (kb_bits(d) > 400) return -1;
    Kb *t = kb_copy(d); int a = 0, b = 0;
    while (!kb_odd(t)) { t = kb_shra(t, 1); a++; }
    while (t->n > 1 || t->d[0] != 1) { Kb *q = kb_copy(t); if (kb_divs(q, 5)) return -1; t = q; b++; }
    return a > b ? a : b;
}
static char *kq_dec(const Kb *n, const Kb *d, int pl) {
    char *t = kb_text(kb_abs(kb_div(kb_mul(n, kb_ten(pl)), d)), 10); KcS s = {0}; int l = (int)strlen(t);
    if (n->neg) ks_put(&s, "-");
    if (l <= pl) { ks_put(&s, "0."); for (int i = l; i < pl; i++) ks_put(&s, "0"); ks_put(&s, t); }
    else { ks_add(&s, t, (size_t)(l - pl)); ks_put(&s, "."); ks_put(&s, t + l - pl); }
    return s.p;
}
static char *kc_datetext(int64_t t, int hms);      /* units.c */
static void kn_print(KcS *s, const KcN *n, int prec);      /* symbolic.c */
static void ku_dims(KcS *s, const signed char *u);
static void kv_text(KcS *s, const KcV *v, int top) {
    char b[80];
    switch (v->t) {
        case KT_INT: ks_put(s, kb_repr(v->q.n, v->dg < 0)); return;
        case KT_RAT: {
            const int pl = kq_places(v->q.d);
            if (kc.digits && top) { ks_put(s, kf_text(kv_kf(v), kc.digits)); if (kb_bits(v->q.d) < 60) ks_fmt(s, " (%s/%s)", kb_repr(v->q.n, 0), kb_text(v->q.d, 10)); return; }
            if (pl >= 0 && pl <= (top ? 30 : 12)) { ks_put(s, kq_dec(v->q.n, v->q.d, pl)); if (top && kb_bits(v->q.d) <= 14 && kb_bits(v->q.n) < 60) ks_fmt(s, " (= %s/%s)", kb_text(v->q.n, 10), kb_text(v->q.d, 10)); return; }
            if (kb_bits(v->q.d) > 64) { ks_put(s, kc_dtext(kv_x(v))); if (top) ks_put(s, " (approx; frac(x) gives the exact fraction)"); return; }
            ks_put(s, kb_repr(v->q.n, 0)); ks_put(s, "/"); ks_put(s, kb_repr(v->q.d, 0));
            if (top) { const double x = kv_x(v); if (kc_fin(x) && x != 0) { snprintf(b, sizeof b, " (approx %.16g)", x); ks_put(s, b); } }
            return;
        }
        case KT_BIG: ks_put(s, kf_text(v->f, v->dg > 0 ? v->dg : kc.digits ? kc.digits : 17)); return;
        case KT_DBL: ks_put(s, kc_dtext(v->x)); return;
        case KT_CPX: if (v->c.re != 0) ks_put(s, kc_dtext(v->c.re)); if (v->c.im < 0) ks_put(s, "-"); else if (v->c.re != 0) ks_put(s, "+"); if (fabs(v->c.im) != 1) ks_put(s, kc_dtext(fabs(v->c.im))); ks_put(s, "i"); return;
        case KT_BOOL: ks_put(s, v->b ? "true" : "false"); return;
        case KT_STR: top = top && *v->s; if (!top) ks_put(s, "\""); ks_put(s, v->s); if (!top) ks_put(s, "\""); return;
        case KT_LIST: {
            const int mat = !v->l.names && v->l.n > 1 && v->l.v[0]->t == KT_LIST; const int lim = 2000;
            ks_put(s, v->l.names ? "{" : "[");
            for (int i = 0; i < v->l.n; i++) {
                if (i == lim) { ks_fmt(s, ", ... (%d items, %d shown)", v->l.n, lim); break; }
                if (i) ks_put(s, mat && top ? ",\n " : ", ");
                if (v->l.names) { ks_put(s, v->l.names[i]); ks_put(s, ": "); }
                kv_text(s, v->l.v[i], 0);
                if (s->n > 90000) { ks_fmt(s, ", ... (%d items in the list)", v->l.n); break; }
                kc_tick();
            }
            ks_put(s, v->l.names ? "}" : "]"); return;
        }
        case KT_QTY: if (v->u.disp) { kv_text(s, v->u.dv, top); ks_put(s, " "); ks_put(s, v->u.disp); } else { kv_text(s, v->u.v, top); ks_put(s, " "); ku_dims(s, v->u.u); } return;
        case KT_DATE: ks_put(s, kc_datetext(v->d.t, v->d.hms)); return;
        case KT_SYM: kn_print(s, v->y, 0); return;
        case KT_SPARSE: ks_fmt(s, "sparse %dx%d, %d nonzero", v->sp->rows, v->sp->cols, v->sp->nz);
            for (int i = 0, k = 0; i < v->sp->rows && k < 50; i++) for (int j = v->sp->rp[i]; j < v->sp->rp[i + 1] && k < 50; j++, k++) ks_fmt(s, "%s[%d,%d]=%s", k ? ", " : ": ", i, v->sp->ci[j], kc_dtext(v->sp->x[j]));
            if (v->sp->nz > 50) ks_put(s, ", ...");
            return;
    }
}

/* ---- aritmetica ---- */
static KcV *kv_op(char op, KcV *a, KcV *b);
static KcV *ky_op(char op, KcV *a, KcV *b);      /* symbolic.c */
static KcV *kd_op(char op, KcV *a, KcV *b);      /* units.c: datas */
static KcV *kl_matmul(KcV *a, KcV *b);           /* linalg.c */
static KcV *ksp_op(char op, KcV *a, KcV *b);     /* numeric.c */
static int kl_ismat(const KcV *a) { return a->t == KT_LIST && a->l.n && a->l.v[0]->t == KT_LIST; }
static KcV *kv_add(KcV *a, KcV *b) { return kv_op('+', a, b); }
static KcV *kv_sub(KcV *a, KcV *b) { return kv_op('-', a, b); }
static KcV *kv_mul(KcV *a, KcV *b) { return kv_op('*', a, b); }
static KcV *kv_div(KcV *a, KcV *b) { return kv_op('/', a, b); }
static KcV *kv_pow(KcV *a, KcV *b);
static KcV *kv_neg(KcV *a) {
    if (kv_exact(a)) { KcV *r = kv_new(a->t); *r = *a; r->q.n = kb_neg(a->q.n); return r; }
    if (a->t == KT_BIG) return kv_f(kf_neg(a->f));
    if (a->t == KT_DBL) return kv_d(-a->x);
    return kv_mul(kv_i(-1), a);
}
static int kv_cmp(const KcV *a, const KcV *b) {
    if (kv_exact(a) && kv_exact(b)) return a->t == KT_INT && b->t == KT_INT ? kb_cmp(a->q.n, b->q.n) : kb_cmp(kb_mul(a->q.n, b->q.d), kb_mul(b->q.n, a->q.d));
    if (a->t == KT_BIG || b->t == KT_BIG) if (kv_real(a) && kv_real(b)) return kf_cmp(kv_kf(a), kv_kf(b));
    if (a->t == KT_DATE && b->t == KT_DATE) return a->d.t < b->d.t ? -1 : a->d.t > b->d.t;
    if (a->t == KT_STR && b->t == KT_STR) return strcmp(a->s, b->s);
    if (a->t == KT_QTY && b->t == KT_QTY) { if (memcmp(a->u.u, b->u.u, 8)) kc_fail("the two quantities have different dimensions and cannot be compared. Next: check the units"); return kv_cmp(a->u.v, b->u.v); }
    const double x = kv_x(a), y = kv_x(b); return x < y ? -1 : x > y;
}
static int kv_eq(const KcV *a, const KcV *b) {
    if (a->t == KT_LIST && b->t == KT_LIST) { if (a->l.n != b->l.n) return 0; for (int i = 0; i < a->l.n; i++) if (!kv_eq(a->l.v[i], b->l.v[i])) return 0; return 1; }
    if ((a->t == KT_LIST) != (b->t == KT_LIST) || (a->t == KT_STR) != (b->t == KT_STR)) return 0;
    if (a->t == KT_CPX || b->t == KT_CPX) { double p, q, r, s; kv_cx(a, &p, &q); kv_cx(b, &r, &s); return p == r && q == s; }
    return kv_cmp(a, b) == 0;
}
static KcV *kv_op(char op, KcV *a, KcV *b) {      /* + - * / % (resto com piso) e \ (divisao inteira) */
    kc_tick();
    if (a->t == KT_INT && b->t == KT_INT) {
        const Kb *x = a->q.n, *y = b->q.n; Kb *r;
        switch (op) {
            case '+': return kv_b(kb_add(x, y));
            case '-': return kv_b(kb_sub(x, y));
            case '*': return kv_b(kb_mul(x, y));
            case '/': return kv_q(x, y);
            case '\\': kb_divf(x, y, &r, NULL); return kv_b(r);
            case '%': return kv_b(kb_mod(x, y));
        }
    }
    if (kv_exact(a) && kv_exact(b)) {
        const Kb *p = a->q.n, *q = a->q.d, *r = b->q.n, *s = b->q.d;
        switch (op) {
            case '+': return kv_q(kb_add(kb_mul(p, s), kb_mul(r, q)), kb_mul(q, s));
            case '-': return kv_q(kb_sub(kb_mul(p, s), kb_mul(r, q)), kb_mul(q, s));
            case '*': return kv_q(kb_mul(p, r), kb_mul(q, s));
            case '/': return kv_q(kb_mul(p, s), kb_mul(q, r));
            default: {
                Kb *f; kb_divf(kb_mul(p, s), kb_mul(q, r), &f, NULL); if (kb_mul(q, r)->neg) kb_divf(kb_neg(kb_mul(p, s)), kb_neg(kb_mul(q, r)), &f, NULL);
                return op == '\\' ? kv_b(f) : kv_sub(a, kv_mul(kv_b(f), b));
            }
        }
    }
    if (a->t == KT_BOOL) a = kv_i(a->b);
    if (b->t == KT_BOOL) b = kv_i(b->b);
    if (a->t == KT_SYM || b->t == KT_SYM) return ky_op(op, a, b);
    if (a->t == KT_SPARSE || b->t == KT_SPARSE) return ksp_op(op, a, b);
    if (a->t == KT_DATE || b->t == KT_DATE) return kd_op(op, a, b);
    if (a->t == KT_STR || b->t == KT_STR) kc_fail("arithmetic on a text is not possible. Next: write numbers without quotes; for dates use date(\"2026-01-31\")");
    if (a->t == KT_LIST || b->t == KT_LIST) {
        if (a->t == KT_LIST && b->t == KT_LIST) {
            if (op == '*') { if (!kl_ismat(a) && !kl_ismat(b)) kc_fail("vector * vector is ambiguous. Next: use dot(a, b), hadamard(a, b) (element by element) or cross(a, b)"); return kl_matmul(a, b); }
            if (op == '/' && kl_ismat(b)) kc_fail("division by a matrix. Next: use solve(A, b) for A x = b, or inv(A)");
            if (a->l.n != b->l.n) kc_fail("the lists have different sizes (%d and %d). Next: use lists of the same size", a->l.n, b->l.n);
            KcV *r = kv_list(a->l.n); for (int i = 0; i < a->l.n; i++) r->l.v[i] = kv_op(op, a->l.v[i], b->l.v[i]);
            return r;
        }
        if (a->t != KT_LIST && op == '/' && kl_ismat(b)) kc_fail("division by a matrix. Next: use inv(A)");
        const KcV *l = a->t == KT_LIST ? a : b; KcV *r = kv_list(l->l.n);
        for (int i = 0; i < l->l.n; i++) r->l.v[i] = a->t == KT_LIST ? kv_op(op, a->l.v[i], b) : kv_op(op, a, b->l.v[i]);
        return r;
    }
    if (a->t == KT_QTY || b->t == KT_QTY) {
        static const signed char z[8] = {0}; const signed char *ua = a->t == KT_QTY ? a->u.u : z, *ub = b->t == KT_QTY ? b->u.u : z;
        KcV *x = a->t == KT_QTY ? a->u.v : a, *y = b->t == KT_QTY ? b->u.v : b; KcV *r = kv_new(KT_QTY); int any = 0;
        if (op == '*' || op == '/') { for (int i = 0; i < 8; i++) { r->u.u[i] = (signed char)(op == '*' ? ua[i] + ub[i] : ua[i] - ub[i]); any |= r->u.u[i]; } }
        else {
            if (memcmp(ua, ub, 8)) { KcS p = {0}, q = {0}; ku_dims(&p, ua); ku_dims(&q, ub); kc_fail("the units do not match: %s and %s cannot be added, subtracted or divided with remainder. Next: check the units of each term", p.p && *p.p ? p.p : "a plain number", q.p && *q.p ? q.p : "a plain number"); }
            memcpy(r->u.u, ua, 8); any = op != '\\';
        }
        r->u.v = kv_op(op, x, y); return any ? r : r->u.v;
    }
    if (a->t == KT_CPX || b->t == KT_CPX) {
        double p, q, r, s; kv_cx(a, &p, &q); kv_cx(b, &r, &s);
        switch (op) {
            case '+': return kv_c(p + r, q + s);
            case '-': return kv_c(p - r, q - s);
            case '*': return kv_c(p * r - q * s, p * s + q * r);
            case '/': if (r == 0 && s == 0) kc_fail("division by zero. Next: check the divisor and call again");
                if (fabs(r) >= fabs(s)) { const double k = s / r, d = r + s * k; return kv_c((p + q * k) / d, (q - p * k) / d); }
                else { const double k = r / s, d = r * k + s; return kv_c((p * k + q) / d, (q * k - p) / d); }
            default: kc_fail("remainder of complex numbers is not defined. Next: use re(x) and im(x)");
        }
    }
    if ((op == '/' || op == '%' || op == '\\') && kv_is0(b)) kc_fail("division by zero. Next: check the divisor and call again");
    if (a->t == KT_DBL || b->t == KT_DBL) {
        const double x = kv_x(a), y = kv_x(b);
        switch (op) {
            case '+': return kv_d(x + y);
            case '-': return kv_d(x - y);
            case '*': return kv_d(x * y);
            case '/': return kv_d(x / y);
            case '\\': return kv_d(floor(x / y));
            default: { double m = fmod(x, y); if (m != 0 && (m < 0) != (y < 0)) m += y; return kv_d(m); }
        }
    }
    const Kf x = kv_kf(a), y = kv_kf(b);
    switch (op) {
        case '+': return kv_f(kf_add(x, y));
        case '-': return kv_f(kf_sub(x, y));
        case '*': return kv_f(kf_mul(x, y));
        case '/': return kv_f(kf_div(x, y));
        case '\\': return kv_b(kf_floor(kf_div(x, y)));
        default: return kv_f(kf_sub(x, kf_mul(y, kf_b(kf_floor(kf_div(x, y))))));
    }
}
static int64_t kv_int(const KcV *a, const char *what, int64_t lo, int64_t hi) {      /* inteiro pequeno num intervalo */
    if (a->t == KT_DBL && a->x == floor(a->x) && fabs(a->x) < 9e15) a = kv_i((int64_t)a->x);
    if (a->t != KT_INT) kc_fail("%s must be an integer. Next: pass a whole number", what);
    if (!kb_fits64(a->q.n) || kb_i(a->q.n) < lo || kb_i(a->q.n) > hi) kc_fail("%s must be from %lld to %lld. Next: pass a number in that range", what, (long long)lo, (long long)hi);
    return kb_i(a->q.n);
}
static Kb *kv_big(const KcV *a, const char *what) {
    if (a->t == KT_DBL && a->x == floor(a->x) && fabs(a->x) < 9e15) return kb_i64((int64_t)a->x);
    if (a->t != KT_INT) kc_fail("%s must be an integer, not %s. Next: pass a whole number", what, a->t == KT_DBL || a->t == KT_BIG ? "a decimal" : kv_tn[a->t]);
    return a->q.n;
}
static KcV *kv_sqrt(KcV *a);
static KcV *kv_pow(KcV *a, KcV *b) {
    kc_tick();
    if (a->t == KT_BOOL) a = kv_i(a->b);
    if (a->t == KT_SYM || b->t == KT_SYM) return ky_op('^', a, b);
    if (a->t == KT_LIST) {
        if (!kl_ismat(a)) { KcV *r = kv_list(a->l.n); for (int i = 0; i < a->l.n; i++) r->l.v[i] = kv_pow(a->l.v[i], b); return r; }
        int64_t e = kv_int(b, "the power of a matrix", 0, 1000000000); KcV *r = NULL;
        if (!e) { r = kv_list(a->l.n); for (int i = 0; i < a->l.n; i++) { r->l.v[i] = kv_list(a->l.n); for (int j = 0; j < a->l.n; j++) r->l.v[i]->l.v[j] = kv_i(i == j); } return r; }
        for (;; ) { if (e & 1) r = r ? kl_matmul(r, a) : a; e >>= 1; if (!e) return r; a = kl_matmul(a, a); }
    }
    if (a->t == KT_QTY) {
        if (!kv_exact(b)) kc_fail("the power of a unit must be a whole number or a fraction. Next: check the exponent");
        KcV *r = kv_new(KT_QTY); int any = 0;
        for (int i = 0; i < 8; i++) { KcV *k = kv_mul(kv_i(a->u.u[i]), b); if (k->t != KT_INT || !kb_fits64(k->q.n) || llabs(kb_i(k->q.n)) > 100) kc_fail("this power gives a fractional unit. Next: check the exponent"); r->u.u[i] = (signed char)kb_i(k->q.n); any |= r->u.u[i]; }
        r->u.v = kv_pow(a->u.v, b); return any ? r : r->u.v;
    }
    if (!kv_num(a) || !kv_num(b)) kc_fail("a power needs numbers, not %s ^ %s. Next: check the operands", kv_tn[a->t], kv_tn[b->t]);
    if (b->t == KT_INT) {
        const Kb *e = b->q.n;
        if (kv_exact(a)) {
            if (!e->n) return kv_i(1);
            if (!a->q.n->n && e->neg) kc_fail("0 to a negative power is a division by zero. Next: check the base");
            if (!kb_fits64(e)) { if (kb_bits(a->q.n) > 1 || kb_bits(a->q.d) > 1) kc_fail("the exponent is too large. Next: use modpow(a, b, m) for a^b modulo m"); return kb_odd(e) ? a : kv_mul(a, a); }
            const uint64_t k = kb_lo64(e);
            if (!kc.digits || (double)k * (double)(kb_bits(a->q.n) + kb_bits(a->q.d)) < (double)kc.prec * 4 + 4096) {
                Kb *n = kb_pow(a->q.n, k), *d = kb_pow(a->q.d, k); if (e->neg) { Kb *t = n; n = d; d = t; if (d->neg) { n = kb_neg(n); d = kb_neg(d); } }
                KcV *r = kv_b(n); if (!kb_is1(d)) { r->t = KT_RAT; r->q.d = d; }
                return r;
            }
            return kv_f(kf_powi(kv_kf(a), kb_i(e)));
        }
        if (a->t == KT_BIG && kb_fits64(e)) return kv_f(kf_powi(a->f, kb_i(e)));
        if (a->t == KT_CPX && kb_fits64(e) && llabs(kb_i(e)) <= 1024) {
            int64_t k = llabs(kb_i(e)); double r = 1, i = 0, p = a->c.re, q = a->c.im;
            for (; k; k >>= 1) { double t; if (k & 1) { t = r * p - i * q; i = r * q + i * p; r = t; } t = p * p - q * q; q = 2 * p * q; p = t; }
            return e->neg ? kv_div(kv_i(1), kv_c(r, i)) : kv_c(r, i);
        }
    }
    if (kv_is0(a)) { if (b->t == KT_CPX || kv_x(b) <= 0) kc_fail("0 to a zero or negative power is not defined here. Next: check the exponent"); return kv_i(0); }
    if (b->t == KT_RAT && kv_exact(a) && b->q.d->n == 1 && b->q.d->d[0] <= 1000 && !a->q.n->neg && kb_fits64(b->q.n) && llabs(kb_i(b->q.n)) <= 100000) {      /* raiz exata? */
        const int k = (int)b->q.d->d[0]; Kb *rn = kb_iroot(a->q.n, k), *rd = kb_iroot(a->q.d, k);
        if (!kb_cmp(kb_pow(rn, (uint64_t)k), a->q.n) && !kb_cmp(kb_pow(rd, (uint64_t)k), a->q.d)) return kv_pow(kv_q(rn, rd), kv_b(b->q.n));
    }
    if (a->t == KT_CPX || b->t == KT_CPX || kv_x(a) < 0) {
        if (b->t == KT_RAT && kv_real(a) && kb_cmp(b->q.d, kb_u64(2)) == 0 && kb_is1(b->q.n)) return kv_sqrt(a);
        double p, q, r, s; kv_cx(a, &p, &q); kv_cx(b, &r, &s);
        if (a->t != KT_CPX && b->t == KT_DBL && b->x == floor(b->x)) return kv_d(pow(p, r));
        const double lr = log(hypot(p, q)), th = atan2(q, p), m = exp(r * lr - s * th), g = s * lr + r * th;
        if (a->t != KT_CPX) kc_note("negative base with a fractional power: this is the principal complex value; cbrt(x) or root(x, n) gives the real root");
        return kv_c(m * cos(g), m * sin(g));
    }
    if ((kc.digits || a->t == KT_BIG || b->t == KT_BIG) && a->t != KT_DBL && b->t != KT_DBL) return kv_f(b->t == KT_RAT && kb_cmp(b->q.d, kb_u64(2)) == 0 && kb_is1(b->q.n) ? kf_sqrt(kv_kf(a)) : kf_pow(kv_kf(a), kv_kf(b)));
    const double x = kv_x(a), y = kv_x(b);
    if (b->t == KT_RAT && y == 0.5) return kv_d(sqrt(x));
    return kv_d(pow(x, y));
}
static KcV *kv_sqrt(KcV *a) {
    if (a->t == KT_CPX) { const double m = hypot(a->c.re, a->c.im), r = sqrt((m + fabs(a->c.re)) / 2), i = a->c.im / (2 * r); return a->c.re >= 0 ? kv_c(r, i) : kv_c(fabs(i), a->c.im < 0 ? -r : r); }
    if (kv_real(a) && kv_x(a) < 0) { KcV *r = kv_sqrt(kv_neg(a)); return kv_c(0, kv_x(r)); }
    return kv_is0(a) ? kv_i(0) : kv_pow(a, kv_ii(1, 2));
}
/* copia inteira para a arena (laco longo que solta o que passou) */
static KcV *kv_dup(const KcV *a) {
    KcV *r = kv_new(a->t); *r = *a;
    if (kv_exact(a)) { r->q.n = kb_copy(a->q.n); r->q.d = a->t == KT_INT ? kc_one() : kb_copy(a->q.d); }
    else if (a->t == KT_BIG) r->f.m = kb_copy(a->f.m);
    else if (a->t == KT_STR) r->s = kc_str(a->s);
    else if (a->t == KT_LIST) { r->l.v = (KcV **)kc_alloc((size_t)(a->l.n + 1) * sizeof(KcV *)); for (int i = 0; i < a->l.n; i++) r->l.v[i] = kv_dup(a->l.v[i]); }
    else if (a->t == KT_QTY) { r->u.v = kv_dup(a->u.v); if (a->u.dv) r->u.dv = kv_dup(a->u.dv); }
    return r;
}
/* a arena cresceu muito desde a marca: guarda v, solta o resto. Texto, simbolico e esparso ficam como estao (nao solta) */
static int kv_plain(const KcV *a) { if (a->t == KT_LIST) { for (int i = 0; i < a->l.n; i++) if (!kv_plain(a->l.v[i])) return 0; return 1; } return a->t <= KT_BOOL || a->t == KT_DATE; }
static KcV *kv_keep(KcMark m, size_t tot, KcV *v) {
    if (kc.ar.total < tot + ((size_t)32 << 20) || !kv_plain(v)) return v;
    const KcArena sv = kc.ar; kc.ar.top = NULL; kc.ar.total = 0;      /* arena nova para a copia */
    jmp_buf jb; memcpy(&jb, &kc.jb, sizeof jb);
    if (setjmp(kc.jb)) { while (kc.ar.top) { KcChunk *c = kc.ar.top; kc.ar.top = c->prev; free(c); } kc.ar = sv; memcpy(&kc.jb, &jb, sizeof jb); longjmp(kc.jb, 1); }
    KcV *t = kv_dup(v); const KcArena nw = kc.ar; kc.ar = sv; kc_release(m); KcV *r = kv_dup(t);
    memcpy(&kc.jb, &jb, sizeof jb);
    KcArena f = nw; while (f.top) { KcChunk *c = f.top; f.top = c->prev; free(c); }
    return r;
}
