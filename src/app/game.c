/* ---------- katana game: esqueleto, verificacao e arte de jogos (docs/games.md) ----------
 *   game new <pasta> [--title T] [--engine NOME]   grava o esqueleto (navegador: embutido, data/game/web; outro motor: o plugin dele)
 *   game new <pasta> --mechanics X                X = game.json ou texto livre: jogo com as mecanicas prontas de src/studio/game
 *   game check <pasta>                             roda o jogo sem tela e devolve TEXTO: erros, quadros, tamanho do canvas, pontos desenhados
 *   game <jogo pronto>                             jogos prontos que outros modulos oferecem no encaixe "game.ready" (game poker)
 *   game sprite / game sheet                       imagem gerada -> sprite transparente de tamanho fixo -> folha de sprites
 *   game engines / game setup                      o que ha na maquina; instala a skill game-new e os plugins na pasta pessoal
 * O modelo nao ve a tela: o que ele le e a ultima linha ("game check: ok" ou "game check: FAILED") e as linhas "error:" antes dela.
 * O navegador e comandado pelo canal --remote-debugging-pipe (JSON terminado em NUL nos descritores 3 e 4): nada e escrito na pagina,
 * nenhuma porta de rede e aberta. Outro motor de jogo e programa de fora: um plugin (pasta com os arquivos `game` e `run`), nunca codigo daqui. */

typedef struct { const char *path, *b64; } GameFile;
/* jogo pronto oferecido por outro modulo no encaixe "game.ready": katana game <name>; help e a linha da ajuda */
typedef struct { const char *name, *help; int (*run)(int argc, char **argv); } GameReady;
#if defined(__has_include)
#if __has_include("app/game_files.inc")
#include "app/game_files.inc"
#define GAME_HAVE_FILES 1
#endif
#endif
#ifndef GAME_HAVE_FILES
static const GameFile GAME_FILES[] = { {0, 0} };
static const char GAME_SKILL_B64[] = "";
#endif

/* mecanicas prontas (--mechanics), oferecidas por outro modulo no encaixe game.mechanics; devolve o codigo de saida */
#ifndef KATANA_GAME_MECH
#define KATANA_GAME_MECH
typedef struct { int (*run)(const char *dir, const char *title, const char *engine, const char *what); } GameMech;
#endif
static uint8_t *gm_b64(const char *s, size_t *n) {      /* base64 -> bytes novos, com NUL no fim */
    uint8_t *o = xalloc(strlen(s) / 4 * 3 + 4, 1); size_t k = 0; uint32_t acc = 0; int bits = 0;
    for (; *s && *s != '=' && *s != '"'; s++) {
        const int v = b64_val((unsigned char)*s);
        if (v < 0) continue;
        acc = acc << 6 | (uint32_t)v; bits += 6;
        if (bits >= 8) { bits -= 8; o[k++] = (uint8_t)(acc >> bits); }
    }
    o[k] = 0; if (n) *n = k;
    return o;
}
/* texto da skill game-new, para a ferramenta Skill (tools/skill.c); NULL se o binario foi feito sem tools/gengame.sh */
static char *game_skill_text(void) { return GAME_SKILL_B64[0] ? (char *)gm_b64(GAME_SKILL_B64, NULL) : NULL; }

static int gm_isfile(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISREG(st.st_mode); }

#ifndef _WIN32
#include <fnmatch.h>
#include <sys/resource.h>
#endif

/* ======== plugins de motor de jogo: <pasta>/<nome>/game ("marker: <glob>" por linha) e <pasta>/<nome>/run ======== */
typedef struct { char name[64], dir[1200], marker[200]; } GamePlug;
static int gm_plug_dirs(char d[2][1100]) {
    char h[1000]; agent_home(h, sizeof h); int n = 0;
    snprintf(d[n++], 1100, "%s/.katana/plugins", h);
    char self[1000]; const ssize_t l = readlink("/proc/self/exe", self, sizeof self - 1);      /* o katana compilado na pasta do repositorio acha os plugins dele */
    if (l > 0) { self[l] = 0; char *sl = strrchr(self, '/'); if (sl) { *sl = 0; snprintf(d[n++], 1100, "%s/plugins", self); } }
    return n;
}
static int gm_plugins(GamePlug *v, int max) {
    char dirs[2][1100]; const int nd = gm_plug_dirs(dirs); int n = 0;
    for (int i = 0; i < nd; i++) {
        DIR *d = opendir(dirs[i]); struct dirent *e;
        while (d && (e = readdir(d)) && n < max) {
            if (e->d_name[0] == '.' || strlen(e->d_name) > 60) continue;
            int dup = 0; for (int k = 0; k < n; k++) if (!strcmp(v[k].name, e->d_name)) dup = 1;      /* o da pasta pessoal ganha */
            char p[1400]; snprintf(p, sizeof p, "%s/%s/game", dirs[i], e->d_name);
            FILE *f = dup ? NULL : fopen(p, "r"); if (!f) continue;
            char ln[300]; GamePlug *g = &v[n]; g->marker[0] = 0;
            while (fgets(ln, sizeof ln, f)) if (!strncmp(ln, "marker:", 7)) { char *q = ln + 7; while (*q == ' ') q++; q[strcspn(q, "\r\n ")] = 0; snprintf(g->marker, sizeof g->marker, "%s", q); }
            fclose(f);
            snprintf(g->name, sizeof g->name, "%.60s", e->d_name); snprintf(g->dir, sizeof g->dir, "%.1099s/%.60s", dirs[i], e->d_name);
            snprintf(p, sizeof p, "%s/run", g->dir);
            if (g->marker[0] && access(p, X_OK) == 0) n++;
        }
        if (d) closedir(d);
    }
    return n;
}
/* o plugin que reconhece a pasta (um arquivo casa com o marker), ou NULL */
static const GamePlug *gm_plug_for(const char *dir, const GamePlug *v, int n) {
    for (int i = 0; i < n; i++) {
        DIR *d = opendir(dir); struct dirent *e; int hit = 0;
        while (d && !hit && (e = readdir(d))) hit = e->d_name[0] != '.' && fnmatch(v[i].marker, e->d_name, 0) == 0;
        if (d) closedir(d);
        if (hit) return &v[i];
    }
    return NULL;
}
/* ======== navegador sem tela, pelo canal de depuracao ======== */
typedef struct { char text[420]; int n; } GmMsg;
typedef struct {
#ifdef _WIN32
    HANDLE to_h, from_h;
#endif
    pid_t pid; int to, from; char *b; size_t n, cap; int id, loaded; char sess[80];
    const char *dir, *abs, *furl;                      /* a pasta como foi pedida, o caminho real e o file:// dela */
    GmMsg err[12]; int nerr, more, dialogs, module_blocked;
} GmWeb;

#ifdef _WIN32
#include "app/game_win.c"
#else
/* roda <plugin>/run <verbo> <argumentos> no lugar deste processo; so volta se falhar */
static int gm_plug_exec(const GamePlug *g, const char *verb, int argc, char **argv) {
    char run[1300]; snprintf(run, sizeof run, "%s/run", g->dir);
    char **av = xalloc((size_t)argc + 3, sizeof *av); int n = 0;
    av[n++] = run; av[n++] = (char *)verb; for (int i = 0; i < argc; i++) av[n++] = argv[i];
    av[n] = NULL; fflush(stdout);
    char self[1100]; const ssize_t sl = readlink("/proc/self/exe", self, sizeof self - 1); if (sl > 0) { self[sl] = 0; setenv("KATANA_BIN", self, 1); }      /* o plugin mede as imagens com `katana game picture` */
    execv(run, av);
    fprintf(stderr, "error: cannot run %s: %s\n", run, strerror(errno));
    return 3;
}

