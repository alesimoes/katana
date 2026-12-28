/* ---------- forensic/core.c: base da analise de arquivos (ferramenta Dissect, docs/forensic.md) ----------
 * Fonte (arquivo ou memoria), vista com limites, saida em campos com deslocamento, paginacao, orcamento de trabalho.
 *
 * Regras que valem para todo leitor deste modulo, porque a entrada pode ser hostil:
 *   - ninguem aponta para dentro do arquivo: toda leitura passa por bx_rd ou bx_u8..bx_u64, que conferem o limite. Fora do fim a leitura
 *     devolve zero e o tamanho lido diz quanto era de verdade;
 *   - o arquivo e lido com pread num cache pequeno (nada de mmap: um arquivo truncado durante a leitura mataria o processo);
 *   - toda alocacao passa por bx_alloc (teto de memoria) e todo laco guiado pelo arquivo passa por bx_tick (teto de tempo);
 *   - so leitura: a fonte abre O_RDONLY e nada neste modulo escreve no arquivo nem executa o que le.
 * Os leitores estruturados (bx_elf_*, bx_pe_*) nao dependem da saida: outros modulos podem usa-los direto (docs/forensic.md). */
#include <setjmp.h>
#include <stdarg.h>
#include <limits.h>
#include <time.h>
#include <fcntl.h>
#include <errno.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

#define BX_NONE   UINT64_MAX
#define BX_BLK    65536u
#define BX_NBLK   32
#define BX_MEMCAP ((size_t)256 << 20)      /* memoria viva de um pedido */
#define BX_CPU_S  15.0                     /* tempo de CPU de um pedido; o relogio de parede vale 4x */

/* ---- fonte e vista ---- */
typedef struct BxSrc {
    const uint8_t *mem; uint8_t *own;      /* fonte em memoria (own: liberar no fim) */
    uint64_t size; int fd; int ioerr;
    uint8_t *cache; uint64_t tag[BX_NBLK]; uint32_t len[BX_NBLK], use[BX_NBLK], clock; int last;
} BxSrc;
typedef struct { BxSrc *s; uint64_t base, n; } BxV;      /* pedaco [base, base+n) da fonte; os deslocamentos dos leitores sao relativos a ele */

static int bx_open_mem(BxSrc *s, const void *p, size_t n) { memset(s, 0, sizeof *s); s->fd = -1; s->mem = (const uint8_t *)p; s->size = n; return 1; }
static void bx_close(BxSrc *s) {
    if (s->fd >= 0) close(s->fd);
    free(s->cache); free(s->own); memset(s, 0, sizeof *s); s->fd = -1;
}
/* arquivo comum ou dispositivo de bloco; fila, soquete e dispositivo de caractere sao recusados (a leitura poderia nunca acabar) */
static int bx_open(BxSrc *s, const char *path, char *err, size_t cap) {
    memset(s, 0, sizeof *s); s->fd = -1;
    struct stat st;
#ifdef _WIN32
    s->fd = open(path, _O_RDONLY | _O_BINARY);
#else
    s->fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOCTTY);
#endif
    if (s->fd < 0) { snprintf(err, cap, "cannot open %.300s: %s", path, strerror(errno)); return 0; }
    if (fstat(s->fd, &st) != 0) { snprintf(err, cap, "cannot stat %.300s: %s", path, strerror(errno)); bx_close(s); return 0; }
    if (S_ISDIR(st.st_mode)) { snprintf(err, cap, "%.300s is a folder; give a file", path); bx_close(s); return 0; }
#ifdef _WIN32
    s->size = (uint64_t)_filelengthi64(s->fd);
#else
    if (S_ISBLK(st.st_mode)) { const off_t e = lseek(s->fd, 0, SEEK_END); s->size = e > 0 ? (uint64_t)e : 0; }
    else if (S_ISREG(st.st_mode)) s->size = (uint64_t)st.st_size;
    else { snprintf(err, cap, "%.300s is not a regular file or a disk (pipe, socket or character device)", path); bx_close(s); return 0; }
