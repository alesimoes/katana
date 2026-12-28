/* game_win.c: a parte do katana game que muda no Windows (incluida por game.c): achar o navegador e falar com ele. O canal de depuracao vai por
 * dois canos herdados, com o numero deles na linha de comando (--remote-debugging-io-pipes), e o Edge, que todo Windows tem, serve. */
static const char *gm_chrome(void) {
    static char f[1300]; static const char *const base[] = {"ProgramFiles", "ProgramFiles(x86)", "LOCALAPPDATA"};
    static const char *const exe[] = {"Google/Chrome/Application/chrome.exe", "Chromium/Application/chrome.exe", "Microsoft/Edge/Application/msedge.exe"};
    const char *e = getenv("KATANA_CHROME"); if (e && *e) return win_which(e, f, sizeof f) ? f : NULL;
    for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) if ((e = getenv(base[k])) && *e) { snprintf(f, sizeof f, "%.1000s/%s", e, exe[i]); if (wp_file(f)) return f; }
    return NULL;
}
static WinProc g_gm_proc;      /* um navegador por vez */
static int gm_web_start(GmWeb *w, const char *chrome, const char *profile) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE }; HANDLE cr = NULL, cw = NULL, kr = NULL, kw = NULL; WinProc sp;
    if (!CreatePipe(&cr, &w->to_h, &sa, 1 << 16)) return 0;
    if (!CreatePipe(&w->from_h, &cw, &sa, 1 << 20)) { CloseHandle(cr); CloseHandle(w->to_h); return 0; }
    kr = w->from_h; kw = w->to_h; SetHandleInformation(kr, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(kw, HANDLE_FLAG_INHERIT, 0);
    char ud[1400], io[80], lg[1420]; snprintf(ud, sizeof ud, "--user-data-dir=%s", profile); snprintf(io, sizeof io, "--remote-debugging-io-pipes=%u,%u", (unsigned)(uintptr_t)cr, (unsigned)(uintptr_t)cw);
    snprintf(lg, sizeof lg, "%s/katana.log", profile);
    const HANDLE lf = CreateFileA(lg, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    /* sem a placa de video: ela fica com o modelo; o WebGL roda na CPU */
    const char *const a[] = {chrome, "--headless=new", "--remote-debugging-pipe", io, ud, "--no-first-run", "--no-default-browser-check", "--disable-gpu", "--use-angle=swiftshader",
        "--enable-unsafe-swiftshader", "--disable-background-networking", "--disable-component-update", "--disable-sync", "--disable-extensions", "--mute-audio",
        "--hide-scrollbars", "--force-device-scale-factor=1", "--window-size=1280,800", "about:blank"};
    char cl[8000]; size_t n = 0; for (size_t i = 0; i < sizeof a / sizeof *a && n < sizeof cl; i++) n = win_arg(cl, n, sizeof cl, a[i]);
    const int ok = n < sizeof cl && lf != INVALID_HANDLE_VALUE && win_spawn_to(&sp, cl, NULL, NULL, WP_ERR_OUT, lf);
    if (lf != INVALID_HANDLE_VALUE) CloseHandle(lf);
    CloseHandle(cr); CloseHandle(cw);
    if (!ok) { CloseHandle(kr); CloseHandle(kw); return 0; }
    g_gm_proc = sp; w->pid = (pid_t)sp.pid;
    return 1;
}
static void gm_web_stop(GmWeb *w) {
    if (w->pid > 0) { CloseHandle(w->to_h); CloseHandle(w->from_h); WaitForSingleObject(g_gm_proc.proc, 2000); win_close(&g_gm_proc, 1); w->pid = 0; }
    free(w->b); w->b = NULL;
}
static ssize_t gm_out(GmWeb *w, const char *p, size_t n) { DWORD k = 0; return WriteFile(w->to_h, p, (DWORD)n, &k, NULL) ? (ssize_t)k : 0; }
/* bytes do navegador; 0 = nada ate o prazo ou ele sumiu */
static ssize_t gm_in(GmWeb *w, char *p, size_t n, double left) { const int r = win_recv(w->from_h, p, n > 1 << 20 ? 1 << 20 : n, (int)(left * 1000) + 1); return r > 0 ? r : 0; }
/* o `run` do plugin e um script de shell: roda no sh do Git, e o codigo dele volta */
static int gm_plug_exec(const GamePlug *g, const char *verb, int argc, char **argv) {
    McpB c = {0}; char run[1300], q[8400], self[1100]; const ssize_t sl = readlink("/proc/self/exe", self, sizeof self - 1); if (sl > 0) { self[sl] = 0; setenv("KATANA_BIN", self, 1); }
    if (!win_sh()) { fprintf(stderr, "error: this plugin " WP_NOSH "\n"); return 3; }
    snprintf(run, sizeof run, "%s/run", g->dir); fflush(stdout); mcp_bputs(&c, "exec");
    for (int i = -2; i < argc; i++) { if (!shq(i == -2 ? run : i == -1 ? verb : argv[i], q, sizeof q)) { free(c.p); fprintf(stderr, "error: an argument is too long\n"); return 2; } mcp_bputs(&c, " "); mcp_bputs(&c, q); }
    const int rc = system(c.p); free(c.p); return rc;
}
