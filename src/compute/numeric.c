/* ---------- compute: metodos numericos ----------
 * Tudo em double. A expressao do usuario vira um programa de pilha (kf_comp); o que ele nao cobre cai no avaliador geral,
 * mais lento e com o mesmo resultado. Cada metodo confere o proprio erro e recusa em vez de devolver numero ruim calado. */
typedef struct KcB { struct KcB *up; const char *s; KcV *v; const char **par; int np; KcN *body; } KcB;      /* nome ligado: valor, ou funcao com corpo */
static KcV *kc_eval(const KcN *n, KcB *env);      /* eval.c */
static __thread KcB *kc_glob;      /* nomes definidos ate aqui no nivel de cima */
static KcB *kb_find(KcB *e, const char *s) { for (KcB *k = e; k; k = k->up) if (!strcmp(k->s, s)) return k; for (KcB *k = kc_glob; k && k != e; k = k->up) if (!strcmp(k->s, s)) return k; return NULL; }
static KcB *kb_bind(KcB *up, const char *s, KcV *v) { KcB *b = (KcB *)kc_zero(sizeof *b); b->up = up; b->s = s; b->v = v; return b; }

/* tenta f(a); 0 se deu erro (a mensagem fica fora do resultado) */
static int kc_try(void (*f)(void *), void *a) {
    jmp_buf sv; memcpy(&sv, &kc.jb, sizeof sv); const int dep = kc.depth, dg = kc.digits; const long pr = kc.prec; volatile int ok = 1;
    if (setjmp(kc.jb)) { ok = 0; kc.depth = dep; kc.digits = dg; kc.prec = pr; } else f(a);
    memcpy(&kc.jb, &sv, sizeof sv);
    if (!ok && kc_now() > kc.t_end) longjmp(kc.jb, 1);      /* prazo estourado nao e recuperavel */
    return ok;
}
enum { KX_C, KX_V, KX_ADD, KX_SUB, KX_MUL, KX_DIV, KX_NEG, KX_POW, KX_F1, KX_F2, KX_LT, KX_LE, KX_GT, KX_GE, KX_EQ, KX_NE, KX_AND, KX_OR, KX_NOT, KX_IF, KX_RND, KX_RNDN, KX_RNDI, KX_POWI };
typedef struct { int op, i; double v; double (*f1)(double); double (*f2)(double, double); } KcI;
typedef struct { KcI *c; int n, cap, sp, max, nv, inl; const char **var; const KcN *raw; KcB *env, *b0; KcV **slot; } KcFx;
static double kf_log1(double x) { return x > 0 ? log(x) : kc_nan(); }
static double kf_log10(double x) { return x > 0 ? log10(x) : kc_nan(); }
static double kf_log2(double x) { return x > 0 ? log2(x) : kc_nan(); }
static double kf_sq(double x) { return x >= 0 ? sqrt(x) : kc_nan(); }
static double kf_sec(double x) { return 1 / cos(x); }
static double kf_csc(double x) { return 1 / sin(x); }
static double kf_cot(double x) { return 1 / tan(x); }
static double kf_sgnd(double x) { return x > 0 ? 1 : x < 0 ? -1 : 0; }
static double kf_gam(double x) { return tgamma(x); }
static double kf_mod(double x, double y) { double m = fmod(x, y); if (m != 0 && (m < 0) != (y < 0)) m += y; return m; }
static double kf_idiv(double x, double y) { return floor(x / y); }
static double kf_logb(double x, double b) { return x > 0 && b > 0 ? log(x) / log(b) : kc_nan(); }
static double kf_root(double x, double n) { return x < 0 && fmod(n, 2) != 0 ? -pow(-x, 1 / n) : pow(x, 1 / n); }
static double kf_max(double a, double b) { return a > b ? a : b; }
static double kf_min(double a, double b) { return a < b ? a : b; }
static double kf_npdf(double x) { return ks_pdf('n', x, 0, 1); }
static double kf_ncdf(double x) { return ks_cdf('n', x, 0, 1); }
static const struct { const char *n; double (*f)(double); } kf_t1[] = {
    {"sin", sin}, {"cos", cos}, {"tan", tan}, {"asin", asin}, {"acos", acos}, {"atan", atan}, {"sinh", sinh}, {"cosh", cosh}, {"tanh", tanh}, {"asinh", asinh}, {"acosh", acosh}, {"atanh", atanh}, {"exp", exp}, {"ln", kf_log1}, {"log", kf_log1}, {"log10", kf_log10}, {"log2", kf_log2},
    {"sqrt", kf_sq}, {"cbrt", cbrt}, {"abs", fabs}, {"floor", floor}, {"ceil", ceil}, {"erf", erf}, {"erfc", erfc}, {"gamma", kf_gam}, {"lgamma", ks_lgam}, {"sec", kf_sec}, {"csc", kf_csc}, {"cot", kf_cot}, {"sign", kf_sgnd}, {"expm1", expm1}, {"log1p", log1p}, {"normpdf", kf_npdf}, {"normcdf", kf_ncdf}, {"trunc", trunc}};
