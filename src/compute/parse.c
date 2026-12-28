/* ---------- compute: leitura da expressao ----------
 * Descida recursiva. Precedencia, da mais fraca: or, and, not, comparacao, to (conversao), + -, * / % //, sinal, produto
 * sem sinal (2x, 5 km), potencia (associa a direita), sufixos (! % [i] .campo). O que tem duas leituras (1/2x, 200 + 15%)
 * e recusado com as duas formas escritas, em vez de escolher uma calado. */
enum { NK_NUM, NK_SYM, NK_ADD, NK_SUB, NK_MUL, NK_DIV, NK_NEG, NK_POW, NK_CALL, NK_LIST, NK_IDX, NK_FIELD, NK_CMP, NK_AND, NK_OR, NK_NOT, NK_MOD, NK_IDIV, NK_TO, NK_PCT };
struct KcN { int t, n; KcV *v; const char *s; KcN **a; };
typedef struct { const char *p, *beg; int depth, impl; } KcL;      /* impl: o ultimo fator usou produto sem sinal */

static KcN *kn_new(int t, int n) { KcN *k = (KcN *)kc_zero(sizeof *k); k->t = t; k->n = n; if (n) k->a = (KcN **)kc_zero((size_t)n * sizeof(KcN *)); return k; }
static KcN *kn_num(KcV *v) { KcN *k = kn_new(NK_NUM, 0); k->v = v; return k; }
static KcN *kn_i(int64_t i) { return kn_num(kv_i(i)); }
static KcN *kn_symb(const char *s) { KcN *k = kn_new(NK_SYM, 0); k->s = s; return k; }
static KcN *kn_1(int t, KcN *a) { KcN *k = kn_new(t, 1); k->a[0] = a; return k; }
static KcN *kn_2(int t, KcN *a, KcN *b) { KcN *k = kn_new(t, 2); k->a[0] = a; k->a[1] = b; return k; }
static KcN *kn_call(const char *f, KcN *a) { KcN *k = kn_1(NK_CALL, a); k->s = f; return k; }

