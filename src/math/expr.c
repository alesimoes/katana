/* ---------- math/expr.c: expressoes simbolicas ----------
 * Arvore imutavel (alocada no pedido, solta no fim): numero racional exato, simbolo, soma, produto, potencia, funcao.
 * Os construtores ja deixam a forma canonica: somas e produtos achatados e ordenados, termos semelhantes somados, potencias da
 * mesma base somadas, numeros calculados exatos, valores exatos de funcoes (sin(pi/6) = 1/2, log(exp(u)) = u). Daqui saem
 * a leitura do texto, a impressao, a expansao, a avaliacao numerica, a substituicao e a derivada. */
enum { XE_NUM, XE_SYM, XE_ADD, XE_MUL, XE_POW, XE_FN };
enum { F_SIN, F_COS, F_TAN, F_EXP, F_LOG, F_ASIN, F_ACOS, F_ATAN, F_SINH, F_COSH, F_TANH, F_ASINH, F_ACOSH, F_ATANH, F_ABS, F_SIGN, F_NFN };
static const char *const g_xe_fn[F_NFN] = {"sin", "cos", "tan", "exp", "log", "asin", "acos", "atan", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh", "abs", "sign"};
typedef struct XE { int k, n, f; Xq q; const char *s; struct XE **a; } XE;

static XE *xe_node(int k, int n) { XE *e = (XE *)xm_alloc(sizeof(XE)); e->k = k; e->n = n; if (n) e->a = (XE **)xm_alloc(sizeof(XE *) * (size_t)n); return e; }
static XE *xe_numq(const Xq *q) { XE *e = xe_node(XE_NUM, 0); xq_copy(&e->q, q); return e; }
static XE *xe_int(long long v) { XE *e = xe_node(XE_NUM, 0); xq_set_i(&e->q, v); return e; }
static XE *xe_frac(long long p, long long q) { XE *e = xe_node(XE_NUM, 0); xq_set_frac(&e->q, p, q); return e; }
static XE *xe_sym(const char *s) { XE *e = xe_node(XE_SYM, 0); e->s = xm_strdup(s); return e; }
static int xe_is0(const XE *e) { return e->k == XE_NUM && xq_is0(&e->q); }
static int xe_is1(const XE *e) { return e->k == XE_NUM && xq_is1(&e->q); }
static int xe_isint(const XE *e) { return e->k == XE_NUM && xq_isint(&e->q); }
static int xe_issym(const XE *e, const char *s) { return e->k == XE_SYM && !strcmp(e->s, s); }

/* ordem total da forma canonica */
static int xe_cmp(const XE *a, const XE *b) {
    if (a->k != b->k) return a->k < b->k ? -1 : 1;
    switch (a->k) {
    case XE_NUM: return xq_cmp(&a->q, &b->q);
    case XE_SYM: return strcmp(a->s, b->s);
    case XE_FN: if (a->f != b->f) return a->f < b->f ? -1 : 1; return xe_cmp(a->a[0], b->a[0]);
    default:
        for (int i = 0; i < a->n && i < b->n; i++) { int c = xe_cmp(a->a[a->n - 1 - i], b->a[b->n - 1 - i]); if (c) return c; }
        return a->n == b->n ? 0 : a->n < b->n ? -1 : 1;
    }
}
static int xe_eq(const XE *a, const XE *b) { return a == b || !xe_cmp(a, b); }
static int xe_qsort_cmp(const void *x, const void *y) { return xe_cmp(*(XE *const *)x, *(XE *const *)y); }

static XE *xe_add(XE **t, int n);
static XE *xe_mul(XE **t, int n);
static XE *xe_pow(XE *b, XE *e);
static XE *xe_fn(int f, XE *a);
static XE *xe_add2(XE *a, XE *b) { XE *t[2] = {a, b}; return xe_add(t, 2); }
static XE *xe_mul2(XE *a, XE *b) { XE *t[2] = {a, b}; return xe_mul(t, 2); }
static XE *xe_neg(XE *a) { return xe_mul2(xe_int(-1), a); }
static XE *xe_sub(XE *a, XE *b) { return xe_add2(a, xe_neg(b)); }
static XE *xe_div(XE *a, XE *b) { return xe_mul2(a, xe_pow(b, xe_int(-1))); }
static XE *xe_powi(XE *b, long long k) { return xe_pow(b, xe_int(k)); }
static XE *xe_sqrt(XE *b) { return xe_pow(b, xe_frac(1, 2)); }
static XE *xe_pi(void) { return xe_sym("pi"); }

/* separa termo = coeficiente * resto (resto NULL se o termo e numero) */
static void xe_split_coef(XE *t, Xq *c, XE **rest) {
    if (t->k == XE_NUM) { xq_copy(c, &t->q); *rest = NULL; return; }
    if (t->k == XE_MUL && t->a[0]->k == XE_NUM) {
        xq_copy(c, &t->a[0]->q);
        if (t->n == 2) *rest = t->a[1];
        else { XE *r = xe_node(XE_MUL, t->n - 1); for (int i = 1; i < t->n; i++) r->a[i - 1] = t->a[i]; *rest = r; }
        return;
    }
    xq_set_i(c, 1); *rest = t;
}
static XE *xe_scale(const Xq *c, XE *rest) {
    if (!rest) return xe_numq(c);
    if (xq_is0(c)) return xe_int(0);
    if (xq_is1(c)) return rest;
    if (rest->k == XE_MUL) { XE *r = xe_node(XE_MUL, rest->n + 1); r->a[0] = xe_numq(c); for (int i = 0; i < rest->n; i++) r->a[i + 1] = rest->a[i]; return r; }
    XE *r = xe_node(XE_MUL, 2); r->a[0] = xe_numq(c); r->a[1] = rest; return r;
}
typedef struct { Xq c; XE *r; } XeTerm;
static int xe_term_cmp(const void *x, const void *y) {
    const XeTerm *a = (const XeTerm *)x, *b = (const XeTerm *)y;
    if (!a->r || !b->r) return a->r ? 1 : b->r ? -1 : 0;
    return xe_cmp(a->r, b->r);
}
static XE *xe_add(XE **t, int n) {
    int cnt = 0;
    for (int i = 0; i < n; i++) cnt += t[i]->k == XE_ADD ? t[i]->n : 1;
    XeTerm *v = (XeTerm *)xm_alloc(sizeof(XeTerm) * (size_t)(cnt + 1)); int m = 0;
    for (int i = 0; i < n; i++) {
        if (t[i]->k == XE_ADD) for (int j = 0; j < t[i]->n; j++) { memset(&v[m], 0, sizeof v[m]); xe_split_coef(t[i]->a[j], &v[m].c, &v[m].r); m++; }
        else { memset(&v[m], 0, sizeof v[m]); xe_split_coef(t[i], &v[m].c, &v[m].r); m++; }
    }
    qsort(v, (size_t)m, sizeof *v, xe_term_cmp);
    int o = 0;
    for (int i = 0; i < m; i++) {
        if (o && ((!v[o - 1].r && !v[i].r) || (v[o - 1].r && v[i].r && xe_eq(v[o - 1].r, v[i].r)))) { xq_add(&v[o - 1].c, &v[o - 1].c, &v[i].c); continue; }
        v[o++] = v[i];
    }
    int k = 0; for (int i = 0; i < o; i++) if (!xq_is0(&v[i].c)) v[k++] = v[i];
    if (!k) return xe_int(0);
    if (k == 1) return xe_scale(&v[0].c, v[0].r);
    XE *r = xe_node(XE_ADD, k);
    for (int i = 0; i < k; i++) r->a[i] = xe_scale(&v[i].c, v[i].r);
    xm_free(v);
    return r;
}
static void xe_split_pow(XE *f, XE **b, XE **e) { if (f->k == XE_POW) { *b = f->a[0]; *e = f->a[1]; } else { *b = f; *e = NULL; } }
typedef struct { XE *b, *e; } XeFac;
static int xe_fac_cmp(const void *x, const void *y) { return xe_cmp(((const XeFac *)x)->b, ((const XeFac *)y)->b); }
static XE *xe_mul(XE **t, int n) {
    Xq c = xq_of(1);
    int cnt = 0;
    for (int i = 0; i < n; i++) cnt += t[i]->k == XE_MUL ? t[i]->n : 1;
    XeFac *v = (XeFac *)xm_alloc(sizeof(XeFac) * (size_t)(cnt + 1)); int m = 0;
    for (int i = 0; i < n; i++) {
        const int nn = t[i]->k == XE_MUL ? t[i]->n : 1;
        for (int j = 0; j < nn; j++) {
            XE *f = t[i]->k == XE_MUL ? t[i]->a[j] : t[i];
            if (f->k == XE_NUM) { xq_mul(&c, &c, &f->q); continue; }
            xe_split_pow(f, &v[m].b, &v[m].e); m++;
        }
    }
    if (xq_is0(&c)) return xe_int(0);
    qsort(v, (size_t)m, sizeof *v, xe_fac_cmp);
    int o = 0;
    for (int i = 0; i < m; i++) {
        if (o && xe_eq(v[o - 1].b, v[i].b)) { v[o - 1].e = xe_add2(v[o - 1].e ? v[o - 1].e : xe_int(1), v[i].e ? v[i].e : xe_int(1)); continue; }
        v[o++] = v[i];
    }
    /* refaz as potencias; o que virar numero ou produto volta para a conta */
    XE **f = (XE **)xm_alloc(sizeof(XE *) * (size_t)(o + 2)); int k = 0, again = 0;
    XE **ex = (XE **)xm_alloc(sizeof(XE *) * (size_t)(o + 1)); int nex = 0;
    for (int i = 0; i < o; i++) {
        XE *p = v[i].e ? xe_pow(v[i].b, v[i].e) : v[i].b;
        if (p->k == XE_NUM) { xq_mul(&c, &c, &p->q); continue; }
        if (p->k == XE_FN && p->f == F_EXP) { ex[nex++] = p->a[0]; continue; }
        if (p->k == XE_MUL) again = 1;
        if (v[i].e && p->k == XE_POW && !xe_eq(p->a[0], v[i].b)) again = 1;
        f[k++] = p;
    }
    if (nex == 1) f[k++] = xe_fn(F_EXP, ex[0]);
    else if (nex > 1) { XE *p = xe_fn(F_EXP, xe_add(ex, nex)); if (p->k == XE_NUM) xq_mul(&c, &c, &p->q); else { if (p->k != XE_FN || p->f != F_EXP) again = 1; f[k++] = p; } }
    if (xq_is0(&c)) return xe_int(0);
    if (again) { f[k++] = xe_numq(&c); return xe_mul(f, k); }
    if (!k) return xe_numq(&c);
    qsort(f, (size_t)k, sizeof *f, xe_qsort_cmp);
    /* produto de um numero por uma soma fica distribuido: 2*(x+1) -> 2x+2 (forma unica para comparar termos) */
    if (k == 1 && f[0]->k == XE_ADD && !xq_is1(&c)) {
        XE **tt = (XE **)xm_alloc(sizeof(XE *) * (size_t)f[0]->n);
        for (int i = 0; i < f[0]->n; i++) { Xq cc = {{0}, {0}}; XE *r; xe_split_coef(f[0]->a[i], &cc, &r); xq_mul(&cc, &cc, &c); tt[i] = xe_scale(&cc, r); }
        return xe_add(tt, f[0]->n);
    }
    if (k == 1 && xq_is1(&c)) return f[0];
    XE *r = xe_node(XE_MUL, k + !xq_is1(&c)); int o2 = 0;
    if (!xq_is1(&c)) r->a[o2++] = xe_numq(&c);
    for (int i = 0; i < k; i++) r->a[o2++] = f[i];
    return r;
}
/* maior k-esima potencia perfeita que divide n (n > 0 pequeno ou grande): n = r^k * s */
static void xe_extract_power(const Xz *n, long k, Xz *r, Xz *s) {
    xz_set_i64(r, 1); xz_copy(s, n);
    if (xz_bits(n) > 256) return;
    xm_primes_init();
    Xz pk = {0};
    for (int i = 0; i < 2000 && xz_cmp_i(s, 1) > 0; i++) {
        const uint32_t p = g_xm_pr[i]; int e = 0;
        while (xz_mod_u32(s, p) == 0) { xz_divmod_u32(s, s, p); e++; }
        if (e) { const long t = e / k; Xz pp = xz_of(p); xz_pow(&pk, &pp, (unsigned long)t); xz_mul(r, r, &pk); xz_pow(&pk, &pp, (unsigned long)(e - t * k)); xz_mul(s, s, &pk); xz_free(&pp); }
        if (xz_cmp_i(s, (long long)p * p) < 0 && i > 30) break;
    }
    /* o resto pode ser uma potencia perfeita grande */
    Xz b = {0}; if (xz_cmp_i(s, 1) > 0) { xz_iroot(&b, s, (unsigned)k); xz_pow(&pk, &b, (unsigned long)k); if (!xz_cmp(&pk, s)) { xz_mul(r, r, &b); xz_set_i64(s, 1); } }
    xz_free(&pk); xz_free(&b);
}
static XE *xe_pow(XE *b, XE *e) {
    if (xe_is0(e)) return xe_int(1);
    if (xe_is1(e)) return b;
    if (xe_is1(b)) return b;
    if (xe_is0(b)) { if (e->k == XE_NUM && xq_sgn(&e->q) < 0) xm_fail("division by zero in the expression."); if (e->k == XE_NUM) return b; }
    if (b->k == XE_NUM && e->k == XE_NUM) {
        if (xq_isint(&e->q)) {
            if (!xz_fits64(&e->q.n) || (double)llabs(xz_get_i64(&e->q.n)) * (xz_log2(&b->q.n) + xz_log2(&b->q.d) + 1) > 2e6) goto keep;
            Xq r = {{0}, {0}}; xq_pow(&r, &b->q, (long)xz_get_i64(&e->q.n)); return xe_numq(&r);
        }
        /* expoente p/q: tira as potencias q-esimas perfeitas do numerador e do denominador da base positiva */
        if (xq_sgn(&b->q) > 0 && xz_fits64(&e->q.d) && xz_get_i64(&e->q.d) <= 64 && xz_fits64(&e->q.n)) {
            const long q = (long)xz_get_i64(&e->q.d), p = (long)xz_get_i64(&e->q.n);
            Xz rn = {0}, sn = {0}, rd = {0}, sd = {0};
            xe_extract_power(&b->q.n, q, &rn, &sn); xe_extract_power(&b->q.d, q, &rd, &sd);
            if (xz_is1(&rn) && xz_is1(&rd) && p > 0 && p < q) goto keep;
            /* b^(p/q) = (rn/rd)^p * (sn/sd)^(p/q); com p = floor + resto para o inteiro fora */
            Xq out = {{0}, {0}}; Xq rq = {{0}, {0}}; xz_copy(&rq.n, &rn); xz_copy(&rq.d, &rd); xq_norm(&rq);
            xq_pow(&out, &rq, p);
            Xq sq = {{0}, {0}}; xz_copy(&sq.n, &sn); xz_copy(&sq.d, &sd); xq_norm(&sq);
            const long fl = p >= 0 ? p / q : -((-p + q - 1) / q), re = p - fl * q;
            Xq ip = {{0}, {0}}; xq_pow(&ip, &sq, fl); xq_mul(&out, &out, &ip);
            if (xq_is1(&sq) || re == 0) return xe_numq(&out);
            XE *rest = xe_node(XE_POW, 2); rest->a[0] = xe_numq(&sq); rest->a[1] = xe_frac(re, q);
            if (xq_is1(&out)) return rest;
            XE *m = xe_node(XE_MUL, 2); m->a[0] = xe_numq(&out); m->a[1] = rest; return m;
        }
        goto keep;
    }
    if (b->k == XE_POW && xe_isint(e)) return xe_pow(b->a[0], xe_mul2(b->a[1], e));
    if (b->k == XE_POW && b->a[1]->k == XE_NUM && e->k == XE_NUM && xq_isint(&b->a[1]->q) == 0) return xe_pow(b->a[0], xe_mul2(b->a[1], e));     /* (x^(1/2))^(1/3) */
    if (b->k == XE_MUL && xe_isint(e)) { XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)b->n); for (int i = 0; i < b->n; i++) t[i] = xe_pow(b->a[i], e); return xe_mul(t, b->n); }
    if (b->k == XE_MUL && e->k == XE_NUM && b->a[0]->k == XE_NUM && xq_sgn(&b->a[0]->q) > 0) {      /* (4x)^(1/2) = 2 x^(1/2) com coeficiente positivo */
        XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)b->n); for (int i = 0; i < b->n; i++) t[i] = i ? xe_pow(b->a[i], e) : xe_pow(b->a[0], e); return xe_mul(t, b->n);
    }
    if (b->k == XE_FN && b->f == F_EXP) return xe_fn(F_EXP, xe_mul2(b->a[0], e));