static const struct { const char *n; double (*f)(double, double); } kf_t2[] = {{"atan2", atan2}, {"hypot", hypot}, {"pow", pow}, {"mod", kf_mod}, {"min", kf_min}, {"max", kf_max}, {"log", kf_logb}, {"root", kf_root}};
static int kf_emit(KcFx *f, int op, double v, int d) {      /* d: quanto a pilha cresce */
    if (f->n == f->cap) { KcI *c = (KcI *)kc_zero((size_t)f->cap * 2 * sizeof *c); memcpy(c, f->c, (size_t)f->n * sizeof *c); f->c = c; f->cap *= 2; }
    if (f->n > 20000) return 0;
    KcI *c = &f->c[f->n++]; memset(c, 0, sizeof *c); c->op = op; c->v = v; f->sp += d; if (f->sp > f->max) f->max = f->sp;
    return f->sp < 120;
}
static int kc_constd(const char *s, double *v) { if (!strcmp(s, "pi")) *v = M_PI; else if (!strcmp(s, "e")) *v = M_E; else if (!strcmp(s, "tau")) *v = 2 * M_PI; else if (!strcmp(s, "phi")) *v = 1.618033988749894848; else return 0; return 1; }
static int kf_comp(KcFx *f, const KcN *n, KcB *env) {
    double d;
    switch (n->t) {
        case NK_NUM: if (n->v->t == KT_SYM) return kf_comp(f, n->v->y, env); if (!kv_real(n->v)) return 0; return kf_emit(f, KX_C, kv_x(n->v), 1);
        case NK_SYM: {
            for (int i = 0; i < f->nv; i++) if (!strcmp(f->var[i], n->s)) { if (!kf_emit(f, KX_V, 0, 1)) return 0; f->c[f->n - 1].i = i; return 1; }
            const KcB *b = kb_find(env, n->s);
            if (b) { if (b->body || !b->v) return 0; if (b->v->t == KT_SYM) return kf_comp(f, b->v->y, env); if (!kv_real(b->v)) return 0; return kf_emit(f, KX_C, kv_x(b->v), 1); }
            return kc_constd(n->s, &d) ? kf_emit(f, KX_C, d, 1) : 0;
        }
        case NK_ADD: case NK_MUL: if (!kf_comp(f, n->a[0], env)) return 0; for (int i = 1; i < n->n; i++) if (!kf_comp(f, n->a[i], env) || !kf_emit(f, n->t == NK_ADD ? KX_ADD : KX_MUL, 0, -1)) return 0; return 1;
        case NK_POW: { const KcN *e = n->a[1]; int64_t k;
            if (e->t == NK_NUM && kv_real(e->v) && kv_x(e->v) == 0.5) { if (!kf_comp(f, n->a[0], env) || !kf_emit(f, KX_F1, 0, 0)) return 0; f->c[f->n - 1].f1 = kf_sq; return 1; }
            if (kn_int(e, &k) && k >= 0 && k <= 4) { if (!kf_comp(f, n->a[0], env) || !kf_emit(f, KX_POWI, 0, 0)) return 0; f->c[f->n - 1].i = (int)k; return 1; } }
            /* fallthrough */
        case NK_SUB: case NK_DIV: return kf_comp(f, n->a[0], env) && kf_comp(f, n->a[1], env) && kf_emit(f, n->t == NK_SUB ? KX_SUB : n->t == NK_DIV ? KX_DIV : KX_POW, 0, -1);
        case NK_MOD: case NK_IDIV: if (!kf_comp(f, n->a[0], env) || !kf_comp(f, n->a[1], env) || !kf_emit(f, KX_F2, 0, -1)) return 0; f->c[f->n - 1].f2 = n->t == NK_MOD ? kf_mod : kf_idiv; return 1;
        case NK_NEG: return kf_comp(f, n->a[0], env) && kf_emit(f, KX_NEG, 0, 0);
        case NK_PCT: return kf_comp(f, n->a[0], env) && kf_emit(f, KX_C, 100, 1) && kf_emit(f, KX_DIV, 0, -1);
        case NK_NOT: return kf_comp(f, n->a[0], env) && kf_emit(f, KX_NOT, 0, 0);
        case NK_AND: case NK_OR: return kf_comp(f, n->a[0], env) && kf_comp(f, n->a[1], env) && kf_emit(f, n->t == NK_AND ? KX_AND : KX_OR, 0, -1);
        case NK_CMP: { const char *s = n->s; const int op = !strcmp(s, "<") ? KX_LT : !strcmp(s, "<=") ? KX_LE : !strcmp(s, ">") ? KX_GT : !strcmp(s, ">=") ? KX_GE : !strcmp(s, "==") ? KX_EQ : KX_NE; return kf_comp(f, n->a[0], env) && kf_comp(f, n->a[1], env) && kf_emit(f, op, 0, -1); }
        case NK_CALL: {
            const KcB *b = kb_find(env, n->s);
            if (b && b->body) {
                if (b->np != n->n || f->inl > 40) return 0;
                KcN *body = b->body; const char **tmp = (const char **)kc_alloc((size_t)(n->n + 1) * sizeof *tmp);
                for (int i = 0; i < n->n; i++) { char t[40]; snprintf(t, sizeof t, "\x01%d_%d", f->inl, i); tmp[i] = kc_str(t); body = kn_subst(body, b->par[i], kn_symb(tmp[i])); }      /* nomes novos: f(y) dentro de g(x) nao captura */
                for (int i = 0; i < n->n; i++) body = kn_subst(body, tmp[i], n->a[i]);
                f->inl++; const int r = kf_comp(f, body, env); return r;
            }
            if (!strcmp(n->s, "rand") && !n->n) return kf_emit(f, KX_RND, 0, 1);
            if (!strcmp(n->s, "randn") && !n->n) return kf_emit(f, KX_RNDN, 0, 1);
            if (!strcmp(n->s, "randn") && n->n == 2) return kf_emit(f, KX_RNDN, 0, 1) && kf_comp(f, n->a[1], env) && kf_emit(f, KX_MUL, 0, -1) && kf_comp(f, n->a[0], env) && kf_emit(f, KX_ADD, 0, -1);
            if (!strcmp(n->s, "randint") && n->n == 2) return kf_comp(f, n->a[0], env) && kf_comp(f, n->a[1], env) && kf_emit(f, KX_RNDI, 0, -1);
            if (!strcmp(n->s, "if") && n->n == 3) return kf_comp(f, n->a[0], env) && kf_comp(f, n->a[1], env) && kf_comp(f, n->a[2], env) && kf_emit(f, KX_IF, 0, -2);
            if (n->n == 1) for (size_t i = 0; i < sizeof kf_t1 / sizeof *kf_t1; i++) if (!strcmp(kf_t1[i].n, n->s)) { if (!kf_comp(f, n->a[0], env) || !kf_emit(f, KX_F1, 0, 0)) return 0; f->c[f->n - 1].f1 = kf_t1[i].f; return 1; }
            if (n->n == 2) for (size_t i = 0; i < sizeof kf_t2 / sizeof *kf_t2; i++) if (!strcmp(kf_t2[i].n, n->s)) { if (!kf_comp(f, n->a[0], env) || !kf_comp(f, n->a[1], env) || !kf_emit(f, KX_F2, 0, -1)) return 0; f->c[f->n - 1].f2 = kf_t2[i].f; return 1; }
            return 0;
        }
        default: return 0;
    }
}
static KcFx *kf_make(const KcN *n, const char **var, int nv, KcB *env) {
    KcFx *f = (KcFx *)kc_zero(sizeof *f); f->cap = 32; f->c = (KcI *)kc_zero(32 * sizeof *f->c); f->var = var; f->nv = nv; f->raw = n; f->env = env;
    if (!kf_comp(f, n, env)) { f->n = 0; f->slot = (KcV **)kc_alloc((size_t)(nv + 1) * sizeof(KcV *)); KcB *b = env; for (int i = 0; i < nv; i++) { f->slot[i] = kv_new(KT_DBL); b = kb_bind(b, var[i], f->slot[i]); } f->b0 = b; }
    return f;
}
static double kf_run(const KcFx *f, const double *x) {
    if (!f->n) {
        for (int i = 0; i < f->nv; i++) f->slot[i]->x = x[i];
        const KcMark m = kc_mark(); const int dg = kc.digits; kc.digits = 0; KcV *v = kc_eval(f->raw, f->b0); kc.digits = dg;
        const double r = v->t == KT_CPX ? kc_nan() : kv_x(v); kc_release(m); return r;
    }
    double s[128]; int p = -1; kc_tickn((unsigned)f->n);
    for (const KcI *c = f->c, *e = c + f->n; c < e; c++) switch (c->op) {
        case KX_C: s[++p] = c->v; break;
        case KX_V: s[++p] = x[c->i]; break;
        case KX_ADD: p--; s[p] += s[p + 1]; break;
        case KX_SUB: p--; s[p] -= s[p + 1]; break;
        case KX_MUL: p--; s[p] *= s[p + 1]; break;
        case KX_DIV: p--; s[p] /= s[p + 1]; break;
        case KX_NEG: s[p] = -s[p]; break;
        case KX_POW: p--; s[p] = pow(s[p], s[p + 1]); break;
        case KX_POWI: { const double b = s[p]; s[p] = c->i == 0 ? 1 : c->i == 1 ? b : c->i == 2 ? b * b : c->i == 3 ? b * b * b : b * b * b * b; break; }
        case KX_F1: s[p] = c->f1(s[p]); break;
        case KX_F2: p--; s[p] = c->f2(s[p], s[p + 1]); break;
        case KX_LT: p--; s[p] = s[p] < s[p + 1]; break;
        case KX_LE: p--; s[p] = s[p] <= s[p + 1]; break;
        case KX_GT: p--; s[p] = s[p] > s[p + 1]; break;
        case KX_GE: p--; s[p] = s[p] >= s[p + 1]; break;
        case KX_EQ: p--; s[p] = s[p] == s[p + 1]; break;
        case KX_NE: p--; s[p] = s[p] != s[p + 1]; break;
        case KX_AND: p--; s[p] = s[p] != 0 && s[p + 1] != 0; break;
        case KX_OR: p--; s[p] = s[p] != 0 || s[p + 1] != 0; break;
        case KX_NOT: s[p] = s[p] == 0; break;
        case KX_IF: p -= 2; s[p] = s[p] != 0 ? s[p + 1] : s[p + 2]; break;
        case KX_RND: s[++p] = kc_rand01(); break;
        case KX_RNDN: s[++p] = kc_randn(); break;
        case KX_RNDI: p--; s[p] = floor(s[p] + kc_rand01() * (s[p + 1] - s[p] + 1)); break;
    }
    return s[0];
}
static double kf_at(const KcFx *f, double x) { return kf_run(f, &x); }

