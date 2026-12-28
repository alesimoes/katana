/* ---------- defense/net/base.c: base da defesa de rede (ferramenta NetDefense, docs/network-defense.md) ----------
 * Achados com gravidade, prova e conserto; texto de fora limpo antes de aparecer; enderecos e faixas; tabela por chave; leitura de arquivo;
 * execucao de programa sem shell e com prazo. So defesa: nada aqui explora, varre rede de terceiros nem tenta senha.
 * Usa AuB (texto que cresce) de auth/prim.c. Prefixo nd_/Nd. */
#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#ifndef _WIN32
extern char **environ;
#endif

enum { ND_INFO, ND_LOW, ND_MED, ND_HIGH };
static const char *const g_nd_sev[] = { "INFO", "LOW", "MEDIUM", "HIGH" };
typedef struct { int sev; char *title, *ev, *fix; } NdF;
typedef struct { NdF *v; int n, cap; AuB head, ok, na; } NdRep;

static void *nd_grow(void *p, int n, int *cap, size_t sz) {      /* garante lugar para mais um; memoria nova zerada */
    if (n < *cap) return p;
    const int c = *cap ? *cap * 2 : 16; void *q = realloc(p, (size_t)c * sz); if (!q) die("sem memoria");
    memset((char *)q + (size_t)*cap * sz, 0, (size_t)(c - *cap) * sz); *cap = c; return q;
}
#define ND_PUSH(v, n, cap) ((v) = nd_grow((v), (n), &(cap), sizeof *(v)), &(v)[(n)++])
static char *nd_dup(const char *s, size_t n) { char *d = malloc(n + 1); if (!d) die("sem memoria"); memcpy(d, s, n); d[n] = 0; return d; }
__attribute__((format(printf, 5, 6))) static void nd_add(NdRep *r, int sev, const char *title, const char *fix, const char *ev, ...) {
    AuB b = {0}; char t[1600]; va_list a; va_start(a, ev); vsnprintf(t, sizeof t, ev, a); va_end(a); au_str(&b, t);
    NdF *f = ND_PUSH(r->v, r->n, r->cap); f->sev = sev; f->title = nd_dup(title, strlen(title)); f->ev = nd_dup((char *)b.p, b.n); f->fix = nd_dup(fix ? fix : "", fix ? strlen(fix) : 0); au_free(&b);
}
#define nd_ok(r, ...) (au_str(&(r)->ok, (r)->ok.n ? "; " : ""), au_fmt(&(r)->ok, __VA_ARGS__))
#define nd_na(r, ...) (au_str(&(r)->na, "- "), au_fmt(&(r)->na, __VA_ARGS__), au_str(&(r)->na, "\n"))
static void nd_print(NdRep *r, AuB *o) {      /* do mais grave para o menos, na ordem em que apareceram; esvazia o relatorio */
    int c[4] = {0}; for (int i = 0; i < r->n; i++) c[r->v[i].sev]++;
    if (r->head.n) au_add(o, r->head.p, r->head.n);
    au_fmt(o, "Findings: %d high, %d medium, %d low, %d info.\n", c[3], c[2], c[1], c[0]);
    for (int s = ND_HIGH; s >= ND_INFO; s--) for (int i = 0; i < r->n; i++) if (r->v[i].sev == s) {
        au_fmt(o, "\n[%s] %s\n", g_nd_sev[s], r->v[i].title);
        if (r->v[i].ev[0]) au_fmt(o, "  evidence: %s\n", r->v[i].ev);
        if (r->v[i].fix[0]) au_fmt(o, "  do: %s\n", r->v[i].fix);
    }
    if (r->ok.n) au_fmt(o, "\nFine: %s.\n", (char *)r->ok.p);
    if (r->na.n) au_fmt(o, "\nNot checked:\n%s", (char *)r->na.p);
    for (int i = 0; i < r->n; i++) { free(r->v[i].title); free(r->v[i].ev); free(r->v[i].fix); }
    free(r->v); au_free(&r->head); au_free(&r->ok); au_free(&r->na); memset(r, 0, sizeof *r);
}
/* texto de fora (log, pacote, pagina) na resposta: curto, so ASCII visivel, com o valor de campos de segredo coberto */
static const char *nd_clean(const char *s, size_t n, size_t max) {
    static char ring[8][420]; static int at; char *o = ring[at++ & 7]; size_t k = 0; if (max > 400) max = 400;
    static const char *const W[] = { "password", "passwd", "pwd", "pass", "senha", "token", "secret", "api_key", "apikey", "session", "sid", "authorization", "code", NULL };
    for (size_t i = 0; i < n && k < max; ) {
        int hit = 0;
        if (!i || !isalnum((unsigned char)s[i - 1])) for (int w = 0; W[w] && !hit; w++) {
            const size_t l = strlen(W[w]); if (i + l + 1 >= n || strncasecmp(s + i, W[w], l)) continue;
            size_t e = i + l; while (e < n && s[e] == ' ') e++;
            if (e >= n || (s[e] != '=' && s[e] != ':')) continue;
            for (e++; i < e && k < max; i++) o[k++] = s[i] >= 32 && s[i] < 127 ? s[i] : '.';
            while (i < n && s[i] == ' ') i++;
            while (i < n && !strchr("& ;,\"'\r\n", s[i])) i++;
            for (const char *m = "***"; *m && k < max; m++) o[k++] = *m;
            hit = 1;
        }
        if (!hit) { const unsigned char c = (unsigned char)s[i++]; o[k++] = c >= 32 && c < 127 ? (char)c : '.'; }
    }
    if (k == max && n > max) { memcpy(o + k, "...", 3); k += 3; }
    o[k] = 0; return o;
}
#define nd_cs(s, max) nd_clean((s), strlen(s), (max))

