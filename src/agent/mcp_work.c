/* ---------- katana mcp serve: as ferramentas do estudio como trabalhos (docs/studio/mcp.md) ----------
 * Uma chamada do estudio leva de um segundo a uma hora, e cada cliente MCP desiste num prazo diferente (60 s, 120 s, 240 s...). Por isso
 * cada chamada roda num processo filho (`katana mcp __call`), com andamento, e quem espera e separado do trabalho: passado o prazo de
 * espera (--wait) a resposta e o numero da tarefa, e o cliente pergunta por ela em StudioTaskStatus. O trabalho so para com cancelamento
 * ou quando o servidor acaba (o vigia de agent/reaper.c encerra os filhos ate se o servidor for morto).
 * As ferramentas de arquivo nao passam por aqui: elas guardam estado entre chamadas (Read antes de Edit) e sao rapidas. */

/* ---- resultado de uma chamada: texto e previas ---- */
#define MCPW_PICS 3
#define MCPW_PIC_SIDE 1024
static void mcps_text(McpB *b, const char *s) {      /* como mcp_besc, mas troca o que nao e UTF-8 (saida cortada no meio de uma letra) */
    McpB t = {0}; mcp_bput(&t, "", 0);
    for (const unsigned char *p = (const unsigned char *)s; *p; ) {
        const int n = *p < 0x80 ? 1 : *p >= 0xC2 && *p < 0xE0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : *p >= 0xF0 && *p < 0xF5 ? 4 : 0; int ok = n > 0;
        for (int i = 1; i < n && ok; i++) ok = (p[i] & 0xC0) == 0x80;
        if (ok && n == 3) ok = !(*p == 0xE0 && p[1] < 0xA0) && !(*p == 0xED && p[1] > 0x9F);
        if (ok && n == 4) ok = !(*p == 0xF0 && p[1] < 0x90) && !(*p == 0xF4 && p[1] > 0x8F);
        if (ok) { mcp_bput(&t, (const char *)p, (size_t)n); p += n; } else { mcp_bputs(&t, "?"); p++; }
    }
    mcp_besc(b, t.p); free(t.p);
}
static void mcpw_b64(McpB *o, const uint8_t *p, size_t n) {
    static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t i = 0; i < n; i += 3) {
        const unsigned v = (unsigned)p[i] << 16 | (i + 1 < n ? (unsigned)p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
        const char q[4] = {A[v >> 18], A[v >> 12 & 63], i + 1 < n ? A[v >> 6 & 63] : '=', i + 2 < n ? A[v & 63] : '='}; mcp_bput(o, q, 4);
    }
}
/* a imagem reduzida (media por area) a MCPW_PIC_SIDE e em JPEG: cabe no limite de resposta dos clientes; o arquivo inteiro fica na pasta */
static int mcpw_picture(McpB *o, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); const long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = sz > 0 && sz < (32L << 20) ? malloc((size_t)sz) : NULL; const int rd = b && fread(b, 1, (size_t)sz, f) == (size_t)sz; fclose(f);
    Img im; char err[200]; if (!rd || !img_decode(b, (size_t)sz, &im, 0, err, sizeof err)) { free(b); return 0; }
    free(b);
    const int big = im.w > im.h ? im.w : im.h, w = big > MCPW_PIC_SIDE ? (int)((long)im.w * MCPW_PIC_SIDE / big) : im.w, h = big > MCPW_PIC_SIDE ? (int)((long)im.h * MCPW_PIC_SIDE / big) : im.h;
    uint8_t *px = im.rgb;
    if (big > MCPW_PIC_SIDE && w > 0 && h > 0) {
        px = malloc((size_t)w * (size_t)h * 3); if (!px) die("sem memoria");
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const int x0 = (int)((long)x * im.w / w), x1 = (int)((long)(x + 1) * im.w / w), y0 = (int)((long)y * im.h / h), y1 = (int)((long)(y + 1) * im.h / h); unsigned s[3] = {0, 0, 0}, n = 0;
            for (int v = y0; v < y1; v++) for (int u = x0; u < x1; u++, n++) for (int c = 0; c < 3; c++) s[c] += im.rgb[((size_t)v * (size_t)im.w + (size_t)u) * 3 + (size_t)c];
            for (int c = 0; c < 3; c++) px[((size_t)y * (size_t)w + (size_t)x) * 3 + (size_t)c] = (uint8_t)(n ? s[c] / n : 0);
        }
    }
    int ok = 0;
    if (w > 0 && h > 0) { size_t n; uint8_t *j = jpeg_encode(px, w, h, 82, &n); mcp_bputs(o, "{\"type\":\"image\",\"mimeType\":\"image/jpeg\",\"data\":\""); mcpw_b64(o, j, n); mcp_bputs(o, "\"}"); free(j); ok = 1; }
    if (px != im.rgb) free(px);
    free(im.rgb); free(im.alpha); return ok;
}
/* o resultado MCP de um texto pronto */
static void mcps_text_result(McpB *o, const char *text, int err) { mcp_bputs(o, "{\"content\":[{\"type\":\"text\",\"text\":"); mcps_text(o, text); mcp_bputs(o, err ? "}],\"isError\":true}" : "}],\"isError\":false}"); }
/* roda a ferramenta aqui mesmo e escreve o resultado MCP: o texto e as imagens que ela gravou (ou citou, sem que viessem no pedido) */
static void mcpw_run(McpB *o, const char *name, const char *args) {
    enum { CAP = 32768 }; char *res = calloc(1, CAP); if (!res) die("sem memoria"); const char *end = args + strlen(args);
    agent_tool(name, args, end, res, CAP);
    const int err = !strncmp(res, "error", 5); UiFiles u = {0}; McpB pics = {0}, names = {0}; int np = 0; mcp_bput(&names, "", 0); mcp_bput(&pics, "", 0);
    if (!err) {
        uif_collect(&u, args, end, res);
        const int fresh = u.n; const time_t t0 = g_uif_t0; g_uif_t0 = 0; uif_cited(&u, res); g_uif_t0 = t0;      /* a peca que ja estava pronta: a previa dela e antiga */
        for (int i = 0; i < u.n && np < MCPW_PICS; i++) {
            const char *e = strrchr(u.p[i], '.'), *b = strrchr(u.p[i], '/'); if (!e || !strcmp(e, ".glb") || (i >= fresh && b && strstr(args, b + 1))) continue;
            McpB one = {0}; if (mcpw_picture(&one, u.p[i])) { mcp_bputs(&pics, ","); mcp_bputs(&pics, one.p); if (np++) mcp_bputs(&names, ", "); mcp_bputs(&names, b ? b + 1 : u.p[i]); } free(one.p);
        }
        for (int i = 0; i < u.n; i++) free(u.p[i]);
    }
    if (np) { const size_t l = strlen(res); if (l + names.n + 40 < CAP) snprintf(res + l, CAP - l, "%spictures below: %s", l && res[l - 1] == '\n' ? "" : "\n", names.p); }
    mcp_bputs(o, "{\"content\":[{\"type\":\"text\",\"text\":"); mcps_text(o, res); mcp_bputs(o, "}"); mcp_bputs(o, pics.p); mcp_bputs(o, err ? "],\"isError\":true}" : "],\"isError\":false}");
    free(pics.p); free(names.p); free(res);
}

