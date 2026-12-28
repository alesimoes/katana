/* ---------- defense/av_ransom.c: sinais de ransomware numa pasta ----------
 * Quatro pecas, todas passivas (nada e bloqueado, encerrado nem alterado):
 *   iscas (decoys)     arquivos que ninguem tem motivo para mexer; mudou ou sumiu = alerta
 *   retrato (baseline) tamanho, data e aparencia de cada arquivo, para comparar depois
 *   ransom_check       conta cifrados, renomeados em massa e bilhetes de resgate; usa o retrato se houver
 *   watch              os mesmos sinais ao vivo, por inotify, numa janela de tempo
 * "Parece cifrado": bytes sem padrao no comeco, no meio ou no fim, e nenhum formato conhecido no cabecalho. Quem cifra preservando o cabecalho,
 * ou so pedacos fora das tres amostras, escapa. Arquivo cifrado por vontade do dono tambem parece cifrado: por isso o que conta e a mudanca em massa. */
static int av_magic(const uint8_t *p, size_t n) {      /* formato que ja e comprimido ou binario conhecido: id > 0 */
    static const struct { int off, n; const char *b; } M[] = { {0,4,"PK\3\4"}, {0,2,"\x1f\x8b"}, {0,4,"\x89PNG"}, {0,3,"\xff\xd8\xff"}, {0,4,"GIF8"}, {0,4,"%PDF"}, {0,6,"7z\xbc\xaf\x27\x1c"}, {0,5,"\xfd""7zXZ"}, {0,4,"\x28\xb5\x2f\xfd"}, {0,3,"BZh"}, {0,4,"Rar!"}, {4,4,"ftyp"}, {0,4,"OggS"}, {0,4,"fLaC"},
        {0,3,"ID3"}, {0,2,"\xff\xfb"}, {0,4,"RIFF"}, {0,4,"\x1a\x45\xdf\xa3"}, {0,4,"\177ELF"}, {0,2,"MZ"}, {0,8,"\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1"}, {0,6,"SQLite"}, {0,4,"GGUF"}, {0,4,"wOF2"}, {0,4,"\x04\x22\x4d\x18"}, {0,4,"DIRC"}, {0,4,"PACK"}, {0,2,"\x78\x01"}, {0,2,"\x78\x9c"}, {0,2,"\x78\xda"}, {0,4,"II*\0"}, {0,4,"MM\0*"}, {0,3,"\xff\xf1\x50"}, {0,3,"FWS"}, {0,3,"\0\0\1"}, {0,4,"-----"} };
    for (size_t i = 0; i < sizeof M / sizeof M[0]; i++) if (n >= (size_t)(M[i].off + M[i].n) && !memcmp(p + M[i].off, M[i].b, (size_t)M[i].n)) return (int)i + 1;
    return 0;
}
/* 1 parece cifrado, 0 nao, -1 nao deu para ler. Arquivo com menos de 1 KB nao da amostra */
static int av_encrypted(const char *path, long long *size) {
    struct stat st; const int fd = av_open(path, &st); if (fd < 0) return -1;
    static uint8_t b[65536]; if (size) *size = (long long)st.st_size;
    size_t n = av_read_n(fd, b, sizeof b); int e = 0;
    if (n >= 1024 && !av_magic(b, n)) {
        e = av_randomish(b, n);
        if (!e && st.st_size > (off_t)sizeof b * 4) for (int i = 1; i <= 2 && !e; i++) { const off_t at = i == 1 ? st.st_size / 2 : st.st_size - (off_t)sizeof b; if (lseek(fd, at, SEEK_SET) == at) { n = av_read_n(fd, b, sizeof b); e = av_randomish(b, n); } }
    }
    close(fd); return e;
}
static int av_doc_ext(const char *e) {
    static const char *const D[] = {".doc", ".docx", ".xls", ".xlsx", ".ppt", ".pptx", ".odt", ".ods", ".pdf", ".txt", ".csv", ".jpg", ".jpeg", ".png", ".gif", ".mp3", ".mp4", ".zip", ".sql", ".db", ".json", ".xml", ".html", ".md", ".c", ".h", ".py", ".js", ".java", ".psd", ".dwg", ".bak", ".rtf", ".tif", ".heic", ".mov", ".avi", ".wav", ".pst", ".key", NULL};
    for (int i = 0; D[i]; i++) if (!strcasecmp(e, D[i])) return 1;
    return 0;
}
/* bilhete de resgate: texto curto que casa com a regra ransom-note */
static int av_is_note(const char *path, long long size) {
    if (size < 40 || size > 512 << 10) return 0;
    const char *e = av_ext(path); if (*e && strcasecmp(e, ".txt") && strcasecmp(e, ".html") && strcasecmp(e, ".hta") && strcasecmp(e, ".htm") && strcasecmp(e, ".rtf") && strcasecmp(e, ".md") && av_doc_ext(e)) return 0;
    size_t n; uint8_t *p = av_slurp(path, 512 << 10, &n, NULL); if (!p) return 0;
    AvRes *r = calloc(1, sizeof *r); int hit = 0;
    if (r) { av_rules_run(r, AVK_TEXT, p, n); for (int i = 0; i < r->nf; i++) hit |= !strcmp(r->f[i].id, "ransom-note"); }
    free(r); free(p); return hit;
}

