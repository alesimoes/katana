/* ---------- video: decodificacao por programa de fora (docs/video.md) ----------
 * O katana nao tem decodificador de video. Um plugin opcional (pasta com os arquivos `video` e `run`, em ~/.katana/plugins/ ou ao lado
 * do executavel; plugins/ffmpeg e o que vem no repositorio) entrega quadros parados em PPM na saida padrao. So arquivos comuns, locais e
 * ja gravados entram: nada de endereco de rede, dispositivo, tela ou arquivo que outro programa ainda esta gravando. */
typedef int (*VdFrameFn)(void *u, int i, const uint8_t *rgb, int w, int h);      /* 0 = pare */

static int vd_is(const char *path) {      /* extensao de video; .ts e .mts com texto dentro sao codigo, nao video */
    int hit = 0; for (int i = 0; VD_EXT[i]; i++) if (ct_ext_is(path, VD_EXT[i])) hit = 1;
    if (!hit || !(ct_ext_is(path, ".ts") || ct_ext_is(path, ".mts"))) return hit;
    uint8_t b[512]; const char *k; FILE *f = fopen(path, "rb"); const size_t n = f ? fread(b, 1, sizeof b, f) : 0; if (f) fclose(f);
    return vd_magic(b, n, &k) != VDK_NONE;
}

#ifndef _WIN32
#include <sys/resource.h>
#endif
static int vd_plugin(char *run, size_t cap) {      /* o executavel `run` do primeiro plugin com o arquivo `video`; a pasta pessoal ganha */
    char dirs[2][1100]; int nd = 0; char h[1000]; agent_home(h, sizeof h);
    snprintf(dirs[nd++], sizeof dirs[0], "%s/.katana/plugins", h);
    char self[1000]; const ssize_t l = readlink("/proc/self/exe", self, sizeof self - 1);
    if (l > 0) { self[l] = 0; char *sl = strrchr(self, '/'); if (sl) { *sl = 0; snprintf(dirs[nd++], sizeof dirs[0], "%s/plugins", self); } }
    for (int i = 0; i < nd; i++) {
        char best[80] = ""; DIR *d = opendir(dirs[i]); struct dirent *e; char p[1400];
        while (d && (e = readdir(d))) {
            if (e->d_name[0] == '.' || strlen(e->d_name) > 60) continue;
            snprintf(p, sizeof p, "%s/%s/video", dirs[i], e->d_name); if (access(p, R_OK) != 0) continue;
            snprintf(p, sizeof p, "%s/%s/run", dirs[i], e->d_name); if (access(p, X_OK) != 0) continue;
            if (!best[0] || strcmp(e->d_name, best) < 0) snprintf(best, sizeof best, "%.79s", e->d_name);
        }
        if (d) closedir(d);
        if (best[0]) { snprintf(run, cap, "%s/%s/run", dirs[i], best); return 1; }
    }
    return 0;
}
#define VD_NOPLUG "no video decoder plugin found (plugins/ffmpeg next to the katana executable, or ~/.katana/plugins/ffmpeg; it needs ffmpeg installed)"