#ifdef _WIN32
static int mcpw_child(const char *name) { (void)name; return 2; }
static void mcpw_stop(void) {}
#else
/* ---- o processo filho: argumentos em 0, andamento em 1 e 2, resultado em 3 ---- */
static void mcpw_tap(const char *p, size_t n) { if (!g_ui_live && write(2, p, n) < 0) { /* sem leitor */ } }
static int mcpw_child(const char *name) {
    fcntl(3, F_SETFD, FD_CLOEXEC);
    McpB a = {0}, r = {0}; char t[8192]; ssize_t k; while ((k = read(0, t, sizeof t)) > 0) mcp_bput(&a, t, (size_t)k);
    { const int dn = open("/dev/null", O_RDONLY); if (dn >= 0) { dup2(dn, 0); if (dn) close(dn); } }
    snprintf(g_alog_origin, sizeof g_alog_origin, "mcp-serve"); g_cmd_tap = mcpw_tap;
    mcpw_run(&r, name, a.p ? a.p : "{}");
    for (size_t o = 0; o < r.n; ) { const ssize_t w = write(3, r.p + o, r.n - o); if (w < 0 && errno == EINTR) continue; if (w <= 0) return 1; o += (size_t)w; }
    return 0;
}

/* ---- trabalhos ---- */
enum { MCPW_QUEUED, MCPW_RUNNING, MCPW_DONE, MCPW_CANCELLED };
#define MCPW_JOBS 48
#define MCPW_WAITERS 64
#define MCPW_TOTAL 3      /* ao mesmo tempo; dos pesados (rede de imagem ou 3D, cidade, projeto de jogo) so um, e as ferramentas do projeto de jogo nunca juntas */
typedef struct { int id, state, heavy, eof; char tool[64], line[300], cur[300]; size_t curn; char *args; pid_t pid; int flog, fres; McpB res; double t0, t1, tkill; } McpwJob;
typedef struct { int job, call; McpsReq rq; char *id, *token; double t0, until, note, ping; char last[300]; } McpwWait;      /* job 0 = vaga; call: 1 = a propria chamada, 0 = consulta */
static McpwJob g_mcpw[MCPW_JOBS];
static McpwWait g_mcpww[MCPW_WAITERS];
static int g_mcpw_last, g_mcps_wait = 50;

