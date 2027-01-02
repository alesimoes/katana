/* ---------- studio/json.c: arvore JSON pequena do estudio: ler, mesclar (RFC 7386), escrever ----------
 * O leitor do MCP (mcp_get) so percorre texto; aqui e preciso mudar e gravar a descricao do jogo, na ordem em que o modelo escreveu. */
#include "studio/asked.c"
enum { SJ_NULL, SJ_BOOL, SJ_NUM, SJ_STR, SJ_ARR, SJ_OBJ };
typedef struct StJ { int t; double n; char *s, *k; struct StJ *kid, *last, *next; } StJ;      /* k: chave, se for membro de objeto */
typedef struct { const char *p, *b, *end; int depth; char err[200]; } StJp;

static StJ *sj_new(int t) { StJ *j = calloc(1, sizeof *j); if (!j) abort(); j->t = t; return j; }
static char *sj_dup(const char *s) { const size_t n = strlen(s) + 1; char *o = malloc(n); if (!o) abort(); memcpy(o, s, n); return o; }
static void sj_free(StJ *j) { while (j) { StJ *n = j->next; sj_free(j->kid); free(j->s); free(j->k); free(j); j = n; } }
static void sj_push(StJ *o, StJ *v) { v->next = NULL; if (o->last) o->last->next = v; else o->kid = v; o->last = v; }
static StJ *sj_get(const StJ *o, const char *k) { if (!o || o->t != SJ_OBJ) return NULL; for (StJ *c = o->kid; c; c = c->next) if (!strcmp(c->k, k)) { asked_got(k); return c; } return NULL; }
static void sj_del(StJ *o, const char *k) {
    StJ *prev = NULL;
    for (StJ *c = o->kid; c; prev = c, c = c->next) if (!strcmp(c->k, k)) {
        if (prev) prev->next = c->next; else o->kid = c->next;
        if (o->last == c) o->last = prev;
        c->next = NULL; sj_free(c); return;
    }
}
static void sj_set(StJ *o, const char *k, StJ *v) {      /* troca no lugar, ou acrescenta no fim */
    char *kk = sj_dup(k); free(v->k); v->k = kk;
    StJ *prev = NULL;
    for (StJ *c = o->kid; c; prev = c, c = c->next) if (!strcmp(c->k, kk)) {
        v->next = c->next; if (prev) prev->next = v; else o->kid = v;
        if (o->last == c) o->last = v;
        c->next = NULL; sj_free(c); return;
    }
    sj_push(o, v);
}
static StJ *sj_num(double n) { StJ *j = sj_new(SJ_NUM); j->n = n; return j; }
static StJ *sj_str(const char *s) { StJ *j = sj_new(SJ_STR); j->s = sj_dup(s); return j; }
static StJ *sj_bool(int b) { StJ *j = sj_new(SJ_BOOL); j->n = b != 0; return j; }
static StJ *sj_copy(const StJ *j) {
    StJ *o = sj_new(j->t); o->n = j->n; if (j->s) o->s = sj_dup(j->s); if (j->k) o->k = sj_dup(j->k);
    for (const StJ *c = j->kid; c; c = c->next) sj_push(o, sj_copy(c));
    return o;
}
static double sj_d(const StJ *o, const char *k, double def) { const StJ *v = sj_get(o, k); return v && (v->t == SJ_NUM || v->t == SJ_BOOL) ? v->n : def; }
static const char *sj_s(const StJ *o, const char *k, const char *def) { const StJ *v = sj_get(o, k); return v && v->t == SJ_STR ? v->s : def; }
static const StJ *sj_at(const StJ *a, long i) { if (!a || a->t != SJ_ARR || i < 0) return NULL; const StJ *c = a->kid; while (c && i--) c = c->next; return c; }
static long sj_len(const StJ *a) { long n = 0; if (a) for (const StJ *c = a->kid; c; c = c->next) n++; return n; }

