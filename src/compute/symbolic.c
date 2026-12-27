/* ---------- compute: algebra simbolica ----------
 * Forma canonica: so NUM, SYM, ADD, MUL, POW e CALL; soma e produto n-arios, ordenados, com termos iguais juntos; raiz e
 * potencia fracionaria; e^u e CALL exp(u); subtracao e divisao viram coeficiente -1 e expoente negativo. Em cima dela:
 * derivada, expansao, primitiva, polinomios com coeficientes racionais e simplificacao pela forma mais curta. */
static KcN *kn_simp(const KcN *n);
static KcN *kn_mkpow(KcN *b, KcN *e);
static KcN *kn_addv(KcN **t, int n);
static KcN *kn_mulv(KcN **f, int n);
static KcN *kn_add2(KcN *a, KcN *b) { KcN *t[2] = {a, b}; return kn_addv(t, 2); }
static KcN *kn_mul2(KcN *a, KcN *b) { KcN *t[2] = {a, b}; return kn_mulv(t, 2); }
static KcN *kn_mul3(KcN *a, KcN *b, KcN *c) { KcN *t[3] = {a, b, c}; return kn_mulv(t, 3); }
static KcN *kn_powi(KcN *a, int64_t k) { return kn_mkpow(a, kn_i(k)); }
static KcN *kn_neg(KcN *a) { return kn_mul2(kn_i(-1), a); }
static int kn_is(const KcN *n, int64_t i) { return n->t == NK_NUM && kv_isint(n->v, i); }
static int kn_isfn(const KcN *n, const char *f) { return n->t == NK_CALL && n->n == 1 && !strcmp(n->s, f); }
static int kn_int(const KcN *n, int64_t *i) { if (n->t != NK_NUM || n->v->t != KT_INT || !kb_fits64(n->v->q.n)) return 0; *i = kb_i(n->v->q.n); return 1; }