static McpwJob *mcpw_get(int id) { for (int i = 0; id > 0 && i < MCPW_JOBS; i++) if (g_mcpw[i].id == id) return &g_mcpw[i]; return NULL; }
static int mcpw_ended(const McpwJob *j) { return j->state >= MCPW_DONE; }
static void mcpw_wait_free(McpwWait *w) { free(w->id); free(w->token); memset(w, 0, sizeof *w); }
static void mcpw_time(double s, char *o, size_t cap) { if (s < 90) snprintf(o, cap, "%.0f s", s); else snprintf(o, cap, "%d min %02d s", (int)s / 60, (int)s % 60); }
/* o estado em texto, para quem so tem o numero */
static void mcpw_state(const McpwJob *j, char *o, size_t cap) {
    char t[40]; mcpw_time((mcpw_ended(j) ? j->t1 : cm_now()) - j->t0, t, sizeof t);
    if (j->state == MCPW_QUEUED) snprintf(o, cap, "task t%d (%s): waiting for its turn, %s", j->id, j->tool, t);
    else if (j->state == MCPW_RUNNING) snprintf(o, cap, "task t%d (%s): running, %s%s%s", j->id, j->tool, t, j->line[0] ? "\nnow: " : "", j->line);
    else snprintf(o, cap, "task t%d (%s): %s after %s", j->id, j->tool, j->state == MCPW_DONE ? "finished" : "cancelled", t);
}
static void mcpw_answer(McpwWait *w, McpwJob *j) {      /* responde a quem espera e solta a vaga */
    if (mcpw_ended(j)) mcps_result(&w->rq, w->id, strlen(w->id), j->res.p);
    else {
        char s[900], t[1500]; McpB r = {0}; mcpw_state(j, s, sizeof s);
        snprintf(t, sizeof t, "%s\nnext: it is not finished and goes on by itself. Call StudioTaskStatus with {\"task\":\"t%d\"} until it says finished; do not call %s again for this. StudioTaskCancel stops it.", s, j->id, j->tool);
        mcps_text_result(&r, t, 0); mcps_result(&w->rq, w->id, strlen(w->id), r.p); free(r.p);
    }
    mcpw_wait_free(w);
}
static void mcpw_end(McpwJob *j, int state) {
    if (j->flog > 0) close(j->flog);
    if (j->fres > 0) close(j->fres);
    j->flog = j->fres = 0; j->state = state; j->t1 = cm_now(); j->pid = 0; free(j->args); j->args = NULL;
    for (int i = 0; i < MCPW_WAITERS; i++) if (g_mcpww[i].job == j->id) mcpw_answer(&g_mcpww[i], j);
}
static void mcpw_fail(McpwJob *j, const char *why) { char t[900]; snprintf(t, sizeof t, "error: %s: %s%s%s", j->tool, why, j->line[0] ? "\nlast line: " : "", j->line); j->res.n = 0; mcps_text_result(&j->res, t, 1); }
static void mcpw_cancel(McpwJob *j) {
    if (mcpw_ended(j)) return;
    const int ran = j->state == MCPW_RUNNING;
    if (ran && !j->tkill) { kill(-j->pid, SIGTERM); j->tkill = cm_now() + 4; }      /* o filho leva junto o comando que ele abriu (cmd_on_term) */
    j->res.n = 0; char t[300]; snprintf(t, sizeof t, "task t%d (%s): cancelled%s", j->id, j->tool, ran ? ". The files it had already written stay; for the tools that go on from where they stopped (StudioMake, GameProject) the same call does it" : " before it began");
    mcps_text_result(&j->res, t, 1);
    if (!ran) mcpw_end(j, MCPW_CANCELLED);
}
static int mcpw_heavy(const char *t) {
    static const char *const H[] = {"StudioMake", "StudioCharacter", "StudioCity", "StudioGenerate", "StudioSplats", "StudioVolume", "Render", NULL};
    for (int i = 0; H[i]; i++) if (!strcmp(H[i], t)) return 1;
    return !strncmp(t, "Game", 4);
}
/* novo trabalho na fila; NULL se nao ha vaga */
static McpwJob *mcpw_new(const char *tool, const char *args) {
    McpwJob *j = NULL;
    for (int i = 0; i < MCPW_JOBS; i++) if (!g_mcpw[i].id) { j = &g_mcpw[i]; break; }
    if (!j) for (int i = 0; i < MCPW_JOBS; i++) if (mcpw_ended(&g_mcpw[i]) && (!j || g_mcpw[i].t1 < j->t1)) j = &g_mcpw[i];      /* o resultado mais antigo sai */
    if (!j) return NULL;
    free(j->res.p); memset(j, 0, sizeof *j);
    j->id = ++g_mcpw_last; j->heavy = mcpw_heavy(tool); j->t0 = cm_now(); j->args = strdup(args); snprintf(j->tool, sizeof j->tool, "%s", tool); mcp_bput(&j->res, "", 0); return j;
}
static void mcpw_start(McpwJob *j) {
    int lg[2] = {-1, -1}, rs[2] = {-1, -1}; char tn[1100]; const char *td = getenv("TMPDIR"); snprintf(tn, sizeof tn, "%.1000s/katana-mcp-XXXXXX", td && *td ? td : "/tmp");
    const int in = mkstemp(tn); const size_t n = strlen(j->args); if (in >= 0) unlink(tn);
    if (in < 0 || write(in, j->args, n) != (ssize_t)n || lseek(in, 0, SEEK_SET) != 0 || pipe(lg) || pipe(rs)) { mcpw_fail(j, "could not start (no temporary file or no free descriptor)"); if (in >= 0) close(in); if (lg[0] >= 0) { close(lg[0]); close(lg[1]); } mcpw_end(j, MCPW_DONE); return; }
    for (int i = 0; i < 2; i++) { fcntl(lg[i], F_SETFD, FD_CLOEXEC); fcntl(rs[i], F_SETFD, FD_CLOEXEC); }
    fcntl(in, F_SETFD, FD_CLOEXEC); fflush(stdout); fflush(stderr);
    const pid_t p = fork();
    if (p == 0) {
        setsid(); signal(SIGPIPE, SIG_DFL); signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL); signal(SIGHUP, SIG_DFL);
        dup2(in, 0); dup2(lg[1], 1); dup2(lg[1], 2); if (rs[1] == 3) fcntl(3, F_SETFD, 0); else dup2(rs[1], 3);
        execl("/proc/self/exe", "katana", "mcp", "__call", j->tool, (char *)NULL); _exit(127);
    }
    close(in); close(lg[1]); close(rs[1]);
    if (p < 0) { close(lg[0]); close(rs[0]); mcpw_fail(j, "could not start a process"); mcpw_end(j, MCPW_DONE); return; }
    reap_add(p); j->pid = p; j->flog = lg[0]; j->fres = rs[0]; j->state = MCPW_RUNNING; fcntl(j->flog, F_SETFL, O_NONBLOCK); fcntl(j->fres, F_SETFL, O_NONBLOCK);
}
static void mcpw_line(McpwJob *j, const char *b, size_t n) {      /* a ultima linha com texto e o andamento */
    for (size_t i = 0; i < n; i++) {
        const char c = b[i];
        if (c != '\n' && c != '\r') { if (j->curn + 1 < sizeof j->cur) j->cur[j->curn++] = (unsigned char)c < 32 ? ' ' : c; continue; }
        j->cur[j->curn] = 0; j->curn = 0; const char *s = j->cur + strspn(j->cur, " "); if (*s && strncmp(s, "[command still running", 22)) snprintf(j->line, sizeof j->line, "%s", s);
    }
}
static void mcpw_read(McpwJob *j) {
    char b[16384]; ssize_t n;
    while (j->flog > 0 && (n = read(j->flog, b, sizeof b)) >= 0) { if (!n) { close(j->flog); j->flog = 0; break; } mcpw_line(j, b, (size_t)n); }
    while (j->fres > 0 && !j->eof && (n = read(j->fres, b, sizeof b)) >= 0) { if (!n) j->eof = 1; else if (!j->tkill) mcp_bput(&j->res, b, (size_t)n); }
}
/* tudo o que anda com o tempo: inicio dos que esperam a vez, fim, prazos, andamento */
static void mcpw_tick(void) {
    const double now = cm_now(); int run = 0, heavy = 0;
    for (int i = 0; i < MCPW_JOBS; i++) {
        McpwJob *j = &g_mcpw[i]; if (!j->id || j->state != MCPW_RUNNING) continue;
        mcpw_read(j); int st; const pid_t r = waitpid(j->pid, &st, WNOHANG);
        if (r == j->pid || (r < 0 && errno == ECHILD)) {
            mcpw_read(j); if (r < 0) st = 0; kill(-j->pid, SIGTERM);      /* o que sobrou do grupo */
            if (!j->tkill && (!j->res.n || j->res.p[j->res.n - 1] != '}')) { char w[100]; snprintf(w, sizeof w, WIFSIGNALED(st) ? "stopped by signal %d" : "ended without an answer (exit code %d)", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st)); mcpw_fail(j, w); }
            mcpw_end(j, j->tkill ? MCPW_CANCELLED : MCPW_DONE); continue;
        }
        if (j->tkill && now > j->tkill) { kill(-j->pid, SIGKILL); j->tkill = now + 60; }
        run++; heavy += j->heavy;
    }
    for (;;) {      /* em ordem de chegada; o leve passa a frente do pesado que espera outro pesado */
        McpwJob *b = NULL; for (int i = 0; i < MCPW_JOBS; i++) { McpwJob *j = &g_mcpw[i]; if (j->id && j->state == MCPW_QUEUED && !(j->heavy && heavy) && (!b || j->id < b->id)) b = j; }
        if (!b || run >= MCPW_TOTAL) break;
        mcpw_start(b); if (b->state == MCPW_RUNNING) { run++; heavy += b->heavy; }
    }
    for (int i = 0; i < MCPW_WAITERS; i++) {
        McpwWait *w = &g_mcpww[i]; McpwJob *j = w->job ? mcpw_get(w->job) : NULL; if (!j) continue;
        if (mcpw_ended(j) || (w->until > 0 && now >= w->until)) { mcpw_answer(w, j); continue; }
        const char *m = j->state == MCPW_QUEUED ? "waiting for another task to finish" : j->line[0] ? j->line : "running";
        if (w->token && now - w->note >= (strcmp(m, w->last) ? 1 : 10)) {
            McpB n = {0}; char t[60]; mcp_bputs(&n, "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/progress\",\"params\":{\"progressToken\":"); mcp_bputs(&n, w->token);
            snprintf(t, sizeof t, ",\"progress\":%.1f,\"message\":", now - w->t0 + 0.1); mcp_bputs(&n, t); mcps_text(&n, m); mcp_bputs(&n, "}}");
            mcps_note(&w->rq, n.p); free(n.p); w->note = w->ping = now; snprintf(w->last, sizeof w->last, "%s", m);
        } else if (now - w->ping >= 15) { mcps_note(&w->rq, NULL); w->ping = now; }
    }
}
static int mcpw_busy(void) { for (int i = 0; i < MCPW_JOBS; i++) if (g_mcpw[i].id && !mcpw_ended(&g_mcpw[i])) return 1; return 0; }
static int mcpw_fds(struct pollfd *p, int max) {
    int n = 0; for (int i = 0; i < MCPW_JOBS && n + 2 <= max; i++) { const McpwJob *j = &g_mcpw[i]; if (j->state != MCPW_RUNNING) continue; if (j->flog > 0) p[n++] = (struct pollfd){j->flog, POLLIN, 0}; if (j->fres > 0 && !j->eof) p[n++] = (struct pollfd){j->fres, POLLIN, 0}; }
    return n;
}
/* poe a resposta de id para quando o trabalho acabar ou o prazo passar; wait: segundos, 0 = ate o fim */
static void mcpw_wait(const McpsReq *q, const char *id, size_t il, McpwJob *j, int call, double wait, const char *token) {
    McpwWait *w = NULL; for (int i = 0; i < MCPW_WAITERS && !w; i++) if (!g_mcpww[i].job) w = &g_mcpww[i];
    McpwWait now = {0}; if (!w) { w = &now; wait = -1; }
    const char *te = token && (*token == '"' || *token == '-' || isdigit((unsigned char)*token)) ? mcp_skip(token) : NULL;
    w->job = j->id; w->call = call; w->rq = *q; w->id = strndup(id, il); w->token = te ? strndup(token, (size_t)(te - token)) : NULL; w->t0 = cm_now(); w->ping = w->t0; w->until = wait > 0 ? w->t0 + wait : 0;
    if (wait < 0 || mcpw_ended(j)) mcpw_answer(w, j); else mcps_defer(q);
}
/* o cliente desistiu do pedido: rid NULL = a conexao dele fechou. Com stop o trabalho da propria chamada para */
static void mcpw_gone(const McpsReq *q, const char *rid, size_t rl, int stop) {
    for (int i = 0; i < MCPW_WAITERS; i++) {
        McpwWait *w = &g_mcpww[i]; if (!w->job) continue;
        if (rid ? strcmp(w->rq.sess, q->sess) || w->rq.http != q->http || strlen(w->id) != rl || strncmp(w->id, rid, rl) : !w->rq.http || w->rq.conn != q->conn || w->rq.gen != q->gen) continue;
        McpwJob *j = mcpw_get(w->job); const int call = w->call; mcpw_wait_free(w); if (j && call && stop) mcpw_cancel(j);
    }
}
static void mcpw_stop(void) {
    for (int k = 0; k < 2; k++) {
        int left = 0; for (int i = 0; i < MCPW_JOBS; i++) if (g_mcpw[i].state == MCPW_RUNNING && g_mcpw[i].pid > 0) { kill(-g_mcpw[i].pid, k ? SIGKILL : SIGTERM); left++; }
        for (int t = 0; left && t < 40; t++) { usleep(50000); left = 0; for (int i = 0; i < MCPW_JOBS; i++) if (g_mcpw[i].state == MCPW_RUNNING && g_mcpw[i].pid > 0) { if (waitpid(g_mcpw[i].pid, NULL, WNOHANG) != 0) g_mcpw[i].pid = 0; else left++; } }
        if (!left) return;
    }
}