/* ---- integral: Gauss-Kronrod 10/21 adaptativo; limite infinito por x = a + (1 - t)/t, com o infinito em t = 0 ---- */
typedef struct { const KcFx *f; int inf; double a, b; } KcQ;      /* inf: 0 nao, 1 [a, inf), 2 (-inf, b] */
static double kq_f(const KcQ *q, double t) {
    double x = t, w = 1;
    if (q->inf) { x = (1 - t) / t; w = 1 / (t * t); x = q->inf == 1 ? q->a + x : q->b - x; }
    const double y = kf_at(q->f, x) * w; return kc_fin(y) ? y : 0;      /* singularidade num ponto: medida zero */
}
static double kq_gk(const KcQ *q, double a, double b, double *err) {
    static const double x[11] = {0.995657163025808080735527280689003, 0.973906528517171720077964012084452, 0.930157491355708226001207180059508, 0.865063366688984510732096688423493, 0.780817726586416897063717578345042, 0.679409568299024406234327365114874, 0.562757134668604683339000099272694, 0.433395394129247190799265943165784, 0.294392862701460198131126603103866, 0.14887433898163121088482600112972, 0};
    static const double w[11] = {0.011694638867371874278064396062192, 0.03255816230796472747881897245939, 0.05475589657435199603138130024458, 0.07503967481091995276704314091619, 0.093125454583697605535065465083366, 0.109387158802297641899210590325805, 0.123491976262065851077958109585166, 0.134709217311473325928054001771707, 0.142775938577060080797094273138717, 0.147739104901338491374841515972068, 0.149445554002916905664936468389821};
    static const double g[5] = {0.066671344308688137593568809893332, 0.149451349150580593145871339657770, 0.219086362515982043995534934228163, 0.269266719309996355091226921569469, 0.295524224714752870173815619188769};
    const double c = (a + b) / 2, h = (b - a) / 2, f0 = kq_f(q, c); double k = f0 * w[10], s = 0, ab = fabs(k);
    for (int i = 0; i < 10; i++) { const double p = kq_f(q, c - h * x[i]), r = kq_f(q, c + h * x[i]); k += w[i] * (p + r); ab += w[i] * (fabs(p) + fabs(r)); if (i & 1) s += g[i / 2] * (p + r); }
    double e = fabs((k - s) * h); ab *= fabs(h); if (ab > 0 && e > 0) { const double t = pow(200 * e / ab, 1.5); e = t < 1 ? ab * t : e; } if (e < 2e-16 * ab) e = 2e-16 * ab;
    *err = e; return k * h;
}
static double kq_integral(const KcFx *f, double a, double b, double *err) {      /* a, b podem ser infinitos */
    double sg = 1; if (a > b) { const double t = a; a = b; b = t; sg = -1; } if (a == b) { *err = 0; return 0; }
    const int ia = !kc_fin(a), ib = !kc_fin(b); if (ia && ib) { double e1, e2; const double v = kq_integral(f, a, 0, &e1) + kq_integral(f, 0, b, &e2); *err = e1 + e2; return sg * v; } KcQ q = {f, ib ? 1 : ia ? 2 : 0, a, b}; const double lo = q.inf ? 0 : a, hi = q.inf ? 1 : b;
    enum { MAXI = 4000 }; typedef struct { double a, b, v, e; } Iv; const KcMark mk = kc_mark(); Iv *h = (Iv *)kc_alloc((MAXI + 2) * sizeof *h); int n = 0; double s = 0, e = 0;
    for (int i = 0; i < 8; i++) { Iv v = {lo + (hi - lo) * i / 8, lo + (hi - lo) * (i + 1) / 8, 0, 0}; v.v = kq_gk(&q, v.a, v.b, &v.e); h[n++] = v; }
    for (;;) {
        s = e = 0; int m = 0; for (int i = 0; i < n; i++) { s += h[i].v; e += h[i].e; if (h[i].e > h[m].e) m = i; }
        if (e <= 1e-13 * fabs(s) || e < 1e-300 || n >= MAXI || fabs(h[m].b - h[m].a) < 1e-15 * (fabs(h[m].a) + fabs(h[m].b))) break;
        const int batch = n > 64 ? n / 8 : 1; const double lim = batch > 1 ? h[m].e * 0.25 : h[m].e;
        for (int i = 0, k = n; i < k && n < MAXI; i++) if (h[i].e >= lim) { Iv r = h[i]; const double c = (r.a + r.b) / 2; h[i].b = c; r.a = c; h[i].v = kq_gk(&q, h[i].a, h[i].b, &h[i].e); r.v = kq_gk(&q, r.a, r.b, &r.e); h[n++] = r; }
        kc_tick();
    }
    /* singularidade que nao se integra (1/x em 0): os pedacos cada vez menores junto dela nao deixam de contar */
    double small = 0, all = 0; for (int i = 0; i < n; i++) { all += fabs(h[i].v); if (h[i].b - h[i].a < 1e-15 * (hi - lo)) small += fabs(h[i].v); } if (small > 0.3 * all) e = fabs(s) + 1;
    kc_release(mk); *err = e; return sg * s;
}
static double kq_checked(const KcFx *f, double a, double b) {
    double e; const double v = kq_integral(f, a, b, &e);
    if (!kc_fin(v) || e > 1e-3 * (fabs(v) + 1e-6) + 1e-9) kc_fail("the integral does not converge in this interval (estimated error %.2g for a value of %.6g): it may diverge at a singularity. Next: check where the function goes to infinity and split or change the interval", e, v);
    if (e > 1e-9 * fabs(v) && e > 1e-12) kc_note("estimated error of the integral: %.1g", e);
    return v;
}