static const char *gm_chrome(void) {
    static const char *const c[] = {"google-chrome", "google-chrome-stable", "chromium", "chromium-browser", NULL};
    const char *e = getenv("KATANA_CHROME"); if (e && *e) return mcp_which(e) ? e : NULL;
    for (int i = 0; c[i]; i++) if (mcp_which(c[i])) return c[i];
    return NULL;
}
static int gm_web_start(GmWeb *w, const char *chrome, const char *profile) {
    int in[2], out[2];
    if (pipe(in) != 0) return 0;
    if (pipe(out) != 0) { close(in[0]); close(in[1]); return 0; }
    signal(SIGPIPE, SIG_IGN);
    char ud[1400]; snprintf(ud, sizeof ud, "--user-data-dir=%s", profile);
    w->pid = fork();
    if (w->pid < 0) { close(in[0]); close(in[1]); close(out[0]); close(out[1]); return 0; }
    if (w->pid == 0) {
        setpgid(0, 0); if (setpriority(PRIO_PROCESS, 0, 5) != 0) { /* sem prioridade menor: segue */ }
        const int r = fcntl(in[0], F_DUPFD, 10), s = fcntl(out[1], F_DUPFD, 10), nl = open("/dev/null", O_RDWR);
        char lg[1420]; snprintf(lg, sizeof lg, "%s/katana.log", profile); const int le = open(lg, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        dup2(nl, 0); dup2(nl, 1); dup2(le >= 0 ? le : nl, 2); dup2(r, 3); dup2(s, 4);
        for (int i = 5; i < 64; i++) close(i);
        { const char *td = getenv("TMPDIR"); if (td && strlen(td) > 50) unsetenv("TMPDIR"); }      /* o soquete do navegador fica na pasta temporaria e tem limite de 108 bytes */
        /* sem a placa de video: ela fica com o modelo; o WebGL roda na CPU */
        execlp(chrome, chrome, "--headless=new", "--remote-debugging-pipe", ud, "--no-first-run", "--no-default-browser-check", "--disable-gpu", "--use-angle=swiftshader",
               "--enable-unsafe-swiftshader", "--disable-background-networking", "--disable-component-update", "--disable-sync", "--disable-extensions", "--mute-audio",
               "--hide-scrollbars", "--force-device-scale-factor=1", "--window-size=1280,800", "about:blank", (char *)NULL);
        _exit(127);
    }
    setpgid(w->pid, w->pid);
    close(in[0]); close(out[1]); w->to = in[1]; w->from = out[0];
    fcntl(w->to, F_SETFD, FD_CLOEXEC); fcntl(w->from, F_SETFD, FD_CLOEXEC);
    return 1;
}
static void gm_web_stop(GmWeb *w) {
    if (w->pid > 0) {
        close(w->to); close(w->from);
        kill(-w->pid, SIGTERM); int st, done = 0;
        for (int i = 0; i < 100 && !done; i++) { done = waitpid(w->pid, &st, WNOHANG) != 0; if (!done) usleep(20000); }
        kill(-w->pid, SIGKILL); if (!done) waitpid(w->pid, &st, 0);
        w->pid = 0;
    }
    free(w->b); w->b = NULL;
}
static ssize_t gm_out(GmWeb *w, const char *p, size_t n) { return write(w->to, p, n); }
/* bytes do navegador; 0 = nada ate o prazo ou ele sumiu */
static ssize_t gm_in(GmWeb *w, char *p, size_t n, double left) {
    struct pollfd pf = {w->from, POLLIN, 0};
    const int pr = poll(&pf, 1, (int)(left * 1000) + 1);
    if (pr < 0 && errno == EINTR) return -1;
    if (pr <= 0) return 0;
    const ssize_t r = read(w->from, p, n); return r > 0 ? r : 0;
}
#endif
/* file:///pasta/x.js -> x.js dentro da pasta pedida, para o Read e o Edit acharem o arquivo */
static void gm_where(const GmWeb *w, const char *url, int line, char *out, size_t cap) {
    out[0] = 0; if (!url || !*url) return;
    const size_t l = strlen(w->furl);
    if (!strncmp(url, w->furl, l) && url[l] == '/') snprintf(out, cap, "%s/%.300s", w->dir, url + l + 1); else snprintf(out, cap, "%.300s", url);
    char *q = strchr(out, '?'); if (q) *q = 0;
    if (line > 0) { const size_t n = strlen(out); snprintf(out + n, cap - n, ":%d", line); }
}
static void gm_err(GmWeb *w, const char *where, const char *msg) {
    char t[420]; snprintf(t, sizeof t, "%s%s%.300s", where, where[0] ? ": " : "", msg);
    t[strcspn(t, "\r\n")] = 0;
    for (int i = 0; i < w->nerr; i++) if (!strcmp(w->err[i].text, t)) { w->err[i].n++; return; }
    if (w->nerr == 12) { w->more++; return; }
    snprintf(w->err[w->nerr].text, sizeof t, "%s", t); w->err[w->nerr++].n = 1;
}
static int gm_int(const char *obj, const char *key, int def) { const char *v = mcp_get(obj, key); return v && (isdigit((unsigned char)*v) || *v == '-') ? atoi(v) : def; }
static int gm_send(GmWeb *w, const char *method, const char *params, int in_page);
static int gm_is(const char *v, const char *s) { const size_t l = strlen(s); return v && *v == '"' && !strncmp(v + 1, s, l) && v[l + 1] == '"'; }
/* evento do navegador: erros da pagina, carga, janelas de alerta (que parariam o jogo) */
static void gm_event(GmWeb *w, const char *m, const char *method) {
    const char *p = mcp_get(m, "params"); char where[420];
    if (gm_is(method, "Page.loadEventFired")) w->loaded = 1;
    else if (gm_is(method, "Page.javascriptDialogOpening")) { w->dialogs++; gm_send(w, "Page.handleJavaScriptDialog", "{\"accept\":true}", 1); }
    else if (gm_is(method, "Runtime.exceptionThrown")) {
        const char *d = mcp_get(p, "exceptionDetails"), *x = mcp_get(d, "exception");
        char *u = mcp_dupstr(mcp_get(d, "url")), *t = mcp_dupstr(mcp_get(d, "text")), *ds = mcp_dupstr(mcp_get(x, "description"));
        if (!ds) ds = mcp_dupstr(mcp_get(x, "value"));
        char msg[700]; snprintf(msg, sizeof msg, "%.200s%s%.400s", t ? t : "exception", ds ? " " : "", ds ? ds : "");
        const char *st = mcp_get(d, "stackTrace"), *cf = st ? mcp_get(st, "callFrames") : NULL, *f0 = NULL;
        if ((!u || !*u) && cf && *cf == '[' && mcp_elem(cf + 1, &f0)) { free(u); u = mcp_dupstr(mcp_get(f0, "url")); }
        gm_where(w, u, gm_int(d, "lineNumber", -1) + 1, where, sizeof where); gm_err(w, where, msg);
        free(u); free(t); free(ds);
    } else if (gm_is(method, "Runtime.consoleAPICalled") && (gm_is(mcp_get(p, "type"), "error") || gm_is(mcp_get(p, "type"), "assert"))) {
        const char *a = mcp_get(p, "args"), *v, *st = mcp_get(p, "stackTrace"), *cf = st ? mcp_get(st, "callFrames") : NULL, *f0 = NULL;
        char msg[600] = "console.error:"; size_t n = strlen(msg);
        for (const char *q = a && *a == '[' ? a + 1 : NULL; q && (q = mcp_elem(q, &v)) != NULL && n < 400; ) {
            char *s = mcp_dupstr(mcp_get(v, "value")); if (!s) s = mcp_dupstr(mcp_get(v, "description"));
            n += (size_t)snprintf(msg + n, sizeof msg - n, " %.150s", s ? s : "(value)"); free(s);
        }
        char *u = NULL; int ln = 0;
        if (cf && *cf == '[' && mcp_elem(cf + 1, &f0)) { u = mcp_dupstr(mcp_get(f0, "url")); ln = gm_int(f0, "lineNumber", -1) + 1; }
        gm_where(w, u, ln, where, sizeof where); gm_err(w, where, msg); free(u);
    } else if (gm_is(method, "Log.entryAdded")) {
        const char *e = mcp_get(p, "entry");
        if (!gm_is(mcp_get(e, "level"), "error")) return;
        char *u = mcp_dupstr(mcp_get(e, "url")), *t = mcp_dupstr(mcp_get(e, "text"));
        const size_t ul = u ? strlen(u) : 0;
        if (!(ul > 11 && !strcmp(u + ul - 11, "favicon.ico"))) {
            if (t && strstr(t, "CORS policy") && !strncmp(w->furl, "file:", 5)) w->module_blocked = 1;
            gm_where(w, u, gm_int(e, "lineNumber", -1) + 1, where, sizeof where); gm_err(w, where, t ? t : "error");
        }
        free(u); free(t);
    }
}
static int gm_send(GmWeb *w, const char *method, const char *params, int in_page) {
    McpB b = {0}; char h[200]; const int id = ++w->id;
    snprintf(h, sizeof h, "{\"id\":%d,\"method\":\"%s\",", id, method); mcp_bputs(&b, h);
    if (in_page && w->sess[0]) { mcp_bputs(&b, "\"sessionId\":"); mcp_besc(&b, w->sess); mcp_bputs(&b, ","); }
    mcp_bputs(&b, "\"params\":"); mcp_bputs(&b, params); mcp_bputs(&b, "}");
    size_t o = 0; int ok = 1;
    while (o < b.n + 1) { const ssize_t r = gm_out(w, b.p + o, b.n + 1 - o); if (r <= 0) { if (r < 0 && errno == EINTR) continue; ok = 0; break; } o += (size_t)r; }
    free(b.p);
    return ok ? id : 0;
}
/* le mensagens ate a resposta `id` (devolvida em memoria nova), ate a pagina carregar (id = -1) ou o prazo; NULL no prazo ou se o navegador sumiu */
static char *gm_wait(GmWeb *w, int id, double deadline) {
    for (;;) {
        char *z = w->n ? memchr(w->b, 0, w->n) : NULL;
        if (!z) {
            const double left = deadline - now_sec(); if (left <= 0) return NULL;
            if (w->cap - w->n < 65536) { w->cap = w->cap * 2 + 131072; w->b = realloc(w->b, w->cap); if (!w->b) die("sem memoria"); }
            const ssize_t r = gm_in(w, w->b + w->n, w->cap - w->n, left);
            if (r < 0) continue;
            if (!r) return NULL;
            w->n += (size_t)r;
            continue;
        }
        const size_t l = (size_t)(z - w->b) + 1;
        char *m = xalloc(l, 1); memcpy(m, w->b, l);
        memmove(w->b, w->b + l, w->n - l); w->n -= l;
        const char *me = mcp_get(m, "method");
        if (me) gm_event(w, m, me);
        else if (id > 0 && gm_int(m, "id", -1) == id) return m;
        free(m);
        if (id == -1 && w->loaded) return NULL;
    }
}
static char *gm_call(GmWeb *w, const char *method, const char *params, int in_page, double secs) {
    const int id = gm_send(w, method, params, in_page);
    return id ? gm_wait(w, id, now_sec() + secs) : NULL;
}
static void gm_pump(GmWeb *w, double secs) { free(gm_wait(w, -2, now_sec() + secs)); }      /* deixa o jogo andar, recolhendo os eventos */

/* o que a pagina diz de si: quadros pedidos, o maior canvas e o retangulo dele na tela; 0 = nao respondeu */
typedef struct { int frames, canvas, cw, ch, x, y, w, h; } GmStat;
static int gm_stat(GmWeb *w, GmStat *s) {
    static const char js[] = "(function(){var b=null,a=-1;document.querySelectorAll('canvas').forEach(function(c){var r=c.getBoundingClientRect(),k=r.width*r.height;if(k>a){a=k;b=c}});"
        "var r=b?b.getBoundingClientRect():{x:0,y:0,width:innerWidth,height:innerHeight};"
        "return [window.__katana_frames||0,document.querySelectorAll('canvas').length,b?b.width:0,b?b.height:0,r.x,r.y,r.width,r.height].map(Math.round).join(' ')})()";
    McpB p = {0}; mcp_bputs(&p, "{\"returnByValue\":true,\"expression\":"); mcp_besc(&p, js); mcp_bputs(&p, "}");
    char *r = gm_call(w, "Runtime.evaluate", p.p, 1, 8); free(p.p);
    if (!r) return 0;
    char *v = mcp_dupstr(mcp_get(mcp_get(mcp_get(r, "result"), "result"), "value")); free(r);
    const int ok = v && sscanf(v, "%d %d %d %d %d %d %d %d", &s->frames, &s->canvas, &s->cw, &s->ch, &s->x, &s->y, &s->w, &s->h) == 8;
    free(v);
    return ok;
}
static int gm_true(GmWeb *w, const char *js) { McpB p = {0}; mcp_bputs(&p, "{\"returnByValue\":true,\"expression\":"); mcp_besc(&p, js); mcp_bputs(&p, "}"); char *r = gm_call(w, "Runtime.evaluate", p.p, 1, 30); free(p.p); const char *v = r ? mcp_get(mcp_get(mcp_get(r, "result"), "result"), "value") : NULL; const int ok = v && !strncmp(v, "true", 4); free(r); return ok; }
static uint8_t *gm_shot(GmWeb *w, size_t *n) {      /* PNG da tela, em memoria nova */
    char *r = gm_call(w, "Page.captureScreenshot", "{\"format\":\"png\"}", 1, 10); if (!r) return NULL;
    const char *d = mcp_get(mcp_get(r, "result"), "data");
    uint8_t *o = d && *d == '"' ? gm_b64(d + 1, n) : NULL;
    free(r);
    return o;
}
static void gm_key(GmWeb *w, const char *key, const char *code, int vk, const char *text) {
    char p[240];
    snprintf(p, sizeof p, "{\"type\":\"%s\",\"key\":\"%s\",\"code\":\"%s\",\"windowsVirtualKeyCode\":%d%s%s%s}", text ? "keyDown" : "rawKeyDown", key, code, vk, text ? ",\"text\":\"" : "", text ? text : "", text ? "\"" : "");
    gm_send(w, "Input.dispatchKeyEvent", p, 1); gm_pump(w, 0.12);
    snprintf(p, sizeof p, "{\"type\":\"keyUp\",\"key\":\"%s\",\"code\":\"%s\",\"windowsVirtualKeyCode\":%d}", key, code, vk);
    gm_send(w, "Input.dispatchKeyEvent", p, 1); gm_pump(w, 0.03);
}
/* pontos do retangulo que nao sao a cor de fundo (a mais comum, em RGB de 5 bits por canal) */
static long gm_drawn(const Img *im, int x0, int y0, int x1, int y1, char *bg) {
    uint32_t *h = xalloc(32768, sizeof *h); int best = 0;
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { const uint8_t *p = im->rgb + 3 * ((size_t)y * im->w + x); const int k = (p[0] >> 3) << 10 | (p[1] >> 3) << 5 | p[2] >> 3; if (++h[k] > h[best]) best = k; }
    const long n = (long)(x1 - x0) * (y1 - y0) - (long)h[best];
    for (int y = y0, f = 0; y < y1 && !f; y++) for (int x = x0; x < x1 && !f; x++) {      /* a cor de verdade: o primeiro ponto dessa faixa */
        const uint8_t *p = im->rgb + 3 * ((size_t)y * im->w + x);
        if (((p[0] >> 3) << 10 | (p[1] >> 3) << 5 | p[2] >> 3) == best) { snprintf(bg, 8, "#%02x%02x%02x", p[0], p[1], p[2]); f = 1; }
    }
    free(h);
    return n;
}

/* compara duas imagens da tela dentro de um retangulo e escreve o que ha nelas; 1 = nada desenhado */
static int gm_measure(const Img *i0, const Img *i1, int x0, int y0, int x1, int y1, const char *between, int *warn) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > i1->w) x1 = i1->w;
    if (y1 > i1->h) y1 = i1->h;
    if (x1 <= x0 || y1 <= y0) { printf("error: the canvas is outside the window or has no size\n"); return 1; }
    char bg[8] = ""; const long long area = (long long)(x1 - x0) * (y1 - y0), drawn = gm_drawn(i1, x0, y0, x1, y1, bg);
    printf("drawn: %lld of %lld pixels differ from the background %s (%.1f%%)\n", drawn, area, bg, 100.0 * drawn / area);
    if (i0 && i0->w == i1->w && i0->h == i1->h) {
        long moved = 0;
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) moved += memcmp(i0->rgb + 3 * ((size_t)y * i0->w + x), i1->rgb + 3 * ((size_t)y * i1->w + x), 3) != 0;
        printf("changed: %ld pixels between the two pictures, with %s in between\n", moved, between);
        if (!moved && drawn * 5000 >= area) { printf("warning: the picture is static: nothing changed between the two pictures\n"); (*warn)++; }
    }
    if (drawn * 5000 < area) { printf("error: nothing is drawn: the picture is one flat color\n"); return 1; }
    return 0;
}
static int gm_png(const char *path, Img *im) {
    int64_t n = 0; const uint8_t *b = map_file(path, &n); char er[200] = "cannot open it"; memset(im, 0, sizeof *im);
    if (b && png_decode(b, (size_t)n, im, 0, er, sizeof er)) return 1;
    fprintf(stderr, "error: %s: %s\n", path, er);
    return 0;
}
/* game picture <depois.png> [<antes.png>]: o que ha numa imagem da tela, em texto; os plugins usam (KATANA_BIN) */
static int gm_picture(int argc, char **argv) {
    Img a, b; int warn = 0; memset(&a, 0, sizeof a);
    if (argc < 1 || argc > 2) { fprintf(stderr, "usage: katana game picture <screen.png> [<earlier-screen.png>]\n"); return 2; }
    if (!gm_png(argv[0], &b) || (argc > 1 && !gm_png(argv[1], &a))) return 2;
    printf("size: %dx%d\n", b.w, b.h);
    const int blank = gm_measure(a.rgb ? &a : NULL, &b, 0, 0, b.w, b.h, "the frames", &warn);
    free(a.rgb); free(b.rgb);
    return blank;
}