static int ku_known(const char *s);      /* units.c: e nome de unidade? */
static KcN *kp_expr(KcL *L);
__attribute__((noreturn)) static void kp_err(KcL *L, const char *msg, const char *next) {
    const char *e = L->p; int k = 0; while (e[k] && e[k] != '\n' && k < 24) k++;
    if (*e && *e != '\n') kc_fail("%s at \"%.*s\" (character %d). Next: %s", msg, k, e, (int)(L->p - L->beg) + 1, next);
    kc_fail("%s at the end of the expression. Next: %s", msg, next);
}
static void kp_ws(KcL *L) {      /* dentro de parenteses a quebra de linha e espaco */
    for (;;) {
        if (*L->p == ' ' || *L->p == '\t' || *L->p == '\r' || (*L->p == '\n' && L->depth)) L->p++;
        else if (*L->p == '#') while (*L->p && *L->p != '\n') L->p++;
        else return;
    }
}
static int kp_idc(int c) { return isalnum((unsigned char)c) || c == '_'; }
static int kp_word(KcL *L, const char *w) {      /* a proxima palavra e w? */
    kp_ws(L); const size_t n = strlen(w); return !strncmp(L->p, w, n) && !kp_idc(L->p[n]);
}
static int kp_is(KcL *L, const char *t) { kp_ws(L); return !strncmp(L->p, t, strlen(t)); }
static int kp_eat(KcL *L, const char *t) { if (!kp_is(L, t)) return 0; L->p += strlen(t); return 1; }
static int kp_reserved(const char *s, size_t n) {
    static const char *const w[] = {"to", "mod", "and", "or", "not", "of", "xor", NULL};
    for (int i = 0; w[i]; i++) if (strlen(w[i]) == n && !strncmp(w[i], s, n)) return 1;
    return 0;
}
static char *kp_ident(KcL *L) { const char *s = L->p; while (kp_idc(*L->p)) L->p++; return kc_strn(s, (size_t)(L->p - s)); }
static KcN *kp_number(KcL *L) {
    const char *s = L->p;
    if (*s == '0' && strchr("xXbBoO", s[1]) && s[1] && isalnum((unsigned char)s[2])) {
        const int base = tolower((unsigned char)s[1]) == 'x' ? 16 : tolower((unsigned char)s[1]) == 'b' ? 2 : 8; L->p += 2; const char *d = L->p;
        while (isxdigit((unsigned char)*L->p) || *L->p == '_') L->p++;
        return kn_num(kv_b(kb_parse(d, (size_t)(L->p - d), base)));
    }
    KcS m = {0}; long e = 0; int dot = 0;
    for (;; L->p++) {
        if (isdigit((unsigned char)*L->p)) { ks_add(&m, L->p, 1); if (dot) e--; }
        else if (*L->p == '_' && isdigit((unsigned char)L->p[1])) continue;
        else if (*L->p == '.' && !dot && !isalpha((unsigned char)L->p[1])) dot = 1;
        else break;
    }
    if (*L->p == '.' && dot) kp_err(L, "a number with two points", "write decimals with one point and no thousands separator, e.g. 1234567.89");
    if ((*L->p == 'e' || *L->p == 'E') && (isdigit((unsigned char)L->p[1]) || ((L->p[1] == '-' || L->p[1] == '+') && isdigit((unsigned char)L->p[2])))) {
        const long x = strtol(L->p + 1, (char **)&L->p, 10); if (labs(x) > 100000) kc_fail("the exponent of %.*s is too large. Next: work with logarithms", (int)(L->p - s > 40 ? 40 : L->p - s), s);
        e += x;
    }
    if (!m.n) kp_err(L, "a number was expected", "fix the number");
    Kb *b = kb_parse(m.p, m.n, 10);
    return kn_num(e >= 0 ? kv_b(e ? kb_mul(b, kb_ten(e)) : b) : kv_q(b, kb_ten(-e)));
}
static KcN *kp_args(KcL *L, KcN *k, const char *close) {      /* ate close; devolve k com os argumentos */
    int cap = 8; k->a = (KcN **)kc_alloc((size_t)cap * sizeof(KcN *)); k->n = 0; L->depth++;
    if (!kp_eat(L, close)) for (;;) {
        if (k->n == cap) { KcN **a = (KcN **)kc_alloc((size_t)cap * 2 * sizeof(KcN *)); memcpy(a, k->a, (size_t)cap * sizeof(KcN *)); k->a = a; cap *= 2; }
        KcN *e = kp_expr(L);
        if (kp_is(L, "=") && L->p[1] != '=') { L->p++; KcN *c = kn_2(NK_CMP, e, kp_expr(L)); c->s = "=="; e = c; }      /* equacao dentro de solve() */
        k->a[k->n++] = e;
        if (kp_eat(L, ",")) { if (kp_eat(L, close)) break; continue; }
        if (kp_eat(L, close)) break;
        kp_err(L, close[0] == ')' ? "missing )" : "missing ]", "close it, or put an operator or a comma between the values");
    }
    if (--L->depth < 0) L->depth = 0;
    return k;
}
static KcN *kp_atom(KcL *L) {
    kp_ws(L); const char c = *L->p;
    if (++kc.depth > KC_DEPTH) kc_fail("the expression is nested too deeply. Next: split it into steps with variables (a = ...; b = ...)");
    KcN *r = NULL;
    if (isdigit((unsigned char)c) || (c == '.' && isdigit((unsigned char)L->p[1]))) r = kp_number(L);
    else if (c == '(') { L->p++; L->depth++; r = kp_expr(L); if (kp_is(L, ",")) kp_err(L, "a comma inside parentheses", "write a list with brackets: [a, b]"); if (!kp_eat(L, ")")) kp_err(L, "missing )", "close the parenthesis"); L->depth--; }
    else if (c == '[') { L->p++; r = kp_args(L, kn_new(NK_LIST, 0), "]"); }
    else if (c == '"' || c == '\'') {
        const char *s = ++L->p; while (*L->p && *L->p != c) L->p++;
        if (!*L->p) kp_err(L, "a text without its closing quote", "close the quote"); r = kn_num(kv_s(kc_strn(s, (size_t)(L->p - s)))); L->p++;
    } else if (isalpha((unsigned char)c) || c == '_') {
        const char *s = L->p; char *id = kp_ident(L);
        if (kp_reserved(id, strlen(id))) { L->p = s; kp_err(L, "a value is missing before this word", "write a value there"); }
        if (*L->p == '(') { L->p++; r = kp_args(L, kn_new(NK_CALL, 0), ")"); r->s = id; }
        else r = kn_symb(id);
    } else if (c == '$' || (unsigned char)c >= 0x80) kp_err(L, "a character that is not part of an expression", "use plain ASCII: + - * / ^ ( ) and names; no currency signs");
    else if (c == ',') kp_err(L, "a comma outside a list or a call", "write numbers without thousands separators and with a decimal point (1234.5)");
    else kp_err(L, "a value was expected", "complete the expression");
    for (;;) {      /* sufixos */
        if (*L->p == '[' && r->t != NK_NUM) { L->p++; KcN *ix = kp_args(L, kn_new(NK_LIST, 0), "]"); for (int i = 0; i < ix->n; i++) r = kn_2(NK_IDX, r, ix->a[i]); continue; }
        if (*L->p == '.' && isalpha((unsigned char)L->p[1]) && r->t != NK_NUM) { L->p++; KcN *f = kn_1(NK_FIELD, r); f->s = kp_ident(L); r = f; continue; }
        if (kp_is(L, "!") && L->p[1] != '=') { L->p++; r = kn_call("factorial", r); continue; }
        if (kp_is(L, "%")) {      /* porcento ou resto? */
            const int sp0 = L->p > L->beg && isspace((unsigned char)L->p[-1]), sp1 = isspace((unsigned char)L->p[1]);
            const char *q = L->p + 1; while (*q == ' ' || *q == '\t') q++;
            const int of = !strncmp(q, "of", 2) && !kp_idc(q[2]), sg = *q == '-' || *q == '+';
            if (of || !*q || strchr("),;]*/^\n<>=!", *q) || (!strncmp(q, "to", 2) && !kp_idc(q[2])) || (sg && !sp0 && sp1)) { L->p++; r = kn_1(NK_PCT, r); continue; }
        }
        break;
    }
    kc.depth--; return r;
}
static KcN *kp_unary(KcL *L);
static KcN *kp_power(KcL *L) {
    KcN *b = kp_atom(L);
    if (kp_is(L, "^") || kp_is(L, "**")) { L->p += *L->p == '^' ? 1 : 2; const int im = L->impl; KcN *e = NULL; kp_ws(L); if (*L->p == '-' || *L->p == '+') { const int ng = *L->p++ == '-'; e = kp_power(L); if (ng) e = kn_1(NK_NEG, e); } else e = kp_power(L); L->impl = im; return kn_2(NK_POW, b, e); }
    return b;
}
static int kn_unitish(const KcN *n) {      /* so unidades: km, m^2 */
    if (n->t == NK_SYM) return ku_known(n->s);
    return n->t == NK_POW && kn_unitish(n->a[0]);
}
static int kn_hasunit(const KcN *n) { if (n->t == NK_MUL || n->t == NK_DIV) { for (int i = 0; i < n->n; i++) if (kn_hasunit(n->a[i])) return 1; return 0; } return kn_unitish(n); }
/* produto sem sinal: numero ou ) seguido de nome ou (; unidade seguida de unidade */
static KcN *kp_juxt(KcL *L) {
    kp_ws(L); const char *s0 = L->p; KcN *r = kp_power(L); L->impl = 0;
    int lit = r->t == NK_NUM && r->v->t != KT_STR, par = L->p > s0 && L->p[-1] == ')' && r->t != NK_CALL, un = kn_unitish(r);
    if (r->t == NK_POW && r->a[0]->t == NK_NUM) lit = 1;
    for (;;) {
        kp_ws(L); const char *q = L->p; const int al = isalpha((unsigned char)*q) || *q == '_';
        size_t n = 0; while (kp_idc(q[n])) n++;
        if (al && kp_reserved(q, n)) break;
        if (al && n == 2 && !strncmp(q, "in", 2)) { const char *t = q + 2; while (*t == ' ') t++; if ((isalpha((unsigned char)*t) && !kp_reserved(t, strcspn(t, " \t\n;)"))) || *t == '(' ) break; }      /* 5 km in miles */
        if ((*q == '"' || *q == '\'' || isdigit((unsigned char)*q)) && !al) kp_err(L, "an operator is missing between two values", "put + - * / ^ or a comma between them (numbers have no spaces inside)");
        if (!(al ? lit || par || (un && ku_known(kc_strn(q, n)) && q[n] != '(') : *q == '(' && (lit || par))) { if (al) kp_err(L, "an operator is missing between two names", "put * + - / between them"); break; }
        KcN *f = kp_power(L); const int fu = kn_unitish(f); r = kn_2(NK_MUL, r, f);
        if (!fu) L->impl = 1; else if (!L->impl) L->impl = 2;
        lit = 0; par = L->p[-1] == ')'; un = fu;
    }
    return r;
}
static KcN *kp_unary(KcL *L) {
    if (++kc.depth > KC_DEPTH) kc_fail("the expression is nested too deeply. Next: split it into steps with variables");
    KcN *r; if (kp_eat(L, "-")) r = kn_1(NK_NEG, kp_unary(L)); else if (kp_eat(L, "+")) r = kp_unary(L); else r = kp_juxt(L);
    kc.depth--; return r;
}
static KcN *kp_mul(KcL *L) {
    KcN *r = kp_unary(L);
    for (;;) {
        kp_ws(L); int t; const char *s = L->p;
        if (*s == '*' && s[1] != '*') { t = NK_MUL; L->p++; }
        else if (s[0] == '/' && s[1] == '/') { t = NK_IDIV; L->p += 2; }
        else if (*s == '/') { t = NK_DIV; L->p++; }
        else if (*s == '%') { t = NK_MOD; L->p++; }
        else if (*s == '@') { t = NK_MUL; L->p++; }
        else if (kp_word(L, "mod")) { t = NK_MOD; L->p += 3; }
        else if (kp_word(L, "of")) { t = NK_MUL; L->p += 2; }
        else return r;
        L->impl = 0; KcN *b = kp_unary(L);
        if (t == NK_DIV && (L->impl == 1 || (L->impl == 2 && !kn_hasunit(r)))) { L->p = s; kp_err(L, "ambiguous division: a/b c can mean (a/b)*c or a/(b*c)", "write the parentheses and the *"); }
        r = kn_2(t, r, b);
    }
}
static KcN *kp_add(KcL *L) {
    KcN *r = kp_mul(L);
    for (;;) {
        kp_ws(L); const char c = *L->p; if (c != '+' && c != '-') return r;
        if (c == '-' && L->p[1] == '>') return r;
        L->p++; KcN *b = kp_mul(L);
        if (b->t == NK_PCT && r->t != NK_PCT) kc_fail("x %c p%% has two readings. Next: write x*(1 %c p/100) for a change of p percent, or x %c p/100 for the plain number", c, c, c);
        r = kn_2(c == '+' ? NK_ADD : NK_SUB, r, b);
    }
}
static KcN *kp_to(KcL *L) {
    KcN *r = kp_add(L);
    for (;;) {
        if (kp_is(L, "->")) L->p += 2; else if (kp_word(L, "to") || kp_word(L, "in")) L->p += 2; else return r;
        kp_ws(L); const char *s = L->p; KcN *u = L->p[0] == '"' ? kp_atom(L) : kp_mul(L); const char *e = L->p; while (e > s && isspace((unsigned char)e[-1])) e--;
        KcN *k = kn_2(NK_TO, r, u); k->s = u->t == NK_NUM && u->v->t == KT_STR ? u->v->s : kc_strn(s, (size_t)(e - s)); r = k;
    }
}
static KcN *kp_cmp(KcL *L) {
    static const char *const op[] = {"<=", ">=", "==", "!=", "<", ">", NULL};
    KcN *r = kp_to(L), *all = NULL;
    for (;;) {
        int i = 0; while (op[i] && !kp_is(L, op[i])) i++;
        if (!op[i]) return all ? all : r;
        L->p += strlen(op[i]); KcN *b = kp_to(L), *c = kn_2(NK_CMP, r, b); c->s = op[i]; all = all ? kn_2(NK_AND, all, c) : c; r = b;      /* 1 < x < 3 */
    }
}
static KcN *kp_not(KcL *L) { if (kp_word(L, "not")) { L->p += 3; return kn_1(NK_NOT, kp_not(L)); } return kp_cmp(L); }
static KcN *kp_and(KcL *L) { KcN *r = kp_not(L); while (kp_word(L, "and")) { L->p += 3; r = kn_2(NK_AND, r, kp_not(L)); } return r; }
static KcN *kp_expr(KcL *L) {
    if (++kc.depth > KC_DEPTH) kc_fail("the expression is nested too deeply. Next: split it into steps with variables");
    KcN *r = kp_and(L); while (kp_word(L, "or")) { L->p += 2; r = kn_2(NK_OR, r, kp_and(L)); }
    kc.depth--; return r;
}
/* sinais tipograficos comuns -> ASCII */
static char *kp_ascii(const char *s) {
    static const char *const m[][2] = {{"\xc3\x97", "*"}, {"\xc2\xb7", "*"}, {"\xe2\x8b\x85", "*"}, {"\xc3\xb7", "/"}, {"\xe2\x88\x92", "-"}, {"\xe2\x80\x93", "-"}, {"\xcf\x80", "pi"},
        {"\xc2\xb2", "^2"}, {"\xc2\xb3", "^3"}, {"\xe2\x88\x9a", "sqrt"}, {"\xe2\x89\xa4", "<="}, {"\xe2\x89\xa5", ">="}, {"\xe2\x89\xa0", "!="}, {"\xe2\x88\x9e", "inf"}, {"\xc2\xb0", " deg "}, {"\xc2\xb5", "u"}, {"\xce\xbc", "u"}, {"\xc2\xa0", " "}, {"\xe2\x80\x9c", "\""}, {"\xe2\x80\x9d", "\""}};
    KcS o = {0}; ks_put(&o, "");
    while (*s) {
        size_t i = 0; if ((unsigned char)*s >= 0x80) for (; i < sizeof m / sizeof *m; i++) if (!strncmp(s, m[i][0], strlen(m[i][0]))) { ks_put(&o, m[i][1]); s += strlen(m[i][0]); break; }
        if ((unsigned char)*s < 0x80 && i == 0) ks_add(&o, s++, 1); else if (i == sizeof m / sizeof *m) ks_add(&o, s++, 1);
    }
    return o.p;
}
