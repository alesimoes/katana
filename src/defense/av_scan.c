/* ---------- defense/av_scan.c: varredura de um arquivo e de uma pasta ---------- */
#define AV_HASH_MAX (4ll << 30)             /* maior que isso: sem resumo do arquivo inteiro */
static size_t g_av_max = (size_t)64 << 20;  /* bytes examinados de cada arquivo */
/* resumo do arquivo inteiro, lendo aos pedacos; md5 e sha1 so se a lista do usuario os usa */
static int av_hash_fd(int fd, char *hex, const char **known) {
    CyHash h, m, s; cy_hash_init(&h, CYH_SHA256); cy_hash_init(&m, CYH_MD5); cy_hash_init(&s, CYH_SHA1);
    uint8_t *b = malloc(1 << 20), d[64]; if (!b) return 0;
    lseek(fd, 0, SEEK_SET); int ok = 1;
    for (size_t k; (k = av_read_n(fd, b, 1 << 20)) > 0; ) { cy_hash_add(&h, b, k); if (g_avh_md5) cy_hash_add(&m, b, k); if (g_avh_sha1) cy_hash_add(&s, b, k); if (av_late()) { ok = 0; break; } }
    free(b);
    char x[65]; cy_hash_end(&h, d); av_hex(d, 32, hex); *known = av_hash_find(hex);
    if (!*known && g_avh_md5) { cy_hash_end(&m, d); av_hex(d, 16, x); *known = av_hash_find(x); }
    if (!*known && g_avh_sha1) { cy_hash_end(&s, d); av_hex(d, 20, x); *known = av_hash_find(x); }
    if (!ok) *known = NULL;
    return ok;
}
/* analisa um arquivo; 0 se nao deu para ler (errno). hex[0] = 0 se ficou sem resumo */
static int av_file(const char *path, AvRes *r, char *hex, struct stat *st) {
    av_rules_init(); hex[0] = 0; g_av_unpacked = 0;
    size_t n; uint8_t *p = av_slurp(path, g_av_max, &n, st); if (!p) return 0;
    if ((long long)n < (long long)st->st_size) { r->partial = 1; av_hit(r, 0, 0, "large-file", "only the first %zu MB of %lld MB were examined", g_av_max >> 20, (long long)st->st_size >> 20); }
    const char *known = NULL; struct stat s2;
    if ((long long)st->st_size <= AV_HASH_MAX) { const int fd = av_open(path, &s2); if (fd >= 0) { if (!av_hash_fd(fd, hex, &known)) hex[0] = 0; close(fd); } }
    if (known) av_hit(r, 100, 1, "known-hash", "same hash as a known sample: %s", known);
    av_analyze(r, p, n, path, -1, 0);
    free(p);
    return 1;
}
static void av_print_finds(AvOut *o, const AvRes *r) { for (int i = 0; i < r->nf; i++) av_p(o, "    - %s: %s\n", r->f[i].id, r->f[i].txt); }
static int av_op_file(AvOut *o, const char *path) {
    AvRes *r = calloc(1, sizeof *r); char hex[65], d[40]; struct stat st; if (!r) return av_err(o, "out of memory");
    char *facts = calloc(1, 16384); AvOut fo = {.p = facts, .cap = 16384}; r->facts = facts ? &fo : NULL;
    if (!av_file(path, r, hex, &st)) { free(facts); free(r); return av_err(o, "cannot read %s as a common file (%s)", AV_CLEAN(path), errno == EINVAL || errno == ELOOP ? "it is a folder, a link or a device; use op=scan for a folder" : strerror(errno)); }
    av_date((long long)st.st_mtime, d, sizeof d);
    av_p(o, "%s\nverdict: %s (score %d; %d or more is suspicious)%s\ntype %s, %lld bytes, mode %04o, owner %u, changed %s\nsha256 %s\n", AV_CLEAN(path), av_verdict(r), r->pts, AV_SUSPECT, r->partial ? " - examined only in part" : "",
         AV_KIND[r->kind], (long long)st.st_size, (unsigned)st.st_mode & 07777, (unsigned)st.st_uid, d, hex[0] ? hex : "(not computed)");
    if (r->nf) { av_p(o, "signs:\n"); av_print_finds(o, r); }
    if (facts && facts[0]) av_p(o, "structure:\n%s", facts);
    if (r->known || r->pts >= AV_SUSPECT) av_p(o, "Next: do not open it. Confirm with another opinion (search the sha256 in a public reputation service; sending the file itself shares its content), then op=quarantine, which can be undone.\n");
    free(facts); free(r); av_end(o, 1); return 0;
}