static int kn_cmp(const KcN *a, const KcN *b) {
    if (a == b) return 0;
    if (a->t != b->t) return a->t < b->t ? -1 : 1;
    if (a->t == NK_NUM) { if (a->v->t != b->v->t && !(kv_real(a->v) && kv_real(b->v))) return a->v->t < b->v->t ? -1 : 1; if (a->v->t == KT_CPX || a->v->t > KT_STR) return a->v < b->v ? -1 : 1; return kv_cmp(a->v, b->v); }
    if (a->s && b->s) { const int c = strcmp(a->s, b->s); if (c) return c; }
    for (int i = 0; i < a->n && i < b->n; i++) { const int c = kn_cmp(a->a[i], b->a[i]); if (c) return c; }
    return a->n - b->n;
}
static int kn_size(const KcN *n) { int k = n->t == NK_NUM && n->v->t == KT_RAT ? 2 : 1; for (int i = 0; i < n->n; i++) k += kn_size(n->a[i]); return k; }
static int kn_has(const KcN *n, const char *x) { if (n->t == NK_SYM) return !strcmp(n->s, x); for (int i = 0; i < n->n; i++) if (kn_has(n->a[i], x)) return 1; return 0; }
/* grau total aproximado, para a ordem de escrita */
static double kn_deg(const KcN *n) {
    switch (n->t) {
        case NK_SYM: return strcmp(n->s, "pi") ? 1 : 0;
        case NK_MUL: { double s = 0; for (int i = 0; i < n->n; i++) s += kn_deg(n->a[i]); return s; }
        case NK_ADD: { double m = 0; for (int i = 0; i < n->n; i++) { const double d = kn_deg(n->a[i]); if (d > m) m = d; } return m; }
        case NK_POW: return n->a[1]->t == NK_NUM && kv_real(n->a[1]->v) ? kn_deg(n->a[0]) * kv_x(n->a[1]->v) : 0;
        default: return 0;
    }
}
static void kn_split(KcN *t, KcV **c, KcN **r) {      /* termo = c * r; r NULL para numero */
    if (t->t == NK_NUM) { *c = t->v; *r = NULL; return; }
    if (t->t == NK_MUL && t->a[0]->t == NK_NUM) {
        *c = t->a[0]->v; if (t->n == 2) { *r = t->a[1]; return; }
        KcN *k = kn_new(NK_MUL, 0); k->n = t->n - 1; k->a = t->a + 1; *r = k; return;
    }
    *c = kv_i(1); *r = t;
}
static KcN *kn_join(KcV *c, KcN *r) {      /* o contrario de kn_split, sem distribuir */
    if (!r) return kn_num(c);
    if (kv_isint(c, 1)) return r;
    if (r->t == NK_MUL) { KcN *k = kn_new(NK_MUL, r->n + 1); k->a[0] = kn_num(c); memcpy(k->a + 1, r->a, (size_t)r->n * sizeof(KcN *)); return k; }
    return kn_2(NK_MUL, kn_num(c), r);
}
typedef struct { KcV *c; KcN *r; double d; } KcT;
static int kt_cmp(const void *x, const void *y) {
    const KcT *a = (const KcT *)x, *b = (const KcT *)y;
    if (!a->r || !b->r) return !a->r - !b->r;
    if (a->d != b->d) return a->d > b->d ? -1 : 1;
    return kn_cmp(a->r, b->r);
}
static const KcN *kn_sqof(const KcN *r, const char *f) {      /* fator f(u)^2 dentro do termo */
    for (int i = 0; i < (r->t == NK_MUL ? r->n : 1); i++) { const KcN *k = r->t == NK_MUL ? r->a[i] : r; if (k->t == NK_POW && kn_is(k->a[1], 2) && kn_isfn(k->a[0], f)) return k; }
    return NULL;
}
static KcN *kn_addv(KcN **t, int n) {
    int m = 0; for (int i = 0; i < n; i++) m += t[i]->t == NK_ADD ? t[i]->n : 1;
    KcT *v = (KcT *)kc_alloc((size_t)(m + 1) * sizeof *v); int k = 0;
    for (int i = 0; i < n; i++) for (int j = 0; j < (t[i]->t == NK_ADD ? t[i]->n : 1); j++, k++) { kn_split(t[i]->t == NK_ADD ? t[i]->a[j] : t[i], &v[k].c, &v[k].r); v[k].d = v[k].r ? kn_deg(v[k].r) : 0; }
    kc_tickn((unsigned)m + 1);
    qsort(v, (size_t)m, sizeof *v, kt_cmp);
    k = 0;
    for (int i = 0; i < m; i++) {
        if (k && kt_cmp(&v[k - 1], &v[i]) == 0) { v[k - 1].c = kv_add(v[k - 1].c, v[i].c); continue; }
        if (k && kv_is0(v[k - 1].c)) k--;
        v[k++] = v[i];
    }
    if (k && kv_is0(v[k - 1].c)) k--;
    for (int i = 0; i < k; i++) for (int h = 0; h < 2; h++) {      /* sin^2 + cos^2 = 1, cosh^2 - sinh^2 = 1 */
        const KcN *q = v[i].r ? kn_sqof(v[i].r, h ? "cosh" : "cos") : NULL; if (!q) continue;
        KcN *o = kn_powi(kn_call(h ? "sinh" : "sin", q->a[0]->a[0]), 2), *rest = kn_mul2(v[i].r, kn_powi(q->a[0], -2)), *w = kn_mul2(rest, o);
        for (int j = 0; j < k; j++) if (j != i && v[j].r && !kn_cmp(v[j].r, w) && kv_num(v[i].c) && kv_eq(v[j].c, h ? kv_neg(v[i].c) : v[i].c)) {
            KcN **z = (KcN **)kc_alloc((size_t)k * sizeof *z); int c = 0; z[c++] = kn_mul2(kn_num(v[i].c), rest);
            for (int l = 0; l < k; l++) if (l != i && l != j) z[c++] = kn_join(v[l].c, v[l].r);
            return kn_addv(z, c);
        }
    }
    if (!k) return kn_i(0);
    if (k == 1) return kn_join(v[0].c, v[0].r);
    KcN *r = kn_new(NK_ADD, k); for (int i = 0; i < k; i++) r->a[i] = kn_join(v[i].c, v[i].r);
    return r;
}
static int kn_fcmp(const void *a, const void *b) { return kn_cmp(*(KcN *const *)a, *(KcN *const *)b); }
static KcN *kn_mulv(KcN **f, int n) {
    int m = 0; for (int i = 0; i < n; i++) m += f[i]->t == NK_MUL ? f[i]->n : 1;
    KcN **b = (KcN **)kc_alloc((size_t)(m + 1) * sizeof *b), **e = (KcN **)kc_alloc((size_t)(m + 1) * sizeof *e); int k = 0; KcV *c = kv_i(1); KcN *ex = NULL;
    for (int i = 0; i < n; i++) for (int j = 0; j < (f[i]->t == NK_MUL ? f[i]->n : 1); j++) {
        KcN *x = f[i]->t == NK_MUL ? f[i]->a[j] : f[i];
        if (x->t == NK_NUM) { c = kv_mul(c, x->v); continue; }
        if (kn_isfn(x, "exp")) { ex = ex ? kn_add2(ex, x->a[0]) : x->a[0]; continue; }
        KcN *bb = x->t == NK_POW ? x->a[0] : x, *ee = x->t == NK_POW ? x->a[1] : kn_i(1); int h = 0;
        while (h < k && kn_cmp(b[h], bb)) h++;
        if (h < k) e[h] = kn_add2(e[h], ee); else { b[k] = bb; e[k++] = ee; }
    }
    if (kv_is0(c)) return kn_i(0);
    KcN **o = (KcN **)kc_alloc((size_t)(k + 2) * sizeof *o); int q = 0, again = 0;
    if (ex) b[k] = NULL;
    for (int i = 0; i < k + (ex != NULL); i++) {
        KcN *p = b[i] && i < k ? kn_mkpow(b[i], e[i]) : kn_is(ex, 0) ? kn_i(1) : kn_call("exp", ex);
        if (p->t == NK_NUM) c = kv_mul(c, p->v); else { if (p->t == NK_MUL) again = 1; o[q++] = p; }
    }
    if (kv_is0(c)) return kn_i(0);
    if (again) { o[q++] = kn_num(c); return kn_mulv(o, q); }
    if (!q) return kn_num(c);
    if (q == 1) {
        if (kv_isint(c, 1)) return o[0];
        if (o[0]->t == NK_ADD) { KcN **z = (KcN **)kc_alloc((size_t)o[0]->n * sizeof *z); for (int i = 0; i < o[0]->n; i++) z[i] = kn_mul2(kn_num(c), o[0]->a[i]); return kn_addv(z, o[0]->n); }
        return kn_2(NK_MUL, kn_num(c), o[0]);
    }
    qsort(o, (size_t)q, sizeof *o, kn_fcmp);
    const int w = !kv_isint(c, 1); KcN *r = kn_new(NK_MUL, q + w); if (w) r->a[0] = kn_num(c);
    memcpy(r->a + w, o, (size_t)q * sizeof *o); return r;
}
static KcN *kn_mkpow(KcN *b, KcN *e) {
    int64_t k;
    if (kn_is(e, 0)) return kn_i(1);
    if (kn_is(e, 1) || kn_is(b, 1)) return b;
    if (kn_isfn(b, "exp")) return kn_call("exp", kn_mul2(b->a[0], e));
    if (b->t == NK_NUM && e->t == NK_NUM) {
        if (e->v->t == KT_INT || !kv_exact(b->v) || !kv_exact(e->v)) return kn_num(kv_pow(b->v, e->v));
        if (kv_is0(b->v)) return kn_i(0);
        if (!b->v->q.n->neg && kb_fits64(e->v->q.n) && e->v->q.d->n == 1 && e->v->q.d->d[0] <= 64 && kb_bits(b->v->q.n) < 50 && kb_bits(b->v->q.d) < 30) {      /* tira os quadrados (cubos...) perfeitos de dentro da raiz */
            const int q = (int)e->v->q.d->d[0]; KcV *w; { Kb *f; kb_divf(e->v->q.n, e->v->q.d, &f, NULL); w = kv_b(f); }
            KcV *fr = kv_sub(e->v, w); const uint64_t p = (uint64_t)kb_i(fr->q.n);
            Kb *in = kb_mul(b->v->q.n, kb_pow(b->v->q.d, (uint64_t)q - 1)), *out = kb_u64(1);
            if (p == 1 || kb_bits(in) * (long)p < 60) {
                in = kb_pow(in, p);
                if (kb_bits(in) <= 60) for (uint64_t d = 2, z = kb_lo64(in); d < 100000; d++) {
                    uint64_t dq = 1; int i = 0; for (; i < q && dq <= z / d; i++) dq *= d;
                    if (i < q) break;
                    while (z % dq == 0) { z /= dq; out = kb_muls(out, (int64_t)d); } in = kb_u64(z);
                }
                KcV *c = kv_mul(kv_pow(b->v, w), kv_q(out, kb_pow(b->v->q.d, p)));
                if (kb_is1(in)) return kn_num(c);
                KcN *rt = kn_2(NK_POW, kn_num(kv_b(in)), kn_num(kv_ii(1, q))); return kv_isint(c, 1) ? rt : kn_2(NK_MUL, kn_num(c), rt);
            }
        }
        return kn_2(NK_POW, b, e);
    }
    if (kn_int(e, &k)) {
        if (b->t == NK_POW) return kn_mkpow(b->a[0], kn_mul2(b->a[1], e));
        if (b->t == NK_MUL) { KcN **z = (KcN **)kc_alloc((size_t)b->n * sizeof *z); for (int i = 0; i < b->n; i++) z[i] = kn_mkpow(b->a[i], e); return kn_mulv(z, b->n); }
    } else if (e->t == NK_NUM && kv_exact(e->v)) {
        if (b->t == NK_POW && kn_is(b->a[1], 2) && kv_eq(e->v, kv_ii(1, 2))) return kn_call("abs", b->a[0]);
        if (b->t == NK_MUL && b->a[0]->t == NK_NUM && kv_real(b->a[0]->v) && kv_x(b->a[0]->v) > 0) { KcV *c; KcN *r; kn_split(b, &c, &r); return kn_mul2(kn_mkpow(kn_num(c), e), kn_mkpow(r, e)); }
    }
    return kn_2(NK_POW, b, e);
}
/* u = q * pi com q racional? */
static int kn_pimul(const KcN *u, KcV **q) {
    if (kn_is(u, 0)) { *q = kv_i(0); return 1; }
    if (u->t == NK_SYM && !strcmp(u->s, "pi")) { *q = kv_i(1); return 1; }
    if (u->t == NK_MUL && u->n == 2 && u->a[0]->t == NK_NUM && kv_exact(u->a[0]->v) && u->a[1]->t == NK_SYM && !strcmp(u->a[1]->s, "pi")) { *q = u->a[0]->v; return 1; }
    return 0;
}
static KcN *kn_sinpi(KcV *q) {      /* sin(q pi) para multiplos de pi/12 com forma simples; NULL se nao ha */
    KcV *t = kv_op('%', kv_mul(q, kv_i(12)), kv_i(24)); if (t->t != KT_INT) return NULL;
    int k = (int)kb_i(t->q.n), sg = 1; if (k >= 12) { k -= 12; sg = -1; } if (k > 6) k = 12 - k;
    KcN *half = kn_num(kv_ii(sg, 2));
    return k == 0 ? kn_i(0) : k == 6 ? kn_i(sg) : k == 2 ? half : k == 3 ? kn_mul2(half, kn_mkpow(kn_i(2), kn_num(kv_ii(1, 2)))) : k == 4 ? kn_mul2(half, kn_mkpow(kn_i(3), kn_num(kv_ii(1, 2)))) : NULL;
}
static int kn_negative(const KcN *u) {      /* sinal de menos na frente? */
    if (u->t == NK_ADD) u = u->a[0];
    if (u->t == NK_MUL) u = u->a[0];
    return u->t == NK_NUM && kv_real(u->v) && kv_x(u->v) < 0;
}
static int kc_in(const char *set, const char *f) { char k[40]; snprintf(k, sizeof k, "|%.36s|", f); return strstr(set, k) != NULL; }
static KcN *kn_fn(const char *f, KcN *u) {      /* funcao de um argumento, simplificada */
    if (!strcmp(f, "sqrt")) return kn_mkpow(u, kn_num(kv_ii(1, 2)));
    if (!strcmp(f, "cbrt")) return kn_mkpow(u, kn_num(kv_ii(1, 3)));
    if (!strcmp(f, "log")) f = "ln";
    if (!strcmp(f, "log10") || !strcmp(f, "log2")) return kn_mul2(kn_fn("ln", u), kn_powi(kn_fn("ln", kn_i(f[4] ? 10 : 2)), -1));
    if (!strcmp(f, "sec")) return kn_powi(kn_fn("cos", u), -1);
    if (!strcmp(f, "csc")) return kn_powi(kn_fn("sin", u), -1);
    if (!strcmp(f, "cot")) return kn_mul2(kn_fn("cos", u), kn_powi(kn_fn("sin", u), -1));
    if (!strcmp(f, "exp")) {
        if (kn_is(u, 0)) return kn_i(1);
        if (kn_isfn(u, "ln")) return u->a[0];
        if (u->t == NK_MUL && u->n == 2 && u->a[0]->t == NK_NUM && kn_isfn(u->a[1], "ln")) return kn_mkpow(u->a[1]->a[0], u->a[0]);
    }
    if (!strcmp(f, "ln")) { if (kn_is(u, 1)) return kn_i(0); if (kn_isfn(u, "exp")) return u->a[0]; }
    KcV *q;
    if ((!strcmp(f, "sin") || !strcmp(f, "cos") || !strcmp(f, "tan")) && kn_pimul(u, &q)) {
        KcN *s = kn_sinpi(q), *c = kn_sinpi(kv_add(q, kv_ii(1, 2)));
        if (*f == 's' && s) return s;
        if (*f == 'c' && c) return c;
        if (*f == 't' && s && c && !kn_is(c, 0)) return kn_mul2(s, kn_powi(c, -1));
    }
    if (kn_is(u, 0) && kc_in("|asin|atan|sinh|tanh|asinh|atanh|erf|abs|", f)) return kn_i(0);
    if (kn_is(u, 0) && !strcmp(f, "cosh")) return kn_i(1);
    if (!strcmp(f, "abs") && u->t == NK_NUM && kv_real(u->v)) return kv_x(u->v) < 0 ? kn_num(kv_neg(u->v)) : u;
    if (kn_negative(u)) {
        if (kc_in("|sin|tan|asin|atan|sinh|tanh|asinh|atanh|erf|", f)) return kn_neg(kn_call(f, kn_neg(u)));
        if (kc_in("|cos|cosh|abs|", f)) return kn_call(f, kn_neg(u));
    }
    return kn_call(f, u);
}
static KcN *kn_simp(const KcN *n) {
    if (n->t == NK_NUM) { if (n->v->t == KT_SYM) return kn_simp(n->v->y); return (KcN *)n; }
    if (n->t == NK_SYM) return !strcmp(n->s, "e") ? kn_call("exp", kn_i(1)) : (KcN *)n;
    if (++kc.depth > KC_DEPTH) kc_fail("the expression is nested too deeply. Next: split it into steps");
    KcN **a = (KcN **)kc_alloc((size_t)(n->n + 1) * sizeof *a), *r; for (int i = 0; i < n->n; i++) a[i] = kn_simp(n->a[i]);
    kc.depth--; kc_tick();
    switch (n->t) {
        case NK_ADD: r = kn_addv(a, n->n); break;
        case NK_SUB: r = kn_add2(a[0], kn_neg(a[1])); break;
        case NK_MUL: r = kn_mulv(a, n->n); break;
        case NK_DIV: r = kn_mul2(a[0], kn_powi(a[1], -1)); break;
        case NK_NEG: r = kn_neg(a[0]); break;
        case NK_PCT: r = kn_mul2(kn_num(kv_ii(1, 100)), a[0]); break;
        case NK_POW: r = kn_mkpow(a[0], a[1]); break;
        case NK_CALL: if (n->n == 1) { r = kn_fn(n->s, a[0]); break; }
            if (n->n == 2 && !strcmp(n->s, "log")) { r = kn_mul2(kn_fn("ln", a[0]), kn_powi(kn_fn("ln", a[1]), -1)); break; }
            if (n->n == 2 && !strcmp(n->s, "root")) { r = kn_mkpow(a[0], kn_powi(a[1], -1)); break; }
            if (n->n == 2 && !strcmp(n->s, "pow")) { r = kn_mkpow(a[0], a[1]); break; }
            /* fallthrough */
        default: r = kn_new(n->t, n->n); r->s = n->s; r->v = n->v; r->a = a;
    }
    return r;
}