/* testes de regras do jogo: node tests.js, com prazo; 1 = falhou */
static int gm_tests(const char *dir, int secs) {
    char p[4500]; snprintf(p, sizeof p, "%s/tests.js", dir);
    if (!gm_isfile(p)) { printf("tests: none (write tests.js: the rules can run in node without a page)\n"); return 0; }
    if (!mcp_which("node")) { printf("tests: not run (node is not installed)\n"); return 0; }
    char q[4600], cmd[5000]; if (!shq(dir, q, sizeof q)) return 0;
    snprintf(cmd, sizeof cmd, "cd %s && timeout -k 2 %d node tests.js 2>&1 </dev/null", q, secs);
    int rc; size_t n; char *o = run_capture(cmd, 60000, &rc, &n);
    if (!o) return 0;
    if (rc == 0) { const char *t = tail_lines(o, n, 1, 200); printf("tests: ok, %.*s\n", (int)strcspn(t, "\r\n"), t); }
    else printf("error: %s %s:\n%.1500s%s", p, rc == 124 ? "did not end in time (an endless loop?)" : "failed", o, n && o[n - 1] == '\n' ? "" : "\n");
    free(o);
    return rc != 0;
}

static void gm_url(const char *path, char *out, size_t cap) {      /* caminho absoluto -> file:// com os bytes especiais em %XX */
    size_t n = (size_t)snprintf(out, cap, path[0] == '/' ? "file://" : "file:///");
    for (const unsigned char *p = (const unsigned char *)path; *p && n + 4 < cap; p++) {
        if (isalnum(*p) || strchr("/-_.~!$&'()*+,;=:@", *p)) out[n++] = (char)*p; else n += (size_t)snprintf(out + n, cap - n, "%%%02X", *p);
    }
    out[n] = 0;
}
#include "app/webgame.c"               /* katana game run de um jogo de navegador que carrega arquivos: servidor so desta maquina */
/* game check de um jogo de navegador; 0 ok, 1 o jogo falhou, 3 falta programa */
static int gm_check_web(const char *dir, const char *url_arg, const char *shot_arg, double tmo) {
    char abs[4200], work[4400], prof[4500], shot[4500], furl[6000], url[6100];
    if (!realpath(dir, abs)) { fprintf(stderr, "error: cannot open %s\n", dir); return 2; }
    const int served = !url_arg && gw_served(dir), tests_bad = gm_tests(dir, served ? (int)tmo : 30);
    const char *chrome = gm_chrome();
    if (!chrome) { printf("error: no headless browser on this machine (google-chrome or chromium; KATANA_CHROME names another)\ngame check: NOT RUN, the page was not opened\n"); return 3; }
    snprintf(work, sizeof work, "%s/.katana/game", abs);
    snprintf(prof, sizeof prof, "%s/profile-XXXXXX", work); mkdir_parents(prof);
    {   /* perfis deixados por uma execucao interrompida ha mais de uma hora */
        DIR *d = opendir(work); struct dirent *e; struct stat st; char p[4700];
        while (d && (e = readdir(d))) { if (strncmp(e->d_name, "profile-", 8)) continue; snprintf(p, sizeof p, "%s/%s", work, e->d_name); if (stat(p, &st) == 0 && time(NULL) - st.st_mtime > 3600) ex_rmtree(p); }
        if (d) closedir(d);
    }
    if (!mkdtemp(prof)) { fprintf(stderr, "error: cannot write in %s: %s\n", work, strerror(errno)); return 2; }
    if (shot_arg) snprintf(shot, sizeof shot, "%s", shot_arg); else snprintf(shot, sizeof shot, "%s/shot.png", work);
    gm_url(abs, furl, sizeof furl); if (served) { const int port = gw_start(abs, 0); if (!port) return 3; snprintf(furl, sizeof furl, "http://127.0.0.1:%d", port); }
    if (url_arg) snprintf(url, sizeof url, "%s", url_arg); else snprintf(url, sizeof url, "%s/index.html", furl);

    GmWeb w; memset(&w, 0, sizeof w); w.dir = dir; w.abs = abs; w.furl = furl;
    GmStat s0 = {0}, s1 = {0}; uint8_t *a = NULL, *b = NULL; size_t an = 0, bn = 0;
    const char *stop = NULL; const double t0 = now_sec(); int rc = 1;
    if (!gm_web_start(&w, chrome, prof)) { stop = "the browser did not start"; goto report; }
    {
        char *r = gm_call(&w, "Target.createTarget", "{\"url\":\"about:blank\"}", 0, 20), *t = r ? mcp_dupstr(mcp_get(mcp_get(r, "result"), "targetId")) : NULL;
        free(r);
        if (!t) { stop = "the browser did not start"; goto report; }
        McpB p = {0}; mcp_bputs(&p, "{\"flatten\":true,\"targetId\":"); mcp_besc(&p, t); mcp_bputs(&p, "}"); free(t);
        r = gm_call(&w, "Target.attachToTarget", p.p, 0, 10); free(p.p);
        char *ss = r ? mcp_dupstr(mcp_get(mcp_get(r, "result"), "sessionId")) : NULL; free(r);
        if (!ss) { stop = "the browser did not open a page"; goto report; }
        snprintf(w.sess, sizeof w.sess, "%s", ss); free(ss);
        gm_send(&w, "Runtime.enable", "{}", 1); gm_send(&w, "Log.enable", "{}", 1); gm_send(&w, "Page.enable", "{}", 1);
        gm_send(&w, "Emulation.setFocusEmulationEnabled", "{\"enabled\":true}", 1);
        /* contador de quadros: conta as chamadas de requestAnimationFrame que de fato rodaram */
        free(gm_call(&w, "Page.addScriptToEvaluateOnNewDocument", "{\"source\":\"(function(){var r=window.requestAnimationFrame.bind(window);window.__katana_frames=0;window.requestAnimationFrame=function(f){return r(function(t){window.__katana_frames++;f(t)})}})()\"}", 1, 10));
        McpB n = {0}; mcp_bputs(&n, "{\"url\":"); mcp_besc(&n, url); mcp_bputs(&n, "}");
        w.loaded = 0; gm_send(&w, "Page.navigate", n.p, 1); free(n.p);
        free(gm_wait(&w, -1, now_sec() + tmo));
        if (!w.loaded) { stop = "the page did not finish loading: a script blocks it (an endless loop?) or a file never arrives"; goto report; }
        if (served) { const double end = now_sec() + tmo; int up; while (!(up = gm_true(&w, "window.__katana_ready===true")) && now_sec() < end) gm_pump(&w, 0.5); if (!up) { stop = "the game did not finish loading: window.__katana_ready never became true"; goto report; } }
        gm_pump(&w, 0.8);
        if (!gm_stat(&w, &s0) || !(a = gm_shot(&w, &an))) { stop = "the page stopped answering after it loaded: a script never returns (an endless loop?)"; goto report; }
        /* entrada: as teclas comuns e um clique no meio do canvas; um erro no tratador delas aparece como erro da pagina */
        gm_key(&w, "ArrowRight", "ArrowRight", 39, NULL); gm_key(&w, "ArrowLeft", "ArrowLeft", 37, NULL); gm_key(&w, "ArrowUp", "ArrowUp", 38, NULL); gm_key(&w, "ArrowDown", "ArrowDown", 40, NULL);
        gm_key(&w, " ", "Space", 32, " "); gm_key(&w, "Enter", "Enter", 13, "\\r");
        for (int i = 0; i < 2; i++) { char m[200]; snprintf(m, sizeof m, "{\"type\":\"%s\",\"x\":%d,\"y\":%d,\"button\":\"left\",\"clickCount\":1}", i ? "mouseReleased" : "mousePressed", s0.x + s0.w / 2, s0.y + s0.h / 2); gm_send(&w, "Input.dispatchMouseEvent", m, 1); }
        gm_key(&w, "ArrowRight", "ArrowRight", 39, NULL);
        gm_pump(&w, served ? 7 : 0.4);      /* o jogo servido abre com o titulo do capitulo por alguns segundos */
        if (!gm_stat(&w, &s1) || !(b = gm_shot(&w, &bn))) { stop = "the page stopped answering after key presses and a click: a handler never returns (an endless loop?)"; goto report; }
    }
report:
    gm_web_stop(&w);
    if (stop && !w.sess[0]) {      /* nem abriu: a ultima linha que o navegador escreveu diz por que */
        char lg[4600]; snprintf(lg, sizeof lg, "%s/katana.log", prof); size_t ln = 0; char *lt = mcp_slurp(lg, &ln);
        if (lt && ln) { const char *t = tail_lines(lt, ln, 1, 300); printf("browser: %.*s\n", (int)strcspn(t, "\r\n"), t); }
        free(lt);
    }
    for (int i = 0; i < 20 && ex_isdir(prof); i++) { ex_rmtree(prof); if (ex_isdir(prof)) usleep(50000); }      /* os processos do navegador ainda fecham arquivos */
    for (int i = 0; i < w.nerr; i++) { printf("error: %s", w.err[i].text); if (w.err[i].n > 1) printf(" (%d times)", w.err[i].n); printf("\n"); }
    if (w.more) printf("error: %d more messages not shown\n", w.more);
    if (w.module_blocked) printf("hint: a page opened from disk cannot load modules or fetch files: use classic <script src> tags and data in .js files\n");
    if (stop) { printf("error: %s\n", stop); goto end; }
    {
        Img i0, i1; char er[200] = ""; memset(&i0, 0, sizeof i0); memset(&i1, 0, sizeof i1);
        if (!png_decode(a, an, &i0, 0, er, sizeof er) || !png_decode(b, bn, &i1, 0, er, sizeof er)) { printf("error: the screenshot could not be read: %s\n", er); free(i0.rgb); free(i1.rgb); goto end; }
        mkdir_parents(shot);
        FILE *f = fopen(shot, "wb"); const int wrote = f && fwrite(b, 1, bn, f) == bn; if (f) fclose(f);
        int warn = 0;
        if (s1.canvas) printf("canvas: %dx%d%s\n", s1.cw, s1.ch, s1.canvas > 1 ? " (the largest one)" : ""); else { printf("warning: no canvas on the page (the whole page was measured)\n"); warn++; }
        printf("frames: %d, then %d after the input\n", s0.frames, s1.frames);
        const int blank = gm_measure(&i0, &i1, s1.x, s1.y, s1.x + s1.w, s1.y + s1.h, "arrow keys, space, enter and a click", &warn);
        free(i0.rgb); free(i1.rgb);
        if (s0.frames && s1.frames == s0.frames) { printf("warning: the frame loop stopped: no frame ran after the input\n"); warn++; }
        if (w.dialogs) { printf("warning: %d alert, confirm or prompt box(es): they stop the game, draw the message instead\n", w.dialogs); warn++; }
        if (wrote) printf("picture: %s\n", shot); else printf("warning: the picture was not saved in %s\n", shot);
        if (!w.nerr && !blank && !tests_bad) { rc = 0; printf("game check: ok, %d warning(s), %.1f s\n", warn, now_sec() - t0); }
    }
end:
    if (rc) printf("game check: FAILED, fix the first error above\n");
    free(a); free(b);
    return rc;
}