keep:;
    XE *r = xe_node(XE_POW, 2); r->a[0] = b; r->a[1] = e; return r;
}
/* coeficiente racional k de u = k*pi (0 se nao for) */
static int xe_pi_multiple(const XE *u, Xq *k) {
    if (xe_issym(u, "pi")) { xq_set_i(k, 1); return 1; }
    if (u->k == XE_MUL && u->n == 2 && u->a[0]->k == XE_NUM && xe_issym(u->a[1], "pi")) { xq_copy(k, &u->a[0]->q); return 1; }
    if (xe_is0(u)) { xq_set_i(k, 0); return 1; }
    return 0;
}
/* sin(k*pi) exato quando 12k e inteiro (multiplos de pi/12 nao, so pi/6 e pi/4): devolve NULL se nao sabe */
static XE *xe_sin_exact(const Xq *k) {
    Xq t = {{0}, {0}}, twelve = xq_of(12); xq_mul(&t, k, &twelve);
    if (!xq_isint(&t)) return NULL;
    long long m = xz_get_i64(&t.n) % 24; if (m < 0) m += 24;      /* angulo em unidades de pi/12 */
    int sign = 1; if (m >= 12) { m -= 12; sign = -1; }
    if (m > 6) m = 12 - m;
    XE *v;
    switch (m) {
    case 0: v = xe_int(0); break;
    case 2: v = xe_frac(1, 2); break;
    case 3: v = xe_mul2(xe_frac(1, 2), xe_sqrt(xe_int(2))); break;
    case 4: v = xe_mul2(xe_frac(1, 2), xe_sqrt(xe_int(3))); break;
    case 6: v = xe_int(1); break;
    default: return NULL;
    }
    return sign < 0 ? xe_neg(v) : v;
}
static int xe_negative_form(const XE *u) { return (u->k == XE_NUM && xq_sgn(&u->q) < 0) || (u->k == XE_MUL && u->a[0]->k == XE_NUM && xq_sgn(&u->a[0]->q) < 0); }
static XE *xe_fn(int f, XE *a) {
    Xq k = {{0}, {0}};
    switch (f) {
    case F_SIN: case F_COS: case F_TAN:
        if (xe_pi_multiple(a, &k)) {
            Xq kk = {{0}, {0}}; xq_copy(&kk, &k);
            if (f == F_COS) { Xq h = {{0}, {0}}; xq_set_frac(&h, 1, 2); xq_add(&kk, &kk, &h); }
            if (f != F_TAN) { XE *v = xe_sin_exact(&kk); if (v) return v; }
            else { XE *s = xe_sin_exact(&k); Xq h = {{0}, {0}}; xq_set_frac(&h, 1, 2); xq_add(&kk, &kk, &h); XE *c = xe_sin_exact(&kk); if (s && c && !xe_is0(c)) return xe_div(s, c); }
        }
        if (xe_negative_form(a)) { XE *v = xe_fn(f, xe_neg(a)); return f == F_COS ? v : xe_neg(v); }
        if (a->k == XE_FN && ((f == F_SIN && a->f == F_ASIN) || (f == F_COS && a->f == F_ACOS) || (f == F_TAN && a->f == F_ATAN))) return a->a[0];
        break;
    case F_EXP:
        if (xe_is0(a)) return xe_int(1);
        if (a->k == XE_FN && a->f == F_LOG) return a->a[0];
        if (a->k == XE_MUL && a->n == 2 && a->a[1]->k == XE_FN && a->a[1]->f == F_LOG && a->a[0]->k == XE_NUM) return xe_pow(a->a[1]->a[0], a->a[0]);     /* exp(k log u) = u^k */
        break;
    case F_LOG:
        if (xe_is1(a)) return xe_int(0);
        if (a->k == XE_FN && a->f == F_EXP) return a->a[0];
        if (a->k == XE_POW && a->a[0]->k == XE_FN && a->a[0]->f == F_EXP) return xe_mul2(a->a[1], a->a[0]->a[0]);
        if (a->k == XE_POW && a->a[1]->k == XE_NUM && a->a[0]->k == XE_SYM) return xe_mul2(a->a[1], xe_fn(F_LOG, a->a[0]));      /* log(x^k) = k log x (x > 0) */
        break;
    case F_ASIN: case F_ATAN: case F_SINH: case F_TANH: case F_ASINH: case F_ATANH:
        if (xe_is0(a)) return xe_int(0);
        if (f == F_ATAN && xe_is1(a)) return xe_mul2(xe_frac(1, 4), xe_pi());
        if (f == F_ASIN && xe_is1(a)) return xe_mul2(xe_frac(1, 2), xe_pi());
        if (xe_negative_form(a)) return xe_neg(xe_fn(f, xe_neg(a)));
        break;
    case F_COSH: if (xe_is0(a)) return xe_int(1); if (xe_negative_form(a)) return xe_fn(f, xe_neg(a)); break;
    case F_ACOS: if (xe_is1(a)) return xe_int(0); if (xe_is0(a)) return xe_mul2(xe_frac(1, 2), xe_pi()); break;
    case F_ACOSH: if (xe_is1(a)) return xe_int(0); break;
    case F_ABS: if (a->k == XE_NUM) { Xq r = {{0}, {0}}; xq_copy(&r, &a->q); r.n.s = 0; return xe_numq(&r); } if (xe_negative_form(a)) return xe_fn(f, xe_neg(a)); break;
    case F_SIGN: if (a->k == XE_NUM) return xe_int(xq_sgn(&a->q)); break;
    }
    XE *r = xe_node(XE_FN, 1); r->f = f; r->a[0] = a; return r;
}
static XE *xe_e(void) { return xe_fn(F_EXP, xe_int(1)); }