/* ---- escrita ---- */
static void kn_print(KcS *s, const KcN *n, int prec) {      /* prec: 0 soma, 1 produto, 2 divisor, 3 base de potencia */
    switch (n->t) {
        case NK_NUM: {
            const int neg = kv_real(n->v) && kv_x(n->v) < 0, w = (n->v->t == KT_RAT && prec >= 1 && prec != 4) || (neg && prec >= 1) || (n->v->t == KT_CPX && prec);
            if (w) ks_put(s, "(");
            if (n->v->t == KT_RAT) { ks_put(s, kb_text(n->v->q.n, 10)); ks_put(s, "/"); ks_put(s, kb_text(n->v->q.d, 10)); } else kv_text(s, n->v, 0);
            if (w) ks_put(s, ")");
            return;
        }
        case NK_SYM: ks_put(s, n->s); return;
        case NK_ADD:
            if (prec) ks_put(s, "(");
            for (int i = 0; i < n->n; i++) {
                KcN *t = n->a[i]; const int ng = i && kn_negative(t) && t->t != NK_ADD;
                if (i) ks_put(s, ng ? " - " : " + ");
                kn_print(s, ng ? kn_neg(t) : t, ng && t->t == NK_ADD ? 1 : 0);
            }
            if (prec) ks_put(s, ")");
            return;
        case NK_MUL: {
            KcV *c; KcN *r; kn_split((KcN *)n, &c, &r); KcS up = {0}, dn = {0}; int nu = 0, nd = 0; ks_put(&up, ""); ks_put(&dn, "");
            const int neg = kv_real(c) && kv_x(c) < 0; if (neg) c = kv_neg(c);
            if (c->t == KT_RAT) { if (!kb_is1(c->q.n)) { ks_put(&up, kb_text(c->q.n, 10)); nu++; } ks_put(&dn, kb_text(c->q.d, 10)); nd++; }
            else if (!kv_isint(c, 1)) { kv_text(&up, c, 0); nu++; }
            const int rn = r->t == NK_MUL ? r->n : 1; int cnt = 0;
            for (int i = 0; i < rn; i++) { const KcN *f = r->t == NK_MUL ? r->a[i] : r; if (!(f->t == NK_POW && kn_negative(f->a[1]))) cnt++; }
            for (int i = 0; i < rn; i++) {
                KcN *f = r->t == NK_MUL ? r->a[i] : r;
                if (f->t == NK_POW && kn_negative(f->a[1])) { if (nd++) ks_put(&dn, "*"); kn_print(&dn, kn_mkpow(f->a[0], kn_neg(f->a[1])), 2); }
                else { if (nu++) ks_put(&up, "*"); kn_print(&up, f, cnt == 1 && nu == 1 && !nd && rn == 1 ? 1 : 1); }
            }
            const int w = prec >= 2 || (neg && prec == 1);
            if (w) ks_put(s, "(");
            if (neg) ks_put(s, "-");
            ks_put(s, nu ? up.p : "1"); if (nd) { ks_put(s, "/"); if (nd > 1) ks_put(s, "("); ks_put(s, dn.p); if (nd > 1) ks_put(s, ")"); }
            if (w) ks_put(s, ")");
            return;
        }
        case NK_POW:
            if (n->a[1]->t == NK_NUM && kv_exact(n->a[1]->v) && kv_eq(n->a[1]->v, kv_ii(1, 2))) { ks_put(s, "sqrt("); kn_print(s, n->a[0], 0); ks_put(s, ")"); return; }
            if (kn_negative(n->a[1])) { if (prec >= 2) ks_put(s, "("); ks_put(s, "1/"); kn_print(s, kn_mkpow(n->a[0], kn_neg(n->a[1])), 2); if (prec >= 2) ks_put(s, ")"); return; }
            if (prec == 3) ks_put(s, "(");
            kn_print(s, n->a[0], 3); ks_put(s, "^"); kn_print(s, n->a[1], 3);
            if (prec == 3) ks_put(s, ")");
            return;
        case NK_LIST: case NK_CALL:
            if (kn_isfn(n, "exp") && kn_is(n->a[0], 1)) { ks_put(s, "e"); return; }
            ks_put(s, n->t == NK_CALL ? n->s : ""); ks_put(s, n->t == NK_CALL ? "(" : "[");
            for (int i = 0; i < n->n; i++) { if (i) ks_put(s, ", "); kn_print(s, n->a[i], 0); }
            ks_put(s, n->t == NK_CALL ? ")" : "]"); return;
        case NK_CMP: kn_print(s, n->a[0], 0); ks_fmt(s, " %s ", n->s); kn_print(s, n->a[1], 0); return;
        default: ks_put(s, "?");
    }
}
static KcV *ky_num(KcN *n) { return n->t == NK_NUM ? n->v : kv_sym(n); }      /* simbolico que virou numero volta a ser numero */
static KcN *ky_node(KcV *v) { return v->t == KT_SYM ? v->y : kn_num(v); }
static KcV *ky_op(char op, KcV *a, KcV *b) {
    if (a->t > KT_CPX && a->t != KT_SYM && a->t != KT_LIST) kc_fail("%s cannot be mixed with a symbolic expression. Next: use plain numbers there", kv_tn[a->t]);
    if (b->t > KT_CPX && b->t != KT_SYM && b->t != KT_LIST) kc_fail("%s cannot be mixed with a symbolic expression. Next: use plain numbers there", kv_tn[b->t]);
    if (a->t == KT_LIST || b->t == KT_LIST) { const KcV *l = a->t == KT_LIST ? a : b; KcV *r = kv_list(l->l.n); for (int i = 0; i < l->l.n; i++) r->l.v[i] = a->t == KT_LIST ? kv_op(op, a->l.v[i], b) : kv_op(op, a, b->l.v[i]); return r; }
    KcN *x = ky_node(a), *y = ky_node(b);
    switch (op) {
        case '+': return ky_num(kn_add2(x, y));
        case '-': return ky_num(kn_add2(x, kn_neg(y)));
        case '*': return ky_num(kn_mul2(x, y));
        case '/': return ky_num(kn_mul2(x, kn_powi(y, -1)));
        case '^': return ky_num(kn_mkpow(x, y));
        default: kc_fail("remainder of a symbolic expression. Next: use polydiv(p, q, x) for polynomials");
    }
}