/* ======== esqueleto ======== */
static int gm_new_web(const char *dir, const char *title) {
    if (!GAME_FILES[0].path) { fprintf(stderr, "error: this build has no game files (build with build.sh)\n"); return 3; }
    char p[4500];
    for (int i = 0; GAME_FILES[i].path; i++) { snprintf(p, sizeof p, "%s/%s", dir, GAME_FILES[i].path); if (access(p, F_OK) == 0) { fprintf(stderr, "error: %s already exists; give an empty folder\n", p); return 1; } }
    for (int i = 0; GAME_FILES[i].path; i++) {
        char *t = (char *)gm_b64(GAME_FILES[i].b64, NULL); McpB o = {0}; mcp_bput(&o, "", 0);
        for (const char *q = t; *q;) { const char *m = strstr(q, "@@TITLE@@"); if (!m) { mcp_bputs(&o, q); break; } mcp_bput(&o, q, (size_t)(m - q)); mcp_bputs(&o, title); q = m + 9; }
        snprintf(p, sizeof p, "%s/%s", dir, GAME_FILES[i].path);
        const int ok = ex_write(p, o.p, 0); free(t); free(o.p);
        if (!ok) { fprintf(stderr, "error: cannot write %s\n", p); return 1; }
        printf("wrote %s\n", p);
    }
    printf("game new: created %s (browser game, no dependencies). Next: katana game check %s\n", dir, dir);
    return 0;
}
static int gm_new(int argc, char **argv) {
    const char *dir = NULL, *title = NULL, *engine = "web", *mech = NULL;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--title") && i + 1 < argc) title = argv[++i];
        else if (!strcmp(argv[i], "--engine") && i + 1 < argc) engine = argv[++i];
        else if (!strcmp(argv[i], "--mechanics") && i + 1 < argc) mech = argv[++i];
        else if (argv[i][0] == '-' || dir) { fprintf(stderr, "error: unexpected argument %s\n", argv[i]); return 2; }
        else dir = argv[i];
    }
    if (!dir) { fprintf(stderr, "usage: katana game new <folder> [--title TEXT] [--engine NAME] [--mechanics WHAT]\n"); return 2; }
    char base[4200], tt[80]; snprintf(base, sizeof base, "%s", dir);
    { size_t l = strlen(base); while (l > 1 && base[l - 1] == '/') base[--l] = 0; }
    if (!title) { char rp[4200]; const char *n = realpath(base, rp) ? rp : base; const char *s = strrchr(n, '/'); title = s && s[1] ? s + 1 : n; }
    size_t k = 0; for (const char *c = title; *c && k < sizeof tt - 1; c++) if ((unsigned char)*c >= 32 && !strchr("<>&\"'\\@", *c)) tt[k++] = *c;      /* o titulo entra em HTML e em configuracao: sem marcas */
    while (k && ((unsigned char)tt[k - 1] & 0xC0) == 0x80 && *title && strlen(title) > sizeof tt - 1) k--;      /* corte no meio de um caractere UTF-8 */
    tt[k] = 0;
    if (!tt[0]) snprintf(tt, sizeof tt, "Game");
    if (mech) {      /* vem do modulo que se encaixa em game.mechanics (studio_mechanics) */
        const GameMech *gm = mod_plug("game.mechanics", 0);
        if (gm) return gm->run(base, tt, engine, mech);
        fprintf(stderr, "error: no module with ready mechanics is on. Turn it on with: katana module on studio_mechanics\n"); return 2;
    }
    if (!strcmp(engine, "web")) return gm_new_web(base, tt);
    static GamePlug v[16]; const int n = gm_plugins(v, 16);
    for (int i = 0; i < n; i++) if (!strcmp(v[i].name, engine)) { char *av[] = {base, (char *)"--title", tt}; return gm_plug_exec(&v[i], "new", 3, av); }
    fprintf(stderr, "error: no engine plugin named %.60s. Available: web", engine);
    for (int i = 0; i < n; i++) fprintf(stderr, ", %s", v[i].name);
    fprintf(stderr, "\n");
    return 2;
}

