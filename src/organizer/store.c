/* ---------- organizer/store.c: o arquivo do assistente pessoal (docs/organizer.md) ----------
 * Tarefas, lembretes, compromissos, notas, contatos e rotinas ficam num arquivo de texto so, na maquina do dono:
 *     ~/.katana/organizer/organizer.txt (KATANA_ORGANIZER muda o caminho), 0600, uma linha por item:
 *     <tipo>\t<id>\t<chave>=<valor>\t...        com \\ \n \t escapados; tipo: t r e n c u
 * A primeira linha guarda o proximo numero (um id nunca e reusado). Linha que nao se entende e guardada como esta e regravada: nada do dono
 * some por causa de uma versao diferente. Gravacao: trava (flock) + temporario + fsync + rename; duas sessoes podem gravar ao mesmo tempo.
 * Item apagado vai para o fim de organizer.txt.deleted e volta com action=restore. */
#ifndef _WIN32
#include <sys/file.h>
#endif
#define OG_MAXFILE (64u << 20)
typedef struct { char *k, *v; } OgF;
typedef struct { char kind; char id[14]; OgF *f; int n; char *raw; } OgIt;      /* raw: linha que nao se entendeu */
typedef struct { OgIt *it; int n, cap, next, lock; char path[1200]; } OgDb;
static const char g_og_kinds[] = "trencu";
static const char *const g_og_kname[] = {"task", "reminder", "event", "note", "contact", "routine"};
static const char *og_kname(char k) { const char *p = k ? strchr(g_og_kinds, k) : NULL; return p ? g_og_kname[p - g_og_kinds] : "?"; }

static void og_pf(Buf *b, const char *fmt, ...) {
    char s[1200]; va_list ap; va_start(ap, fmt); const int n = vsnprintf(s, sizeof s, fmt, ap); va_end(ap);
    if (n < (int)sizeof s) { buf_str(b, s); return; }
    char *m = (char *)malloc((size_t)n + 1); if (!m) return;
    va_start(ap, fmt); vsnprintf(m, (size_t)n + 1, fmt, ap); va_end(ap); buf_add(b, m, (size_t)n); free(m);
}
static const char *og_get(const OgIt *it, const char *k) { for (int i = 0; i < it->n; i++) if (!strcmp(it->f[i].k, k)) return it->f[i].v; return ""; }
static int og_has(const OgIt *it, const char *k) { return og_get(it, k)[0] != 0; }
static void og_set(OgIt *it, const char *k, const char *v) {      /* vazio ou NULL apaga o campo */
    char *nv = v && *v ? strdup(v) : NULL;      /* copia antes: v pode ser o proprio valor antigo */
    for (int i = 0; i < it->n; i++) if (!strcmp(it->f[i].k, k)) {
        free(it->f[i].v);
        if (nv) { it->f[i].v = nv; return; }
        free(it->f[i].k); memmove(&it->f[i], &it->f[i + 1], sizeof(OgF) * (size_t)(it->n - i - 1)); it->n--; return; }
    if (!nv) return;
    it->f = (OgF *)realloc(it->f, sizeof(OgF) * (size_t)(it->n + 1));
    it->f[it->n].k = strdup(k); it->f[it->n++].v = nv;
}
static void og_setn(OgIt *it, const char *k, double v) { char b[40]; snprintf(b, sizeof b, "%.0f", v); og_set(it, k, b); }
static void og_it_free(OgIt *it) { for (int i = 0; i < it->n; i++) { free(it->f[i].k); free(it->f[i].v); } free(it->f); free(it->raw); memset(it, 0, sizeof *it); }
static OgIt *og_push(OgDb *db) {
    if (db->n == db->cap) { db->cap = db->cap ? db->cap * 2 : 64; db->it = (OgIt *)realloc(db->it, sizeof(OgIt) * (size_t)db->cap); }
    OgIt *it = &db->it[db->n++]; memset(it, 0, sizeof *it); return it;
}
static OgIt *og_new(OgDb *db, char kind, double now) {
    OgIt *it = og_push(db); it->kind = kind; snprintf(it->id, sizeof it->id, "%c%d", kind, db->next++);
    og_setn(it, "created", now); og_setn(it, "fired", now); return it;
}
static OgIt *og_byid(OgDb *db, const char *id) { for (int i = 0; i < db->n; i++) if (db->it[i].kind && !strcasecmp(db->it[i].id, id)) return &db->it[i]; return NULL; }
static void og_remove(OgDb *db, OgIt *it) { const int i = (int)(it - db->it); og_it_free(it); memmove(it, it + 1, sizeof(OgIt) * (size_t)(db->n - i - 1)); db->n--; }

