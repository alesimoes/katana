/* ---------- winproc.c: processos filhos no Windows (base.c inclui so la) ----------
 * O katana escreve os comandos em sintaxe POSIX. No Windows quem os roda e o sh do Git for Windows, achado uma vez por win_sh(); sem ele as
 * ferramentas que dependem de comando dizem o que falta. Cada filho entra num objeto de trabalho (job): encerrar o job, ou o katana sair,
 * encerra a arvore inteira, o papel que o grupo de processos tem no Linux. */
#define WP_NOSH "needs a POSIX shell: install Git for Windows (git-scm.com), or set KATANA_SH to the path of sh.exe"
#define WIFEXITED(s) 1
#define WEXITSTATUS(s) (s)
#define WIFSIGNALED(s) 0
#define WTERMSIG(s) 0

static int wp_file(const char *p) { const DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
/* caminho do sh.exe, ou NULL. O bash.exe da pasta do Windows e o do WSL (outro sistema de arquivos): nunca serve */
static const char *win_sh(void) {
    static char sh[1200]; static volatile LONG st;      /* 0 nao procurou, 1 achou, 2 nao ha */
    if (st) return st == 1 ? sh : NULL;
    char t[1200], git[1100], *fp; const char *e = getenv("KATANA_SH");
    t[0] = 0;
    if (e && *e && wp_file(e)) snprintf(t, sizeof t, "%s", e);
    if (!t[0] && SearchPathA(NULL, "git.exe", NULL, sizeof git, git, &fp)) {
        for (int up = 0; up < 3 && !t[0]; up++) {        /* Git\cmd\git.exe, Git\bin\git.exe, Git\mingw64\bin\git.exe */
            char *b = strrchr(git, '\\'); if (!b) break;
            *b = 0; snprintf(t, sizeof t, "%s\\bin\\sh.exe", git);
            if (!wp_file(t)) t[0] = 0;
        }
    }
    static const char *const base[] = { "ProgramFiles", "LOCALAPPDATA" }, *const sub[] = { "Git", "Programs\\Git" };
    for (int i = 0; i < 2 && !t[0]; i++) if ((e = getenv(base[i])) && *e) { snprintf(t, sizeof t, "%.1000s\\%s\\bin\\sh.exe", e, sub[i]); if (!wp_file(t)) t[0] = 0; }
    if (!t[0] && SearchPathA(NULL, "sh.exe", NULL, sizeof git, git, &fp)) snprintf(t, sizeof t, "%s", git);
    if (t[0]) snprintf(sh, sizeof sh, "%s", t);
    MemoryBarrier();
    st = t[0] ? 1 : 2;
    return t[0] ? sh : NULL;
}

/* um argumento na linha de comando, pelas regras da CRT: barras antes de aspas em dobro. cap folgado: 2 bytes por byte + 3. Devolve o novo n */
static size_t win_arg(char *o, size_t n, size_t cap, const char *a) {
    if (n + 2 * strlen(a) + 4 > cap) return cap;        /* nao coube: quem chama confere n < cap */
    if (n) o[n++] = ' ';
    o[n++] = '"';
    for (;; a++) {
        size_t bs = 0; while (*a == '\\') { a++; bs++; }
        if (!*a || *a == '"') bs *= 2;
        while (bs--) o[n++] = '\\';
        if (!*a) break;
        if (*a == '"') o[n++] = '\\';
        o[n++] = *a;
    }
    o[n++] = '"'; o[n] = 0;
    return n;
}

typedef struct { HANDLE proc, job, in, out; DWORD pid; } WinProc;
#define WP_IN 1          /* cano para a entrada do filho (w->in); sem ele a entrada e NUL */
#define WP_OUT 2         /* cano da saida do filho (w->out); sem ele a saida vai para NUL */
#define WP_ERR_OUT 4     /* stderr junto da saida */
#define WP_ERR_KEEP 8    /* stderr do proprio katana; sem os dois, NUL */
#define WP_OUT_KEEP 16   /* saida do proprio katana */
#define WP_BREAK 32      /* sobrevive ao katana (sem job) */
static SRWLOCK g_wp_mu = SRWLOCK_INIT;                  /* um CreateProcess por vez: outro filho criado no meio herdaria a ponta deste cano e ele nunca fecharia */
/* cl e gravavel (exigencia do CreateProcess). env: pares nome, valor, ..., NULL. 1 = iniciou */
static int win_spawn(WinProc *w, char *cl, const char *cwd, const char *const *env, int fl) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE ir = NULL, iw = NULL, or_ = NULL, ow = NULL;
    STARTUPINFOA si; PROCESS_INFORMATION pi; char old[8][1200]; int had[8], ne = 0;
    memset(w, 0, sizeof *w); memset(&si, 0, sizeof si); memset(&pi, 0, sizeof pi);
    fflush(stdout); fflush(stderr);
    AcquireSRWLockExclusive(&g_wp_mu);
    int ok = 1;
    if (fl & WP_IN) { ok = CreatePipe(&ir, &iw, &sa, 0); if (ok) SetHandleInformation(iw, HANDLE_FLAG_INHERIT, 0); }
    if (ok && (fl & WP_OUT)) { ok = CreatePipe(&or_, &ow, &sa, 0); if (ok) SetHandleInformation(or_, HANDLE_FLAG_INHERIT, 0); }
    const HANDLE nul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    if (ok) {
        si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = ir ? ir : nul;
        si.hStdOutput = ow ? ow : fl & WP_OUT_KEEP ? GetStdHandle(STD_OUTPUT_HANDLE) : nul;
        si.hStdError = fl & WP_ERR_OUT ? si.hStdOutput : fl & WP_ERR_KEEP ? GetStdHandle(STD_ERROR_HANDLE) : nul;
        /* variaveis so deste filho: postas no processo e desfeitas em seguida, dentro da trava */
        for (; env && env[ne * 2] && ne < 8; ne++) { const DWORD n = GetEnvironmentVariableA(env[ne * 2], old[ne], sizeof old[ne]); had[ne] = n > 0 && n < sizeof old[ne]; SetEnvironmentVariableA(env[ne * 2], env[ne * 2 + 1]); }
        ok = CreateProcessA(NULL, cl, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, cwd, &si, &pi);
        for (int i = 0; i < ne; i++) SetEnvironmentVariableA(env[i * 2], had[i] ? old[i] : NULL);
    }
    if (ir) CloseHandle(ir);
    if (ow) CloseHandle(ow);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    ReleaseSRWLockExclusive(&g_wp_mu);
    if (!ok) { if (iw) CloseHandle(iw); if (or_) CloseHandle(or_); return 0; }
    if (!(fl & WP_BREAK)) {
        w->job = CreateJobObjectA(NULL, NULL);
        if (w->job) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; memset(&li, 0, sizeof li);
            li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(w->job, JobObjectExtendedLimitInformation, &li, sizeof li);
            AssignProcessToJobObject(w->job, pi.hProcess);
        }
    }
    ResumeThread(pi.hThread); CloseHandle(pi.hThread);
    w->proc = pi.hProcess; w->pid = pi.dwProcessId; w->in = iw; w->out = or_;
    return 1;
}
/* le o que ja chegou, esperando ate ms: >0 bytes, 0 nada no prazo, -1 fim */
static int win_recv(HANDLE h, void *b, size_t cap, int ms) {
    const ULONGLONG t0 = GetTickCount64();
    for (int i = 0;; i++) {
        DWORD av = 0, r = 0;
        if (!PeekNamedPipe(h, NULL, 0, NULL, &av, NULL)) return -1;
        if (av) return ReadFile(h, b, (DWORD)(cap < av ? cap : av), &r, NULL) && r ? (int)r : -1;
        if ((LONGLONG)(GetTickCount64() - t0) >= ms) return 0;
        Sleep(i < 20 ? 1 : 10);
    }
}
static int win_exited(const WinProc *w, int ms, int *rc) {
    DWORD c = 0;
    if (WaitForSingleObject(w->proc, (DWORD)ms) != WAIT_OBJECT_0) return 0;
    GetExitCodeProcess(w->proc, &c); if (rc) *rc = (int)c;
    return 1;
}
/* encerra a arvore e fecha tudo */
static void win_close(WinProc *w, int killit) {
    if (killit && w->job) TerminateJobObject(w->job, 137); else if (killit && w->proc) TerminateProcess(w->proc, 137);
    if (w->in) CloseHandle(w->in);
    if (w->out) CloseHandle(w->out);
    if (w->proc) CloseHandle(w->proc);
    if (w->job) CloseHandle(w->job);
    memset(w, 0, sizeof *w);
}
/* deixa os netos vivos depois de fechar o job (servidor posto em segundo plano com &): tira o limite antes */
static void win_job_release(WinProc *w) {
    if (!w->job) return;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; memset(&li, 0, sizeof li);
    SetInformationJobObject(w->job, JobObjectExtendedLimitInformation, &li, sizeof li);
}
/* `sh -c cmd`. O texto do comando vai por variavel de ambiente: as regras de aspas do sh do MSYS diferem das da CRT e estragariam barras e
 * aspas na linha de comando. env: ate 3 pares a mais. 0 sem sh, comando grande demais ou falha */