/* ---- StudioTaskStart, StudioTaskStatus, StudioTaskCancel ---- */
static const McpsOwn MCPW_OWN[] = {
    {"StudioTaskStart", "Start a studio call and return at once", 0,
     "Start any other tool of this server and return at once with a task id, instead of waiting for it. Use it for work that takes long (StudioMake, StudioCity, GameProject). Then call StudioTaskStatus.",
     "\"tool\": {\"type\": \"string\", \"description\": \"Name of the tool, like StudioMake\"}, \"arguments\": {\"type\": \"object\", \"description\": \"The arguments of that tool\"}", "\"tool\", \"arguments\""},
    {"StudioTaskStatus", "Progress or result of a task", 1,
     "State of a task: waiting, running with the last line of progress, or its complete result with pictures when it has finished. It waits some seconds for the end before it answers. Without task: the list of tasks.",
     "\"task\": {\"type\": \"string\", \"description\": \"The id, like t3\"}, \"wait\": {\"type\": \"number\", \"description\": \"Seconds to wait for the end; 0 answers now\"}", ""},
    {"StudioTaskCancel", "Stop a task", 0, "Stop a task that is waiting or running. Files it has already written stay.", "\"task\": {\"type\": \"string\", \"description\": \"The id, like t3\"}", "\"task\""},
    {NULL, NULL, 0, NULL, NULL, NULL}
};
static void mcpw_say(const McpsReq *q, const char *id, size_t il, const char *t, int err) { McpB r = {0}; mcps_text_result(&r, t, err); mcps_result(q, id, il, r.p); free(r.p); }
/* uma chamada do estudio, ja conferida (caminhos presos a pasta) */
static void mcpw_call(const McpsReq *q, const char *id, size_t il, const char *tool, const char *args, const char *token, int wait) {
    McpwJob *j = mcpw_new(tool, args);
    if (!j) { mcpw_say(q, id, il, "error: too many tasks are waiting. Call StudioTaskStatus without task to see them, and wait or cancel", 1); return; }
    mcpw_wait(q, id, il, j, wait, wait ? g_mcps_wait : -1, token);
}
static void mcpw_own(const McpsReq *q, const char *id, size_t il, const char *tool, const char *args, const char *token) {
    const char *end = args + strlen(args); char msg[900];
    if (!strcmp(tool, "StudioTaskStart")) {
        char *t = mcp_dupstr(mcp_get(args, "tool")), *a = NULL; const char *v = mcp_get(args, "arguments"), *e = v && *v == '{' ? mcp_skip(v) : NULL;
        if (e) a = strndup(v, (size_t)(e - v)); else if (v && *v == '"') a = mcp_dupstr(v);
        if (!t || !mcps_studio(t)) mcpw_say(q, id, il, "error: tool must be the name of another studio tool of this server, like StudioMake", 1);
        else if (!mcps_paths_ok(a ? a : "{}", msg, sizeof msg)) mcpw_say(q, id, il, msg, 1);
        else mcpw_call(q, id, il, t, a ? a : "{}", token, 0);
        free(t); free(a); return;
    }
    char *t = ct_str(args, end, "task"); const int n = t && t[0] ? atoi(t + (t[0] == 't' || t[0] == 'T')) : 0; McpwJob *j = mcpw_get(n);
    if (j && !strcmp(tool, "StudioTaskCancel")) { if (mcpw_ended(j)) { mcpw_state(j, msg, sizeof msg); mcpw_say(q, id, il, msg, 0); } else { mcpw_cancel(j); snprintf(msg, sizeof msg, "task t%d (%s): cancelled", j->id, j->tool); mcpw_say(q, id, il, msg, 0); } }
    else if (j) {
        const char *w = mcp_get(args, "wait"); const double cap = g_mcps_wait > 0 ? g_mcps_wait : 50; double s = w ? strtod(*w == '"' ? w + 1 : w, NULL) : cap;
        mcpw_wait(q, id, il, j, 0, !(s > 0) ? -1 : s > cap ? cap : s, token);
    } else if ((t && t[0]) || !strcmp(tool, "StudioTaskCancel")) { snprintf(msg, sizeof msg, "error: no task is named %.40s. StudioTaskStatus without task lists them; tasks are forgotten when the server restarts, and then the same StudioMake or GameProject call goes on from where it stopped", t ? t : "(empty)"); mcpw_say(q, id, il, msg, 1); }
    else {
        McpB l = {0}; mcp_bput(&l, "", 0); for (int k = 1; k <= g_mcpw_last; k++) if ((j = mcpw_get(k))) { mcpw_state(j, msg, sizeof msg); mcp_bputs(&l, msg); mcp_bputs(&l, "\n"); }
        mcpw_say(q, id, il, l.n ? l.p : "no tasks yet", 0); free(l.p);
    }
    free(t);
}
#endif
