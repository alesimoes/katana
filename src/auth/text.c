/* ---------- auth/text.c: codificacoes e leitura estrita de JSON ----------
 * Dado de autenticacao tem UMA leitura possivel: base64url sem preenchimento, espaco ou bits perdidos; JSON sem chave repetida, sem texto
 * depois do fim, sem \u0000 e com UTF-8 valido. Duas partes que leem o mesmo token de jeitos diferentes e uma falha por si so. */
static const char AU_B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static const char AU_B32[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
static void au_benc(AuB *o, const uint8_t *p, size_t n, const char *al, int bits) {
    unsigned a = 0; int k = 0;
    for (size_t i = 0; i < n; i++) { a = (a << 8 | p[i]) & 0xffff; k += 8; while (k >= bits) { k -= bits; au_put(o, (uint8_t)al[a >> k & ((1u << bits) - 1)]); } }
    if (k) au_put(o, (uint8_t)al[a << (bits - k) & ((1u << bits) - 1)]);
}
static int au_bdec(AuB *o, const char *p, size_t n, const char *al, int bits) {
    unsigned a = 0; int k = 0;
    for (size_t i = 0; i < n; i++) {
        const char *q = p[i] ? strchr(al, p[i]) : NULL; if (!q) return 0;
        a = (a << bits | (unsigned)(q - al)) & 0xffff; k += bits;
        if (k >= 8) { k -= 8; au_put(o, a >> k & 255); }
    }
    return k < bits && !(a & ((1u << k) - 1));
}
static void au_b64u(AuB *o, const void *p, size_t n) { au_benc(o, p, n, AU_B64, 6); }
static int au_b64u_dec(AuB *o, const char *p, size_t n) { return au_bdec(o, p, n, AU_B64, 6); }
static int au_b64_any(AuB *o, const char *p, size_t n) {      /* PEM: alfabeto comum, com quebras e preenchimento no fim */
    AuB t = {0}; int eq = 0, ok = 1;
    for (size_t i = 0; i < n; i++) { char c = p[i]; if (isspace((unsigned char)c)) continue; if (c == '=') { eq++; continue; } if (eq || c == '-' || c == '_') ok = 0; au_put(&t, (uint8_t)(c == '+' ? '-' : c == '/' ? '_' : c)); }
    ok = ok && eq <= 2 && (t.n + (size_t)eq) % 4 == 0 && au_b64u_dec(o, (char *)t.p, t.n);
    au_free(&t); return ok;
}
static int au_b32_dec(AuB *o, const char *s) {      /* segredo de OTP digitado: aceita minusculas, espacos, hifens e '=' no fim */
    AuB t = {0}; int eq = 0, ok = 1;
    for (; *s; s++) { if (*s == ' ' || *s == '-') continue; if (*s == '=') { eq = 1; continue; } if (eq) ok = 0; au_put(&t, (unsigned)toupper((unsigned char)*s)); }
    ok = ok && t.n && au_bdec(o, (char *)t.p, t.n, AU_B32, 5);
    au_free(&t); return ok;
}
static void au_hex(AuB *o, const uint8_t *p, size_t n) { for (size_t i = 0; i < n; i++) au_fmt(o, "%02x", p[i]); }
static int au_hex_dec(AuB *o, const char *s) {
    size_t n = strlen(s); if (n & 1) return 0;
    for (size_t i = 0; i < n; i++) if (!isxdigit((unsigned char)s[i])) return 0;
    for (; *s; s += 2) { char t[3] = { s[0], s[1], 0 }; au_put(o, (unsigned)strtoul(t, NULL, 16)); }
    return 1;
}
static const char AU_B58[] = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
static int au_b58(AuB *o, const uint8_t *p, size_t n, int dec) {      /* dec=0: bytes -> letras; quadratico, entrada curta */
    uint8_t d[400] = {0}; size_t len = 0, z = 0; const unsigned from = dec ? 58 : 256, to = dec ? 256 : 58;
    if (n > 200) return 0;
    while (z < n && p[z] == (dec ? '1' : 0)) z++;
    for (size_t i = z; i < n; i++) {
        unsigned c = p[i];
        if (dec) { const char *q = c ? strchr(AU_B58, (int)c) : NULL; if (!q) return 0; c = (unsigned)(q - AU_B58); }
        for (size_t j = 0; j < len; j++) { c += d[j] * from; d[j] = (uint8_t)(c % to); c /= to; }
        while (c) { d[len++] = (uint8_t)(c % to); c /= to; }
    }
    for (size_t i = 0; i < z; i++) au_put(o, dec ? 0 : '1');
    while (len) { len--; au_put(o, dec ? d[len] : (uint8_t)AU_B58[d[len]]); }
    return 1;
}
static int au_utf8(const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n;) {
        const unsigned c = p[i]; const int k = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        if (!k || i + (size_t)k > n) return 0;
        unsigned v = k == 1 ? c : c & (0x7Fu >> k);
        for (int j = 1; j < k; j++) { if ((p[i + (size_t)j] & 0xC0) != 0x80) return 0; v = v << 6 | (p[i + (size_t)j] & 0x3F); }
        if ((k == 3 && (v < 0x800 || (v >= 0xD800 && v < 0xE000))) || (k == 4 && (v < 0x10000 || v > 0x10FFFF))) return 0;
        i += (size_t)k;
    }
    return 1;
}