static int win_spawn_sh(WinProc *w, const char *cmd, const char *cwd, const char *const *env, int fl) {
    const char *sh = win_sh(); char cl[1500]; const char *ev[9]; int n = 0;
    memset(w, 0, sizeof *w);
    if (!sh) { errno = ENOENT; return 0; }
    if (strlen(cmd) > 32000) { errno = E2BIG; return 0; }
    snprintf(cl, sizeof cl, "\"%s\" -c \"c=$KATANA_SH_CMD; unset KATANA_SH_CMD; eval \\\"$c\\\"\"", sh);
    ev[n++] = "KATANA_SH_CMD"; ev[n++] = cmd;
    for (int i = 0; env && env[i] && i < 6; i += 2) { ev[n++] = env[i]; ev[n++] = env[i + 1]; }
    ev[n] = NULL;
    return win_spawn(w, cl, cwd, ev, fl);
}

/* outro processo do proprio katana, solto (continua depois deste sair) e sem console */
static int win_self_detached(const char *const *args, int n) {
    char ex[1100], *cl = (char *)malloc(32768); size_t k = 0; WinProc w;
    if (!cl) return 0;
    if (!GetModuleFileNameA(NULL, ex, sizeof ex)) { free(cl); return 0; }
    k = win_arg(cl, 0, 32768, ex);
    for (int i = 0; i < n && k < 32768; i++) k = win_arg(cl, k, 32768, args[i]);
    const int ok = k < 32768 && win_spawn(&w, cl, NULL, NULL, WP_BREAK);
    if (ok) win_close(&w, 0);
    free(cl);
    return ok;
}