/* ---- enderecos: sempre 16 bytes, IPv4 como ::ffff:a.b.c.d ---- */
typedef struct { uint8_t b[16]; } NdIp;
static NdIp nd_ip4(const uint8_t *p) { NdIp a = {{0}}; a.b[10] = a.b[11] = 0xff; memcpy(a.b + 12, p, 4); return a; }
static NdIp nd_ip6(const uint8_t *p) { NdIp a; memcpy(a.b, p, 16); return a; }
static int nd_is4(const NdIp *a) { static const uint8_t z[12] = { 0,0,0,0,0,0,0,0,0,0,0xff,0xff }; return !memcmp(a->b, z, 12); }
static int nd_ip_parse(const char *s, size_t n, NdIp *a) {
    char t[64]; uint8_t v[16]; if (n && *s == '[') { s++; n--; const char *e = memchr(s, ']', n); if (e) n = (size_t)(e - s); }
    if (!n || n >= sizeof t) return 0;
    memcpy(t, s, n); t[n] = 0; char *z = strchr(t, '%'); if (z) *z = 0;
    if (inet_pton(AF_INET, t, v) == 1) { *a = nd_ip4(v); return 1; }
    if (inet_pton(AF_INET6, t, v) == 1) { *a = nd_ip6(v); return 1; }
    return 0;
}
static const char *nd_ip(const NdIp *a) {
    static char ring[16][48]; static int at; char *o = ring[at++ & 15];
    if (!inet_ntop(nd_is4(a) ? AF_INET : AF_INET6, nd_is4(a) ? a->b + 12 : a->b, o, 48)) o[0] = 0;
    return o;
}
static int nd_ip_loop(const NdIp *a) { static const uint8_t one[16] = { [15] = 1 }; return nd_is4(a) ? a->b[12] == 127 : !memcmp(a->b, one, 16); }
static int nd_ip_any(const NdIp *a) { static const uint8_t z[16]; return nd_is4(a) ? !memcmp(a->b + 12, z, 4) : !memcmp(a->b, z, 16); }
static int nd_ip_private(const NdIp *a) {      /* rede local, desta maquina ou de enlace: nao e a internet */
    const uint8_t *q = a->b + 12;
    if (!nd_is4(a)) return nd_ip_loop(a) || nd_ip_any(a) || (a->b[0] & 0xfe) == 0xfc || (a->b[0] == 0xfe && (a->b[1] & 0xc0) == 0x80);
    return q[0] == 10 || q[0] == 127 || q[0] == 0 || (q[0] == 192 && q[1] == 168) || (q[0] == 172 && (q[1] & 0xf0) == 16) || (q[0] == 169 && q[1] == 254) || (q[0] == 100 && (q[1] & 0xc0) == 64);
}
static int nd_ip_multi(const NdIp *a) { return nd_is4(a) ? a->b[12] >= 224 : a->b[0] == 0xff; }
typedef struct { NdIp net; int bits; } NdCidr;
static int nd_cidr_parse(const char *s, size_t n, NdCidr *c) {
    const char *sl = memchr(s, '/', n); if (!nd_ip_parse(s, sl ? (size_t)(sl - s) : n, &c->net)) return 0;
    const int v4 = nd_is4(&c->net), max = v4 ? 32 : 128; int b = max;
    if (sl) { char t[8], *e; const size_t l = n - (size_t)(sl + 1 - s); if (!l || l > 3) return 0; memcpy(t, sl + 1, l); t[l] = 0; b = (int)strtol(t, &e, 10); if (*e || b < 0 || b > max) return 0; }
    c->bits = v4 ? 96 + b : b; return 1;
}
static int nd_cidr_has(const NdCidr *c, const NdIp *a) {
    const int by = c->bits / 8, r = c->bits % 8; if (memcmp(c->net.b, a->b, (size_t)by)) return 0;
    return !r || !((c->net.b[by] ^ a->b[by]) & (0xff << (8 - r)));
}