/* ---- leitura ---- */
typedef struct { const char *p, *s; char err[200]; } XeP;
static XE *xep_sum(XeP *P);
static void xep_ws(XeP *P) { while (isspace((unsigned char)*P->p)) P->p++; }
static void xep_fail(XeP *P, const char *m) { if (!P->err[0]) snprintf(P->err, sizeof P->err, "%s at \"%.25s\"", m, P->p); }
static int xep_fnid(const char *name) {
    for (int i = 0; i < F_NFN; i++) if (!strcmp(name, g_xe_fn[i])) return i;
    static const struct { const char *n; int f; } al[] = {{"ln", F_LOG}, {"arcsin", F_ASIN}, {"arccos", F_ACOS}, {"arctan", F_ATAN}, {"arcsinh", F_ASINH}, {"arccosh", F_ACOSH}, {"arctanh", F_ATANH}, {"sgn", F_SIGN}};
    for (size_t i = 0; i < sizeof al / sizeof al[0]; i++) if (!strcmp(name, al[i].n)) return al[i].f;
    return -1;
}
static int xep_special(const char *name) { return !strcmp(name, "sqrt") || !strcmp(name, "sec") || !strcmp(name, "csc") || !strcmp(name, "cot") || !strcmp(name, "cbrt") || !strcmp(name, "root"); }
static XE *xep_atom(XeP *P) {
    xep_ws(P);
    if (P->err[0]) return xe_int(0);
    if (*P->p == '(' || *P->p == '[') { const char cl = *P->p == '(' ? ')' : ']'; P->p++; XE *e = xep_sum(P); xep_ws(P); if (*P->p == cl) P->p++; else xep_fail(P, "missing closing parenthesis"); return e; }
    if (*P->p == '|') { P->p++; XE *e = xep_sum(P); xep_ws(P); if (*P->p == '|') P->p++; else xep_fail(P, "missing closing |"); return xe_fn(F_ABS, e); }
    if (isdigit((unsigned char)*P->p) || (*P->p == '.' && isdigit((unsigned char)P->p[1]))) {
        Xq q = {{0}, {0}};
        const char *st = P->p; const char *e = st;
        /* numero sem a parte de fracao (a barra e operador aqui) */
        while (isdigit((unsigned char)*e) || *e == '.') e++;
        if ((*e == 'e' || *e == 'E') && (isdigit((unsigned char)e[1]) || ((e[1] == '-' || e[1] == '+') && isdigit((unsigned char)e[2])))) { e++; if (*e == '-' || *e == '+') e++; while (isdigit((unsigned char)*e)) e++; }
        char *tmp = xm_strndup(st, (size_t)(e - st));
        if (!xq_parse(&q, tmp)) xep_fail(P, "bad number");
        xm_free(tmp); P->p = e;
        return xe_numq(&q);
    }
    if (isalpha((unsigned char)*P->p) || *P->p == '_') {
        char name[64]; int k = 0;
        while ((isalnum((unsigned char)*P->p) || *P->p == '_') && k < 63) name[k++] = *P->p++;
        while (*P->p == '\'' && k < 62) name[k++] = *P->p++;      /* y', y'' (derivadas nas EDOs) */
        name[k] = 0;
        xep_ws(P);
        const int f = xep_fnid(name);
        if ((f >= 0 || xep_special(name)) && *P->p == '(') {
            P->p++;
            XE *a = xep_sum(P), *b = NULL; xep_ws(P);
            if (*P->p == ',') { P->p++; b = xep_sum(P); xep_ws(P); }
            if (*P->p == ')') P->p++; else xep_fail(P, "missing ) after function argument");
            if (f >= 0) { if (f == F_LOG && b) return xe_div(xe_fn(F_LOG, a), xe_fn(F_LOG, b)); return xe_fn(f, a); }      /* log(x, b): base b */
            if (!strcmp(name, "sqrt")) return xe_sqrt(a);
            if (!strcmp(name, "cbrt")) return xe_pow(a, xe_frac(1, 3));
            if (!strcmp(name, "root")) return b ? xe_pow(a, xe_pow(b, xe_int(-1))) : xe_sqrt(a);
            if (!strcmp(name, "sec")) return xe_pow(xe_fn(F_COS, a), xe_int(-1));
            if (!strcmp(name, "csc")) return xe_pow(xe_fn(F_SIN, a), xe_int(-1));
            if (!strcmp(name, "cot")) return xe_div(xe_fn(F_COS, a), xe_fn(F_SIN, a));
        }
        if (!strcmp(name, "pi") || !strcmp(name, "Pi")) return xe_pi();
        if (!strcmp(name, "e") || !strcmp(name, "E")) return xe_e();
        return xe_sym(name);
    }
    xep_fail(P, *P->p ? "unexpected character" : "unexpected end");
    return xe_int(0);
}
static XE *xep_unary(XeP *P);
static XE *xep_power(XeP *P) {
    XE *b = xep_atom(P); xep_ws(P);
    while (*P->p == '!') { P->p++; if (b->k != XE_NUM || !xq_isint(&b->q) || b->q.n.s || xz_cmp_i(&b->q.n, 5000) > 0) { xep_fail(P, "factorial needs an integer 0..5000"); break; } Xq r = xq_of(1); for (long long i = 2; i <= xz_get_i64(&b->q.n); i++) xz_mul_i(&r.n, &r.n, i); b = xe_numq(&r); xep_ws(P); }
    if (*P->p == '^' || (P->p[0] == '*' && P->p[1] == '*')) { P->p += *P->p == '^' ? 1 : 2; XE *e = xep_unary(P); return xe_pow(b, e); }
    return b;
}
static XE *xep_unary(XeP *P) {
    xep_ws(P);
    if (*P->p == '-') { P->p++; return xe_neg(xep_unary(P)); }
    if (*P->p == '+') { P->p++; return xep_unary(P); }
    return xep_power(P);
}
static XE *xep_prod(XeP *P) {
    XE *r = xep_unary(P);
    for (;;) {
        xep_ws(P);
        if (P->err[0]) return r;
        const char c = *P->p;
        if (c == '*' && P->p[1] != '*') { P->p++; r = xe_mul2(r, xep_unary(P)); }
        else if (c == '/') { P->p++; r = xe_div(r, xep_unary(P)); }
        else if (c == '(' || isalpha((unsigned char)c) || c == '_' || (isdigit((unsigned char)c) && 0)) r = xe_mul2(r, xep_power(P));      /* produto implicito: 2x, 2(x+1), x(x+1), 2 sin(x) */
        else return r;
    }
}
static XE *xep_sum(XeP *P) {
    XE *r = xep_prod(P);
    for (;;) {
        xep_ws(P);
        if (P->err[0]) return r;
        if (*P->p == '+') { P->p++; r = xe_add2(r, xep_prod(P)); }
        else if (*P->p == '-') { P->p++; r = xe_sub(r, xep_prod(P)); }
        else return r;
    }
}
/* le o texto; falha com mensagem (o que corrigir) */
static XE *xe_parse(const char *s, const char *what) {
    if (!s || !*s) xm_fail("missing %s: pass it as text, like \"x^2*sin(x)\".", what);
    XeP P = {s, s, ""};
    XE *e = xep_sum(&P); xep_ws(&P);
    if (!P.err[0] && *P.p) xep_fail(&P, *P.p == '=' ? "unexpected '=' (an equation goes in an equation field, or write lhs - rhs)" : "unexpected text");
    if (P.err[0]) xm_fail("cannot read %s: %s. Write it with + - * / ^, parentheses and functions like sin, exp, log, sqrt.", what, P.err);
    return e;
}