/* popen e pclose com o sh; o da CRT usa o cmd.exe, que nao entende aspas simples nem /dev/null. O codigo de pclose e o do comando */
static struct { FILE *f; WinProc w; } g_wp_open[16];
static FILE *wc_popen(const char *cmd, const char *mode) {
    WinProc w; const int wr = mode[0] == 'w';
    if (!win_spawn_sh(&w, cmd, NULL, NULL, wr ? WP_IN | WP_OUT_KEEP | WP_ERR_KEEP : WP_OUT | WP_ERR_KEEP)) return NULL;
    const int fd = _open_osfhandle((intptr_t)(wr ? w.in : w.out), wr ? _O_WRONLY | _O_BINARY : _O_RDONLY | _O_BINARY);
    if (fd < 0) { win_close(&w, 1); return NULL; }
    if (wr) w.in = NULL; else w.out = NULL;             /* o FILE e o dono da ponta */
    FILE *f = _fdopen(fd, wr ? "wb" : "rb");
    if (!f) { _close(fd); win_close(&w, 1); return NULL; }
    AcquireSRWLockExclusive(&g_wp_mu);
    int k = -1; for (int i = 0; i < 16 && k < 0; i++) if (!g_wp_open[i].f) { k = i; g_wp_open[i].f = f; g_wp_open[i].w = w; }
    ReleaseSRWLockExclusive(&g_wp_mu);
    if (k < 0) { fclose(f); win_close(&w, 1); errno = EMFILE; return NULL; }
    return f;
}
static int wc_pclose(FILE *f) {
    WinProc w; int rc = -1, ok = 0;
    AcquireSRWLockExclusive(&g_wp_mu);
    for (int i = 0; i < 16 && !ok; i++) if (g_wp_open[i].f == f) { w = g_wp_open[i].w; g_wp_open[i].f = NULL; ok = 1; }
    ReleaseSRWLockExclusive(&g_wp_mu);
    fclose(f);
    if (!ok) return -1;
    WaitForSingleObject(w.proc, INFINITE); win_exited(&w, 0, &rc);
    win_job_release(&w); win_close(&w, 0);
    return rc;
}
#define popen wc_popen
#define pclose wc_pclose

/* chamada no comeco do main: nada de traducao de \n em arquivo e saida, e as variaveis que o codigo comum espera */
static void win_start(void) {
    _setmode(0, _O_BINARY); _setmode(1, _O_BINARY); _setmode(2, _O_BINARY);
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
    const char *h = getenv("USERPROFILE"); char t[MAX_PATH + 2], v[1100];
    if (h && *h && !getenv("HOME")) { snprintf(v, sizeof v, "%s", h); wc_slashes(v); setenv("HOME", v, 1); }
    if (!getenv("TMPDIR")) { const DWORD n = GetTempPathA(sizeof t, t); if (n && n < sizeof t) { wc_slashes(t); size_t l = strlen(t); while (l > 3 && t[l - 1] == '/') t[--l] = 0; setenv("TMPDIR", t, 1); } }
    const HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE); DWORD m;
    if (GetConsoleMode(o, &m)) SetConsoleMode(o, m | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}