/* ---- derivada (entrada canonica) ---- */
static KcN *kn_diff(KcN *n, const char *x) {
    kc_tick();
    if (!kn_has(n, x)) return kn_i(0);
    switch (n->t) {
        case NK_SYM: return kn_i(1);
        case NK_ADD: { KcN **t = (KcN **)kc_alloc((size_t)n->n * sizeof *t); for (int i = 0; i < n->n; i++) t[i] = kn_diff(n->a[i], x); return kn_addv(t, n->n); }
        case NK_MUL: {
            KcN **t = (KcN **)kc_alloc((size_t)n->n * sizeof *t); int k = 0;
            for (int i = 0; i < n->n; i++) if (kn_has(n->a[i], x)) { KcN **f = (KcN **)kc_alloc((size_t)n->n * sizeof *f); memcpy(f, n->a, (size_t)n->n * sizeof *f); f[i] = kn_diff(n->a[i], x); t[k++] = kn_mulv(f, n->n); }
            return kn_addv(t, k);
        }
        case NK_POW: {
            KcN *b = n->a[0], *e = n->a[1];
            if (!kn_has(e, x)) return kn_mul3(e, kn_mkpow(b, kn_add2(e, kn_i(-1))), kn_diff(b, x));
            return kn_mul2(n, kn_add2(kn_mul2(kn_diff(e, x), kn_fn("ln", b)), kn_mul3(e, kn_diff(b, x), kn_powi(b, -1))));
        }
        case NK_CALL: if (n->n == 1) {
            KcN *u = n->a[0], *d = kn_diff(u, x), *g = NULL; const char *f = n->s; KcN *u2 = kn_powi(u, 2), *h = kn_num(kv_ii(-1, 2));
            if (!strcmp(f, "sin")) g = kn_fn("cos", u); else if (!strcmp(f, "cos")) g = kn_neg(kn_fn("sin", u));
            else if (!strcmp(f, "tan")) g = kn_add2(kn_powi(n, 2), kn_i(1)); else if (!strcmp(f, "exp")) g = n; else if (!strcmp(f, "ln")) g = kn_powi(u, -1);
            else if (!strcmp(f, "sinh")) g = kn_fn("cosh", u); else if (!strcmp(f, "cosh")) g = kn_fn("sinh", u); else if (!strcmp(f, "tanh")) g = kn_add2(kn_i(1), kn_neg(kn_powi(n, 2)));
            else if (!strcmp(f, "asin")) g = kn_mkpow(kn_add2(kn_i(1), kn_neg(u2)), h); else if (!strcmp(f, "acos")) g = kn_neg(kn_mkpow(kn_add2(kn_i(1), kn_neg(u2)), h));
            else if (!strcmp(f, "atan")) g = kn_powi(kn_add2(kn_i(1), u2), -1); else if (!strcmp(f, "asinh")) g = kn_mkpow(kn_add2(u2, kn_i(1)), h);
            else if (!strcmp(f, "acosh")) g = kn_mkpow(kn_add2(u2, kn_i(-1)), h); else if (!strcmp(f, "atanh")) g = kn_powi(kn_add2(kn_i(1), kn_neg(u2)), -1);
            else if (!strcmp(f, "abs")) g = kn_mul2(u, kn_powi(n, -1)); else if (!strcmp(f, "erf")) g = kn_mul3(kn_i(2), kn_mkpow(kn_symb("pi"), h), kn_call("exp", kn_neg(u2)));
            if (g) return kn_mul2(g, d);
        }
        /* fallthrough */
        default: kc_fail("no symbolic derivative for %s%s. Next: use derivative(f, x, a) for its numeric value at a point", n->t == NK_CALL ? n->s : "this construction", n->t == NK_CALL ? "()" : "");
    }
}
static KcN *kn_subst(const KcN *n, const char *x, KcN *v) {      /* troca x por v; o chamador simplifica */
    if (n->t == NK_SYM) return strcmp(n->s, x) ? (KcN *)n : v;
    if (!n->n) return (KcN *)n;
    KcN *r = kn_new(n->t, n->n); r->s = n->s; r->v = n->v; for (int i = 0; i < n->n; i++) r->a[i] = kn_subst(n->a[i], x, v);
    return r;
}
static void kn_syms(const KcN *n, const char **v, int *k, int max) {
    if (n->t == NK_SYM && strcmp(n->s, "pi") && strcmp(n->s, "e")) { for (int i = 0; i < *k; i++) if (!strcmp(v[i], n->s)) return; if (*k < max) v[(*k)++] = n->s; }
    for (int i = 0; i < n->n; i++) kn_syms(n->a[i], v, k, max);
}
static KcN *kn_expand(KcN *n) {      /* entrada canonica */
    if (n->t == NK_NUM || n->t == NK_SYM) return n;
    KcN **a = (KcN **)kc_alloc((size_t)(n->n + 1) * sizeof *a); for (int i = 0; i < n->n; i++) a[i] = kn_expand(n->a[i]);
    int64_t k;
    if (n->t == NK_ADD) return kn_addv(a, n->n);
    if (n->t == NK_POW && a[0]->t == NK_ADD && kn_int(a[1], &k) && llabs(k) >= 2 && llabs(k) <= 400) {
        KcN *r = a[0]; for (int64_t i = 1; i < llabs(k); i++) r = kn_expand(kn_2(NK_MUL, r, a[0]));
        return k < 0 ? kn_powi(r, -1) : r;
    }
    if (n->t == NK_MUL) {
        KcN *r = kn_i(1);
        for (int i = 0; i < n->n; i++) {
            const int p = r->t == NK_ADD ? r->n : 1, q = a[i]->t == NK_ADD ? a[i]->n : 1;
            if (p == 1 && q == 1) { r = kn_mul2(r, a[i]); continue; }
            if ((long)p * q > 200000) kc_fail("the expansion passes 200000 terms. Next: expand a smaller power, or give the variables values");
            KcN **t = (KcN **)kc_alloc((size_t)p * (size_t)q * sizeof *t); int c = 0;
            for (int x = 0; x < p; x++) for (int y = 0; y < q; y++) t[c++] = kn_mul2(r->t == NK_ADD ? r->a[x] : r, a[i]->t == NK_ADD ? a[i]->a[y] : a[i]);
            r = kn_addv(t, c);
        }
        return r;
    }
    if (n->t == NK_POW) return kn_mkpow(a[0], a[1]);
    KcN *r = kn_new(n->t, n->n); r->s = n->s; r->v = n->v; r->a = a; return r;
}