/* ---- impressao ---- */
static void xe_print(XmS *s, const XE *e, int prec);
/* grau total aproximado de um termo (so para a ordem de impressao) */
static double xe_tdeg(const XE *t) {
    switch (t->k) {
    case XE_NUM: return 0;
    case XE_SYM: return 1;
    case XE_POW: return t->a[1]->k == XE_NUM ? xe_tdeg(t->a[0]) * xq_get_d(&t->a[1]->q) : 0.5;
    case XE_MUL: { double d = 0; for (int i = 0; i < t->n; i++) d += xe_tdeg(t->a[i]); return d; }
    case XE_ADD: { double d = 0; for (int i = 0; i < t->n; i++) { double x = xe_tdeg(t->a[i]); if (x > d) d = x; } return d; }
    default: return 0.5;
    }
}
static int xe_neg_exp(const XE *f) { return f->k == XE_POW && xe_negative_form(f->a[1]); }
static void xe_print_num(XmS *s, const Xq *q, int prec) {
    char *t = xq_str(q);
    const int paren = (q->n.s && prec > 1) || (!xq_isint(q) && prec > 2);
    if (paren) xs_puts(s, "(");
    xs_puts(s, t);
    if (paren) xs_puts(s, ")");
    xm_free(t);
}
/* imprime produto (sem o sinal do coeficiente, que quem chama ja escreveu se neg) */
static void xe_print_mul(XmS *s, const XE *e, int prec) {
    Xq c = xq_of(1); int i0 = 0;
    if (e->k == XE_MUL && e->a[0]->k == XE_NUM) { xq_copy(&c, &e->a[0]->q); i0 = 1; }
    const int n = e->k == XE_MUL ? e->n : 1;
    XE *const *f = e->k == XE_MUL ? e->a : (XE *const *)&e;
    int nnum = 0, nden = 0;
    for (int i = i0; i < n; i++) { if (xe_neg_exp(f[i])) nden++; else nnum++; }
    Xq cn = {{0}, {0}}; xq_copy(&cn, &c); cn.n.s = 0;
    const int has_den = nden || !xz_is1(&cn.d);
    const int par = prec > 2 && (has_den || nnum + nden + !xq_is1(&cn) > 1);
    if (par) xs_puts(s, "(");
    /* numerador */
    int wrote = 0;
    if (!xz_is1(&cn.n) || (!nnum)) { char *t = xz_str(&cn.n); xs_puts(s, t); xm_free(t); wrote = 1; }
    for (int i = i0; i < n; i++) if (!xe_neg_exp(f[i])) { if (wrote) xs_puts(s, "*"); xe_print(s, f[i], 2); wrote = 1; }
    if (has_den) {
        xs_puts(s, "/");
        const int many = (nden + !xz_is1(&cn.d)) > 1;
        if (many) xs_puts(s, "(");
        int w2 = 0;
        if (!xz_is1(&cn.d)) { char *t = xz_str(&cn.d); xs_puts(s, t); xm_free(t); w2 = 1; }
        for (int i = i0; i < n; i++) if (xe_neg_exp(f[i])) {
            if (w2) xs_puts(s, "*");
            XE *inv = xe_pow(f[i]->a[0], xe_neg(f[i]->a[1]));
            xe_print(s, inv, many ? 2 : 3); w2 = 1;
        }
        if (many) xs_puts(s, ")");
    }
    if (par) xs_puts(s, ")");
}
static void xe_print(XmS *s, const XE *e, int prec) {
    /* prec: 0 soma, 1 termo com sinal, 2 fator de produto, 3 base de potencia */
    switch (e->k) {
    case XE_NUM: xe_print_num(s, &e->q, prec); return;
    case XE_SYM: xs_puts(s, e->s); return;
    case XE_FN:
        if (e->f == F_EXP && xe_is1(e->a[0])) { xs_puts(s, "e"); return; }
        xs_puts(s, g_xe_fn[e->f]); xs_puts(s, "("); xe_print(s, e->a[0], 0); xs_puts(s, ")"); return;
    case XE_ADD: {
        if (prec > 0) xs_puts(s, "(");
        /* ordem de impressao: grau total decrescente, numero no fim */
        int *ix = (int *)xm_alloc(sizeof(int) * (size_t)e->n); double *dg = (double *)xm_alloc(sizeof(double) * (size_t)e->n);
        /* empate de grau: ordem alfabetica do termo sem sinal (C1*cos antes de C2*sin) */
        char **key = (char **)xm_alloc(sizeof(char *) * (size_t)e->n);
        for (int i = 0; i < e->n; i++) {
            ix[i] = i; dg[i] = e->a[i]->k == XE_NUM ? -1 : xe_tdeg(e->a[i]);
            XmS ks = {0}; xe_print(&ks, xe_negative_form(e->a[i]) ? xe_neg(e->a[i]) : e->a[i], 1); key[i] = (char *)xs_str(&ks);
        }
        for (int i = 1; i < e->n; i++)
            for (int j = i; j > 0 && (dg[ix[j]] > dg[ix[j - 1]] || (dg[ix[j]] == dg[ix[j - 1]] && strcmp(key[ix[j]], key[ix[j - 1]]) < 0)); j--) { int t = ix[j]; ix[j] = ix[j - 1]; ix[j - 1] = t; }
        for (int i = 0; i < e->n; i++) {
            const XE *t = e->a[ix[i]];
            const int neg = xe_negative_form(t);
            if (i) xs_puts(s, neg ? " - " : " + "); else if (neg) xs_puts(s, "-");
            xe_print(s, neg ? xe_neg((XE *)t) : (XE *)t, 1);
        }
        xm_free(ix); xm_free(dg); xm_free(key);
        if (prec > 0) xs_puts(s, ")");
        return;
    }
    case XE_MUL: {
        if (xe_negative_form(e)) { if (prec > 0) xs_puts(s, "("); xs_puts(s, "-"); xe_print_mul(s, xe_neg((XE *)e), 2); if (prec > 0) xs_puts(s, ")"); return; }
        xe_print_mul(s, e, prec); return;
    }
    case XE_POW: {
        const XE *b = e->a[0], *x = e->a[1];
        if (x->k == XE_NUM && xz_cmp_i(&x->q.d, 2) == 0 && xz_is1(&x->q.n)) { xs_puts(s, "sqrt("); xe_print(s, b, 0); xs_puts(s, ")"); return; }
        if (xe_negative_form(x)) { if (prec > 2) xs_puts(s, "("); xs_puts(s, "1/"); xe_print(s, xe_pow((XE *)b, xe_neg((XE *)x)), 3); if (prec > 2) xs_puts(s, ")"); return; }
        if (prec > 3) xs_puts(s, "(");
        xe_print(s, b, 3); xs_puts(s, "^"); xe_print(s, x, 3);
        if (prec > 3) xs_puts(s, ")");
        return;
    }
    }
}
static char *xe_str(const XE *e) { XmS s = {0}; xe_print(&s, e, 0); return s.p ? s.p : xm_strdup(""); }
static void xm_put_e(const XE *e) { char *t = xe_str(e); const size_t n = strlen(t); if (n > 6000) xm_p("%.3000s ... (%zu characters)", t, n); else xm_ps(t); xm_free(t); }
static int xe_size(const XE *e) { int n = 1; for (int i = 0; i < e->n; i++) n += xe_size(e->a[i]); if (e->k == XE_NUM) n += (e->q.n.n + e->q.d.n) / 4; return n; }