/* ---- iscas ---- */
static const char *const AV_DECOY[4] = {"!katana-decoy-accounts.docx", "!katana-decoy-photos.jpg", "zz-katana-decoy-budget.xlsx", "zz-katana-decoy-notes.txt"};      /* primeiro e ultimo da lista em ordem alfabetica */
static void av_decoy_text(char *b, size_t cap, const char *path) {
    size_t o = (size_t)snprintf(b, cap, "This is a decoy file made by katana (op=decoys). It has no real content: nobody needs to open or change it.\nIf it changes or disappears, some program is altering files in this folder without being asked.\nTo remove it: katana malware decoys PATH action=remove\n%s\n", path);
    while (o + 60 < cap && o < 3000) o += (size_t)snprintf(b + o, cap - o, "decoy line %zu, no real content here\n", o);
}
/* registro: "<sha256> <caminho>" por linha */
static int av_decoy_each(const char *dir, int (*f)(const char *path, const char *sha, void *u), void *u) {      /* f = 1: manter a linha */
    char reg[4400], tmp[4420], l[4500]; snprintf(reg, sizeof reg, "%s", av_state("decoys.txt")); snprintf(tmp, sizeof tmp, "%s.tmp", reg);
    FILE *h = fopen(reg, "r"); if (!h) return 0;
    FILE *w = fopen(tmp, "w"); int n = 0, drop = 0;
    while (fgets(l, sizeof l, h)) { l[strcspn(l, "\n")] = 0; if (strlen(l) < 67) continue; char sha[65]; memcpy(sha, l, 64); sha[64] = 0; int keep = 1; if (av_under(l + 65, dir)) { n++; keep = f(l + 65, sha, u); } if (keep) { if (w) fprintf(w, "%s\n", l); } else drop = 1; }
    fclose(h); if (w) { const int ok = fclose(w) == 0; if (drop && ok) rename(tmp, reg); else unlink(tmp); }
    return n;
}
typedef struct { AvOut *o; int bad, removed, kept, quiet; } AvDc;
static int av_decoy_state(const char *path, const char *sha) {      /* 0 intacta, 1 mudou, 2 sumiu */
    size_t n; uint8_t *p = av_slurp(path, 1 << 20, &n, NULL); char h[65]; if (!p) return 2;
    av_sha256(p, n, h); free(p); return strcmp(h, sha) != 0;
}
static int av_decoy_chk(const char *path, const char *sha, void *u) { AvDc *d = u; const int s = av_decoy_state(path, sha); if (s) { d->bad++; if (!d->quiet) av_p(d->o, "  decoy %s: %s\n", s == 1 ? "CHANGED" : "MISSING (erased or renamed)", AV_CLEAN(path)); } return 1; }
static int av_decoy_rm(const char *path, const char *sha, void *u) { AvDc *d = u; const int s = av_decoy_state(path, sha); if (s == 1) { d->kept++; av_p(d->o, "  kept, because its content changed: %s\n", AV_CLEAN(path)); return 1; } if (s == 0 && unlink(path) != 0) { d->kept++; return 1; } d->removed++; return 0; }
static int av_op_decoys(AvOut *o, const char *dir, const char *act) {
    struct stat st; char q[1200], why[400]; AvDc d = {.o = o};
    if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) return av_err(o, "path must be an existing folder");
    if (!strcmp(act, "check")) { const int n = av_decoy_each(dir, av_decoy_chk, &d); if (!n) av_p(o, "No decoys under %s. action=create puts them there.\n", AV_CLEAN(dir)); else av_p(o, "%d decoy(s) under %s: %d changed or missing%s\n", n, AV_CLEAN(dir), d.bad, d.bad ? ". If nobody touched them, run op=ransom_check now and see op=guide topic=ransomware." : ""); return 0; }
    if (!strcmp(act, "remove")) { const int n = av_decoy_each(dir, av_decoy_rm, &d); av_p(o, "%d decoy(s) registered under %s: %d removed, %d kept\n", n, AV_CLEAN(dir), d.removed, d.kept); return 0; }
    if (strcmp(act, "create")) return av_err(o, "action must be create, check or remove");
    snprintf(q, sizeof q, "Create 4 small decoy files in %s ? They start with !katana-decoy and zz-katana-decoy and can be removed with action=remove.", AV_CLEAN(dir));
    if (!av_confirm(q, why, sizeof why)) return av_err(o, "no decoy was created: %s", why);
    if (!av_mkdirs(av_state(""))) return av_err(o, "cannot create %s", av_state(""));
    int made = 0; FILE *reg = fopen(av_state("decoys.txt"), "a"); if (!reg) return av_err(o, "cannot write %s", av_state("decoys.txt"));
    for (int i = 0; i < 4; i++) {
        char p[4300], b[4096], h[65]; snprintf(p, sizeof p, "%.4100s/%s", dir, AV_DECOY[i]); av_decoy_text(b, sizeof b, p);
        const int fd = open(p, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644); if (fd < 0) { av_p(o, "  not created: %s (%s)\n", AV_CLEAN(p), strerror(errno)); continue; }
        const ssize_t k = write(fd, b, strlen(b)); close(fd); if (k != (ssize_t)strlen(b)) { unlink(p); continue; }
        av_sha256(b, strlen(b), h); fprintf(reg, "%s %s\n", h, p); made++;
    }
    fclose(reg); av_p(o, "%d decoy(s) created in %s. op=watch and op=ransom_check look at them; action=check too.\n", made, AV_CLEAN(dir)); return 0;
}