/* ======== sprites ======== */
static int gm_size(const char *s, int *w, int *h) {
    char x = 0; const int n = sscanf(s, "%d%c%d", w, &x, h);
    if (n == 1) *h = *w; else if (n != 3 || x != 'x') return 0;
    return *w >= 1 && *h >= 1 && *w <= 4096 && *h <= 4096;
}
static double gm_dist(const uint8_t *p, const double *bg) { const double r = p[0] - bg[0], g = p[1] - bg[1], b = p[2] - bg[2]; return sqrt((r * r + g * g + b * b) / 3); }
/* cor do fundo: media dos pontos da borda da imagem na faixa de cor mais comum dela; share = parte da borda que tem essa cor */
static void gm_border(const RgbaImg *im, double *bg, double *share) {
    uint32_t *h = xalloc(4096, sizeof *h); int best = 0; long tot = 0, hit = 0; double s[3] = {0, 0, 0};
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < im->h; y++) for (int x = 0; x < im->w; x += (y == 0 || y == im->h - 1 || im->w == 1) ? 1 : im->w - 1) {
            const uint8_t *p = im->rgba + 4 * ((size_t)y * im->w + x); const int k = (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | p[2] >> 4;
            if (!pass) { if (++h[k] > h[best]) best = k; tot++; }
            else { const double c[3] = {(best >> 8) * 16 + 8.0, (best >> 4 & 15) * 16 + 8.0, (best & 15) * 16 + 8.0}; if (gm_dist(p, c) <= 16) { for (int j = 0; j < 3; j++) s[j] += p[j]; hit++; } }
        }
    }
    for (int j = 0; j < 3; j++) bg[j] = hit ? s[j] / hit : 0;
    *share = tot ? (double)hit / tot : 0;
    free(h);
}
/* tira o fundo a partir da borda: o que tem a cor dele e se liga a borda fica transparente; a mesma cor DENTRO do desenho fica (holes = 1 tira tambem) */
static long gm_cut(RgbaImg *im, const double *bg, double tol, int holes) {
    const size_t N = (size_t)im->w * im->h; uint8_t *out = xalloc(N, 1); uint32_t *q = xalloc(N, sizeof *q); size_t a = 0, b = 0;
#define GM_TRY(i) do { const size_t i_ = (i); if (!out[i_] && gm_dist(im->rgba + 4 * i_, bg) <= tol) { out[i_] = 1; q[b++] = (uint32_t)i_; } } while (0)
    if (holes) for (size_t i = 0; i < N; i++) GM_TRY(i);
    for (int x = 0; x < im->w; x++) { GM_TRY(x); GM_TRY(N - 1 - x); }
    for (int y = 0; y < im->h; y++) { GM_TRY((size_t)y * im->w); GM_TRY((size_t)y * im->w + im->w - 1); }
    while (a < b) { const size_t i = q[a++]; const int x = (int)(i % im->w), y = (int)(i / im->w); if (x) GM_TRY(i - 1); if (x < im->w - 1) GM_TRY(i + 1); if (y) GM_TRY(i - im->w); if (y < im->h - 1) GM_TRY(i + im->w); }
#undef GM_TRY
    /* contorno: ate 2 pontos para dentro, a cor misturada com o fundo vira alfa e o fundo sai da cor (sem halo) */
    for (int ring = 1; ring <= 2; ring++) for (size_t i = 0; i < N; i++) {
        if (out[i]) continue;
        const int x = (int)(i % im->w), y = (int)(i / im->w);
        if (!((x && out[i - 1] == ring) || (x < im->w - 1 && out[i + 1] == ring) || (y && out[i - im->w] == ring) || (y < im->h - 1 && out[i + im->w] == ring))) continue;
        uint8_t *p = im->rgba + 4 * i; const double d = gm_dist(p, bg);
        if (d >= 3 * tol) continue;
        const double al = d / (3 * tol);
        for (int j = 0; j < 3; j++) { const double c = (p[j] - (1 - al) * bg[j]) / al; p[j] = (uint8_t)(c < 0 ? 0 : c > 255 ? 255 : c + 0.5); }
        p[3] = (uint8_t)(al * 255 + 0.5); out[i] = (uint8_t)(ring + 1);
    }
    for (size_t i = 0; i < N; i++) if (out[i] == 1) memset(im->rgba + 4 * i, 0, 4);
    free(out); free(q);
    return (long)b;
}
/* recorte [x0,y0,cw,ch] -> dw x dh: media por area, com a cor pesada pelo alfa */
static void gm_scale(const RgbaImg *im, int x0, int y0, int cw, int ch, uint8_t *dst, int W, int ox, int oy, int dw, int dh) {
    for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {
        const double fx0 = (double)x * cw / dw, fx1 = (double)(x + 1) * cw / dw, fy0 = (double)y * ch / dh, fy1 = (double)(y + 1) * ch / dh;
        double s[4] = {0, 0, 0, 0}, t = 0;
        for (int v = (int)fy0; v < ch && v < fy1; v++) for (int u = (int)fx0; u < cw && u < fx1; u++) {
            const double wx = (u + 1 < fx1 ? u + 1 : fx1) - (u > fx0 ? u : fx0), wy = (v + 1 < fy1 ? v + 1 : fy1) - (v > fy0 ? v : fy0), k = wx * wy;
            const uint8_t *p = im->rgba + 4 * ((size_t)(y0 + v) * im->w + x0 + u);
            for (int j = 0; j < 3; j++) s[j] += k * p[3] * p[j];
            s[3] += k * p[3]; t += k;
        }
        uint8_t *o = dst + 4 * ((size_t)(oy + y) * W + ox + x);
        if (s[3] > 0) for (int j = 0; j < 3; j++) o[j] = (uint8_t)(s[j] / s[3] + 0.5);
        o[3] = t > 0 ? (uint8_t)(s[3] / t + 0.5) : 0;
    }
}
static int gm_sprite(int argc, char **argv) {
    const char *in = NULL, *out = NULL, *bgs = "auto"; int W = 64, H = 64, pad = 0, bottom = 0, pixel = 0, holes = 0; double tol = 24;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i]; const int more = i + 1 < argc;
        if (!strcmp(a, "--out") && more) out = argv[++i];
        else if (!strcmp(a, "--size") && more) { if (!gm_size(argv[++i], &W, &H)) { fprintf(stderr, "error: --size is N or WIDTHxHEIGHT, up to 4096\n"); return 2; } }
        else if (!strcmp(a, "--background") && more) bgs = argv[++i];
        else if (!strcmp(a, "--tolerance") && more) tol = atof(argv[++i]);
        else if (!strcmp(a, "--pad") && more) pad = atoi(argv[++i]);
        else if (!strcmp(a, "--bottom")) bottom = 1;
        else if (!strcmp(a, "--pixel")) pixel = 1;
        else if (!strcmp(a, "--holes")) holes = 1;
        else if (a[0] == '-' || in) { fprintf(stderr, "error: unexpected argument %s\n", a); return 2; }
        else in = a;
    }
    if (!in || !out) { fprintf(stderr, "usage: katana game sprite <image> --out <sprite.png> [--size 64|WxH] [--background auto|none|#rrggbb] [--tolerance 24] [--holes] [--pad N] [--bottom] [--pixel]\n"); return 2; }
    if (pad < 0 || 2 * pad >= W || 2 * pad >= H) { fprintf(stderr, "error: --pad leaves no room in %dx%d\n", W, H); return 2; }
    if (tol < 1 || tol > 200) { fprintf(stderr, "error: --tolerance goes from 1 to 200\n"); return 2; }
    RgbaImg im; if (!rgba_load(in, &im)) return 1;
    const size_t N = (size_t)im.w * im.h; char how[120] = "kept the image's own transparency";
    size_t clear = 0; for (size_t i = 0; i < N; i++) clear += im.rgba[4 * i + 3] < 128;
    if (!strcmp(bgs, "none")) snprintf(how, sizeof how, "background kept");
    else if (strcmp(bgs, "auto") || clear * 50 < N) {      /* auto: so tira o fundo de uma imagem que ainda nao e transparente */
        double bg[3], share = 1; unsigned r, g, b;
        if (!strcmp(bgs, "auto")) gm_border(&im, bg, &share);
        else if (sscanf(bgs, "#%2x%2x%2x", &r, &g, &b) == 3 && strlen(bgs) == 7) { bg[0] = r; bg[1] = g; bg[2] = b; }
        else { fprintf(stderr, "error: --background is auto, none or #rrggbb\n"); free(im.rgba); return 2; }
        const long cut = gm_cut(&im, bg, tol, holes);
        char hex[8]; snprintf(hex, sizeof hex, "#%02x%02x%02x", (int)(bg[0] + 0.5) & 255, (int)(bg[1] + 0.5) & 255, (int)(bg[2] + 0.5) & 255);
        if (share < 0.6 || (long long)cut * 50 < (long long)N) { fprintf(stderr, "error: no plain background found: %.0f%% of the border is %s and %.0f%% of the image was removed. Generate the image again asking for a plain flat background, or give --background or --tolerance\n", share * 100, hex, 100.0 * cut / N); free(im.rgba); return 1; }
        snprintf(how, sizeof how, "background %s removed, %.0f%% of the image", hex, 100.0 * cut / N);
    }
    int x0 = im.w, y0 = im.h, x1 = -1, y1 = -1;
    for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) if (im.rgba[4 * ((size_t)y * im.w + x) + 3] >= 32) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (x1 < 0) { fprintf(stderr, "error: nothing is left after removing the background (try a smaller --tolerance)\n"); free(im.rgba); return 1; }
    const int cw = x1 - x0 + 1, ch = y1 - y0 + 1, rw = W - 2 * pad, rh = H - 2 * pad;
    const double sc = (double)rw / cw < (double)rh / ch ? (double)rw / cw : (double)rh / ch;
    int dw = (int)(cw * sc + 0.5), dh = (int)(ch * sc + 0.5); if (dw < 1) dw = 1; if (dh < 1) dh = 1; if (dw > rw) dw = rw; if (dh > rh) dh = rh;
    uint8_t *o = xalloc((size_t)W * H, 4);
    gm_scale(&im, x0, y0, cw, ch, o, W, (W - dw) / 2, bottom ? H - pad - dh : (H - dh) / 2, dw, dh);
    if (pixel) for (size_t i = 0; i < (size_t)W * H; i++) { if (o[4 * i + 3] >= 128) o[4 * i + 3] = 255; else memset(o + 4 * i, 0, 4); }
    mkdir_parents(out);
    const int ok = rgba_png_write(out, o, W, H); free(o); free(im.rgba);
    if (!ok) { fprintf(stderr, "error: cannot write %s\n", out); return 1; }
    printf("game sprite: wrote %s, %dx%d, subject %dx%d (%s)\n", out, W, H, dw, dh, how);
    return 0;
}
static int gm_sheet(int argc, char **argv) {
    const char *out = NULL, *var = NULL, *in[256]; int n = 0, cols = 0, cw = 0, ch = 0;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i]; const int more = i + 1 < argc;
        if (!strcmp(a, "--out") && more) out = argv[++i];
        else if (!strcmp(a, "--cols") && more) cols = atoi(argv[++i]);
        else if (!strcmp(a, "--cell") && more) { if (!gm_size(argv[++i], &cw, &ch)) { fprintf(stderr, "error: --cell is N or WIDTHxHEIGHT\n"); return 2; } }
        else if (!strcmp(a, "--js") && more) var = argv[++i];
        else if (a[0] == '-') { fprintf(stderr, "error: unexpected argument %s\n", a); return 2; }
        else if (n < 256) in[n++] = a;
        else { fprintf(stderr, "error: 256 sprites at most\n"); return 2; }
    }
    if (!out || !n || cols < 0) { fprintf(stderr, "usage: katana game sheet --out <sheet.png> <sprite.png>... [--cols N] [--cell WxH] [--js NAME]\n"); return 2; }
    if (var) for (const char *c = var; *c; c++) if (!isalnum((unsigned char)*c) && *c != '_' && *c != '.' && *c != '$') { fprintf(stderr, "error: --js is a JavaScript name, for example Game.sheet\n"); return 2; }
    RgbaImg *im = xalloc((size_t)n, sizeof *im); int rc = 1, mw = 0, mh = 0; uint8_t *o = NULL; McpB j = {0};
    for (int i = 0; i < n; i++) { if (!rgba_load(in[i], &im[i])) goto done; if (im[i].w > mw) mw = im[i].w; if (im[i].h > mh) mh = im[i].h; }
    if (!cw) { cw = mw; ch = mh; }
    if (mw > cw || mh > ch) { fprintf(stderr, "error: a sprite is %dx%d, larger than the cell %dx%d\n", mw, mh, cw, ch); goto done; }
    if (!cols) { cols = 1; while (cols * cols < n) cols++; }
    if (cols > n) cols = n;
    const int rows = (n + cols - 1) / cols, W = cols * cw, H = rows * ch;
    if (W > 16384 || H > 16384) { fprintf(stderr, "error: the sheet would be %dx%d; 16384 per side at most\n", W, H); goto done; }
    o = xalloc((size_t)W * H, 4);
    const char *bn = strrchr(out, '/'); bn = bn ? bn + 1 : out; char t[200];
    mcp_bputs(&j, "{\n  \"image\": "); mcp_besc(&j, bn); snprintf(t, sizeof t, ",\n  \"cell\": [%d, %d],\n  \"cols\": %d,\n  \"frames\": {\n", cw, ch, cols); mcp_bputs(&j, t);
    for (int i = 0; i < n; i++) {
        const int x = i % cols * cw + (cw - im[i].w) / 2, y = i / cols * ch + (ch - im[i].h) / 2;
        for (int r = 0; r < im[i].h; r++) memcpy(o + 4 * ((size_t)(y + r) * W + x), im[i].rgba + 4 * (size_t)r * im[i].w, 4 * (size_t)im[i].w);
        char nm[200]; const char *b = strrchr(in[i], '/'); snprintf(nm, sizeof nm, "%s", b ? b + 1 : in[i]); char *dot = strrchr(nm, '.'); if (dot) *dot = 0;
        mcp_bputs(&j, "    "); mcp_besc(&j, nm); snprintf(t, sizeof t, ": {\"x\": %d, \"y\": %d, \"w\": %d, \"h\": %d}%s\n", i % cols * cw, i / cols * ch, cw, ch, i + 1 < n ? "," : ""); mcp_bputs(&j, t);
    }
    mcp_bputs(&j, "  }\n}");
    char ip[4200]; snprintf(ip, sizeof ip, "%s", out); { char *dot = strrchr(ip, '.'); if (dot && !strchr(dot, '/')) *dot = 0; }
    { const size_t l = strlen(ip); snprintf(ip + l, sizeof ip - l, var ? ".js" : ".json"); }
    if (var) { McpB k = {0}; mcp_bputs(&k, var); mcp_bputs(&k, " = "); mcp_bput(&k, j.p, j.n); mcp_bputs(&k, ";"); free(j.p); j = k; }      /* .js: uma pagina aberta do disco nao le JSON */
    mcp_bputs(&j, "\n");
    mkdir_parents(out);
    if (!rgba_png_write(out, o, W, H) || !ex_write(ip, j.p, 0)) { fprintf(stderr, "error: cannot write %s or %s\n", out, ip); goto done; }
    printf("game sheet: wrote %s, %dx%d, %d sprites in cells of %dx%d, and %s\n", out, W, H, n, cw, ch, ip); rc = 0;
