/* bash_win.c: a parte do Bash que muda no Windows (incluida por bash.c; docs/windows.md). O comando roda no bash do Git for Windows, sem
 * pseudo-terminal: a entrada e um cano que o SendInput escreve, a saida vai direto para o arquivo. A espera por entrada e vista pela leitura
 * pendente no cano (wp_reader_waits, engine/winproc.c). */
static unsigned g_ctb_unread;      /* bytes da ultima escrita: se ainda estao no cano, nao sao uma leitura pendente */
static const char *ctb_nosh(void) { return win_sh() ? NULL : "error: Bash " WP_NOSH ". The PowerShell tool works without it."; }
static pid_t ctb_spawn(const char *script, const char *log, CtbPty *t, int sudo) {
    static const char *const env[] = { "GIT_TERMINAL_PROMPT", "0", "PAGER", "cat", "TERM", "dumb", "NO_COLOR", "1", "PYTHONUTF8", "1", "PYTHONUNBUFFERED", "1", NULL };
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE }; WinProc w; (void)sudo;
    t->mfd = 0; t->pump = 0; t->slave[0] = 0;
    mkdir_parents(log);
    /* GENERIC_WRITE e nao so acrescentar: o bash do MSYS le os direitos do descritor herdado e trata "so acrescentar" como so leitura */
    const HANDLE lf = CreateFileA(log, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (lf == INVALID_HANDLE_VALUE) return -1;
    const int ok = win_spawn_sh_to(&w, script, NULL, env, WP_IN | WP_ERR_OUT | WP_BASH, lf);
    if (!ok) { CloseHandle(lf); return -1; }
    SetHandleInformation(lf, HANDLE_FLAG_INHERIT, 0); w.out = lf;      /* fica com o filho na tabela: ctb_note escreve pelo mesmo ponteiro de arquivo */
    const int fd = _open_osfhandle((intptr_t)w.in, _O_WRONLY | _O_BINARY);
    if (fd < 0) { win_close(&w, 1); return -1; }
    w.in = NULL;                                             /* o descritor e o dono da ponta */
    const pid_t pid = wp_keep(&w, fd);
    if (pid < 0) { close(fd); return -1; }
    t->mfd = fd + 1; snprintf(t->slave, sizeof t->slave, "%d", fd); g_ctb_unread = 0;
    return pid;
}
static void ctb_pty_close(CtbPty *t, double wait_s) { (void)wait_s; if (t->mfd > 0) { close(t->mfd - 1); t->mfd = 0; } }
static int ctb_reading(pid_t pid, const char *slave) {
    if (!slave[0]) return -1;
    const int r = wp_reader_waits(atoi(slave), g_ctb_unread);
    return r == 1 ? 1 : wp_tree_polls(pid);
}
/* texto do katana na saida do comando. Pelo descritor que o comando herdou: aberto de novo, o texto seria coberto pela escrita seguinte dele */
static void ctb_note(int m, const char *log, const char *s, size_t n) {
    HANDLE h = NULL; DWORD wn; (void)log;
    AcquireSRWLockExclusive(&g_wp_tab_mu);
    for (int i = 0; i < WP_KEEP; i++) if (g_wp_tab[i].used && g_wp_tab[i].in_fd == m) h = g_wp_tab[i].w.out;
    if (h) WriteFile(h, s, (DWORD)n, &wn, NULL);
    ReleaseSRWLockExclusive(&g_wp_tab_mu);
}
static size_t ctb_write(int m, const char *s, size_t n, int *err) {
    *err = 0;
    const ssize_t k = write(m, s, n);
    if (k != (ssize_t)n) *err = errno ? errno : EIO;
    g_ctb_unread = k > 0 ? (unsigned)k : 0;
    return k > 0 ? (size_t)k : 0;
}
/* o Ctrl+C do usuario na pergunta: sem terminal nao ha como manda-lo, a arvore do comando e encerrada */
static void ctb_cancel(int m) {
    long pid = 0;
    AcquireSRWLockExclusive(&g_wp_tab_mu);
    for (int i = 0; i < WP_KEEP; i++) if (g_wp_tab[i].used && !g_wp_tab[i].done && g_wp_tab[i].in_fd == m) pid = (long)g_wp_tab[i].pid;
    ReleaseSRWLockExclusive(&g_wp_tab_mu);
    if (pid) kill(-pid, SIGTERM);
}