/* ---- retrato: "<tamanho> <data> <cifrado> <caminho relativo>" ---- */
typedef struct { char *path; long long size, mt; int enc; } AvB;
typedef struct { AvB *v; int n, cap; const char *root; long notes, unread; char note1[700]; long max; } AvBase;
static int av_base_add(AvBase *b, const char *path, long long size, long long mt, int enc) {
    if (b->n == b->cap) { const int c = b->cap ? b->cap * 2 : 1024; AvB *q = realloc(b->v, (size_t)c * sizeof *q); if (!q) return 0; b->v = q; b->cap = c; }
    b->v[b->n++] = (AvB){strdup(path), size, mt, enc}; return 1;
}
static int av_base_visit(const char *path, const struct stat *st, void *u) {
    AvBase *b = u; if (b->n >= b->max) return 0;
    if (!strncmp(av_basename(path), "!katana-decoy-", 14) || !strncmp(av_basename(path), "zz-katana-decoy-", 16)) return 1;
    const int e = av_encrypted(path, NULL); if (e < 0) { b->unread++; return 1; }
    if (!e && av_is_note(path, (long long)st->st_size)) { if (!b->notes++) snprintf(b->note1, sizeof b->note1, "%.699s", path); }
    const char *rel = path + strlen(b->root); while (*rel == '/') rel++;
    return av_base_add(b, rel, (long long)st->st_size, (long long)st->st_mtime, e);
}
static int av_b_cmp(const void *a, const void *b) { return strcmp(((const AvB *)a)->path, ((const AvB *)b)->path); }
static void av_base_free(AvBase *b) { for (int i = 0; i < b->n; i++) free(b->v[i].path); free(b->v); }
static void av_base_file(const char *root, char *o, size_t cap) { char h[65]; av_sha256(root, strlen(root), h); h[24] = 0; snprintf(o, cap, "%s/%s", av_state("baseline"), h); }
static int av_base_load(const char *root, AvBase *b, long long *when) {
    char f[4400], l[4500]; av_base_file(root, f, sizeof f); FILE *h = fopen(f, "r"); if (!h) return 0;
    if (!fgets(l, sizeof l, h)) { fclose(h); return 0; }
    *when = atoll(l);
    while (fgets(l, sizeof l, h)) { l[strcspn(l, "\n")] = 0; long long s, m; int e, k = 0; if (sscanf(l, "%lld %lld %d %n", &s, &m, &e, &k) == 3 && k && l[k]) av_base_add(b, l + k, s, m, e); }
    fclose(h); return 1;
}
static int av_op_baseline(AvOut *o, const char *root, int seconds) {
    struct stat st; if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return av_err(o, "path must be an existing folder");
    AvBase b = {.root = root, .max = 300000}; AvWalk w = {0}; char f[4400], t[4420]; if (!av_mkdirs(av_state("baseline"))) return av_err(o, "cannot create %s", av_state("baseline"));
    g_av_deadline = av_now() + seconds; av_walk(root, av_base_visit, &b, &w, 0); g_av_deadline = 0;
    av_base_file(root, f, sizeof f); snprintf(t, sizeof t, "%s.tmp", f); FILE *h = fopen(t, "w"); if (!h) { av_base_free(&b); return av_err(o, "cannot write %s", t); }
    fprintf(h, "%lld %s\n", (long long)time(NULL), AV_CLEAN(root)); int e = 0, sk = 0; for (int i = 0; i < b.n; i++) { if (strchr(b.v[i].path, '\n')) { sk++; continue; } e += b.v[i].enc; fprintf(h, "%lld %lld %d %s\n", b.v[i].size, b.v[i].mt, b.v[i].enc, b.v[i].path); }
    if (fclose(h) != 0 || rename(t, f) != 0) { unlink(t); av_base_free(&b); return av_err(o, "cannot save the baseline"); }
    av_p(o, "Baseline of %s saved: %d files, %d of them already look encrypted or have random content%s%s\nIt records sizes, dates and appearance, not contents: it is not a backup. Compare later with op=ransom_check.\n", AV_CLEAN(root), b.n, e, w.stopped ? " (INCOMPLETE: stopped at the limit of time or files)" : "", sk ? "; some names could not be recorded" : "");
    if (b.notes) av_p(o, "Attention: %ld file(s) look like a ransom note, for example %s\n", b.notes, AV_CLEAN(b.note1));
    av_base_free(&b); return 0;
}
/* a extensao acrescentada a um nome que ja tinha extensao de documento: "a.docx.xyz" -> ".xyz" */
static const char *av_added_ext(const char *path) {
    const char *b = av_basename(path), *e = av_ext(b); if (!*e || strlen(e) < 3 || av_doc_ext(e)) return NULL;
    char t[300]; snprintf(t, sizeof t, "%.*s", (int)(e - b < 299 ? e - b : 299), b); if (!av_doc_ext(av_ext(t))) return NULL;
    static const char *const OK[] = {".gz", ".bz2", ".xz", ".zst", ".7z", ".gpg", ".asc", ".sig", ".old", ".orig", ".tmp", ".part", ".lock", ".map", ".swp", ".in", ".j2", ".erb", ".tmpl", ".license", ".age", ".enc", ".br", NULL}; for (int i = 0; OK[i]; i++) if (!strcasecmp(e, OK[i])) return NULL;
    return e;
}
typedef struct { char e[24]; int n; } AvExt;
static int av_ext_count(AvExt *x, int n, int max, const char *e) { for (int i = 0; i < n; i++) if (!strcasecmp(x[i].e, e)) { x[i].n++; return n; } if (n < max && strlen(e) < sizeof x[0].e) { snprintf(x[n].e, sizeof x[n].e, "%s", e); x[n].n = 1; return n + 1; } return n; }
static int av_op_ransom_check(AvOut *o, const char *root, int seconds) {
    struct stat st; if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return av_err(o, "path must be an existing folder");
    AvBase b = {.root = root, .max = 300000}, old = {0}; AvWalk w = {0}; long long when = 0; AvDc d = {.o = o, .quiet = 1};
    g_av_deadline = av_now() + seconds; av_walk(root, av_base_visit, &b, &w, 0); g_av_deadline = 0;
    const int dec = av_decoy_each(root, av_decoy_chk, &d), had = av_base_load(root, &old, &when); if (b.n) qsort(b.v, (size_t)b.n, sizeof *b.v, av_b_cmp); if (old.n) qsort(old.v, (size_t)old.n, sizeof *old.v, av_b_cmp);
    int broken = 0, added = 0, nx = 0, top = 0, turned = 0, gone = 0, renamed = 0, shown = 0; AvExt x[64]; char ex[8][300];
    for (int i = 0; i < b.n; i++) {
        const char *a = av_added_ext(b.v[i].path); if (a) { added++; if (b.v[i].enc) nx = av_ext_count(x, nx, 64, a); }      /* main.c.o e parecidos nao contam: so o que tambem parece cifrado */
        const char *e = av_ext(b.v[i].path); const int doc = av_doc_ext(e) && strcasecmp(e, ".key") && strcasecmp(e, ".bak") && strcasecmp(e, ".db") && strcasecmp(e, ".mp3") && strcasecmp(e, ".mov");
        if (b.v[i].enc && (doc || a)) { broken++; if (shown < 8) snprintf(ex[shown++], 300, "%.299s", b.v[i].path); }
    }
    for (int i = 0; i < nx; i++) if (x[i].n > x[top].n) top = i;
    for (int i = 0; i < old.n; i++) {
        const AvB *n = b.n ? bsearch(&old.v[i], b.v, (size_t)b.n, sizeof *b.v, av_b_cmp) : NULL;
        if (n) { turned += n->enc && !old.v[i].enc; continue; }
        gone++; const size_t l = strlen(old.v[i].path); int lo = 0, hi = b.n;      /* sumiu: ha um com o mesmo nome e algo a mais? */
        while (lo < hi) { const int m = (lo + hi) / 2; if (strcmp(b.v[m].path, old.v[i].path) < 0) lo = m + 1; else hi = m; }
        if (lo < b.n && !strncmp(b.v[lo].path, old.v[i].path, l) && b.v[lo].path[l] == '.') { renamed++; if (b.v[lo].enc && !old.v[i].enc) turned++; }
    }
    const int T = b.n ? b.n : 1, topn = nx ? x[top].n : 0; int pts = 0;
    if (d.bad) pts += 60;
    if (b.notes) pts += b.notes > 2 ? 60 : 35;
    if (turned >= 10 || (turned >= 3 && turned * 3 > (old.n ? old.n : 1))) pts += 60;
    if (topn >= 10 || (topn >= 3 && topn * 3 > T)) pts += 40;
    if (broken >= 10 || (broken >= 3 && broken * 3 > T)) pts += 40;
    if (renamed >= 10) pts += 20;
    av_p(o, "%s: %s\n", AV_CLEAN(root), pts >= 60 ? "STRONG SIGNS OF RANSOMWARE (files were encrypted or altered in mass)" : pts >= 35 ? "some signs: look at the items below before concluding" : "no sign of mass encryption");
    av_p(o, "files read %d%s; documents that look encrypted %d; names with an extra extension %d%s%s%s; ransom notes %ld; decoys %d, touched %d\n", b.n, w.stopped ? " (INCOMPLETE: limit of time or files)" : "", broken, added, topn ? " (most common " : "", topn ? AV_CLEAN(x[top].e) : "", topn ? ")" : "", b.notes, dec, d.bad);
    if (had) { char t[40]; av_date(when, t, sizeof t); av_p(o, "since the baseline of %s: %d became encrypted, %d renamed with something added, %d missing of %d\n", t, turned, renamed, gone, old.n); } else av_p(o, "No baseline of this folder: op=baseline on a healthy folder makes the next check more precise.\n");
    for (int i = 0; i < shown; i++) av_p(o, "  looks encrypted: %s\n", AV_CLEAN(ex[i]));
    if (b.notes) av_p(o, "  possible note: %s\n", AV_CLEAN(b.note1));
    if (b.unread + w.denied) av_p(o, "NOT examined: %ld without permission\n", b.unread + w.denied);
    if (pts >= 35) av_p(o, "If this is not something the user did (own encryption, compressed data): disconnect the machine from the network and from backup disks NOW, do not delete anything, and follow op=guide topic=ransomware.\n");
    av_base_free(&b); av_base_free(&old); av_end(o, 1); return 0;
}