/* ---- polinomios de uma variavel, coeficientes exatos, do grau 0 para cima ---- */
typedef struct { KcV **c; int n; } KcP;      /* n = grau + 1; zero: n = 0 */
static KcP kp_new(int n) { KcP p = {(KcV **)kc_alloc((size_t)(n > 0 ? n : 1) * sizeof(KcV *)), n}; for (int i = 0; i < n; i++) p.c[i] = kv_i(0); return p; }
static KcP kp_trim(KcP p) { while (p.n && kv_is0(p.c[p.n - 1])) p.n--; return p; }
static KcP kp_c(KcV *v) { KcP p = kp_new(1); p.c[0] = v; return kp_trim(p); }
static KcP kp_addp(KcP a, KcP b, int sg) { KcP r = kp_new(a.n > b.n ? a.n : b.n); for (int i = 0; i < r.n; i++) { KcV *x = i < a.n ? a.c[i] : kv_i(0); r.c[i] = i < b.n ? kv_op(sg < 0 ? '-' : '+', x, b.c[i]) : x; } return kp_trim(r); }
static KcP kp_mulp(KcP a, KcP b) {
    if (!a.n || !b.n) return kp_new(0);
    if (a.n + b.n > 20000) kc_fail("the polynomial passes degree 20000. Next: use a smaller power");
    KcP r = kp_new(a.n + b.n - 1); for (int i = 0; i < a.n; i++) if (!kv_is0(a.c[i])) for (int j = 0; j < b.n; j++) r.c[i + j] = kv_add(r.c[i + j], kv_mul(a.c[i], b.c[j]));
    return kp_trim(r);
}
static KcP kp_scale(KcP a, KcV *k) { KcP r = kp_new(a.n); for (int i = 0; i < a.n; i++) r.c[i] = kv_mul(a.c[i], k); return kp_trim(r); }
static KcP kp_powp(KcP a, int64_t k) { KcP r = kp_c(kv_i(1)); while (k) { if (k & 1) r = kp_mulp(r, a); k >>= 1; if (k) a = kp_mulp(a, a); } return r; }
static void kp_divp(KcP a, KcP b, KcP *q, KcP *r) {
    if (!b.n) kc_fail("division by the zero polynomial. Next: check the divisor");
    KcP t = kp_new(a.n), s = kp_new(a.n >= b.n ? a.n - b.n + 1 : 0); memcpy(t.c, a.c, (size_t)a.n * sizeof(KcV *)); t.n = a.n;
    for (int i = a.n - b.n; i >= 0; i--) { KcV *k = kv_div(t.c[i + b.n - 1], b.c[b.n - 1]); s.c[i] = k; if (!kv_is0(k)) for (int j = 0; j < b.n; j++) t.c[i + j] = kv_sub(t.c[i + j], kv_mul(k, b.c[j])); }
    if (q) *q = kp_trim(s);
    if (r) *r = kp_trim(t);
}
static KcP kp_monic(KcP a) { return a.n ? kp_scale(a, kv_div(kv_i(1), a.c[a.n - 1])) : a; }
static KcP kp_gcdp(KcP a, KcP b) { while (b.n) { KcP r; kp_divp(a, b, NULL, &r); a = b; b = kp_monic(r); } return kp_monic(a); }
static KcP kp_diffp(KcP a) { KcP r = kp_new(a.n > 1 ? a.n - 1 : 0); for (int i = 1; i < a.n; i++) r.c[i - 1] = kv_mul(a.c[i], kv_i(i)); return kp_trim(r); }
static KcV *kp_eval(KcP a, KcV *x) { KcV *r = kv_i(0); for (int i = a.n - 1; i >= 0; i--) r = kv_add(kv_mul(r, x), a.c[i]); return r; }
/* n (qualquer forma) = p/q em x, coeficientes racionais; 0 se nao e. d NULL: so polinomio */
static int kp_from(const KcN *n, const char *x, KcP *p, KcP *d) {
    KcP a, b, c, e; const KcP one = kp_c(kv_i(1)); int64_t k; KcP *dp = d ? &c : NULL, *ep = d ? &e : NULL; c = e = one;
    if (d) *d = one;
    switch (n->t) {
        case NK_NUM: if (n->v->t == KT_SYM) return kp_from(n->v->y, x, p, d); if (!kv_exact(n->v)) return 0; *p = kp_c(n->v); return 1;
        case NK_SYM: if (strcmp(n->s, x)) return 0; *p = kp_new(2); p->c[1] = kv_i(1); return 1;
        case NK_NEG: if (!kp_from(n->a[0], x, p, d)) return 0; *p = kp_scale(*p, kv_i(-1)); return 1;
        case NK_ADD: case NK_SUB: case NK_MUL:
            if (!kp_from(n->a[0], x, p, d)) return 0;
            for (int i = 1; i < n->n; i++) {
                if (!kp_from(n->a[i], x, &b, ep)) return 0;
                if (n->t == NK_MUL) { *p = kp_mulp(*p, b); if (d) *d = kp_mulp(*d, e); }
                else if (!d || (d->n == 1 && e.n == 1 && kv_isint(d->c[0], 1) && kv_isint(e.c[0], 1))) *p = kp_addp(*p, b, n->t == NK_SUB ? -1 : 1);
                else { *p = kp_addp(kp_mulp(*p, e), kp_mulp(b, *d), n->t == NK_SUB ? -1 : 1); *d = kp_mulp(*d, e); }
            }
            return 1;
        case NK_DIV:
            if (!kp_from(n->a[0], x, &a, dp) || !kp_from(n->a[1], x, &b, ep)) return 0;
            if (!d) { if (b.n != 1) return 0; *p = kp_scale(a, kv_div(kv_i(1), b.c[0])); return 1; }
            if (!b.n) return 0;
            *p = kp_mulp(a, e); *d = kp_mulp(c, b); return 1;
        case NK_POW:
            { const KcN *ex = kn_simp(n->a[1]); if (!kn_int(ex, &k) || llabs(k) > 5000) return 0; }
            if (!kp_from(n->a[0], x, &a, dp)) return 0;
            if (k < 0) { if (!d) { if (a.n != 1) return 0; *p = kp_c(kv_pow(a.c[0], kv_i(k))); return 1; } if (!a.n) return 0; const KcP t = a; a = c; c = t; k = -k; }
            *p = kp_powp(a, k); if (d) *d = kp_powp(c, k);
            return 1;
        default: return 0;
    }
}
static KcN *kp_node(KcP p, const char *x) {
    if (!p.n) return kn_i(0);
    KcN **t = (KcN **)kc_alloc((size_t)p.n * sizeof *t); int k = 0;
    for (int i = p.n - 1; i >= 0; i--) if (!kv_is0(p.c[i])) t[k++] = kn_join(p.c[i], i ? kn_powi(kn_symb(x), i) : NULL);
    if (k == 1) return t[0];
    KcN *r = kn_new(NK_ADD, k); memcpy(r->a, t, (size_t)k * sizeof *t); return r;
}
/* conteudo racional: p = c * primitivo inteiro com o lider positivo */
static KcV *kp_content(KcP p) {
    Kb *g = kb_u64(0), *l = kb_u64(1); if (!p.n) return kv_i(1);
    for (int i = 0; i < p.n; i++) { g = kb_gcd(g, p.c[i]->q.n); l = kb_mul(l, kb_div(p.c[i]->q.d, kb_gcd(l, p.c[i]->q.d))); }
    if (p.c[p.n - 1]->q.n->neg) g = kb_neg(g);
    return kv_q(g, l);
}
static int kp_roots(const double *c, int n, double *re, double *im);      /* numeric.c: raizes de grau n */
typedef struct { KcP p; int m; } KcFp;
/* fatora em Q um polinomio primitivo sem fator repetido: junta raizes numericas em candidatos inteiros e confere pela divisao exata */
static void kp_split(KcP p, int m, KcFp *o, int *k) {
    const int n = p.n - 1;
    if (n >= 2 && n <= 18) {
        double c[20], re[20], im[20]; for (int i = 0; i <= n; i++) { c[i] = kv_x(p.c[i]); if (!kc_fin(c[i])) goto whole; }
        if (!kp_roots(c, n, re, im)) goto whole;
        const double lc = c[n];
        for (int sz = 1; sz <= n / 2; sz++) {
            int ix[20]; for (int i = 0; i < sz; i++) ix[i] = i;
            for (;;) {
                double qr[12] = {1}, qi[12] = {0}; double si = 0; for (int i = 0; i < sz; i++) si += im[ix[i]];
                if (fabs(si) < 1e-6 * (1 + fabs(si))) {
                    for (int i = 0; i < sz; i++) { const double a = re[ix[i]], b = im[ix[i]]; for (int j = i + 1; j >= 0; j--) { const double x = (j ? qr[j - 1] : 0) - (j <= i ? a * qr[j] - b * qi[j] : 0), y = (j ? qi[j - 1] : 0) - (j <= i ? a * qi[j] + b * qr[j] : 0); qr[j] = x; qi[j] = y; } }
                    int ok = 1; KcP q = kp_new(sz + 1);
                    for (int j = 0; j <= sz && ok; j++) { const double v = lc * qr[j], r = floor(v + 0.5); if (fabs(v - r) > 1e-4 * (1 + fabs(v) * 1e-6) || fabs(lc * qi[j]) > 1e-3 || fabs(r) > 4e15) ok = 0; else q.c[j] = kv_i((int64_t)r); }
                    if (ok) {
                        KcP d, r; q = kp_scale(q, kv_div(kv_i(1), kp_content(q))); kp_divp(p, q, &d, &r);
                        if (!r.n) { o[*k].p = q; o[(*k)++].m = m; d = kp_scale(d, kv_div(kv_i(1), kp_content(d))); if (d.n > 1) kp_split(d, m, o, k); return; }
                    }
                }
                kc_tick(); int i = sz - 1; while (i >= 0 && ix[i] == n - sz + i) i--;
                if (i < 0) break;
                ix[i]++; for (int j = i + 1; j < sz; j++) ix[j] = ix[j - 1] + 1;
            }
        }
    }
whole:
    o[*k].p = p; o[(*k)++].m = m;
}
/* p = c * prod o[i].p ^ o[i].m (Yun e kp_split) */
static KcV *kp_factor(KcP p, KcFp *o, int *k) {
    KcV *c = kp_content(p); *k = 0; if (p.n <= 1) return p.n ? p.c[0] : kv_i(0);
    p = kp_scale(p, kv_div(kv_i(1), c)); KcP g = kp_gcdp(p, kp_diffp(p)), w, r; kp_divp(p, g, &w, NULL);
    for (int m = 1; w.n > 1; m++) {
        KcP y = kp_gcdp(w, g), z; kp_divp(w, y, &z, NULL);
        if (z.n > 1) kp_split(kp_scale(z, kv_div(kv_i(1), kp_content(z))), m, o, k);
        w = y; kp_divp(g, y, &r, NULL); g = r;
    }
    return c;
}
static KcN *kp_factored(KcP p, const char *x) {
    KcFp *f = (KcFp *)kc_alloc((size_t)(p.n + 2) * sizeof *f); int k; KcV *c = kp_factor(p, f, &k);
    if (!k) return kn_num(c);
    KcN *r = kn_new(NK_MUL, k + 1); r->a[0] = kn_num(c); for (int i = 0; i < k; i++) { KcN *q = kp_node(f[i].p, x); r->a[i + 1] = f[i].m > 1 ? kn_2(NK_POW, q, kn_i(f[i].m)) : q; }
    if (kv_isint(c, 1)) { r->a++; r->n--; }
    return r->n == 1 ? r->a[0] : r;
}
static KcN *kn_simplify(KcN *raw) {
    KcN *s = kn_simp(raw), *best = s; const char *v[4]; int k = 0; kn_syms(s, v, &k, 4);
    KcP p, q;
    if (k == 1 && kp_from(raw, v[0], &p, &q) && q.n) {
        KcP g = kp_gcdp(p, q), a, b; if (!p.n) return kn_i(0);
        kp_divp(p, g, &a, NULL); kp_divp(q, g, &b, NULL); KcV *cb = kp_content(b); a = kp_scale(a, kv_div(kv_i(1), cb)); b = kp_scale(b, kv_div(kv_i(1), cb));
        KcN *r = b.n == 1 ? kn_mul2(kp_node(a, v[0]), kn_powi(kn_num(b.c[0]), -1)) : kn_2(NK_MUL, kp_node(a, v[0]), kn_2(NK_POW, kp_node(b, v[0]), kn_i(-1)));
        if (r->t == NK_MUL && kn_is(r->a[0], 1)) r = r->a[1];
        return kn_size(r) <= kn_size(best) || g.n > 1 ? r : best;
    }
    KcN *e = kn_expand(s); if (kn_size(e) < kn_size(best)) best = e;
    return best;
}