typedef struct { uint8_t *b; size_t n, cap; int i, stop, bad; VdFrameFn fn; void *u; } VdPpm;
/* consome os quadros PPM completos do que ja chegou */
static void vd_ppm_feed(VdPpm *s) {
    size_t at = 0;
    while (!s->stop && !s->bad) {
        const uint8_t *p = s->b + at; const size_t n = s->n - at; size_t k = 2; int v[3], g = 0;
        if (n < 11) break;
        if (p[0] != 'P' || p[1] != '6') { s->bad = 1; break; }
        for (; g < 3; g++) {
            while (k < n && isspace(p[k])) k++;
            int x = 0, dg = 0; while (k < n && isdigit(p[k]) && dg < 6) { x = x * 10 + p[k++] - '0'; dg++; }
            if (k >= n) break;
            if (!dg) { s->bad = 1; break; }
            v[g] = x;
        }
        if (s->bad || g < 3) break;
        k++;                                                        /* um separador e comecam os pontos */
        if (v[0] < 1 || v[1] < 1 || v[0] > 8192 || v[1] > 8192 || v[2] != 255) { s->bad = 1; break; }
        const size_t px = (size_t)v[0] * v[1] * 3;
        if (n < k + px) break;
        if (!s->fn(s->u, s->i++, p + k, v[0], v[1])) s->stop = 1;
        at += k + px;
    }
    if (at) { memmove(s->b, s->b + at, s->n - at); s->n -= at; }
}
#ifdef _WIN32
#include "video/decode_win.c"
#else
/* roda o plugin sem shell. fn: a saida e PPM; sem fn: texto em out. 0 = erro, com o motivo em err */
static int vd_run(char *const *argv, int tmo, VdFrameFn fn, void *u, char *out, size_t ocap, int *nframes, char *err, size_t ecap) {
    int po[2], pe[2];
    if (nframes) *nframes = 0;
    if (pipe(po) != 0) { snprintf(err, ecap, "cannot start the video decoder"); return 0; }
    if (pipe(pe) != 0) { close(po[0]); close(po[1]); snprintf(err, ecap, "cannot start the video decoder"); return 0; }
    fflush(stdout); fflush(stderr);
    const pid_t pid = fork();
    if (pid < 0) { close(po[0]); close(po[1]); close(pe[0]); close(pe[1]); snprintf(err, ecap, "cannot start the video decoder"); return 0; }
    if (pid == 0) {
        setsid(); if (setpriority(PRIO_PROCESS, 0, 10) != 0) { /* segue na prioridade normal */ }
        const int nl = open("/dev/null", O_RDONLY); if (nl >= 0) dup2(nl, 0);
        dup2(po[1], 1); dup2(pe[1], 2);
        for (int i = 3; i < 256; i++) close(i);
        execv(argv[0], argv); _exit(127);
    }
    close(po[1]); close(pe[1]);      /* antes do reap_add: o vigia nasce ali e herdaria as pontas de escrita, e o fim da saida nunca chegaria */
    fcntl(po[0], F_SETFD, FD_CLOEXEC); fcntl(pe[0], F_SETFD, FD_CLOEXEC);
    setpgid(pid, pid); reap_add(pid);
    VdPpm s; memset(&s, 0, sizeof s); s.fn = fn; s.u = u;
    char eb[1200]; size_t en = 0, on = 0; const double t0 = now_sec(); int oo = 1, eo = 1, why = 0;
    s.cap = 1 << 20; s.b = malloc(s.cap);
    while (s.b && (oo || eo) && !s.stop && !s.bad) {
        if (g_stop) { why = 1; break; }
        if (now_sec() - t0 > tmo) { why = 2; break; }
        struct pollfd pf[2] = { { oo ? po[0] : -1, POLLIN, 0 }, { eo ? pe[0] : -1, POLLIN, 0 } };
        if (poll(pf, 2, 200) <= 0) continue;
        if (pf[1].revents) { char t[512]; const ssize_t r = read(pe[0], t, sizeof t); if (r <= 0) eo = 0; else { size_t c = (size_t)r; if (c > sizeof eb - 1 - en) c = sizeof eb - 1 - en; memcpy(eb + en, t, c); en += c; } }
        if (pf[0].revents) {
            if (s.cap - s.n < 65536) { uint8_t *nb = s.cap < (size_t)512 << 20 ? realloc(s.b, s.cap * 2) : NULL; if (!nb) { why = 3; break; } s.b = nb; s.cap *= 2; }
            const ssize_t r = read(po[0], s.b + s.n, s.cap - s.n);
            if (r <= 0) oo = 0;
            else if (fn) { s.n += (size_t)r; vd_ppm_feed(&s); }
            else { size_t c = (size_t)r; if (c > ocap - 1 - on) c = ocap - 1 - on; memcpy(out + on, s.b, c); on += c; }
        }
    }
    close(po[0]); close(pe[0]);
    if (oo || eo) { kill(-pid, SIGTERM); kill(pid, SIGTERM); }
    int st = 0, done = 0;
    for (int i = 0; i < 200 && !done; i++) { done = waitpid(pid, &st, WNOHANG) == pid; if (!done) usleep(10000); }
    if (!done) { kill(-pid, SIGKILL); waitpid(pid, &st, 0); }
    if (!s.b) why = 3;
    free(s.b);
    if (out && ocap) out[on] = 0;
    if (nframes) *nframes = s.i;
    if (s.stop) return 1;
    if (why == 0 && !s.bad && WIFEXITED(st) && WEXITSTATUS(st) == 0) return 1;
    if (why == 0 && s.i > 0 && !s.bad) return 1;                      /* arquivo cortado no fim: vale o que saiu */
    eb[en] = 0; char ln[400]; vd_text(ln, sizeof ln, (const uint8_t *)(strncmp(eb, "error: ", 7) ? eb : eb + 7), en);
    snprintf(err, ecap, "%s", why == 1 ? "interrupted by the user" : why == 2 ? "the video decoder took too long; ask for a shorter part with from and to" : why == 3 ? "out of memory for the video" : s.bad ? "the video decoder returned something that is not a picture" : ln[0] ? ln : "the video decoder failed");
    return 0;
}