/* ---- ao vivo ---- */
#ifdef __linux__
#include <poll.h>
#include <signal.h>
#include <sys/inotify.h>
static volatile sig_atomic_t g_av_stop; static void av_on_int(int s) { (void)s; g_av_stop = 1; }
typedef struct { int fd, n, cap, full; char **dir; long seen; } AvW;      /* dir[wd] = pasta */
static void av_w_add(AvW *w, const char *path, int depth) {
    if (depth > 64 || av_under(path, av_state(""))) return;
    const int wd = inotify_add_watch(w->fd, path, IN_CLOSE_WRITE | IN_MOVED_FROM | IN_MOVED_TO | IN_CREATE | IN_DELETE | IN_ONLYDIR | IN_DONT_FOLLOW); if (wd < 0) { if (errno == ENOSPC) w->full = 1; return; }
    if (wd >= w->cap) { const int c = wd * 2 + 64; char **q = realloc(w->dir, (size_t)c * sizeof *q); if (!q) return; memset(q + w->cap, 0, (size_t)(c - w->cap) * sizeof *q); w->dir = q; w->cap = c; }
    if (!w->dir[wd]) w->n++;
    free(w->dir[wd]); w->dir[wd] = strdup(path);
    DIR *d = opendir(path); if (!d) return;
    for (struct dirent *e; !w->full && (e = readdir(d)); ) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; char p[4300]; struct stat st; if (snprintf(p, sizeof p, "%s/%s", path, e->d_name) >= (int)sizeof p) continue; if (lstat(p, &st) == 0 && S_ISDIR(st.st_mode)) av_w_add(w, p, depth + 1); }
    closedir(d);
}
enum { AVE_ENC, AVE_REN, AVE_DEL, AVE_NOTE, AVE_DECOY, AVE_KINDS };
static const int AVE_PTS[AVE_KINDS] = {10, 8, 1, 35, 100}, AVE_CAP[AVE_KINDS] = {200, 200, 20, 70, 200};      /* apagar muito nao basta (limpeza comum) */
typedef struct { double t; int k; unsigned h; char p[300]; } AvEv;
typedef struct { AvEv e[512]; int n; } AvWin;
static void av_ev(AvWin *v, int k, const char *path, double now, double win) {
    int j = 0; for (int i = 0; i < v->n; i++) if (now - v->e[i].t <= win) v->e[j++] = v->e[i];
    v->n = j; unsigned h = 2166136261u; for (const char *s = path; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    for (int i = 0; i < v->n; i++) if (v->e[i].k == k && v->e[i].h == h) return;      /* o mesmo arquivo conta uma vez por janela */
    if (v->n == 512) { memmove(v->e, v->e + 1, sizeof v->e[0] * 511); v->n--; }
    AvEv *e = &v->e[v->n++]; e->t = now; e->k = k; e->h = h; snprintf(e->p, sizeof e->p, "%.299s", path);
}
static int av_win_pts(const AvWin *v, double now, double win, int *c) { memset(c, 0, sizeof(int) * AVE_KINDS); for (int i = 0; i < v->n; i++) if (now - v->e[i].t <= win) c[v->e[i].k]++; int p = 0; for (int k = 0; k < AVE_KINDS; k++) { const int q = c[k] * AVE_PTS[k]; p += q > AVE_CAP[k] ? AVE_CAP[k] : q; } return p; }
static int av_is_decoy(const char *path) { const char *b = av_basename(path); for (int i = 0; i < 4; i++) if (!strcmp(b, AV_DECOY[i])) return 1; return 0; }
/* quem tem arquivo aberto na pasta neste momento: candidatos, nao culpados */
static void av_who(AvOut *o, const char *root) {
    DIR *d = opendir("/proc"); int n = 0; if (!d) return;
    for (struct dirent *e; n < 12 && (e = readdir(d)); ) {
        if (!isdigit((unsigned char)e->d_name[0]) || atoi(e->d_name) == (int)getpid()) continue;
        char p[700], t[4200]; snprintf(p, sizeof p, "/proc/%s/fd", e->d_name); DIR *f = opendir(p); if (!f) continue;
        for (struct dirent *g; (g = readdir(f)); ) { snprintf(p, sizeof p, "/proc/%s/fd/%s", e->d_name, g->d_name); const ssize_t k = readlink(p, t, sizeof t - 1); if (k <= 0) continue; t[k] = 0; if (!av_under(t, root)) continue;
            char x[4200] = "?"; snprintf(p, sizeof p, "/proc/%s/exe", e->d_name); const ssize_t m = readlink(p, x, sizeof x - 1); if (m > 0) x[m] = 0;
            if (!n++) av_p(o, "Processes with files open in the folder right now (candidates, not proof):\n");
            av_p(o, "  pid %s  %s\n", e->d_name, AV_CLEAN(x)); break; }
        closedir(f);
    }
    closedir(d); if (!n) av_p(o, "No process visible to this user has files open in the folder now.\n");
}
static int av_op_watch(AvOut *o, const char *root, int seconds, int limit) {      /* devolve 3 no alarme */
    struct stat st; if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return av_err(o, "path must be an existing folder");
    AvW w = {.fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC)}; if (w.fd < 0) return av_err(o, "the system gave no file watcher (%s)", strerror(errno));
    AvWin *v = calloc(1, sizeof *v); if (!v) { close(w.fd); return av_err(o, "out of memory"); }
    av_w_add(&w, root, 0); const double win = 10, t0 = av_now(); int alarm = 0, lost = 0, c[AVE_KINDS] = {0}, rc = 0;
    static char buf[1 << 16] __attribute__((aligned(8))); char from[4300] = ""; unsigned cookie = 0;
    struct sigaction sa = {.sa_handler = av_on_int}, s0, s1; g_av_stop = 0; sigaction(SIGINT, &sa, &s0); sigaction(SIGTERM, &sa, &s1);
    while (!alarm && !g_av_stop && (seconds <= 0 || av_now() - t0 < seconds)) {
        struct pollfd pf = {.fd = w.fd, .events = POLLIN}; if (poll(&pf, 1, 500) <= 0) continue;
        const ssize_t k = read(w.fd, buf, sizeof buf); if (k <= 0) continue;
        for (ssize_t i = 0; i < k && !alarm; ) {
            const struct inotify_event *e = (const struct inotify_event *)(buf + i); i += (ssize_t)(sizeof *e + e->len); const double now = av_now();
            if (e->mask & IN_Q_OVERFLOW) { lost = 1; continue; }
            if (e->wd < 0 || e->wd >= w.cap || !w.dir[e->wd]) continue;
            if (e->mask & IN_IGNORED) { free(w.dir[e->wd]); w.dir[e->wd] = NULL; w.n--; continue; }
            if (!e->len) continue;
            char p[4300]; if (snprintf(p, sizeof p, "%s/%s", w.dir[e->wd], e->name) >= (int)sizeof p) continue;
            if (e->mask & IN_ISDIR) { if (e->mask & (IN_CREATE | IN_MOVED_TO)) av_w_add(&w, p, 1); continue; }
            w.seen++;
            if (av_is_decoy(p) && (e->mask & (IN_CLOSE_WRITE | IN_MOVED_FROM | IN_DELETE))) av_ev(v, AVE_DECOY, p, now, win);
            if (e->mask & IN_DELETE) av_ev(v, AVE_DEL, p, now, win);
            if (e->mask & IN_MOVED_FROM) { snprintf(from, sizeof from, "%s", p); cookie = e->cookie; }
            if (e->mask & IN_MOVED_TO) { const size_t l = strlen(from); if (cookie == e->cookie && ((!strncmp(p, from, l) && p[l] == '.' && av_added_ext(p)) || (av_doc_ext(av_ext(from)) && !av_doc_ext(av_ext(p)) && av_encrypted(p, NULL) == 1))) av_ev(v, AVE_REN, p, now, win); }
            if (e->mask & (IN_CLOSE_WRITE | IN_MOVED_TO)) { long long sz = 0; if (av_encrypted(p, &sz) == 1) av_ev(v, AVE_ENC, p, now, win); else if ((e->mask & IN_CLOSE_WRITE) && av_is_note(p, sz)) av_ev(v, AVE_NOTE, p, now, win); }
            alarm = av_win_pts(v, now, win, c) >= limit;
        }
    }
    sigaction(SIGINT, &s0, NULL); sigaction(SIGTERM, &s1, NULL);
    if (alarm) {
        rc = 3; av_p(o, "ALARM: behaviour of ransomware in %s, after %.1f s of watching\nin the last %.0f s: %d file(s) written with encrypted-looking content, %d renamed with a strange extension, %d erased, %d ransom note(s), %d decoy(s) touched\n", AV_CLEAN(root), av_now() - t0, win, c[AVE_ENC], c[AVE_REN], c[AVE_DEL], c[AVE_NOTE], c[AVE_DECOY]);
        for (int i = v->n > 6 ? v->n - 6 : 0; i < v->n; i++) av_p(o, "  %s\n", AV_CLEAN(v->e[i].p));
        av_who(o, root);
        av_p(o, "Nothing was blocked: katana only watches. If the user did not start this (own encryption, a sync or backup program): disconnect the network and the backup disks, suspend the process rather than restart the machine (its memory may hold the key), then op=guide topic=ransomware.\n");
    } else av_p(o, "Watched %s for %.0f s: %ld file events, no mass encryption seen.\n", AV_CLEAN(root), av_now() - t0, w.seen);
    if (w.full) av_p(o, "INCOMPLETE: the system limit of watched folders was reached (%d); part of the tree was not watched (fs.inotify.max_user_watches).\n", w.n);
    if (lost) av_p(o, "Some events were lost: too many at once.\n");
    for (int i = 0; i < w.cap; i++) free(w.dir[i]);
    free(w.dir); free(v); close(w.fd); av_end(o, 1); return rc;
}
#else
static int av_op_watch(AvOut *o, const char *root, int seconds, int limit) { (void)root; (void)seconds; (void)limit; return av_err(o, "live watching works only on Linux; use op=baseline and op=ransom_check"); }
#endif
