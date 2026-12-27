/* ---------- defense/av_base.c: base da defesa contra pragas (docs/malware.md) ----------
 * So defesa: le, compara, avisa e guarda de forma reversivel. Nada aqui executa, altera ou envia o arquivo analisado.
 * Todo arquivo analisado e hostil ate prova em contrario: leitura com limite, sem seguir link, sem mmap (um arquivo cortado no meio
 * derrubaria o processo), descompressao com teto, prazo geral, e o texto que sai para o modelo e limpo (av_clean). */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
#define AV_SUSPECT 50               /* pontos a partir dos quais o arquivo e "suspeito" */
#define AV_TAIL 900                 /* bytes da saida reservados para o aviso final */
#define AV_NOTE "This does not replace an antivirus with an updated database. No alert does not prove the machine is clean: katana has no feed of new threats, reads only what its rules describe, and a rootkit can hide from any program running on the infected system."

/* a confirmacao vem de quem inclui o modulo (tools/malware.c, tools/malwaretest): 1 = o usuario disse sim; 0 = nao, com o motivo em why */
static int av_ask(const char *question, char *why, size_t cap);
static void av_home(char *out, size_t cap);
static int g_av_answer = -1;      /* so o autoteste muda: resposta fixa, para nao perguntar a ninguem */
static int av_confirm(const char *q, char *why, size_t cap) { if (g_av_answer < 0) return av_ask(q, why, cap); snprintf(why, cap, "the user said no"); return g_av_answer; }

/* ---- saida com teto: o corpo para antes do aviso final, que sempre cabe ---- */
typedef struct { char *p; size_t cap, n; int cut; } AvOut;
static void av_vput(AvOut *o, size_t keep, const char *fmt, va_list a) {
    if (o->cut && keep) return;
    if (o->cap <= o->n + keep + 1) { o->cut = 1; return; }
    const size_t room = o->cap - o->n - keep;
    const int k = vsnprintf(o->p + o->n, room, fmt, a);
    if (k < 0) return;
    if ((size_t)k >= room) { o->p[o->n] = 0; if (keep) { o->cut = 1; return; } o->n = strlen(o->p); return; }      /* linha que nao cabe inteira nao entra */
    o->n += (size_t)k;
}
__attribute__((format(printf, 2, 3))) static void av_p(AvOut *o, const char *fmt, ...) { va_list a; va_start(a, fmt); av_vput(o, AV_TAIL, fmt, a); va_end(a); }
__attribute__((format(printf, 2, 3))) static void av_last(AvOut *o, const char *fmt, ...) { va_list a; va_start(a, fmt); av_vput(o, 0, fmt, a); va_end(a); }
static void av_end(AvOut *o, int limits) {
    if (o->cut) av_last(o, "[output cut: narrow the path to see the rest]\n");
    if (limits) av_last(o, "\n%s\n", AV_NOTE);
}
__attribute__((format(printf, 2, 3))) static int av_err(AvOut *o, const char *fmt, ...) {
    va_list a; o->n = 0; o->cut = 0; av_last(o, "error: "); va_start(a, fmt); av_vput(o, 0, fmt, a); va_end(a); return 1;
}

/* ---- tempo ---- */
static double g_av_deadline;
static double av_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec / 1e9; }
static int av_late(void) { return g_av_deadline > 0 && av_now() > g_av_deadline; }
static void av_date(long long t, char *out, size_t cap) { time_t x = (time_t)t; struct tm tm; if (!localtime_r(&x, &tm) || !strftime(out, cap, "%Y-%m-%d %H:%M", &tm)) snprintf(out, cap, "?"); }

/* ---- texto: nome e trecho de arquivo hostil nunca saem crus. Controle vira '?'; UTF-8 passa, menos as marcas de direcao (U+202A-E, U+2066-9),
 * que servem para mostrar "exe.pdf" no lugar de "fdp.exe" ---- */
