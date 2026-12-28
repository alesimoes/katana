/* ---------- compute: avaliador e porta de entrada ----------
 * kc_run(texto, digitos, prazo, saida): instrucoes separadas por ; ou quebra de linha; nome = valor; f(x) = expressao. */
static int kc_lev(const char *a, const char *b) { int r[40], n = (int)strlen(b); if (n > 38 || strlen(a) > 38) return 99; for (int j = 0; j <= n; j++) r[j] = j; for (int i = 1; a[i - 1]; i++) { int d = r[0]; r[0] = i; for (int j = 1; j <= n; j++) { const int t = r[j], c = d + (tolower((unsigned char)a[i - 1]) != tolower((unsigned char)b[j - 1])); r[j] = t + 1 < r[j - 1] + 1 ? t + 1 : r[j - 1] + 1; if (c < r[j]) r[j] = c; d = t; } } return r[n]; }
static const char *kc_fname(int i) {      /* todos os nomes de funcao em sequencia */
    const int a = (int)(sizeof kc_tab / sizeof *kc_tab), b = (int)(sizeof kc_lz / sizeof *kc_lz); if (i < a) return kc_tab[i].n; i -= a; if (i < b) return kc_lz[i].n; i -= b;
    const char *p = kc_fn1s + 1; while (i-- && *p) p = strchr(p, '|') + 1; return *p ? kc_strn(p, strcspn(p, "|")) : NULL;
}
__attribute__((noreturn)) static void kc_unknown(const char *s, int call) {
    KcS o = {0}; const char *n; int k = 0; ks_put(&o, "");
    for (int d = 1; d <= 3 && k < 4; d++) for (int i = 0; (n = kc_fname(i)) && k < 4; i++) if (kc_lev(s, n) == d && (size_t)d * 2 <= strlen(s)) { ks_fmt(&o, "%s%s", k ? ", " : "", n); k++; }
    if (call) kc_fail("there is no function %s. Next: %s%s%shelp() lists every function; a product needs *: %s*(...)", s, k ? "did you mean " : "", o.p, k ? "? " : "", s);
    kc_fail("%s has no value. Next: %s%s%sgive it one first (%s = ...; then the expression)", s, k ? "did you mean the function " : "", o.p, k ? "? or " : "", s);
}
static KcV *kc_help(const char *what) {
    KcS s = {0}; const char *g[40]; int ng = 0;
    for (int pass = 0; pass < 2; pass++) for (size_t i = 0; i < (pass ? sizeof kc_lz / sizeof *kc_lz : sizeof kc_tab / sizeof *kc_tab); i++) { const char *x = pass ? kc_lz[i].g : kc_tab[i].g; int h = 0; for (int j = 0; j < ng; j++) if (!strcmp(g[j], x)) h = 1; if (!h) g[ng++] = x; }
    for (int j = 0; j < ng; j++) {
        const int all = what && !strcmp(what, g[j]); int k = 0;
        for (int pass = 0; pass < 2; pass++) for (size_t i = 0; i < (pass ? sizeof kc_lz / sizeof *kc_lz : sizeof kc_tab / sizeof *kc_tab); i++) {
            const char *x = pass ? kc_lz[i].g : kc_tab[i].g, *n = pass ? kc_lz[i].n : kc_tab[i].n, *sg = pass ? kc_lz[i].sig : kc_tab[i].sig; if (strcmp(x, g[j])) continue;
            if (what && !all) { if (!strcmp(what, n)) return kv_s(sg); continue; }
            if (what) ks_fmt(&s, "%s%s", k++ ? "\n" : "", sg); else { if (!k) ks_fmt(&s, "%s%s: ", s.n ? "\n" : "", g[j]); ks_fmt(&s, "%s%s", k++ ? ", " : "", n); }
        }
    }
    if (what && s.n) return kv_s(s.p);
    if (what) { if (kc_in(kc_fn1s, what)) { ks_fmt(&s, "%s(x)", what); return kv_s(s.p); } if (!strcmp(what, "N")) return kv_s("N(expression, digits)"); kc_unknown(what, 1); }
    ks_put(&s, "\none argument: "); for (const char *p = kc_fn1s + 1; *p; p++) ks_add(&s, *p == '|' ? (p[1] ? ", " : "") : p, *p == '|' ? (p[1] ? 2 : 0) : 1);
    ks_put(&s, "\nalso: N(expression, digits), if(condition, a, b), help(\"group or function\"); constants pi, e, i, tau, phi, inf; angles in radians (30 deg works); units: 5 km to mile");
    return kv_s(s.p);
}
static KcV *kc_ident(const KcN *n, KcB *env) {
    const char *s = n->s; const KcB *b = kb_find(env, s);
    if (b) { if (b->body) kc_fail("%s is a function. Next: call it with its argument%s: %s(...)", s, b->np == 1 ? "" : "s", s); if (b->v->t == KT_SYM && b->v->y->t != NK_NUM) { const char *v[8]; int k = 0; kn_syms(b->v->y, v, &k, 8); for (int i = 0; i < k; i++) { const KcB *z = kb_find(env, v[i]); if (!z || z == b || (z->v && z->v->t == KT_SYM)) return b->v; } return kc_eval(b->v->y, env); } return b->v; }
    if (!strcmp(s, "pi")) return kc.digits ? kv_f(kf_pi()) : kv_d(M_PI);
    if (!strcmp(s, "e")) return kc.digits ? kv_f(kf_exp(kf_i(1))) : kv_d(M_E);
    if (!strcmp(s, "tau")) return kc.digits ? kv_f(kf_scale(kf_pi(), 1)) : kv_d(2 * M_PI);
    if (!strcmp(s, "phi")) return kv_div(kv_add(kv_i(1), kv_sqrt(kv_i(5))), kv_i(2));
    if (!strcmp(s, "i") || !strcmp(s, "j")) return kv_c(0, 1);
    if (!strcmp(s, "true") || !strcmp(s, "false")) return kv_bool(*s == 't');
    if (!strcmp(s, "inf") || !strcmp(s, "infinity")) kc_fail("inf is only a limit of integral, sum or limit. Next: use a finite number here");
    if (!strcmp(s, "deg")) return kc.digits ? kv_f(kf_divi(kf_pi(), 180)) : kv_d(kc_deg());
    if (!strcmp(s, "rad")) return kv_i(1);
    if (ku_temp(s) == 'C' || ku_temp(s) == 'F') kc_fail("a temperature in %s only works in a conversion. Next: write 25 degC to degF, or use K", s);
    KcV *u = ku_value(s); if (u) return u;
    size_t l = strlen(s); if (l == 1 || (l <= 3 && isdigit((unsigned char)s[l - 1])) || (l > 2 && s[1] == '_') || kc_in("|theta|alpha|beta|gamma|delta|lambda|omega|sigma|rho|", s) || s[0] == 1) return kv_sym((KcN *)n);
    kc_unknown(s, 0);
}
static int kc_truth(const KcV *v) { if (v->t == KT_BOOL) return v->b; if (kv_num(v)) return !kv_is0(v); kc_fail("a condition is needed, not %s. Next: write a comparison such as x > 0", kv_tn[v->t]); }
static KcV *kc_callv(const char *f, KcV **a, int n) {
    if (kc_in(kc_fn1s, f)) { if (n != 1) kc_fail("%s takes 1 argument and got %d. Next: write %s(x)", f, n, f); return kf_fn1(f, a[0]); }
    if (n == 1 && (!strcmp(f, "sum") || !strcmp(f, "prod"))) return (*f == 's' ? fz_suml : fz_prodl)(a, 1);
    if (n >= 1 && !strcmp(f, "sum") ) { KcV *s = kv_i(0); for (int i = 0; i < n; i++) s = kv_add(s, a[i]); return s; }
    if (!strcmp(f, "base2")) return fz_base((KcV *[]){a[0], kv_i(2)}, 2);
    if (!strcmp(f, "hex")) { if (n != 1) kc_fail("hex takes 1 argument. Next: hex(255)"); return fz_base((KcV *[]){a[0], kv_i(16)}, 2); }
    if (!strcmp(f, "pow") && (n == 2 || n == 3)) return n == 2 ? kv_pow(a[0], a[1]) : fz_modpow(a, 3);
    for (size_t i = 0; i < sizeof kc_tab / sizeof *kc_tab; i++) if (!strcmp(kc_tab[i].n, f)) {
        const KcFn *t = &kc_tab[i]; if (n < t->lo || n > t->hi) kc_fail("%s got %d argument%s. Next: write it as %s", f, n, n == 1 ? "" : "s", t->sig);
        for (int k = 0; k < n; k++) if (a[k]->t == KT_SYM && a[k]->y->t != NK_NUM && !kc_in("|dot|cross|hadamard|det|inv|transpose|trace|polyval|kron|full|len|concat|reverse|cumsum|fv|pv|pmt|npv|", f)) { KcS s = {0}; kn_print(&s, a[k]->y, 0); kc_fail("%s needs numbers and its argument %d still has a free variable: %.60s. Next: give it a value first", f, k + 1, s.p); }
        return t->f(a, n);
    }
    kc_unknown(f, 1);
}
static KcV *kc_eval(const KcN *n, KcB *env) {
    kc_tick(); KcV *r;
    if (++kc.depth > KC_DEPTH) kc_fail("the calculation is nested too deeply (a function that calls itself without stopping?). Next: add a stopping condition with if(...), or use sum/prod/table");
    switch (n->t) {
        case NK_NUM: r = n->v; break;
        case NK_SYM: r = kc_ident(n, env); break;
        case NK_ADD: r = kc_eval(n->a[0], env); for (int i = 1; i < n->n; i++) r = kv_add(r, kc_eval(n->a[i], env)); break;
        case NK_MUL: r = kc_eval(n->a[0], env); for (int i = 1; i < n->n; i++) r = kv_mul(r, kc_eval(n->a[i], env)); break;
        case NK_SUB: r = kv_sub(kc_eval(n->a[0], env), kc_eval(n->a[1], env)); break;
        case NK_DIV: r = kv_div(kc_eval(n->a[0], env), kc_eval(n->a[1], env)); break;
        case NK_MOD: r = kv_op('%', kc_eval(n->a[0], env), kc_eval(n->a[1], env)); break;
        case NK_IDIV: r = kv_op('\\', kc_eval(n->a[0], env), kc_eval(n->a[1], env)); break;
        case NK_NEG: r = kv_neg(kc_eval(n->a[0], env)); break;
        case NK_PCT: r = kv_div(kc_eval(n->a[0], env), kv_i(100)); break;
        case NK_POW: r = kv_pow(kc_eval(n->a[0], env), kc_eval(n->a[1], env)); break;
        case NK_NOT: r = kv_bool(!kc_truth(kc_eval(n->a[0], env))); break;
        case NK_AND: r = kv_bool(kc_truth(kc_eval(n->a[0], env)) && kc_truth(kc_eval(n->a[1], env))); break;
        case NK_OR: r = kv_bool(kc_truth(kc_eval(n->a[0], env)) || kc_truth(kc_eval(n->a[1], env))); break;
        case NK_CMP: { KcV *a = kc_eval(n->a[0], env), *b = kc_eval(n->a[1], env); const char *s = n->s; if (s[0] == '=' || s[0] == '!') { r = kv_bool(kv_eq(a, b) == (s[0] == '=')); break; } if (a->t == KT_CPX || b->t == KT_CPX) kc_fail("complex numbers have no order. Next: compare abs(z)"); const int c = kv_cmp(a, b); r = kv_bool(s[0] == '<' ? s[1] ? c <= 0 : c < 0 : s[1] ? c >= 0 : c > 0); break; }
        case NK_LIST: r = kv_list(n->n); for (int i = 0; i < n->n; i++) r->l.v[i] = kc_eval(n->a[i], env); break;
        case NK_IDX: {
            KcV *a = kc_eval(n->a[0], env), *ix = kc_eval(n->a[1], env); if (a->t == KT_SPARSE) a = ks_dense(a->sp); if (a->t != KT_LIST) kc_fail("only a list can be indexed, not %s. Next: check the name", kv_tn[a->t]);
            if (!a->l.n) kc_fail("the list is empty. Next: check it"); int64_t k = kv_int(ix, "the index (it starts at 0; -1 is the last)", -a->l.n, a->l.n - 1); r = a->l.v[k < 0 ? k + a->l.n : k]; break;
        }
        case NK_FIELD: { KcV *a = kc_eval(n->a[0], env); r = NULL; KcS s = {0}; ks_put(&s, ""); if (a->t == KT_LIST && a->l.names) for (int i = 0; i < a->l.n; i++) { if (!strcmp(a->l.names[i], n->s)) r = a->l.v[i]; ks_fmt(&s, "%s%s", i ? ", " : "", a->l.names[i]); } if (!r) kc_fail("there is no field .%s. Next: %s%s", n->s, s.n ? "use one of: " : "this value has no fields; use [index] on a list", s.p); break; }
        case NK_TO: {
            const int t = ku_temp(n->s);
            if (t) {      /* temperatura: escala com zero proprio */
                const KcN *a = n->a[0]; int ng = 0; while (a->t == NK_NEG) { ng ^= 1; a = a->a[0]; }
                if (a->t == NK_MUL && a->n == 2 && a->a[1]->t == NK_SYM && ku_temp(a->a[1]->s) && !kb_find(env, a->a[1]->s)) { KcV *x = kc_eval(a->a[0], env); r = fz_convert((KcV *[]){ng ? kv_neg(x) : x, kv_s(a->a[1]->s), kv_s(n->s)}, 3); break; }
                if (t != 'K') { KcV *x = kc_eval(n->a[0], env); static const signed char kk[8] = {0, 0, 0, 0, 1}; if (x->t != KT_QTY || memcmp(x->u.u, kk, 8)) kc_fail("this is not a temperature. Next: write 25 degC to degF"); r = fz_convert((KcV *[]){x->u.v, kv_s("K"), kv_s(n->s)}, 3); break; }
            }
            KcV *x = kc_eval(n->a[0], env); if (n->a[1]->t == NK_NUM && n->a[1]->v->t == KT_STR) r = ku_show(x, kf_unit(n->s), n->s); else r = ku_show(x, kc_eval(n->a[1], env), n->s); break;
        }
        case NK_CALL: {
            const char *f = n->s; const KcB *b = kb_find(env, f);
            if (b && !b->body) kc_fail("%s is a value, not a function. Next: write %s*(...) for a product", f, f);
            if (b) {
                if (b->np != n->n) kc_fail("%s takes %d argument%s and got %d. Next: call it with the right number", f, b->np, b->np == 1 ? "" : "s", n->n);
                KcB *e = (KcB *)b;      /* escopo da definicao, com ela mesma (recursao); o que veio depois kb_find acha em kc_glob */
                for (int i = 0; i < n->n; i++) e = kb_bind(e, b->par[i], kc_eval(n->a[i], env));
                r = kc_eval(b->body, e); break;
            }
            for (size_t i = 0; i < sizeof kc_alias / sizeof *kc_alias; i++) if (!strcmp(kc_alias[i][0], f)) { if (!strcmp(f, "erfinv")) break; f = kc_alias[i][1]; break; }
            if (!strcmp(f, "if")) { if (n->n != 3) kc_fail("if takes (condition, value if true, value if false). Next: fix the call"); r = kc_eval(n->a[kc_truth(kc_eval(n->a[0], env)) ? 1 : 2], env); break; }
            if (!strcmp(f, "help")) { KcV *w = n->n ? n->a[0]->t == NK_SYM ? kv_s(n->a[0]->s) : kc_eval(n->a[0], env) : NULL; if (w && w->t != KT_STR) kc_fail("help takes a name in quotes. Next: help(\"calculus\")"); r = kc_help(w ? w->s : NULL); break; }
            if (!strcmp(f, "N")) {
                if (n->n < 1 || n->n > 2) kc_fail("N takes (expression, digits). Next: N(pi, 50)");
                const int64_t d = n->n > 1 ? kv_int(kc_eval(n->a[1], env), "the number of digits", 1, KC_MAXDIGITS) : 15; const int old = kc.digits; kc.digits = d < 17 ? 17 : (int)d; const long p = (long)((double)d * 3.3220) + 40; if (kc.prec < p) kc.prec = p;
                KcV *v = kc_eval(n->a[0], env); if (v->t == KT_SYM) v = kn_value(v->y, env); kc.digits = old; if (kv_exact(v) || (v->t == KT_DBL && d < 17)) { if (v->t == KT_DBL || v->t == KT_RAT) v = kv_f(kv_kf(v)); } if (v->t == KT_BIG) { KcV *w = kv_f(v->f); w->dg = (int)d; v = w; } else if (v->t == KT_DBL) kc_note("this function is computed in double precision: about 15 digits are right"); r = v; break;
            }
            int lz = 0; for (size_t i = 0; i < sizeof kc_lz / sizeof *kc_lz && !lz; i++) if (!strcmp(kc_lz[i].n, f) && !(n->n == 1 && (kc_lz[i].f == kq_sum)) && !(kc_lz[i].f == kq_sum && n->n != 4)) {
                if (n->n < kc_lz[i].lo || n->n > kc_lz[i].hi) kc_fail("%s got %d argument%s. Next: write it as %s", f, n->n, n->n == 1 ? "" : "s", kc_lz[i].sig);
                KcN c = *n; c.s = f; r = kc_lz[i].f(&c, env); lz = 1;
            }
            if (lz) break;
            KcV **a = (KcV **)kc_alloc((size_t)(n->n + 1) * sizeof *a); int k = n->n;
            if (k == 2 && !strcmp(f, "norm") && kc_isinf(n->a[1])) { a[0] = kc_eval(n->a[0], env); a[1] = kv_s("inf"); r = fz_norm(a, 2); break; }
            for (int i = 0; i < k; i++) a[i] = kc_eval(n->a[i], env);
            r = kc_callv(f, a, k); break;
        }
        default: kc_fail("internal: node %d", n->t);
    }
    kc.depth--; return r;
}