/* ---- raizes ---- */
static double kr_brent(const KcFx *f, double a, double b, double fa, double fb) {
    double c = a, fc = fa, d = b - a, e = d;
    for (int i = 0; i < 300; i++) {
        if ((fb > 0) == (fc > 0)) { c = a; fc = fa; d = e = b - a; }
        if (fabs(fc) < fabs(fb)) { a = b; b = c; c = a; fa = fb; fb = fc; fc = fa; }
        const double tol = 2.3e-16 * fabs(b) + 1e-300, m = (c - b) / 2; if (fabs(m) <= tol || fb == 0) return b;
        if (fabs(e) >= tol && fabs(fa) > fabs(fb)) {
            const double s = fb / fa; double p, q; if (a == c) { p = 2 * m * s; q = 1 - s; } else { const double r = fb / fc, t = fa / fc; p = s * (2 * m * t * (t - r) - (b - a) * (r - 1)); q = (t - 1) * (r - 1) * (s - 1); }
            if (p > 0) q = -q; else p = -p;
            if (2 * p < fmin(3 * m * q - fabs(tol * q), fabs(e * q))) { e = d; d = p / q; } else d = e = m;
        } else d = e = m;
        a = b; fa = fb; b += fabs(d) > tol ? d : m > 0 ? tol : -tol; fb = kf_at(f, b);
    }
    return b;
}
static int kr_scan(const KcFx *f, double lo, double hi, int n, double *out, int max) {      /* troca de sinal numa grade, depois Brent; polo nao conta */
    int k = 0; double x0 = lo, f0 = kf_at(f, lo);
    for (int i = 1; i <= n && k < max; i++) {
        const double x1 = lo + (hi - lo) * i / n, f1 = kf_at(f, x1);
        if (f0 == 0) { if (!k || fabs(out[k - 1] - x0) > 1e-9 * (1 + fabs(x0))) out[k++] = x0; }
        else if (kc_fin(f0) && kc_fin(f1) && f1 != 0 && (f0 > 0) != (f1 > 0)) { const double r = kr_brent(f, x0, x1, f0, f1), y = fabs(kf_at(f, r)); if (y <= 1e-6 * (fabs(f0) + fabs(f1))) out[k++] = r; }
        x0 = x1; f0 = f1;
    }
    if (f0 == 0 && k < max) out[k++] = x0;
    return k;
}
static double kr_newton(const KcFx *f, double x) {      /* a partir de um chute: Newton com passo contido, depois cerca */
    for (int i = 0; i < 200; i++) {
        const double y = kf_at(f, x), h = 1e-6 * (1 + fabs(x)), d = (kf_at(f, x + h) - kf_at(f, x - h)) / (2 * h); if (y == 0) return x;
        if (!kc_fin(y) || !kc_fin(d) || d == 0) break;
        double s = y / d; const double lim = 10 * (1 + fabs(x)); if (fabs(s) > lim) s = s > 0 ? lim : -lim;
        int g = 0; while (g < 40 && !(fabs(kf_at(f, x - s)) < fabs(y))) { s /= 2; g++; }
        if (g == 40) { if (fabs(y) < 1e-9 * (1 + fabs(d))) return x; break; }
        x -= s; if (fabs(s) <= 4e-16 * fabs(x)) return x;
    }
    for (double w = 0.01 * (1 + fabs(x)); w < 1e6 * (1 + fabs(x)); w *= 2) { double r[1]; if (kr_scan(f, x - w, x + w, 64, r, 1)) return r[0]; }
    kc_fail("no root was found near %.6g. Next: give an interval where the function changes sign, solve(f, x, a, b), or another starting point", x);
}
static int kp_roots(const double *c, int n, double *re, double *im) {      /* Aberth; c do grau 0 ao n */
    KcC z[256]; if (n > 255 || c[n] == 0) return 0;
    double r = 0; for (int i = 0; i < n; i++) r = fmax(r, pow(fabs(c[i] / c[n]), 1.0 / (n - i))); if (r == 0) { for (int i = 0; i < n; i++) re[i] = im[i] = 0; return 1; }
    for (int i = 0; i < n; i++) { const double t = 2 * M_PI * i / n + 0.4; z[i] = kc_cx(r * cos(t), r * sin(t)); }
    for (int it = 0; it < 500; it++) {
        double mx = 0;
        for (int i = 0; i < n; i++) {
            KcC p = c[n], d = 0; double b = fabs(c[n]); const double az = cabs(z[i]); for (int j = n - 1; j >= 0; j--) { d = d * z[i] + p; p = p * z[i] + c[j]; b = b * az + fabs(c[j]); }
            if (cabs(p) <= 1e-16 * b) continue;
            KcC s = 0; for (int j = 0; j < n; j++) if (j != i) { const KcC w = z[i] - z[j]; s += 1 / (cabs(w) > 0 ? w : 1e-300); }
            const KcC q = d == 0 ? 1e-3 : p / d, st = q / (1 - q * s); if (!kc_fin(cabs(st))) return 0;
            z[i] -= st; mx = fmax(mx, cabs(st) / (az + 1e-300));
        }
        kc_tickn((unsigned)(n * n)); if (mx < 1e-16) break;
    }
    for (int i = 0; i < n; i++) { re[i] = creal(z[i]); im[i] = cimag(z[i]); if (fabs(im[i]) < 1e-14 * (fabs(re[i]) + r * 1e-2)) im[i] = 0; if (fabs(re[i]) < 1e-15 * fabs(im[i])) re[i] = 0; }
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if ((im[i] != 0) > (im[j] != 0) || ((im[i] != 0) == (im[j] != 0) && (re[j] < re[i] - 1e-12 * r || (fabs(re[j] - re[i]) <= 1e-12 * r && im[j] < im[i])))) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    return 1;
}