/* ---- estrutura ---- */
static int xe_has(const XE *e, const char *v) {
    if (e->k == XE_SYM) return !strcmp(e->s, v);
    for (int i = 0; i < e->n; i++) if (xe_has(e->a[i], v)) return 1;
    return 0;
}
static XE *xe_rebuild(const XE *e, XE **na) {
    switch (e->k) {
    case XE_ADD: return xe_add(na, e->n);
    case XE_MUL: return xe_mul(na, e->n);
    case XE_POW: return xe_pow(na[0], na[1]);
    case XE_FN: return xe_fn(e->f, na[0]);
    default: return (XE *)e;
    }
}
/* troca toda ocorrencia de old por nw */
static XE *xe_replace(const XE *e, const XE *old, XE *nw) {
    if (xe_eq(e, old)) return nw;
    if (!e->n) return (XE *)e;
    XE **na = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n); int ch = 0;
    for (int i = 0; i < e->n; i++) { na[i] = xe_replace(e->a[i], old, nw); if (na[i] != e->a[i]) ch = 1; }
    return ch ? xe_rebuild(e, na) : (XE *)e;
}
static XE *xe_subst(const XE *e, const char *v, XE *val) { XE *s = xe_sym(v); return xe_replace(e, s, val); }
/* simbolos livres (sem pi), em ordem alfabetica */
static int xe_syms(const XE *e, const char **out, int n, int max) {
    if (e->k == XE_SYM && strcmp(e->s, "pi")) { for (int i = 0; i < n; i++) if (!strcmp(out[i], e->s)) return n; if (n < max) { int k = n; while (k > 0 && strcmp(out[k - 1], e->s) > 0) { out[k] = out[k - 1]; k--; } out[k] = e->s; n++; } return n; }
    for (int i = 0; i < e->n; i++) n = xe_syms(e->a[i], out, n, max);
    return n;
}
/* a variavel: a dada, ou a unica (ou a primeira de x, t, y, z, ...) */
static const char *xe_pick_var(const XE *e, const char *given) {
    if (given && *given) return given;
    const char *s[32]; const int n = xe_syms(e, s, 0, 32);
    if (n == 1) return s[0];
    static const char *pref[] = {"x", "t", "z", "y", "u", "s", "r", "n", NULL};
    for (int k = 0; pref[k]; k++) for (int i = 0; i < n; i++) if (!strcmp(s[i], pref[k])) return s[i];
    return n ? s[0] : "x";
}