/* ---- instrucoes ---- */
static KcN *kc_stmt(KcL *L, const char **name, const char ***par, int *np) {      /* nome = expr | f(a, b) = expr | expr */
    *name = NULL; *np = -1; kp_ws(L); const char *s = L->p;
    if (isalpha((unsigned char)*s) || *s == '_') {
        KcL T = *L; char *id = kp_ident(&T); const char **pv = NULL; int k = -1, ok = 1;
        while (*T.p == ' ') T.p++;
        if (*T.p == '(') {
            T.p++; k = 0; pv = (const char **)kc_alloc(16 * sizeof *pv);
            for (;;) { while (*T.p == ' ') T.p++; if (!(isalpha((unsigned char)*T.p) || *T.p == '_') || k == 16) { ok = 0; break; } pv[k++] = kp_ident(&T); while (*T.p == ' ') T.p++; if (*T.p == ',') { T.p++; continue; } if (*T.p == ')') { T.p++; break; } ok = 0; break; }
            while (ok && *T.p == ' ') T.p++;
        }
        if (ok && *T.p == '=' && T.p[1] != '=') {
            if (kp_reserved(id, strlen(id)) || !strcmp(id, "pi") || !strcmp(id, "N") || (k < 0 && (!strcmp(id, "e") ))) kc_fail("%s cannot be given another value. Next: use another name", id);
            if (k >= 0) for (int i = 0; kc_fname(i); i++) if (!strcmp(kc_fname(i), id)) kc_fail("%s is already a function. Next: use another name for yours", id);
            L->p = T.p + 1; *name = id; *par = pv; *np = k;
        }
    }
    KcN *e = kp_expr(L); kp_ws(L); const char c = *L->p;
    if (c == '=' && L->p[1] != '=') kp_err(L, "an equation is not a calculation", "to find the unknown use solve(2*x + 3 = 7, x); to compare use ==");
    if (c == ',') kp_err(L, "a comma outside a list or a call", "write numbers without thousands separators and with a decimal point (1234.5), and separate calculations with ;");
    if (c && c != ';' && c != '\n') kp_err(L, c == ')' ? "an extra )" : c == ']' ? "an extra ]" : "something was not understood", "remove it or put an operator before it");
    return e;
}
static int kc_run(const char *src, int digits, int ms, char *out, size_t cap) {      /* 1 ok, 0 erro (out comeca com "error: ") */
    static __thread KcS res; memset(&kc.ar, 0, sizeof kc.ar); res = (KcS){0}; static __thread int stmts, shown; stmts = shown = 0;
    kc.err[0] = kc.note[0] = 0; kc.ms = ms > 0 ? ms > KC_MS_MAX ? KC_MS_MAX : ms : KC_MS_DEF; kc.t_end = kc_now() + kc.ms; kc.tick = 0; kc.depth = 0; kc.digits = digits > 0 ? digits < 3 ? 3 : digits : 0; kc.prec = kc.digits ? (long)(kc.digits * 3.3220) + 40 : 120; kc_seed(1);
    int ok = 1;
    if (!setjmp(kc.jb)) {
        if (digits > KC_MAXDIGITS) kc_fail("digits goes up to %d. Next: ask for fewer digits", KC_MAXDIGITS);
        KcL L; L.p = L.beg = kp_ascii(src); L.depth = 0; L.impl = 0; KcB *env = kc_glob = NULL; int total = 0;
        { const char *q = L.p; int d = 0; char qt = 0; for (int c = 0; *q; q++) { if (qt) { if (*q == qt) qt = 0; continue; } if (*q == '"') qt = *q; else if (strchr("([", *q)) d++; else if (strchr(")]", *q)) d--; else if (*q == '#') { while (q[1] && q[1] != '\n') q++; continue; } if ((*q == ';' || *q == '\n') && d <= 0) c = 0; else if (!isspace((unsigned char)*q) && !c) { c = 1; total++; } } }
        if (!total) kc_fail("the expression is empty. Next: pass a calculation, e.g. 2^64 - 1; help() lists the functions");
        for (;;) {
            while (*L.p && (isspace((unsigned char)*L.p) || *L.p == ';' || *L.p == '#')) { if (*L.p == '#') while (*L.p && *L.p != '\n') L.p++; else L.p++; }
            if (!*L.p) break;
            const char *s = L.p, *name; const char **par = NULL; int np; kc.depth = 0; KcN *n = kc_stmt(&L, &name, &par, &np); const char *e = L.p; while (e > s && isspace((unsigned char)e[-1])) e--;
            stmts++;
            if (name && np >= 0) { KcB *b = kb_bind(env, name, NULL); b->par = par; b->np = np; b->body = n; env = kc_glob = b; continue; }
            KcV *v = kc_eval(n, env);
            if (name) env = kc_glob = kb_bind(env, name, v);
            KcS t = {0}; kv_text(&t, v, 1);
            if (v->t == KT_SYM) { const char *fv[2]; int k = 0; kn_syms(v->y, fv, &k, 2); if (!k) { const KcFx *f = kf_make(v->y, NULL, 0, env); const double x = kf_run(f, NULL); if (kc_fin(x)) ks_fmt(&t, " (approx %s)", kc_dtext(x)); } }
            if (total > 1) { if (name) ks_fmt(&res, "%s = ", name); else { ks_add(&res, s, (size_t)(e - s) > 100 ? 100 : (size_t)(e - s)); ks_put(&res, (size_t)(e - s) > 100 ? "... = " : " = "); } }
            ks_put(&res, t.p); ks_put(&res, "\n"); shown++;
        }
        if (!shown) ks_put(&res, "ok (defined; now write an expression that uses it)\n");
    } else ok = 0;
    size_t o = 0;
    if (!ok) { o = (size_t)snprintf(out, cap, "error: %s", kc.err); if (res.n && o + 40 < cap) snprintf(out + o, cap - o, "\nbefore the error:\n%.*s", (int)(res.n > 4000 ? 4000 : res.n - 1), res.p); }
    else {
        size_t n = res.n && res.p[res.n - 1] == '\n' ? res.n - 1 : res.n; const size_t nt = strlen(kc.note), room = cap > nt + 80 ? cap - nt - 80 : 0; const int cut = n > room; if (cut) n = room;
        memcpy(out, res.p, n); o = n; out[o] = 0; if (cut) o += (size_t)snprintf(out + o, cap - o, "\n(result cut: ask for a smaller part)");
        if (nt) snprintf(out + o, cap - o, "\nnote: %s", kc.note);
    }
    KcMark z = {0}; kc_release(z); return ok;
}
#undef KM
#undef U_
#undef L1
#undef KF_FN
#undef KF_DIST
#pragma GCC diagnostic pop
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
