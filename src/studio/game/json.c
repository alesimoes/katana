/* ---------- studio/game/json.c: arvore JSON pequena do modulo de mecanicas ----------
 * Le, monta e escreve. Toda a memoria de uma chamada sai de uma arena (GkA) e e solta de uma vez: nao ha dono de cada no. */
typedef struct GkBlk { struct GkBlk *next; size_t used, cap; } GkBlk;
typedef struct { GkBlk *b; } GkA;
static void *gk_new(GkA *a, size_t n) {
    n = (n + 15) & ~(size_t)15;
    if (!a->b || a->b->used + n > a->b->cap) {
        const size_t cap = n > 65536 ? n : 65536; GkBlk *b = malloc(sizeof(GkBlk) + 16 + cap);
        if (!b) { fprintf(stderr, "studio: out of memory\n"); abort(); }
        b->next = a->b; b->used = 0; b->cap = cap; a->b = b;
    }
    char *p = (char *)a->b + ((sizeof(GkBlk) + 15) & ~(size_t)15) + a->b->used; a->b->used += n; memset(p, 0, n);
    return p;
}
static void gk_free(GkA *a) { while (a->b) { GkBlk *n = a->b->next; free(a->b); a->b = n; } }
static char *gk_dup(GkA *a, const char *s, size_t n) { char *p = gk_new(a, n + 1); memcpy(p, s, n); return p; }

typedef struct GkJ { char t; char *key, *s; double d; struct GkJ *kid, *last, *next; } GkJ;      /* t: 0 null, 'b', 'n', 's', 'a', 'o' */
static GkJ *gkj_put(GkJ *o, const char *key, GkJ *v, GkA *a) {      /* poe no fim; chave repetida troca o valor */
    if (key) for (GkJ *k = o->kid; k; k = k->next) if (!strcmp(k->key, key)) { GkJ *nx = k->next; char *ks = k->key; *k = *v; k->next = nx; k->key = ks; if (!nx) o->last = k; return k; }
    if (key) v->key = gk_dup(a, key, strlen(key));
    v->next = NULL;
    if (o->last) o->last->next = v; else o->kid = v;
    o->last = v; return v;
}
static GkJ *gkj_new(GkA *a, char t) { GkJ *v = gk_new(a, sizeof *v); v->t = t; return v; }
static GkJ *gkj_num(GkA *a, double d) { GkJ *v = gkj_new(a, 'n'); v->d = d; return v; }
static GkJ *gkj_str(GkA *a, const char *s) { GkJ *v = gkj_new(a, 's'); v->s = gk_dup(a, s, strlen(s)); return v; }
static void gkj_seti(GkA *a, GkJ *o, const char *k, long v) { gkj_put(o, k, gkj_num(a, (double)v), a); }
static void gkj_sets(GkA *a, GkJ *o, const char *k, const char *s) { gkj_put(o, k, gkj_str(a, s), a); }
static GkJ *gkj_sub(GkA *a, GkJ *o, const char *k, char t) { return gkj_put(o, k, gkj_new(a, t), a); }
static const GkJ *gkj_get(const GkJ *o, const char *k) { if (o && o->t == 'o') for (const GkJ *v = o->kid; v; v = v->next) if (!strcmp(v->key, k)) return v; return NULL; }
static int gkj_len(const GkJ *o) { int n = 0; if (o) for (const GkJ *v = o->kid; v; v = v->next) n++; return n; }
static GkJ *gkj_copy(GkA *a, const GkJ *v) {
    GkJ *o = gkj_new(a, v->t); o->d = v->d; if (v->s) o->s = gk_dup(a, v->s, strlen(v->s));
    for (const GkJ *k = v->kid; k; k = k->next) gkj_put(o, k->key, gkj_copy(a, k), a);
    return o;
}
/* junta b em a (RFC 7386): objeto entra em objeto, null apaga, o resto troca */
static GkJ *gkj_merge(GkA *a, const GkJ *x, const GkJ *y) {
    if (y->t != 'o' || !x || x->t != 'o') return gkj_copy(a, y);
    GkJ *o = gkj_new(a, 'o');
    for (const GkJ *k = x->kid; k; k = k->next) { const GkJ *n = gkj_get(y, k->key); if (n && !n->t) continue; gkj_put(o, k->key, n ? gkj_merge(a, k, n) : gkj_copy(a, k), a); }
    for (const GkJ *k = y->kid; k; k = k->next) if (k->t && !gkj_get(x, k->key)) gkj_put(o, k->key, gkj_copy(a, k), a);
    return o;
}