#endif
    s->cache = (uint8_t *)malloc((size_t)BX_BLK * BX_NBLK);
    if (!s->cache) { snprintf(err, cap, "out of memory"); bx_close(s); return 0; }
    for (int i = 0; i < BX_NBLK; i++) s->tag[i] = BX_NONE;
    return 1;
}
static BxV bx_all(BxSrc *s) { BxV v = { s, 0, s->size }; return v; }
static int bx_in(BxV v, uint64_t off, uint64_t n) { return off <= v.n && n <= v.n - off; }
/* pedaco de uma vista; o que passa do fim e cortado */
static BxV bx_sub(BxV v, uint64_t off, uint64_t n) {
    if (off > v.n) off = v.n;
    if (n > v.n - off) n = v.n - off;
    BxV r = { v.s, v.base + off, n }; return r;
}
static const uint8_t *bx_block(BxSrc *s, uint64_t b, uint32_t *len) {
    int k = s->last;
    if (s->tag[k] != b) {
        int old = 0; k = -1;
        for (int i = 0; i < BX_NBLK; i++) { if (s->tag[i] == b) { k = i; break; } if (s->use[i] < s->use[old]) old = i; }
        if (k < 0) {
            k = old; uint32_t got = 0; uint8_t *d = s->cache + (size_t)k * BX_BLK;
            while (got < BX_BLK) {
#ifdef _WIN32
                if (_lseeki64(s->fd, (long long)(b * BX_BLK + got), SEEK_SET) < 0) break;
                const int r = _read(s->fd, d + got, BX_BLK - got);
#else
                const ssize_t r = pread(s->fd, d + got, BX_BLK - got, (off_t)(b * BX_BLK + got));
                if (r < 0 && errno == EINTR) continue;
#endif
                if (r < 0) s->ioerr = errno;
                if (r <= 0) break;
                got += (uint32_t)r;
            }
            s->tag[k] = b; s->len[k] = got;
        }
        s->last = k;
    }
    s->use[k] = ++s->clock;
    *len = s->len[k];
    return s->cache + (size_t)k * BX_BLK;
}
/* copia ate n bytes a partir de off; devolve quantos vieram (o resto de buf fica zerado) */
static size_t bx_rd(BxV v, uint64_t off, void *buf, size_t n) {
    uint8_t *d = (uint8_t *)buf; size_t got = 0;
    const size_t want = off >= v.n ? 0 : v.n - off < n ? (size_t)(v.n - off) : n;
    uint64_t a = v.base + off;
    if (want && v.s->mem) { if (a < v.s->size) { got = v.s->size - a < want ? (size_t)(v.s->size - a) : want; memcpy(d, v.s->mem + a, got); } }
    else while (got < want) {
        uint32_t len; const uint8_t *b = bx_block(v.s, a / BX_BLK, &len);
        const uint32_t o = (uint32_t)(a % BX_BLK);
        if (o >= len) break;
        size_t k = len - o; if (k > want - got) k = want - got;
        memcpy(d + got, b + o, k); got += k; a += k;
    }
    if (got < n) memset(d + got, 0, n - got);
    return got;
}
static unsigned bx_u8(BxV v, uint64_t o) { uint8_t b[1]; bx_rd(v, o, b, 1); return b[0]; }
static unsigned bx_u16(BxV v, uint64_t o, int be) { uint8_t b[2]; bx_rd(v, o, b, 2); return be ? (unsigned)b[0] << 8 | b[1] : (unsigned)b[1] << 8 | b[0]; }
static uint32_t bx_u32(BxV v, uint64_t o, int be) {
    uint8_t b[4]; bx_rd(v, o, b, 4);
    return be ? (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3] : (uint32_t)b[3] << 24 | (uint32_t)b[2] << 16 | (uint32_t)b[1] << 8 | b[0];
}
static uint32_t bx_u24(BxV v, uint64_t o, int be) { uint8_t b[3]; bx_rd(v, o, b, 3); return be ? (uint32_t)b[0] << 16 | (uint32_t)b[1] << 8 | b[2] : (uint32_t)b[2] << 16 | (uint32_t)b[1] << 8 | b[0]; }
static uint64_t bx_u64(BxV v, uint64_t o, int be) { const uint64_t a = bx_u32(v, o, be), b = bx_u32(v, o + 4, be); return o > UINT64_MAX - 8 ? 0 : be ? a << 32 | b : b << 32 | a; }
static uint64_t bx_uw(BxV v, uint64_t o, int be, int w) { return w == 8 ? bx_u64(v, o, be) : w == 4 ? bx_u32(v, o, be) : w == 3 ? bx_u24(v, o, be) : w == 2 ? bx_u16(v, o, be) : bx_u8(v, o); }
static int bx_is(BxV v, uint64_t o, const void *m, size_t n) { uint8_t b[64]; return n <= sizeof b && bx_in(v, o, n) && bx_rd(v, o, b, n) == n && !memcmp(b, m, n); }

