/* ---------- defense/av_quar.c: quarentena reversivel ----------
 * O arquivo sai do lugar e vai para ~/.katana/malware/quarantine/<id>.q (pasta 0700, arquivo 0600) com cada byte trocado por XOR 0xA5: nao e
 * sigilo, e so para que ninguem o execute sem querer e outro antivirus nao o apague dali. <id>.info guarda o que desfaz a mudanca. O original
 * so e apagado depois que a copia foi gravada, relida e conferida. Toda operacao que mexe num arquivo pergunta ao usuario, e sem usuario nao faz. */
#define AV_QMAX (1ll << 30)
typedef struct { char id[40], path[4200], sha[65], reason[300]; unsigned mode, uid, gid; long long mtime, when, size; } AvQ;
#ifdef _WIN32
#define av_abs(p) wc_abs(p)
#define AV_UNHOLD(fd) (close(fd), fd = -1)      /* aqui um arquivo aberto nao se apaga */
#else
#define av_abs(p) ((p)[0] == '/')
#define AV_UNHOLD(fd) ((void)0)
#endif
static void av_esc_nl(FILE *f, const char *k, const char *v) { fprintf(f, "%s ", k); for (; *v; v++) { if (*v == '\n' || *v == '\\' || *v == '\r') fprintf(f, "\\%02x", (unsigned char)*v); else fputc(*v, f); } fputc('\n', f); }
static int av_q_load(const char *id, AvQ *q) {
    for (const char *s = id; *s; s++) if (!isalnum((unsigned char)*s) && *s != '-') return 0;
    if (!*id || strlen(id) > 38) return 0;
    char f[4400], l[9000]; snprintf(f, sizeof f, "%s/%s.info", av_state("quarantine"), id); FILE *h = fopen(f, "r"); if (!h) return 0;
    memset(q, 0, sizeof *q); snprintf(q->id, sizeof q->id, "%s", id);
    while (fgets(l, sizeof l, h)) {
        l[strcspn(l, "\n")] = 0; char *v = strchr(l, ' '); if (!v) continue;
        *v++ = 0;
        char *w = v; for (char *s = v; *s; ) if (*s == '\\' && s[1] && s[2]) { char x[3] = {s[1], s[2], 0}; *w++ = (char)strtol(x, NULL, 16); s += 3; } else *w++ = *s++;
        *w = 0;
        if (!strcmp(l, "path")) snprintf(q->path, sizeof q->path, "%s", v); else if (!strcmp(l, "sha256")) snprintf(q->sha, sizeof q->sha, "%s", v); else if (!strcmp(l, "reason")) snprintf(q->reason, sizeof q->reason, "%s", v);
        else if (!strcmp(l, "mode")) q->mode = (unsigned)strtoul(v, NULL, 8); else if (!strcmp(l, "uid")) q->uid = (unsigned)atol(v); else if (!strcmp(l, "gid")) q->gid = (unsigned)atol(v);
        else if (!strcmp(l, "mtime")) q->mtime = atoll(v); else if (!strcmp(l, "when")) q->when = atoll(v); else if (!strcmp(l, "size")) q->size = atoll(v);
    }
    fclose(h); return av_abs(q->path) && strlen(q->sha) == 64;
}
/* copia de um descritor para outro com o XOR; devolve o tamanho e o resumo do lado claro. clear = 1: a entrada ja esta clara. out < 0: so confere */
static long long av_q_copy(int in, int out, int clear, char *hex) {
    uint8_t *b = malloc(1 << 20), d[32]; long long t = 0; if (!b) return -1;
    CyHash h; cy_hash_init(&h, CYH_SHA256);
    for (size_t k; (k = av_read_n(in, b, 1 << 20)) > 0; t += (long long)k) {
        if (clear) cy_hash_add(&h, b, k);
        for (size_t i = 0; i < k; i++) b[i] ^= 0xA5;
        if (!clear) cy_hash_add(&h, b, k);
        for (size_t o = 0; out >= 0 && o < k; ) { const ssize_t w = write(out, b + o, k - o); if (w < 0 && errno == EINTR) continue; if (w <= 0) { free(b); return -1; } o += (size_t)w; }
    }
    free(b); cy_hash_end(&h, d); av_hex(d, 32, hex); return t;
}
static int av_op_quarantine(AvOut *o, const char *path, const char *reason) {
    char real[4200], dir[4200]; struct stat st, s2; int fd = av_open(path, &st);
    if (fd < 0) return av_err(o, "cannot quarantine %s: %s", AV_CLEAN(path), errno == EINVAL || errno == ELOOP ? "only common files, one at a time (not folders or links)" : strerror(errno));
    #define AV_QFAIL(...) do { if (fd >= 0) close(fd); return av_err(o, __VA_ARGS__); } while (0)
    /* caminho real da pasta: a volta precisa funcionar de qualquer lugar */
    snprintf(dir, sizeof dir, "%s", path); char *sl = strrchr(dir, '/'); if (!sl) snprintf(dir, sizeof dir, "."); else if (sl == dir) dir[1] = 0; else *sl = 0;
    char *rd = realpath(dir, NULL); if (!rd) AV_QFAIL("cannot resolve the folder of %s", AV_CLEAN(path));
    snprintf(real, sizeof real, "%s%s%s", rd, strcmp(rd, "/") ? "/" : "", av_basename(path)); free(rd);
    static const char *const SYS[] = {"/bin", "/sbin", "/lib", "/lib32", "/lib64", "/usr/bin", "/usr/sbin", "/usr/lib", "/usr/lib64", "/usr/libexec", "/boot", "/etc", "/System", "/proc", "/sys", "/dev", NULL};
    for (int i = 0; SYS[i]; i++) if (av_under(real, SYS[i])) AV_QFAIL("%s belongs to the operating system: removing it can stop the machine from starting. If it was changed, reinstall the package it belongs to, or treat the machine as compromised (op=guide topic=incident)", AV_CLEAN(real));
#ifdef _WIN32
    { const char *wd = getenv("SystemRoot"); char sr[600]; snprintf(sr, sizeof sr, "%s", wd && *wd ? wd : "C:/Windows"); wc_slashes(sr); if (!_strnicmp(real, sr, strlen(sr)) && (real[strlen(sr)] == '/' || !real[strlen(sr)])) AV_QFAIL("%s belongs to the operating system: removing it can stop the machine from starting. Repair it with `sfc /scannow`, or treat the machine as compromised (op=guide topic=incident)", AV_CLEAN(real)); }
#endif
    if (av_under(real, av_state(""))) AV_QFAIL("%s is already inside katana's own folder", AV_CLEAN(real));
    if (st.st_size > AV_QMAX) AV_QFAIL("%s is larger than 1 GB", AV_CLEAN(real));
    char q[5200], why[400]; snprintf(q, sizeof q, "Move this file to the quarantine? It can be restored later. File: %s (%lld bytes)", AV_CLEAN(real), (long long)st.st_size);
    if (!av_confirm(q, why, sizeof why)) AV_QFAIL("the file was NOT moved: %s", why);
    if (!av_mkdirs(av_state("quarantine"))) AV_QFAIL("cannot create %s (%s)", av_state("quarantine"), strerror(errno));
    uint8_t rnd[4]; if (!cy_random(rnd, 4)) AV_QFAIL("the system gave no random bytes");
    char id[40], fq[4400], fi[4400], h1[65], h2[65], rh[9]; av_hex(rnd, 4, rh); time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm); char ds[20]; strftime(ds, sizeof ds, "%Y%m%d", &tm); snprintf(id, sizeof id, "%s-%s", ds, rh);
    snprintf(fq, sizeof fq, "%s/%s.q", av_state("quarantine"), id); snprintf(fi, sizeof fi, "%s/%s.info", av_state("quarantine"), id);
    const int out = open(fq, O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600); if (out < 0) AV_QFAIL("cannot write in the quarantine (%s)", strerror(errno));
    long long n = av_q_copy(fd, out, 1, h1), m = -1; int ok = n >= 0 && fsync(out) == 0;
    if (ok) { lseek(out, 0, SEEK_SET); m = av_q_copy(out, -1, 0, h2); ok = m == n && !strcmp(h1, h2); }
    close(out);
    FILE *f = NULL; if (ok) { const int k = open(fi, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600); f = k >= 0 ? fdopen(k, "w") : NULL; }
    if (f) {
        av_esc_nl(f, "path", real); av_esc_nl(f, "sha256", h1); av_esc_nl(f, "reason", reason ? reason : "");
        fprintf(f, "mode %o\nuid %u\ngid %u\nmtime %lld\nwhen %lld\nsize %lld\n", (unsigned)st.st_mode & 07777, (unsigned)st.st_uid, (unsigned)st.st_gid, (long long)st.st_mtime, (long long)now, n);
        ok = fflush(f) == 0 && fsync(fileno(f)) == 0; if (fclose(f) != 0) ok = 0;
    } else ok = 0;
    AvQ chk; if (ok && (!av_q_load(id, &chk) || strcmp(chk.path, real) || strcmp(chk.sha, h1))) ok = 0;
    /* o arquivo ainda e o mesmo que foi copiado? */
    if (ok && (lstat(real, &s2) != 0 || s2.st_ino != st.st_ino || s2.st_dev != st.st_dev || s2.st_size != st.st_size || s2.st_mtime != st.st_mtime)) { unlink(fq); unlink(fi); AV_QFAIL("%s changed during the copy; nothing was moved. Something is writing to it: find the program first", AV_CLEAN(real)); }
    if (ok) AV_UNHOLD(fd);
    if (!ok || unlink(real) != 0) { const int e = errno; unlink(fq); unlink(fi); AV_QFAIL("the file was NOT moved (%s); it is still in its place", ok ? strerror(e) : "the copy could not be written and checked"); }
    if (fd >= 0) close(fd);
    av_p(o, "Moved to the quarantine: %s\nid %s, sha256 %s\nTo undo: op=restore id=%s. A program already running from this file keeps running until it is stopped or the machine restarts.\n", AV_CLEAN(real), id, h1, id);
    if (st.st_nlink > 1) av_p(o, "Attention: the file has %ld other name(s) on the disk (hard links); they still exist.\n", (long)st.st_nlink - 1);
    #undef AV_QFAIL
    return 0;
}
static int av_op_restore(AvOut *o, const char *id, const char *to) {
    AvQ *q = malloc(sizeof *q); char fq[4400], h[65], why[400], qs[9000], dst[4200]; if (!q) return av_err(o, "out of memory");
    if (!av_q_load(id, q)) { free(q); return av_err(o, "no file with id %s in the quarantine; op=quarantine_list shows them", AV_CLEAN(id)); }
    snprintf(dst, sizeof dst, "%s", to && *to ? to : q->path);
    int in = -1, out = -1, rc = 0; struct stat st; snprintf(fq, sizeof fq, "%s/%s.q", av_state("quarantine"), id);
    if (lstat(dst, &st) == 0) { rc = av_err(o, "%s already exists; nothing is overwritten. Give another path in to=", AV_CLEAN(dst)); goto end; }
    if ((in = av_open(fq, &st)) < 0) { rc = av_err(o, "the stored copy %s cannot be read (%s)", fq, strerror(errno)); goto end; }
    if (av_q_copy(in, -1, 0, h) != q->size || strcmp(h, q->sha)) { rc = av_err(o, "the stored copy does not match its hash: it was changed or damaged, and was not restored"); goto end; }
    snprintf(qs, sizeof qs, "Take this file OUT of the quarantine and put it back? It was kept because: %s. File: %s", q->reason[0] ? AV_CLEAN(q->reason) : "no reason written", AV_CLEAN(dst));
    if (!av_confirm(qs, why, sizeof why)) { rc = av_err(o, "the file was NOT restored: %s", why); goto end; }
    if ((out = open(dst, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0) { rc = av_err(o, "cannot create %s (%s)", AV_CLEAN(dst), strerror(errno)); goto end; }
    lseek(in, 0, SEEK_SET);
    if (av_q_copy(in, out, 0, h) != q->size || strcmp(h, q->sha) || fsync(out) != 0) { unlink(dst); rc = av_err(o, "the write failed (%s); the file is still in the quarantine", strerror(errno)); goto end; }
    /* setuid e setgid nao voltam: um programa suspeito nao recupera poder sozinho */
    if (fchown(out, q->uid, q->gid) != 0) { /* sem ser root o dono continua sendo quem restaurou */ }
    fchmod(out, q->mode & 0777); struct timespec t[2] = {{.tv_sec = (time_t)q->mtime}, {.tv_sec = (time_t)q->mtime}}; futimens(out, t);
    AV_UNHOLD(in);
    unlink(fq); { char fi[4400]; snprintf(fi, sizeof fi, "%s/%s.info", av_state("quarantine"), id); unlink(fi); }
    av_p(o, "Restored: %s (sha256 checked)%s\n", AV_CLEAN(dst), q->mode & 07000 ? "; the special permission bits (setuid/setgid) were not given back" : "");
end:
    if (in >= 0) close(in);
    if (out >= 0) close(out);
    free(q); return rc;
}
static int av_op_qlist(AvOut *o) {
    DIR *d = opendir(av_state("quarantine")); int n = 0; AvQ *q = malloc(sizeof *q);
    for (struct dirent *e; d && q && (e = readdir(d)); ) {
        const size_t l = strlen(e->d_name); if (l < 6 || l > 44 || strcmp(e->d_name + l - 5, ".info")) continue;
        char id[48], t[40]; snprintf(id, sizeof id, "%.*s", (int)(l - 5), e->d_name); if (!av_q_load(id, q)) continue;
        av_date(q->when, t, sizeof t); n++; av_p(o, "%s  %s  %lld bytes  %s\n    sha256 %s%s%s\n", id, t, q->size, AV_CLEAN(q->path), q->sha, q->reason[0] ? "\n    reason: " : "", AV_CLEAN(q->reason));
    }
    if (d) closedir(d);
    free(q); if (!n) av_p(o, "The quarantine is empty (%s).\n", av_state("quarantine")); else av_p(o, "%d file(s). op=restore id=... puts one back; op=quarantine_delete id=... erases it for good.\n", n);
    return 0;
}
static int av_op_qdelete(AvOut *o, const char *id) {
    AvQ *q = malloc(sizeof *q); char f[4400], qs[5000], why[400]; if (!q) return av_err(o, "out of memory");
    if (!av_q_load(id, q)) { free(q); return av_err(o, "no file with id %s in the quarantine; op=quarantine_list shows them", AV_CLEAN(id)); }
    snprintf(qs, sizeof qs, "Erase this file FOR GOOD? This cannot be undone. File: %s", AV_CLEAN(q->path)); free(q);
    if (!av_confirm(qs, why, sizeof why)) return av_err(o, "nothing was erased: %s", why);
    snprintf(f, sizeof f, "%s/%s.q", av_state("quarantine"), id); if (unlink(f) != 0 && errno != ENOENT) return av_err(o, "cannot erase (%s)", strerror(errno));
    snprintf(f, sizeof f, "%s/%s.info", av_state("quarantine"), id); unlink(f);
    av_p(o, "Erased from the quarantine: %s\n", id); return 0;
}
