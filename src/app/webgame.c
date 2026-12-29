/* ---------- app/webgame.c: o servidor de um jogo de navegador que carrega arquivos (modelos, chao, historia) ----------
 * Uma pagina aberta do disco nao pode ler arquivos nem carregar modulos; esta serve a pasta do jogo so para esta maquina (127.0.0.1), so leitura.
 * `katana game run <pasta>` abre o navegador nela; `katana game check` usa a mesma, numa porta livre, enquanto confere. O jogo se declara
 * com <meta name="katana" content="serve"> no index.html. Incluido por game.c. */
#ifdef _WIN32
static int gw_start(const char *dir, int port) { (void)dir; (void)port; fprintf(stderr, "error: the server of browser games is not available on Windows yet\n"); return 0; }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
static char g_gw_root[4200]; static int g_gw_ls = -1, g_gw_port, g_gw_live;
static const char *gw_type(const char *p) {
    static const char *const T[][2] = {{".html", "text/html; charset=utf-8"}, {".js", "text/javascript; charset=utf-8"}, {".css", "text/css; charset=utf-8"}, {".json", "application/json"}, {".txt", "text/plain; charset=utf-8"}, {".glb", "model/gltf-binary"}, {".png", "image/png"}, {".jpg", "image/jpeg"}, {".webp", "image/webp"}, {".ogg", "audio/ogg"}, {".mp3", "audio/mpeg"}, {".wav", "audio/wav"}, {".wasm", "application/wasm"}};
    const char *e = strrchr(p, '.'); if (e) for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(e, T[i][0])) return T[i][1];
    return "application/octet-stream";
}
static int gw_send(int s, const char *p, size_t n) { while (n) { const ssize_t k = send(s, p, n, MSG_NOSIGNAL); if (k <= 0) { if (k < 0 && errno == EINTR) continue; return 0; } p += k; n -= (size_t)k; } return 1; }
static void gw_head(int s, const char *status, const char *type, long long n) { char h[400]; const int k = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %lld\r\nCache-Control: no-cache\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", status, type, n); gw_send(s, h, (size_t)k); }
/* o caminho pedido, ja decodificado, dentro da pasta; NULL = nao serve: nada de "..", de arquivo oculto nem de atalho para fora */
static int gw_path(char *q, char *out, size_t cap) {
    q[strcspn(q, "?#")] = 0; char *w = q; for (char *r = q; *r; r++) { unsigned v; if (*r == '%') { if (!isxdigit((unsigned char)r[1]) || !isxdigit((unsigned char)r[2]) || sscanf(r + 1, "%2x", &v) != 1 || !v) return 0; *w++ = (char)v; r += 2; } else *w++ = *r; } *w = 0;
    if (q[0] != '/' || strstr(q, "/.") || strchr(q, '\\')) return 0;
    char p[8400]; snprintf(p, sizeof p, "%s%s%s", g_gw_root, q, q[strlen(q) - 1] == '/' ? "index.html" : ""); char full[PATH_MAX]; if (!realpath(p, full)) return 0;
    const size_t n = strlen(g_gw_root); return !strncmp(full, g_gw_root, n) && full[n] == '/' && snprintf(out, cap, "%s", full) < (int)cap;
}
static void gw_answer(int s) {
    char b[8200]; size_t n = 0; b[0] = 0; while (!strstr(b, "\r\n\r\n")) { if (n >= sizeof b - 1) return; const ssize_t k = recv(s, b + n, sizeof b - 1 - n, 0); if (k <= 0) return; n += (size_t)k; b[n] = 0; }
    const int head = !strncmp(b, "HEAD ", 5); if (!head && strncmp(b, "GET ", 4)) { gw_head(s, "405 Method Not Allowed", "text/plain", 0); return; }
    const char *h = strcasestr(b, "\r\nHost:"); if (h) { h += 7; while (*h == ' ') h++; }      /* outro nome no Host: uma pagina de fora se passando por esta maquina */
    if (!h || !((!strncmp(h, "127.0.0.1", 9) && strchr(":\r", h[9])) || (!strncasecmp(h, "localhost", 9) && strchr(":\r", h[9])))) { gw_head(s, "403 Forbidden", "text/plain", 0); return; }
    char *q = b + (head ? 5 : 4), path[PATH_MAX]; q[strcspn(q, " \r\n")] = 0; struct stat st; int f = -1;
    if (!gw_path(q, path, sizeof path) || (f = open(path, O_RDONLY | O_CLOEXEC)) < 0 || fstat(f, &st) || !S_ISREG(st.st_mode)) { if (f >= 0) close(f); gw_head(s, "404 Not Found", "text/plain", 0); return; }
    gw_head(s, "200 OK", gw_type(path), (long long)st.st_size);
    if (!head) { char *t = malloc(1 << 18); ssize_t k; while (t && (k = read(f, t, 1 << 18)) > 0) if (!gw_send(s, t, (size_t)k)) break; free(t); }
    close(f);
}
static void *gw_one(void *a) { const int s = (int)(intptr_t)a; gw_answer(s); shutdown(s, SHUT_WR); close(s); __atomic_sub_fetch(&g_gw_live, 1, __ATOMIC_RELAXED); return NULL; }
static void *gw_loop(void *a) {
    (void)a; for (;;) {
        const int s = accept(g_gw_ls, NULL, NULL); if (s < 0) { if (errno == EINTR || errno == ECONNABORTED || errno == EMFILE) { usleep(1000); continue; } return NULL; }
        fcntl(s, F_SETFD, FD_CLOEXEC); const struct timeval tv = {20, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        pthread_t t; if (__atomic_add_fetch(&g_gw_live, 1, __ATOMIC_RELAXED) > 64 || pthread_create(&t, NULL, gw_one, (void *)(intptr_t)s)) { __atomic_sub_fetch(&g_gw_live, 1, __ATOMIC_RELAXED); close(s); continue; } pthread_detach(t);
    }
}
static int gw_start(const char *dir, int port) {      /* a porta, ou 0; atende numa linha a parte ate o processo acabar */
    if (!realpath(dir, g_gw_root)) { fprintf(stderr, "error: cannot open %s\n", dir); return 0; }
    const int s = socket(AF_INET, SOCK_STREAM, 0), one = 1; struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); socklen_t l = sizeof a;
    if (s < 0) return 0;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); fcntl(s, F_SETFD, FD_CLOEXEC); pthread_t t;
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 64) || getsockname(s, (struct sockaddr *)&a, &l)) { fprintf(stderr, "error: cannot listen on 127.0.0.1:%d: %s\n", port, strerror(errno)); close(s); return 0; }
    g_gw_ls = s; g_gw_port = ntohs(a.sin_port); if (pthread_create(&t, NULL, gw_loop, NULL)) { close(s); return 0; } pthread_detach(t); return g_gw_port;
}
#endif
static int gw_served(const char *dir) {      /* o jogo pede servidor? */
    char p[4500]; snprintf(p, sizeof p, "%s/index.html", dir); size_t n = 0; char *t = mcp_slurp(p, &n); const int ok = t && strstr(t, "name=\"katana\" content=\"serve\""); free(t); return ok;
}
static int gw_run(const char *dir, int argc, char **argv) {
    int port = 0, show = 1; for (int i = 0; i < argc; i++) { if (!strcmp(argv[i], "--no-open")) show = 0; else if (!strcmp(argv[i], "--port") && i + 1 < argc && (port = atoi(argv[i + 1])) > 0 && port < 65536) i++; else { fprintf(stderr, "usage: katana game run <folder> [--port N] [--no-open]\n"); return 2; } }
    const int got = gw_start(dir, port); if (!got) return 1;
    char url[60]; snprintf(url, sizeof url, "http://127.0.0.1:%d/", got); printf("game: %s (this machine only; Ctrl+C ends it)\n", url); fflush(stdout);
#ifndef _WIN32
    if (show && mcp_which("xdg-open")) { const pid_t c = fork(); if (c == 0) { const int n = open("/dev/null", O_RDWR); setsid(); if (n >= 0) { dup2(n, 0); dup2(n, 1); dup2(n, 2); } execlp("xdg-open", "xdg-open", url, (char *)NULL); _exit(127); } }
    for (;;) pause();
#else
    (void)show;
#endif
    return 0;
}