/* ---- expansao ---- */
static XE *xe_expand(const XE *e);
static XE *xe_expand_mul2(XE *a, XE *b) {
    if (a->k != XE_ADD && b->k != XE_ADD) return xe_mul2(a, b);
    const int na = a->k == XE_ADD ? a->n : 1, nb = b->k == XE_ADD ? b->n : 1;
    if ((long)na * nb > 200000) xm_fail("expansion too large (%d x %d terms). Ask for a smaller expression or do not expand.", na, nb);
    XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)(na * nb)); int k = 0;
    for (int i = 0; i < na; i++) for (int j = 0; j < nb; j++) t[k++] = xe_mul2(a->k == XE_ADD ? a->a[i] : a, b->k == XE_ADD ? b->a[j] : b);
    xm_tick();
    return xe_add(t, k);
}
static XE *xe_expand(const XE *e) {
    if (!e->n) return (XE *)e;
    XE **na = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n);
    for (int i = 0; i < e->n; i++) na[i] = xe_expand(e->a[i]);
    if (e->k == XE_MUL) { XE *r = na[0]; for (int i = 1; i < e->n; i++) r = xe_expand_mul2(r, na[i]); return r; }
    if (e->k == XE_POW && na[0]->k == XE_ADD && na[1]->k == XE_NUM && xq_isint(&na[1]->q) && xq_sgn(&na[1]->q) > 0) {
        const long long k = xz_get_i64(&na[1]->q.n);
        if (k > 400) return xe_pow(na[0], na[1]);
        XE *r = xe_int(1), *b = na[0];
        for (long long kk = k; kk; kk >>= 1) { if (kk & 1) r = xe_expand_mul2(r, b); if (kk > 1) b = xe_expand_mul2(b, b); }
        return r;
    }
    if (e->k == XE_POW && na[0]->k == XE_ADD && na[1]->k == XE_NUM && xq_isint(&na[1]->q) && xq_sgn(&na[1]->q) < 0) {
        XE *pos = xe_expand(xe_pow(na[0], xe_neg(na[1])));
        return xe_pow(pos, xe_int(-1));
    }
    return xe_rebuild(e, na);
}