/* ---- sistemas, minimos, ajuste ---- */
static int kd_lusolve(double *a, double *b, int n) {      /* no lugar; 0 se singular */
    for (int c = 0; c < n; c++) {
        int p = c; for (int i = c + 1; i < n; i++) if (fabs(a[i * n + c]) > fabs(a[p * n + c])) p = i;
        if (!(fabs(a[p * n + c]) > 1e-300)) return 0;
        if (p != c) { for (int j = 0; j < n; j++) { const double t = a[p * n + j]; a[p * n + j] = a[c * n + j]; a[c * n + j] = t; } const double t = b[p]; b[p] = b[c]; b[c] = t; }
        for (int i = c + 1; i < n; i++) { const double k = a[i * n + c] / a[c * n + c]; if (k != 0) { for (int j = c; j < n; j++) a[i * n + j] -= k * a[c * n + j]; b[i] -= k * b[c]; } }
    }
    for (int i = n - 1; i >= 0; i--) { for (int j = i + 1; j < n; j++) b[i] -= a[i * n + j] * b[j]; b[i] /= a[i * n + i]; }
    return 1;
}
static double kd_norm(const double *x, int n) { double s = 0; for (int i = 0; i < n; i++) s = hypot(s, x[i]); return s; }
static void kr_system(KcFx **f, int m, int n, double *x, const char *who) {      /* Gauss-Newton/Levenberg em m equacoes e n incognitas */
    double *r = kc_dbl((size_t)m), *J = kc_dbl((size_t)m * (size_t)n), *A = kc_dbl((size_t)n * (size_t)n), *g = kc_dbl((size_t)n), *y = kc_dbl((size_t)n), *r2 = kc_dbl((size_t)m), l = 1e-3; for (int i = 0; i < m; i++) r[i] = kf_run(f[i], x);
    double s = kd_norm(r, m); if (!kc_fin(s)) kc_fail("%s: the function is not defined at the starting point. Next: give another starting point", who);
    for (int it = 0, still = 0; it < 500 && s > 0 && still < 3; it++) {
        for (int j = 0; j < n; j++) { const double h = 6e-6 * (1 + fabs(x[j])), t = x[j]; for (int i = 0; i < m; i++) { x[j] = t + h; const double p = kf_run(f[i], x); x[j] = t - h; J[i * n + j] = (p - kf_run(f[i], x)) / (2 * h); } x[j] = t; }
        int ok = 0;
        for (int tr = 0; tr < 40 && !ok; tr++) {
            for (int a = 0; a < n; a++) { g[a] = 0; for (int i = 0; i < m; i++) g[a] -= J[i * n + a] * r[i]; for (int b = 0; b < n; b++) { double t = 0; for (int i = 0; i < m; i++) t += J[i * n + a] * J[i * n + b]; A[a * n + b] = t; } A[a * n + a] *= 1 + l; A[a * n + a] += 1e-300; }
            if (kd_lusolve(A, g, n)) { for (int j = 0; j < n; j++) y[j] = x[j] + g[j]; for (int i = 0; i < m; i++) r2[i] = kf_run(f[i], y); const double s2 = kd_norm(r2, m); if (kc_fin(s2) && s2 <= s) { ok = 1; still = s2 > s * (1 - 1e-12) || kd_norm(g, n) < 1e-15 * (kd_norm(x, n) + 1e-300) ? still + 1 : 0; memcpy(x, y, (size_t)n * 8); memcpy(r, r2, (size_t)m * 8); s = s2; l = l > 1e-14 ? l / 10 : 0; break; } }
            l = l * 10 + 1e-12; if (l > 1e14) break;
        }
        if (!ok) break;
        kc_tick();
    }
}
static double kn_nm(const KcFx *f, double *x, int n, double sg) {      /* Nelder-Mead */
    double *p = kc_dbl((size_t)(n + 1) * (size_t)n), *y = kc_dbl((size_t)n + 1), *c = kc_dbl((size_t)n), *t = kc_dbl((size_t)n), *u = kc_dbl((size_t)n);
    #define KFV(v) ({ const double z_ = sg * kf_run(f, v); kc_fin(z_) ? z_ : 1e300; })
    for (int i = 0; i <= n; i++) { for (int j = 0; j < n; j++) p[i * n + j] = x[j] + (i == j + 1 ? (x[j] != 0 ? 0.1 * fabs(x[j]) : 0.1) : 0); y[i] = KFV(p + i * n); }
    for (int it = 0; it < 2000 * n; it++) {
        int b = 0, w = 0, s = 0; for (int i = 0; i <= n; i++) { if (y[i] < y[b]) b = i; if (y[i] > y[w]) w = i; } s = b; for (int i = 0; i <= n; i++) if (i != w && y[i] > y[s]) s = i;
        if (fabs(y[w] - y[b]) <= 1e-15 * (fabs(y[b]) + 1e-300)) { double d = 0; for (int j = 0; j < n; j++) d = fmax(d, fabs(p[w * n + j] - p[b * n + j])); if (d < 1e-9 * (1 + kd_norm(p + b * n, n))) break; }
        for (int j = 0; j < n; j++) { c[j] = 0; for (int i = 0; i <= n; i++) if (i != w) c[j] += p[i * n + j] / n; t[j] = 2 * c[j] - p[w * n + j]; }
        double v = KFV(t);
        if (v < y[b]) { for (int j = 0; j < n; j++) u[j] = 3 * c[j] - 2 * p[w * n + j]; const double z = KFV(u); if (z < v) { memcpy(t, u, (size_t)n * 8); v = z; } }
        else if (v >= y[s]) { for (int j = 0; j < n; j++) u[j] = v < y[w] ? 1.5 * c[j] - 0.5 * p[w * n + j] : 0.5 * (c[j] + p[w * n + j]); const double z = KFV(u); if (z < fmin(v, y[w])) { memcpy(t, u, (size_t)n * 8); v = z; } else { for (int i = 0; i <= n; i++) if (i != b) { for (int j = 0; j < n; j++) p[i * n + j] = 0.5 * (p[i * n + j] + p[b * n + j]); y[i] = KFV(p + i * n); } continue; } }
        memcpy(p + w * n, t, (size_t)n * 8); y[w] = v;
    }
    int b = 0; for (int i = 0; i <= n; i++) if (y[i] < y[b]) b = i;
    memcpy(x, p + b * n, (size_t)n * 8); return y[b];
}
static void kn_grad(const KcFx *f, KcFx **g, double *x, int n, double sg, double *o) {
    for (int j = 0; j < n; j++) { if (g) { o[j] = sg * kf_run(g[j], x); if (kc_fin(o[j])) continue; } const double h = 6e-6 * (1 + fabs(x[j])), t = x[j]; x[j] = t + h; const double p = kf_run(f, x); x[j] = t - h; o[j] = sg * (p - kf_run(f, x)) / (2 * h); x[j] = t; }
}
static double kn_bfgs(const KcFx *f, KcFx **g, double *x, int n, double sg) {
    double *H = kc_dbl((size_t)n * (size_t)n), *d = kc_dbl((size_t)n), *a = kc_dbl((size_t)n), *b = kc_dbl((size_t)n), *y = kc_dbl((size_t)n), *s = kc_dbl((size_t)n), *q = kc_dbl((size_t)n), v = KFV(x); for (int i = 0; i < n; i++) H[i * n + i] = 1;
    kn_grad(f, g, x, n, sg, a);
    for (int it = 0, rs = 0; it < 2000; it++) {
        if (kd_norm(a, n) < 1e-14) break;
        double dg = 0; for (int i = 0; i < n; i++) { d[i] = 0; for (int j = 0; j < n; j++) d[i] -= H[i * n + j] * a[j]; dg += d[i] * a[i]; }
        if (!(dg < 0)) { for (int i = 0; i < n * n; i++) H[i] = i % (n + 1) == 0; for (int i = 0; i < n; i++) d[i] = -a[i]; dg = -kd_norm(a, n) * kd_norm(a, n); }
        double t = 1, w = v; int ok = 0; for (int k = 0; k < 60; k++, t /= 2) { for (int i = 0; i < n; i++) y[i] = x[i] + t * d[i]; w = KFV(y); if (w <= v + 1e-4 * t * dg) { ok = 1; break; } }
        if (!ok) { if (rs++) break; for (int i = 0; i < n * n; i++) H[i] = i % (n + 1) == 0; continue; }
        kn_grad(f, g, y, n, sg, b); double sy = 0, m = 0; for (int i = 0; i < n; i++) { s[i] = y[i] - x[i]; q[i] = b[i] - a[i]; sy += s[i] * q[i]; m = fmax(m, fabs(s[i]) / (1e-300 + fabs(y[i]) + 1e-8)); }
        memcpy(x, y, (size_t)n * 8); memcpy(a, b, (size_t)n * 8); v = w; if (m < 1e-16) break;
        if (sy > 1e-300) { double *Hq = d, qh = 0; for (int i = 0; i < n; i++) { Hq[i] = 0; for (int j = 0; j < n; j++) Hq[i] += H[i * n + j] * q[j]; qh += q[i] * Hq[i]; } for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) H[i * n + j] += (1 + qh / sy) * s[i] * s[j] / sy - (Hq[i] * s[j] + s[i] * Hq[j]) / sy; }
        if (v < -1e200) kc_fail("the function has no lower bound in this direction. Next: check the sign, or use maximize");
        rs = 0; kc_tick();
    }
    return v;
}
static double kn_golden(const KcFx *f, double a, double b, double sg) {      /* minimo num intervalo: grade e secao aurea */
    int m = 0; double bv = 1e301; for (int i = 0; i <= 400; i++) { const double x = a + (b - a) * i / 400, v = KFV(&x); if (v < bv) { bv = v; m = i; } }
    const double A = a, B = b, w = (b - a) / 400; a = fmax(A, A + w * (m - 1)); b = fmin(B, A + w * (m + 1)); const double g = 0.3819660112501051; double c = a + g * (b - a), d = b - g * (b - a), fc = KFV(&c), fd = KFV(&d);
    while (fabs(b - a) > 1e-9 * (fabs(a) + fabs(b)) + 1e-14) { if (fc < fd) { b = d; d = c; fd = fc; c = a + g * (b - a); fc = KFV(&c); } else { a = c; c = d; fc = fd; d = b - g * (b - a); fd = KFV(&d); } }
    const double x = (a + b) / 2, v = KFV(&x); const double va = KFV(&A), vb = KFV(&B); return va < v ? A : vb < v ? B : x;
}
/* programacao linear exata: min c x, A x <= b, E x = f, x >= 0; simplex de duas fases com a regra de Bland */
static KcV *ko_linprog(const KcV *c, const KcV *A, const KcV *b, const KcV *E, const KcV *f, int max) {
    const int n = c->t == KT_LIST ? c->l.n : 0, m1 = A && A->t == KT_LIST ? A->l.n : 0, m2 = E && E->t == KT_LIST ? E->l.n : 0, m = m1 + m2; if (!n) kc_fail("the costs must be a list, one per variable. Next: linprog(c, A, b)");
    if ((m1 && (b->t != KT_LIST || b->l.n != m1)) || (m2 && (!f || f->t != KT_LIST || f->l.n != m2))) kc_fail("each constraint row needs its right side. Next: check that A and b (and Aeq and beq) have the same number of rows");
    const int w = n + m1 + m + 1; KcV *T = kl_new(m + 1, w); int *bs = (int *)kc_alloc((size_t)(m + 1) * sizeof *bs);
    for (int i = 0; i < m; i++) {
        const KcV *row = i < m1 ? A->l.v[i] : E->l.v[i - m1]; if (row->t != KT_LIST || row->l.n != n) kc_fail("constraint %d has %d coefficients and there are %d variables. Next: write a 0 for a variable that does not appear", i, row->t == KT_LIST ? row->l.n : 1, n);
        KcV *r = i < m1 ? b->l.v[i] : f->l.v[i - m1]; const int ng = kv_x(r) < 0; for (int j = 0; j < n; j++) KM(T, i, j) = ng ? kv_neg(row->l.v[j]) : row->l.v[j];
        if (i < m1) KM(T, i, n + i) = kv_i(ng ? -1 : 1);
        KM(T, i, n + m1 + i) = kv_i(1); KM(T, i, w - 1) = ng ? kv_neg(r) : r; bs[i] = i < m1 && !ng ? n + i : n + m1 + i;
    }
    const int art = n + m1; KcV **z = T->l.v[m]->l.v;
    for (int ph = 1; ph <= 2; ph++) {
        for (int j = 0; j < w; j++) z[j] = ph == 1 ? kv_i(j >= art && j < w - 1) : j < n ? (max ? kv_neg(c->l.v[j]) : c->l.v[j]) : kv_i(0);
        for (int i = 0; i < m; i++) { KcV *k = z[bs[i]]; if (!kv_is0(k)) for (int j = 0; j < w; j++) z[j] = kv_sub(z[j], kv_mul(k, KM(T, i, j))); }
        for (;;) {
            int e = -1; for (int j = 0; j < (ph == 1 ? w - 1 : art) && e < 0; j++) if (kv_x(z[j]) < (kv_exact(z[j]) ? 0 : -1e-11)) e = j;
            if (e < 0) break;
            int l = -1; KcV *best = NULL; for (int i = 0; i < m; i++) if (kv_x(KM(T, i, e)) > (kv_exact(KM(T, i, e)) ? 0 : 1e-11)) { KcV *q = kv_div(KM(T, i, w - 1), KM(T, i, e)); const int k = l < 0 ? -1 : kv_cmp(q, best); if (k < 0 || (!k && bs[i] < bs[l])) { l = i; best = q; } }
            if (l < 0) kc_fail("the problem is unbounded: the objective can improve forever. Next: check for a missing constraint, or swap linprog (minimum) and linprogmax (maximum)");
            KcV *p = KM(T, l, e); for (int j = 0; j < w; j++) KM(T, l, j) = kv_div(KM(T, l, j), p); for (int i = 0; i <= m; i++) if (i != l && !kv_is0(KM(T, i, e))) { KcV *k = KM(T, i, e); for (int j = 0; j < w; j++) KM(T, i, j) = kv_sub(KM(T, i, j), kv_mul(k, KM(T, l, j))); } bs[l] = e;
            kc_tick();
        }
        if (ph == 1) {
            if (kv_x(z[w - 1]) < (kv_exact(z[w - 1]) ? 0 : -1e-9)) kc_fail("no point satisfies all the constraints. Next: check the signs (A x <= b; write a >= constraint with both sides negated)");
            for (int i = 0; i < m; i++) if (bs[i] >= art) for (int j = 0; j < art; j++) if (kv_absd(KM(T, i, j)) > 1e-11) {      /* artificial na base com valor 0: troca */
                KcV *p = KM(T, i, j); for (int k = 0; k < w; k++) KM(T, i, k) = kv_div(KM(T, i, k), p); for (int r = 0; r < m; r++) if (r != i && !kv_is0(KM(T, r, j))) { KcV *q = KM(T, r, j); for (int k = 0; k < w; k++) KM(T, r, k) = kv_sub(KM(T, r, k), kv_mul(q, KM(T, i, k))); } bs[i] = j; break; }
        }
    }
    KcV *x = kv_list(n); for (int j = 0; j < n; j++) x->l.v[j] = kv_i(0); for (int i = 0; i < m; i++) if (bs[i] < n) x->l.v[bs[i]] = KM(T, i, w - 1);
    static const char *const nm[] = {"value", "x"}; return KV_REC(nm, kl_dot(c, x), x);
}

