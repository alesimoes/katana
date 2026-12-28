/* ---------- studio/mat/core.c: base do modulo de materiais (docs/studio/materials.md) ----------
 * Prefixo mtl_ / Mtl em tudo. Do resto do katana usa so: compute/cybase.c e deflate.c (CyBuf, zlib, CRC) e vision/ (leitura de imagem).
 * Aqui: erro, memoria, linhas em paralelo, sorteio por hash, arvore JSON e gravacao de PNG.
 * Memoria: tudo sai de mtl_alloc e fica numa lista; a entrada do modulo (mtl_make) solta a lista no fim, com erro ou sem. Falta de
 * memoria volta para a entrada por longjmp (o contrato proibe encerrar o processo). So a thread que entrou aloca. */
#ifndef _WIN32
#include <pthread.h>
#include <unistd.h>
#endif
#include <stdarg.h>
#include <errno.h>
#include <setjmp.h>
#include <sys/stat.h>
#define MTL_PI 3.14159265358979323846
#define MTL_MAX_SIDE 4096

static char g_mtl_err[300], g_mtl_next[200];
static int mtl_fail(const char *f, ...) {      /* guarda a primeira causa; sempre 0 */
    if (g_mtl_err[0]) return 0;
    va_list a; va_start(a, f); vsnprintf(g_mtl_err, sizeof g_mtl_err, f, a); va_end(a);
    return 0;
}
static int mtl_next(const char *f, ...) {      /* a proxima acao concreta para o erro; sempre 0 */
    if (g_mtl_next[0]) return 0;
    va_list a; va_start(a, f); vsnprintf(g_mtl_next, sizeof g_mtl_next, f, a); va_end(a);
    return 0;
}
typedef struct MtlMem { struct MtlMem *prev, *next; size_t pad[2]; } MtlMem;
static MtlMem g_mtl_mem = { &g_mtl_mem, &g_mtl_mem, {0, 0} };
static jmp_buf g_mtl_jmp; static int g_mtl_jmp_on;
static void *mtl_alloc(size_t n) {
    MtlMem *m = n < SIZE_MAX / 2 ? calloc(n + sizeof(MtlMem) + 1, 1) : NULL;
    if (!m) {
        mtl_fail("out of memory (%zu MB more were needed)", n >> 20); mtl_next("use a smaller texture, like \"px\":512");
        if (g_mtl_jmp_on) longjmp(g_mtl_jmp, 1);
        abort();      /* so em teste, fora da entrada */
    }
    m->next = &g_mtl_mem; m->prev = g_mtl_mem.prev; m->prev->next = m; g_mtl_mem.prev = m;
    return m + 1;
}
static void mtl_free(void *p) { if (!p) return; MtlMem *m = (MtlMem *)p - 1; m->prev->next = m->next; m->next->prev = m->prev; free(m); }
static void mtl_free_all(void) { while (g_mtl_mem.next != &g_mtl_mem) mtl_free(g_mtl_mem.next + 1); }
static char *mtl_dup(const char *s, size_t n) { char *d = mtl_alloc(n + 1); memcpy(d, s, n); return d; }
static void mtl_pf(CyBuf *b, const char *f, ...) {      /* printf no fim de um CyBuf */
    char t[2048]; va_list a; va_start(a, f); int n = vsnprintf(t, sizeof t, f, a); va_end(a);
    if (n < 0) return;
    cy_add(b, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}
static float mtl_sat(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static double mtl_smooth(double a, double b, double x) { if (b <= a) return x >= b; x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float mtl_lin(float s) { return s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f); }
static float mtl_srgb(float l) { return l <= 0 ? 0 : l >= 1 ? 1 : l <= 0.0031308f ? l * 12.92f : 1.055f * powf(l, 1 / 2.4f) - 0.055f; }

/* sorteio sem estado: o mesmo ponto da sempre o mesmo valor, em qualquer ordem e tamanho de imagem */
static uint32_t mtl_h(uint32_t x, uint32_t y, uint32_t s) {
    uint32_t h = s * 0x9E3779B1u + 0x7F4A7C15u; h ^= x * 0x85EBCA77u; h = (h << 13 | h >> 19) * 0xC2B2AE3Du; h ^= y * 0x27D4EB2Fu; h = (h << 17 | h >> 15) * 0x165667B1u;
    h ^= h >> 15; h *= 0x85EBCA77u; h ^= h >> 13; h *= 0xC2B2AE3Du; h ^= h >> 16;
    return h;
}
static float mtl_r(uint32_t x, uint32_t y, uint32_t s) { return (float)(mtl_h(x, y, s) >> 8) * (1.0f / 16777216.0f); }
static uint32_t mtl_hstr(const char *s) { uint32_t h = 2166136261u; while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return h; }
static int mtl_mod(int a, int n) { a %= n; return a < 0 ? a + n : a; }

/* ---- linhas em paralelo: blocos tirados de um contador; o resultado nao depende do numero de threads ---- */
typedef void (*MtlRowFn)(void *ctx, int y0, int y1);
typedef struct { MtlRowFn fn; void *ctx; int h, step, next; } MtlPar;
static int g_mtl_threads;      /* 0 = automatico (ate 8) */
static void *mtl_par_run(void *p) {
    MtlPar *r = p;
    for (;;) {
        const int y = __sync_fetch_and_add(&r->next, r->step);
        if (y >= r->h) return NULL;
        r->fn(r->ctx, y, y + r->step < r->h ? y + r->step : r->h);
    }
}
static void mtl_rows(MtlRowFn fn, void *ctx, int h, int step) {
    MtlPar r = { fn, ctx, h, step, 0 };
#ifdef _WIN32
    mtl_par_run(&r);
#else
    int nt = g_mtl_threads;
    if (nt <= 0) { const long c = sysconf(_SC_NPROCESSORS_ONLN); nt = c > 8 ? 8 : c < 1 ? 1 : (int)c; }
    if (nt > 32) nt = 32;
    if (nt > (h + step - 1) / step) nt = (h + step - 1) / step;
    pthread_t t[32]; int n = 0;
    for (; n < nt - 1; n++) if (pthread_create(&t[n], NULL, mtl_par_run, &r)) break;
    mtl_par_run(&r);
    for (int i = 0; i < n; i++) pthread_join(t[i], NULL);
#endif
}

/* ---- arvore JSON: os textos e numeros ficam crus (como no arquivo), para reescrever um GLB sem mudar o que nao e nosso ---- */
typedef struct MtlJ { char t; char *k, *s; struct MtlJ *c, *last, *next; } MtlJ;      /* t: o a s n(numero) l(true, false, null) */
static MtlJ *mtl_jnew(char t, const char *s, size_t n) { MtlJ *j = mtl_alloc(sizeof *j); j->t = t; if (s) j->s = mtl_dup(s, n); return j; }
static MtlJ *mtl_jadd(MtlJ *p, const char *k, MtlJ *v) {      /* poe v no fim de p (objeto: com a chave k) */
    if (k) v->k = mtl_dup(k, strlen(k));
    if (p->last) p->last->next = v; else p->c = v;
    p->last = v; return v;
}
static MtlJ *mtl_jget(const MtlJ *o, const char *k) { if (!o || o->t != 'o') return NULL; for (MtlJ *c = o->c; c; c = c->next) if (!strcmp(c->k, k)) return c; return NULL; }
static MtlJ *mtl_jat(const MtlJ *a, int i) { if (!a || i < 0) return NULL; MtlJ *c = a->c; while (c && i--) c = c->next; return c; }
static int mtl_jlen(const MtlJ *a) { int n = 0; for (const MtlJ *c = a ? a->c : NULL; c; c = c->next) n++; return n; }
static double mtl_jval(const MtlJ *v, double d) {      /* aceita o numero entre aspas (chamadas em XML) */
    if (!v || !v->s || !v->s[0]) return d;
    char *e; const double x = strtod(v->s, &e);
    if (e == v->s) return !strcmp(v->s, "true") ? 1 : !strcmp(v->s, "false") ? 0 : d;
    return x > -1e15 && x < 1e15 ? x : d;
}
static double mtl_jnum(const MtlJ *o, const char *k, double d) { return mtl_jval(mtl_jget(o, k), d); }
static void mtl_unesc(char *s) {      /* no lugar */
    char *o = s;
    while (*s) {
        if (*s != '\\' || !s[1]) { *o++ = *s++; continue; }
        s++;
        if (*s == 'u') {
            unsigned c = 0; int i = 1; for (; i <= 4 && isxdigit((unsigned char)s[i]); i++) c = c * 16 + (unsigned)(isdigit((unsigned char)s[i]) ? s[i] - '0' : (s[i] | 32) - 'a' + 10);
            s += i; if (c < 0x80) *o++ = (char)(c ? c : ' '); else if (c < 0x800) { *o++ = (char)(0xC0 | c >> 6); *o++ = (char)(0x80 | (c & 63)); } else { *o++ = (char)(0xE0 | c >> 12); *o++ = (char)(0x80 | (c >> 6 & 63)); *o++ = (char)(0x80 | (c & 63)); }
            continue;
        }
        *o++ = *s == 'n' ? '\n' : *s == 't' ? '\t' : *s == 'r' ? '\r' : *s == 'b' ? '\b' : *s == 'f' ? '\f' : *s; s++;
    }
    *o = 0;
}
/* texto do campo k, ja sem escapes, em memoria nova; NULL se nao ha. Numero tambem serve (vira texto) */
static char *mtl_jtext(const MtlJ *v) {
    if (!v || !v->s || (v->t != 's' && v->t != 'n')) return NULL;
    char *s = mtl_dup(v->s, strlen(v->s)); if (v->t == 's') mtl_unesc(s); return s;
}
static char *mtl_jstr(const MtlJ *o, const char *k) { return mtl_jtext(mtl_jget(o, k)); }
static void mtl_jw(const char **p, const char *e) { while (*p < e && isspace((unsigned char)**p)) (*p)++; }
static MtlJ *mtl_jparse1(const char **p, const char *e, int depth) {
    mtl_jw(p, e);
    if (*p >= e || depth > 64) return NULL;
    const char c = **p;
    if (c == '{' || c == '[') {
        MtlJ *o = mtl_jnew(c == '{' ? 'o' : 'a', NULL, 0); const char end = c == '{' ? '}' : ']';
        (*p)++; mtl_jw(p, e);
        if (*p < e && **p == end) { (*p)++; return o; }
        for (;;) {
            char *k = NULL;
            if (c == '{') {
                MtlJ *kj = mtl_jparse1(p, e, depth + 1);
                if (!kj || kj->t != 's') return NULL;
                k = kj->s;
                mtl_jw(p, e); if (*p >= e || **p != ':') return NULL;
                (*p)++;
            }
            MtlJ *v = mtl_jparse1(p, e, depth + 1); if (!v) return NULL;
            v->k = k; mtl_jadd(o, NULL, v);
            mtl_jw(p, e); if (*p >= e) return NULL;
            if (**p == ',') { (*p)++; continue; }
            if (**p != end) return NULL;
            (*p)++; return o;
        }
    }
    if (c == '"') {
        const char *s = ++*p; while (*p < e && **p != '"') *p += **p == '\\' && *p + 1 < e ? 2 : 1;
        if (*p >= e) return NULL;
        return mtl_jnew('s', s, (size_t)((*p)++ - s));
    }
    const char *s = *p; while (*p < e && (isalnum((unsigned char)**p) || (**p && strchr("+-.", **p)))) (*p)++;
    if (*p == s) return NULL;
    return mtl_jnew(isalpha((unsigned char)*s) ? 'l' : 'n', s, (size_t)(*p - s));
}
static MtlJ *mtl_jparse(const char *s, size_t n) {
    const char *p = s, *e = s + n; MtlJ *j = mtl_jparse1(&p, e, 0);
    mtl_jw(&p, e); return j && p < e && *p ? NULL : j;
}
static void mtl_jput(CyBuf *b, const MtlJ *j) {
    if (j->t == 's') { cy_put(b, '"'); cy_str(b, j->s); cy_put(b, '"'); return; }
    if (j->t != 'o' && j->t != 'a') { cy_str(b, j->s); return; }
    cy_put(b, j->t == 'o' ? '{' : '[');
    for (const MtlJ *c = j->c; c; c = c->next) {
        if (j->t == 'o') { cy_put(b, '"'); cy_str(b, c->k); cy_str(b, "\":"); }
        mtl_jput(b, c); if (c->next) cy_put(b, ',');
    }
    cy_put(b, j->t == 'o' ? '}' : ']');
}
static void mtl_esc(CyBuf *b, const char *s) {      /* texto entre aspas, com escapes */
    cy_put(b, '"');
    for (; *s; s++) { if (*s == '"' || *s == '\\') { cy_put(b, '\\'); cy_put(b, (uint8_t)*s); } else if (*s == '\n') cy_str(b, "\\n"); else if ((uint8_t)*s < 32) mtl_pf(b, "\\u%04x", *s); else cy_put(b, (uint8_t)*s); }
    cy_put(b, '"');
}

/* ---- arquivos ---- */
static uint8_t *mtl_read(const char *path, size_t max, size_t *n) {
    struct stat st; FILE *f = stat(path, &st) == 0 && S_ISREG(st.st_mode) ? fopen(path, "rb") : NULL;
    if (!f) { mtl_fail("cannot read the file %.200s", path); return NULL; }
    if ((uint64_t)st.st_size > max) { fclose(f); mtl_fail("%.200s is larger than %zu MB", path, max >> 20); return NULL; }
    uint8_t *p = mtl_alloc((size_t)st.st_size + 1); *n = fread(p, 1, (size_t)st.st_size, f); fclose(f);
    return p;
}
static int mtl_write(const char *path, const void *p, size_t n) {      /* grava ao lado e troca: um erro no meio nao estraga o arquivo que havia */
    char t[1400]; if (strlen(path) > 1300) return mtl_fail("the path is too long");
    snprintf(t, sizeof t, "%s.part", path);
    FILE *f = fopen(t, "wb"); if (!f) return mtl_fail("cannot write %.200s: %s", path, strerror(errno));
    int ok = fwrite(p, 1, n, f) == n; if (fclose(f)) ok = 0;
#ifdef _WIN32
    if (ok) remove(path);
#endif
    if (!ok || rename(t, path)) { remove(t); return mtl_fail("cannot write %.200s (disk full?)", path); }
    return 1;
}

/* ---- PNG de 8 ou 16 bits, 1, 3 ou 4 canais; filtro por linha pela menor soma de diferencas. Roda em varias threads: nao usa mtl_alloc ---- */
static void mtl_chunk(CyBuf *o, const char *ty, const uint8_t *p, size_t n) {
    uint8_t b[4]; cy_w32be(b, (uint32_t)n); cy_add(o, b, 4);
    const size_t at = o->n; cy_add(o, ty, 4); cy_add(o, p, n);
    cy_w32be(b, cy_crc32(0, o->p + at, n + 4, 0xEDB88320u)); cy_add(o, b, 4);
}
static void mtl_png(CyBuf *o, const uint8_t *px, int w, int h, int ch, int bits) {      /* 16 bits: ja em big-endian */
    const size_t bpp = (size_t)ch * (size_t)bits / 8, row = (size_t)w * bpp;
    CyBuf rb = {0}, tb = {0}, zb = {0};
    uint8_t *raw = cy_room(&rb, (row + 1) * (size_t)h), *t = cy_room(&tb, row * 5), *zero = cy_room(&zb, row); memset(zero, 0, row);
    for (int y = 0; y < h; y++) {
        const uint8_t *c = px + row * (size_t)y, *u = y ? c - row : zero; int best = 0; uint64_t bs = UINT64_MAX;
        for (int f = 0; f < 5; f++) {
            uint8_t *d = t + row * (size_t)f; uint64_t s = 0;
            for (size_t i = 0; i < row; i++) {
                const int a = i >= bpp ? c[i - bpp] : 0, b = u[i], q = i >= bpp ? u[i - bpp] : 0; int pr = 0;
                if (f == 1) pr = a; else if (f == 2) pr = b; else if (f == 3) pr = (a + b) / 2;
                else if (f == 4) { const int p = a + b - q, pa = abs(p - a), pb = abs(p - b), pc = abs(p - q); pr = pa <= pb && pa <= pc ? a : pb <= pc ? b : q; }
                d[i] = (uint8_t)(c[i] - pr); s += d[i] < 128 ? d[i] : 256u - d[i];
            }
            if (s < bs) { bs = s; best = f; }
        }
        raw[(row + 1) * (size_t)y] = (uint8_t)best; memcpy(raw + (row + 1) * (size_t)y + 1, t + row * (size_t)best, row);
    }
    uint8_t ih[13]; cy_w32be(ih, (uint32_t)w); cy_w32be(ih + 4, (uint32_t)h); ih[8] = (uint8_t)bits; ih[9] = ch == 1 ? 0 : ch == 3 ? 2 : 6; ih[10] = ih[11] = ih[12] = 0;
    CyBuf z = {0}; cy_compress(&z, raw, (row + 1) * (size_t)h, CYZ_ZLIB);
    cy_add(o, "\x89PNG\r\n\x1a\n", 8); mtl_chunk(o, "IHDR", ih, 13); mtl_chunk(o, "IDAT", z.p, z.n); mtl_chunk(o, "IEND", (const uint8_t *)"", 0);
    cy_free(&z); cy_free(&rb); cy_free(&tb); cy_free(&zb);
}

/* ---- imagem de trabalho: 1 ou 3 canais em ponto flutuante; one = valor unico (constante) ---- */
typedef struct { int w, h, ch, one; float *p; } MtlBuf;
static void mtl_bfree(MtlBuf *b) { mtl_free(b->p); memset(b, 0, sizeof *b); }
static void mtl_bnew(MtlBuf *b, int w, int h, int ch) { b->w = w; b->h = h; b->ch = ch; b->one = 0; b->p = mtl_alloc((size_t)w * (size_t)h * (size_t)ch * sizeof(float)); }
static inline float mtl_at(const MtlBuf *b, size_t i, int c) { return b->p[(b->one ? 0 : i * (size_t)b->ch) + (size_t)(b->ch == 3 ? c : 0)]; }
/* leitura entre pontos, dando a volta nas bordas; x e y em pontos (centro do ponto i = i) */
static float mtl_bil(const MtlBuf *b, double x, double y, int c) {
    if (b->one) return mtl_at(b, 0, c);
    const double fx = floor(x), fy = floor(y); const float tx = (float)(x - fx), ty = (float)(y - fy);
    const int x0 = mtl_mod((int)fx, b->w), y0 = mtl_mod((int)fy, b->h), x1 = x0 + 1 < b->w ? x0 + 1 : 0, y1 = y0 + 1 < b->h ? y0 + 1 : 0; const size_t W = (size_t)b->w;
    const float a = mtl_at(b, W * (size_t)y0 + (size_t)x0, c), d = mtl_at(b, W * (size_t)y0 + (size_t)x1, c), e = mtl_at(b, W * (size_t)y1 + (size_t)x0, c), f = mtl_at(b, W * (size_t)y1 + (size_t)x1, c);
    return (a + (d - a) * tx) * (1 - ty) + (e + (f - e) * tx) * ty;
}
/* borrado quase gaussiano (tres medias moveis), dando a volta ou, com clamp, repetindo a borda; sigma em pontos */
typedef struct { const float *s; float *d; int w, h, ch, r, clamp; } MtlBox;
static inline size_t mtl_ix(const MtlBox *b, int i) { return (size_t)(b->clamp ? (i < 0 ? 0 : i >= b->w ? b->w - 1 : i) : mtl_mod(i, b->w)) * (size_t)b->ch; }
static void mtl_boxh(void *q, int y0, int y1) {      /* media na linha e saida transposta: duas chamadas borram os dois eixos */
    const MtlBox *b = q; const int w = b->w, c = b->ch; const double inv = 1.0 / (2 * b->r + 1);
    for (int y = y0; y < y1; y++) for (int k = 0; k < c; k++) {
        const float *s = b->s + (size_t)y * (size_t)w * (size_t)c + k; double sum = 0;
        for (int i = -b->r; i <= b->r; i++) sum += s[mtl_ix(b, i)];
        for (int x = 0; x < w; x++) { b->d[((size_t)x * (size_t)b->h + (size_t)y) * (size_t)c + (size_t)k] = (float)(sum * inv); sum += s[mtl_ix(b, x + b->r + 1)] - s[mtl_ix(b, x - b->r)]; }
    }
}
static void mtl_blur(MtlBuf *b, double sigma, int clamp) {
    int r = (int)(sqrt(sigma * sigma * 4 + 1) * 0.5);      /* tres medias de raio r: variancia = r(r+1) */
    if (b->one || r < 1) return;
    if (r > 2 * b->w) r = 2 * b->w;
    float *t = mtl_alloc((size_t)b->w * (size_t)b->h * (size_t)b->ch * sizeof(float));
    for (int i = 0; i < 3; i++) {
        MtlBox a = { b->p, t, b->w, b->h, b->ch, r, clamp }, d = { t, b->p, b->h, b->w, b->ch, r, clamp };
        mtl_rows(mtl_boxh, &a, b->h, 16); mtl_rows(mtl_boxh, &d, b->w, 16);
    }
    mtl_free(t);
}