/* ---- avaliacao numerica ---- */
typedef struct { const char *name; double v; } XeVal;
static double xe_eval(const XE *e, const XeVal *env, int nenv) {
    switch (e->k) {
    case XE_NUM: return xq_get_d(&e->q);
    case XE_SYM:
        if (!strcmp(e->s, "pi")) return M_PI;
        for (int i = 0; i < nenv; i++) if (!strcmp(env[i].name, e->s)) return env[i].v;
        return NAN;
    case XE_ADD: { double s = 0; for (int i = 0; i < e->n; i++) s += xe_eval(e->a[i], env, nenv); return s; }
    case XE_MUL: { double s = 1; for (int i = 0; i < e->n; i++) s *= xe_eval(e->a[i], env, nenv); return s; }
    case XE_POW: {
        const double b = xe_eval(e->a[0], env, nenv), x = xe_eval(e->a[1], env, nenv);
        if (b < 0 && e->a[1]->k == XE_NUM && !xq_isint(&e->a[1]->q) && xz_odd(&e->a[1]->q.d)) return -pow(-b, x);       /* raiz impar de negativo */
        return pow(b, x);
    }
    case XE_FN: {
        const double a = xe_eval(e->a[0], env, nenv);
        switch (e->f) {
        case F_SIN: return sin(a); case F_COS: return cos(a); case F_TAN: return tan(a); case F_EXP: return exp(a); case F_LOG: return log(a);
        case F_ASIN: return asin(a); case F_ACOS: return acos(a); case F_ATAN: return atan(a); case F_SINH: return sinh(a); case F_COSH: return cosh(a);
        case F_TANH: return tanh(a); case F_ASINH: return asinh(a); case F_ACOSH: return acosh(a); case F_ATANH: return atanh(a); case F_ABS: return fabs(a);
        case F_SIGN: return (a > 0) - (a < 0);
        }
    }
    }
    return NAN;
}
static double xe_eval1(const XE *e, const char *v, double x) { XeVal env = {v, x}; return xe_eval(e, &env, 1); }

/* ---- derivada ---- */
static XE *xe_diff(const XE *e, const char *v) {
    if (!xe_has(e, v)) return xe_int(0);
    switch (e->k) {
    case XE_SYM: return xe_int(1);
    case XE_ADD: { XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n); for (int i = 0; i < e->n; i++) t[i] = xe_diff(e->a[i], v); return xe_add(t, e->n); }
    case XE_MUL: {
        XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n); int k = 0;
        for (int i = 0; i < e->n; i++) {
            if (!xe_has(e->a[i], v)) continue;
            XE **f = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n);
            for (int j = 0; j < e->n; j++) f[j] = j == i ? xe_diff(e->a[i], v) : e->a[j];
            t[k++] = xe_mul(f, e->n);
        }
        return xe_add(t, k);
    }
    case XE_POW: {
        XE *b = e->a[0], *x = e->a[1];
        if (!xe_has(x, v)) { XE *t[3] = {x, xe_pow(b, xe_sub(x, xe_int(1))), xe_diff(b, v)}; return xe_mul(t, 3); }
        if (!xe_has(b, v)) { XE *t[3] = {(XE *)e, xe_fn(F_LOG, b), xe_diff(x, v)}; return xe_mul(t, 3); }
        /* b^x (x' log b + x b'/b) */
        XE *inner = xe_add2(xe_mul2(xe_diff(x, v), xe_fn(F_LOG, b)), xe_div(xe_mul2(x, xe_diff(b, v)), b));
        return xe_mul2((XE *)e, inner);
    }
    case XE_FN: {
        XE *u = e->a[0], *du = xe_diff(u, v), *d;
        switch (e->f) {
        case F_SIN: d = xe_fn(F_COS, u); break;
        case F_COS: d = xe_neg(xe_fn(F_SIN, u)); break;
        case F_TAN: d = xe_add2(xe_int(1), xe_powi(xe_fn(F_TAN, u), 2)); break;
        case F_EXP: d = (XE *)e; break;
        case F_LOG: d = xe_powi(u, -1); break;
        case F_ASIN: d = xe_pow(xe_sub(xe_int(1), xe_powi(u, 2)), xe_frac(-1, 2)); break;
        case F_ACOS: d = xe_neg(xe_pow(xe_sub(xe_int(1), xe_powi(u, 2)), xe_frac(-1, 2))); break;
        case F_ATAN: d = xe_powi(xe_add2(xe_int(1), xe_powi(u, 2)), -1); break;
        case F_SINH: d = xe_fn(F_COSH, u); break;
        case F_COSH: d = xe_fn(F_SINH, u); break;
        case F_TANH: d = xe_sub(xe_int(1), xe_powi(xe_fn(F_TANH, u), 2)); break;
        case F_ASINH: d = xe_pow(xe_add2(xe_powi(u, 2), xe_int(1)), xe_frac(-1, 2)); break;
        case F_ACOSH: d = xe_pow(xe_sub(xe_powi(u, 2), xe_int(1)), xe_frac(-1, 2)); break;
        case F_ATANH: d = xe_powi(xe_sub(xe_int(1), xe_powi(u, 2)), -1); break;
        case F_ABS: d = xe_fn(F_SIGN, u); break;
        default: d = xe_int(0); break;
        }
        return xe_mul2(d, du);
    }
    }
    return xe_int(0);
}

