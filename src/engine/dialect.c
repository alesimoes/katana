/* ---------- dialeto do modelo: o unico lugar que conhece o formato de conversa e de chamada ----------
 * O template de conversa gravado no GGUF (tokenizer.chat_template) e interpretado aqui, com o subconjunto da
 * linguagem de templates que os modelos usam: texto, {{ }}, {% %}, {# #}, controle de espaco (- e as regras
 * trim_blocks/lstrip_blocks do ambiente padrao dos templates de conversa), if/elif/else, for (com loop.*, dois
 * alvos), set (simples, de atributo e em bloco), macro com parametros padrao e argumentos por nome, namespace,
 * filtros e testes comuns, metodos de texto e de dicionario. A conversa entra como JSON (mensagens e
 * ferramentas no formato de chat comum) e sai como o texto exato que o modelo viu no treino.
 * Em cima disso ficam as pecas derivadas (dl_*): marcas de turno, bloco de ferramentas, sintaxe da chamada e
 * do resultado, achadas renderizando conversas de sonda com o proprio template. */

#include <setjmp.h>

typedef struct DlV DlV;
typedef struct DlN DlN;
enum { DV_UNDEF, DV_NONE, DV_BOOL, DV_INT, DV_FLT, DV_STR, DV_LIST, DV_DICT, DV_MACRO, DV_FN };
struct DlV {
    int t, n, cap, ns;          /* n: bytes do texto ou itens; ns: dicionario mutavel (namespace) */
    long long i; double f;
    char *s;                     /* texto (DV_STR) ou nome do metodo (DV_FN) */
    DlV **a; char **k;           /* itens (lista) ou valores e chaves (dicionario) */
    DlN *mac; DlV *self;         /* macro; objeto do metodo */
};

/* ---- arena: tudo de uma renderizacao sai daqui e volta de uma vez ---- */
typedef struct DlBlk { struct DlBlk *next; size_t used, cap; char d[]; } DlBlk;
typedef struct { DlBlk *b; } DlArena;
static void *dl_alloc(DlArena *ar, size_t n) {
    n = (n + 15) & ~(size_t)15;
    if (!ar->b || ar->b->used + n > ar->b->cap) {
        size_t cap = n > 65536 ? n : 65536;
        DlBlk *b = malloc(sizeof *b + cap);
        if (!b) { fprintf(stderr, "dialect: sem memoria\n"); exit(1); }
        b->next = ar->b; b->used = 0; b->cap = cap; ar->b = b;
    }
    void *p = ar->b->d + ar->b->used; ar->b->used += n;
    memset(p, 0, n);
    return p;
}
static void dl_arena_free(DlArena *ar) { while (ar->b) { DlBlk *n = ar->b->next; free(ar->b); ar->b = n; } }

/* ---- texto que cresce ---- */
typedef struct { char *p; size_t n, cap; } DlS;
static void dls_add(DlS *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) { size_t c = b->cap ? b->cap : 256; while (c < b->n + n + 1) c *= 2; b->p = realloc(b->p, c); b->cap = c; }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void dls_str(DlS *b, const char *s) { dls_add(b, s, strlen(s)); }
static void dls_ch(DlS *b, char c) { dls_add(b, &c, 1); }

/* ---- estado do interpretador ---- */
typedef struct DlFrame { struct DlFrame *up; int n, cap; char **k; DlV **v; } DlFrame;
typedef struct {
    DlArena ar;
    DlFrame *root;
    char err[256];
    int brk;                     /* 1 = break, 2 = continue */
} DlCtx;

static DlV g_dl_undef = {DV_UNDEF}, g_dl_none = {DV_NONE};
static DlV *dv_new(DlCtx *c, int t) { DlV *v = dl_alloc(&c->ar, sizeof *v); v->t = t; return v; }
static DlV *dv_strn(DlCtx *c, const char *s, size_t n) { DlV *v = dv_new(c, DV_STR); v->s = dl_alloc(&c->ar, n + 1); memcpy(v->s, s, n); v->n = (int)n; return v; }
static DlV *dv_str(DlCtx *c, const char *s) { return dv_strn(c, s, strlen(s)); }
static DlV *dv_int(DlCtx *c, long long i) { DlV *v = dv_new(c, DV_INT); v->i = i; return v; }
static DlV *dv_bool(DlCtx *c, int b) { DlV *v = dv_new(c, DV_BOOL); v->i = b != 0; return v; }
static void dv_push(DlCtx *c, DlV *l, DlV *x) {
    if (l->n == l->cap) { int nc = l->cap ? l->cap * 2 : 8; DlV **na = dl_alloc(&c->ar, nc * sizeof *na); if (l->n) memcpy(na, l->a, l->n * sizeof *na); l->a = na; l->cap = nc; }
    l->a[l->n++] = x;
}
static DlV *dv_get(const DlV *d, const char *k) {
    if (d->t != DV_DICT) return NULL;
    for (int i = 0; i < d->n; i++) if (strcmp(d->k[i], k) == 0) return d->a[i];
    return NULL;
}
static void dv_put(DlCtx *c, DlV *d, const char *k, DlV *x) {
    for (int i = 0; i < d->n; i++) if (strcmp(d->k[i], k) == 0) { d->a[i] = x; return; }
    if (d->n == d->cap) {
        int nc = d->cap ? d->cap * 2 : 8;
        DlV **na = dl_alloc(&c->ar, nc * sizeof *na); char **nk = dl_alloc(&c->ar, nc * sizeof *nk);
        if (d->n) { memcpy(na, d->a, d->n * sizeof *na); memcpy(nk, d->k, d->n * sizeof *nk); }
        d->a = na; d->k = nk; d->cap = nc;
    }
    size_t kl = strlen(k); char *kk = dl_alloc(&c->ar, kl + 1); memcpy(kk, k, kl);
    d->k[d->n] = kk; d->a[d->n++] = x;
}