/* ---- tabela por chave de bytes: devolve o indice (0, 1, 2...) para vetores paralelos; -1 se nao tem, ou se encheu (max) ---- */
typedef struct { uint64_t h; char *k; int kl; } NdK;
typedef struct { NdK *e; int n, cap, max, full; int *slot; int ns; } NdMap;
static uint64_t nd_hash(const void *p, size_t n) { uint64_t h = 1469598103934665603ull; for (size_t i = 0; i < n; i++) { h ^= ((const uint8_t *)p)[i]; h *= 1099511628211ull; } h ^= h >> 29; h *= 0xbf58476d1ce4e5b9ull; return h ^ h >> 32; }
static int nd_map(NdMap *m, const void *k, int kl, int add) {
    const uint64_t h = nd_hash(k, (size_t)kl);
    if (m->ns) for (int i = (int)(h & (uint64_t)(m->ns - 1)); m->slot[i]; i = (i + 1) & (m->ns - 1)) { const NdK *e = &m->e[m->slot[i] - 1]; if (e->h == h && e->kl == kl && !memcmp(e->k, k, (size_t)kl)) return m->slot[i] - 1; }
    if (!add) return -1;
    if (m->n >= (m->max ? m->max : 200000)) { m->full = 1; return -1; }
    if ((m->n + 1) * 2 > m->ns) {
        m->ns = m->ns ? m->ns * 2 : 64; free(m->slot); m->slot = calloc((size_t)m->ns, sizeof(int)); if (!m->slot) die("sem memoria");
        for (int j = 0; j < m->n; j++) { int i = (int)(m->e[j].h & (uint64_t)(m->ns - 1)); while (m->slot[i]) i = (i + 1) & (m->ns - 1); m->slot[i] = j + 1; }
    }
    NdK *e = ND_PUSH(m->e, m->n, m->cap); e->h = h; e->k = nd_dup(k, (size_t)kl); e->kl = kl;
    int i = (int)(h & (uint64_t)(m->ns - 1)); while (m->slot[i]) i = (i + 1) & (m->ns - 1);
    m->slot[i] = m->n; return m->n - 1;
}
static void nd_map_free(NdMap *m) { for (int i = 0; i < m->n; i++) free(m->e[i].k); free(m->e); free(m->slot); memset(m, 0, sizeof *m); }
/* conjunto por dono: conta valores distintos de (dono, valor); 1 se o par e novo */
static int nd_pair(NdMap *m, int owner, const void *v, int vl) {
    char k[300]; if (vl > 290) vl = 290;
    memcpy(k, &owner, 4); memcpy(k + 4, v, (size_t)vl); const int n = m->n; return nd_map(m, k, vl + 4, 1) >= 0 && m->n > n;
}

/* ---- arquivo e tempo ---- */
static double nd_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static double nd_cpu(void) { struct timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }      /* maquina carregada nao corta a leitura no meio */
static int nd_slurp(const char *path, size_t max, AuB *o) {      /* serve para /proc (tamanho 0 no stat); 0 se nao abriu */
    const int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK); if (fd < 0) return 0;
    char b[16384]; ssize_t n; while (o->n < max && (n = read(fd, b, sizeof b)) > 0) au_add(o, b, (size_t)n);
    close(fd); au_room(o, 0); return 1;
}
typedef struct { const char *p; size_t n; } NdMem;
static int nd_mapfile(const char *path, NdMem *m, long long *mt, char *err) {
    struct stat st; m->p = NULL; m->n = 0; const int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) return au_fail(err, "error: cannot open %.150s: %s", path, strerror(errno));
    if (fstat(fd, &st) || !S_ISREG(st.st_mode)) { close(fd); return au_fail(err, "error: %.150s is not a regular file", path); }
    if (mt) *mt = (long long)st.st_mtime;
    if (st.st_size) { m->p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); if (m->p == MAP_FAILED) { m->p = NULL; close(fd); return au_fail(err, "error: cannot map %.150s", path); } m->n = (size_t)st.st_size; }
    close(fd); return 1;
}
static void nd_unmap(NdMem *m) { if (m->p) munmap((void *)m->p, m->n); m->p = NULL; }
static int64_t nd_epoch(int y, int mo, int d, int h, int mi, int s) {
    const int64_t a = y - (mo <= 2), era = a / 400, yoe = a - era * 400, doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return (era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468) * 86400 + h * 3600 + mi * 60 + s;
}
static const char *nd_time(double t) { static char ring[6][32]; static int at; char *o = ring[at++ % 6]; const time_t x = (time_t)t; struct tm g; if (!gmtime_r(&x, &g) || !strftime(o, 32, "%Y-%m-%d %H:%M:%S", &g)) snprintf(o, 32, "?"); return o; }
static const char *nd_span(double s) { static char ring[6][32]; static int at; char *o = ring[at++ % 6]; if (s < 120) snprintf(o, 32, "%.0f s", s); else if (s < 7200) snprintf(o, 32, "%.0f min", s / 60); else if (s < 172800) snprintf(o, 32, "%.1f h", s / 3600); else snprintf(o, 32, "%.0f days", s / 86400); return o; }