/* ---- conversao para polinomio em uma variavel (coeficientes racionais) ---- */
static int xe_to_qpoly(const XE *e0, const char *v, XqP *out) {
    XE *e = xe_expand(e0);
    const int n = e->k == XE_ADD ? e->n : 1;
    int deg = 0;
    /* primeiro passa: grau e se e polinomio */
    for (int i = 0; i < n; i++) {
        XE *t = e->k == XE_ADD ? e->a[i] : e; Xq c = {{0}, {0}}; XE *r; xe_split_coef(t, &c, &r);
        int d = 0;
        if (r) {
            if (xe_issym(r, v)) d = 1;
            else if (r->k == XE_POW && xe_issym(r->a[0], v) && r->a[1]->k == XE_NUM && xq_isint(&r->a[1]->q) && xq_sgn(&r->a[1]->q) > 0 && xz_cmp_i(&r->a[1]->q.n, 100000) < 0) d = (int)xz_get_i64(&r->a[1]->q.n);
            else return 0;
        }
        if (d > deg) deg = d;
    }
    XqP p = xqp_new(deg);
    for (int i = 0; i < n; i++) {
        XE *t = e->k == XE_ADD ? e->a[i] : e; Xq c = {{0}, {0}}; XE *r; xe_split_coef(t, &c, &r);
        int d = !r ? 0 : xe_issym(r, v) ? 1 : (int)xz_get_i64(&r->a[1]->q.n);
        xq_add(&p.c[d], &p.c[d], &c);
    }
    xqp_trim(&p); xqp_free(out); *out = p;
    return 1;
}
static XE *xe_from_qpoly(const XqP *p, const char *v) {
    if (p->d < 0) return xe_int(0);
    XE **t = (XE **)xm_alloc(sizeof(XE *) * (size_t)(p->d + 1)); int k = 0;
    for (int i = 0; i <= p->d; i++) if (!xq_is0(&p->c[i])) t[k++] = xe_mul2(xe_numq(&p->c[i]), xe_powi(xe_sym(v), i));
    return xe_add(t, k);
}
/* funcao racional N/D em v (coeficientes racionais): 1 se e */
static int xe_to_ratfun(const XE *e, const char *v, XqP *N, XqP *D) {
    switch (e->k) {
    case XE_NUM: xqp_free(N); *N = xqp_new(0); xq_copy(&N->c[0], &e->q); xqp_trim(N); xqp_free(D); *D = xqp_const(1); return 1;
    case XE_SYM: if (strcmp(e->s, v)) return 0; xqp_free(N); *N = xqp_x(); xqp_free(D); *D = xqp_const(1); return 1;
    case XE_ADD: case XE_MUL: {
        XqP n = xqp_const(e->k == XE_ADD ? 0 : 1), d = xqp_const(1);
        for (int i = 0; i < e->n; i++) {
            XqP a = {0, -1}, b = {0, -1};
            if (!xe_to_ratfun(e->a[i], v, &a, &b)) return 0;
            if (e->k == XE_ADD) { XqP t1 = xqp_mul(&n, &b), t2 = xqp_mul(&a, &d), t3 = xqp_add(&t1, &t2), t4 = xqp_mul(&d, &b); xqp_set(&n, &t3); xqp_set(&d, &t4); xqp_free(&t1); xqp_free(&t2); }
            else { XqP t1 = xqp_mul(&n, &a), t2 = xqp_mul(&d, &b); xqp_set(&n, &t1); xqp_set(&d, &t2); }
            if (d.d > 0) { XqP g = xqp_gcd(&n, &d); if (g.d > 0) { XqP q1 = {0, -1}, q2 = {0, -1}; xqp_divmod(&q1, NULL, &n, &g); xqp_divmod(&q2, NULL, &d, &g); xqp_set(&n, &q1); xqp_set(&d, &q2); } xqp_free(&g); }
            xqp_free(&a); xqp_free(&b);
        }
        xqp_set(N, &n); xqp_set(D, &d); return 1;
    }
    case XE_POW: {
        if (e->a[1]->k != XE_NUM || !xq_isint(&e->a[1]->q) || xz_cmp_i(&e->a[1]->q.n, 1000) > 0 || xz_cmp_i(&e->a[1]->q.n, -1000) < 0) return 0;
        XqP a = {0, -1}, b = {0, -1};
        if (!xe_to_ratfun(e->a[0], v, &a, &b)) return 0;
        long k = (long)xz_get_i64(&e->a[1]->q.n);
        if (k < 0) { XqP t = a; a = b; b = t; k = -k; }
        if (a.d < 0) xm_fail("division by zero in the expression.");
        XqP n = xqp_const(1), d = xqp_const(1);
        for (long i = 0; i < k; i++) { XqP t1 = xqp_mul(&n, &a), t2 = xqp_mul(&d, &b); xqp_set(&n, &t1); xqp_set(&d, &t2); }
        xqp_set(N, &n); xqp_set(D, &d); xqp_free(&a); xqp_free(&b); return 1;
    }
    default: return 0;
    }
}
/* junta em uma fracao reduzida (so funcoes racionais em uma variavel) */
static XE *xe_together(const XE *e, const char *v) {
    XqP N = {0, -1}, D = {0, -1};
    if (!xe_to_ratfun(e, v, &N, &D)) return (XE *)e;
    Xq lc = {{0}, {0}}; xq_copy(&lc, &D.c[D.d]); xq_inv(&lc, &lc);
    XqP n2 = xqp_scale(&N, &lc), d2 = xqp_scale(&D, &lc);
    XE *num = xe_from_qpoly(&n2, v);
    if (d2.d == 0) return num;
    return xe_div(num, xe_from_qpoly(&d2, v));
}
/* reducao trigonometrica: cos(u)^k (k >= 2) -> cos(u)^(k-2) (1 - sin(u)^2) */
static XE *xe_trig_reduce(const XE *e) {
    if (!e->n) return (XE *)e;
    XE **na = (XE **)xm_alloc(sizeof(XE *) * (size_t)e->n);
    for (int i = 0; i < e->n; i++) na[i] = xe_trig_reduce(e->a[i]);
    if (e->k == XE_POW && na[0]->k == XE_FN && na[0]->f == F_COS && xe_isint(na[1]) && xz_cmp_i(&na[1]->q.n, 2) >= 0 && xz_cmp_i(&na[1]->q.n, 64) <= 0) {
        const long long k = xz_get_i64(&na[1]->q.n);
        XE *s2 = xe_sub(xe_int(1), xe_powi(xe_fn(F_SIN, na[0]->a[0]), 2));
        return xe_mul2(xe_powi(na[0], k - 2), xe_expand(xe_powi(s2, 1)));
    }
    return xe_rebuild(e, na);
}
/* simplificacao: a menor entre a forma dada, expandida, fracao unica e reducao trigonometrica */
static XE *xe_simplify(const XE *e) {
    XE *best = (XE *)e; int bs = xe_size(e);
    XE *c[4]; int nc = 0;
    c[nc++] = xe_expand(e);
    const char *v = xe_pick_var(e, NULL);
    c[nc++] = xe_together(e, v);
    c[nc++] = xe_expand(xe_trig_reduce(c[0]));
    for (int i = 0; i < nc; i++) { const int s = xe_size(c[i]); if (s < bs) { bs = s; best = c[i]; } }
    return best;
}
/* zero numerico: avalia em alguns pontos (com todos os simbolos livres) */
static int xe_numzero(const XE *e) {
    const char *s[32]; const int n = xe_syms(e, s, 0, 32);
    XeVal env[32]; int seen = 0;
    for (int trial = 0; trial < 6; trial++) {
        for (int i = 0; i < n; i++) { env[i].name = s[i]; env[i].v = 0.3 + 1.7 * xm_randd() + 0.13 * i; }
        const double v = xe_eval(e, env, n);
        if (xm_isnan(v) || xm_isinf(v)) continue;
        seen++;
        if (fabs(v) > 1e-9) return 0;
    }
    return seen > 0;
}
