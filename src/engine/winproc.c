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
#define WP_BASH 64       /* win_spawn_sh: o bash em vez do sh */
static SRWLOCK g_wp_mu = SRWLOCK_INIT;                  /* um CreateProcess por vez: outro filho criado no meio herdaria a ponta deste cano e ele nunca fecharia */
/* cl e gravavel (exigencia do CreateProcess). env: pares nome, valor, ..., NULL (ate 8). outf: arquivo que recebe a saida (herdavel), ou NULL.
 * 1 = iniciou */
static int win_spawn_to(WinProc *w, char *cl, const char *cwd, const char *const *env, int fl, HANDLE outf) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE ir = NULL, iw = NULL, or_ = NULL, ow = NULL;
    STARTUPINFOA si; PROCESS_INFORMATION pi; char old[8][1200]; int had[8], ne = 0;
    memset(w, 0, sizeof *w); memset(&si, 0, sizeof si); memset(&pi, 0, sizeof pi);
    fflush(stdout); fflush(stderr);
    AcquireSRWLockExclusive(&g_wp_mu);
    int ok = 1;
    if (fl & WP_IN) { ok = CreatePipe(&ir, &iw, &sa, 65536); if (ok) SetHandleInformation(iw, HANDLE_FLAG_INHERIT, 0); }
    if (ok && (fl & WP_OUT)) { ok = CreatePipe(&or_, &ow, &sa, 65536); if (ok) SetHandleInformation(or_, HANDLE_FLAG_INHERIT, 0); }
    const HANDLE nul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    if (ok) {
        si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = ir ? ir : nul;
        si.hStdOutput = ow ? ow : outf ? outf : fl & WP_OUT_KEEP ? GetStdHandle(STD_OUTPUT_HANDLE) : nul;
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
static int win_spawn(WinProc *w, char *cl, const char *cwd, const char *const *env, int fl) { return win_spawn_to(w, cl, cwd, env, fl, NULL); }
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
/* o bash do MSYS encerrado por um sinal n sai com n << 8: vira 128 + n, como no Linux */
static int wp_code(DWORD c) { return c >= 256 && c <= 64u << 8 && !(c & 255) ? 128 + (int)(c >> 8) : (int)c; }
static int win_exited(const WinProc *w, int ms, int *rc) {
    DWORD c = 0;
    if (WaitForSingleObject(w->proc, (DWORD)ms) != WAIT_OBJECT_0) return 0;
    GetExitCodeProcess(w->proc, &c); if (rc) *rc = wp_code(c);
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
 * aspas na linha de comando; acima do teto de uma variavel (32767) vai por um arquivo, que o sh le e apaga. env: ate 7 pares a mais.
 * outf: arquivo da saida, ou NULL. 0 sem sh ou falha */
static int win_spawn_sh_to(WinProc *w, const char *cmd, const char *cwd, const char *const *env, int fl, HANDLE outf) {
    const char *sh = win_sh(); char cl[1500], bash[1200], big[3000]; const char *ev[17]; int n = 0;
    memset(w, 0, sizeof *w);
    if (!sh) { errno = ENOENT; return 0; }
    if (fl & WP_BASH) {
        snprintf(bash, sizeof bash, "%s", sh); char *b = strrchr(bash, '\\'), *b2 = strrchr(bash, '/'); if (b2 > b) b = b2;
        if (b && !_stricmp(b + 1, "sh.exe") && (size_t)(b - bash) + 10 < sizeof bash) { strcpy(b + 1, "bash.exe"); if (wp_file(bash)) sh = bash; }
    }
    if (strlen(cmd) > 30000) {
        const char *td = getenv("TMPDIR"); char f[1200]; snprintf(f, sizeof f, "%.1000s/katana-cmd-XXXXXX", td && *td ? td : "/tmp");
        const int fd = strchr(f, '\'') ? -1 : mkstemp(f); if (fd < 0) return 0;
        const size_t l = strlen(cmd); const int ok = write(fd, cmd, l) == (ssize_t)l; close(fd);
        if (!ok) { remove(f); return 0; }
        snprintf(big, sizeof big, "KT_c=$(cat '%s'); rm -f '%s'; eval \"$KT_c\"", f, f); cmd = big;
    }
    snprintf(cl, sizeof cl, "\"%s\" -c \"c=$KATANA_SH_CMD; unset KATANA_SH_CMD; eval \\\"$c\\\"\"", sh);
    ev[n++] = "KATANA_SH_CMD"; ev[n++] = cmd;
    for (int i = 0; env && env[i] && i < 14; i += 2) { ev[n++] = env[i]; ev[n++] = env[i + 1]; }
    ev[n] = NULL;
    return win_spawn_to(w, cl, cwd, ev, fl, outf);
}
static int win_spawn_sh(WinProc *w, const char *cmd, const char *cwd, const char *const *env, int fl) { return win_spawn_sh_to(w, cmd, cwd, env, fl, NULL); }

/* programa no PATH (com as extensoes do Windows quando o nome nao tem); caminho em full */
static int win_which(const char *name, char *full, size_t cap) {
    static const char *const ext[] = { ".exe", ".cmd", ".bat", ".com" }; char t[1200], *fp;
    if (strchr(name, '/') || strchr(name, '\\')) { for (int i = -1; i < 4; i++) { snprintf(t, sizeof t, "%.1100s%s", name, i < 0 ? "" : ext[i]); if (wp_file(t) && (i >= 0 || strrchr(name, '.'))) { if (full) snprintf(full, cap, "%s", t); return 1; } } return 0; }
    for (int i = 0; i < 4; i++) if (SearchPathA(NULL, name, ext[i], sizeof t, t, &fp)) { if (full) { snprintf(full, cap, "%s", t); wc_slashes(full); } return 1; }
    return 0;
}

/* ---- filhos por pid: o codigo comum guarda um pid, espera com waitpid e encerra o grupo com kill(-pid). Aqui o pid leva ao objeto de
 * trabalho, que fica aberto depois do fim do shell enquanto houver neto vivo (servidor deixado com &) e fecha com o katana ---- */
#define WNOHANG 1
#define WP_KEEP 64
static struct { DWORD pid; int used, done, in_fd; unsigned gen; WinProc w; } g_wp_tab[WP_KEEP];
static SRWLOCK g_wp_tab_mu = SRWLOCK_INIT; static unsigned g_wp_gen;
static int wp_job_alive(HANDLE job) { JOBOBJECT_BASIC_ACCOUNTING_INFORMATION a; return job && QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &a, sizeof a, NULL) && a.ActiveProcesses > 0; }
/* guarda o filho (a tabela passa a ser dona dele) e devolve o pid, ou -1 com a tabela cheia (o filho e encerrado). in_fd: a ponta de escrita da
 * entrada dele como descritor, 0 se nao ha */
static pid_t wp_keep(WinProc *w, int in_fd) {
    int k = -1; pid_t pid = -1;
    AcquireSRWLockExclusive(&g_wp_tab_mu);
    for (int i = 0; i < WP_KEEP; i++) {
        if (g_wp_tab[i].used && g_wp_tab[i].done && !wp_job_alive(g_wp_tab[i].w.job)) { win_close(&g_wp_tab[i].w, 0); g_wp_tab[i].used = 0; }
        if (!g_wp_tab[i].used && k < 0) k = i;
    }
    if (k >= 0) { g_wp_tab[k].used = 1; g_wp_tab[k].done = 0; g_wp_tab[k].gen = ++g_wp_gen; g_wp_tab[k].pid = w->pid; g_wp_tab[k].in_fd = in_fd; g_wp_tab[k].w = *w; pid = (pid_t)w->pid; }
    ReleaseSRWLockExclusive(&g_wp_tab_mu);
    if (k < 0) win_close(w, 1);
    return pid;
}
static int wp_slot(long pid) { for (int i = 0; i < WP_KEEP; i++) if (g_wp_tab[i].used && (long)g_wp_tab[i].pid == pid) return i; return -1; }      /* dentro da trava */
static pid_t waitpid(pid_t pid, int *st, int opt) {
    AcquireSRWLockExclusive(&g_wp_tab_mu);
    const int k = wp_slot(pid); const HANDLE h = k >= 0 && !g_wp_tab[k].done ? g_wp_tab[k].w.proc : NULL;
    ReleaseSRWLockExclusive(&g_wp_tab_mu);
    if (!h) { errno = ECHILD; return -1; }
    if (WaitForSingleObject(h, opt & WNOHANG ? 0 : INFINITE) != WAIT_OBJECT_0) return 0;
    DWORD c = 0; GetExitCodeProcess(h, &c); if (st) *st = wp_code(c);
    AcquireSRWLockExclusive(&g_wp_tab_mu); g_wp_tab[k].done = 1; ReleaseSRWLockExclusive(&g_wp_tab_mu);
    return pid;
}
/* pid negativo: a arvore inteira daquele filho; qualquer sinal encerra (nao ha aviso previo que um programa de console receba) */
static int wp_kill(long pid, int sig) {
    if (pid > 0) { AcquireSRWLockExclusive(&g_wp_tab_mu); const int k = wp_slot(pid); ReleaseSRWLockExclusive(&g_wp_tab_mu); if (k < 0) return kill(pid, sig); pid = -pid; }
    AcquireSRWLockExclusive(&g_wp_tab_mu);
    const int k = wp_slot(-pid); int r = -1;
    if (k < 0) errno = ESRCH;
    else if (!sig) { r = wp_job_alive(g_wp_tab[k].w.job) ? 0 : -1; if (r) errno = ESRCH; }
    else r = (g_wp_tab[k].w.job ? TerminateJobObject(g_wp_tab[k].w.job, 128 + (UINT)sig) : TerminateProcess(g_wp_tab[k].w.proc, 128 + (UINT)sig)) ? 0 : -1;
    ReleaseSRWLockExclusive(&g_wp_tab_mu);
    return r;
}
#define kill wp_kill
/* prazo: encerra a arvore do filho depois de s segundos, se ele ainda for o mesmo */
typedef struct { pid_t pid; unsigned gen; int s; } WpLimit;
static DWORD WINAPI wp_limit_main(LPVOID p) {
    const WpLimit l = *(WpLimit *)p; free(p);
    Sleep((DWORD)l.s * 1000);
    AcquireSRWLockExclusive(&g_wp_tab_mu);
    const int k = wp_slot(l.pid); if (k >= 0 && g_wp_tab[k].gen == l.gen && g_wp_tab[k].w.job) TerminateJobObject(g_wp_tab[k].w.job, 143);
    ReleaseSRWLockExclusive(&g_wp_tab_mu);
    return 0;
}
static void wp_limit(pid_t pid, int s) {
    WpLimit *l = (WpLimit *)malloc(sizeof *l); if (!l) return;
    AcquireSRWLockExclusive(&g_wp_tab_mu); const int k = wp_slot(pid); l->pid = pid; l->s = s; l->gen = k >= 0 ? g_wp_tab[k].gen : 0; ReleaseSRWLockExclusive(&g_wp_tab_mu);
    const HANDLE h = CreateThread(NULL, 0, wp_limit_main, l, 0, NULL); if (h) CloseHandle(h); else free(l);
}
/* 1 = ha uma leitura pendente na outra ponta do cano (o programa esta parado esperando entrada); -1 = nao da para saber. A cota de escrita
 * do cano diminui pelo tamanho da leitura pendente, e tambem pelo que foi escrito e nao lido (unread: a ultima escrita) */
static int wp_reader_waits(int fd, unsigned unread) {
    struct { ULONG type, conf, maxi, curi, inq, avail, outq, wq, state, end; } f; struct { void *st; ULONG_PTR info; } io;
    static LONG (WINAPI *q)(HANDLE, void *, void *, ULONG, int); static int tried;
    if (!tried) { tried = 1; const HMODULE m = GetModuleHandleA("ntdll.dll"); if (m) *(FARPROC *)&q = GetProcAddress(m, "NtQueryInformationFile"); }
    if (!q || q((HANDLE)_get_osfhandle(fd), &io, &f, sizeof f, 24 /* FilePipeLocalInformation */) < 0) return -1;
    const ULONG quota = f.inq > f.outq ? f.inq : f.outq, used = quota > f.wq ? quota - f.wq : 0;
    return used && used != unread ? 1 : -1;
}
/* Os programas do MSYS (bash, cat, grep do Git) nao ficam parados numa leitura: consultam o cano vazio centenas de vezes por segundo. 1 = na
 * arvore do filho alguem faz isso e todo o resto sao shells parados a espera dele; com outro programa vivo (sleep, compilador) a consulta e o
 * shell esperando a saida desse programa. 0 = ninguem consulta e so ha programas do MSYS (um sleep): ninguem le; -1 = nao da para saber. Leva uns 0,4 s */
typedef struct { DWORD pid; int shell, msys; IO_COUNTERS io; ULONGLONG cpu; } WpSeen;
static int wp_tree_look(HANDLE job, WpSeen *v, int cap) {
    struct { DWORD all, n; ULONG_PTR id[64]; } l; int k = 0;
    if (!QueryInformationJobObject(job, (JOBOBJECTINFOCLASS)3 /* JobObjectBasicProcessIdList */, &l, sizeof l, NULL) || l.all > 64) return -1;
    for (DWORD i = 0; i < l.n && k < cap; i++) {
        const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)l.id[i]); if (!h) continue;
        char f[1200]; DWORD n = sizeof f; FILETIME a, b, c, d; const char *e = f;
        v[k].pid = (DWORD)l.id[i];
        if (QueryFullProcessImageNameA(h, 0, f, &n) && GetProcessIoCounters(h, &v[k].io) && GetProcessTimes(h, &a, &b, &c, &d)) {
            for (const char *q = f; *q; q++) if (*q == '\\' || *q == '/') e = q + 1;
            v[k].shell = !_stricmp(e, "bash.exe") || !_stricmp(e, "sh.exe") || !_stricmp(e, "conhost.exe") || !_stricmp(e, "env.exe") || !_stricmp(e, "timeout.exe");
            v[k].msys = !_stricmp(e, "conhost.exe") || strstr(f, "\\usr\\bin\\") || (v[k].shell && strstr(f, "\\bin\\"));
            v[k++].cpu = (((ULONGLONG)c.dwHighDateTime << 32) | c.dwLowDateTime) + (((ULONGLONG)d.dwHighDateTime << 32) | d.dwLowDateTime);
        }
        CloseHandle(h);
    }
    return k;
}
static int wp_tree_polls(pid_t pid) {
    WpSeen a[64], b[64]; HANDLE job = NULL; int found = 0, idle = 1, msys = 1;
    AcquireSRWLockExclusive(&g_wp_tab_mu);
    const int s = wp_slot(pid); if (s >= 0 && g_wp_tab[s].w.job) DuplicateHandle(GetCurrentProcess(), g_wp_tab[s].w.job, GetCurrentProcess(), &job, 0, FALSE, DUPLICATE_SAME_ACCESS);
    ReleaseSRWLockExclusive(&g_wp_tab_mu);
    if (!job) return -1;
    const int na = wp_tree_look(job, a, 64); Sleep(400);
    const int nb = na > 0 ? wp_tree_look(job, b, 64) : -1;
    CloseHandle(job);
    if (nb <= 0 || na != nb) return -1;
    for (int i = 0; i < nb; i++) {
        int j = 0; while (j < na && a[j].pid != b[i].pid) j++;
        if (j == na || b[i].io.ReadTransferCount != a[j].io.ReadTransferCount || b[i].io.WriteTransferCount != a[j].io.WriteTransferCount) return -1;
        const ULONGLONG ops = b[i].io.ReadOperationCount - a[j].io.ReadOperationCount + b[i].io.OtherOperationCount - a[j].io.OtherOperationCount;
        msys &= b[i].msys;
        if (ops >= 10) found = 1; else if (!b[i].shell || b[i].cpu - a[j].cpu > 300000 /* 30 ms */) idle = 0;
    }
    return found && idle ? 1 : !found && msys ? 0 : -1;
}
/* a saida vai ao modelo como no Linux: \r\n vira \n e as sequencias de escape (cor, cursor, titulo) saem. No lugar */
static void wp_crlf(char *s) {
    char *o = s;
    while (*s) {
        if (s[0] == '\r' && s[1] == '\n') { s++; continue; }
        if (*s != 0x1b) { *o++ = *s++; continue; }
        if (!*++s) break;
        if (*s == '[') { s++; while (*s && (*s < '@' || *s > '~')) s++; if (*s) s++; }
        else if (*s == ']' || *s == 'P') { while (*s && *s != 7 && !(s[0] == 0x1b && s[1] == '\\')) s++; if (*s) s += *s == 7 ? 1 : 2; }
        else { if (*s == '(' || *s == ')') s++; if (*s) s++; }
    }
    *o = 0;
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
/* system com o mesmo sh. Sem o Git instalado, o cmd.exe da CRT. (system)(cmd) chama sempre o da CRT */
static int wc_system(const char *cmd) {
    WinProc w; int rc = -1;
    if (!win_sh()) return (system)(cmd);
    if (!win_spawn_sh(&w, cmd, NULL, NULL, WP_OUT_KEEP | WP_ERR_KEEP)) return -1;
    WaitForSingleObject(w.proc, INFINITE); win_exited(&w, 0, &rc);
    win_job_release(&w); win_close(&w, 0);
    return rc;
}
#define system(c) wc_system(c)
#define popen wc_popen
#define pclose wc_pclose

/* le a saida do filho ate o fim, o prazo (ms), o pedido de parar ou fn devolver 0, e fecha tudo. Devolve o codigo de saida, WIN_LATE ou WIN_STOPPED */
#define WIN_LATE (-2)
#define WIN_STOPPED (-3)
static int win_pump(WinProc *w, int ms, volatile sig_atomic_t *stop, int (*fn)(void *u, const void *b, size_t n), void *u) {
    static __thread char b[65536]; const ULONGLONG t0 = GetTickCount64(); int rc = 0;
    for (;;) {
        const LONGLONG left = ms - (LONGLONG)(GetTickCount64() - t0);
        if (stop && *stop) { win_close(w, 1); return WIN_STOPPED; }
        if (left <= 0) { win_close(w, 1); return WIN_LATE; }
        const int r = win_recv(w->out, b, sizeof b, left > 200 ? 200 : (int)left);
        if (r < 0) break;
        if (r && !fn(u, b, (size_t)r)) { win_close(w, 1); return WIN_STOPPED; }
    }
    if (!win_exited(w, 2000, &rc)) { win_close(w, 1); return WIN_STOPPED; }
    win_close(w, 0); return rc;
}
/* programa do PATH sem shell, com a entrada vazia; /dev/null nos argumentos vira NUL. 0 = nao iniciou */
static int win_spawn_argv(WinProc *w, char *const *argv, int fl) {
    char f[1200], *cl = (char *)malloc(32768); size_t n = 0; int ok = cl && win_which(argv[0], f, sizeof f);
    if (ok) { n = win_arg(cl, 0, 32768, f); for (int i = 1; argv[i] && n < 32768; i++) n = win_arg(cl, n, 32768, !strcmp(argv[i], "/dev/null") ? "NUL" : argv[i]); }
    ok = ok && n < 32768 && win_spawn(w, cl, NULL, NULL, fl);
    free(cl); return ok;
}

/* chamada no comeco do main: nada de traducao de \n em arquivo e saida, e as variaveis que o codigo comum espera */
static void win_start(void) {
    __builtin_cpu_init();                    /* no Linux a libc ja faz: __builtin_cpu_supports vale em qualquer ponto */
    _setmode(0, _O_BINARY); _setmode(1, _O_BINARY); _setmode(2, _O_BINARY);
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
    const char *h = getenv("HOME"); char t[MAX_PATH + 2], v[1100];
    if (!h || !*h) h = getenv("USERPROFILE");
    if (h && *h) { snprintf(v, sizeof v, "%s", h); wc_slashes(v); setenv("HOME", v, 1); }
    const char *td = getenv("TMPDIR");       /* vai em linhas de comando do sh, que come a barra invertida */
    if (td && *td && strlen(td) < sizeof v) { snprintf(v, sizeof v, "%s", td); wc_slashes(v); setenv("TMPDIR", v, 1); }
    else { const DWORD n = GetTempPathA(sizeof t, t); if (n && n < sizeof t) { wc_slashes(t); size_t l = strlen(t); while (l > 3 && t[l - 1] == '/') t[--l] = 0; setenv("TMPDIR", t, 1); } }
    const HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE); DWORD m;
    if (GetConsoleMode(o, &m)) SetConsoleMode(o, m | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}