/* roda um programa sem shell, com prazo; saida (e o erro, se werr) em o. Devolve o codigo de saida, -1 se nao rodou, -2 se passou do prazo */
#ifdef _WIN32
typedef struct { AuB *o; size_t max; } NdOut;
static int nd_exec_in(void *u, const void *b, size_t n) { NdOut *x = u; if (x->o->n < x->max) au_add(x->o, b, n); return 1; }
static int nd_exec(char *const *argv, AuB *o, int werr, size_t max, int ms) {
    WinProc w; NdOut x = { o, max }; if (!win_spawn_argv(&w, argv, WP_OUT | (werr ? WP_ERR_OUT : 0))) return -1;
    const int rc = win_pump(&w, ms, NULL, nd_exec_in, &x); au_room(o, 0); return rc == WIN_LATE ? -2 : rc < 0 ? -1 : rc;
}
#else
static int nd_exec(char *const *argv, AuB *o, int werr, size_t max, int ms) {
    int p[2]; if (pipe(p)) return -1;
    fcntl(p[0], F_SETFD, FD_CLOEXEC); fcntl(p[1], F_SETFD, FD_CLOEXEC);      /* o dup2 para 1 e 2 tira a marca no filho */
    posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa); posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0); posix_spawn_file_actions_adddup2(&fa, p[1], 1);
    if (werr) posix_spawn_file_actions_adddup2(&fa, p[1], 2); else posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    pid_t pid; const int e = posix_spawnp(&pid, argv[0], &fa, NULL, argv, environ); posix_spawn_file_actions_destroy(&fa); close(p[1]);
    if (e) { close(p[0]); return -1; }
    const double t0 = nd_now(); int late = 0; char b[8192];
    for (;;) {
        const int left = ms - (int)((nd_now() - t0) * 1000); struct pollfd f = { p[0], POLLIN, 0 };
        if (left <= 0) { late = 1; break; }
        const int r = poll(&f, 1, left); if (r < 0 && errno == EINTR) continue;
        if (r <= 0) { late = 1; break; }
        const ssize_t n = read(p[0], b, sizeof b); if (n <= 0) break;
        if (o->n < max) au_add(o, b, (size_t)n);
    }
    close(p[0]); if (late) kill(pid, SIGKILL);
    int st = 0; while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    au_room(o, 0); return late ? -2 : WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
#endif
/* proxima linha de um texto; 0 no fim. *n sem o \r\n */
static int nd_line(const char **p, const char *e, const char **s, size_t *n) {
    if (*p >= e) return 0;
    const char *z = memchr(*p, '\n', (size_t)(e - *p)); if (!z) z = e;
    *s = *p; *n = (size_t)(z - *p); if (*n && (*s)[*n - 1] == '\r') --*n;
    *p = z < e ? z + 1 : e; return 1;
}
static const char *nd_find(const char *h, size_t n, const char *w) { const size_t l = strlen(w); return l <= n ? memmem(h, n, w, l) : NULL; }
static int nd_has_ci(const char *h, size_t n, const char *w) { const size_t l = strlen(w); for (size_t i = 0; i + l <= n; i++) if (!strncasecmp(h + i, w, l)) return 1; return 0; }

/* ---- a pasta data/defense/net ---- */
static const char *nd_dir(void) {
    static char buf[4300]; struct stat st; const char *e = getenv("KATANA_NETDEF_DIR"); if (e && *e) { snprintf(buf, sizeof buf, "%s", e); return buf; }
    char exe[4096]; const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) { exe[n] = 0; char *sl = strrchr(exe, '/'); if (sl) { *sl = 0; static const char *const R[] = { "", "../", "../../" }; for (int i = 0; i < 3; i++) { snprintf(buf, sizeof buf, "%s/%sdata/defense/net", exe, R[i]); if (!stat(buf, &st)) return buf; } } }
    snprintf(buf, sizeof buf, "data/defense/net"); return buf;
}