done:
    for (int i = 0; i < n; i++) free(im[i].rgba);
    free(im); free(o); free(j.p);
    return rc;
}

/* ======== o que ha na maquina; instalacao na pasta pessoal ======== */
static int gm_engines(void) {
    const char *c = gm_chrome();
    printf("web: %s%s; node: %s\n", c ? "ready, browser " : "not ready, no google-chrome or chromium", c ? c : "", mcp_which("node") ? "found" : "missing (tests.js is skipped)");
    static GamePlug v[16]; const int n = gm_plugins(v, 16); fflush(stdout);
    for (int i = 0; i < n; i++) {
        printf("%s: ", v[i].name); fflush(stdout);
#ifdef _WIN32
        gm_plug_exec(&v[i], "doctor", 0, NULL);
#else
        const pid_t p = fork(); int st;
        if (p == 0) _exit(gm_plug_exec(&v[i], "doctor", 0, NULL));
        if (p > 0) waitpid(p, &st, 0);
#endif
    }
    if (!n) printf("no engine plugins (docs/games.md, section 8)\n");
    return 0;
}
static int gm_setup(void) {
    char h[1000], p[1300]; agent_home(h, sizeof h);
    char *t = game_skill_text(); if (!t) { fprintf(stderr, "error: this build has no game files (build with build.sh)\n"); return 3; }
    snprintf(p, sizeof p, "%s/.katana/skills/game-new/SKILL.md", h);
    const int ok = ex_write(p, t, 0); free(t);
    if (!ok) { fprintf(stderr, "error: cannot write %s\n", p); return 1; }
    printf("wrote %s: new sessions list the skill in the prompt\n", p);
    static GamePlug v[16]; const int n = gm_plugins(v, 16);
    for (int i = 0; i < n; i++) {
        snprintf(p, sizeof p, "%s/.katana/plugins/%s", h, v[i].name);
        if (access(p, F_OK) == 0) { printf("plugin %s: already in %s\n", v[i].name, p); continue; }
        mkdir_parents(p);
        if (symlink(v[i].dir, p) == 0) printf("plugin %s: linked %s\n", v[i].name, p); else fprintf(stderr, "error: cannot link %s: %s\n", p, strerror(errno));
    }
    return 0;
}