/* ---- JSON -> valor ---- */
static const char *dj_ws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; return p; }
static void dj_utf8(DlS *o, unsigned cp) {
    char b[4]; int n;
    if (cp < 0x80) { b[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { b[0] = (char)(0xC0 | cp >> 6); b[1] = (char)(0x80 | (cp & 63)); n = 2; }
    else if (cp < 0x10000) { b[0] = (char)(0xE0 | cp >> 12); b[1] = (char)(0x80 | ((cp >> 6) & 63)); b[2] = (char)(0x80 | (cp & 63)); n = 3; }
    else { b[0] = (char)(0xF0 | cp >> 18); b[1] = (char)(0x80 | ((cp >> 12) & 63)); b[2] = (char)(0x80 | ((cp >> 6) & 63)); b[3] = (char)(0x80 | (cp & 63)); n = 4; }
    dls_add(o, b, n);
}
static const char *dj_str(DlCtx *c, const char *p, DlV **out) {
    DlS o = {0}; p++;
    while (*p && *p != '"') {
        if (*p == '\\') {
            p++;
            switch (*p) {
            case 'n': dls_ch(&o, '\n'); break; case 't': dls_ch(&o, '\t'); break; case 'r': dls_ch(&o, '\r'); break;
            case 'b': dls_ch(&o, '\b'); break; case 'f': dls_ch(&o, '\f'); break;
            case 'u': {
                unsigned cp = (unsigned)strtoul((char[5]){p[1], p[2], p[3], p[4], 0}, NULL, 16); p += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && p[1] == '\\' && p[2] == 'u') {
                    unsigned lo = (unsigned)strtoul((char[5]){p[3], p[4], p[5], p[6], 0}, NULL, 16);
                    if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
                }
                dj_utf8(&o, cp); break;
            }
            case 0: p--; break;
            default: dls_ch(&o, *p);
            }
            p++;
        } else dls_ch(&o, *p++);
    }
    *out = dv_strn(c, o.p ? o.p : "", o.n); free(o.p);
    return *p ? p + 1 : p;
}
static const char *dj_val(DlCtx *c, const char *p, DlV **out) {
    p = dj_ws(p);
    if (*p == '"') return dj_str(c, p, out);
    if (*p == '{') {
        DlV *d = dv_new(c, DV_DICT); p = dj_ws(p + 1);
        while (*p && *p != '}') {
            DlV *k, *v; p = dj_str(c, dj_ws(p), &k); p = dj_ws(p); if (*p == ':') p++;
            p = dj_val(c, p, &v); dv_put(c, d, k->s, v);
            p = dj_ws(p); if (*p == ',') p = dj_ws(p + 1);
        }
        *out = d; return *p ? p + 1 : p;
    }
    if (*p == '[') {
        DlV *l = dv_new(c, DV_LIST); p = dj_ws(p + 1);
        while (*p && *p != ']') { DlV *v; p = dj_val(c, p, &v); dv_push(c, l, v); p = dj_ws(p); if (*p == ',') p = dj_ws(p + 1); }
        *out = l; return *p ? p + 1 : p;
    }
    if (!strncmp(p, "true", 4)) { *out = dv_bool(c, 1); return p + 4; }
    if (!strncmp(p, "false", 5)) { *out = dv_bool(c, 0); return p + 5; }
    if (!strncmp(p, "null", 4)) { *out = &g_dl_none; return p + 4; }
    const char *q = p; int flt = 0;
    if (*q == '-') q++;
    while (isdigit((unsigned char)*q) || *q == '.' || *q == 'e' || *q == 'E' || *q == '+' || *q == '-') { if (!isdigit((unsigned char)*q)) flt = 1; q++; }
    if (q == p) { *out = &g_dl_none; return *p ? p + 1 : p; }
    if (flt) { DlV *v = dv_new(c, DV_FLT); v->f = strtod(p, NULL); *out = v; }
    else *out = dv_int(c, strtoll(p, NULL, 10));
    return q;
}

/* ---- valor -> texto ---- */
static void dv_float_repr(DlS *o, double f) {
    char b[64];
    if (f != f) { dls_str(o, "NaN"); return; }
    if (f == 1.0 / 0.0) { dls_str(o, "Infinity"); return; }
    if (f == -1.0 / 0.0) { dls_str(o, "-Infinity"); return; }
    for (int pr = 1; pr <= 17; pr++) { snprintf(b, sizeof b, "%.*g", pr, f); if (strtod(b, NULL) == f) break; }
    /* forma do repr: expoente com dois digitos e sinal; inteiro ganha ".0" */
    char *e = strchr(b, 'e');
    if (e) {
        int ex = atoi(e + 1);
        if (ex >= -4 && ex < 16) { snprintf(b, sizeof b, "%.*f", ex < 0 ? -ex + 16 : 1, f); /* raro: refaz sem expoente */
            for (int pr = 0; pr <= 20; pr++) { snprintf(b, sizeof b, "%.*f", pr, f); if (strtod(b, NULL) == f) break; } }
        else { char m[40]; snprintf(m, sizeof m, "%.*s", (int)(e - b), b); snprintf(b, sizeof b, "%se%c%02d", m, ex < 0 ? '-' : '+', ex < 0 ? -ex : ex); }
    }
    if (!strchr(b, '.') && !strchr(b, 'e') && !strchr(b, 'n') && !strchr(b, 'N')) strcat(b, ".0");
    dls_str(o, b);
}
static void dv_json(DlS *o, const DlV *v, int ascii, int sortk);
static void dv_json_str(DlS *o, const char *s, int n, int ascii) {
    dls_ch(o, '"');
    for (int i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '"') dls_str(o, "\\\""); else if (ch == '\\') dls_str(o, "\\\\");
        else if (ch == '\n') dls_str(o, "\\n"); else if (ch == '\r') dls_str(o, "\\r"); else if (ch == '\t') dls_str(o, "\\t");
        else if (ch == '\b') dls_str(o, "\\b"); else if (ch == '\f') dls_str(o, "\\f");
        else if (ch < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", ch); dls_str(o, b); }
        else if (ch >= 0x80 && ascii) {
            unsigned cp = 0; int k = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : 1;
            cp = ch & (k == 3 ? 7 : k == 2 ? 15 : 31);
            for (int j = 0; j < k && i + 1 < n; j++) cp = cp << 6 | ((unsigned char)s[++i] & 63);
            char b[16];
            if (cp >= 0x10000) { cp -= 0x10000; snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 1023)); }
            else snprintf(b, sizeof b, "\\u%04x", cp);
            dls_str(o, b);
        } else dls_ch(o, (char)ch);
    }
    dls_ch(o, '"');
}
static int dl_ci_cmp(const char *a, const char *b) {
    for (;; a++, b++) { int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b); if (x != y || !x) return x - y; }
}
static void dv_json(DlS *o, const DlV *v, int ascii, int sortk) {
    char b[32];
    switch (v->t) {
    case DV_NONE: case DV_UNDEF: dls_str(o, "null"); break;
    case DV_BOOL: dls_str(o, v->i ? "true" : "false"); break;
    case DV_INT: snprintf(b, sizeof b, "%lld", v->i); dls_str(o, b); break;
    case DV_FLT: dv_float_repr(o, v->f); break;
    case DV_STR: dv_json_str(o, v->s, v->n, ascii); break;
    case DV_LIST:
        dls_ch(o, '[');
        for (int i = 0; i < v->n; i++) { if (i) dls_str(o, ", "); dv_json(o, v->a[i], ascii, sortk); }
        dls_ch(o, ']'); break;
    case DV_DICT: {
        int idx[v->n ? v->n : 1];
        for (int i = 0; i < v->n; i++) idx[i] = i;
        if (sortk) for (int i = 1; i < v->n; i++) for (int j = i; j > 0 && strcmp(v->k[idx[j - 1]], v->k[idx[j]]) > 0; j--) { int t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
        dls_ch(o, '{');
        for (int i = 0; i < v->n; i++) {
            if (i) dls_str(o, ", ");
            dv_json_str(o, v->k[idx[i]], (int)strlen(v->k[idx[i]]), ascii); dls_str(o, ": "); dv_json(o, v->a[idx[i]], ascii, sortk);
        }
        dls_ch(o, '}'); break;
    }
    default: dls_str(o, "null");
    }
}
/* repr do Python (texto de lista ou dicionario impresso direto) */
static void dv_repr(DlS *o, const DlV *v) {
    if (v->t == DV_STR) {
        const int dq = memchr(v->s, '\'', v->n) && !memchr(v->s, '"', v->n);
        dls_ch(o, dq ? '"' : '\'');
        for (int i = 0; i < v->n; i++) {
            char ch = v->s[i];
            if (ch == '\\') dls_str(o, "\\\\"); else if (ch == '\n') dls_str(o, "\\n"); else if (ch == '\t') dls_str(o, "\\t"); else if (ch == '\r') dls_str(o, "\\r");
            else if (ch == '\'' && !dq) dls_str(o, "\\'"); else dls_ch(o, ch);
        }
        dls_ch(o, dq ? '"' : '\'');
    } else if (v->t == DV_LIST) {
        dls_ch(o, '['); for (int i = 0; i < v->n; i++) { if (i) dls_str(o, ", "); dv_repr(o, v->a[i]); } dls_ch(o, ']');
    } else if (v->t == DV_DICT) {
        dls_ch(o, '{');
        for (int i = 0; i < v->n; i++) { DlV k = {DV_STR}; k.s = v->k[i]; k.n = (int)strlen(v->k[i]); if (i) dls_str(o, ", "); dv_repr(o, &k); dls_str(o, ": "); dv_repr(o, v->a[i]); }
        dls_ch(o, '}');
    } else {
        char b[32];
        switch (v->t) {
        case DV_NONE: dls_str(o, "None"); break;
        case DV_UNDEF: break;
        case DV_BOOL: dls_str(o, v->i ? "True" : "False"); break;
        case DV_INT: snprintf(b, sizeof b, "%lld", v->i); dls_str(o, b); break;
        case DV_FLT: dv_float_repr(o, v->f); break;
        default: break;
        }
    }
}
static void dv_print(DlS *o, const DlV *v) { if (v->t == DV_STR) dls_add(o, v->s, v->n); else dv_repr(o, v); }
static DlV *dv_tostr(DlCtx *c, DlV *v) {
    if (v->t == DV_STR) return v;
    DlS o = {0}; dv_print(&o, v); DlV *r = dv_strn(c, o.p ? o.p : "", o.n); free(o.p); return r;
}
static int dv_true(const DlV *v) {
    switch (v->t) {
    case DV_BOOL: case DV_INT: return v->i != 0;
    case DV_FLT: return v->f != 0;
    case DV_STR: case DV_LIST: case DV_DICT: return v->n > 0;
    case DV_MACRO: case DV_FN: return 1;
    default: return 0;
    }
}
static int dv_eq(const DlV *a, const DlV *b) {
    if ((a->t == DV_INT || a->t == DV_BOOL || a->t == DV_FLT) && (b->t == DV_INT || b->t == DV_BOOL || b->t == DV_FLT)) {
        const double x = a->t == DV_FLT ? a->f : (double)a->i, y = b->t == DV_FLT ? b->f : (double)b->i; return x == y;
    }
    if (a->t != b->t) return (a->t == DV_NONE && b->t == DV_NONE);
    switch (a->t) {
    case DV_NONE: case DV_UNDEF: return 1;
    case DV_STR: return a->n == b->n && memcmp(a->s, b->s, a->n) == 0;
    case DV_LIST: if (a->n != b->n) return 0; for (int i = 0; i < a->n; i++) if (!dv_eq(a->a[i], b->a[i])) return 0; return 1;
    case DV_DICT: if (a->n != b->n) return 0; for (int i = 0; i < a->n; i++) { DlV *y = dv_get(b, a->k[i]); if (!y || !dv_eq(a->a[i], y)) return 0; } return 1;
    default: return a == b;
    }
}
/* texto em pontos de codigo (fatias e tamanho contam caracteres, nao bytes) */
static int dl_cps(const char *s, int n, int *off) {
    int k = 0;
    for (int i = 0; i < n; i++) if (((unsigned char)s[i] & 0xC0) != 0x80) { if (off) off[k] = i; k++; }
    if (off) off[k] = n;
    return k;
}

/* ---- arvore do template ---- */
enum {
    N_TEXT, N_OUT, N_IF, N_FOR, N_SET, N_SETBLK, N_MACRO, N_BREAK, N_CONT, N_SEQ,
    E_LIT, E_NAME, E_ATTR, E_IDX, E_SLICE, E_CALL, E_FILT, E_TEST, E_BIN, E_NOT, E_NEG, E_COND, E_LIST, E_DICT, E_AND, E_OR
};
struct DlN {
    int t, n;                    /* n: filhos */
    DlN **ch;                    /* filhos (sequencia, args, ramos) */
    char *s; int sl;             /* texto, nome, operador */
    char **kw; int nkw;          /* nomes dos argumentos por nome (os ultimos nkw filhos de uma chamada) */
    DlN *a, *b, *c, *d;          /* operandos; for: alvo-iteravel-corpo-senao; if: cond-corpo-senao */
    char *t1, *t2;               /* alvos do for / atributo do set */
    int neg;
    DlV *lit;
};

typedef struct { const char *src; size_t len; size_t p; DlCtx *c; jmp_buf *jb; } DlP;
static DlN *dn_new(DlCtx *c, int t) { DlN *n = dl_alloc(&c->ar, sizeof *n); n->t = t; return n; }
static void dn_add(DlCtx *c, DlN *n, DlN *x) {
    if ((n->n & 7) == 0) { DlN **na = dl_alloc(&c->ar, (n->n + 8) * sizeof *na); if (n->n) memcpy(na, n->ch, n->n * sizeof *na); n->ch = na; }
    n->ch[n->n++] = x;
}
static char *dl_dup(DlCtx *c, const char *s, size_t n) { char *d = dl_alloc(&c->ar, n + 1); memcpy(d, s, n); return d; }
#define DL_FAIL(P, ...) do { snprintf((P)->c->err, sizeof (P)->c->err, __VA_ARGS__); longjmp(*(P)->jb, 1); } while (0)

/* -- lexer de expressoes: opera sobre o texto de uma tag -- */
typedef struct { const char *s, *e; DlP *P; } DlX;
static void dx_ws(DlX *x) { while (x->s < x->e && isspace((unsigned char)*x->s)) x->s++; }
static int dx_is(DlX *x, const char *w) {     /* operador ou pontuacao */
    dx_ws(x); size_t l = strlen(w);
    if ((size_t)(x->e - x->s) >= l && memcmp(x->s, w, l) == 0) { x->s += l; return 1; }
    return 0;
}
static int dx_peek(DlX *x, const char *w) { dx_ws(x); size_t l = strlen(w); return (size_t)(x->e - x->s) >= l && memcmp(x->s, w, l) == 0; }
static int dx_kw(DlX *x, const char *w) {     /* palavra inteira */
    dx_ws(x); size_t l = strlen(w);
    if ((size_t)(x->e - x->s) >= l && memcmp(x->s, w, l) == 0 && (x->s + l == x->e || !(isalnum((unsigned char)x->s[l]) || x->s[l] == '_'))) { x->s += l; return 1; }
    return 0;
}
static int dx_peekkw(DlX *x, const char *w) { const char *s = x->s; int r = dx_kw(x, w); x->s = s; return r; }
static char *dx_name(DlX *x) {
    dx_ws(x); const char *b = x->s;
    while (x->s < x->e && (isalnum((unsigned char)*x->s) || *x->s == '_')) x->s++;
    if (b == x->s) DL_FAIL(x->P, "nome esperado em '%.40s'", b);
    return dl_dup(x->P->c, b, x->s - b);
}
static DlN *dx_expr(DlX *x);
static DlN *dx_unary(DlX *x, int filt);
static DlN *dx_args(DlX *x, DlN *call) {      /* ( ... ) ja aberto: posicionais e depois por nome */
    DlCtx *c = x->P->c; int nkw = 0; char *kws[32];
    while (!dx_is(x, ")")) {
        dx_ws(x);
        const char *s0 = x->s; DlN *v;
        if (isalpha((unsigned char)*x->s) || *x->s == '_') {
            char *nm = dx_name(x);
            if (dx_peek(x, "=") && !dx_peek(x, "==")) { dx_is(x, "="); v = dx_expr(x); if (nkw < 32) kws[nkw++] = nm; dn_add(c, call, v); goto next; }
            x->s = s0;
        }
        if (nkw) DL_FAIL(x->P, "argumento posicional depois de nomeado");
        dn_add(c, call, dx_expr(x));
    next:
        if (!dx_is(x, ",")) { if (!dx_is(x, ")")) DL_FAIL(x->P, "')' esperado"); break; }
    }
    if (nkw) { call->kw = dl_alloc(&c->ar, nkw * sizeof(char *)); memcpy(call->kw, kws, nkw * sizeof(char *)); call->nkw = nkw; }
    return call;
}
static DlN *dx_primary(DlX *x) {
    DlCtx *c = x->P->c; dx_ws(x);
    if (x->s >= x->e) DL_FAIL(x->P, "expressao incompleta");
    char ch = *x->s;
    if (ch == '\'' || ch == '"') {
        DlS o = {0};
    again:
        ch = *x->s; x->s++;
        while (x->s < x->e && *x->s != ch) {
            if (*x->s == '\\' && x->s + 1 < x->e) {
                x->s++;
                switch (*x->s) { case 'n': dls_ch(&o, '\n'); break; case 't': dls_ch(&o, '\t'); break; case 'r': dls_ch(&o, '\r'); break;
                    case '\\': dls_ch(&o, '\\'); break; case '\'': dls_ch(&o, '\''); break; case '"': dls_ch(&o, '"'); break;
                    default: dls_ch(&o, '\\'); dls_ch(&o, *x->s); }
                x->s++;
            } else dls_ch(&o, *x->s++);
        }
        x->s++;
        dx_ws(x); if (x->s < x->e && (*x->s == '\'' || *x->s == '"')) goto again;      /* literais vizinhos se juntam */
        DlN *n = dn_new(c, E_LIT); n->lit = dv_strn(c, o.p ? o.p : "", o.n); free(o.p);
        return n;
    }
    if (isdigit((unsigned char)ch)) {
        const char *b = x->s; int flt = 0;
        while (x->s < x->e && (isdigit((unsigned char)*x->s) || (*x->s == '.' && x->s + 1 < x->e && isdigit((unsigned char)x->s[1])))) { if (*x->s == '.') flt = 1; x->s++; }
        DlN *n = dn_new(c, E_LIT); char tmp[64]; snprintf(tmp, sizeof tmp, "%.*s", (int)(x->s - b), b);
        if (flt) { n->lit = dv_new(c, DV_FLT); n->lit->f = atof(tmp); } else n->lit = dv_int(c, atoll(tmp));
        return n;
    }
    if (ch == '(') {
        x->s++; DlN *e = dx_expr(x);
        if (dx_is(x, ",")) {     /* tupla: vira lista */
            DlN *l = dn_new(c, E_LIST); dn_add(c, l, e);
            while (!dx_is(x, ")")) { dn_add(c, l, dx_expr(x)); dx_is(x, ","); }
            return l;
        }
        if (!dx_is(x, ")")) DL_FAIL(x->P, "')' esperado");
        return e;
    }
    if (ch == '[') {
        x->s++; DlN *l = dn_new(c, E_LIST);
        while (!dx_is(x, "]")) { dn_add(c, l, dx_expr(x)); dx_is(x, ","); }
        return l;
    }
    if (ch == '{') {
        x->s++; DlN *d = dn_new(c, E_DICT);
        while (!dx_is(x, "}")) { dn_add(c, d, dx_expr(x)); if (!dx_is(x, ":")) DL_FAIL(x->P, "':' esperado"); dn_add(c, d, dx_expr(x)); dx_is(x, ","); }
        return d;
    }
    char *nm = dx_name(x);
    DlN *n;
    if (!strcmp(nm, "true") || !strcmp(nm, "True")) { n = dn_new(c, E_LIT); n->lit = dv_bool(c, 1); }
    else if (!strcmp(nm, "false") || !strcmp(nm, "False")) { n = dn_new(c, E_LIT); n->lit = dv_bool(c, 0); }
    else if (!strcmp(nm, "none") || !strcmp(nm, "None")) { n = dn_new(c, E_LIT); n->lit = &g_dl_none; }
    else { n = dn_new(c, E_NAME); n->s = nm; }
    return n;
}
static DlN *dx_postfix(DlX *x, DlN *n) {
    DlCtx *c = x->P->c;
    for (;;) {
        if (dx_is(x, ".")) { DlN *a = dn_new(c, E_ATTR); a->a = n; a->s = dx_name(x); n = a; }
        else if (dx_peek(x, "[")) {
            dx_is(x, "[");
            DlN *lo = NULL, *hi = NULL, *st = NULL; int sl = 0;
            if (!dx_peek(x, ":")) lo = dx_expr(x);
            if (dx_is(x, ":")) {
                sl = 1;
                if (!dx_peek(x, ":") && !dx_peek(x, "]")) hi = dx_expr(x);
                if (dx_is(x, ":") && !dx_peek(x, "]")) st = dx_expr(x);
            }
            if (!dx_is(x, "]")) DL_FAIL(x->P, "']' esperado");
            DlN *a = dn_new(c, sl ? E_SLICE : E_IDX); a->a = n; a->b = lo; a->c = hi; a->d = st; n = a;
        } else if (dx_peek(x, "(")) { dx_is(x, "("); DlN *a = dn_new(c, E_CALL); a->a = n; dx_args(x, a); n = a; }
        else return n;
    }
}
static DlN *dx_filters(DlX *x, DlN *n) {
    DlCtx *c = x->P->c;
    for (;;) {
        if (dx_peek(x, "|") && !dx_peek(x, "||")) {
            dx_is(x, "|"); DlN *f = dn_new(c, E_FILT); f->a = n; f->s = dx_name(x);
            if (dx_is(x, "(")) dx_args(x, f);
            n = f;
        } else if (dx_peekkw(x, "is")) {
            dx_kw(x, "is"); DlN *t = dn_new(c, E_TEST); t->a = n;
            if (dx_kw(x, "not")) t->neg = 1;
            t->s = dx_name(x);
            if (dx_is(x, "(")) dx_args(x, t);
            else {       /* teste com um argumento sem parenteses (sameas x): nao usado; so nome */
            }
            n = t;
        } else return n;
    }
}
static DlN *dx_unary(DlX *x, int filt) {
    DlCtx *c = x->P->c; DlN *n;
    if (dx_is(x, "-")) { n = dn_new(c, E_NEG); n->a = dx_unary(x, 0); }
    else if (dx_is(x, "+")) n = dx_unary(x, 0);
    else n = dx_postfix(x, dx_primary(x));
    return filt ? dx_filters(x, n) : n;
}
static DlN *dx_bin(DlCtx *c, const char *op, DlN *l, DlN *r) { DlN *n = dn_new(c, E_BIN); n->s = (char *)op; n->a = l; n->b = r; return n; }
static DlN *dx_pow(DlX *x) { DlN *l = dx_unary(x, 1); while (dx_is(x, "**")) l = dx_bin(x->P->c, "**", l, dx_unary(x, 1)); return l; }
static DlN *dx_math2(DlX *x) {
    DlN *l = dx_pow(x);
    for (;;) {
        if (dx_is(x, "//")) l = dx_bin(x->P->c, "//", l, dx_pow(x));
        else if (dx_peek(x, "*") && !dx_peek(x, "**")) { dx_is(x, "*"); l = dx_bin(x->P->c, "*", l, dx_pow(x)); }
        else if (dx_is(x, "/")) l = dx_bin(x->P->c, "/", l, dx_pow(x));
        else if (dx_is(x, "%")) l = dx_bin(x->P->c, "%", l, dx_pow(x));
        else return l;
    }
}
static DlN *dx_concat(DlX *x) { DlN *l = dx_math2(x); while (dx_is(x, "~")) l = dx_bin(x->P->c, "~", l, dx_math2(x)); return l; }
static DlN *dx_math1(DlX *x) {
    DlN *l = dx_concat(x);
    for (;;) {
        if (dx_is(x, "+")) l = dx_bin(x->P->c, "+", l, dx_concat(x));
        else if (dx_peek(x, "-") && !dx_peek(x, "-%}")) { dx_is(x, "-"); l = dx_bin(x->P->c, "-", l, dx_concat(x)); }
        else return l;
    }
}
static DlN *dx_compare(DlX *x) {
    DlN *l = dx_math1(x);
    for (;;) {
        const char *op = NULL;
        if (dx_is(x, "==")) op = "=="; else if (dx_is(x, "!=")) op = "!="; else if (dx_is(x, "<=")) op = "<="; else if (dx_is(x, ">=")) op = ">=";
        else if (dx_is(x, "<")) op = "<"; else if (dx_is(x, ">")) op = ">";
        else if (dx_kw(x, "in")) op = "in";
        else { const char *s = x->s; if (dx_kw(x, "not") && dx_kw(x, "in")) op = "notin"; else x->s = s; }
        if (!op) return l;
        l = dx_bin(x->P->c, op, l, dx_math1(x));
    }
}
static DlN *dx_not(DlX *x) { if (dx_kw(x, "not")) { DlN *n = dn_new(x->P->c, E_NOT); n->a = dx_not(x); return n; } return dx_compare(x); }
static DlN *dx_and(DlX *x) { DlN *l = dx_not(x); while (dx_kw(x, "and")) { DlN *n = dn_new(x->P->c, E_AND); n->a = l; n->b = dx_not(x); l = n; } return l; }
static DlN *dx_or(DlX *x) { DlN *l = dx_and(x); while (dx_kw(x, "or")) { DlN *n = dn_new(x->P->c, E_OR); n->a = l; n->b = dx_and(x); l = n; } return l; }
static DlN *dx_expr(DlX *x) {
    DlN *a = dx_or(x);
    if (dx_kw(x, "if")) {
        DlN *n = dn_new(x->P->c, E_COND); n->a = a; n->b = dx_or(x);
        if (dx_kw(x, "else")) n->c = dx_expr(x);
        return n;
    }
    return a;
}

/* -- lexer do template: pedacos de texto e tags, com as regras de espaco -- */
enum { DLT_TEXT, DLT_VAR, DLT_BLK, DLT_END };
typedef struct { int t; const char *s, *e; } DlTok;
typedef struct { DlTok *v; int n, cap, i; } DlToks;
static void dl_tok(DlToks *T, int t, const char *s, const char *e) {
    if (T->n == T->cap) { T->cap = T->cap ? T->cap * 2 : 256; T->v = realloc(T->v, T->cap * sizeof *T->v); }
    T->v[T->n++] = (DlTok){t, s, e};
}
static int dl_lex(const char *src, size_t len, DlToks *T, char *err, size_t ecap) {
    if (len && src[len - 1] == '\n') { len--; if (len && src[len - 1] == '\r') len--; }   /* sem keep_trailing_newline */
    size_t p = 0; int strip_next = 0, trim_nl = 0, line_start = 1;
    while (p <= len) {
        size_t q = p;
        while (q + 1 < len && !(src[q] == '{' && (src[q + 1] == '{' || src[q + 1] == '%' || src[q + 1] == '#'))) q++;
        if (q + 1 >= len) q = len;
        const char *ts = src + p, *te = src + q;
        if (strip_next) { while (ts < te && isspace((unsigned char)*ts)) ts++; }
        else if (trim_nl && ts < te && *ts == '\n') ts++;
        else if (trim_nl && te - ts >= 2 && ts[0] == '\r' && ts[1] == '\n') ts += 2;
        if (q == len) { if (ts < te) dl_tok(T, DLT_TEXT, ts, te); break; }
        const char kind = src[q + 1];
        const char sign = q + 2 < len ? src[q + 2] : 0;
        if (sign == '-') { while (te > ts && isspace((unsigned char)te[-1])) te--; }
        else if (sign != '+' && kind != '{') {      /* lstrip_blocks */
            const char *l = te; while (l > ts && (l[-1] == ' ' || l[-1] == '\t')) l--;
            int nl = 0; for (const char *z = ts; z < l; z++) if (*z == '\n') nl = 1;
            if (l < te && (l == ts ? line_start : nl && l[-1] == '\n')) te = l;
        }
        if (ts < te) dl_tok(T, DLT_TEXT, ts, te);
        size_t b = q + 2 + (sign == '-' || sign == '+');
        const char *close = kind == '{' ? "}}" : kind == '%' ? "%}" : "#}";
        size_t r = b; char inq = 0; int found = 0;
        while (r + 1 < len) {
            if (kind != '#') {
                if (inq) { if (src[r] == '\\') { r += 2; continue; } if (src[r] == inq) inq = 0; r++; continue; }
                if (src[r] == '\'' || src[r] == '"') { inq = src[r++]; continue; }
            }
            if (src[r] == close[0] && src[r + 1] == close[1]) { found = 1; break; }
            r++;
        }
        if (!found) { snprintf(err, ecap, "tag sem fim perto de '%.40s'", src + q); return 0; }
        size_t ce = r; int cm = 0;
        if (ce > b && (src[ce - 1] == '-' || src[ce - 1] == '+')) { cm = src[ce - 1]; ce--; }
        if (kind != '#') dl_tok(T, kind == '{' ? DLT_VAR : DLT_BLK, src + b, src + ce);
        strip_next = cm == '-'; trim_nl = kind != '{' && cm != '+';
        p = r + 2;
        /* lstrip do proximo bloco: a linha comeca se o fim desta tag consumiu uma quebra */
        line_start = 0;
        if (strip_next) { size_t w = p; while (w < len && isspace((unsigned char)src[w])) w++; line_start = w > p && src[w - 1] == '\n'; }
        else if (trim_nl && p < len && src[p] == '\n') line_start = 1;
        if (p > len) break;
    }
    dl_tok(T, DLT_END, src + len, src + len);
    return 1;
}

/* -- parser de comandos -- */
typedef struct { DlToks T; DlCtx *c; jmp_buf *jb; } DlPar;
static int dp_word(const DlTok *t, const char *w) {     /* a tag comeca com a palavra w? */
    const char *s = t->s; while (s < t->e && isspace((unsigned char)*s)) s++;
    size_t l = strlen(w);
    return t->t == DLT_BLK && (size_t)(t->e - s) >= l && memcmp(s, w, l) == 0 && (s + l == t->e || !(isalnum((unsigned char)s[l]) || s[l] == '_'));
}
static DlN *dp_body(DlPar *P, const char *const *stops);
static DlN *dp_parse_expr(DlPar *P, const char *s, const char *e, const char **rest) {
    DlP pp = {s, (size_t)(e - s), 0, P->c, P->jb}; DlX x = {s, e, &pp};
    DlN *n = dx_expr(&x); dx_ws(&x);
    if (rest) *rest = x.s; else if (x.s < x.e) DL_FAIL(&pp, "sobra na expressao: '%.40s'", x.s);
    return n;
}
static DlN *dp_stmt(DlPar *P) {
    DlTok *t = &P->T.v[P->T.i];
    DlCtx *c = P->c;
    DlP pp = {t->s, (size_t)(t->e - t->s), 0, c, P->jb}; DlX x = {t->s, t->e, &pp};
    if (dx_kw(&x, "if")) {
        P->T.i++;
        DlN *n = dn_new(c, N_IF); n->a = dp_parse_expr(P, x.s, x.e, NULL);
        static const char *const st[] = {"elif", "else", "endif", NULL};
        n->b = dp_body(P, st);
        DlN *cur = n;
        for (;;) {
            DlTok *u = &P->T.v[P->T.i];
            if (dp_word(u, "elif")) {
                DlX y = {u->s, u->e, &pp}; dx_kw(&y, "elif"); P->T.i++;
                DlN *m = dn_new(c, N_IF); m->a = dp_parse_expr(P, y.s, y.e, NULL); m->b = dp_body(P, st);
                DlN *seq = dn_new(c, N_SEQ); dn_add(c, seq, m); cur->c = seq; cur = m;
            } else if (dp_word(u, "else")) {
                P->T.i++; static const char *const st2[] = {"endif", NULL}; cur->c = dp_body(P, st2);
            } else if (dp_word(u, "endif")) { P->T.i++; break; }
            else DL_FAIL(&pp, "if sem endif");
        }
        return n;
    }
    if (dx_kw(&x, "for")) {
        P->T.i++;
        DlN *n = dn_new(c, N_FOR); n->t1 = dx_name(&x);
        if (dx_is(&x, ",")) n->t2 = dx_name(&x);
        if (!dx_kw(&x, "in")) DL_FAIL(&pp, "for sem in");
        const char *rest;
        n->a = dp_parse_expr(P, x.s, x.e, &rest);
        DlX y = {rest, x.e, &pp};
        if (dx_kw(&y, "if")) n->d = dp_parse_expr(P, y.s, y.e, NULL);
        else { dx_ws(&y); if (y.s < y.e) DL_FAIL(&pp, "for: sobra '%.30s'", y.s); }
        static const char *const st[] = {"else", "endfor", NULL};
        n->b = dp_body(P, st);
        if (dp_word(&P->T.v[P->T.i], "else")) { P->T.i++; static const char *const st2[] = {"endfor", NULL}; n->c = dp_body(P, st2); }
        if (!dp_word(&P->T.v[P->T.i], "endfor")) DL_FAIL(&pp, "for sem endfor");
        P->T.i++;
        return n;
    }
    if (dx_kw(&x, "set")) {
        P->T.i++;
        char *nm = dx_name(&x); char *attr = NULL;
        if (dx_is(&x, ".")) attr = dx_name(&x);
        dx_ws(&x);
        if (x.s >= x.e) {        /* set em bloco */
            DlN *n = dn_new(c, N_SETBLK); n->t1 = nm;
            static const char *const st[] = {"endset", NULL};
            n->b = dp_body(P, st); P->T.i++;
            return n;
        }
        if (!dx_is(&x, "=")) DL_FAIL(&pp, "set sem '='");
        DlN *n = dn_new(c, N_SET); n->t1 = nm; n->t2 = attr; n->a = dp_parse_expr(P, x.s, x.e, NULL);
        return n;
    }
    if (dx_kw(&x, "macro")) {
        P->T.i++;
        DlN *n = dn_new(c, N_MACRO); n->s = dx_name(&x);
        DlN *ps = dn_new(c, N_SEQ);      /* parametros: E_NAME com padrao em ->a */
        if (!dx_is(&x, "(")) DL_FAIL(&pp, "macro sem '('");
        while (!dx_is(&x, ")")) {
            DlN *p = dn_new(c, E_NAME); p->s = dx_name(&x);
            if (dx_is(&x, "=")) { const char *rest; p->a = dp_parse_expr(P, x.s, x.e, &rest); x.s = rest; }
            dn_add(c, ps, p); dx_is(&x, ",");
        }
        n->a = ps;
        static const char *const st[] = {"endmacro", NULL};
        n->b = dp_body(P, st); P->T.i++;
        return n;
    }
    if (dx_kw(&x, "generation")) {      /* marca de mascara de treino: so o corpo importa */
        P->T.i++;
        dx_ws(&x); if (x.s < x.e) DL_FAIL(&pp, "generation: sobra '%.30s'", x.s);
        static const char *const st[] = {"endgeneration", NULL};
        DlN *n = dp_body(P, st); P->T.i++;
        return n;
    }
    if (dx_kw(&x, "break")) { P->T.i++; return dn_new(c, N_BREAK); }
    if (dx_kw(&x, "continue")) { P->T.i++; return dn_new(c, N_CONT); }
    DL_FAIL(&pp, "comando nao suportado: '%.40s'", t->s);
    return NULL;
}
static DlN *dp_body(DlPar *P, const char *const *stops) {
    DlN *seq = dn_new(P->c, N_SEQ);
    for (;;) {
        DlTok *t = &P->T.v[P->T.i];
        if (t->t == DLT_END) { if (stops) { DlP pp = {0}; pp.c = P->c; pp.jb = P->jb; DL_FAIL(&pp, "fim do template dentro de um bloco (falta %s)", stops[0]); } return seq; }
        if (t->t == DLT_TEXT) { DlN *n = dn_new(P->c, N_TEXT); n->s = (char *)t->s; n->sl = (int)(t->e - t->s); dn_add(P->c, seq, n); P->T.i++; continue; }
        if (t->t == DLT_VAR) { DlN *n = dn_new(P->c, N_OUT); n->a = dp_parse_expr(P, t->s, t->e, NULL); dn_add(P->c, seq, n); P->T.i++; continue; }
        if (stops) for (int i = 0; stops[i]; i++) if (dp_word(t, stops[i])) return seq;
        dn_add(P->c, seq, dp_stmt(P));
    }
}

/* ---- avaliacao ---- */
typedef struct { DlCtx *c; DlS *out; jmp_buf *jb; } DlE;
#define DE_FAIL(E, ...) do { snprintf((E)->c->err, sizeof (E)->c->err, __VA_ARGS__); longjmp(*(E)->jb, 1); } while (0)
static DlFrame *df_new(DlCtx *c, DlFrame *up) { DlFrame *f = dl_alloc(&c->ar, sizeof *f); f->up = up; return f; }
static void df_set(DlCtx *c, DlFrame *f, const char *k, DlV *v) {
    for (int i = 0; i < f->n; i++) if (!strcmp(f->k[i], k)) { f->v[i] = v; return; }
    if (f->n == f->cap) {
        int nc = f->cap ? f->cap * 2 : 8; char **nk = dl_alloc(&c->ar, nc * sizeof *nk); DlV **nv = dl_alloc(&c->ar, nc * sizeof *nv);
        if (f->n) { memcpy(nk, f->k, f->n * sizeof *nk); memcpy(nv, f->v, f->n * sizeof *nv); }
        f->k = nk; f->v = nv; f->cap = nc;
    }
    f->k[f->n] = dl_dup(c, k, strlen(k)); f->v[f->n++] = v;
}
static DlV *df_get(DlFrame *f, const char *k) {
    for (; f; f = f->up) for (int i = 0; i < f->n; i++) if (!strcmp(f->k[i], k)) return f->v[i];
    return &g_dl_undef;
}
static DlV *de_expr(DlE *E, DlFrame *f, DlN *n);
static void de_run(DlE *E, DlFrame *f, DlN *n);

static DlV *de_attr(DlE *E, DlV *o, const char *k) {
    if (o->t == DV_DICT) { DlV *v = dv_get(o, k); if (v) return v; }
    if (o->t == DV_STR || o->t == DV_DICT || o->t == DV_LIST) {
        static const char *const sm[] = {"startswith", "endswith", "split", "strip", "lstrip", "rstrip", "upper", "lower", "replace", "join", "title", "capitalize", "find", "count", NULL};
        static const char *const dm[] = {"get", "items", "keys", "values", NULL};
        const char *const *ms = o->t == DV_STR ? sm : o->t == DV_DICT ? dm : NULL;
        if (ms) for (int i = 0; ms[i]; i++) if (!strcmp(ms[i], k)) { DlV *m = dv_new(E->c, DV_FN); m->s = (char *)ms[i]; m->self = o; return m; }
    }
    return &g_dl_undef;
}
static DlV *de_index(DlE *E, DlV *o, DlV *i) {
    if (o->t == DV_DICT) { if (i->t == DV_STR) { DlV *v = dv_get(o, i->s); if (v) return v; } return &g_dl_undef; }
    if (i->t != DV_INT && i->t != DV_BOOL) return &g_dl_undef;
    long long k = i->i;
    if (o->t == DV_LIST) { if (k < 0) k += o->n; return k >= 0 && k < o->n ? o->a[k] : &g_dl_undef; }
    if (o->t == DV_STR) {
        int off[o->n + 1]; const int m = dl_cps(o->s, o->n, off);
        if (k < 0) k += m;
        return k >= 0 && k < m ? dv_strn(E->c, o->s + off[k], off[k + 1] - off[k]) : &g_dl_undef;
    }
    return &g_dl_undef;
}
static long long dl_clamp_slice(long long v, long long n, int has, long long def) {
    if (!has) return def;
    if (v < 0) { v += n; if (v < 0) v = -1 + (def == n ? 1 : 0) * 0; }
    return v;
}
static DlV *de_slice(DlE *E, DlV *o, DlV *lo, DlV *hi, DlV *st) {
    long long step = st && st->t == DV_INT ? st->i : 1;
    if (step == 0) DE_FAIL(E, "fatia com passo zero");
    int n; int *off = NULL;
    if (o->t == DV_LIST) n = o->n;
    else if (o->t == DV_STR) { off = dl_alloc(&E->c->ar, (o->n + 1) * sizeof(int)); n = dl_cps(o->s, o->n, off); }
    else return &g_dl_undef;
    long long a, b;
    const int ha = lo && lo->t == DV_INT, hb = hi && hi->t == DV_INT;
    if (step > 0) {
        a = ha ? lo->i : 0; b = hb ? hi->i : n;
        if (a < 0) { a += n; if (a < 0) a = 0; } if (a > n) a = n;
        if (b < 0) { b += n; if (b < 0) b = 0; } if (b > n) b = n;
    } else {
        a = ha ? lo->i : n - 1; b = hb ? hi->i : -1 - n;
        if (a < 0) { a += n; if (a < -1) a = -1; } if (a >= n) a = n - 1;
        if (hb) { if (b < 0) { b += n; if (b < -1) b = -1; } if (b >= n) b = n - 1; } else b = -1;
    }
    (void)dl_clamp_slice;
    if (o->t == DV_LIST) {
        DlV *r = dv_new(E->c, DV_LIST);
        for (long long k = a; step > 0 ? k < b : k > b; k += step) dv_push(E->c, r, o->a[k]);
        return r;
    }
    DlS s = {0};
    for (long long k = a; step > 0 ? k < b : k > b; k += step) dls_add(&s, o->s + off[k], off[k + 1] - off[k]);
    DlV *r = dv_strn(E->c, s.p ? s.p : "", s.n); free(s.p); return r;
}
static int dl_isws(char ch) { return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f'; }
/* espaco no sentido de str.strip() sem argumento (o que |trim usa): ASCII, \x1c-\x1f e os espacos Unicode */
static int dl_isws_cp(unsigned cp) {
    return (cp >= 9 && cp <= 13) || (cp >= 0x1c && cp <= 0x20) || cp == 0x85 || cp == 0xa0 || cp == 0x1680 ||
           (cp >= 0x2000 && cp <= 0x200a) || cp == 0x2028 || cp == 0x2029 || cp == 0x202f || cp == 0x205f || cp == 0x3000;
}
/* bytes do espaco que comeca em s[i] (0 se nao for espaco) */
static int dl_ws_at(const char *s, int i, int n) {
    const unsigned char *u = (const unsigned char *)s + i; const int m = n - i;
    if (m <= 0) return 0;
    if (u[0] < 0x80) return dl_isws_cp(u[0]) ? 1 : 0;
    if ((u[0] & 0xE0) == 0xC0 && m >= 2) return dl_isws_cp(((u[0] & 0x1Fu) << 6) | (u[1] & 0x3Fu)) ? 2 : 0;
    if ((u[0] & 0xF0) == 0xE0 && m >= 3) return dl_isws_cp(((u[0] & 0x0Fu) << 12) | ((u[1] & 0x3Fu) << 6) | (u[2] & 0x3Fu)) ? 3 : 0;
    return 0;
}
/* bytes do espaco que termina em s[n-1] (0 se nao for espaco) */
static int dl_ws_end(const char *s, int n) {
    int k = 1; while (k < 3 && k < n && ((unsigned char)s[n - k] & 0xC0) == 0x80) k++;
    for (; k >= 1; k--) if (n - k >= 0 && dl_ws_at(s, n - k, n) == k) return k;
    return 0;
}
/* [*a, *b) sem os espacos das pontas, como str.strip() */
static void dl_trim_span(const char *s, int *a, int *b) {
    int w;
    while (*a < *b && (w = dl_ws_at(s, *a, *b)) > 0) *a += w;
    while (*b > *a && (w = dl_ws_end(s + *a, *b - *a)) > 0) *b -= w;
}
static DlV *dl_strip(DlCtx *c, DlV *s, int l, int r, DlV *chars) {
    if (s->t != DV_STR) s = dv_tostr(c, s);
    int a = 0, b = s->n;
    if (!(chars && chars->t == DV_STR)) {
        int a2 = 0, b2 = s->n; dl_trim_span(s->s, &a2, &b2);
        if (l) a = a2;
        if (r) { b = s->n; int w; while (b > a && (w = dl_ws_end(s->s + a, b - a)) > 0) b -= w; }
        return dv_strn(c, s->s + a, b - a);
    }
    if (l) while (a < b && memchr(chars->s, s->s[a], chars->n)) a++;
    if (r) while (b > a && memchr(chars->s, s->s[b - 1], chars->n)) b--;
    return dv_strn(c, s->s + a, b - a);
}
static DlV *dl_split(DlCtx *c, DlV *s, DlV *sep) {
    DlV *r = dv_new(c, DV_LIST);
    if (!sep || sep->t != DV_STR) {
        int i = 0;
        while (i < s->n) { while (i < s->n && dl_isws(s->s[i])) i++; if (i >= s->n) break; int j = i; while (j < s->n && !dl_isws(s->s[j])) j++; dv_push(c, r, dv_strn(c, s->s + i, j - i)); i = j; }
        return r;
    }
    if (!sep->n) return r;
    int i = 0;
    for (;;) {
        const char *f = NULL;
        for (int j = i; j + sep->n <= s->n; j++) if (!memcmp(s->s + j, sep->s, sep->n)) { f = s->s + j; break; }
        if (!f) { dv_push(c, r, dv_strn(c, s->s + i, s->n - i)); return r; }
        dv_push(c, r, dv_strn(c, s->s + i, f - (s->s + i)));
        i = (int)(f - s->s) + sep->n;
    }
}
static DlV *dl_case(DlCtx *c, DlV *s, int up) {
    s = dv_tostr(c, s); DlV *r = dv_strn(c, s->s, s->n);
    for (int i = 0; i < r->n; i++) r->s[i] = (char)(up ? toupper((unsigned char)r->s[i]) : tolower((unsigned char)r->s[i]));
    return r;
}
static DlV *dl_iterlist(DlCtx *c, DlV *v) {      /* iteravel -> lista (dicionario: chaves; texto: caracteres) */
    if (v->t == DV_LIST) return v;
    DlV *r = dv_new(c, DV_LIST);
    if (v->t == DV_DICT) for (int i = 0; i < v->n; i++) dv_push(c, r, dv_str(c, v->k[i]));
    else if (v->t == DV_STR) { int off[v->n + 1]; const int m = dl_cps(v->s, v->n, off); for (int i = 0; i < m; i++) dv_push(c, r, dv_strn(c, v->s + off[i], off[i + 1] - off[i])); }
    return r;
}
static DlV *dl_items(DlCtx *c, DlV *d) {
    DlV *r = dv_new(c, DV_LIST);
    if (d->t == DV_DICT) for (int i = 0; i < d->n; i++) { DlV *p = dv_new(c, DV_LIST); dv_push(c, p, dv_str(c, d->k[i])); dv_push(c, p, d->a[i]); dv_push(c, r, p); }
    return r;
}
static DlV *de_call_macro(DlE *E, DlV *m, DlV **args, int na, char **kw, DlV **kv, int nk);
static int dv_cmp(DlE *E, DlV *a, DlV *b);
static DlV *de_kwarg(char **kw, DlV **kv, int nk, const char *name) { for (int i = 0; i < nk; i++) if (!strcmp(kw[i], name)) return kv[i]; return NULL; }
static DlV *de_filter(DlE *E, const char *nm, DlV *v, DlV **args, int na, char **kw, DlV **kv, int nk) {
    DlCtx *c = E->c;
    if (!strcmp(nm, "trim")) return dl_strip(c, v, 1, 1, na ? args[0] : NULL);
    if (!strcmp(nm, "tojson")) {
        DlV *ea = de_kwarg(kw, kv, nk, "ensure_ascii"), *sk = de_kwarg(kw, kv, nk, "sort_keys"), *ind = de_kwarg(kw, kv, nk, "indent");
        if (ind && ind->t != DV_NONE) DE_FAIL(E, "tojson com indent nao suportado");
        DlS o = {0}; dv_json(&o, v, ea && dv_true(ea), sk && dv_true(sk));
        DlV *r = dv_strn(c, o.p ? o.p : "", o.n); free(o.p); return r;
    }
    if (!strcmp(nm, "safe")) return v;
    if (!strcmp(nm, "string")) return dv_tostr(c, v);
    if (!strcmp(nm, "length") || !strcmp(nm, "count")) {
        if (v->t == DV_STR) return dv_int(c, dl_cps(v->s, v->n, NULL));
        return dv_int(c, v->t == DV_LIST || v->t == DV_DICT ? v->n : 0);
    }
    if (!strcmp(nm, "upper")) return dl_case(c, v, 1);
    if (!strcmp(nm, "lower")) return dl_case(c, v, 0);
    if (!strcmp(nm, "default") || !strcmp(nm, "d")) {
        const int bo = na > 1 && dv_true(args[1]);
        if (v->t == DV_UNDEF || (bo && !dv_true(v))) return na ? args[0] : dv_str(c, "");
        return v;
    }
    if (!strcmp(nm, "list")) return dl_iterlist(c, v);
    if (!strcmp(nm, "items")) return dl_items(c, v);
    if (!strcmp(nm, "first")) { DlV *l = dl_iterlist(c, v); return l->n ? l->a[0] : &g_dl_undef; }
    if (!strcmp(nm, "last")) { DlV *l = dl_iterlist(c, v); return l->n ? l->a[l->n - 1] : &g_dl_undef; }
    if (!strcmp(nm, "join")) {
        DlV *l = dl_iterlist(c, v); DlS o = {0};
        for (int i = 0; i < l->n; i++) { if (i && na) dv_print(&o, args[0]); dv_print(&o, l->a[i]); }
        DlV *r = dv_strn(c, o.p ? o.p : "", o.n); free(o.p); return r;
    }
    if (!strcmp(nm, "dictsort")) {
        DlV *it = dl_items(c, v);
        for (int i = 1; i < it->n; i++) for (int j = i; j > 0 && dl_ci_cmp(it->a[j - 1]->a[0]->s, it->a[j]->a[0]->s) > 0; j--) { DlV *t = it->a[j]; it->a[j] = it->a[j - 1]; it->a[j - 1] = t; }
        return it;
    }
    if (!strcmp(nm, "sort")) {       /* estavel; attribute= (um nome) e reverse=; texto sem diferenciar maiusculas */
        DlV *at = de_kwarg(kw, kv, nk, "attribute"), *rv = de_kwarg(kw, kv, nk, "reverse");
        if (!rv && na) rv = args[0];
        if (at && at->t != DV_STR) DE_FAIL(E, "sort: attribute precisa ser um nome");
        const int desc = rv && dv_true(rv);
        DlV *l = dl_iterlist(c, v), *r = dv_new(c, DV_LIST);
        for (int i = 0; i < l->n; i++) dv_push(c, r, l->a[i]);
        for (int i = 1; i < r->n; i++) for (int j = i; j > 0; j--) {
            DlV *a = r->a[j - 1], *b = r->a[j];
            if (at) { a = a->t == DV_DICT ? dv_get(a, at->s) : NULL; b = b->t == DV_DICT ? dv_get(b, at->s) : NULL; if (!a || !b) DE_FAIL(E, "sort: item sem o atributo %s", at->s); }
            const int cmp = a->t == DV_STR && b->t == DV_STR ? dl_ci_cmp(a->s, b->s) : dv_cmp(E, a, b);
            if (desc ? cmp >= 0 : cmp <= 0) break;
            DlV *t = r->a[j]; r->a[j] = r->a[j - 1]; r->a[j - 1] = t;
        }
        return r;
    }
    if (!strcmp(nm, "map")) {
        if (!na || args[0]->t != DV_STR) DE_FAIL(E, "map sem nome de filtro");
        DlV *l = dl_iterlist(c, v), *r = dv_new(c, DV_LIST);
        for (int i = 0; i < l->n; i++) dv_push(c, r, de_filter(E, args[0]->s, l->a[i], args + 1, na - 1, NULL, NULL, 0));
        return r;
    }
    if (!strcmp(nm, "replace")) {
        if (na < 2) DE_FAIL(E, "replace sem argumentos");
        v = dv_tostr(c, v); DlS o = {0}; DlV *a = dv_tostr(c, args[0]), *b = dv_tostr(c, args[1]);
        for (int i = 0; i < v->n;) { if (a->n && i + a->n <= v->n && !memcmp(v->s + i, a->s, a->n)) { dls_add(&o, b->s, b->n); i += a->n; } else dls_ch(&o, v->s[i++]); }
        DlV *r = dv_strn(c, o.p ? o.p : "", o.n); free(o.p); return r;
    }
    if (!strcmp(nm, "capitalize")) { v = dl_case(c, v, 0); if (v->n) v->s[0] = (char)toupper((unsigned char)v->s[0]); return v; }
    if (!strcmp(nm, "int")) { if (v->t == DV_STR) return dv_int(c, atoll(v->s)); if (v->t == DV_FLT) return dv_int(c, (long long)v->f); return dv_int(c, v->i); }
    if (!strcmp(nm, "abs")) return v->t == DV_INT ? dv_int(c, v->i < 0 ? -v->i : v->i) : v;
    if (!strcmp(nm, "reverse")) { DlV *l = dl_iterlist(c, v), *r = dv_new(c, DV_LIST); for (int i = l->n - 1; i >= 0; i--) dv_push(c, r, l->a[i]); return r; }
    DE_FAIL(E, "filtro nao suportado: %s", nm);
    return NULL;
}
static int de_test(DlE *E, const char *nm, DlV *v, DlV **args, int na) {
    if (!strcmp(nm, "defined")) return v->t != DV_UNDEF;
    if (!strcmp(nm, "undefined")) return v->t == DV_UNDEF;
    if (!strcmp(nm, "none")) return v->t == DV_NONE;
    if (!strcmp(nm, "string")) return v->t == DV_STR;
    if (!strcmp(nm, "mapping")) return v->t == DV_DICT;
    if (!strcmp(nm, "sequence")) return v->t == DV_LIST || v->t == DV_STR || v->t == DV_DICT;
    if (!strcmp(nm, "iterable")) return v->t == DV_LIST || v->t == DV_STR || v->t == DV_DICT;
    if (!strcmp(nm, "boolean")) return v->t == DV_BOOL;
    if (!strcmp(nm, "number")) return v->t == DV_INT || v->t == DV_FLT || v->t == DV_BOOL;
    if (!strcmp(nm, "integer")) return v->t == DV_INT;
    if (!strcmp(nm, "float")) return v->t == DV_FLT;
    if (!strcmp(nm, "true")) return v->t == DV_BOOL && v->i;
    if (!strcmp(nm, "false")) return v->t == DV_BOOL && !v->i;
    if (!strcmp(nm, "callable")) return v->t == DV_MACRO || v->t == DV_FN;
    if (!strcmp(nm, "odd")) return v->t == DV_INT && (v->i & 1);
    if (!strcmp(nm, "even")) return v->t == DV_INT && !(v->i & 1);
    if (!strcmp(nm, "eq") || !strcmp(nm, "equalto") || !strcmp(nm, "sameas")) return na && dv_eq(v, args[0]);
    if (!strcmp(nm, "in")) { (void)E; return 0; }
    DE_FAIL(E, "teste nao suportado: %s", nm);
    return 0;
}
static DlV *de_method(DlE *E, DlV *m, DlV **args, int na) {
    DlCtx *c = E->c; DlV *o = m->self; const char *nm = m->s;
    if (o->t == DV_STR) {
        if (!strcmp(nm, "startswith") || !strcmp(nm, "endswith")) {
            if (!na) return dv_bool(c, 0);
            const int end = nm[0] == 'e';
            DlV *l = args[0]->t == DV_LIST ? args[0] : NULL;
            for (int i = 0; i < (l ? l->n : 1); i++) {
                DlV *p = l ? l->a[i] : args[0]; if (p->t != DV_STR) continue;
                if (p->n <= o->n && !memcmp(o->s + (end ? o->n - p->n : 0), p->s, p->n)) return dv_bool(c, 1);
            }
            return dv_bool(c, 0);
        }
        if (!strcmp(nm, "split")) return dl_split(c, o, na ? args[0] : NULL);
        if (!strcmp(nm, "strip")) return dl_strip(c, o, 1, 1, na ? args[0] : NULL);
        if (!strcmp(nm, "lstrip")) return dl_strip(c, o, 1, 0, na ? args[0] : NULL);
        if (!strcmp(nm, "rstrip")) return dl_strip(c, o, 0, 1, na ? args[0] : NULL);
        if (!strcmp(nm, "upper")) return dl_case(c, o, 1);
        if (!strcmp(nm, "lower")) return dl_case(c, o, 0);
        if (!strcmp(nm, "replace")) return de_filter(E, "replace", o, args, na, NULL, NULL, 0);
        if (!strcmp(nm, "capitalize")) return de_filter(E, "capitalize", o, args, na, NULL, NULL, 0);
        if (!strcmp(nm, "title")) { DlV *r = dl_case(c, o, 0); int st = 1; for (int i = 0; i < r->n; i++) { if (isalpha((unsigned char)r->s[i])) { if (st) r->s[i] = (char)toupper((unsigned char)r->s[i]); st = 0; } else st = 1; } return r; }
        if (!strcmp(nm, "join")) { DlV *l = na ? dl_iterlist(c, args[0]) : dv_new(c, DV_LIST); DlS s = {0}; for (int i = 0; i < l->n; i++) { if (i) dls_add(&s, o->s, o->n); dv_print(&s, l->a[i]); } DlV *r = dv_strn(c, s.p ? s.p : "", s.n); free(s.p); return r; }
        if (!strcmp(nm, "find") || !strcmp(nm, "count")) {
            DlV *p = na ? dv_tostr(c, args[0]) : dv_str(c, ""); int cnt = 0;
            for (int j = 0; j + p->n <= o->n; j++) if (!memcmp(o->s + j, p->s, p->n)) { if (nm[0] == 'f') return dv_int(c, dl_cps(o->s, j, NULL)); cnt++; if (p->n) j += p->n - 1; }
            return dv_int(c, nm[0] == 'f' ? -1 : cnt);
        }
    }
    if (o->t == DV_DICT) {
        if (!strcmp(nm, "get")) { DlV *v = na && args[0]->t == DV_STR ? dv_get(o, args[0]->s) : NULL; return v ? v : na > 1 ? args[1] : &g_dl_none; }
        if (!strcmp(nm, "items")) return dl_items(c, o);
        if (!strcmp(nm, "keys")) return dl_iterlist(c, o);
        if (!strcmp(nm, "values")) { DlV *r = dv_new(c, DV_LIST); for (int i = 0; i < o->n; i++) dv_push(c, r, o->a[i]); return r; }
    }
    DE_FAIL(E, "metodo nao suportado: %s", nm);
    return NULL;
}
static DlV *de_arith(DlE *E, const char *op, DlV *a, DlV *b) {
    DlCtx *c = E->c;
    if (op[0] == '~') { DlS s = {0}; dv_print(&s, a); dv_print(&s, b); DlV *r = dv_strn(c, s.p ? s.p : "", s.n); free(s.p); return r; }
    if (op[0] == '+' && a->t == DV_STR && b->t == DV_STR) { DlS s = {0}; dls_add(&s, a->s, a->n); dls_add(&s, b->s, b->n); DlV *r = dv_strn(c, s.p ? s.p : "", s.n); free(s.p); return r; }
    if (op[0] == '+' && a->t == DV_LIST && b->t == DV_LIST) { DlV *r = dv_new(c, DV_LIST); for (int i = 0; i < a->n; i++) dv_push(c, r, a->a[i]); for (int i = 0; i < b->n; i++) dv_push(c, r, b->a[i]); return r; }
    const int num = (a->t == DV_INT || a->t == DV_BOOL || a->t == DV_FLT) && (b->t == DV_INT || b->t == DV_BOOL || b->t == DV_FLT);
    if (!num) DE_FAIL(E, "operacao '%s' com tipos invalidos", op);
    if (a->t != DV_FLT && b->t != DV_FLT && strcmp(op, "/") != 0 && strcmp(op, "**") != 0) {
        long long x = a->i, y = b->i, r = 0;
        switch (op[0]) {
        case '+': r = x + y; break; case '-': r = x - y; break; case '*': r = x * y; break;
        case '/': if (!y) DE_FAIL(E, "divisao por zero"); r = x / y; if ((x % y) && ((x < 0) != (y < 0))) r--; break;
        case '%': if (!y) DE_FAIL(E, "divisao por zero"); r = x % y; if (r && ((r < 0) != (y < 0))) r += y; break;
        }
        return dv_int(c, r);
    }
    const double x = a->t == DV_FLT ? a->f : (double)a->i, y = b->t == DV_FLT ? b->f : (double)b->i;
    DlV *r = dv_new(c, DV_FLT);
    if (!strcmp(op, "**")) r->f = pow(x, y);
    else switch (op[0]) { case '+': r->f = x + y; break; case '-': r->f = x - y; break; case '*': r->f = x * y; break;
        case '/': r->f = op[1] == '/' ? floor(x / y) : x / y; break; case '%': r->f = fmod(x, y); break; }
    return r;
}
static int dv_cmp(DlE *E, DlV *a, DlV *b) {
    if (a->t == DV_STR && b->t == DV_STR) { int m = a->n < b->n ? a->n : b->n; int r = memcmp(a->s, b->s, m); return r ? r : a->n - b->n; }
    const int num = (a->t == DV_INT || a->t == DV_BOOL || a->t == DV_FLT) && (b->t == DV_INT || b->t == DV_BOOL || b->t == DV_FLT);
    if (!num) DE_FAIL(E, "comparacao entre tipos invalidos");
    const double x = a->t == DV_FLT ? a->f : (double)a->i, y = b->t == DV_FLT ? b->f : (double)b->i;
    return x < y ? -1 : x > y;
}
static int dv_in(DlV *x, DlV *in) {
    if (in->t == DV_STR) { if (x->t != DV_STR) return 0; if (!x->n) return 1; for (int j = 0; j + x->n <= in->n; j++) if (!memcmp(in->s + j, x->s, x->n)) return 1; return 0; }
    if (in->t == DV_LIST) { for (int i = 0; i < in->n; i++) if (dv_eq(x, in->a[i])) return 1; return 0; }
    if (in->t == DV_DICT) return x->t == DV_STR && dv_get(in, x->s) != NULL;
    return 0;
}
static DlV *de_expr(DlE *E, DlFrame *f, DlN *n) {
    DlCtx *c = E->c;
    switch (n->t) {
    case E_LIT: return n->lit;
    case E_NAME: return df_get(f, n->s);
    case E_ATTR: return de_attr(E, de_expr(E, f, n->a), n->s);
    case E_IDX: return de_index(E, de_expr(E, f, n->a), de_expr(E, f, n->b));
    case E_SLICE: return de_slice(E, de_expr(E, f, n->a), n->b ? de_expr(E, f, n->b) : NULL, n->c ? de_expr(E, f, n->c) : NULL, n->d ? de_expr(E, f, n->d) : NULL);
    case E_NOT: return dv_bool(c, !dv_true(de_expr(E, f, n->a)));
    case E_NEG: { DlV *v = de_expr(E, f, n->a); if (v->t == DV_FLT) { DlV *r = dv_new(c, DV_FLT); r->f = -v->f; return r; } return dv_int(c, -v->i); }
    case E_AND: { DlV *a = de_expr(E, f, n->a); return dv_true(a) ? de_expr(E, f, n->b) : a; }
    case E_OR: { DlV *a = de_expr(E, f, n->a); return dv_true(a) ? a : de_expr(E, f, n->b); }
    case E_COND: return dv_true(de_expr(E, f, n->b)) ? de_expr(E, f, n->a) : n->c ? de_expr(E, f, n->c) : &g_dl_undef;
    case E_LIST: { DlV *l = dv_new(c, DV_LIST); for (int i = 0; i < n->n; i++) dv_push(c, l, de_expr(E, f, n->ch[i])); return l; }
    case E_DICT: { DlV *d = dv_new(c, DV_DICT); for (int i = 0; i + 1 < n->n; i += 2) { DlV *k = dv_tostr(c, de_expr(E, f, n->ch[i])); dv_put(c, d, k->s, de_expr(E, f, n->ch[i + 1])); } return d; }
    case E_BIN: {
        DlV *a = de_expr(E, f, n->a), *b = de_expr(E, f, n->b); const char *op = n->s;
        if (!strcmp(op, "==")) return dv_bool(c, dv_eq(a, b));
        if (!strcmp(op, "!=")) return dv_bool(c, !dv_eq(a, b));
        if (!strcmp(op, "in")) return dv_bool(c, dv_in(a, b));
        if (!strcmp(op, "notin")) return dv_bool(c, !dv_in(a, b));
        if (!strcmp(op, "<")) return dv_bool(c, dv_cmp(E, a, b) < 0);
        if (!strcmp(op, ">")) return dv_bool(c, dv_cmp(E, a, b) > 0);
        if (!strcmp(op, "<=")) return dv_bool(c, dv_cmp(E, a, b) <= 0);
        if (!strcmp(op, ">=")) return dv_bool(c, dv_cmp(E, a, b) >= 0);
        return de_arith(E, op, a, b);
    }
    case E_FILT: case E_TEST: case E_CALL: {
        const int np = n->n - n->nkw;
        DlV **args = dl_alloc(&c->ar, (n->n + 1) * sizeof *args);
        for (int i = 0; i < n->n; i++) args[i] = de_expr(E, f, n->ch[i]);
        DlV **kv = args + np;
        if (n->t == E_FILT) return de_filter(E, n->s, de_expr(E, f, n->a), args, np, n->kw, kv, n->nkw);
        if (n->t == E_TEST) { const int r = de_test(E, n->s, de_expr(E, f, n->a), args, np); return dv_bool(c, n->neg ? !r : r); }
        if (n->a->t == E_NAME) {     /* funcoes globais */
            const char *nm = n->a->s;
            if (df_get(f, nm)->t == DV_UNDEF) {
                if (!strcmp(nm, "namespace")) { DlV *d = dv_new(c, DV_DICT); d->ns = 1; for (int i = 0; i < n->nkw; i++) dv_put(c, d, n->kw[i], kv[i]); return d; }
                if (!strcmp(nm, "range")) {
                    long long a = 0, b = 0, s = 1;
                    if (np == 1) b = args[0]->i; else if (np >= 2) { a = args[0]->i; b = args[1]->i; if (np > 2) s = args[2]->i; }
                    if (!s) DE_FAIL(E, "range com passo zero");
                    DlV *l = dv_new(c, DV_LIST); for (long long i = a; s > 0 ? i < b : i > b; i += s) dv_push(c, l, dv_int(c, i)); return l;
                }
                if (!strcmp(nm, "raise_exception")) DE_FAIL(E, "o template recusou a conversa: %s", np && args[0]->t == DV_STR ? args[0]->s : "?");
                if (!strcmp(nm, "dict")) { DlV *d = dv_new(c, DV_DICT); for (int i = 0; i < n->nkw; i++) dv_put(c, d, n->kw[i], kv[i]); return d; }
                DE_FAIL(E, "funcao nao suportada: %s", nm);
            }
        }
        DlV *fn = de_expr(E, f, n->a);
        if (fn->t == DV_MACRO) return de_call_macro(E, fn, args, np, n->kw, kv, n->nkw);
        if (fn->t == DV_FN) return de_method(E, fn, args, np);
        DE_FAIL(E, "chamada de algo que nao e funcao");
    }
    }
    DE_FAIL(E, "expressao invalida");
    return NULL;
}
static DlV *de_call_macro(DlE *E, DlV *m, DlV **args, int na, char **kw, DlV **kv, int nk) {
    DlCtx *c = E->c; DlN *mn = m->mac;
    DlFrame *f = df_new(c, c->root);
    DlN *ps = mn->a;
    for (int i = 0; i < ps->n; i++) {
        DlN *p = ps->ch[i]; DlV *v = i < na ? args[i] : de_kwarg(kw, kv, nk, p->s);
        if (!v) v = p->a ? de_expr(E, f, p->a) : &g_dl_undef;
        df_set(c, f, p->s, v);
    }
    DlS out = {0}, *old = E->out; E->out = &out;
    de_run(E, f, mn->b);
    E->out = old;
    DlV *r = dv_strn(c, out.p ? out.p : "", out.n); free(out.p);
    return r;
}
static void de_run(DlE *E, DlFrame *f, DlN *n) {
    DlCtx *c = E->c;
    switch (n->t) {
    case N_SEQ: for (int i = 0; i < n->n && !c->brk; i++) de_run(E, f, n->ch[i]); return;
    case N_TEXT: dls_add(E->out, n->s, n->sl); return;
    case N_OUT: dv_print(E->out, de_expr(E, f, n->a)); return;
    case N_IF: if (dv_true(de_expr(E, f, n->a))) de_run(E, f, n->b); else if (n->c) de_run(E, f, n->c); return;
    case N_SET: {
        DlV *v = de_expr(E, f, n->a);
        if (n->t2) { DlV *ns = df_get(f, n->t1); if (ns->t != DV_DICT || !ns->ns) DE_FAIL(E, "set de atributo fora de namespace"); dv_put(c, ns, n->t2, v); }
        else df_set(c, f, n->t1, v);
        return;
    }
    case N_SETBLK: {
        DlS out = {0}, *old = E->out; E->out = &out;
        de_run(E, f, n->b);
        E->out = old;
        df_set(c, f, n->t1, dv_strn(c, out.p ? out.p : "", out.n)); free(out.p);
        return;
    }
    case N_MACRO: { DlV *m = dv_new(c, DV_MACRO); m->mac = n; df_set(c, f, n->s, m); return; }
    case N_BREAK: c->brk = 1; return;
    case N_CONT: c->brk = 2; return;
    case N_FOR: {
        DlV *it = dl_iterlist(c, de_expr(E, f, n->a));
        if (n->d) {      /* for ... if cond: filtra antes (loop.* conta so os que passam) */
            DlV *flt = dv_new(c, DV_LIST);
            for (int i = 0; i < it->n; i++) {
                DlFrame *g = df_new(c, f);
                if (n->t2 && it->a[i]->t == DV_LIST && it->a[i]->n >= 2) { df_set(c, g, n->t1, it->a[i]->a[0]); df_set(c, g, n->t2, it->a[i]->a[1]); }
                else df_set(c, g, n->t1, it->a[i]);
                if (dv_true(de_expr(E, g, n->d))) dv_push(c, flt, it->a[i]);
            }
            it = flt;
        }
        if (!it->n) { if (n->c) de_run(E, f, n->c); return; }
        for (int i = 0; i < it->n; i++) {
            DlFrame *g = df_new(c, f);
            DlV *lp = dv_new(c, DV_DICT);
            dv_put(c, lp, "index0", dv_int(c, i)); dv_put(c, lp, "index", dv_int(c, i + 1));
            dv_put(c, lp, "revindex0", dv_int(c, it->n - 1 - i)); dv_put(c, lp, "revindex", dv_int(c, it->n - i));
            dv_put(c, lp, "first", dv_bool(c, i == 0)); dv_put(c, lp, "last", dv_bool(c, i == it->n - 1));
            dv_put(c, lp, "length", dv_int(c, it->n));
            if (i > 0) dv_put(c, lp, "previtem", it->a[i - 1]);
            if (i + 1 < it->n) dv_put(c, lp, "nextitem", it->a[i + 1]);
            df_set(c, g, "loop", lp);
            if (n->t2) {
                DlV *p = it->a[i];
                if (p->t != DV_LIST || p->n < 2) DE_FAIL(E, "for com dois alvos sobre item que nao e par");
                df_set(c, g, n->t1, p->a[0]); df_set(c, g, n->t2, p->a[1]);
            } else df_set(c, g, n->t1, it->a[i]);
            de_run(E, g, n->b);
            if (c->brk == 1) { c->brk = 0; break; }
            c->brk = 0;
        }
        return;
    }
    }
    DE_FAIL(E, "comando invalido");
}

/* ---- dialeto: o template compilado e as pecas derivadas ---- */
typedef struct {
    char *tmpl; size_t tlen;     /* o template do modelo (dono) */
    DlCtx pc;                    /* arena da arvore */
    DlN *root;
    char bos[48], eos[48];
    char err[256];
} Dialect;

static int dl_compile(Dialect *d, const char *tmpl, const char *bos, const char *eos) {
    memset(d, 0, sizeof *d);
    d->tlen = strlen(tmpl); d->tmpl = malloc(d->tlen + 1); memcpy(d->tmpl, tmpl, d->tlen + 1);
    snprintf(d->bos, sizeof d->bos, "%s", bos ? bos : ""); snprintf(d->eos, sizeof d->eos, "%s", eos ? eos : "");
    DlPar P = {0}; jmp_buf jb; P.c = &d->pc; P.jb = &jb;
    if (!dl_lex(d->tmpl, d->tlen, &P.T, d->err, sizeof d->err)) { free(P.T.v); return 0; }
    if (setjmp(jb)) { snprintf(d->err, sizeof d->err, "%s", d->pc.err); free(P.T.v); return 0; }
    d->root = dp_body(&P, NULL);
    free(P.T.v);
    return 1;
}
static void dl_free(Dialect *d) { dl_arena_free(&d->pc.ar); free(d->tmpl); memset(d, 0, sizeof *d); }

/* Renderiza a conversa. msgs: lista JSON de mensagens; tools: lista JSON (ou NULL); vars: objeto JSON com
   variaveis extras (enable_thinking etc., ou NULL). Devolve texto alocado (o chamador libera) ou NULL com d->err. */
static char *dl_render(Dialect *d, const char *msgs, const char *tools, int add_gen, const char *vars) {
    if (!d->root) { snprintf(d->err, sizeof d->err, "dialeto sem template"); return NULL; }
    DlCtx c = {0}; jmp_buf jb; DlS out = {0};
    DlE E = {&c, &out, &jb};
    if (setjmp(jb)) { snprintf(d->err, sizeof d->err, "%s", c.err); free(out.p); dl_arena_free(&c.ar); return NULL; }
    c.root = df_new(&c, NULL);
    DlV *v;
    dj_val(&c, msgs ? msgs : "[]", &v); df_set(&c, c.root, "messages", v);
    if (tools) { dj_val(&c, tools, &v); df_set(&c, c.root, "tools", v); }
    df_set(&c, c.root, "add_generation_prompt", dv_bool(&c, add_gen));
    df_set(&c, c.root, "bos_token", dv_str(&c, d->bos));
    df_set(&c, c.root, "eos_token", dv_str(&c, d->eos));
    if (vars) { dj_val(&c, vars, &v); if (v->t == DV_DICT) for (int i = 0; i < v->n; i++) df_set(&c, c.root, v->k[i], v->a[i]); }
    de_run(&E, c.root, d->root);
    dl_arena_free(&c.ar);
    if (!out.p) { out.p = malloc(1); out.p[0] = 0; }
    return out.p;
}

/* ---- template direto do GGUF (so metadados): para os testes sem carregar o modelo ---- */
static int dl_gguf_template(const char *path, char **tmpl, char *bos, char *eos, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char mg[4]; uint32_t ver; uint64_t nt, nkv;
    if (fread(mg, 1, 4, f) != 4 || memcmp(mg, "GGUF", 4) || fread(&ver, 4, 1, f) != 1 || fread(&nt, 8, 1, f) != 1 || fread(&nkv, 8, 1, f) != 1) { fclose(f); return 0; }
    static const int SZ[13] = {1, 1, 2, 2, 4, 4, 4, 1, 0, 0, 8, 8, 8};
    long long bid = -1, eid = -1; char **toks = NULL; uint64_t ntok = 0; *tmpl = NULL;
    #define RS(out) do { uint64_t L_; if (fread(&L_, 8, 1, f) != 1) goto bad; out = malloc(L_ + 1); if (fread(out, 1, L_, f) != L_) { free(out); goto bad; } out[L_] = 0; } while (0)
    for (uint64_t i = 0; i < nkv; i++) {
        char *k; uint32_t t; RS(k);
        if (fread(&t, 4, 1, f) != 1) { free(k); goto bad; }
        if (t == 8) { char *v; RS(v); if (!strcmp(k, "tokenizer.chat_template")) *tmpl = v; else free(v); }
        else if (t == 9) {
            uint32_t et; uint64_t n; if (fread(&et, 4, 1, f) != 1 || fread(&n, 8, 1, f) != 1) { free(k); goto bad; }
            if (et == 8) {
                const int keep = !strcmp(k, "tokenizer.ggml.tokens");
                if (keep) { toks = calloc(n, sizeof *toks); ntok = n; }
                for (uint64_t j = 0; j < n; j++) { char *v; RS(v); if (keep) toks[j] = v; else free(v); }
            } else if (et < 13 && SZ[et]) fseek(f, (long)(SZ[et] * n), SEEK_CUR); else { free(k); goto bad; }
        } else if (t < 13 && SZ[t]) {
            unsigned char b[8] = {0}; if (fread(b, 1, SZ[t], f) != (size_t)SZ[t]) { free(k); goto bad; }
            long long v = 0; memcpy(&v, b, SZ[t]);
            if (!strcmp(k, "tokenizer.ggml.bos_token_id")) bid = v; else if (!strcmp(k, "tokenizer.ggml.eos_token_id")) eid = v;
        } else { free(k); goto bad; }
        free(k);
    }
    #undef RS
    bos[0] = eos[0] = 0;
    if (toks && bid >= 0 && (uint64_t)bid < ntok) snprintf(bos, cap, "%s", toks[bid]);
    if (toks && eid >= 0 && (uint64_t)eid < ntok) snprintf(eos, cap, "%s", toks[eid]);
    for (uint64_t j = 0; j < ntok; j++) free(toks[j]);
    free(toks); fclose(f);
    return *tmpl != NULL;
bad:
    if (toks) { for (uint64_t j = 0; j < ntok; j++) free(toks[j]); free(toks); }
    free(*tmpl); *tmpl = NULL; fclose(f); return 0;
}

/* ---- katana dialecttest [pasta dos modelos]: os templates dos modelos presentes contra as saidas esperadas
   (tools/dialect/expected, geradas por uma implementacao independente) ---- */
static char *dl_slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    char *p = malloc((size_t)l + 1); if (fread(p, 1, (size_t)l, f) != (size_t)l) { fclose(f); free(p); return NULL; }
    p[l] = 0; fclose(f); if (n) *n = (size_t)l; return p;
}
static int dialect_test(const char *models) {
    static const char *const M[][2] = {
        {"qwen36", "Qwen3.6-35B-A3B-UD-Q4_K_M.gguf"}, {"gemma4", "gemma-4-26B-A4B-it-UD-Q4_K_M.gguf"},
        {"gemma4e2b", "gemma4e2b.gguf"}, {"glm47", "GLM-4.7-Flash-Q4_K_M.gguf"}, {"granite", "granite/model.gguf"}, {"qwen4", "Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf"},
        {"smallthinker", "smallthinker/SmallThinker-21B-A3B-Instruct-QAT.Q4_K_M.gguf"}};
    char *cj = dl_slurp("tools/dialect/cases.json", NULL);
    if (!cj) { fprintf(stderr, "dialecttest: rode na raiz do repositorio (falta tools/dialect/cases.json)\n"); return 1; }
    DlCtx cc = {0}; DlV *cases; dj_val(&cc, cj, &cases);
    int fail = 0, ok = 0, skip = 0;
    for (size_t mi = 0; mi < sizeof M / sizeof M[0]; mi++) {
        char path[2048], bos[64], eos[64], *tmpl; snprintf(path, sizeof path, "%s/%s", models, M[mi][1]);
        if (!dl_gguf_template(path, &tmpl, bos, eos, sizeof bos)) { printf("skip %s (sem %s)\n", M[mi][0], path); skip++; continue; }
        Dialect d;
        if (!dl_compile(&d, tmpl, bos, eos)) { printf("FAILED %s: template nao compila: %s\n", M[mi][0], d.err); fail++; free(tmpl); dl_free(&d); continue; }
        for (int ci = 0; ci < cases->n; ci++) {
            DlV *cs = cases->a[ci];
            DlS ms = {0}, ts = {0}, vs = {0};
            dv_json(&ms, dv_get(cs, "messages"), 0, 0);
            DlV *tv = dv_get(cs, "tools"), *vv = dv_get(cs, "vars"), *ag = dv_get(cs, "add_generation_prompt");
            if (tv) dv_json(&ts, tv, 0, 0);
            if (vv) dv_json(&vs, vv, 0, 0);
            char *got = dl_render(&d, ms.p, tv ? ts.p : NULL, ag && dv_true(ag), vv ? vs.p : NULL);
            char ep[2048]; snprintf(ep, sizeof ep, "tools/dialect/expected/%s.%s.txt", M[mi][0], cases->k[ci]);
            size_t el = 0; char *exp = dl_slurp(ep, &el);
            const char *g = got ? got : "ERROR\n";
            if (!exp) { printf("FAILED %s.%s: falta %s\n", M[mi][0], cases->k[ci], ep); fail++; }
            else if (strlen(g) != el || memcmp(g, exp, el)) {
                size_t k = 0; while (g[k] && k < el && g[k] == exp[k]) k++;
                printf("FAILED %s.%s: difere no byte %zu%s%s\n  esperado: %.80s\n  obtido:   %.80s\n", M[mi][0], cases->k[ci], k, got ? "" : " erro: ", got ? "" : d.err, exp + k, g + k);
                fail++;
            } else ok++;
            free(got); free(exp); free(ms.p); free(ts.p); free(vs.p);
        }
        dl_free(&d); free(tmpl);
    }
    dl_arena_free(&cc.ar); free(cj);
    printf("dialecttest: %d ok, %d falhas, %d modelos ausentes\n", ok, fail, skip);
    return fail != 0;
}

enum { DLC_NONE, DLC_XML, DLC_JSON, DLC_G4, DLC_GLM };      /* forma da chamada, vista na chamada renderizada (dialect_parts.c) */