/* ---- equacoes diferenciais ---- */
typedef struct { KcFx **f; int n; double *x; } KcOd;
static void ko_f(const KcOd *o, double t, const double *y, double *d) { o->x[0] = t; memcpy(o->x + 1, y, (size_t)o->n * 8); for (int i = 0; i < o->n; i++) d[i] = kf_run(o->f[i], o->x); }
static double ko_err(const double *e, const double *y, const double *z, int n, double rt) { double s = 0; for (int i = 0; i < n; i++) { const double k = e[i] / (1e-12 + rt * fmax(fabs(y[i]), fabs(z[i]))); s += k * k; } return sqrt(s / n); }
static void ko_rk45(const KcOd *o, double t, double t1, double *y) {      /* Dormand-Prince 5(4) */
    static const double c[7] = {0, 0.2, 0.3, 0.8, 8.0 / 9, 1, 1}, a[7][6] = {{0}, {0.2}, {3.0 / 40, 9.0 / 40}, {44.0 / 45, -56.0 / 15, 32.0 / 9}, {19372.0 / 6561, -25360.0 / 2187, 64448.0 / 6561, -212.0 / 729}, {9017.0 / 3168, -355.0 / 33, 46732.0 / 5247, 49.0 / 176, -5103.0 / 18656}, {35.0 / 384, 0, 500.0 / 1113, 125.0 / 192, -2187.0 / 6784, 11.0 / 84}},
        eb[7] = {71.0 / 57600, 0, -71.0 / 16695, 71.0 / 1920, -17253.0 / 339200, 22.0 / 525, -1.0 / 40};
    const int n = o->n; double *k = kc_dbl((size_t)n * 7), *z = kc_dbl((size_t)n), *e = kc_dbl((size_t)n), h = (t1 - t) / 100; const double dir = t1 >= t ? 1 : -1; ko_f(o, t, y, k);
    if (!kc_fin(kd_norm(k, n))) kc_fail("the equation is not defined at the starting point. Next: check the initial values");
    for (long st = 0; (t1 - t) * dir > 0; st++) {
        if (fabs(h) > fabs(t1 - t)) h = t1 - t;
        for (int s = 1; s < 7; s++) { for (int i = 0; i < n; i++) { double v = 0; for (int j = 0; j < s; j++) v += a[s][j] * k[j * n + i]; z[i] = y[i] + h * v; } ko_f(o, t + c[s] * h, z, k + s * n); }
        for (int i = 0; i < n; i++) { e[i] = 0; for (int s = 0; s < 7; s++) e[i] += eb[s] * k[s * n + i]; e[i] *= h; }
        const double r = ko_err(e, y, z, n, 1e-10); if (r <= 1) { t = fabs(h) == fabs(t1 - t) ? t1 : t + h; memcpy(y, z, (size_t)n * 8); memcpy(k, k + 6 * n, (size_t)n * 8); }
        h *= kc_fin(r) ? fmin(5, fmax(0.2, 0.9 * pow(r + 1e-10, -0.2))) : 0.1;
        if (fabs(h) < 1e-14 * fmax(fabs(t), 1e-3) && t != t1) kc_fail("the solution cannot be continued past %.8g (it blows up there or the equation is singular). Next: stop before that point", t);
        if (st > 2000000) kc_fail("the equation needs too many steps (stiff). Next: use odestiff with the same arguments");
    }
}
static void ko_ros(const KcOd *o, double t, double t1, double *y) {      /* rigidas: Euler linearmente implicito extrapolado (ordem 6), jacobiana numerica */
    const int n = o->n; static const int ns[] = {1, 2, 3, 4, 5, 6}; enum { K = 6 }; const size_t N = (size_t)n; double *J = kc_dbl(N * N), *A = kc_dbl(N * N), *f = kc_dbl(N), *T = kc_dbl(N * K * K), *z = kc_dbl(N), *d = kc_dbl(N), *e = kc_dbl(N), *g = kc_dbl(N), h = (t1 - t) / 100; const double dir = t1 >= t ? 1 : -1;
    for (long st = 0; (t1 - t) * dir > 0; st++) {
        if (fabs(h) > fabs(t1 - t)) h = t1 - t;
        ko_f(o, t, y, f); for (int j = 0; j < n; j++) { const double q = 1e-7 * (1e-5 + fabs(y[j])), v = y[j]; y[j] = v + q; ko_f(o, t, y, g); y[j] = v; for (int i = 0; i < n; i++) J[i * n + j] = (g[i] - f[i]) / q; }
        int bad = 0;
        for (int k = 0; k < K && !bad; k++) {
            const double s = h / ns[k]; memcpy(z, y, N * 8);
            for (int m = 0; m < ns[k] && !bad; m++) { ko_f(o, t + (m + 1) * s, z, d); for (int i = 0; i < n; i++) { d[i] *= s; for (int j = 0; j < n; j++) A[i * n + j] = (i == j) - s * J[i * n + j]; } if (!kd_lusolve(A, d, n)) bad = 1; else for (int i = 0; i < n; i++) z[i] += d[i]; }
            memcpy(T + (size_t)(k * K) * N, z, N * 8);
            for (int q = 1; q <= k; q++) for (int i = 0; i < n; i++) { const double hi = T[(size_t)(k * K + q - 1) * N + (size_t)i], lo = T[(size_t)((k - 1) * K + q - 1) * N + (size_t)i]; T[(size_t)(k * K + q) * N + (size_t)i] = hi + (hi - lo) / ((double)ns[k] / ns[k - q] - 1); }
        }
        const double *b = T + (size_t)((K - 1) * K + K - 1) * N, *c = T + (size_t)((K - 1) * K + K - 2) * N; for (int i = 0; i < n; i++) e[i] = b[i] - c[i];
        const double r = bad ? kc_nan() : ko_err(e, y, b, n, 1e-9); if (kc_fin(r) && r <= 1) { t = fabs(h) == fabs(t1 - t) ? t1 : t + h; memcpy(y, b, N * 8); }
        h *= kc_fin(r) ? fmin(4, fmax(0.1, 0.85 * pow(r + 1e-10, -1.0 / 6))) : 0.1;
        if (fabs(h) < 1e-14 * fmax(fabs(t), 1e-3) && t != t1) kc_fail("the solution cannot be continued past %.8g. Next: stop before that point or check the equation", t);
        if (st > 500000) kc_fail("the equation needs too many steps. Next: use a shorter interval");
    }
}
static void kd_tri(const double *a, const double *b, const double *c, double *d, int n, double *w) {      /* tridiagonal, no lugar em d */
    w[0] = c[0] / b[0]; d[0] /= b[0]; for (int i = 1; i < n; i++) { const double m = b[i] - a[i] * w[i - 1]; w[i] = c[i] / m; d[i] = (d[i] - a[i] * d[i - 1]) / m; } for (int i = n - 2; i >= 0; i--) d[i] -= w[i] * d[i + 1];
}