static void sj_ws(StJp *p) { while (p->p < p->end && strchr(" \t\r\n", *p->p) && *p->p) p->p++; }
static StJ *sj_fail(StJp *p, const char *m) {
    if (!p->err[0]) { char near_[32]; int n = 0; for (const char *q = p->p; q < p->end && n < 24; q++) near_[n++] = (unsigned char)*q < 32 ? ' ' : *q; near_[n] = 0;
        snprintf(p->err, sizeof p->err, "%s at character %ld%s%s%s", m, (long)(p->p - p->b) + 1, n ? ", near `" : " (the end of the text)", near_, n ? "`" : ""); }
    return NULL;
}
static int sj_hex4(StJp *p) { int v = 0; if (p->end - p->p < 4) return -1; for (int i = 0; i < 4; i++) { const int c = (unsigned char)p->p[i], d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d < 0) return -1; v = v * 16 + d; } p->p += 4; return v; }
static char *sj_text(StJp *p) {
    char *o = malloc((size_t)(p->end - p->p) + 1); if (!o) abort();
    size_t n = 0; p->p++;
    while (p->p < p->end && *p->p != '"') {
        int c = (unsigned char)*p->p++;
        if (c != '\\') { o[n++] = (char)c; continue; }
        if (p->p >= p->end) break;
        c = (unsigned char)*p->p++;
        if (c == 'n') o[n++] = '\n'; else if (c == 't') o[n++] = '\t'; else if (c == 'r') o[n++] = '\r'; else if (c == 'b') o[n++] = '\b'; else if (c == 'f') o[n++] = '\f';
        else if (c == 'u') {
            int u = sj_hex4(p); if (u < 0) { free(o); sj_fail(p, "bad \\u escape"); return NULL; }
            if (u >= 0xd800 && u < 0xdc00 && p->end - p->p > 6 && p->p[0] == '\\' && p->p[1] == 'u') { p->p += 2; const int l = sj_hex4(p); u = l >= 0xdc00 && l < 0xe000 ? 0x10000 + ((u - 0xd800) << 10) + (l - 0xdc00) : 0xfffd; }
            if (u == 0) u = 0xfffd;
            if (u < 0x80) o[n++] = (char)u;
            else if (u < 0x800) { o[n++] = (char)(0xc0 | u >> 6); o[n++] = (char)(0x80 | (u & 63)); }
            else if (u < 0x10000) { o[n++] = (char)(0xe0 | u >> 12); o[n++] = (char)(0x80 | (u >> 6 & 63)); o[n++] = (char)(0x80 | (u & 63)); }
            else { o[n++] = (char)(0xf0 | u >> 18); o[n++] = (char)(0x80 | (u >> 12 & 63)); o[n++] = (char)(0x80 | (u >> 6 & 63)); o[n++] = (char)(0x80 | (u & 63)); }
        } else o[n++] = (char)c;
    }
    if (p->p >= p->end) { free(o); sj_fail(p, "a text without its closing quote"); return NULL; }
    p->p++; o[n] = 0;
    return o;
}
static StJ *sj_val(StJp *p) {
    sj_ws(p); if (p->p >= p->end) return sj_fail(p, "a value is missing");
    const char c = *p->p;
    if (c == '{' || c == '[') {
        const char close = c == '{' ? '}' : ']'; StJ *o = sj_new(c == '{' ? SJ_OBJ : SJ_ARR);
        if (++p->depth > 64) { sj_free(o); return sj_fail(p, "nested too deep"); }
        p->p++; sj_ws(p);
        if (p->p < p->end && *p->p == close) { p->p++; p->depth--; return o; }
        for (;;) {
            char *k = NULL; sj_ws(p);
            if (c == '{') {
                if (p->p >= p->end || *p->p != '"') { sj_free(o); return sj_fail(p, "a key in double quotes is expected"); }
                k = sj_text(p); if (!k) { sj_free(o); return NULL; }
                sj_ws(p); if (p->p >= p->end || *p->p != ':') { free(k); sj_free(o); return sj_fail(p, "`:` is expected after the key"); }
                p->p++;
            }
            StJ *v = sj_val(p); if (!v) { free(k); sj_free(o); return NULL; }
            if (k) { sj_set(o, k, v); free(k); } else sj_push(o, v);
            sj_ws(p);
            if (p->p < p->end && *p->p == ',') { p->p++; continue; }
            if (p->p < p->end && *p->p == close) { p->p++; p->depth--; return o; }
            sj_free(o); return sj_fail(p, c == '{' ? "`,` or `}` is expected" : "`,` or `]` is expected");
        }
    }
    if (c == '"') { char *s = sj_text(p); if (!s) return NULL; StJ *j = sj_new(SJ_STR); j->s = s; return j; }
    const size_t left = (size_t)(p->end - p->p);
    if (left >= 4 && !memcmp(p->p, "true", 4)) { p->p += 4; return sj_bool(1); }
    if (left >= 5 && !memcmp(p->p, "false", 5)) { p->p += 5; return sj_bool(0); }
    if (left >= 4 && !memcmp(p->p, "null", 4)) { p->p += 4; return sj_new(SJ_NULL); }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char t[64]; size_t n = 0; while (n < left && n < 63 && strchr("+-.eE0123456789", p->p[n]) && p->p[n]) { t[n] = p->p[n]; n++; }
        t[n] = 0; char *e; const double v = strtod(t, &e); if (*e || !(v < 1e300 && v > -1e300)) return sj_fail(p, "bad number");
        p->p += n; return sj_num(v);
    }
    return sj_fail(p, "a value is expected");
}
static StJ *sj_parse(const char *s, size_t n, char *err, size_t cap) {
    StJp p = {s, s, s + n, 0, ""}; StJ *j = sj_val(&p);
    if (j) { while (p.p < p.end && (!*p.p || strchr(" \t\r\n", *p.p))) p.p++; if (p.p < p.end) { sj_free(j); j = NULL; sj_fail(&p, "text after the end"); } }
    if (!j && err) snprintf(err, cap, "%s", p.err);
    return j;
}
/* mescla: chave com null apaga, objeto dentro de objeto mescla, o resto troca */
static void sj_merge(StJ *to, const StJ *patch) {
    for (const StJ *c = patch->kid; c; c = c->next) {
        StJ *o = sj_get(to, c->k);
        if (c->t == SJ_NULL) sj_del(to, c->k);
        else if (c->t == SJ_OBJ) { if (!o || o->t != SJ_OBJ) { sj_set(to, c->k, sj_new(SJ_OBJ)); o = sj_get(to, c->k); } sj_merge(o, c); }
        else sj_set(to, c->k, sj_copy(c));
    }
}
typedef struct { char *p; size_t n, cap; } StB;
static void sb_add(StB *b, const void *s, size_t n) { if (b->n + n + 1 > b->cap) { b->cap = (b->cap + n) * 2 + 256; b->p = realloc(b->p, b->cap); if (!b->p) abort(); } if (n) memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0; }
static void sb_s(StB *b, const char *s) { sb_add(b, s, strlen(s)); }
__attribute__((format(printf, 2, 3))) static void sb_f(StB *b, const char *f, ...) {
    va_list a; va_start(a, f); char t[1024]; const int n = vsnprintf(t, sizeof t, f, a); va_end(a); if (n < 0) return; if ((size_t)n < sizeof t) { sb_add(b, t, (size_t)n); return; }
    char *l = xalloc((size_t)n + 1, 1); va_start(a, f); vsnprintf(l, (size_t)n + 1, f, a); va_end(a); sb_add(b, l, (size_t)n); free(l); }