typedef struct { const char *p, *begin; const char *err; int depth; GkA *a; } GkJP;
static void gkj_ws(GkJP *p) { while (*p->p == ' ' || *p->p == '\n' || *p->p == '\t' || *p->p == '\r') p->p++; }
static char *gkj_text(GkJP *p) {
    const char *e = ++p->p; size_t n = 0;
    while (*e && *e != '"') { if (*e == '\\' && e[1]) e++; e++; n++; }
    if (!*e) { p->err = "a text is not closed"; return NULL; }
    char *o = gk_new(p->a, (size_t)(e - p->p) + 1); size_t k = 0;
    for (const char *c = p->p; c < e; c++) {
        if ((unsigned char)*c < 32) { p->err = "a text has a line break"; return NULL; }
        if (*c != '\\') { o[k++] = *c; continue; }
        c++;
        if (*c == 'n') o[k++] = '\n';
        else if (*c == 't') o[k++] = '\t';
        else if (*c == 'r' || *c == 'b' || *c == 'f') o[k++] = ' ';
        else if (*c == '"' || *c == '\\' || *c == '/') o[k++] = *c;
        else if (*c == 'u') {
            unsigned u = 0; int i;
            for (i = 1; i <= 4 && c + i < e && isxdigit((unsigned char)c[i]); i++) u = u * 16 + (unsigned)(c[i] <= '9' ? c[i] - '0' : (c[i] | 32) - 'a' + 10);
            if (i != 5) { p->err = "bad \\u in a text"; return NULL; }
            c += 4;
            if (u >= 0xD800 && u < 0xDC00 && c + 6 < e && c[1] == '\\' && c[2] == 'u') { unsigned l = (unsigned)strtoul((char[5]){c[3], c[4], c[5], c[6], 0}, NULL, 16); if (l >= 0xDC00 && l < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); c += 6; } }
            if (u == 0 || (u >= 0xD800 && u < 0xE000)) { p->err = "bad \\u in a text"; return NULL; }
            if (u < 0x80) o[k++] = (char)u;
            else if (u < 0x800) { o[k++] = (char)(0xC0 | u >> 6); o[k++] = (char)(0x80 | (u & 63)); }
            else if (u < 0x10000) { o[k++] = (char)(0xE0 | u >> 12); o[k++] = (char)(0x80 | (u >> 6 & 63)); o[k++] = (char)(0x80 | (u & 63)); }
            else { o[k++] = (char)(0xF0 | u >> 18); o[k++] = (char)(0x80 | (u >> 12 & 63)); o[k++] = (char)(0x80 | (u >> 6 & 63)); o[k++] = (char)(0x80 | (u & 63)); }
        } else { p->err = "bad escape in a text"; return NULL; }
    }
    p->p = e + 1; return o;
}
static GkJ *gkj_val(GkJP *p) {
    if (++p->depth > 40) { p->err = "too many levels"; return NULL; }
    gkj_ws(p); GkJ *v = NULL; const char c = *p->p;
    if (c == '{' || c == '[') {
        v = gkj_new(p->a, c == '{' ? 'o' : 'a'); p->p++; gkj_ws(p);
        if (*p->p == (c == '{' ? '}' : ']')) { p->p++; p->depth--; return v; }
        for (;;) {
            char *k = NULL; gkj_ws(p);
            if (c == '{') {
                if (*p->p != '"') { p->err = "expected a key in quotes"; return NULL; }
                if (!(k = gkj_text(p))) return NULL;
                gkj_ws(p); if (*p->p != ':') { p->err = "expected ':' after the key"; return NULL; }
                p->p++;
            }
            GkJ *x = gkj_val(p); if (!x) return NULL;
            gkj_put(v, k, x, p->a); gkj_ws(p);
            if (*p->p == ',') { p->p++; continue; }
            if (*p->p == (c == '{' ? '}' : ']')) { p->p++; break; }
            p->err = c == '{' ? "expected ',' or '}'" : "expected ',' or ']'"; return NULL;
        }
    } else if (c == '"') { char *s = gkj_text(p); if (!s) return NULL; v = gkj_new(p->a, 's'); v->s = s; }
    else if (!strncmp(p->p, "true", 4)) { v = gkj_new(p->a, 'b'); v->d = 1; p->p += 4; }
    else if (!strncmp(p->p, "false", 5)) { v = gkj_new(p->a, 'b'); p->p += 5; }
    else if (!strncmp(p->p, "null", 4)) { v = gkj_new(p->a, 0); p->p += 4; }
    else if (c == '-' || (c >= '0' && c <= '9')) { char *e; v = gkj_num(p->a, strtod(p->p, &e)); p->p = e; if (!(v->d > -1e12 && v->d < 1e12)) { p->err = "number too large"; return NULL; } }
    else { p->err = c ? "unexpected character" : "the text ends too early"; return NULL; }
    p->depth--; return v;
}
static GkJ *gkj_parse(GkA *a, const char *s, char *err, size_t cap) {
    GkJP p = {s, s, NULL, 0, a}; GkJ *v = gkj_val(&p);
    if (v) { gkj_ws(&p); if (*p.p) { p.err = "text after the end"; v = NULL; } }
    if (!v) { int line = 1; for (const char *c = s; c < p.p && *c; c++) line += *c == '\n'; snprintf(err, cap, "JSON line %d: %s near '%.20s'", line, p.err ? p.err : "bad value", p.p); }
    return v;
}

