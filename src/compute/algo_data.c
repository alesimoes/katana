/* ---------- compute/algo_data.c: leitura dos dados do RunAlgorithm ----------
 * Numeros sao decimais exatos em ponto fixo (10^-9) num __int128: somas de pesos e valores nao arredondam.
 * Acima de 9 casas decimais ou de 1e18 em modulo o dado e recusado (nunca truncado em silencio).
 * Todo texto ou numero da entrada vira um AlItem: o texto original e, se for numero, o valor exato. */
typedef __int128 AlNum;
#define AL_SCALE ((AlNum)1000000000)
#define AL_MAXITEMS 200000
#define AL_INF ((AlNum)1 << 120)

typedef struct { char *s; AlNum v; int isnum; } AlItem;
typedef struct { const char *a, *z; } AlSpan;          /* um valor JSON cru: a..z */

typedef struct {
    char *out; size_t cap, n; int cut;
    char err[400];
    void **mem; int nmem, cmem;          /* tudo o que foi alocado neste pedido */
    long off, lim;                        /* pagina das listas de saida */
} Al;

static void *al_keep(Al *al, void *p) {
    if (al->nmem == al->cmem) { al->cmem = al->cmem ? al->cmem * 2 : 256; al->mem = realloc(al->mem, (size_t)al->cmem * sizeof *al->mem); }
    al->mem[al->nmem++] = p; return p;
}
static void *al_alloc(Al *al, size_t n, size_t sz) { return al_keep(al, calloc(n ? n : 1, sz ? sz : 1)); }
static void al_release(Al *al) { for (int i = 0; i < al->nmem; i++) free(al->mem[i]); free(al->mem); al->mem = NULL; al->nmem = al->cmem = 0; }

static void al_p(Al *al, const char *fmt, ...) {
    if (al->cut) return;
    va_list ap; va_start(ap, fmt);
    const int w = vsnprintf(al->out + al->n, al->cap - al->n, fmt, ap);
    va_end(ap);
    if (w < 0 || (size_t)w >= al->cap - al->n) {
        static const char note[] = "\n[output cut: use offset/limit]";
        if (al->cap > sizeof note) memcpy(al->out + al->cap - sizeof note, note, sizeof note);
        al->cut = 1; return;
    }
    al->n += (size_t)w;
}
static int al_fail(Al *al, const char *fmt, ...) {
    if (!al->err[0]) { va_list ap; va_start(ap, fmt); vsnprintf(al->err, sizeof al->err, fmt, ap); va_end(ap); }
    return 0;
}

/* decimal exato do texto [s, s+n): 1 = ok, 0 = nao e numero, -1 = numero fora do que se representa sem perda */
static int al_parse_num(const char *s, size_t n, AlNum *out) {
    size_t i = 0; int neg = 0;
    if (i < n && (s[i] == '-' || s[i] == '+')) neg = s[i++] == '-';
    char dig[64]; int nd = 0, frac = 0, seen = 0, dot = 0, lost = 0;
    for (; i < n; i++) {
        if (isdigit((unsigned char)s[i])) {
            seen = 1;
            if (nd == 0 && s[i] == '0') { if (dot) frac++; continue; }
            if (nd < 60) dig[nd++] = s[i]; else { if (s[i] != '0') lost = 1; if (!dot) frac--; continue; }
            if (dot) frac++;
        } else if (s[i] == '.' && !dot) dot = 1;
        else break;
    }
    if (!seen) return 0;
    long ex = 0;
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        int eneg = 0; i++;
        if (i < n && (s[i] == '-' || s[i] == '+')) eneg = s[i++] == '-';
        if (i >= n || !isdigit((unsigned char)s[i])) return 0;
        for (; i < n && isdigit((unsigned char)s[i]); i++) if (ex < 100000) ex = ex * 10 + (s[i] - '0');
        if (eneg) ex = -ex;
    }
    if (i != n) return 0;
    while (nd && dig[nd - 1] == '0') { nd--; frac--; }
    if (!nd) { *out = 0; return 1; }
    const long scale = ex - frac;                      /* valor = digitos * 10^scale */
    if (lost || scale < -9 || nd + scale > 19) return -1;
    AlNum v = 0;
    for (int k = 0; k < nd; k++) v = v * 10 + (dig[k] - '0');
    for (long k = 0; k < scale + 9; k++) v *= 10;
    if (v > (AlNum)1000000000000000000LL * AL_SCALE) return -1;
    *out = neg ? -v : v;
    return 1;
}
/* escreve o decimal exato em b */
static const char *al_fmt(AlNum v, char *b, size_t cap) {
    const int neg = v < 0; unsigned __int128 u = neg ? (unsigned __int128)(-v) : (unsigned __int128)v;
    unsigned __int128 ip = u / (unsigned)1000000000; unsigned fp = (unsigned)(u % (unsigned)1000000000);
    char d[48]; int n = 0;
    do { d[n++] = (char)('0' + (int)(ip % 10)); ip /= 10; } while (ip && n < 45);
    size_t o = 0;
    if (neg && cap > 1) b[o++] = '-';
    while (n && o + 1 < cap) b[o++] = d[--n];
    if (fp && o + 11 < cap) {
        char f[16]; snprintf(f, sizeof f, "%09u", fp);
        int l = 9; while (l && f[l - 1] == '0') l--;
        b[o++] = '.'; memcpy(b + o, f, (size_t)l); o += (size_t)l;
    }
    b[o] = 0; return b;
}
static void al_num(Al *al, AlNum v) { char b[64]; al_p(al, "%s", al_fmt(v, b, sizeof b)); }