static void og_line(Buf *b, const OgIt *it) {      /* o item como uma linha do arquivo */
    if (it->raw) { buf_str(b, it->raw); buf_str(b, "\n"); return; }
    og_pf(b, "%c\t%s", it->kind, it->id);
    for (int i = 0; i < it->n; i++) {
        buf_str(b, "\t"); buf_str(b, it->f[i].k); buf_str(b, "=");
        for (const char *p = it->f[i].v; *p; p++) {
            if (*p == '\\') buf_str(b, "\\\\"); else if (*p == '\n') buf_str(b, "\\n"); else if (*p == '\t') buf_str(b, "\\t");
            else if ((unsigned char)*p < 32) buf_str(b, " "); else buf_add(b, p, 1); }
    }
    buf_str(b, "\n");
}
static int og_parse(OgIt *it, char *l) {      /* 0 = nao e um item */
    if (!*l || !strchr(g_og_kinds, *l) || l[1] != '\t') return 0;
    char *p = l + 2, *t = strchr(p, '\t'); const size_t il = t ? (size_t)(t - p) : strlen(p);
    if (il < 2 || il >= sizeof it->id || *p != *l) return 0;
    it->kind = *l; memcpy(it->id, p, il); it->id[il] = 0;
    for (p = t; p; p = t) {
        p++; t = strchr(p, '\t'); if (t) *t = 0;
        char *eq = strchr(p, '='); if (!eq) continue;
        *eq = 0; char *v = eq + 1, *o = v;
        for (char *q = v; *q; q++) { if (*q == '\\' && q[1]) { q++; *o++ = *q == 'n' ? '\n' : *q == 't' ? '\t' : *q; } else *o++ = *q; }
        *o = 0; og_set(it, p, v);
    }
    return 1;
}
static void og_path(char *out, size_t cap) {
    const char *e = getenv("KATANA_ORGANIZER"); if (e && *e) { snprintf(out, cap, "%s", e); return; }
    char h[1024]; agent_home(h, sizeof h); snprintf(out, cap, "%s/.katana/organizer/organizer.txt", h);
}
static void og_mkdirs(const char *file) {
    char d[1200]; snprintf(d, sizeof d, "%s", file);
    for (char *p = d + 1; *p; p++) if (*p == '/' || *p == '\\') { const char c = *p; *p = 0;
#ifdef _WIN32
        CreateDirectoryA(d, NULL);
#else
        mkdir(d, 0700);
#endif
        *p = c; }
}
static FILE *og_create(const char *p) {      /* arquivo novo so do dono */
#ifdef _WIN32
    return fopen(p, "wb");
#else
    remove(p); const int fd = open(p, O_WRONLY | O_CREAT | O_EXCL, 0600); return fd < 0 ? NULL : fdopen(fd, "wb");
#endif
}
static void og_unlock(OgDb *db) {
#ifndef _WIN32
    if (db->lock >= 0) close(db->lock);
#endif
    db->lock = -1;
}
static void og_free(OgDb *db) { for (int i = 0; i < db->n; i++) og_it_free(&db->it[i]); free(db->it); db->it = NULL; db->n = db->cap = 0; og_unlock(db); }
/* le o arquivo; wr = 1 trava ate og_free. 0 = erro, em err (o arquivo existe e nao pode ser lido: nunca se grava por cima dele) */
static int og_open(OgDb *db, int wr, char *err, size_t ecap) {
    memset(db, 0, sizeof *db); db->lock = -1; db->next = 1; og_path(db->path, sizeof db->path);
#ifndef _WIN32
    if (wr) {
        char lp[1210]; snprintf(lp, sizeof lp, "%s.lock", db->path); og_mkdirs(db->path);
        db->lock = open(lp, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (db->lock < 0) { snprintf(err, ecap, "cannot write in the folder of %s: %s", db->path, strerror(errno)); return 0; }
        int got = 0; for (int i = 0; i < 100 && !(got = flock(db->lock, LOCK_EX | LOCK_NB) == 0); i++) usleep(50000);
        if (!got) { og_unlock(db); snprintf(err, ecap, "another katana is writing %s; try again", db->path); return 0; }
    }
#else
    if (wr) og_mkdirs(db->path);
#endif
    FILE *f = fopen(db->path, "rb");
    if (!f) { if (errno == ENOENT) return 1; snprintf(err, ecap, "cannot read %s: %s", db->path, strerror(errno)); og_unlock(db); return 0; }
    Buf b = {0}; char t[65536]; size_t n; while ((n = fread(t, 1, sizeof t, f)) > 0 && b.n < OG_MAXFILE) buf_add(&b, t, n);
    const int bad = ferror(f) || b.n >= OG_MAXFILE; fclose(f);
    if (bad) { free(b.p); snprintf(err, ecap, "cannot read %s whole (error or too large)", db->path); og_unlock(db); return 0; }
    buf_add(&b, "", 1);
    for (char *l = b.p, *nx; l && *l; l = nx) {
        nx = strchr(l, '\n'); if (nx) *nx++ = 0;
        if (!*l) continue;
        if (!strncmp(l, "#katana organizer ", 18)) { const char *q = strstr(l, " next "); if (q && atoi(q + 6) > db->next) db->next = atoi(q + 6); continue; }
        char *keep = strdup(l); OgIt *it = og_push(db);
        if (og_parse(it, l)) { free(keep); const int k = atoi(it->id + 1); if (k >= db->next) db->next = k + 1; } else { og_it_free(it); it->raw = keep; }
    }
    free(b.p); return 1;
}
static int og_save(OgDb *db, char *err, size_t ecap) {      /* 1 = gravado */
    char t[1210]; snprintf(t, sizeof t, "%s.tmp", db->path); Buf b = {0};
    og_pf(&b, "#katana organizer 1 next %d\n", db->next);
    for (int i = 0; i < db->n; i++) og_line(&b, &db->it[i]);
    FILE *f = og_create(t); int ok = f != NULL;
    if (f) { ok = fwrite(b.p, 1, b.n, f) == b.n && fflush(f) == 0;
#ifndef _WIN32
        if (ok && fsync(fileno(f)) != 0) ok = 0;
#endif
        if (fclose(f) != 0) ok = 0; }
    free(b.p);
#ifdef _WIN32
    if (ok) remove(db->path);
#endif
    if (ok && rename(t, db->path) != 0) ok = 0;
    if (!ok) { snprintf(err, ecap, "could not save %s: %s", db->path, strerror(errno)); remove(t); }
    return ok;
}
/* guarda o item no fim de <arquivo>.deleted antes de apagar */
static int og_trash(const OgDb *db, const OgIt *it) {
    char p[1210]; snprintf(p, sizeof p, "%s.deleted", db->path); Buf b = {0}; og_line(&b, it); int ok = 0;
#ifndef _WIN32
    const int fd = open(p, O_WRONLY | O_CREAT | O_APPEND, 0600); if (fd >= 0) { ok = write(fd, b.p, b.n) == (ssize_t)b.n; close(fd); }
#else
    FILE *f = fopen(p, "ab"); if (f) { ok = fwrite(b.p, 1, b.n, f) == b.n; if (fclose(f)) ok = 0; }
#endif
    free(b.p); return ok;
}
static int og_untrash(OgDb *db, const char *id) {      /* a ultima versao apagada volta com o mesmo id */
    char p[1210]; snprintf(p, sizeof p, "%s.deleted", db->path); FILE *f = fopen(p, "rb"); if (!f) return 0;
    Buf b = {0}; char t[8192]; size_t n; while ((n = fread(t, 1, sizeof t, f)) > 0) buf_add(&b, t, n); fclose(f); buf_add(&b, "", 1);
    OgIt last = {0}; int found = 0;
    for (char *l = b.p, *nx; l && *l; l = nx) { nx = strchr(l, '\n'); if (nx) *nx++ = 0; OgIt it = {0}; if (og_parse(&it, l) && !strcasecmp(it.id, id)) { og_it_free(&last); last = it; found = 1; } else og_it_free(&it); }
    free(b.p); if (found) *og_push(db) = last;
    return found;
}