static int gm_usage(FILE *f, int rc) {
    fprintf(f, "katana game new <folder> [--title TEXT] [--engine NAME]   a small game that already runs, with its KATANA.md and tests\n"
               "      --mechanics WHAT   start from ready mechanics (web or godot): a game.json, or words such as \"dungeon with quests and a shop\"\n"
               "katana game check <folder> [--shot FILE] [--timeout S] [--url URL]   run the game without a screen and report as text; exit code 0 = ok\n"
               "katana game play <folder> [godot|web]   opens the game on the screen, to be played; the folder may be the one of a game project\n"
               "katana game run <folder> [--port N] [--no-open]   a browser game that loads models: serves it to this machine only and opens the browser\n"
               "katana game run|shot|script <folder> ...   engine projects: run a scene, take a picture, run an editor script (the plugin's README)\n"
               "katana game sprite <image> --out <sprite.png> [--size 64]   remove the background, crop and fit to a fixed size\n"
               "katana game sheet --out <sheet.png> <sprite.png>... [--js NAME]   pack sprites and write the index of the cells\n"
               "katana game picture <screen.png> [<earlier.png>]   what a screenshot shows, as text: drawn and changed pixels\n"
               "katana game engines   what is installed      katana game setup   install the game-new skill and the plugins for this user\n");
    { const GameReady *g; for (int k = 0; (g = mod_plug("game.ready", k)); k++) fputs(g->help, f); }
    return rc;
}
static int game_main(int argc, char **argv) {
    const char *v = argc ? argv[0] : "help";
    if (!strcmp(v, "help") || !strcmp(v, "--help")) return gm_usage(stdout, 0);
    if (!strcmp(v, "new")) return gm_new(argc - 1, argv + 1);
    { const GameReady *g; for (int k = 0; (g = mod_plug("game.ready", k)); k++) if (!strcmp(v, g->name)) return g->run(argc - 1, argv + 1); }
    if (!strcmp(v, "sprite")) return gm_sprite(argc - 1, argv + 1);
    if (!strcmp(v, "sheet")) return gm_sheet(argc - 1, argv + 1);
    if (!strcmp(v, "picture")) return gm_picture(argc - 1, argv + 1);
    if (!strcmp(v, "engines")) return gm_engines();
    if (!strcmp(v, "setup")) return gm_setup();
    if (strcmp(v, "check") && strcmp(v, "run") && strcmp(v, "shot") && strcmp(v, "script") && strcmp(v, "play")) return gm_usage(stderr, 2);
    if (argc < 2 || argv[1][0] == '-') { fprintf(stderr, "usage: katana game %s <folder>\n", v); return 2; }
    char dir[4200]; snprintf(dir, sizeof dir, "%s", argv[1]); { size_t l = strlen(dir); while (l > 1 && dir[l - 1] == '/') dir[--l] = 0; }
    if (!ex_isdir(dir)) { fprintf(stderr, "error: %s is not a folder\n", dir); return 2; }
    if (!strcmp(v, "play")) {      /* a pasta de um projeto de jogo: o alvo pedido, ou o do Godot, ou o do navegador */
        char f[4300]; snprintf(f, sizeof f, "%s/design/project.json", dir); const char *want = argc > 2 && argv[2][0] != '-' ? argv[2] : "";
        if (gm_isfile(f)) {
            int hit = 0; for (int i = 0; i < 2 && !hit; i++) { static const char *const T[2][2] = {{"godot", "project.godot"}, {"web", "index.html"}}; if (*want && strcmp(want, T[i][0])) continue; snprintf(f, sizeof f, "%s/%s/%s", dir, T[i][0], T[i][1]); if (gm_isfile(f)) { const size_t l = strlen(dir); snprintf(dir + l, sizeof dir - l, "/%s", T[i][0]); hit = 1; } }
            if (!hit) { fprintf(stderr, "error: this project has no %s game built yet\nnext: katana studio project build %s\n", *want ? want : "godot or web", dir); return 1; }
        }
        if (*want) { argc--; for (int i = 2; i < argc; i++) argv[i] = argv[i + 1]; }
    }
    static GamePlug pv[16]; const int np = gm_plugins(pv, 16); const GamePlug *g = gm_plug_for(dir, pv, np);
    if (g) { argv[1] = dir; return gm_plug_exec(g, v, argc - 1, argv + 1); }
    if ((!strcmp(v, "run") || !strcmp(v, "play")) && gw_served(dir)) return gw_run(dir, argc - 2, argv + 2);
    const char *url = NULL, *shot = NULL; double tmo = gw_served(dir) ? 240 : 15;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--url") && i + 1 < argc) url = argv[++i];
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--timeout") && i + 1 < argc) tmo = atof(argv[++i]);
        else if (!strcmp(argv[i], "--no-shot")) continue;
        else { fprintf(stderr, "error: unexpected argument %s\n", argv[i]); return 2; }
    }
    if (tmo < 1 || tmo > 1200) tmo = 15;
    char ix[4300]; snprintf(ix, sizeof ix, "%s/index.html", dir);
    if (!url && !gm_isfile(ix)) {
        fprintf(stderr, "error: %s has no index.html and no engine plugin knows this folder (plugins here:", dir);
        for (int i = 0; i < np; i++) fprintf(stderr, "%s %s", i ? "," : "", pv[i].name);
        fprintf(stderr, "%s)\n", np ? "" : " none");
        return 2;
    }
    if (strcmp(v, "check")) { fprintf(stderr, "error: a browser game has only `katana game check`; it also runs the game and saves a picture\n"); return 2; }
    return gm_check_web(dir, url, shot, tmo);
}