typedef struct { char *p; size_t n, cap; } GkS;
static void gks_put(GkS *s, const char *t, size_t n) {
    if (s->n + n + 1 > s->cap) { s->cap = (s->n + n + 1) * 2 + 256; s->p = realloc(s->p, s->cap); if (!s->p) { fprintf(stderr, "studio: out of memory\n"); abort(); } }
    memcpy(s->p + s->n, t, n); s->n += n; s->p[s->n] = 0;
}
static void gks_f(GkS *s, const char *f, ...) __attribute__((format(printf, 2, 3)));
static void gks_f(GkS *s, const char *f, ...) {
    char b[2048]; va_list v; va_start(v, f); const int n = vsnprintf(b, sizeof b, f, v); va_end(v);
    if (n > 0) gks_put(s, b, (size_t)n < sizeof b ? (size_t)n : sizeof b - 1);
}
static void gks_quote(GkS *s, const char *t) {
    gks_put(s, "\"", 1);
    for (; *t; t++) {
        if (*t == '"' || *t == '\\') { gks_put(s, "\\", 1); gks_put(s, t, 1); }
        else if (*t == '\n') gks_put(s, "\\n", 2);
        else if (*t == '\t') gks_put(s, "\\t", 2);
        else if (*t == '<') gks_put(s, "\\u003c", 6);      /* o JSON entra num script da pagina */
        else gks_put(s, t, 1);
    }
    gks_put(s, "\"", 1);
}
/* indent < 0 = numa linha so; com recuo, objetos pequenos ficam numa linha */
static int gkj_small(const GkJ *v) { int n = 0; for (const GkJ *k = v->kid; k; k = k->next) { if (k->kid && (k->t == 'o' || k->kid->t == 'a' || k->kid->t == 'o')) return 0; n += k->t == 's' ? (int)strlen(k->s) + 8 : k->kid ? 6 * gkj_len(k) + 8 : 12; } return n < 150; }
static void gkj_write(GkS *s, const GkJ *v, int indent) {
    if (!v || !v->t) gks_f(s, "null");
    else if (v->t == 'b') gks_f(s, v->d ? "true" : "false");
    else if (v->t == 's') gks_quote(s, v->s);
    else if (v->t == 'n') { if (v->d == floor(v->d)) gks_f(s, "%.0f", v->d == 0 ? 0.0 : v->d); else gks_f(s, "%.10g", v->d); }
    else {
        const int flat = indent < 0 || gkj_small(v);
        gks_put(s, v->t == 'o' ? "{" : "[", 1);
        for (const GkJ *k = v->kid; k; k = k->next) {
            if (!flat) gks_f(s, "\n%*s", indent + 2, "");
            if (v->t == 'o') { gks_quote(s, k->key); gks_f(s, flat && indent < 0 ? ":" : ": "); }
            gkj_write(s, k, flat ? -1 : indent + 2);
            if (k->next) gks_f(s, flat && indent >= 0 ? ", " : ",");
        }
        if (!flat) gks_f(s, "\n%*s", indent, "");
        gks_put(s, v->t == 'o' ? "}" : "]", 1);
    }
}