static void sj_quote(StB *b, const char *s) {
    sb_s(b, "\"");
    for (; *s; s++) { const unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') { sb_f(b, "\\%c", c); } else if (c == '\n') sb_s(b, "\\n"); else if (c < 32 || c == '<') sb_f(b, "\\u%04x", c); else sb_add(b, s, 1); }
    sb_s(b, "\"");
}
/* ind < 0: numa linha so. Objeto que cabe em 100 colunas fica numa linha */
static void sj_write(StB *b, const StJ *j, int ind) {
    if (j->t == SJ_NULL) sb_s(b, "null");
    else if (j->t == SJ_BOOL) sb_s(b, j->n ? "true" : "false");
    else if (j->t == SJ_NUM) sb_f(b, "%.10g", j->n);
    else if (j->t == SJ_STR) sj_quote(b, j->s);
    else {
        const int obj = j->t == SJ_OBJ;
        if (ind >= 0) { StB t = {0}; sj_write(&t, j, -1); const int fits = ind > 0 && t.n <= 100; if (fits) sb_add(b, t.p, t.n); free(t.p); if (fits) return; }
        sb_s(b, obj ? "{" : "[");
        for (const StJ *c = j->kid; c; c = c->next) {
            if (ind >= 0) sb_f(b, "\n%*s", ind + 2, "");
            if (obj) { sj_quote(b, c->k); sb_s(b, ind >= 0 ? ": " : ":"); }
            sj_write(b, c, ind < 0 ? -1 : ind + 2);
            if (c->next) sb_s(b, ind >= 0 ? "," : ",");
        }
        if (ind >= 0 && j->kid) sb_f(b, "\n%*s", ind, "");
        sb_s(b, obj ? "}" : "]");
    }
}

/* ---- arquivos ---- */
/* a copia para distancia numero k de um modelo: <modelo>_lod<k>.glb ao lado dele. O arquivo com os movimentos chama-se X_live.glb ou X-live.glb, e as
 * copias, X_lod1.glb: o nome sem isso tambem vale. 1 = existe */
static int stu_far(const char *glb, int k, char *o, size_t cap) {
    size_t n = strlen(glb); if (n < 5 || strcmp(glb + n - 4, ".glb") || n > 4000) return 0; n -= 4; snprintf(o, cap, "%.*s_lod%d.glb", (int)n, glb, k); if (!access(o, R_OK)) return 1;
    if (n < 6 || (strncmp(glb + n - 5, "_live", 5) && strncmp(glb + n - 5, "-live", 5))) return 0; snprintf(o, cap, "%.*s_lod%d.glb", (int)n - 5, glb, k); return !access(o, R_OK);
}
static char *stu_slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    StB b = {0}; char t[65536]; size_t k; sb_add(&b, "", 0);
    while ((k = fread(t, 1, sizeof t, f)) > 0) { sb_add(&b, t, k); if (b.n > (size_t)4095 << 20) break; }
    fclose(f); if (n) *n = b.n;
    return b.p;
}
static int stu_save(const char *path, const void *p, size_t n) {      /* cria as pastas; troca por rename, para uma interrupcao nao deixar meio arquivo */
    char t[4600]; if (strlen(path) > 4500) return 0;
    snprintf(t, sizeof t, "%s", path);
    for (char *q = t + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(t, 0777); *q = '/'; }
    snprintf(t, sizeof t, "%s.tmp%d", path, (int)getpid());
    FILE *f = fopen(t, "wb"); if (!f) return 0;
    const int ok = fwrite(p, 1, n, f) == n;
    if (fclose(f) != 0 || !ok || rename(t, path) != 0) { remove(t); return 0; }
    return 1;
}
/* gerador com semente (splitmix64), o mesmo em toda maquina */
static uint64_t stu_rand(uint64_t *s) { uint64_t z = (*s += 0x9e3779b97f4a7c15ull); z = (z ^ z >> 30) * 0xbf58476d1ce4e5b9ull; z = (z ^ z >> 27) * 0x94d049bb133111ebull; return z ^ z >> 31; }
static int stu_ri(uint64_t *s, int n) { return n > 0 ? (int)(stu_rand(s) % (uint64_t)n) : 0; }
static uint64_t stu_hash(const void *p, size_t n) { const uint8_t *b = p; uint64_t h = 1469598103934665603ull; while (n--) h = (h ^ *b++) * 1099511628211ull; return h; }