static int av_bidi(const unsigned char *s) { return s[0] == 0xE2 && ((s[1] == 0x80 && s[2] >= 0xAA && s[2] <= 0xAE) || (s[1] == 0x81 && s[2] >= 0xA6 && s[2] <= 0xA9)); }
static const char *av_clean(char *dst, size_t cap, const char *src, size_t n) {
    size_t o = 0;
    for (size_t i = 0; i < n && src[i] && o + 5 < cap; i++) {
        const unsigned char c = (unsigned char)src[i];
        if (c >= 0x80 && i + 2 < n && av_bidi((const unsigned char *)src + i)) { memcpy(dst + o, "[?]", 3); o += 3; i += 2; continue; }
        dst[o++] = c < 32 || c == 127 ? '?' : (char)c;
    }
    dst[o] = 0;
    return dst;
}
#define AV_CLEAN(s) av_clean((char[700]){0}, 700, (s), strlen(s))
static int av_lo(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
/* procura sem diferenciar maiusculas em bytes quaisquer; -1 se nao ha */
static long av_ifind(const void *hay, size_t n, const char *needle) {
    const uint8_t *h = hay; const size_t k = strlen(needle); if (!k || n < k) return -1;
    const int a = av_lo((unsigned char)needle[0]);
    for (size_t i = 0; i + k <= n; i++) {
        if (av_lo(h[i]) != a) continue;
        size_t j = 1; while (j < k && av_lo(h[i + j]) == av_lo((unsigned char)needle[j])) j++;
        if (j == k) return (long)i;
    }
    return -1;
}
static int av_iends(const char *s, const char *suf) { const size_t a = strlen(s), b = strlen(suf); return a >= b && !strcasecmp(s + a - b, suf); }
static const char *av_basename(const char *p) { const char *b = strrchr(p, '/'); return b ? b + 1 : p; }
static const char *av_ext(const char *name) { const char *b = av_basename(name), *d = strrchr(b, '.'); return d && d != b ? d : ""; }

/* ---- bytes ---- */
static double av_entropy(const uint8_t *p, size_t n) {
    if (!n) return 0;
    size_t c[256] = {0}; double h = 0;
    for (size_t i = 0; i < n; i++) c[p[i]]++;
    for (int i = 0; i < 256; i++) if (c[i]) { const double q = (double)c[i] / (double)n; h -= q * log2(q); }
    return h;
}
/* a entropia medida de n bytes sorteados fica perto de 8 - 184/n: o limite acompanha o tamanho da amostra */
static int av_randomish(const uint8_t *p, size_t n) { return n >= 1024 && av_entropy(p, n) > 8.0 - 184.0 / (double)n - 0.12; }
static uint32_t av_u16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t av_u32(const uint8_t *p) { return cy_r32le(p); }
static uint64_t av_u64(const uint8_t *p) { return cy_r64le(p); }
static void av_hex(const uint8_t *p, int n, char *out) { for (int i = 0; i < n; i++) snprintf(out + 2 * i, 3, "%02x", p[i]); }
static void av_sha256(const void *p, size_t n, char *hex) { uint8_t d[32]; cy_hash(CYH_SHA256, p, n, d); av_hex(d, 32, hex); }

/* ---- arquivos ---- */
/* abre so arquivo comum, sem seguir link no ultimo nome e sem parar num fifo */
static int av_open(const char *path, struct stat *st) {
    const int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return -1;
    if (fstat(fd, st) != 0 || !S_ISREG(st->st_mode)) { close(fd); errno = EINVAL; return -1; }
    return fd;
}
static size_t av_read_n(int fd, uint8_t *b, size_t n) {
    size_t o = 0;
    while (o < n) { const ssize_t k = read(fd, b + o, n - o); if (k < 0 && errno == EINTR) continue; if (k <= 0) break; o += (size_t)k; }
    return o;
}
/* le ate max bytes (com um zero depois do fim); NULL se nao abre */
static uint8_t *av_slurp(const char *path, size_t max, size_t *n, struct stat *st) {
    struct stat s; if (!st) st = &s;
    const int fd = av_open(path, st); if (fd < 0) return NULL;
    size_t want = st->st_size > 0 ? (size_t)st->st_size : 65536;      /* /proc diz 0 */
    if (want > max) want = max;
    uint8_t *b = malloc(want + 1); if (!b) { close(fd); return NULL; }
    *n = av_read_n(fd, b, want); b[*n] = 0;
    close(fd);
    return b;
}
static int av_mkdirs(const char *path) {      /* pastas do proprio katana: 0700 */
    char t[4200]; snprintf(t, sizeof t, "%s", path);
    for (char *p = t + 1; ; p++) if (*p == '/' || !*p) { const char c = *p; *p = 0; if (mkdir(t, 0700) != 0 && errno != EEXIST) return 0; *p = c; if (!c) return 1; }
}
/* pasta de estado: KATANA_MALWARE_DIR ou ~/.katana/malware */
static const char *av_state(const char *sub) {
    static char d[4][4200]; static int k; char *o = d[k = (k + 1) & 3], h[4000];
    const char *e = getenv("KATANA_MALWARE_DIR");
    if (e && *e) snprintf(h, sizeof h, "%s", e); else { char hh[3900]; av_home(hh, sizeof hh); snprintf(h, sizeof h, "%s/.katana/malware", hh); }
    snprintf(o, sizeof d[0], "%s%s%s", h, *sub ? "/" : "", sub);
    return o;
}
static int av_under(const char *path, const char *dir) { const size_t l = strlen(dir); return !strncmp(path, dir, l) && (path[l] == '/' || !path[l] || (l && dir[l - 1] == '/')); }

/* percorre a arvore sem seguir links; f devolve 0 para parar. Pseudossistemas e a propria pasta de estado ficam de fora */
typedef struct { long files, dirs, denied, special; int stopped; } AvWalk;
typedef int (*AvVisit)(const char *path, const struct stat *st, void *u);
static int av_walk(const char *path, AvVisit f, void *u, AvWalk *w, int depth) {
    struct stat st;
    if (av_late()) { w->stopped = 1; return 0; }
    if (lstat(path, &st) != 0) { w->denied++; return 1; }
    if (S_ISREG(st.st_mode)) { w->files++; if (!f(path, &st, u)) { w->stopped = 1; return 0; } return 1; }
    if (!S_ISDIR(st.st_mode)) { w->special++; return 1; }
    if (depth > 128 || !strcmp(path, "/proc") || !strcmp(path, "/sys") || !strcmp(path, "/dev") || av_under(path, av_state("quarantine"))) return 1;
    DIR *d = opendir(path); if (!d) { w->denied++; return 1; }
    w->dirs++;
    int go = 1;
    for (struct dirent *e; go && (e = readdir(d)); ) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *c = malloc(strlen(path) + strlen(e->d_name) + 2); if (!c) break;
        sprintf(c, "%s%s%s", path, path[strlen(path) - 1] == '/' ? "" : "/", e->d_name);
        go = av_walk(c, f, u, w, depth + 1);
        free(c);
    }
    closedir(d);
    return go;
}