/* ---- FFT: base 2, e Bluestein para qualquer tamanho ---- */
static void kt_fft2(KcC *a, int n, int inv) {
    for (int i = 1, j = 0; i < n; i++) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { const KcC t = a[i]; a[i] = a[j]; a[j] = t; } }
    KcC *w = (KcC *)kc_alloc((size_t)(n / 2 + 1) * sizeof *w); for (int i = 0; i < n / 2; i++) { const double t = (inv ? 2 : -2) * M_PI * i / n; w[i] = kc_cx(cos(t), sin(t)); }
    for (int l = 2; l <= n; l *= 2) { for (int i = 0; i < n; i += l) for (int j = 0; j < l / 2; j++) { const KcC u = a[i + j], v = a[i + j + l / 2] * w[j * (n / l)]; a[i + j] = u + v; a[i + j + l / 2] = u - v; } kc_tickn((unsigned)n); }
}
static void kt_fft(KcC *a, int n, int inv) {
    if (n < 2) return;
    if (!(n & (n - 1))) kt_fft2(a, n, inv);
    else {
        int m = 1; while (m < 2 * n - 1) m *= 2;
        KcC *x = (KcC *)kc_zero((size_t)m * sizeof *x), *y = (KcC *)kc_zero((size_t)m * sizeof *y), *w = (KcC *)kc_alloc((size_t)n * sizeof *w);
        for (int i = 0; i < n; i++) { const double t = (inv ? 1 : -1) * M_PI * (double)((int64_t)i * i % (2 * (int64_t)n)) / n; w[i] = kc_cx(cos(t), sin(t)); x[i] = a[i] * w[i]; y[i] = conj(w[i]); if (i) y[m - i] = y[i]; }
        kt_fft2(x, m, 0); kt_fft2(y, m, 0); for (int i = 0; i < m; i++) x[i] *= y[i];
        kt_fft2(x, m, 1); for (int i = 0; i < n; i++) a[i] = x[i] * w[i] / m;
    }
    if (inv) for (int i = 0; i < n; i++) a[i] /= n;
}