/* ---- JSON ---- */
enum { AJ_NULL, AJ_BOOL, AJ_NUM, AJ_STR, AJ_ARR, AJ_OBJ };
typedef struct AuJ { int t; char *key, *s; double num; int64_t i; int isint; const char *raw; size_t rawn; struct AuJ *kid, *next; } AuJ;      /* raw: o trecho original */
typedef struct { const char *p, *e; char *err; int depth; } AuJp;
static void au_jfree(AuJ *j) { while (j) { AuJ *n = j->next; au_jfree(j->kid); free(j->key); if (j->s) { au_wipe(j->s, strlen(j->s)); free(j->s); } free(j); j = n; } }
static void au_jws(AuJp *x) { while (x->p < x->e && (*x->p == ' ' || *x->p == '\t' || *x->p == '\n' || *x->p == '\r')) x->p++; }
static int au_jhex(AuJp *x, unsigned *v) {
    *v = 0; if (x->e - x->p < 4) return 0;
    for (int i = 0; i < 4; i++) { const int c = (unsigned char)*x->p++; if (!isxdigit(c)) return 0; *v = *v << 4 | (unsigned)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10); }
    return 1;
}
static char *au_jstr(AuJp *x) {
    AuB b = {0}; au_room(&b, 0); x->p++;
    while (x->p < x->e && *x->p != '"') {
        unsigned c = (unsigned char)*x->p++;
        if (c < 32) goto bad;
        if (c != '\\') { au_put(&b, c); continue; }
        if (x->p >= x->e) goto bad;
        c = (unsigned char)*x->p++;
        const char *m = strchr("\"\\/bfnrt", (int)c);
        if (c && m) { au_put(&b, (uint8_t)"\"\\/\b\f\n\r\t"[m - "\"\\/bfnrt"]); continue; }
        unsigned v, w;
        if (c != 'u' || !au_jhex(x, &v) || !v) goto bad;                    /* \u0000 cortaria o texto em C */
        if (v >= 0xD800 && v < 0xE000) { if (v >= 0xDC00 || x->e - x->p < 6 || x->p[0] != '\\' || x->p[1] != 'u') goto bad; x->p += 2; if (!au_jhex(x, &w) || w < 0xDC00 || w > 0xDFFF) goto bad; v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00); }
        if (v < 0x80) au_put(&b, v); else if (v < 0x800) { au_put(&b, 0xC0 | v >> 6); au_put(&b, 0x80 | (v & 63)); }
        else if (v < 0x10000) { au_put(&b, 0xE0 | v >> 12); au_put(&b, 0x80 | (v >> 6 & 63)); au_put(&b, 0x80 | (v & 63)); }
        else { au_put(&b, 0xF0 | v >> 18); au_put(&b, 0x80 | (v >> 12 & 63)); au_put(&b, 0x80 | (v >> 6 & 63)); au_put(&b, 0x80 | (v & 63)); }
    }
    if (x->p < x->e) { x->p++; return (char *)b.p; }