/* ---- o que se achou num arquivo ---- */
enum { AVK_OTHER, AVK_TEXT, AVK_SCRIPT, AVK_ELF, AVK_PE, AVK_MACHO, AVK_OLE, AVK_ZIP, AVK_PDF, AVK_RTF, AVK_LNK, AVK_GZIP, AVK_TAR, AVK_MACRO, AVK_HTML, AVK_N };
static const char *const AV_KIND[AVK_N] = {"other", "text", "script", "elf", "pe", "macho", "ole", "zip", "pdf", "rtf", "lnk", "gzip", "tar", "macro", "html"};
#define AV_MAXF 24
typedef struct { char id[48], txt[360]; int pts, known; } AvFind;
typedef struct { int kind, nf, pts, known, partial; AvFind f[AV_MAXF]; AvOut *facts; } AvRes;
/* pts: peso do sinal; known = 1 so para amostra conhecida (resumo ou regra de identificacao). O mesmo id conta uma vez */
__attribute__((format(printf, 5, 6))) static void av_hit(AvRes *r, int pts, int known, const char *id, const char *fmt, ...) {
    for (int i = 0; i < r->nf; i++) if (!strcmp(r->f[i].id, id)) return;
    r->pts += pts; if (known) r->known = 1;
    if (r->nf == AV_MAXF) return;
    AvFind *f = &r->f[r->nf++];
    snprintf(f->id, sizeof f->id, "%s", id); f->pts = pts; f->known = known;
    char t[600]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a);
    av_clean(f->txt, sizeof f->txt, t, strlen(t));
}
/* o que veio de dentro (membro de pacote, macro, bloco decodificado): vale o pior membro, nao a soma, senao um pacote grande acumula sinais fracos */
static void av_merge(AvRes *r, const AvRes *c, const char *where) {
    if (c->known) r->known = 1;
    if (c->pts > r->pts) r->pts = c->pts;
    for (int i = 0; i < c->nf && r->nf < AV_MAXF; i++) {
        if (c->pts < AV_SUSPECT && c->f[i].pts < 10 && !c->known) continue;
        AvFind *f = &r->f[r->nf]; char t[700], w[200];
        int dup = 0; for (int j = 0; j < r->nf; j++) if (!strcmp(r->f[j].id, c->f[i].id)) dup = 1;
        if (dup) continue;
        *f = c->f[i]; r->nf++;
        snprintf(t, sizeof t, "in %s: %s", av_clean(w, sizeof w, where, strlen(where)), c->f[i].txt); snprintf(f->txt, sizeof f->txt, "%.359s", t);
    }
}
#define AV_FACT(r, ...) do { if ((r)->facts) av_p((r)->facts, __VA_ARGS__); } while (0)
static const char *av_verdict(const AvRes *r) { return r->known ? "KNOWN" : r->pts >= AV_SUSPECT ? "SUSPICIOUS" : r->pts > 0 ? "note" : "nothing found"; }