/* ---- acesso ao JSON ---- */
static AlSpan al_trim(AlSpan s) {
    while (s.a < s.z && isspace((unsigned char)*s.a)) s.a++;
    while (s.z > s.a && isspace((unsigned char)s.z[-1])) s.z--;
    return s;
}
/* valor da chave no primeiro nivel do objeto o */
static int al_get(AlSpan o, const char *key, AlSpan *v) {
    const char *p = o.a, *end = o.z; const size_t kl = strlen(key);
    if (!p || p >= end || *p != '{') return 0;
    for (p++;;) {
        while (p < end && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= end || *p != '"') return 0;
        const char *ks = p + 1, *ke = ct_skip(p, end);
        if (!ke) return 0;
        p = ke;
        while (p < end && (isspace((unsigned char)*p) || *p == ':')) p++;
        const char *e = ct_skip(p, end); if (!e) return 0;
        if ((size_t)(ke - 1 - ks) == kl && !memcmp(ks, key, kl)) { v->a = p; v->z = e; return !(e - p == 4 && !memcmp(p, "null", 4)); }
        p = e;
    }
}
/* proximo elemento de um array; *p comeca em NULL */
static int al_next(AlSpan arr, const char **p, AlSpan *el) {
    const char *q = *p ? *p : arr.a + 1;
    while (q < arr.z && (isspace((unsigned char)*q) || *q == ',')) q++;
    if (q >= arr.z || *q == ']') return 0;
    const char *e = ct_skip(q, arr.z); if (!e || e == q) return 0;
    el->a = q; el->z = e; *p = e; return 1;
}
static int al_count(Al *al, AlSpan arr) {
    const char *p = NULL; AlSpan el; int n = 0;
    while (al_next(arr, &p, &el)) if (++n > AL_MAXITEMS) { al_fail(al, "too many items (limit %d)", AL_MAXITEMS); return -1; }
    return n;
}
/* valor simples (texto ou numero) para AlItem */
static int al_item(Al *al, AlSpan v, AlItem *it) {
    if (v.a >= v.z || *v.a == '{' || *v.a == '[') return al_fail(al, "expected a number or a string, got: %.60s", v.a);
    size_t len = 0;
    if (*v.a == '"') { it->s = al_keep(al, ct_unquote(v.a, v.z, &len)); it->isnum = 0; it->v = 0; return 1; }
    len = (size_t)(v.z - v.a);
    it->s = al_alloc(al, len + 1, 1); memcpy(it->s, v.a, len);
    const int r = al_parse_num(v.a, len, &it->v);
    if (r < 0) return al_fail(al, "number %.40s cannot be kept exactly (at most 9 decimal places, magnitude 1e18)", it->s);
    it->isnum = r == 1;
    return 1;
}
/* numero obrigatorio (aceita entre aspas) */
static int al_tonum(Al *al, AlSpan v, AlNum *out, const char *what) {
    v = al_trim(v);
    if (v.z - v.a >= 2 && *v.a == '"') { v.a++; v.z--; }
    const int r = v.z > v.a ? al_parse_num(v.a, (size_t)(v.z - v.a), out) : 0;
    if (r < 0) return al_fail(al, "%s: number cannot be kept exactly (at most 9 decimal places, magnitude 1e18)", what);
    if (!r) return al_fail(al, "%s must be a number, got: %.*s", what, (int)(v.z - v.a > 40 ? 40 : v.z - v.a), v.a);
    return 1;
}
static int al_need(Al *al, AlSpan in, const char *key, AlSpan *v) {
    return al_get(in, key, v) ? 1 : al_fail(al, "missing input.%s", key);
}
static int al_need_array(Al *al, AlSpan in, const char *key, AlSpan *v) {
    if (!al_need(al, in, key, v)) return 0;
    return *v->a == '[' ? 1 : al_fail(al, "input.%s must be an array", key);
}
/* array de valores simples */
static int al_items(Al *al, AlSpan in, const char *key, AlItem **out, int *n) {
    AlSpan arr, el; const char *p = NULL;
    if (!al_need_array(al, in, key, &arr)) return 0;
    const int c = al_count(al, arr); if (c < 0) return 0;
    AlItem *it = al_alloc(al, (size_t)c, sizeof *it); int k = 0;
    while (al_next(arr, &p, &el)) if (!al_item(al, el, &it[k++])) return 0;
    *out = it; *n = k; return 1;
}
/* array de numeros; inteiros exigidos com ints (saida ja dividida por AL_SCALE) */
static int al_nums(Al *al, AlSpan in, const char *key, AlNum **out, int *n) {
    AlSpan arr, el; const char *p = NULL;
    if (!al_need_array(al, in, key, &arr)) return 0;
    const int c = al_count(al, arr); if (c < 0) return 0;
    AlNum *v = al_alloc(al, (size_t)c, sizeof *v); int k = 0;
    while (al_next(arr, &p, &el)) if (!al_tonum(al, el, &v[k++], key)) return 0;
    *out = v; *n = k; return 1;
}
static int al_int(Al *al, AlSpan in, const char *key, long long *out) {
    AlSpan v; AlNum x;
    if (!al_need(al, in, key, &v) || !al_tonum(al, v, &x, key)) return 0;
    if (x % AL_SCALE) return al_fail(al, "input.%s must be an integer", key);
    *out = (long long)(x / AL_SCALE); return 1;
}
static int al_flag(AlSpan in, const char *key) {
    AlSpan v; if (!al_get(in, key, &v)) return 0;
    if (*v.a == '"') v.a++;
    return *v.a == 't' || *v.a == 'T' || *v.a == '1';
}
static char *al_text(Al *al, AlSpan in, const char *key) {
    AlSpan v; AlItem it;
    if (!al_need(al, in, key, &v) || !al_item(al, v, &it)) return NULL;
    return it.s;
}
/* ordem total: numeros (por valor) antes de textos (por bytes, que em UTF-8 e a ordem dos code points) */
static int al_cmp(const AlItem *x, const AlItem *y) {
    if (x->isnum != y->isnum) return x->isnum ? -1 : 1;
    if (x->isnum) return x->v < y->v ? -1 : x->v > y->v;
    return strcmp(x->s, y->s);
}
static int al_qcmp(const void *a, const void *b) { return al_cmp(a, b); }
static int al_numcmp(const void *a, const void *b) { const AlNum x = *(const AlNum *)a, y = *(const AlNum *)b; return x < y ? -1 : x > y; }
static void al_item_out(Al *al, const AlItem *it) {
    if (it->isnum) al_p(al, "%s", it->s);
    else {
        al_p(al, "\"");
        for (const char *p = it->s; *p && !al->cut; p++) {
            if (*p == '"' || *p == '\\') al_p(al, "\\%c", *p);
            else if (*p == '\n') al_p(al, "\\n");
            else if ((unsigned char)*p < 32) al_p(al, "\\u%04x", (unsigned char)*p);
            else al_p(al, "%c", *p);
        }
        al_p(al, "\"");
    }
}
/* janela [off, off+lim) de uma lista de n: devolve o fim e anota quando ha mais */
static long al_page(const Al *al, long n, long *from) {
    *from = al->off < n ? al->off : n;
    return *from + al->lim < n ? *from + al->lim : n;
}
static void al_more(Al *al, long from, long to, long n) {
    if (from > 0 || to < n) al_p(al, "\n[items %ld..%ld of %ld; use offset/limit for the rest]", from, to - 1, n);
}