/* ---- o pedido: saida, pagina, orcamento, memoria ---- */
typedef struct BxBlk { struct BxBlk *prev, *next; size_t n, pad; } BxBlk;
typedef struct { uint64_t off, end; int name, claim; } BxReg;      /* trecho explicado por um leitor (acoes map e at) */
enum { BXM_PRINT, BXM_MAP, BXM_AT };
static struct BxCtx {
    char *out; size_t n, cap; int over;    /* saida */
    long from, limit, line, shown;         /* pagina */
    int more;                              /* parou com pagina cheia */
    int mode; const char *part;            /* o que mostrar */
    char grp[96]; int gon; long gmax, grow, gtotal, gprint, gmatch; int gopen;
    jmp_buf jb; int armed; char why[300];
    double t0; unsigned tick;
    BxBlk head; int init; size_t live;
    BxReg *reg; long nreg, creg; char **rname; int nname, cname; uint64_t at;
    int fail;                               /* why e um erro do pedido (argumento, descricao), nao um corte */
} g_bx;

static double bx_cpu(void) {
#ifdef _WIN32
    return (double)clock() / CLOCKS_PER_SEC;
#else
    struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return (double)t.tv_sec + t.tv_nsec * 1e-9;
#endif
}
static void bx_stop(const char *why) { if (!g_bx.armed) return; snprintf(g_bx.why, sizeof g_bx.why, "%s", why); longjmp(g_bx.jb, 1); }
static void bx_fail(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void bx_fail(const char *fmt, ...) { char l[300]; va_list ap; va_start(ap, fmt); vsnprintf(l, sizeof l, fmt, ap); va_end(ap); g_bx.fail = 1; bx_stop(l); }
static void bx_tick(void) {
    if ((++g_bx.tick & 1023u) || !g_bx.armed) return;
    if (bx_cpu() - g_bx.t0 > BX_CPU_S) bx_stop("time limit reached: narrow it with part, offset and size");
}
static void bx_list_init(void) { if (!g_bx.init) { g_bx.head.prev = g_bx.head.next = &g_bx.head; g_bx.init = 1; } }
/* memoria zerada, presa ao pedido: num corte (longjmp) o fim do pedido solta tudo. Fora de um pedido devolve NULL se faltar memoria */
static void *bx_alloc(size_t n) {
    bx_list_init();
    if (n > BX_MEMCAP || g_bx.live + n > BX_MEMCAP) { bx_stop("memory limit reached: the file asks for too much at once; narrow it with offset and size"); return NULL; }
    BxBlk *b = (BxBlk *)calloc(1, sizeof *b + n + 1);
    if (!b) { bx_stop("out of memory"); return NULL; }
    b->n = n; b->next = g_bx.head.next; b->prev = &g_bx.head; b->next->prev = b; g_bx.head.next = b; g_bx.live += n;
    return b + 1;
}
static void bx_free(void *p) { if (!p) return; BxBlk *b = (BxBlk *)p - 1; b->prev->next = b->next; b->next->prev = b->prev; g_bx.live -= b->n; free(b); }
static void bx_free_all(void) {
    bx_list_init();
    for (BxBlk *b = g_bx.head.next; b != &g_bx.head;) { BxBlk *x = b->next; free(b); b = x; }
    g_bx.head.prev = g_bx.head.next = &g_bx.head; g_bx.live = 0;
}
/* copia de um trecho do arquivo na memoria do pedido (no maximo max bytes); *got = quantos vieram */
static uint8_t *bx_dup(BxV v, uint64_t off, uint64_t n, size_t max, size_t *got) {
    if (off > v.n) off = v.n;
    if (n > v.n - off) n = v.n - off;
    if (n > max) n = max;
    uint8_t *p = (uint8_t *)bx_alloc((size_t)n + 1);
    *got = 0; if (!p) return NULL;
    *got = bx_rd(v, off, p, (size_t)n); return p;
}

/* ---- texto vindo do arquivo: nunca sai cru. Controles, bytes invalidos e marcas de direcao viram \xNN; UTF-8 valido passa ---- */
static size_t bx_esc(char *d, size_t cap, const uint8_t *s, size_t n) {
    size_t o = 0, i = 0;
    while (i < n) {
        const unsigned c = s[i]; int k = 1; unsigned cp = c;
        if (c >= 0xC2 && c < 0xF5) {
            k = c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; cp = c & (0x7Fu >> k);
            for (int j = 1; j < k; j++) { if (i + (size_t)j >= n || (s[i + (size_t)j] & 0xC0) != 0x80) { k = 0; break; } cp = cp << 6 | (s[i + (size_t)j] & 63u); }
            if (k == 3 && (cp < 0x800 || (cp >= 0xD800 && cp < 0xE000))) k = 0;
            if (k == 4 && (cp < 0x10000 || cp > 0x10FFFF)) k = 0;
            if (cp < 0xA0 || (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x2028 && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069) || cp == 0xFEFF || (cp >= 0xE0000 && cp < 0xE1000)) k = 0;
        } else if (c >= 0x80 || c < 0x20 || c == 0x7F) k = 0;
        if (o + 8 >= cap) { if (o + 4 < cap) { memcpy(d + o, "...", 3); o += 3; } break; }
        if (!k) { o += (size_t)snprintf(d + o, cap - o, c == '\n' ? "\\n" : c == '\t' ? "\\t" : c == '\r' ? "\\r" : c == 0 ? "\\0" : "\\x%02x", c); i++; }
        else { memcpy(d + o, s + i, (size_t)k); o += (size_t)k; i += (size_t)k; }
    }
    if (cap) d[o] = 0;
    return o;
}
static char *bx_tmp(void) { static char b[16][420]; static int k; k = (k + 1) & 15; b[k][0] = 0; return b[k]; }
/* texto de n bytes em off, escapado (acaba no primeiro zero se z) */
static const char *bx_sn(BxV v, uint64_t off, uint64_t n, int z) {
    uint8_t b[400]; size_t k = bx_rd(v, off, b, n < sizeof b ? (size_t)n : sizeof b);
    if (z) { const uint8_t *e = (const uint8_t *)memchr(b, 0, k); if (e) k = (size_t)(e - b); }
    char *d = bx_tmp(); bx_esc(d, 420, b, k); return d;
}
static const char *bx_sz(BxV v, uint64_t off) { return bx_sn(v, off, 400, 1); }
static uint64_t bx_slen(BxV v, uint64_t off, uint64_t max) {      /* bytes ate o zero (sem ele), no maximo max */
    uint8_t b[256]; uint64_t n = 0;
    while (n < max) { size_t k = bx_rd(v, off + n, b, sizeof b); if (k > max - n) k = (size_t)(max - n); if (!k) break; const uint8_t *e = (const uint8_t *)memchr(b, 0, k); if (e) return n + (uint64_t)(e - b); n += k; bx_tick(); }
    return n;
}
/* UTF-16 de nb bytes -> texto escapado */
static const char *bx_s16(BxV v, uint64_t off, uint64_t nb, int be) {
    uint8_t u[400]; size_t k = 0;
    for (uint64_t i = 0; i + 1 < nb && k + 4 < sizeof u && bx_in(v, off + i, 2); i += 2) {
        unsigned c = bx_u16(v, off + i, be); if (!c) break;
        if (c >= 0xD800 && c < 0xDC00) { const unsigned l = bx_u16(v, off + i + 2, be); if (l >= 0xDC00 && l < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (l - 0xDC00); i += 2; } }
        if (c < 0x80) u[k++] = (uint8_t)c;
        else if (c < 0x800) { u[k++] = (uint8_t)(0xC0 | c >> 6); u[k++] = (uint8_t)(0x80 | (c & 63)); }
        else if (c < 0x10000) { u[k++] = (uint8_t)(0xE0 | c >> 12); u[k++] = (uint8_t)(0x80 | (c >> 6 & 63)); u[k++] = (uint8_t)(0x80 | (c & 63)); }
        else { u[k++] = (uint8_t)(0xF0 | c >> 18); u[k++] = (uint8_t)(0x80 | (c >> 12 & 63)); u[k++] = (uint8_t)(0x80 | (c >> 6 & 63)); u[k++] = (uint8_t)(0x80 | (c & 63)); }
    }
    char *d = bx_tmp(); bx_esc(d, 420, u, k); return d;
}
static const char *bx_hexs(BxV v, uint64_t off, uint64_t n) {
    uint8_t b[64]; const size_t k = bx_rd(v, off, b, n < sizeof b ? (size_t)n : sizeof b); char *d = bx_tmp(); size_t o = 0;
    for (size_t i = 0; i < k; i++) o += (size_t)snprintf(d + o, 420 - o, "%02x", b[i]);
    if (n > k) snprintf(d + o, 420 - o, "...");
    return d;
}
static const char *bx_guid(BxV v, uint64_t o, int be) {      /* be: na ordem escrita (RFC 4122); senao a mistura da Microsoft */
    char *d = bx_tmp();
    snprintf(d, 420, "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x", bx_u32(v, o, be), bx_u16(v, o + 4, be), bx_u16(v, o + 6, be), bx_u8(v, o + 8), bx_u8(v, o + 9),
             bx_u8(v, o + 10), bx_u8(v, o + 11), bx_u8(v, o + 12), bx_u8(v, o + 13), bx_u8(v, o + 14), bx_u8(v, o + 15));
    return d;
}
/* segundos desde 1970 -> data UTC, sem depender da libc (que tem limites diferentes por sistema) */
static const char *bx_date(int64_t t) {
    char *d = bx_tmp();
    if (t < -62135596800ll || t > 253402300799ll) { snprintf(d, 420, "%lld (outside years 1..9999)", (long long)t); return d; }
    int64_t days = t / 86400, s = t % 86400; if (s < 0) { s += 86400; days--; }
    days += 719468; const int64_t era = (days >= 0 ? days : days - 146096) / 146097; const unsigned doe = (unsigned)(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    snprintf(d, 420, "%04lld-%02u-%02u %02d:%02d:%02d UTC", (long long)(yoe + era * 400 + (m <= 2)), m, doy - (153 * mp + 2) / 5 + 1, (int)(s / 3600), (int)(s / 60 % 60), (int)(s % 60));
    return d;
}
static const char *bx_filetime(uint64_t t) { return t ? bx_date((int64_t)(t / 10000000u) - 11644473600ll) : "0 (not set)"; }
static const char *bx_dosdate(unsigned d, unsigned t) {
    char *s = bx_tmp(); snprintf(s, 420, "%04u-%02u-%02u %02u:%02u:%02u", 1980 + (d >> 9), d >> 5 & 15, d & 31, t >> 11, t >> 5 & 63, (t & 31) * 2); return s;
}
static const char *bx_size(uint64_t n) {
    char *d = bx_tmp();
    if (n < 10240) snprintf(d, 420, "%llu bytes", (unsigned long long)n);
    else { double x = (double)n; int u = 0; while (x >= 1024 && u < 6) { x /= 1024; u++; } snprintf(d, 420, "%.1f %ciB", x, "BKMGTPE"[u]); }
    return d;
}
/* nome de um valor: tabela "valor, nome" terminada em nome NULL */
typedef struct { uint64_t v; const char *s; } BxN;
static const char *bx_name(const BxN *t, uint64_t v) { for (; t->s; t++) if (t->v == v) return t->s; return "unknown"; }
static const char *bx_bits(const BxN *t, uint64_t v) {      /* nomes dos bits ligados; o que sobra sai em hexadecimal */
    char *d = bx_tmp(); size_t o = 0; uint64_t left = v;
    for (; t->s; t++) if (t->v && (v & t->v) == t->v) { o += (size_t)snprintf(d + o, 420 - o, "%s%s", o ? " " : "", t->s); left &= ~t->v; if (o > 380) break; }
    if (left || !o) snprintf(d + o, 420 - o, "%s%s0x%llx", o ? " " : "", o ? "+" : "", (unsigned long long)left);
    return d;
}

/* ---- saida: linhas, grupos e campos ---- */
static void bx_vline(const char *fmt, va_list ap) {
    if (g_bx.line++ < g_bx.from) return;
    if (g_bx.shown >= g_bx.limit) { g_bx.more = 1; g_bx.line--; bx_stop(""); return; }
    char l[1400]; int k = vsnprintf(l, sizeof l, fmt, ap); if (k < 0) return;
    if ((size_t)k >= sizeof l) k = (int)sizeof l - 1;
    if (g_bx.n + (size_t)k + 200 > g_bx.cap) { g_bx.more = 1; g_bx.line--; bx_stop(""); return; }      /* 200: a nota do fim cabe sempre */
    memcpy(g_bx.out + g_bx.n, l, (size_t)k); g_bx.n += (size_t)k; g_bx.out[g_bx.n++] = '\n'; g_bx.out[g_bx.n] = 0; g_bx.shown++;
}
/* linha solta (resumo, aviso): so na saida em campos */
static void bx_l(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void bx_l(const char *fmt, ...) { bx_tick(); if (g_bx.mode != BXM_PRINT) return; va_list ap; va_start(ap, fmt); bx_vline(fmt, ap); va_end(ap); }
static void bx_gend(void) {
    if (!g_bx.gopen) return;
    g_bx.gopen = 0;
    const long left = (g_bx.gtotal > g_bx.grow ? g_bx.gtotal : g_bx.grow) - g_bx.gprint;
    if (g_bx.gon && g_bx.mode == BXM_PRINT && (left > 0 || (!g_bx.gtotal && g_bx.grow >= g_bx.gmax))) {
        if (g_bx.gtotal) bx_l("  ... %ld more: part=\"%s\"", left, g_bx.grp); else bx_l("  ... the rest: part=\"%s\"", g_bx.grp);
    }
}
/* abre um grupo. rows = quantas linhas (bx_row) ele vai ter, 0 se nao se sabe. Devolve 1 se vale percorrer o conteudo.
 * Sem part, cada grupo mostra poucas linhas; part="nome" mostra o grupo inteiro (paginado); part="all" mostra tudo */
static int bx_g(const char *name, uint64_t rows, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static int bx_g(const char *name, uint64_t rows, const char *fmt, ...) {
    bx_gend(); bx_tick();
    snprintf(g_bx.grp, sizeof g_bx.grp, "%s", name);
    g_bx.grow = g_bx.gprint = 0; g_bx.gtotal = rows > LONG_MAX ? LONG_MAX : (long)rows; g_bx.gopen = 1; g_bx.gon = 1; g_bx.gmax = LONG_MAX;
    if (g_bx.mode != BXM_PRINT) return 1;
    if (!g_bx.part || !*g_bx.part) g_bx.gmax = 8;
    else if (strcasecmp(g_bx.part, "all")) g_bx.gon = strcasestr(name, g_bx.part) != NULL;
    if (!g_bx.gon) return 0;
    g_bx.gmatch++;
    char h[500]; va_list ap; va_start(ap, fmt); vsnprintf(h, sizeof h, fmt, ap); va_end(ap);
    bx_l("[%s]%s%s", name, h[0] ? " " : "", h);
    return 1;
}
static void bx_mark(uint64_t a, uint64_t n, const char *name, int claim) {
    if (!n) return;
    const uint64_t e = a > UINT64_MAX - n ? UINT64_MAX : a + n;
    BxReg *l = g_bx.nreg ? &g_bx.reg[g_bx.nreg - 1] : NULL;
    if (l && !claim && !l->claim && a <= l->end && a >= l->off && !strcmp(g_bx.rname[l->name], name)) { if (e > l->end) l->end = e; return; }
    if (g_bx.nreg == g_bx.creg) {
        if (g_bx.creg > 1000000) bx_stop("too many regions to map; use part or offset and size");
        const long c = g_bx.creg ? g_bx.creg * 2 : 256; BxReg *r = (BxReg *)bx_alloc((size_t)c * sizeof *r); if (!r) return;
        if (g_bx.nreg) memcpy(r, g_bx.reg, (size_t)g_bx.nreg * sizeof *r);
        bx_free(g_bx.reg); g_bx.reg = r; g_bx.creg = c;
    }
    int id = g_bx.nname - 1;
    if (id < 0 || strcmp(g_bx.rname[id], name)) {
        if (g_bx.nname == g_bx.cname) {
            const int c = g_bx.cname ? g_bx.cname * 2 : 256; char **r = (char **)bx_alloc((size_t)c * sizeof *r); if (!r) return;
            if (g_bx.nname) memcpy(r, g_bx.rname, (size_t)g_bx.nname * sizeof *r);
            bx_free(g_bx.rname); g_bx.rname = r; g_bx.cname = c;
        }
        const size_t k = strlen(name); char *s = (char *)bx_alloc(k + 1); if (!s) return;
        memcpy(s, name, k); g_bx.rname[id = g_bx.nname++] = s;
    }
    BxReg r = { a, e, id, claim }; g_bx.reg[g_bx.nreg++] = r;
}
static int bx_hit(uint64_t a, uint64_t n) { return g_bx.at >= a && g_bx.at - a < n; }
/* linha que cobre um registro de n bytes em off (absoluto na fonte); 0 se o grupo ja mostrou o bastante */
static int bx_row(BxV v, uint64_t off, uint64_t n, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static int bx_row(BxV v, uint64_t off, uint64_t n, const char *fmt, ...) {
    bx_tick(); const uint64_t a = v.base + off;
    if (g_bx.mode == BXM_MAP) { bx_mark(a, n, g_bx.grp, 0); return 1; }
    if (g_bx.mode == BXM_AT ? !bx_hit(a, n) : !g_bx.gon) return 1;
    if (g_bx.mode == BXM_PRINT && ++g_bx.grow > g_bx.gmax) return 0;
    char l[1200]; va_list ap; va_start(ap, fmt); vsnprintf(l, sizeof l, fmt, ap); va_end(ap);
    g_bx.gprint++;
    const int m = g_bx.mode; g_bx.mode = BXM_PRINT;
    if (m == BXM_AT) bx_l("  %08llx +%-5llu [%s] %s", (unsigned long long)a, (unsigned long long)n, g_bx.grp, l);
    else bx_l("  %08llx  %s", (unsigned long long)a, l);
    g_bx.mode = m;
    return 1;
}
/* o grupo ja mostrou o que podia? (lacos longos param aqui) */
static int bx_full(void) { return g_bx.mode == BXM_PRINT && (!g_bx.gon || g_bx.grow >= g_bx.gmax); }
/* campo: deslocamento, tamanho, nome e valor. Os campos de um cabecalho nao contam no corte do grupo */
static void bx_f(BxV v, uint64_t off, uint64_t n, const char *name, const char *fmt, ...) __attribute__((format(printf, 5, 6)));
static void bx_f(BxV v, uint64_t off, uint64_t n, const char *name, const char *fmt, ...) {
    bx_tick(); const uint64_t a = v.base + off;
    if (g_bx.mode == BXM_MAP) { bx_mark(a, n, g_bx.grp, 0); return; }
    if (g_bx.mode == BXM_AT ? !bx_hit(a, n) : !g_bx.gon) return;
    char l[1000]; va_list ap; va_start(ap, fmt); vsnprintf(l, sizeof l, fmt, ap); va_end(ap);
    const int m = g_bx.mode; g_bx.mode = BXM_PRINT;
    const char *cut = !bx_in(v, off, n) ? "  (past the end of the data)" : "";
    if (m == BXM_AT) bx_l("  %08llx +%-5llu [%s] %s = %s%s", (unsigned long long)a, (unsigned long long)n, g_bx.grp, name, l, cut);
    else bx_l("  %08llx %3llu  %-20s %s%s", (unsigned long long)a, (unsigned long long)n, name, l, cut);
    g_bx.mode = m;
}
/* trecho de conteudo (dados de uma secao, de um membro): so conta para map e at */
static void bx_claim(BxV v, uint64_t off, uint64_t n, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void bx_claim(BxV v, uint64_t off, uint64_t n, const char *fmt, ...) {
    if (g_bx.mode == BXM_PRINT || off >= v.n) return;
    bx_tick(); if (n > v.n - off) n = v.n - off;
    const uint64_t a = v.base + off;
    if (g_bx.mode == BXM_AT && !bx_hit(a, n)) return;
    char l[300]; va_list ap; va_start(ap, fmt); vsnprintf(l, sizeof l, fmt, ap); va_end(ap);
    if (g_bx.mode == BXM_MAP) { bx_mark(a, n, l, 1); return; }
    g_bx.mode = BXM_PRINT; bx_l("  %08llx +%-5llu %s (byte %llu of it)", (unsigned long long)a, (unsigned long long)n, l, (unsigned long long)(g_bx.at - a)); g_bx.mode = BXM_AT;
}
/* problema achado na estrutura: aparece sempre, em qualquer part */
static void bx_warn(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void bx_warn(const char *fmt, ...) { if (g_bx.mode != BXM_PRINT) return; char l[600]; va_list ap; va_start(ap, fmt); vsnprintf(l, sizeof l, fmt, ap); va_end(ap); bx_l("  ! %s", l); }

/* atalhos para os inteiros: le, mostra e devolve */
static uint64_t bx_num(BxV v, uint64_t off, int w, int be, const char *name) { const uint64_t x = bx_uw(v, off, be, w); bx_f(v, off, (uint64_t)w, name, "%llu (0x%llx)", (unsigned long long)x, (unsigned long long)x); return x; }
static uint64_t bx_hex(BxV v, uint64_t off, int w, int be, const char *name) { const uint64_t x = bx_uw(v, off, be, w); bx_f(v, off, (uint64_t)w, name, "0x%llx", (unsigned long long)x); return x; }
static uint64_t bx_enum(BxV v, uint64_t off, int w, int be, const char *name, const BxN *t) { const uint64_t x = bx_uw(v, off, be, w); bx_f(v, off, (uint64_t)w, name, "%llu (%s)", (unsigned long long)x, bx_name(t, x)); return x; }
static uint64_t bx_flag(BxV v, uint64_t off, int w, int be, const char *name, const BxN *t) { const uint64_t x = bx_uw(v, off, be, w); bx_f(v, off, (uint64_t)w, name, "0x%llx (%s)", (unsigned long long)x, x ? bx_bits(t, x) : "none"); return x; }
static void bx_txt(BxV v, uint64_t off, uint64_t n, const char *name) { bx_f(v, off, n, name, "\"%s\"", bx_sn(v, off, n, 1)); }

/* ---- medidas ---- */
static int bx_hist(BxV v, uint64_t off, uint64_t n, uint64_t *h) {      /* histograma dos bytes; devolve quantos valores distintos */
    uint8_t b[16384]; memset(h, 0, 256 * sizeof *h);
    if (off > v.n) off = v.n;
    if (n > v.n - off) n = v.n - off;
    for (uint64_t i = 0; i < n;) { const size_t k = bx_rd(v, off + i, b, n - i < sizeof b ? (size_t)(n - i) : sizeof b); if (!k) break; for (size_t j = 0; j < k; j++) h[b[j]]++; i += k; g_bx.tick |= 1008; bx_tick(); }
    int d = 0; for (int i = 0; i < 256; i++) d += h[i] != 0;
    return d;
}
static double bx_hent(const uint64_t *h) {
    uint64_t t = 0; for (int i = 0; i < 256; i++) t += h[i];
    double e = 0; if (!t) return 0;
    for (int i = 0; i < 256; i++) if (h[i]) { const double p = (double)h[i] / (double)t; e -= p * log2(p); }
    return e < 0 ? 0 : e;
}
/* entropia em bits por byte (0 a 8) */
static double bx_entropy(BxV v, uint64_t off, uint64_t n) { uint64_t h[256]; bx_hist(v, off, n, h); return bx_hent(h); }
static uint32_t bx_crc32v(BxV v, uint64_t off, uint64_t n, int *ok) {      /* CRC-32 (o do zip e do PNG) de um trecho; *ok = 0 se cortado */
    uint8_t b[16384]; uint32_t t[256], c = 0xFFFFFFFFu; *ok = bx_in(v, off, n);
    for (uint32_t i = 0; i < 256; i++) { uint32_t x = i; for (int k = 0; k < 8; k++) x = x & 1 ? 0xEDB88320u ^ (x >> 1) : x >> 1; t[i] = x; }
    for (uint64_t i = 0; *ok && i < n;) { const size_t k = bx_rd(v, off + i, b, n - i < sizeof b ? (size_t)(n - i) : sizeof b); if (!k) { *ok = 0; break; } for (size_t j = 0; j < k; j++) c = t[(c ^ b[j]) & 255] ^ (c >> 8); i += k; g_bx.tick |= 1008; bx_tick(); }
    return ~c;
}

/* ---- inicio e fim de um pedido. Uso: bx_begin(...); if (!setjmp(g_bx.jb)) { g_bx.armed = 1; ... } bx_end(); ---- */
static void bx_begin(char *out, size_t cap, long from, long limit) {
    bx_free_all();
    memset(&g_bx, 0, sizeof g_bx); bx_list_init();
    g_bx.out = out; g_bx.cap = cap; g_bx.from = from < 0 ? 0 : from; g_bx.limit = limit <= 0 ? 80 : limit > 2000 ? 2000 : limit; g_bx.t0 = bx_cpu();
    if (cap) out[0] = 0;
}
static void bx_end(void) {
    g_bx.armed = 0;
    if (g_bx.cap > 300) {
        size_t o = g_bx.n < g_bx.cap - 200 ? g_bx.n : g_bx.cap - 200;
        if (g_bx.more) o += (size_t)snprintf(g_bx.out + o, g_bx.cap - o, "[more: call again with from=%ld]\n", g_bx.line);
        else if (g_bx.fail) o += (size_t)snprintf(g_bx.out + o, g_bx.cap - o, o ? "[error: %.190s]\n" : "error: %.290s", g_bx.why);
        else if (g_bx.why[0]) o += (size_t)snprintf(g_bx.out + o, g_bx.cap - o, "[stopped: %.150s]\n", g_bx.why);
        else if (!g_bx.shown && g_bx.from) o += (size_t)snprintf(g_bx.out + o, g_bx.cap - o, "[nothing after line %ld]\n", g_bx.line);
        g_bx.n = o;
    }
    bx_free_all(); g_bx.reg = NULL; g_bx.nreg = g_bx.creg = 0; g_bx.rname = NULL; g_bx.nname = g_bx.cname = 0;
}