/* ---- primitiva ---- */
static KcN *kn_integ(KcN *n, const char *x, int d);
static int kn_linear(KcN *u, const char *x, KcN **a) { *a = kn_simp(kn_expand(kn_diff(u, x))); return !kn_has(*a, x) && !kn_is(*a, 0); }      /* u = a x + b */
static KcN *kn_replace(const KcN *n, const KcN *g, KcN *u) {      /* troca toda ocorrencia da subexpressao g */
    if (!kn_cmp(n, g)) return u;
    if (!n->n) return (KcN *)n;
    KcN *r = kn_new(n->t, n->n); r->s = n->s; r->v = n->v; for (int i = 0; i < n->n; i++) r->a[i] = kn_replace(n->a[i], g, u);
    return r;
}
static void kn_subs(KcN *n, const char *x, KcN **o, int *k) {      /* candidatos a substituicao: argumentos de funcao, bases, funcoes */
    if (*k >= 12 || !kn_has(n, x)) return;
    if (n->t == NK_CALL || n->t == NK_POW) { o[(*k)++] = n; if (*k < 12 && n->a[0]->t != NK_SYM && kn_has(n->a[0], x)) o[(*k)++] = n->a[0]; }
    for (int i = 0; i < n->n; i++) kn_subs(n->a[i], x, o, k);
}
static KcN *kn_integ_rat(KcP p, KcP q, const char *x) {      /* p/q com q de raizes racionais simples ou quadratico */
    KcP qu, r, g = kp_gcdp(p, q); kp_divp(p, g, &p, NULL); kp_divp(q, g, &q, NULL); kp_divp(p, q, &qu, &r);
    KcN *X = kn_symb(x), *s = kn_i(0); for (int i = 0; i < qu.n; i++) s = kn_add2(s, kn_mul2(kn_num(kv_div(qu.c[i], kv_i(i + 1))), kn_powi(X, i + 1)));
    if (!r.n) return s;
    if (kp_gcdp(q, kp_diffp(q)).n > 1) return NULL;
    KcFp f[24]; int k; if (q.n > 20) return NULL; kp_factor(q, f, &k);
    for (int i = 0; i < k; i++) {
        KcP h = f[i].p;
        if (h.n == 2) { KcV *rt = kv_neg(kv_div(h.c[0], h.c[1])), *re = kv_div(kp_eval(r, rt), kp_eval(kp_diffp(q), rt)); s = kn_add2(s, kn_mul2(kn_num(re), kn_call("ln", kn_call("abs", kn_add2(X, kn_num(kv_neg(rt))))))); continue; }
        if (h.n != 3) return NULL;
        KcP o, inv; kp_divp(q, h, &o, NULL);      /* parte de h: (B x + C)/h, com B x + C = r * o^-1 mod h */
        KcP r0 = h, r1, t0 = kp_new(0), t1 = kp_c(kv_i(1)); kp_divp(o, h, NULL, &r1);
        while (r1.n > 1) { KcP qq, rr; kp_divp(r0, r1, &qq, &rr); KcP t = kp_addp(t0, kp_mulp(qq, t1), -1); t0 = t1; t1 = t; r0 = r1; r1 = rr; }
        if (!r1.n) return NULL;
        inv = kp_scale(t1, kv_div(kv_i(1), r1.c[0])); KcP bc; kp_divp(kp_mulp(r, inv), h, NULL, &bc);
        KcV *a = h.c[2], *b = h.c[1], *c = h.c[0], *B = bc.n > 1 ? bc.c[1] : kv_i(0), *C = bc.n ? bc.c[0] : kv_i(0), *D = kv_sub(kv_mul(kv_i(4), kv_mul(a, c)), kv_mul(b, b));
        KcV *hb = kv_div(B, kv_mul(kv_i(2), a)), *kk = kv_sub(C, kv_mul(hb, b));
        if (!kv_is0(hb)) s = kn_add2(s, kn_mul2(kn_num(hb), kn_call("ln", kn_call("abs", kp_node(h, x)))));
        if (kv_is0(kk)) continue;
        KcN *L = kp_node(kp_diffp(h), x);
        if (kv_x(D) > 0) { KcN *sq = kn_mkpow(kn_num(D), kn_num(kv_ii(-1, 2))); s = kn_add2(s, kn_mul3(kn_num(kv_mul(kv_i(2), kk)), sq, kn_fn("atan", kn_expand(kn_mul2(L, sq))))); }
        else { KcN *sq = kn_mkpow(kn_num(kv_neg(D)), kn_num(kv_ii(1, 2))); s = kn_add2(s, kn_mul3(kn_num(kk), kn_powi(sq, -1), kn_call("ln", kn_call("abs", kn_mul2(kn_add2(L, kn_neg(sq)), kn_powi(kn_add2(L, sq), -1)))))); }
    }
    return s;
}
static KcN *kn_integ1(KcN *n, const char *x, int d) {      /* um fator que depende de x */
    KcN *X = kn_symb(x), *a, *u; KcV *half = kv_ii(1, 2);
    if (!kn_cmp(n, X)) return kn_mul2(kn_num(half), kn_powi(X, 2));
    if (n->t == NK_POW && !kn_has(n->a[1], x) && kn_linear(n->a[0], x, &a)) {
        if (kn_is(n->a[1], -1)) return kn_mul2(kn_call("ln", kn_call("abs", n->a[0])), kn_powi(a, -1));
        KcN *e1 = kn_add2(n->a[1], kn_i(1)); return kn_mul3(kn_mkpow(n->a[0], e1), kn_powi(e1, -1), kn_powi(a, -1));
    }
    if (n->t == NK_POW && !kn_has(n->a[0], x) && kn_linear(n->a[1], x, &a)) return kn_mul3(n, kn_powi(kn_fn("ln", n->a[0]), -1), kn_powi(a, -1));
    if (n->t == NK_POW && kn_is(n->a[1], 2) && n->a[0]->t == NK_CALL && kn_linear(n->a[0]->a[0], x, &a)) {
        u = n->a[0]->a[0]; const int s = kn_isfn(n->a[0], "sin");
        if (s || kn_isfn(n->a[0], "cos")) return kn_mul2(kn_add2(kn_mul2(kn_num(half), u), kn_mul2(kn_num(kv_ii(s ? -1 : 1, 4)), kn_fn("sin", kn_expand(kn_mul2(kn_i(2), u))))), kn_powi(a, -1));
        if (kn_isfn(n->a[0], "tan")) return kn_mul2(kn_add2(n->a[0], kn_neg(u)), kn_powi(a, -1));
    }
    if (n->t == NK_POW && kn_is(n->a[1], -2) && kn_isfn(n->a[0], "cos") && kn_linear(n->a[0]->a[0], x, &a)) return kn_mul2(kn_fn("tan", n->a[0]->a[0]), kn_powi(a, -1));
    if (n->t == NK_CALL && n->n == 1 && kn_linear(n->a[0], x, &a)) {
        const char *f = n->s; KcN *F = NULL; u = n->a[0]; KcN *one = kn_i(1), *u2 = kn_powi(u, 2);
        if (!strcmp(f, "sin")) F = kn_neg(kn_fn("cos", u)); else if (!strcmp(f, "cos")) F = kn_fn("sin", u); else if (!strcmp(f, "exp")) F = n;
        else if (!strcmp(f, "tan")) F = kn_neg(kn_call("ln", kn_call("abs", kn_fn("cos", u)))); else if (!strcmp(f, "ln")) F = kn_add2(kn_mul2(u, n), kn_neg(u));
        else if (!strcmp(f, "sinh")) F = kn_fn("cosh", u); else if (!strcmp(f, "cosh")) F = kn_fn("sinh", u); else if (!strcmp(f, "tanh")) F = kn_call("ln", kn_fn("cosh", u));
        else if (!strcmp(f, "atan")) F = kn_add2(kn_mul2(u, n), kn_mul2(kn_num(kv_ii(-1, 2)), kn_call("ln", kn_add2(u2, one))));
        else if (!strcmp(f, "asin")) F = kn_add2(kn_mul2(u, n), kn_mkpow(kn_add2(one, kn_neg(u2)), kn_num(half)));
        else if (!strcmp(f, "acos")) F = kn_add2(kn_mul2(u, n), kn_neg(kn_mkpow(kn_add2(one, kn_neg(u2)), kn_num(half))));
        if (F) return kn_expand(kn_mul2(F, kn_powi(a, -1)));
    }
    (void)d; return NULL;
}
static KcN *kn_integ(KcN *n, const char *x, int d) {
    if (d > 12) return NULL;
    KcN *X = kn_symb(x); kc_tick();
    if (!kn_has(n, x)) return kn_mul2(n, X);
    if (n->t == NK_ADD) { KcN *s = kn_i(0); for (int i = 0; i < n->n; i++) { KcN *t = kn_integ(n->a[i], x, d + 1); if (!t) return NULL; s = kn_add2(s, t); } return s; }
    KcN *c = kn_i(1), *r = kn_i(1), *t;
    for (int i = 0; i < (n->t == NK_MUL ? n->n : 1); i++) { KcN *f = n->t == NK_MUL ? n->a[i] : n; if (kn_has(f, x)) r = kn_mul2(r, f); else c = kn_mul2(c, f); }
    if ((t = kn_integ1(r, x, d))) return kn_mul2(c, t);
    KcP p, q; if (kp_from(r, x, &p, &q) && q.n && (t = kn_integ_rat(p, q, x))) return kn_mul2(c, t);
    if (r->t == NK_MUL) {
        int64_t k; KcN *a, *b;
        for (int i = 0; i < r->n; i++) {      /* x^k * f: por partes */
            KcN *pw = r->a[i]; if (!(pw->t == NK_SYM || (pw->t == NK_POW && pw->a[0]->t == NK_SYM && kn_int(pw->a[1], &k) && k > 0 && k < 40))) continue;
            KcN *g = kn_mul2(r, kn_powi(pw, -1));
            if (g->t == NK_CALL && kc_in("|exp|sin|cos|sinh|cosh|", g->s) && kn_linear(g->a[0], x, &a)) { KcN *G = kn_integ1(g, x, d); if (!G) continue; KcN *in = kn_integ(kn_expand(kn_mul2(kn_diff(pw, x), G)), x, d); if (in) return kn_mul2(c, kn_add2(kn_mul2(pw, G), kn_neg(in))); }
            if (kn_isfn(g, "ln") || kn_isfn(g, "atan")) { KcN *P = kn_integ1(pw, x, d); if (!P) { P = kn_integ(pw, x, d + 1); } if (!P) continue; KcN *in = kn_integ(kn_simplify(kn_mul2(P, kn_diff(g, x))), x, d + 1); if (in) return kn_mul2(c, kn_add2(kn_mul2(P, g), kn_neg(in))); }
        }
        if (r->n == 2) for (int i = 0; i < 2; i++) {      /* e^(ax+..) sin(bx+..) */
            KcN *e = r->a[i], *g = r->a[1 - i]; const int s = kn_isfn(g, "sin");
            if (!kn_isfn(e, "exp") || !(s || kn_isfn(g, "cos")) || !kn_linear(e->a[0], x, &a) || !kn_linear(g->a[0], x, &b)) continue;
            KcN *S = kn_fn("sin", g->a[0]), *C = kn_fn("cos", g->a[0]), *m = s ? kn_add2(kn_mul2(a, S), kn_neg(kn_mul2(b, C))) : kn_add2(kn_mul2(a, C), kn_mul2(b, S));
            return kn_mul2(c, kn_expand(kn_mul3(e, m, kn_powi(kn_add2(kn_powi(a, 2), kn_powi(b, 2)), -1))));
        }
    }
    KcN *cd[12]; int nc = 0; kn_subs(r, x, cd, &nc);
    if (!kn_has(r, "u_")) for (int i = 0; i < nc; i++) {      /* u = g(x), du = g' dx */
        KcN *g = cd[i], *dg = kn_diff(g, x); if (kn_is(dg, 0)) continue;
        KcN *h = kn_simplify(kn_replace(kn_simp(kn_mul2(r, kn_powi(dg, -1))), g, kn_symb("u_")));
        if (kn_has(h, x)) continue;
        if ((t = kn_integ(h, "u_", d + 3))) return kn_mul2(c, kn_simp(kn_subst(t, "u_", g)));
    }
    KcN *e = kn_expand(r); if (kn_cmp(e, r) && (t = kn_integ(e, x, d + 4))) return kn_mul2(c, t);
    return NULL;
}