typedef struct { char *path; AvRes *r; char hex[65]; } AvHitFile;
typedef struct { AvHitFile *f; int n, cap; long notes, kinds[AVK_N], partial, unread; long long bytes; long max; long seen; } AvScan;
static int av_scan_visit(const char *path, const struct stat *st0, void *u) {
    AvScan *s = u; struct stat st; char hex[65]; (void)st0;
    if (s->seen >= s->max) return 0;
    AvRes *r = calloc(1, sizeof *r); if (!r) return 0;
    if (!av_file(path, r, hex, &st)) { s->unread++; free(r); return 1; }
    s->seen++; s->bytes += st.st_size; s->kinds[r->kind]++; if (r->partial) s->partial++;
    if (r->known || r->pts >= AV_SUSPECT) {
        if (s->n == s->cap) { const int c = s->cap ? s->cap * 2 : 32; AvHitFile *q = realloc(s->f, (size_t)c * sizeof *q); if (!q) { free(r); return 0; } s->f = q; s->cap = c; }
        s->f[s->n].path = strdup(path); s->f[s->n].r = r; snprintf(s->f[s->n++].hex, 65, "%s", hex); return 1;
    }
    if (r->pts) s->notes++;
    free(r); return 1;
}
static int av_hf_cmp(const void *a, const void *b) { const AvRes *x = ((const AvHitFile *)a)->r, *y = ((const AvHitFile *)b)->r; return x->known != y->known ? y->known - x->known : y->pts - x->pts; }
static int av_op_scan(AvOut *o, const char *path, int seconds, long max) {
    struct stat st; if (lstat(path, &st) != 0) return av_err(o, "cannot read %s (%s)", AV_CLEAN(path), strerror(errno));
    if (S_ISREG(st.st_mode)) return av_op_file(o, path);
    if (!S_ISDIR(st.st_mode)) return av_err(o, "%s is a link or a device; give the real file or folder", AV_CLEAN(path));
    if (!av_rules_init()) return av_err(o, "%s", g_avr.err);
    AvScan s = {.max = max}; AvWalk w = {0}; const double t0 = av_now(); g_av_deadline = t0 + seconds;
    av_walk(path, av_scan_visit, &s, &w, 0); g_av_deadline = 0;
    int known = 0; for (int i = 0; i < s.n; i++) known += s.f[i].r->known;
    av_p(o, "%s: %ld files examined (%lld MB) in %ld folders, %.1f s: %d known, %d suspicious, %ld with weak signs only\n", AV_CLEAN(path), s.seen, s.bytes >> 20, w.dirs, av_now() - t0, known, s.n - known, s.notes);
    if (w.stopped) av_p(o, "INCOMPLETE: stopped at the limit of %s. Give a smaller folder, or raise %s.\n", s.seen >= max ? "files" : "time", s.seen >= max ? "max_files" : "seconds");
    if (w.denied || s.unread) av_p(o, "NOT examined: %ld without permission or unreadable (they need the system administrator)\n", w.denied + s.unread);
    if (s.partial) av_p(o, "examined only in part: %ld (too large, damaged, or with password)\n", s.partial);
    if (g_avr.err[0]) av_p(o, "your rules file has an error, and the rules after it were not used: %s\n", g_avr.err);
    if (s.n) qsort(s.f, (size_t)s.n, sizeof *s.f, av_hf_cmp);
    for (int i = 0; i < s.n; i++) {
        av_p(o, "\n[%s, score %d] %s (%s)\n    sha256 %s\n", av_verdict(s.f[i].r), s.f[i].r->pts, AV_CLEAN(s.f[i].path), AV_KIND[s.f[i].r->kind], s.f[i].hex[0] ? s.f[i].hex : "-");
        av_print_finds(o, s.f[i].r); free(s.f[i].path); free(s.f[i].r);
    }
    free(s.f);
    if (s.n) av_p(o, "\nSuspicious is not proven: security tools, packed programs, test files and texts about malware also match. Look at each with op=file before op=quarantine.\n");
    av_end(o, 1); return 0;
}
