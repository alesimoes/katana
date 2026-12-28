/* decode_win.c: o que a decodificacao tem de proprio no Windows (incluida por decode.c): o plugin e um script do sh do Git, e "alguem ainda
 * grava este arquivo" e perguntado ao sistema na abertura */
typedef struct { VdPpm s; VdFrameFn fn; char *out; size_t ocap, on; } VdPipe;
static int vd_pipe_in(void *u, const void *b, size_t n) {
    VdPipe *p = u;
    if (!p->fn) { size_t c = n; if (c > p->ocap - 1 - p->on) c = p->ocap - 1 - p->on; memcpy(p->out + p->on, b, c); p->on += c; return 1; }
    if (p->s.cap - p->s.n < n) { const size_t k = p->s.cap * 2 + n; uint8_t *q = k < (size_t)1 << 30 ? realloc(p->s.b, k) : NULL; if (!q) { p->s.cap = 0; return 0; } p->s.b = q; p->s.cap = k; }
    memcpy(p->s.b + p->s.n, b, n); p->s.n += n; vd_ppm_feed(&p->s);
    return !p->s.stop && !p->s.bad;
}
static int vd_run(char *const *argv, int tmo, VdFrameFn fn, void *u, char *out, size_t ocap, int *nframes, char *err, size_t ecap) {
    char ef[1100], q[5000], eb[1200] = ""; size_t en = 0; const char *t = getenv("TMPDIR"); Buf c = {0}; WinProc w; VdPipe p; memset(&p, 0, sizeof p);
    if (nframes) *nframes = 0;
    if (!win_sh()) { snprintf(err, ecap, "the video decoder " WP_NOSH); return 0; }
    snprintf(ef, sizeof ef, "%.1000s/katana-video-XXXXXX", t && *t ? t : "/tmp"); const int fd = mkstemp(ef); if (fd < 0) { snprintf(err, ecap, "cannot write a temporary file"); return 0; }
    close(fd); buf_str(&c, "exec");
    int ok = 1; for (int i = 0; argv[i] && ok; i++) { ok = shq(argv[i], q, sizeof q); if (ok) { buf_str(&c, " "); buf_str(&c, q); } }
    if (ok && shq(ef, q, sizeof q)) { buf_str(&c, " 2>"); buf_str(&c, q); }
    p.fn = fn; p.s.fn = fn; p.s.u = u; p.out = out; p.ocap = ocap; p.s.cap = 1 << 20; p.s.b = malloc(p.s.cap);
    ok = ok && p.s.b && win_spawn_sh(&w, c.p, NULL, NULL, WP_OUT); free(c.p);
    const int rc = ok ? win_pump(&w, tmo * 1000, &g_stop, vd_pipe_in, &p) : -1;
    FILE *f = fopen(ef, "rb"); if (f) { en = fread(eb, 1, sizeof eb - 1, f); fclose(f); } remove(ef); eb[en] = 0;
    free(p.s.b); if (out && ocap) out[p.on] = 0;
    if (nframes) *nframes = p.s.i;
    if (p.s.stop || (rc == 0 && !p.s.bad) || (rc >= 0 && p.s.i > 0 && !p.s.bad)) return 1;      /* arquivo cortado no fim: vale o que saiu */
    if (!ok) { snprintf(err, ecap, "cannot start the video decoder"); return 0; }
    char ln[400]; vd_text(ln, sizeof ln, (const uint8_t *)(strncmp(eb, "error: ", 7) ? eb : eb + 7), en);
    snprintf(err, ecap, "%s", rc == WIN_STOPPED ? "interrupted by the user" : rc == WIN_LATE ? "the video decoder took too long; ask for a shorter part with from and to" : !p.s.cap ? "out of memory for the video" : p.s.bad ? "the video decoder returned something that is not a picture" : ln[0] ? ln : "the video decoder failed");
    return 0;
}
static int vd_growing(const char *path, const struct stat *st) {
    const HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);      /* sem dividir a escrita: falha se alguem tem o arquivo aberto para gravar */
    if (h == INVALID_HANDLE_VALUE) { if (GetLastError() == ERROR_SHARING_VIOLATION) return 1; } else CloseHandle(h);
    const long long age = (long long)time(NULL) - (long long)st->st_mtime; if (age > 5 || age < -5) return 0;
    struct stat s2; usleep(1500000);
    return stat(path, &s2) != 0 || s2.st_size != st->st_size || s2.st_mtime != st->st_mtime;
}