/* alguem ainda esta gravando este arquivo? (descritor aberto para escrita, ou tamanho/data mudando agora) */
static int vd_growing(const char *path, const struct stat *st) {
    DIR *d = opendir("/proc"); struct dirent *e; int hit = 0;
    while (d && !hit && (e = readdir(d))) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        char fd[300]; snprintf(fd, sizeof fd, "/proc/%.20s/fd", e->d_name);
        DIR *q = opendir(fd); struct dirent *g;
        while (q && !hit && (g = readdir(q))) {
            if (g->d_name[0] == '.') continue;
            char p[400]; struct stat s2; snprintf(p, sizeof p, "%s/%.20s", fd, g->d_name);
            if (stat(p, &s2) != 0 || s2.st_ino != st->st_ino || s2.st_dev != st->st_dev) continue;
            snprintf(p, sizeof p, "/proc/%.20s/fdinfo/%.20s", e->d_name, g->d_name);
            FILE *f = fopen(p, "r"); char l[120]; unsigned fl = 0;
            while (f && fgets(l, sizeof l, f)) if (sscanf(l, "flags: %o", &fl) == 1) break;
            if (f) fclose(f);
            hit = (fl & 3) != 0;
        }
        if (q) closedir(q);
    }
    if (d) closedir(d);
    if (hit) return 1;
    const long long age = (long long)time(NULL) - (long long)st->st_mtime;
    if (age > 5 || age < -5) return 0;
    struct stat s2; usleep(1500000);
    return stat(path, &s2) != 0 || s2.st_size != st->st_size || s2.st_mtime != st->st_mtime;
}
#endif

/* abre o arquivo: confere que e um video gravado e le os metadados. 0 = erro em err */
static int vd_open(const char *path, VdMeta *m, char *err, size_t ecap) {
    struct stat st; memset(m, 0, sizeof *m);
    if (stat(path, &st) != 0) { snprintf(err, ecap, "%.900s does not exist", path); return 0; }
    if (!S_ISREG(st.st_mode)) { snprintf(err, ecap, "only recorded video files can be read, not devices, streams or folders"); return 0; }
    FILE *f = fopen(path, "rb"); if (!f) { snprintf(err, ecap, "cannot open %.900s", path); return 0; }
    uint8_t b[512]; const char *kn; const size_t n = fread(b, 1, sizeof b, f); const int k = vd_magic(b, n, &kn);
    m->size = (long long)st.st_size; m->mtime = (long long)st.st_mtime; snprintf(m->kind, sizeof m->kind, "%s", kn);
    if (k == VDK_NONE) { fclose(f); snprintf(err, ecap, "%.900s is not a video in a known container (MP4, MOV, MKV, WebM, AVI, MPEG-TS, MPEG-PS, FLV, Ogg, ASF)", path); return 0; }
    if (vd_growing(path, &st)) { fclose(f); snprintf(err, ecap, "this file is still being written. Only finished recordings are analyzed, never something in progress; try again after the recording ends"); return 0; }
    if (k == VDK_MP4) vd_mp4(f, m->size, m); else if (k == VDK_MKV) vd_mkv(f, m->size, m); else if (k == VDK_AVI) vd_avi(f, m);
    fclose(f);
    m->native = m->dur > 0 && m->w > 0;
    if (!m->native || m->fps <= 0) {                                      /* o que faltou, pelo plugin */
        char run[1500], o[4000], e2[600]; 
        if (vd_plugin(run, sizeof run)) {
            char *av[] = { run, (char *)"probe", (char *)path, NULL };
            if (vd_run(av, 60, NULL, NULL, o, sizeof o, NULL, e2, sizeof e2)) for (char *l = o, *nx; l && *l; l = nx) {
                nx = strchr(l, '\n'); if (nx) *nx++ = 0;
                char *v = strchr(l, '='); if (!v) continue; *v++ = 0;
                if (!strcmp(l, "duration") && m->dur <= 0) m->dur = atof(v);
                else if (!strcmp(l, "width") && m->w <= 0) m->w = atoi(v);
                else if (!strcmp(l, "height") && m->h <= 0) m->h = atoi(v);
                else if (!strcmp(l, "rotation") && !m->native) { const int r = atoi(v); if (r % 180) { const int t = m->w; m->w = m->h; m->h = t; } m->rot = ((-r) % 360 + 360) % 360; }
                else if (!strcmp(l, "avg_frame_rate") && m->fps <= 0) { int a = 0, c = 0; if (sscanf(v, "%d/%d", &a, &c) == 2 && c > 0) m->fps = (double)a / c; }
                else if (!strcmp(l, "video_codec") && !m->vcodec[0]) vd_text(m->vcodec, sizeof m->vcodec, (uint8_t *)v, strlen(v));
                else if (!strcmp(l, "audio_codec") && !m->acodec[0]) vd_text(m->acodec, sizeof m->acodec, (uint8_t *)v, strlen(v));
                else if (!strcmp(l, "sample_rate") && !m->arate) m->arate = atoi(v);
                else if (!strcmp(l, "channels") && !m->ach) m->ach = atoi(v);
            }
        }
    }
    if (!(m->dur >= 0 && m->dur < 1e7)) m->dur = 0;
    return 1;
}