/* ---- matrizes esparsas (CSR) ---- */
typedef struct { int r, c; double v; } KsT;
static int kst_cmp(const void *a, const void *b) { const KsT *x = (const KsT *)a, *y = (const KsT *)b; return x->r != y->r ? x->r - y->r : x->c - y->c; }
static KcV *ks_make(int m, int n, KsT *t, int k) {      /* repetidos somam; zeros saem */
    qsort(t, (size_t)k, sizeof *t, kst_cmp); int o = 0; for (int i = 0; i < k; i++) { if (o && t[o - 1].r == t[i].r && t[o - 1].c == t[i].c) t[o - 1].v += t[i].v; else t[o++] = t[i]; } int q = 0; for (int i = 0; i < o; i++) if (t[i].v != 0) t[q++] = t[i];
    KcSp *s = (KcSp *)kc_zero(sizeof *s); s->rows = m; s->cols = n; s->nz = q; s->rp = (int *)kc_zero((size_t)(m + 1) * sizeof(int)); s->ci = (int *)kc_zero((size_t)(q + 1) * sizeof(int)); s->x = kc_dbl((size_t)q + 1);
    for (int i = 0; i < q; i++) { s->rp[t[i].r + 1]++; s->ci[i] = t[i].c; s->x[i] = t[i].v; } for (int i = 0; i < m; i++) s->rp[i + 1] += s->rp[i];
    KcV *v = kv_new(KT_SPARSE); v->sp = s; return v;
}
static KsT *ks_trip(const KcSp *s, int *k, int extra) { KsT *t = (KsT *)kc_alloc((size_t)(s->nz + extra + 1) * sizeof *t); int o = 0; for (int i = 0; i < s->rows; i++) for (int j = s->rp[i]; j < s->rp[i + 1]; j++) { t[o].r = i; t[o].c = s->ci[j]; t[o++].v = s->x[j]; } *k = o; return t; }
static KcV *ks_from(const KcV *a) { int m, n; const double *x = kl_get(a, &m, &n); KsT *t = (KsT *)kc_alloc((size_t)m * (size_t)n * sizeof *t + 16); int k = 0; for (int i = 0; i < m; i++) for (int j = 0; j < n; j++) if (x[i * n + j] != 0) { t[k].r = i; t[k].c = j; t[k++].v = x[i * n + j]; } return ks_make(m, n, t, k); }
static void ks_mv(const KcSp *s, const double *x, double *y) { for (int i = 0; i < s->rows; i++) { double v = 0; for (int j = s->rp[i]; j < s->rp[i + 1]; j++) v += s->x[j] * x[s->ci[j]]; y[i] = v; } kc_tickn((unsigned)s->nz + 1); }
static KcV *ks_dense(const KcSp *s) { if ((double)s->rows * s->cols > 1e6) kc_fail("the matrix is too large to write in full. Next: keep it sparse"); double *d = kc_dbl((size_t)s->rows * (size_t)s->cols + 1); for (int i = 0; i < s->rows; i++) for (int j = s->rp[i]; j < s->rp[i + 1]; j++) d[i * s->cols + s->ci[j]] = s->x[j]; return kl_put(d, s->rows, s->cols); }
static KcV *ksp_op(char op, KcV *a, KcV *b) {
    if (op == '*' && a->t == KT_SPARSE && b->t == KT_LIST && !kl_ismat(b)) { int n; const double *x = kv_vec(b, &n); if (n != a->sp->cols) kc_fail("the vector has %d values and the matrix %d columns. Next: check the sizes", n, a->sp->cols); double *y = kc_dbl((size_t)a->sp->rows + 1); ks_mv(a->sp, x, y); return kv_fromv(y, a->sp->rows); }
    if (op == '*' && a->t == KT_SPARSE && b->t == KT_SPARSE) {
        const KcSp *p = a->sp, *q = b->sp; if (p->cols != q->rows) kc_fail("the sizes do not match for a product. Next: check them"); double c = 0; for (int i = 0; i < p->nz; i++) c += q->rp[p->ci[i] + 1] - q->rp[p->ci[i]]; if (c > 5e6) kc_fail("the product is too large. Next: multiply by a vector instead");
        KsT *t = (KsT *)kc_alloc((size_t)(c + 1) * sizeof *t); int k = 0; for (int i = 0; i < p->rows; i++) for (int j = p->rp[i]; j < p->rp[i + 1]; j++) for (int l = q->rp[p->ci[j]]; l < q->rp[p->ci[j] + 1]; l++) { t[k].r = i; t[k].c = q->ci[l]; t[k++].v = p->x[j] * q->x[l]; } return ks_make(p->rows, q->cols, t, k);
    }
    if ((op == '+' || op == '-') && a->t == KT_SPARSE && b->t == KT_SPARSE) { if (a->sp->rows != b->sp->rows || a->sp->cols != b->sp->cols) kc_fail("the two sparse matrices have different sizes. Next: check them"); int k, l; KsT *t = ks_trip(a->sp, &k, b->sp->nz), *u = ks_trip(b->sp, &l, 0); for (int i = 0; i < l; i++) { if (op == '-') u[i].v = -u[i].v; t[k++] = u[i]; } return ks_make(a->sp->rows, a->sp->cols, t, k); }
    if (op == '*' || op == '/') { if (b->t == KT_SPARSE && op == '*') { KcV *t = a; a = b; b = t; } if (a->t == KT_SPARSE && kv_real(b)) { const double f = op == '*' ? kv_x(b) : 1 / kv_x(b); int k; KsT *t = ks_trip(a->sp, &k, 0); for (int i = 0; i < k; i++) t[i].v *= f; return ks_make(a->sp->rows, a->sp->cols, t, k); } }
    kc_fail("this operation is not defined for a sparse matrix. Next: use S*v, S*T, S+T, S*2, spsolve(S, b), or todense(S)");
}
static KcV *ks_solve(const KcSp *A, const KcV *bv) {      /* gradiente conjugado se simetrica, senao BiCGSTAB; denso se nao convergir e couber */
    int n; double *b = kv_vec(bv, &n); if (A->rows != A->cols || n != A->rows) kc_fail("spsolve needs a square matrix and one value of b per row. Next: check the sizes");
    int k, l; KsT *t = ks_trip(A, &k, 0), *u = ks_trip(A, &l, 0); for (int i = 0; i < l; i++) { const int r = u[i].r; u[i].r = u[i].c; u[i].c = r; } qsort(u, (size_t)l, sizeof *u, kst_cmp); int sym = 1; for (int i = 0; i < k && sym; i++) if (t[i].r != u[i].r || t[i].c != u[i].c || t[i].v != u[i].v) sym = 0;
    const size_t N = (size_t)n + 1; double *x = kc_dbl(N), *r = kc_dbl(N), *p = kc_dbl(N), *q = kc_dbl(N), *z = kc_dbl(N), *M = kc_dbl(N), *r0 = kc_dbl(N), *s = kc_dbl(N), *tt = kc_dbl(N), *sh = kc_dbl(N); for (int i = 0; i < n; i++) { M[i] = 1; for (int j = A->rp[i]; j < A->rp[i + 1]; j++) if (A->ci[j] == i && A->x[j] != 0) M[i] = 1 / A->x[j]; r[i] = r0[i] = b[i]; }
    const double nb = kd_norm(b, n), tol = 1e-13 * nb; double best = nb; int ok = nb == 0;
    #define KDOT(a, b) ({ double s_ = 0; for (int i_ = 0; i_ < n; i_++) s_ += (a)[i_] * (b)[i_]; s_; })
    if (!ok && sym) {
        for (int i = 0; i < n; i++) p[i] = z[i] = M[i] * r[i]; double rz = KDOT(r, z);
        for (int it = 0; it < 20 * n + 100; it++) { ks_mv(A, p, q); const double pq = KDOT(p, q); if (!(fabs(pq) > 0)) break; const double a = rz / pq; for (int i = 0; i < n; i++) { x[i] += a * p[i]; r[i] -= a * q[i]; z[i] = M[i] * r[i]; } best = kd_norm(r, n); if (best <= tol) { ok = 1; break; } const double nz = KDOT(r, z), be = nz / rz; rz = nz; for (int i = 0; i < n; i++) p[i] = z[i] + be * p[i]; }
    } else if (!ok) {
        double rho = 1, a = 1, w = 1;
        for (int it = 0; it < 20 * n + 100; it++) { const double rn = KDOT(r0, r); if (!(fabs(rn) > 0)) break; const double be = rn / rho * a / w; rho = rn; for (int i = 0; i < n; i++) { p[i] = r[i] + be * (p[i] - w * q[i]); z[i] = M[i] * p[i]; } ks_mv(A, z, q); a = rho / KDOT(r0, q); for (int i = 0; i < n; i++) { s[i] = r[i] - a * q[i]; sh[i] = M[i] * s[i]; } ks_mv(A, sh, tt); const double t2 = KDOT(tt, tt); w = t2 > 0 ? KDOT(tt, s) / t2 : 0; for (int i = 0; i < n; i++) { x[i] += a * z[i] + w * sh[i]; r[i] = s[i] - w * tt[i]; } best = kd_norm(r, n); if (best <= tol) { ok = 1; break; } if (w == 0 || !kc_fin(best)) break; }
    }
    ks_mv(A, x, q); for (int i = 0; i < n; i++) q[i] -= b[i]; const double res = kd_norm(q, n);      /* residuo de verdade, nao o da recorrencia */
    if (!(res <= 1e-10 * nb)) {
        if (n > 1500) kc_fail("the iterative solver did not converge (residual %.2g). Next: check that the matrix is not singular, or solve a smaller system", res / nb);
        double *d = kc_dbl((size_t)n * (size_t)n); for (int i = 0; i < n; i++) for (int j = A->rp[i]; j < A->rp[i + 1]; j++) d[i * n + A->ci[j]] = A->x[j];
        memcpy(x, b, (size_t)n * 8); if (!kd_lusolve(d, x, n)) kc_fail("the matrix is singular. Next: check the rows");
        ks_mv(A, x, q); for (int i = 0; i < n; i++) q[i] -= b[i]; if (!(kd_norm(q, n) <= 1e-8 * nb)) kc_fail("the matrix is singular or nearly so. Next: check the rows");
    }
    return kv_fromv(x, n);
}
/* interpolacao: spline cubica natural */
static double ki_spline(const double *x, const double *y, int n, double t) {
    const size_t N = (size_t)n; double *a = kc_dbl(N), *b = kc_dbl(N), *c = kc_dbl(N), *m = kc_dbl(N), *w = kc_dbl(N); b[0] = b[n - 1] = 1;
    for (int i = 1; i < n - 1; i++) { a[i] = x[i] - x[i - 1]; c[i] = x[i + 1] - x[i]; b[i] = 2 * (a[i] + c[i]); m[i] = 6 * ((y[i + 1] - y[i]) / c[i] - (y[i] - y[i - 1]) / a[i]); }
    kd_tri(a, b, c, m, n, w); int k = 0; while (k < n - 2 && t > x[k + 1]) k++;
    const double h = x[k + 1] - x[k], p = (x[k + 1] - t) / h, q = (t - x[k]) / h; return p * y[k] + q * y[k + 1] + ((p * p * p - p) * m[k] + (q * q * q - q) * m[k + 1]) * h * h / 6;
}