bad: au_free(&b); return NULL;
}
static AuJ *au_jval(AuJp *x) {
    au_jws(x); if (x->p >= x->e || x->depth > 32) return NULL;
    AuJ *j = calloc(1, sizeof *j); if (!j) die("sem memoria");
    j->raw = x->p; const char c = *x->p;
    if (c == '{' || c == '[') {
        const char end = c == '{' ? '}' : ']'; AuJ **tail = &j->kid; j->t = c == '{' ? AJ_OBJ : AJ_ARR; x->p++; x->depth++; au_jws(x);
        if (x->p < x->e && *x->p == end) x->p++;
        else for (;;) {
            char *k = NULL; au_jws(x);
            if (c == '{') {
                if (x->p >= x->e || *x->p != '"' || !(k = au_jstr(x))) goto bad;
                for (AuJ *o = j->kid; o; o = o->next) if (!strcmp(o->key, k)) { au_fail(x->err, "duplicate JSON key \"%.40s\"", k); free(k); goto bad; }
                au_jws(x); if (x->p >= x->e || *x->p++ != ':') { free(k); goto bad; }
            }
            AuJ *v = au_jval(x); if (!v) { free(k); goto bad; }
            v->key = k; *tail = v; tail = &v->next; au_jws(x);
            if (x->p >= x->e) goto bad;
            const char d = *x->p++; if (d == end) break;
            if (d != ',') goto bad;
        }
        x->depth--;
    } else if (c == '"') { j->t = AJ_STR; if (!(j->s = au_jstr(x))) goto bad; }
    else if (c == '-' || isdigit((unsigned char)c)) {
        const char *s = x->p; char t[64]; j->t = AJ_NUM; j->isint = 1;
        if (*s == '-') s++;
        if (s >= x->e || !isdigit((unsigned char)*s) || (*s == '0' && s + 1 < x->e && isdigit((unsigned char)s[1]))) goto bad;
        while (s < x->e && isdigit((unsigned char)*s)) s++;
        if (s < x->e && *s == '.') { j->isint = 0; if (++s >= x->e || !isdigit((unsigned char)*s)) goto bad; while (s < x->e && isdigit((unsigned char)*s)) s++; }
        if (s < x->e && (*s | 32) == 'e') { j->isint = 0; s++; if (s < x->e && (*s == '+' || *s == '-')) s++; if (s >= x->e || !isdigit((unsigned char)*s)) goto bad; while (s < x->e && isdigit((unsigned char)*s)) s++; }
        const size_t l = (size_t)(s - x->p); if (l >= sizeof t) goto bad;
        memcpy(t, x->p, l); t[l] = 0; j->num = strtod(t, NULL); if (j->num > 1e300 || j->num < -1e300) goto bad;
        if (j->num > 9e15 || j->num < -9e15) j->isint = 0;
        j->i = j->num > 9e18 ? INT64_MAX : j->num < -9e18 ? INT64_MIN : j->isint ? strtoll(t, NULL, 10) : (int64_t)j->num; x->p = s;
    } else {
        static const char *const w[3] = { "null", "true", "false" }; int k = 0;
        while (k < 3 && !((size_t)(x->e - x->p) >= strlen(w[k]) && !memcmp(x->p, w[k], strlen(w[k])))) k++;
        if (k == 3) goto bad;
        j->t = k ? AJ_BOOL : AJ_NULL; j->i = k == 1; x->p += strlen(w[k]);
    }
    j->rawn = (size_t)(x->p - j->raw); return j;
bad: au_jfree(j); return NULL;
}
/* o texto precisa viver enquanto a arvore viver (raw aponta para ele) */
static AuJ *au_jparse(const char *s, size_t n, char *err) {
    AuJp x = { s, s + n, err, 0 }; if (err) err[0] = 0;
    if (n > 1u << 20 || memchr(s, 0, n) || !au_utf8((const uint8_t *)s, n)) { au_fail(err, "not valid UTF-8 JSON (or over 1 MB)"); return NULL; }
    AuJ *j = au_jval(&x); au_jws(&x);
    if (j && x.p != x.e) { au_jfree(j); j = NULL; }
    if (!j && err && !err[0]) au_fail(err, "malformed JSON");
    return j;
}
static const AuJ *au_jget(const AuJ *o, const char *k) { if (o && o->t == AJ_OBJ) for (const AuJ *c = o->kid; c; c = c->next) if (!strcmp(c->key, k)) return c; return NULL; }
static const char *au_jgets(const AuJ *o, const char *k) { const AuJ *v = au_jget(o, k); return v && v->t == AJ_STR ? v->s : NULL; }
static int au_jbool(const AuJ *o, const char *k) { const AuJ *v = au_jget(o, k); return v && v->t == AJ_BOOL && v->i; }
static int64_t au_jint(const AuJ *o, const char *k, int64_t def) { const AuJ *v = au_jget(o, k); return v && v->t == AJ_NUM ? v->i : def; }
/* v e o texto s, ou uma lista que o contem */
static int au_jhas(const AuJ *v, const char *s) { if (!v) return 0; if (v->t == AJ_STR) return !strcmp(v->s, s); if (v->t == AJ_ARR) for (const AuJ *c = v->kid; c; c = c->next) if (c->t == AJ_STR && !strcmp(c->s, s)) return 1; return 0; }
static void au_jesc(AuB *o, const char *s) {
    au_put(o, '"');
    for (; *s; s++) { const unsigned c = (unsigned char)*s; if (c == '"' || c == '\\') { au_put(o, '\\'); au_put(o, c); } else if (c < 32) au_fmt(o, "\\u%04x", c); else au_put(o, c); }
    au_put(o, '"');
}
