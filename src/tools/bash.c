/* ---------- ferramentas Bash, TaskStop, Monitor, SendInput (ver docs/tools.md) ----------
 * Bash: cada comando roda num shell novo (bash, ou sh se nao houver), em nova sessao, num PSEUDO-TERMINAL (stdin, stdout e
 * stderr). Um processo copiador (ctb_pump) le o terminal e grava a saida, sem sequencias de escape, num ARQUIVO
 * (~/.katana/jobs/bash-<pid>-<n>.log). O katana espera ate o timeout lendo o arquivo (a interface ve a saida ao vivo); se o
 * comando nao acabou, ele nao morre: entra na tabela de trabalhos de jobs.c (g_jobs) e vira tarefa em segundo plano.
 * Pergunta: se o comando fica parado lendo o terminal (ou, sem /proc, a saida acaba numa linha com cara de pergunta) depois
 * de um silencio (KATANA_PROMPT_WAIT ms, padrao 2000), o Bash nao espera o timeout: a tarefa passa para segundo plano e o
 * modelo recebe "[waiting for input: ...]" com o numero dela; SendInput escreve no terminal dela. Pergunta de SEGREDO (eco
 * desligado no terminal, ou senha/frase secreta/PIN/codigo/token no texto): o katana pede ao usuario (input_ask, agent/sudo.c:
 * marcador ASKINPUT mascarado no desktop, /dev/tty no terminal) e escreve direto no terminal; o modelo so ve a marca. Pergunta
 * comum: o modelo recebe a pergunta, o contexto e dicas calculadas (ctb_hints); responde se sabe ou passa ao usuario (ask_user).
 * A pasta do shell persiste entre chamadas so para o Bash (g_ctb_cwd): o roteiro grava `pwd -P` ao sair (trap EXIT);
 * se a pasta final ficar fora da pasta de trabalho do agente (e das pastas liberadas), volta para a pasta de trabalho
 * e o resultado avisa. Variaveis de ambiente nao persistem. O PATH ganha as pastas usuais de programas do usuario (ctb_path).
 * TaskStop encerra uma tarefa (grupo inteiro). Monitor inicia um comando em segundo plano com prazo (padrao 5 min). */

#ifndef _WIN32
#include <glob.h>
#include <dirent.h>
#include <poll.h>
#include <pwd.h>
#endif
static char g_ctb_cwd[4200];       /* pasta do shell do Bash entre chamadas ("" = pasta de trabalho do agente) */
static int g_ctb_seq;

/* pasta de trabalho do agente (realpath) */
static void ctb_project(char *o, size_t cap) {
    char c[4200];
    if (!getcwd(c, sizeof c) || !realpath(c, o)) snprintf(o, cap, "%s", c);
    (void)cap;
}
/* 1 se d esta dentro da pasta de trabalho ou de uma pasta liberada pelo usuario */
static int ctb_allowed(const char *d) {
    char p[4200];
    ctb_project(p, sizeof p);
    if (path_under(p, d)) return 1;
    for (int i = 0; i < g_nroots; i++) if (path_under(g_roots[i], d)) return 1;
    for (int i = 0; i < g_nwroots; i++) if (path_under(g_wroots[i], d)) return 1;
    return 0;
}
/* pasta onde o proximo comando comeca */
static void ctb_start_dir(char *o, size_t cap) {
    struct stat st;
    if (g_ctb_cwd[0] && stat(g_ctb_cwd, &st) == 0 && S_ISDIR(st.st_mode) && ctb_allowed(g_ctb_cwd)) { snprintf(o, cap, "%s", g_ctb_cwd); return; }
    g_ctb_cwd[0] = 0;
    ctb_project(o, cap);
}
/* acrescenta s entre aspas simples (seguro para o shell) */
static size_t ctb_q(char *w, const char *s) {
    size_t n = 0;
    w[n++] = '\'';
    for (; *s; s++) { if (*s == '\'') { memcpy(w + n, "'\\''", 4); n += 4; } else w[n++] = *s; }
    w[n++] = '\'';
    w[n] = 0;
    return n;
}
/* terminal de um comando: ponta mestre (fd+1, 0 = sem terminal), copiador e nome do terminal */
typedef struct { int mfd; pid_t pump; char slave[64]; } CtbPty;

#ifdef _WIN32
#include "tools/bash_win.c"
#else
static const char *ctb_shell(void) { return access("/bin/bash", X_OK) == 0 ? "/bin/bash" : "/bin/sh"; }


/* versao principal de uma pasta .../node/vNN.x/bin (0 se nao tiver) */
static long ctb_major(const char *p) { const char *v = strstr(p, "/node/v"); return v ? strtol(v + 7, NULL, 10) : 0; }
/* "PATH=..." do comando: o do katana mais as pastas usuais de programas do usuario que existirem e ainda nao estiverem nele */
static void ctb_path(char *o, size_t cap) {
    const char *p = getenv("PATH");
    if (!p || !*p) p = "/usr/local/bin:/usr/bin:/bin";
    size_t n = (size_t)snprintf(o, cap, "PATH=%s", p);
    if (n >= cap) { o[cap - 1] = 0; return; }
    static char c[12][1100];
    int nc = 0;
    const char *h = getenv("HOME");
    if (h && *h) {
        static const char *const rel[] = { ".local/bin", ".cargo/bin", ".local/share/swiftly/bin", "go/bin", ".bun/bin", ".deno/bin", ".dotnet/tools", NULL };
        for (int i = 0; rel[i]; i++) snprintf(c[nc++], sizeof c[0], "%s/%s", h, rel[i]);
        char pat[1100];
        snprintf(pat, sizeof pat, "%s/.nvm/versions/node/*/bin", h);
        glob_t g;
        if (glob(pat, 0, NULL, &g) == 0) {                   /* node: a versao mais nova instalada */
            size_t best = 0;
            for (size_t i = 1; i < g.gl_pathc; i++) if (ctb_major(g.gl_pathv[i]) > ctb_major(g.gl_pathv[best])) best = i;
            if (g.gl_pathc) snprintf(c[nc++], sizeof c[0], "%s", g.gl_pathv[best]);
            globfree(&g);
        }
    }
    snprintf(c[nc++], sizeof c[0], "/usr/local/go/bin");
    for (int i = 0; i < nc; i++) {
        struct stat st;
        if (stat(c[i], &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        const size_t l = strlen(c[i]);
        int have = 0;
        for (const char *q = p; *q; ) { const size_t k = strcspn(q, ":"); if (k == l && !strncmp(q, c[i], l)) { have = 1; break; } q += k; if (*q) q++; }
        if (!have && n + l + 2 < cap) n += (size_t)snprintf(o + n, cap - n, ":%s", c[i]);
    }
}

/* copiador: le o terminal e grava no arquivo sem as sequencias de escape (cor, cursor, titulo); \r\n vira \n e \r sozinho
 * (barra de progresso) vira quebra de linha; outros caracteres de controle saem. Sai quando ninguem mais segura o terminal. */
static void ctb_pump(int m, int lf) {
    static char in[8192], ob[2 * 8192 + 8];
    int st = 0, cr = 0;
    for (;;) {
        const ssize_t k = read(m, in, sizeof in);
        if (k < 0 && errno == EINTR) continue;
        if (k < 0 && errno == EAGAIN) { usleep(20000); continue; }
        if (k <= 0) break;                                   /* EIO: o ultimo processo soltou o terminal */
        size_t o = 0;
        for (ssize_t i = 0; i < k; i++) {
            const unsigned char c = (unsigned char)in[i];
            if (st == 1) { st = c == '[' ? 2 : (c == ']' || c == 'P' || c == '_' || c == '^') ? 3 : (c == '(' || c == ')' || c == '*' || c == '+' || c == '#' || c == '%') ? 4 : 0; continue; }
            if (st == 2) { if (c >= 0x40 && c <= 0x7e) st = 0; continue; }       /* CSI: ate o byte final */
            if (st == 3) { if (c == 7) st = 0; else if (c == 0x1b) st = 5; continue; }      /* OSC/DCS: ate BEL ou ESC \ */
            if (st == 5) { st = c == '\\' ? 0 : 3; continue; }
            if (st == 4) { st = 0; continue; }
            if (c == 0x1b) { st = 1; continue; }
            if (cr) { cr = 0; ob[o++] = '\n'; if (c == '\n') continue; }
            if (c == '\r') { cr = 1; continue; }
            if ((c < 0x20 && c != '\n' && c != '\t') || c == 0x7f) continue;
            ob[o++] = (char)c;
        }
        for (size_t w = 0; w < o; ) {
            const ssize_t r = write(lf, ob + w, o - w);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) break;
            w += (size_t)r;
        }
    }
    if (cr && write(lf, "\n", 1) < 0) {}
}

/* inicia o roteiro em nova sessao, com um pseudo-terminal como stdin/stdout/stderr e o copiador gravando a saida em log;
 * devolve o pid ou -1. Sem pseudo-terminal (falhou ao abrir): stdin /dev/null e a saida direto no arquivo (t->mfd = 0). */
static pid_t ctb_spawn(const char *script, const char *log, CtbPty *t, int sudo) {
    static char *envp[4096];                                 /* ambiente herdado + variaveis que evitam prompts e cores */
    int ne = 0;
    for (char **e = environ; e && *e && ne < 4080; e++)
        if (strncmp(*e, "GIT_TERMINAL_PROMPT=", 20) && strncmp(*e, "PAGER=", 6) && strncmp(*e, "PATH=", 5) && strncmp(*e, "TERM=", 5) &&
            strncmp(*e, "NO_COLOR=", 9) && strncmp(*e, "COLUMNS=", 8) && strncmp(*e, "LINES=", 6)) envp[ne++] = *e;
    static char pathenv[16384];
    ctb_path(pathenv, sizeof pathenv);
    envp[ne++] = pathenv;
    envp[ne++] = (char *)"GIT_TERMINAL_PROMPT=0"; envp[ne++] = (char *)"PAGER=cat";
    envp[ne++] = (char *)"TERM=dumb"; envp[ne++] = (char *)"NO_COLOR=1";
    static char pwenv[300], apenv[560];
    if (sudo && g_sudo_pw[0] && g_askpass_path[0]) {          /* so o comando que usa sudo; a senha vai por arquivo 0600 (o askpass le), nunca no ambiente */
        snprintf(pwenv, sizeof pwenv, "KATANA_PWFILE=%s", pwfile_path()); snprintf(apenv, sizeof apenv, "SUDO_ASKPASS=%s", g_askpass_path);
        envp[ne++] = pwenv; envp[ne++] = apenv;
    }
    envp[ne] = NULL;
    mkdir_parents(log);
    t->mfd = 0; t->pump = 0; t->slave[0] = 0;
    const int lf = open(log, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0600), dn = open("/dev/null", O_RDWR);
    if (lf < 0) { if (dn >= 0) close(dn); return -1; }
    int m = posix_openpt(O_RDWR | O_NOCTTY), s = -1;
    if (m >= 0) {
        fcntl(m, F_SETFD, FD_CLOEXEC);
        const char *sn = grantpt(m) == 0 && unlockpt(m) == 0 ? ptsname(m) : NULL;
        if (sn) { snprintf(t->slave, sizeof t->slave, "%s", sn); s = open(t->slave, O_RDWR | O_NOCTTY); }
        if (s < 0) { close(m); m = -1; t->slave[0] = 0; }
        else {
            struct termios tio;
            if (tcgetattr(s, &tio) == 0) { tio.c_oflag &= ~(tcflag_t)ONLCR; tcsetattr(s, TCSANOW, &tio); }    /* \n sem \r */
            struct winsize ws;
            memset(&ws, 0, sizeof ws); ws.ws_row = 50; ws.ws_col = 200;
            ioctl(s, TIOCSWINSZ, &ws);
        }
    }
    const char *sh = ctb_shell();
    char *se = (char *)malloc(strlen(script) + 8);         /* __KT_S=<roteiro> (ver o filho) */
    if (!se) { if (m >= 0) close(m); if (s >= 0) close(s); close(lf); if (dn >= 0) close(dn); return -1; }
    sprintf(se, "__KT_S=%s", script);
    fflush(stdout); fflush(stderr);
    const pid_t pid = fork();
    if (pid == 0) {
        setsid();
        signal(SIGPIPE, SIG_DFL);
        /* quando o shell (dono do terminal) acaba, o sistema manda SIGHUP ao grupo dele: matava o servidor deixado com `&`. No fim da sessao
         * quem encerra e o vigia (reaper.c), pelo grupo */
        signal(SIGHUP, SIG_IGN);
        if (s >= 0) { ioctl(s, TIOCSCTTY, 0); dup2(s, 0); dup2(s, 1); dup2(s, 2); if (s > 2) close(s); }
        else { if (dn >= 0) dup2(dn, 0); dup2(lf, 1); dup2(lf, 2); }
        if (lf > 2) close(lf);
        if (dn > 2) close(dn);
        /* o roteiro vai numa variavel de ambiente, nao na linha de comando: `pkill -f <padrao>` casava com o proprio shell
         * (o texto do comando estava no argv) e o matava (codigo 143 no agente.log); o shell copia e apaga a variavel */
        envp[ne] = se; envp[ne + 1] = NULL;
        execve(sh, (char *const[]){ (char *)sh, (char *)"-c", (char *)"__KT_s=$__KT_S; unset __KT_S; eval \"$__KT_s\"", (char *)sh, NULL }, envp);
        _exit(127);
    }
    free(se);
    if (s >= 0) close(s);
    if (pid < 0) { if (m >= 0) close(m); close(lf); if (dn >= 0) close(dn); return -1; }
    reap_add(pid);
    if (m >= 0) {
        const pid_t pp = fork();
        if (pp == 0) {                                       /* copiador: sessao propria, sem os descritores do katana */
            setsid();
            signal(SIGINT, SIG_IGN); signal(SIGHUP, SIG_IGN); signal(SIGTERM, SIG_DFL); signal(SIGPIPE, SIG_IGN);
            if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); }
            for (int fd = 3; fd < 4096; fd++) if (fd != m && fd != lf) close(fd);
            ctb_pump(m, lf);
            _exit(0);
        }
        if (pp < 0) { kill(-pid, SIGKILL); waitpid(pid, NULL, 0); close(m); close(lf); if (dn >= 0) close(dn); return -1; }
        reap_add(pp);
        t->pump = pp; t->mfd = m + 1;
    }
    close(lf); if (dn >= 0) close(dn);
    return pid;
}
/* o comando acabou (ou foi encerrado): espera o copiador gravar o resto (ate wait_s) e solta a ponta mestre */
static void ctb_pty_close(CtbPty *t, double wait_s) {
    if (t->pump > 0) {
        const double t0 = cm_now();
        int gone = 0;
        for (;;) { if (waitpid(t->pump, NULL, WNOHANG) != 0) { gone = 1; break; } if (cm_now() - t0 >= wait_s) break; usleep(10000); }
        if (!gone) pump_later(t->pump);
        t->pump = 0;
    }
    if (t->mfd > 0) { close(t->mfd - 1); t->mfd = 0; }
}
/* escreve n bytes no terminal (espera ate 2 s se ele estiver cheio); devolve os bytes escritos, *err = errno se parou antes */
static size_t ctb_write(int m, const char *s, size_t n, int *err) {
    size_t put = 0;
    *err = 0;
    const double t0 = cm_now();
    while (put < n) {
        struct pollfd pf = { m, POLLOUT, 0 };
        const int pr = poll(&pf, 1, 100);
        if (pr < 0 && errno == EINTR) continue;
        if (pr <= 0 || !(pf.revents & POLLOUT)) { if (cm_now() - t0 < 2.0 && pr == 0) continue; *err = pr < 0 ? errno : EIO; break; }
        const size_t c = n - put > 512 ? 512 : n - put;
        const ssize_t k = write(m, s + put, c);
        if (k > 0) { put += (size_t)k; continue; }
        if (k < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        *err = k < 0 ? errno : EIO;
        break;
    }
    return put;
}
/* o Ctrl+C do usuario na pergunta */
static void ctb_note(int m, const char *log, const char *s, size_t n) {      /* texto do katana na saida do comando */
    (void)m; const int lf = open(log, O_WRONLY | O_APPEND); if (lf < 0) return;
    if (write(lf, s, n) < 0) {}
    close(lf);
}
static void ctb_cancel(int m) { int err; ctb_write(m, "\x03", 1, &err); }
#endif
/* ---------- N9: o Bash conhece a maquina ----------
 * Troca automatica so quando o sentido e o mesmo e o nome pedido NAO existe: `python` sem python no PATH roda python3;
 * `pip` sem pip roda pip3 (ou python3 -m pip). E uma funcao do shell definida no roteiro, so quando TODA ocorrencia do
 * nome fora de aspas esta em posicao de comando (assim `command -v python`, `which pip`, `sudo python`, `timeout 5 python`
 * ou `xargs python` ficam como estao e caem na dica). A primeira linha do resultado diz a troca. O resto (pip recusado pelo
 * PEP 668, modulo que falta, aparelho do adb, codigo 143/124) e so dica: cmd_hint (agent/diagnose.c), sem mudar o comando. */
static char g_ctb_rw[300];         /* aviso da troca feita no ultimo roteiro ("" = nenhuma) */

/* 1 se name aparece no comando (fora de aspas) e toda ocorrencia esta em posicao de comando que uma funcao do shell atende */
static int ctb_cmdpos_only(const char *cmd, const char *name) {
    static const char *const kw[] = { "if", "then", "else", "elif", "do", "while", "until", "!", "time", "{", NULL };
    const size_t nl = strlen(name);
    int pos = 1, q = 0, hit = 0;
    for (const char *p = cmd; *p; ) {
        if (q) { if (*p == '\\' && q == '"' && p[1]) p++; else if (*p == q) q = 0; p++; continue; }
        if (*p == '\'' || *p == '"') { q = *p++; pos = 0; continue; }
        if (*p == '\\' && p[1]) { p += 2; pos = 0; continue; }
        if (*p == '#' && (p == cmd || p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\n')) { while (*p && *p != '\n') p++; continue; }
        if (*p == '&' && ((p > cmd && p[-1] == '>') || p[1] == '>')) { p++; continue; }       /* 2>&1, &> */
        if (strchr(";&|(){}`\n", *p)) { pos = 1; p++; continue; }
        if (*p == '$' && p[1] == '(') { pos = 1; p += 2; continue; }
        if (*p == ' ' || *p == '\t') { p++; continue; }
        const size_t l = strcspn(p, " \t\n;&|()`'\"<>");
        if (!l) { pos = 0; p++; continue; }
        if (l == nl && !strncmp(p, name, nl)) { if (!pos) return 0; hit = 1; pos = 0; p += l; continue; }
        int stay = 0;
        if (pos) {
            const char *eq = memchr(p, '=', l);
            if (eq && eq > p) stay = 1;                                  /* VAR=valor antes do comando */
            for (int i = 0; kw[i] && !stay; i++) if (strlen(kw[i]) == l && !strncmp(p, kw[i], l)) stay = 1;
        }
        pos = stay;
        p += l;
    }
    return hit;
}
/* funcoes de troca para o roteiro (em pre) e o aviso em g_ctb_rw */
static void ctb_rewrites(const char *cmd, char *pre, size_t cap) {
    size_t n = 0;
    pre[0] = 0; g_ctb_rw[0] = 0;
    char note[300] = "";
    if (strstr(cmd, "python") && !diag_which("python", NULL, 0) && diag_which("python3", NULL, 0) && ctb_cmdpos_only(cmd, "python")) {
        n += (size_t)snprintf(pre + n, cap - n, "python() { command python3 \"$@\"; }\n");
        snprintf(note, sizeof note, "`python` is not installed here, so it ran as python3");
    }
    if (strstr(cmd, "pip") && !diag_which("pip", NULL, 0) && ctb_cmdpos_only(cmd, "pip")) {
        const char *to = diag_which("pip3", NULL, 0) ? "pip3" : diag_which("python3", NULL, 0) && diag_py()->pipmod ? "python3 -m pip" : NULL;
        if (to && n < cap) {
            n += (size_t)snprintf(pre + n, cap - n, "pip() { command %s \"$@\"; }\n", to);
            const size_t k = strlen(note);
            snprintf(note + k, sizeof note - k, "%s`pip` is not installed here, so it ran as %s", k ? "; " : "", to);
        }
    }
    if (note[0]) snprintf(g_ctb_rw, sizeof g_ctb_rw, "[rewritten: %s]", note);
}
/* poe o aviso da troca na primeira linha do resultado */
static void ctb_rw_prepend(char *out, size_t cap) {
    if (!g_ctb_rw[0]) return;
    const size_t k = strlen(g_ctb_rw) + 1, l = strlen(out);
    if (k + 1 >= cap) return;
    const size_t keep = l + k + 1 <= cap ? l : cap - k - 1;
    memmove(out + k, out, keep); out[k + keep] = 0;
    memcpy(out, g_ctb_rw, k - 1); out[k - 1] = '\n';
    g_ctb_rw[0] = 0;
}

#ifdef _WIN32
#define CTB_PWD "-W"               /* C:/pasta, e nao /c/pasta: o resto do katana so conhece a primeira forma */
#else
#define CTB_PWD "-P"
#endif
/* roteiro: entra na pasta, (opcional) grava a pasta final ao sair, funcao sudo -A, trocas do N9 e o comando */
static char *ctb_script(const char *cmd, const char *dir, const char *cwdfile, int sudo) {
    char pre[300];
    ctb_rewrites(cmd, pre, sizeof pre);
    char *s = (char *)malloc(strlen(cmd) + strlen(dir) * 4 + (cwdfile ? strlen(cwdfile) * 4 : 0) + strlen(pre) + 700);
    if (!s) return NULL;
    size_t n = 0;
    if (cwdfile) { n += (size_t)sprintf(s + n, "trap 'pwd " CTB_PWD " > \"$__KT_CWD\" 2>/dev/null' EXIT\n__KT_CWD="); n += ctb_q(s + n, cwdfile); s[n++] = '\n'; }
#ifdef _WIN32      /* as pastas usuais de programas do usuario (no Linux, ctb_path) */
    n += (size_t)sprintf(s + n, "cd -- \"$HOME\" 2>/dev/null && for d in .local/bin .cargo/bin go/bin .bun/bin .deno/bin .dotnet/tools; do "
        "case \":$PATH:\" in *\":$PWD/$d:\"*) ;; *) [ -d \"$PWD/$d\" ] && PATH=\"$PATH:$PWD/$d\";; esac; done; unset d\n");
#endif
    n += (size_t)sprintf(s + n, "cd -- "); n += ctb_q(s + n, dir); n += (size_t)sprintf(s + n, " || exit 1\n");
    if (sudo) n += (size_t)sprintf(s + n, "sudo() { command sudo -A \"$@\"; }\n");
    n += (size_t)sprintf(s + n, "%s", pre);
    sprintf(s + n, "%s\n", cmd);
    return s;
}
/* um lugar na tabela de trabalhos (jobs.c); NULL se os JOB_N estao rodando */
static Job *ctb_slot(void) {
    Job *j = NULL;
    for (int i = 0; i < JOB_N; i++) job_poll(&g_jobs[i]);
    for (int i = 0; i < JOB_N && !j; i++) if (!g_jobs[i].id) j = &g_jobs[i];
    if (!j) for (int i = 0; i < JOB_N; i++) if (g_jobs[i].done && (!j || g_jobs[i].id < j->id)) j = &g_jobs[i];
    if (j && j->id) remove(j->log);
    return j;
}
static Job *ctb_adopt(pid_t pid, const char *log, const char *cmd, time_t t0, CtbPty *t) {
    Job *j = ctb_slot();
    if (!j) return NULL;
    memset(j, 0, sizeof *j);
    j->id = ++g_job_seq; j->pid = pid; j->t0 = t0;
    if (t) { j->mfd = t->mfd; j->pump = t->pump; snprintf(j->slave, sizeof j->slave, "%s", t->slave); t->mfd = 0; t->pump = 0; }     /* a tarefa fica com o terminal */
    snprintf(j->log, sizeof j->log, "%s", log);
    snprintf(j->cmd, sizeof j->cmd, "%.190s", cmd);
    if (!g_job_exit) { atexit(job_all_kill); g_job_exit = 1; }
    return j;
}
static void ctb_logpath(char *o, size_t cap) {
    char h[1024];
    agent_home(h, sizeof h);
    snprintf(o, cap, "%s/.katana/jobs/bash-%ld-%d.log", h, (long)getpid(), ++g_ctb_seq);
}
/* le de f a partir de off ate n bytes, NUL vira espaco; devolve bytes lidos */
static size_t ctb_read(const char *path, long off, char *o, size_t n) {
    FILE *f = fopen(path, "rb");
    if (!f) { o[0] = 0; return 0; }
    fseek(f, off, SEEK_SET);
    size_t k = fread(o, 1, n, f);
    fclose(f);
    for (size_t i = 0; i < k; i++) if (!o[i] || o[i] == 1) o[i] = ' ';
    o[k] = 0;
    return k;
}
static long ctb_size(const char *path) { struct stat st; return stat(path, &st) == 0 ? (long)st.st_size : 0; }
/* nao corta um caractere UTF-8 no meio: recua n ate um inicio de caractere */
static size_t ctb_utf8(const char *s, size_t n) { while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--; return n; }

/* ---- perguntas do comando (terminal parado esperando resposta) ---- */
/* 1 = algum processo da sessao sid esta parado lendo o terminal (slave ou /dev/tty); 0 = nenhum (todos rodando, em sleep ou
 * esperando um filho); -1 = nao da para saber (alguma thread em poll/epoll/futex/sigsuspend, /proc fechado, outra arquitetura):
 * entao o texto da ultima linha decide (ctb_prompt_like) */
#ifndef _WIN32
static int ctb_reading(pid_t sid, const char *slave) {
#if defined(__x86_64__) || defined(__aarch64__)
#if defined(__x86_64__)
    static const long rd[] = { 0, 19, 275, -9 };      /* read, readv, splice */
    static const long tm[] = { 35, 230, 61, 247, -9 };  /* nanosleep, clock_nanosleep, wait4, waitid */
#else
    static const long rd[] = { 63, 65, 76, -9 };
    static const long tm[] = { 101, 115, 260, 95, -9 };
#endif
    DIR *d = opendir("/proc");
    if (!d) return -1;
    int res = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        char p[300], b[1024];
        snprintf(p, sizeof p, "/proc/%s/stat", e->d_name);
        FILE *f = fopen(p, "r");
        if (!f) continue;
        size_t k = fread(b, 1, sizeof b - 1, f);
        fclose(f);
        b[k] = 0;
        const char *rp = strrchr(b, ')');
        char state = 0;
        int ppid = 0, pgrp = 0, sess = 0;
        if (!rp || sscanf(rp + 1, " %c %d %d %d", &state, &ppid, &pgrp, &sess) != 4 || sess != (int)sid || state == 'Z') continue;
        if (state == 'R') { res = res < 0 ? res : 0; continue; }
        /* todas as threads do processo (um programa com varias threads le o terminal numa delas; a principal pode estar em sigsuspend,
           futex ou epoll): leitura do terminal = 1; dormindo em outra chamada = nao da para saber (-1), o texto da ultima linha decide */
        char td[300];
        snprintf(td, sizeof td, "/proc/%s/task", e->d_name);
        DIR *dt = opendir(td);
        if (!dt) { res = -1; continue; }
        int unk = 0;                                         /* alguma thread dorme numa chamada que pode ser espera de entrada */
        struct dirent *et;
        while ((et = readdir(dt))) {
            if (!isdigit((unsigned char)et->d_name[0])) continue;
            snprintf(p, sizeof p, "/proc/%s/task/%s/syscall", e->d_name, et->d_name);
            f = fopen(p, "r");
            if (!f) { res = -1; continue; }
            k = fread(b, 1, sizeof b - 1, f);
            fclose(f);
            b[k] = 0;
            long nr = -1;
            unsigned long a0 = 0;
            if (sscanf(b, "%ld 0x%lx", &nr, &a0) != 2) { if (strncmp(b, "running", 7)) res = -1; continue; }
            int isrd = 0, istm = 0;
            for (int i = 0; rd[i] >= 0; i++) if (nr == rd[i]) isrd = 1;
            for (int i = 0; tm[i] >= 0; i++) if (nr == tm[i]) istm = 1;
            if (isrd) {
                char l[256];
                snprintf(p, sizeof p, "/proc/%s/fd/%lu", e->d_name, a0);
                const ssize_t ll = readlink(p, l, sizeof l - 1);
                if (ll > 0) { l[ll] = 0; if (!strcmp(l, slave) || !strcmp(l, "/dev/tty")) { closedir(dt); closedir(d); return 1; } }
            } else if (!istm) unk = 1;
        }
        closedir(dt);
        /* processo so com threads em sleep/wait (um `sleep`, o shell esperando o filho): esta contando tempo, nao lendo; qualquer
           outra espera (sigsuspend, futex, epoll, poll) num programa de varias threads pode ser a leitura do terminal */
        if (unk) res = -1;
    }
    closedir(d);
    return res;
#else
    (void)sid; (void)slave;
    return -1;
#endif
}
#endif
/* ultima linha da saida (ou a anterior nao vazia, se a saida acaba em quebra de linha), sem espacos nas pontas e com " virando ';
 * *nl = 1 se a saida acaba em quebra de linha */
static void ctb_last_line(const char *log, char *o, size_t cap, int *nl) {
    char b[704];
    const long sz = ctb_size(log);
    size_t k = ctb_read(log, sz > 600 ? sz - 600 : 0, b, 600);
    *nl = k && b[k - 1] == '\n';
    while (k && (b[k - 1] == '\n' || b[k - 1] == ' ' || b[k - 1] == '\t')) k--;
    b[k] = 0;
    size_t i = k;
    while (i && b[i - 1] != '\n') i--;
    const char *ln = b + i;
    while (*ln == ' ' || *ln == '\t') ln++;
    size_t n = 0;
    for (; ln[n] && n + 1 < cap && n < 200; n++) o[n] = ln[n] == '"' ? '\'' : ln[n];
    if (ln[n]) n = ctb_utf8(o, n);
    o[n] = 0;
}
/* w aparece em s como palavra inteira (s ja em minusculas) */
static int ctb_word(const char *s, const char *w) {
    const size_t l = strlen(w);
    for (const char *q = s; (q = strstr(q, w)); q++)
        if ((q == s || !isalnum((unsigned char)q[-1])) && !isalnum((unsigned char)q[l])) return 1;
    return 0;
}
static void ctb_lower(const char *s, char *o, size_t cap) { size_t n = 0; for (; s[n] && n + 1 < cap; n++) o[n] = (char)tolower((unsigned char)s[n]); o[n] = 0; }
/* a linha tem cara de pergunta (usado quando nao da para ver se o processo le o terminal) */
static int ctb_prompt_like(const char *l) {
    char lo[256];
    ctb_lower(l, lo, sizeof lo);
    size_t n = strlen(lo);
    if (!n) return 0;
    const char c = lo[n - 1];
    if (c == ':' || c == '?' || c == ']' || c == ')' || c == '>') return 1;
    static const char *const w[] = { "password", "passphrase", "[sudo]", "pin", "code", "token", "login", "username", "(y/n)", "[y/n]", "(yes/no)", "select", "path to", "enter", "choose", NULL };
    for (int i = 0; w[i]; i++) if (w[i][0] == '[' || w[i][0] == '(' || strchr(w[i], ' ') ? strstr(lo, w[i]) != NULL : ctb_word(lo, w[i])) return 1;
    return 0;
}
/* a pergunta e de segredo: o terminal esta com o eco desligado em modo de linha (como faz quem le senha), ou o texto fala de
 * senha, frase secreta, PIN, codigo de verificacao ou token */
static int ctb_is_secret(int m, const char *l) {
#ifndef _WIN32
    struct termios t;
    if (tcgetattr(m, &t) == 0 && !(t.c_lflag & ECHO) && (t.c_lflag & ICANON)) return 1;
#else
    (void)m;
#endif
    char lo[256];
    ctb_lower(l, lo, sizeof lo);
    if (strstr(lo, "password") || strstr(lo, "passphrase") || strstr(lo, "passwd") || strstr(lo, "senha") || strstr(lo, "one-time") || strstr(lo, "two-factor") || strstr(lo, "verification")) return 1;
    if (strstr(lo, "passcode") || strstr(lo, "credential") || strstr(lo, "api key") || strstr(lo, "api-key") || strstr(lo, "apikey") || strstr(lo, "private key") || strstr(lo, "access key") || strstr(lo, "secret key")) return 1;
    static const char *const w[] = { "pin", "otp", "2fa", "mfa", "token", "secret", NULL };
    for (int i = 0; w[i]; i++) if (ctb_word(lo, w[i])) return 1;
    /* "code" so e segredo quando e codigo de verificacao ou de seguranca ("country code", "zip code", "source code" nao) */
    if (ctb_word(lo, "code") && (strstr(lo, "verif") || strstr(lo, "security") || strstr(lo, "auth") || strstr(lo, "sms") || strstr(lo, "confirm") || strstr(lo, "login") || strstr(lo, "enter the code") || strstr(lo, "digit"))) return 1;
    return 0;
}
static double ctb_wait_s(void) {
    const char *e = getenv("KATANA_PROMPT_WAIT");
    int ms = e && atoi(e) > 0 ? atoi(e) : 2000;
    if (ms < 300) ms = 300;
    if (ms > 30000) ms = 30000;
    return ms / 1000.0;
}
/* contexto da pergunta: as ultimas 12 linhas da saida (ate 800 bytes), sem caracteres de controle; o texto da pergunta de
 * muitos programas so faz sentido com a frase anterior */
static void ctb_context(const char *log, char *o, size_t cap) {
    char b[808];
    const long sz = ctb_size(log);
    size_t k = ctb_read(log, sz > 800 ? sz - 800 : 0, b, 800);
    b[k] = 0;
    size_t s0 = 0;
    if (sz > 800) { const char *nl = memchr(b, '\n', k); s0 = nl ? (size_t)(nl + 1 - b) : 0; }
    while (k > s0 && (b[k - 1] == '\n' || b[k - 1] == '\r' || b[k - 1] == ' ' || b[k - 1] == '\t')) k--;
    int lines = 0;
    size_t i = k;
    while (i > s0) { if (b[i - 1] == '\n' && ++lines >= 12) break; i--; }
    while (i < k && (b[i] == '\n' || b[i] == '\r')) i++;
    size_t n = 0;
    for (; i < k && n + 1 < cap; i++) { const unsigned char c = (unsigned char)b[i]; if (c == '\r') continue; o[n++] = c < 0x20 && c != '\n' ? ' ' : (char)c; }
    o[n] = 0;
}
/* dicas calculadas pelo katana (sem modelo): o valor e uma nota curta. Nunca sao digitadas sozinhas. */
typedef struct { char v[480], note[96]; } CtbHint;
#define CTB_HINT_N 6
static int ctb_hint_add(CtbHint *h, int n, const char *v, const char *note) {
    if (n >= CTB_HINT_N || !v || !*v) return n;
    for (int i = 0; i < n; i++) if (!strcmp(h[i].v, v)) return n;
    snprintf(h[n].v, sizeof h[n].v, "%s", v);
    snprintf(h[n].note, sizeof h[n].note, "%s", note);
    return n + 1;
}
static void ctb_human(double b, char *o, size_t cap) {
    if (b >= 1e9) snprintf(o, cap, "%.1f GB", b / 1e9);
    else if (b >= 1e6) snprintf(o, cap, "%.1f MB", b / 1e6);
    else if (b >= 1e3) snprintf(o, cap, "%.0f KB", b / 1e3);
    else snprintf(o, cap, "%.0f bytes", b);
}
/* nomes de arquivo citados no texto (Tool.xip, setup.tar.gz): nome e extensao */
static int ctb_named_files(const char *t, char nm[][128], char ex[][16], int max) {
    int n = 0;
    for (const char *p = t; *p && n < max;) {
        if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '-' || *p == '+' || *p == '.')) { p++; continue; }
        const char *q = p;
        while (*q && (isalnum((unsigned char)*q) || *q == '_' || *q == '-' || *q == '+' || *q == '.')) q++;
        size_t l = (size_t)(q - p);
        while (l && p[l - 1] == '.') l--;
        const char *dot = NULL;
        for (size_t i = 1; i < l; i++) if (p[i] == '.') dot = p + i;
        if (dot && l < 128) {
            const size_t el = (size_t)(p + l - dot - 1);
            int alpha = 0, ok = el >= 1 && el <= 8;
            for (size_t i = 0; ok && i < el; i++) { if (!isalnum((unsigned char)dot[1 + i])) ok = 0; if (isalpha((unsigned char)dot[1 + i])) alpha = 1; }
            if (ok && alpha) {
                snprintf(nm[n], 128, "%.*s", (int)l, p);
                snprintf(ex[n], 16, "%.*s", (int)el, dot + 1);
                int dup = 0;
                for (int i = 0; i < n; i++) if (!strcasecmp(nm[i], nm[n])) dup = 1;
                if (!dup) n++;
            }
        }
        p = q;
    }
    return n;
}
/* candidatos no disco para uma pergunta de caminho: arquivos com o nome ou a extensao citados, na pasta do shell, em
 * ~/Downloads, ~/Desktop e na pasta pessoal (sem descer em subpastas); o nome exato vem antes, depois o mais recente */
static int ctb_path_hints(const char *label, const char *ctx, int wants_dir, CtbHint *h, int n) {
    char nm[6][128], ex[6][16];
    int nn = ctb_named_files(label, nm, ex, 6);
    if (!nn && ctx) {                                        /* a frase anterior a pergunta: so as 3 ultimas linhas */
        const char *c = ctx + strlen(ctx);
        for (int k = 0; c > ctx && k < 4; ) { c--; if (*c == '\n') k++; }
        nn = ctb_named_files(c, nm, ex, 6);
    }
    char dirs[4][4200];
    int nd = 0;
    ctb_start_dir(dirs[nd++], sizeof dirs[0]);
    const char *home = getenv("HOME");
    if (home && *home) {
        snprintf(dirs[nd++], sizeof dirs[0], "%s/Downloads", home);
        snprintf(dirs[nd++], sizeof dirs[0], "%s/Desktop", home);
        snprintf(dirs[nd++], sizeof dirs[0], "%s", home);
    }
    struct { char p[480]; int score; time_t mt; double sz; int dir; } c[16];
    int nc = 0;
    for (int d = 0; d < nd && nn; d++) {
        int dup = 0;
        for (int e = 0; e < d; e++) if (!strcmp(dirs[e], dirs[d])) dup = 1;
        if (dup) continue;
        char rp[4200];
        if (realpath(dirs[d], rp)) snprintf(dirs[d], sizeof dirs[0], "%s", rp);
        for (int e = 0; e < d; e++) if (!strcmp(dirs[e], dirs[d])) dup = 1;
        if (dup) continue;
        DIR *dp = opendir(dirs[d]);
        if (!dp) continue;
        struct dirent *e;
        while ((e = readdir(dp))) {
            if (e->d_name[0] == '.') continue;
            int score = 0;
            const char *dot = strrchr(e->d_name, '.');
            for (int i = 0; i < nn; i++) {
                if (!strcasecmp(e->d_name, nm[i])) score = score > 3 ? score : 3;
                else if (dot && !strcasecmp(dot + 1, ex[i])) score = score > 1 ? score : 1;
            }
            if (!score) continue;
            char fp[4800];
            snprintf(fp, sizeof fp, "%s/%s", dirs[d], e->d_name);
            struct stat st;
            if (stat(fp, &st) != 0 || strlen(fp) >= sizeof c[0].p) continue;
            int at = nc < 16 ? nc++ : -1;
            if (at < 0) continue;
            snprintf(c[at].p, sizeof c[at].p, "%s", fp);
            c[at].score = score; c[at].mt = st.st_mtime; c[at].sz = (double)st.st_size; c[at].dir = S_ISDIR(st.st_mode);
        }
        closedir(dp);
    }
    for (int i = 0; i < nc; i++)                             /* ordem: nome exato, depois o mais recente */
        for (int k = i + 1; k < nc; k++)
            if (c[k].score > c[i].score || (c[k].score == c[i].score && c[k].mt > c[i].mt)) { __typeof__(c[0]) t = c[i]; c[i] = c[k]; c[k] = t; }
    for (int i = 0; i < nc; i++) {
        char hs[32], note[96];
        ctb_human(c[i].sz, hs, sizeof hs);
        if (c[i].dir) snprintf(note, sizeof note, "folder found on disk%s", c[i].score >= 3 ? ", same name" : "");
        else snprintf(note, sizeof note, "file found on disk, %s%s", hs, c[i].score >= 3 ? ", same name" : "");
        n = ctb_hint_add(h, n, c[i].p, note);
    }
    if (!nc && wants_dir) { char d[4200]; ctb_start_dir(d, sizeof d); n = ctb_hint_add(h, n, d, "current folder of the shell"); }
    return n;
}
/* dicas para a pergunta (nunca para segredo): caminho (arquivos citados achados no disco), usuario/login/e-mail (nome do
 * usuario do sistema e git config user.email) e sim/nao (o padrao entre colchetes primeiro) */
static int ctb_hints(const char *label, const char *ctx, CtbHint *h) {
    int n = 0;
    char lo[256];
    ctb_lower(label, lo, sizeof lo);
    const char *yn = strstr(lo, "y/n");
    const char *yesno = strstr(lo, "yes/no");
    if (yn || yesno) {
        const size_t at = (size_t)((yn ? yn : yesno) - lo);
        const char *o = label + at;
        const char *sl = strchr(o, '/');
        const int defy = isupper((unsigned char)o[0]) && sl && islower((unsigned char)sl[1]);
        const int defn = islower((unsigned char)o[0]) && sl && isupper((unsigned char)sl[1]);
        const char *y = yesno ? "yes" : "y", *no = yesno ? "no" : "n";
        if (defn) { n = ctb_hint_add(h, n, no, "default shown in brackets"); n = ctb_hint_add(h, n, y, ""); }
        else { n = ctb_hint_add(h, n, y, defy ? "default shown in brackets" : ""); n = ctb_hint_add(h, n, no, ""); }
        return n;
    }
    char nm[2][128], ex[2][16];
    const int wants_dir = ctb_word(lo, "directory") || ctb_word(lo, "folder") || ctb_word(lo, "dir");
    if (strstr(lo, "path") || ctb_word(lo, "file") || wants_dir || ctb_word(lo, "location") || ctb_named_files(label, nm, ex, 2))
        return ctb_path_hints(label, ctx, wants_dir, h, n);
    const int mail = ctb_word(lo, "email") || ctb_word(lo, "e-mail") || strstr(lo, "mail") != NULL;
    if (mail || ctb_word(lo, "user") || ctb_word(lo, "username") || ctb_word(lo, "login") || ctb_word(lo, "account") || strstr(lo, "user name")) {
        /* o e-mail do git nao e oferecido: e dado pessoal do dono e iria para o texto do modelo; quem precisa dele pergunta ao usuario */
#ifdef _WIN32
        const char *un = getenv("USERNAME");
#else
        const struct passwd *pw = getpwuid(getuid()); const char *un = pw ? pw->pw_name : NULL;
#endif
        if (!mail && un) n = ctb_hint_add(h, n, un, "user name on this computer");
    }
    return n;
}
#define CTB_POLICY "How to answer: (1) if you KNOW the value (the user said it, it is in the files, or a hint above fits), answer with " \
    "SendInput(task_id=\"%d\", text=...); (2) if you do not know it, call SendInput(task_id=\"%d\", ask_user=true, ask=\"<short question>\") " \
    "and the user types it: do not guess and do not run the command again; (3) never type passwords, PINs or codes (katana asks the user for those)."
/* a tarefa parou numa pergunta mostrada ao modelo: guarda o texto e conta se e a MESMA pergunta depois de uma resposta dele */
static void ctb_mark_asked(Job *j, const char *label) {
    if (j->typed && !strcmp(j->asked_label, label)) j->asked_rep++;
    else j->asked_rep = 0;
    j->typed = 0;
    snprintf(j->asked_label, sizeof j->asked_label, "%s", label);
    j->asked = time(NULL); j->asked_sz = ctb_size(j->log);
}
/* texto "[waiting for input ...]" para o modelo: a pergunta, o contexto (ctx = 1; quando a saida mostrada nao o traz), as
 * dicas e a politica de resposta. Devolve os bytes escritos. */
static size_t ctb_waiting(const Job *j, const char *label, int ctx, char *out, size_t cap) {
    if (!cap) return 0;
    size_t o = (size_t)snprintf(out, cap, "[waiting for input: \"%s\", task %d]", label, j->id);
    char c[1000];
    if (ctx && o < cap) { ctb_context(j->log, c, sizeof c); if (c[0]) o += (size_t)snprintf(out + o, cap - o, "\n[prompt context (last lines of the output):\n%s\n]", c); }
    if (j->asked_rep == 1 && o < cap)
        o += (size_t)snprintf(out + o, cap - o, "\n[the same question came back after your answer: the program did not accept it. Do not repeat the same text; if you are not sure, use ask_user=true]");
    if (j->mfd && !ctb_is_secret(j->mfd - 1, label)) {
        CtbHint h[CTB_HINT_N];
        ctb_context(j->log, c, sizeof c);
        const int nh = ctb_hints(label, c, h);
        for (int i = 0; i < nh && o < cap; i++)
            o += (size_t)snprintf(out + o, cap - o, "%s\"%s\"%s%s%s", i ? "; " : "\n[hints found by katana (nothing was typed): ", h[i].v, h[i].note[0] ? " (" : "", h[i].note, h[i].note[0] ? ")" : "");
        if (nh && o < cap) o += (size_t)snprintf(out + o, cap - o, "]");
    } else if (o < cap) o += (size_t)snprintf(out + o, cap - o, "\n[this is a secret question: call SendInput(task_id=\"%d\", ask_user=true) and katana asks the user]", j->id);
    if (o < cap) o += (size_t)snprintf(out + o, cap - o, "\n" CTB_POLICY, j->id, j->id);
    return o < cap ? o : cap - 1;
}
static int g_ctb_ask_seq;
/* o usuario responde a pergunta do terminal (input_ask, agent/sudo.c): masked = segredo. O texto vai direto ao terminal (com o
 * eco desligado durante a escrita, se segredo). Segredo: na saida (e para o modelo) fica so a marca. Pergunta comum: ans recebe
 * o texto (volta ao modelo). Cancelado (ou cancel = 1): Ctrl+C no terminal. 1 = respondido; 0 = cancelado. */
static int ctb_user_answer(int m, const char *log, const char *label, const char *question, int masked, int cancel, char *ans, size_t acap) {
    static char pw[1100];
    char ctx[1000], hj[3000] = "";
    ctb_context(log, ctx, sizeof ctx);
    if (!masked) {                                           /* dicas para o dialogo, separadas por \x1f */
        CtbHint h[CTB_HINT_N];
        const int nh = ctb_hints(label, ctx, h);
        size_t o = 0;
        for (int i = 0; i < nh && o + 2 < sizeof hj; i++) o += (size_t)snprintf(hj + o, sizeof hj - o, "%s%s", i ? "\x1f" : "", h[i].v);
    }
    const int ok = !cancel && input_ask(++g_ctb_ask_seq, masked, label, question, ctx, hj, pw, sizeof pw - 2);
    int err = 0;
    if (ans && acap) ans[0] = 0;
    if (ok) {
#ifndef _WIN32
        struct termios t;
        const int echo = masked && tcgetattr(m, &t) == 0 && (t.c_lflag & ECHO);
        if (echo) { struct termios t2 = t; t2.c_lflag &= ~(tcflag_t)(ECHO | ECHONL); tcsetattr(m, TCSANOW, &t2); }
#endif
        size_t n = strlen(pw);
        if (!masked && ans && acap) snprintf(ans, acap, "%s", pw);
        pw[n++] = '\n';
#ifdef _WIN32
        if (!masked) ctb_note(m, log, pw, n);                /* sem terminal nao ha eco: o texto entra na saida aqui */
#endif
        ctb_write(m, pw, n, &err);
#ifndef _WIN32
        if (echo) { usleep(300000); if (tcgetattr(m, &t) == 0) { t.c_lflag |= ECHO; tcsetattr(m, TCSANOW, &t); } }      /* a linha ja foi lida pelo terminal sem eco */
#endif
        if (masked) ctb_note(m, log, "[secret entered by the user]\n", 29);
    } else {
        ctb_cancel(m);
        const char *c = masked ? "[secret cancelled]\n" : "[input cancelled by the user]\n"; ctb_note(m, log, c, strlen(c));
    }
    memset(pw, 0, sizeof pw);
    return ok;
}
enum { CW_EXIT, CW_PROMPT, CW_TIME, CW_INTR };
/* espera o comando: CW_EXIT quando ele acaba (*st), CW_PROMPT quando para numa pergunta que o modelo pode responder (label
 * recebe o texto), CW_TIME no prazo, CW_INTR no Ctrl+C (so com live). Perguntas de segredo sao respondidas aqui pelo usuario
 * (ate 3; depois cancela) e o tempo que o usuario leva nao conta no prazo. live: a saida nova vai para a interface ao vivo
 * (*seen = bytes ja mostrados). */
static int ctb_watch(pid_t pid, const CtbPty *t, const char *log, double max_s, int live, long *seen, int *st, char *label, size_t lcap) {
    double t0 = cm_now(), still = t0, next = 0;
    const double ws = ctb_wait_s();
    long last = ctb_size(log);
    int nsec = 0;
    char buf[8192];
    label[0] = 0;
    for (;;) {
        if (waitpid(pid, st, WNOHANG) == pid) return CW_EXIT;
        const long sz = ctb_size(log);
        if (live) while (*seen < sz) { const size_t k = ctb_read(log, *seen, buf, sizeof buf - 1); if (!k) break; ui_live(buf, k); if (g_cmd_tap) g_cmd_tap(buf, k); *seen += (long)k; }
        const double now = cm_now();
        if (sz != last) { last = sz; still = now; }
        if (live && g_cmd_int) return CW_INTR;
        if (now - t0 >= max_s) return CW_TIME;
        if (t->mfd > 0 && now - still >= ws && now >= next) {
            next = now + 1.0;
            const int r = ctb_reading(pid, t->slave);
            int nl = 0;
            ctb_last_line(log, label, lcap, &nl);
            if (r == 1 || (r < 0 && !nl && ctb_prompt_like(label))) {
                if (!ctb_is_secret(t->mfd - 1, label)) return CW_PROMPT;
                const double a0 = cm_now();
                ctb_user_answer(t->mfd - 1, log, label, NULL, 1, nsec++ >= 3, NULL, 0);
                t0 += cm_now() - a0;
                last = ctb_size(log); still = cm_now(); next = 0;
            }
            label[0] = 0;
        }
        usleep(20000);
    }
}

/* palavra de comando do ultimo trecho (depois de |, ;, &&, ||), pulando VAR=valor */
static int ctb_exit1_ok(const char *cmd) {
    const char *seg = cmd;
    for (const char *q = cmd; *q; q++) if (*q == '|' || *q == ';' || *q == '&' || *q == '\n') seg = q + 1;
    for (;;) {
        while (*seg == ' ' || *seg == '\t' || *seg == '(' || *seg == '{') seg++;
        const size_t l = strcspn(seg, " \t");
        const char *eq = memchr(seg, '=', l);
        if (eq && eq > seg && l) { seg += l; continue; }
        break;
    }
    char w[32] = "", w2[32] = "";
    const size_t l = strcspn(seg, " \t\n)}");
    snprintf(w, sizeof w, "%.*s", (int)(l < 31 ? l : 31), seg);
    const char *s2 = seg + l; while (*s2 == ' ' || *s2 == '\t') s2++;
    const size_t l2 = strcspn(s2, " \t\n)}");
    snprintf(w2, sizeof w2, "%.*s", (int)(l2 < 31 ? l2 : 31), s2);
    const char *b = strrchr(w, '/');
    const char *name = b ? b + 1 : w;
    static const char *ok[] = { "grep", "rg", "egrep", "fgrep", "find", "diff", "test", "[", NULL };
    for (int i = 0; ok[i]; i++) if (strcmp(name, ok[i]) == 0) return 1;
    return strcmp(name, "git") == 0 && (strcmp(w2, "diff") == 0 || strcmp(w2, "grep") == 0);
}
static int ctb_is_sleep(const char *cmd) {
    while (*cmd == ' ' || *cmd == '\t' || *cmd == '\n') cmd++;
    return strncmp(cmd, "sleep", 5) == 0 && (cmd[5] == 0 || cmd[5] == ' ' || cmd[5] == '\t' || cmd[5] == ';' || cmd[5] == '\n');
}

/* inicia em segundo plano (run_in_background ou Monitor); prazo_s > 0 encerra o grupo depois desse tempo */
static void ctb_background(const char *cmd, int prazo_s, const char *tool, char *out, size_t cap) {
    if (sudo_word(cmd)) { snprintf(out, cap, "error: a background command cannot use sudo (there is no way to ask for the password later); run it in the foreground"); return; }
    for (int i = 0; i < JOB_N; i++) job_poll(&g_jobs[i]);
    int busy = 0;
    for (int i = 0; i < JOB_N; i++) if (g_jobs[i].id && !g_jobs[i].done) busy++;
    if (busy >= JOB_N) { snprintf(out, cap, "error: %d background tasks are already running; stop one with TaskStop(task_id)", JOB_N); return; }
    char dir[4200], log[1300];
    ctb_start_dir(dir, sizeof dir);
    ctb_logpath(log, sizeof log);
    char *script = ctb_script(cmd, dir, NULL, 0);
    if (!script) { snprintf(out, cap, "error: out of memory"); return; }
#ifndef _WIN32
    if (prazo_s > 0) {                                       /* prazo: o proprio shell arma um vigia que encerra o grupo */
        char *s2 = (char *)malloc(strlen(script) + 360);
        if (!s2) { free(script); snprintf(out, cap, "error: out of memory"); return; }
        sprintf(s2, "( i=0; while [ $i -lt %d ] && kill -0 $$ 2>/dev/null; do sleep 1; i=$((i+1)); done; kill -0 $$ 2>/dev/null || exit 0; kill -TERM -$$ 2>/dev/null; sleep 3; kill -0 $$ 2>/dev/null && kill -KILL -$$ 2>/dev/null ) >/dev/null 2>&1 &\n%s", prazo_s, script);      /* o vigia sai assim que o shell acaba: nao fica dormindo nem sinaliza um grupo de processos reaproveitado */
        free(script); script = s2;
    }
#endif
    CtbPty t;
    const pid_t pid = ctb_spawn(script, log, &t, 0);      /* segundo plano nunca usa sudo (recusado acima) */
    free(script);
    if (pid < 0) { snprintf(out, cap, "error: cannot start the command (output file %s)", log); return; }
#ifdef _WIN32
    if (prazo_s > 0) wp_limit(pid, prazo_s);
#endif
    Job *j = ctb_adopt(pid, log, cmd, time(NULL), &t);
    if (!j) { kill(-pid, SIGKILL); waitpid(pid, NULL, 0); ctb_pty_close(&t, 0.5); remove(log); snprintf(out, cap, "error: %d background tasks are already running; stop one with TaskStop(task_id)", JOB_N); return; }
    cmdlog_add(cmd, 0, "(started in the background)");
    const char *ask = j->mfd ? " If it stops at a question you get [waiting for input ...] in a later result: answer with SendInput if you know the value, or SendInput(ask_user=true) so the user types it (passwords and codes are always asked from the user)." : "";
    if (prazo_s > 0) snprintf(out, cap, "%s started with ID: %d (stops after %d s). Output is being written to: %s\nRead it with the Read tool; stop it early with TaskStop(task_id=\"%d\").%s", tool, j->id, prazo_s, log, j->id, ask);
    else snprintf(out, cap, "Command running in background with ID: %d. Output is being written to: %s\nRead it with the Read tool; stop it with TaskStop(task_id=\"%d\").%s", j->id, log, j->id, ask);
}

static void ct_bash_run(const char *cmd, long long tmo_ms, char *out, size_t cap) {
    char dir[4200], log[1300], cwdf[1320];
    ctb_start_dir(dir, sizeof dir);
    ctb_logpath(log, sizeof log);
    snprintf(cwdf, sizeof cwdf, "%s.cwd", log);
    remove(cwdf);
    const int sudo = sudo_word(cmd) && sudo_prepare(cmd, 0);      /* modal/pergunta de senha, como no Bash */
    char *script = ctb_script(cmd, dir, cwdf, sudo);
    if (!script) { snprintf(out, cap, "error: out of memory"); return; }
    cmd_term_hook();
    CtbPty t;
    const pid_t pid = ctb_spawn(script, log, &t, sudo);
    free(script);
    if (pid < 0) { snprintf(out, cap, "error: cannot start the command (output file %s)", log); return; }
    const time_t t0w = time(NULL);
    g_fg_pid = pid;
    CmdInt old;
    cmd_int_on(&old);
    g_ui_live = 1; g_live_total = 0;
    int st = 0;
    long seen = 0;
    char label[240];
    const int why = ctb_watch(pid, &t, log, (double)tmo_ms / 1000.0, 1, &seen, &st, label, sizeof label);
    int exited = why == CW_EXIT, timedout = why == CW_TIME, intr = why == CW_INTR;
    int slotfull = 0;                                        /* parou numa pergunta mas nao ha vaga em segundo plano: nao foi tempo esgotado */
    if (exited) {                                            /* o copiador grava o resto; a interface ve o fim */
        ctb_pty_close(&t, 1.0);
        char buf[8192];
        const long sz = ctb_size(log);
        while (seen < sz) { const size_t k = ctb_read(log, seen, buf, sizeof buf - 1); if (!k) break; ui_live(buf, k); if (g_cmd_tap) g_cmd_tap(buf, k); seen += (long)k; }
    }
    g_ui_live = 0;
    g_fg_pid = 0;
    cmd_int_off(&old);
    char secs[32];
    snprintf(secs, sizeof secs, "%g", (double)tmo_ms / 1000.0);

    if (why == CW_PROMPT || (timedout && !ctb_is_sleep(cmd))) {      /* pergunta ou timeout: passa para segundo plano em vez de matar */
        Job *j = ctb_adopt(pid, log, cmd, t0w, &t);
        if (j) {
            remove(cwdf);
            size_t pv = cap > 900 ? cap - 700 : 200; if (pv > 2000) pv = 2000;
            char *tl = (char *)malloc(pv + 1);
            const size_t n = tl ? job_tail(j, tl, pv) : 0;
            if (why == CW_PROMPT) {
                ctb_mark_asked(j, label);
                size_t o = (size_t)snprintf(out, cap, "%s\n", n ? tl : "(no output yet)");
                if (o < cap) o += ctb_waiting(j, label, n == 0, out + o, cap - o);
                if (o < cap) snprintf(out + o, cap - o, "\nThe command is still running as background task %d (output file: %s); stop it with TaskStop(task_id=\"%d\").", j->id, log, j->id);
                cmdlog_add(cmd, -1, "(waiting for input)");
            } else {
                snprintf(out, cap, "Command did not complete within its %ss timeout and was moved to the background with ID: %d. Output is being written to: %s\nRead it with the Read tool; stop it with TaskStop(task_id=\"%d\").\nOutput so far:\n%s",
                         secs, j->id, log, j->id, n ? tl : "(none yet)");
                cmdlog_add(cmd, -1, "(moved to the background at the timeout)");
            }
            free(tl);
            return;
        }
        if (why == CW_PROMPT) { timedout = 1; slotfull = 1; }  /* tabela cheia: nao ha como esperar a resposta */
    }
    if (!exited) {                                           /* sleep, Ctrl+C ou tabela cheia: encerra o grupo */
        kill(-pid, SIGTERM);
        for (int i = 0; i < 10 && !exited; i++) { usleep(30000); if (waitpid(pid, &st, WNOHANG) == pid) exited = 1; }
        kill(-pid, SIGKILL);
        if (!exited) waitpid(pid, &st, 0);
        ctb_pty_close(&t, 0.5);
    }
    int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    if (timedout) rc = 124;

    /* pasta final do shell */
    char note[4400] = "";
    {
        char nd[4200] = "";
        size_t k = ctb_read(cwdf, 0, nd, sizeof nd - 1);
        while (k && (nd[k - 1] == '\n' || nd[k - 1] == '\r')) nd[--k] = 0;
        remove(cwdf);
        if (k && fs_is_abs(nd)) {
            char pj[4200]; ctb_project(pj, sizeof pj);
            if (ctb_allowed(nd)) snprintf(g_ctb_cwd, sizeof g_ctb_cwd, "%s", strcmp(nd, pj) == 0 ? "" : nd);
            else { g_ctb_cwd[0] = 0; snprintf(note, sizeof note, "\nShell cwd was reset to %s", pj); }
        }
    }

    /* limites: sucesso ate 30000, falha ate 10000, sempre dentro de cap */
    const int fail = (rc != 0 && !(rc == 1 && ctb_exit1_ok(cmd))) || timedout || intr;
    const size_t reserve = 1200 + strlen(note) + strlen(log);
    const size_t room = cap > reserve + 400 ? cap - reserve : 400;
    size_t lim = fail ? 10000 : 30000;
    if (lim > room) lim = room;
    const long sz = ctb_size(log);
    char *body = (char *)malloc(lim + 64);
    if (!body) { snprintf(out, cap, "error: out of memory"); return; }
    int keep = 0;
    size_t o = 0;
    if ((size_t)sz <= lim) {
        size_t n = ctb_read(log, 0, body, (size_t)sz);
        while (n && (body[n - 1] == '\n' || body[n - 1] == '\r')) body[--n] = 0;
        o += (size_t)snprintf(out + o, cap - o, "%s", n ? body : "(no output)");
    } else if (!fail) {                                      /* sucesso grande: caminho do arquivo + inicio */
        keep = 1;
        size_t pv = lim < 2000 ? lim : 2000;
        size_t n = ctb_read(log, 0, body, pv);
        n = ctb_utf8(body, n); body[n] = 0;
        o += (size_t)snprintf(out + o, cap - o, "Output too large (%ld bytes). Full output saved to: %s\nPreview (first %zu bytes):\n%s\n...", sz, log, n, body);
    } else {                                                 /* falha grande: inicio e fim */
        keep = 1;
        const size_t half = lim / 2;
        size_t n = ctb_read(log, 0, body, half);
        n = ctb_utf8(body, n); body[n] = 0;
        /* o meio omitido, por sentido (servico de embeddings): ate 2 janelas do meio, as mais proximas do que o modelo procura, entre o
         * inicio e o fim; o fim encolhe o que for preciso para o total nao crescer. Sem modelo, sem pedido ou saida acima de 1 MB: como antes. */
        char sem[2600]; size_t semn = 0, semc = 0;
#ifndef _WIN32
        if (sz <= (long)HT_ALL_MAX && sz > (long)(2 * half) + 600 && es_available() && *intent_get()) {
            char *all = (char *)malloc((size_t)sz + 1);
            if (all) { const size_t an = ctb_read(log, 0, all, (size_t)sz); if (an == (size_t)sz) semn = ht_sem_mid(all + half, (size_t)sz - 2 * half, sem, sizeof sem, &semc); free(all); }
        }
#endif
        size_t tailn = half;
        if (semn && half > semn + 400) tailn = half - semn; else semn = 0;
        o += (size_t)snprintf(out + o, cap - o, "%s\n[... %ld bytes omitted; full output saved to: %s ...]\n", body, sz - (long)half - (long)tailn - (long)(semn ? semc : 0), log);
        if (semn && o + semn + 80 < cap) { memcpy(out + o, sem, semn); o += semn; o += (size_t)snprintf(out + o, cap - o, "[... end of the selected parts; the end of the output follows ...]\n"); }
        n = ctb_read(log, sz - (long)tailn, body, tailn);
        size_t s = 0; while (s < n && ((unsigned char)body[s] & 0xC0) == 0x80) s++;
        while (n && (body[n - 1] == '\n' || body[n - 1] == '\r')) body[--n] = 0;
        if (o < cap) o += (size_t)snprintf(out + o, cap - o, "%s", body + s);
    }
    if (o >= cap) o = cap - 1;
    if (slotfull) o += (size_t)snprintf(out + o, cap - o, "\nThe command stopped at a question and was killed: all background slots are busy. Stop a task with TaskStop, then run it again");
    else if (timedout) o += (size_t)snprintf(out + o, cap - o, "\nCommand timed out after %ss and was killed (%s)", secs, ctb_is_sleep(cmd) ? "commands starting with sleep are not moved to the background" : "all background slots are busy, so it could not be moved there; send a larger timeout or stop a task with TaskStop");
    if (intr && o < cap) o += (size_t)snprintf(out + o, cap - o, "\n[interrupted by the user]");
    if (rc != 0 && o < cap) o += (size_t)snprintf(out + o, cap - o, "\nExit code %d", rc);
    if (o < cap) o += (size_t)snprintf(out + o, cap - o, "%s", note);
    /* dica (diagnose.c) e anel de comandos usam o fim da saida */
    {
        size_t n = ctb_read(log, sz > 4000 ? sz - 4000 : 0, body, lim < 4000 ? lim : 4000);
        body[n] = 0;
        char hd[4200]; ctb_start_dir(hd, sizeof hd);          /* pasta onde o shell terminou: .venv, package.json, caminhos */
        g_diag_dir = hd;
        if ((fail || rc == 0) && o < cap) cmd_hint(fail ? rc : 0, timedout, body, cmd, out + o, cap - o);
        g_diag_dir = NULL;
        cmdlog_add(cmd, rc, body);
    }
    free(body);
    if (!keep) remove(log);
}

static const char CT_BASH_DESC[] =
#ifdef _WIN32
    "This computer runs Windows and commands run in the bash of Git for Windows: use bash syntax, forward slashes (C:/dir/file) and "
    "double slashes for the options of Windows programs (cmd //c dir). "
#endif
    "Run a shell command (bash) and return its output (stdout and stderr together). Each call starts a new shell: "
    "environment variables do not persist, but the working directory does (a `cd` carries over to the next call while it "
    "stays inside the project; otherwise it is reset). Commands run in a terminal. If a command stops at a question (a "
    "username, a path, yes/no), you get [waiting for input: \"<prompt>\", task <id>] with the lines before it and [hints] "
    "katana found (files on disk, the user name, the default answer), and the command keeps running. Answer with "
    "SendInput(task_id, text) only if you KNOW the value (the user said it, it is in the files or in [hints]); otherwise "
    "call SendInput(task_id, ask_user=true, ask=...) and the user types it: never guess, never run the command again. "
    "Passwords, passphrases, PINs and verification codes are asked from the user directly; you only see [secret entered "
    "by the user]: never type a secret yourself. Common user program folders (~/.local/bin, "
    "~/.cargo/bin, ~/go/bin and similar) are already in PATH. "
    "timeout is in milliseconds (default 120000, max 600000); a command still running at the timeout is moved to the "
    "background and you get its task ID and output file. Use run_in_background for servers and long jobs; read the output "
    "file with Read and stop it with TaskStop. Large output is saved to a file and you get its path and a preview. "
    "Prefer Read, Edit, Find and Grep over cat, sed, find and grep for files. The `command` argument itself has a token "
    "limit; a huge comma-enumerated list (e.g. every port one by one for nmap) can pass it and get cut, so NOTHING runs. "
    "Use the tool's own range/batch syntax instead of enumerating (e.g. nmap -p 1-65535, not -p 1,2,3,...); sending the "
    "identical oversized command again will just get cut again.";
static const char CT_BASH_PROPS[] =
    "\"command\": {\"type\": \"string\", \"description\": \"The command to execute\"}, "
    "\"timeout\": {\"type\": \"number\", \"description\": \"Optional timeout in milliseconds (max 600000)\"}, "
    "\"description\": {\"type\": \"string\", \"description\": \"Clear, concise description of what this command does, in 5-10 words\"}, "
    "\"run_in_background\": {\"type\": \"boolean\", \"description\": \"Set to true to run this command in the background; read its output file later with Read\"}";
static const char CT_BASH_REQ[] = "\"command\"";
static void index_tree_changed(void);                       /* src/coder/indexctl.c */
static int index_bash_may_change(const char *cmd);
/* F6 do teste de stress: so visibilidade, nunca bloqueio nem pergunta (a regra do dono continua sendo rodar
 * sem confirmar). Deteccao simples por palavras, na ordem (gerenciador seguido do verbo de instalar a poucas
 * palavras de distancia, no mesmo comando): falso positivo/negativo tanto faz, e so um aviso no terminal/log. */
static int ctb_is_pkg_install(const char *cmd) {
    static const char *const mgr[] = { "apt", "apt-get", "dpkg", "pip", "pip3", "pipx", "npm", "yarn", "pnpm",
                                        "cargo", "gem", "go", "brew", "snap", "dnf", "yum", "pacman", "apk", NULL };
    static const char *const verb[] = { "install", "add", "-S", "-i", "--install", NULL };
    char buf[2048];
    snprintf(buf, sizeof buf, "%s", cmd);
    char *w[160]; int n = 0;
    for (char *t = strtok(buf, " \t\r\n"); t && n < 160; t = strtok(NULL, " \t\r\n")) w[n++] = t;
    for (int i = 0; i < n; i++) {
        int ism = 0;
        for (int k = 0; mgr[k]; k++) if (!strcmp(w[i], mgr[k])) { ism = 1; break; }
        if (!ism) continue;
        for (int j = i + 1; j < n && j <= i + 5; j++) {
            if (!strcmp(w[j], ";") || !strcmp(w[j], "&&") || !strcmp(w[j], "|")) break;
            for (int k = 0; verb[k]; k++) if (!strcmp(w[j], verb[k])) return 1;
        }
    }
    return 0;
}
static void ctb_pkg_note(const char *cmd) {
    if (!ctb_is_pkg_install(cmd)) return;
    const size_t n = strlen(cmd);
    fprintf(stderr, "\n[instalando pacote: %.150s%s]\n", cmd, n > 150 ? " ..." : "");
}

/* ---------- lixeira do Bash (F4 do teste de stress) ----------
 * O dono decidiu que o agente apaga sem perguntar (CLAUDE.md: "sem perguntas desnecessarias"; agent_act). Isto
 * nao muda essa regra: so troca a delecao de verdade por uma mudanca de nome para ~/.katana/trash/<hora>/ quando o
 * Bash reconhece um `rm` simples. Cobertura real, por decisao de engenharia (documentada tambem em
 * docs/optimization-roadmap.md secao 10.6): so o caso comum, um `rm` sozinho como o comando inteiro do Bash.
 * Qualquer coisa fora dele (encadeamento com `;`/`&&`/`&`, pipe, substituicao de comando, redirecionamento,
 * subshell, variavel, chave, glob, flag desconhecida, -i, alvo que nao existe sem -f, alvo fora da pasta de
 * trabalho/raizes liberadas) faz o comando rodar do jeito de sempre, SEM rede de seguranca (apaga de verdade):
 * nao ha meio-termo, o comando inteiro ou usa a lixeira ou roda como sempre. `find -delete`, `xargs rm`, um
 * script que chama `rm` por dentro, `rm a; rm b` etc. tambem rodam do jeito de sempre: so a chamada direta de
 * `rm` como o UNICO comando do Bash passa por aqui. */
#define CTB_TRASH_DAYS 7.0
static int g_trash_tried;                     /* ja tentou ler ~/.katana/trash nesta chamada? (limpeza uma vez por processo) */
static int g_trash_seq;                       /* contador das pastas da lixeira; ctb_trash_seq_reset zera por conversa no gerador do curriculo, senao o numero
                                                  depende de quantos rm vieram antes nesta execucao e diverge ao conferir so um subconjunto (train.jsonl) */
static void ctb_trash_seq_reset(void) { g_trash_seq = 0; }
static void trash_dir_path(char *out, size_t cap) {
    char h[1024]; agent_home(h, sizeof h);
    snprintf(out, cap, "%s/.katana/trash", h);
}
/* apaga pasta (ou arquivo) inteiro recursivamente; so opendir/readdir/stat, como o resto do codigo (sem nftw: evita
 * depender de _GNU_SOURCE/_XOPEN_SOURCE so para FTW_* numa unidade de compilacao unica com tudo incluido) */
static void trash_rm_tree(const char *p) {
    struct stat st;
    if (lstat(p, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) { remove(p); return; }
    DIR *d = opendir(p);
    if (d) {
        for (struct dirent *e; (e = readdir(d)); ) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char c[4300]; snprintf(c, sizeof c, "%s/%s", p, e->d_name);
            trash_rm_tree(c);
        }
        closedir(d);
    }
    rmdir(p);
}
/* apaga de verdade (sem passar pela lixeira) o que esta na lixeira ha mais de CTB_TRASH_DAYS; uma vez por processo */
static void trash_cleanup(void) {
    if (g_trash_tried) return;
    g_trash_tried = 1;
    char dir[1200]; trash_dir_path(dir, sizeof dir);
    DIR *d = opendir(dir);
    if (!d) return;
    const time_t now = time(NULL);
    for (struct dirent *e; (e = readdir(d)); ) {
        if (e->d_name[0] == '.') continue;
        char p[1500]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(p, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        if ((double)(now - st.st_mtime) > CTB_TRASH_DAYS * 86400.0) trash_rm_tree(p);
    }
    closedir(d);
}
static int trash_copy_file(const char *src, const char *dst) {
    FILE *f = fopen(src, "rb");
    if (!f) return 0;
    FILE *g = fopen(dst, "wb");
    if (!g) { fclose(f); return 0; }
    char buf[65536]; size_t n; int ok = 1;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) if (fwrite(buf, 1, n, g) != n) { ok = 0; break; }
    fclose(f);
    if (fclose(g) != 0) ok = 0;
    if (!ok) remove(dst);
    return ok;
}
/* copia recursivamente (arquivos, pastas e links simbolicos; dispositivo/fifo/socket nao sao copiados, ok=0
 * conservador) de src para dst, que ainda nao existe */
static int trash_copy_tree(const char *src, const char *dst) {
    struct stat st;
    if (lstat(src, &st) != 0) return 0;
    if (S_ISLNK(st.st_mode)) {
        char tgt[4300];
        const ssize_t l = readlink(src, tgt, sizeof tgt - 1);
        if (l < 0) return 0;
        tgt[l] = 0;
        return symlink(tgt, dst) == 0;
    }
    if (S_ISDIR(st.st_mode)) {
        if (mkdir(dst, (st.st_mode & 0777) | 0700) != 0 && errno != EEXIST) return 0;
        DIR *d = opendir(src);
        if (!d) return 0;
        int ok = 1;
        for (struct dirent *e; ok && (e = readdir(d)); ) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char cs[4300], cd[4300];
            snprintf(cs, sizeof cs, "%s/%s", src, e->d_name);
            snprintf(cd, sizeof cd, "%s/%s", dst, e->d_name);
            if (!trash_copy_tree(cs, cd)) ok = 0;
        }
        closedir(d);
        return ok;
    }
    if (S_ISREG(st.st_mode)) return trash_copy_file(src, dst);
    return 0;             /* dispositivo, fifo, socket: nao copiado (conservador) */
}
/* move src (existe) para dst (nao existe ainda) dentro da pasta de lixeira; tenta rename (rapido, mesmo disco) e
 * cai para copia + remocao da origem quando os dois ficam em discos diferentes (EXDEV: comum aqui, a lixeira em
 * $HOME e a pasta de trabalho costuma ser outro disco) */
static int trash_move(const char *src, const char *dst, int is_dir) {
    if (rename(src, dst) == 0) return 1;
    if (errno != EXDEV) return 0;
    if (is_dir) {
        if (!trash_copy_tree(src, dst)) return 0;    /* copia incompleta: a origem fica como estava, nada e apagado */
        trash_rm_tree(src);
        return 1;
    }
    if (!trash_copy_file(src, dst)) { remove(dst); return 0; }
    return unlink(src) == 0;
}
/* qualquer destes caracteres em qualquer lugar do comando (mesmo entre aspas: conservador de proposito) faz
 * ctb_trash_rm desistir e deixar o comando rodar do jeito de sempre, sem rede de seguranca */
static int ctb_rm_risky(const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if (strchr("`$(){}|&;<>*?[~\n", *p)) return 1;
    return 0;
}
/* separa por espaco respeitando aspas simples/duplas (sem aspas aninhadas, sem escape: o pre-filtro acima ja
 * rejeitou backslash antes de quebra de linha, mas um "\\" solto dentro de uma palavra so passa sem processar) */
static int ctb_rm_words(const char *s, char w[][280], int max) {
    int n = 0; size_t o = 0; int q = 0;
    w[0][0] = 0;
    for (const char *p = s; ; p++) {
        const char c = *p;
        if (q) { if (c == (char)q) { q = 0; continue; } if (!c) return -1; if (o < 279) w[n][o++] = c; continue; }
        if (c == '\'' || c == '"') { q = c; continue; }
        if (c == 0 || c == ' ' || c == '\t') {
            if (o) { w[n][o] = 0; n++; if (n >= max) return -1; o = 0; w[n][0] = 0; }
            if (!c) break;
            continue;
        }
        if (o < 279) w[n][o++] = c;
    }
    return n;
}
/* um `rm` simples, SO ele como o comando inteiro (so este verbo, flags conhecidas, sem pipe/substituicao/
 * variavel/glob/chave/segundo plano/encadeamento com outro comando): move os alvos existentes para a lixeira em
 * vez de apagar. 0 = nao e este caso (ct_bash roda o comando como sempre, sem rede de seguranca); 1 = tratado
 * aqui, out tem o resultado (nunca roda o shell de verdade neste caso). "rm a; rm b", "cmd1 && rm a" etc. caem no
 * filtro de risco acima (";" e "&" estao nele) e tambem rodam do jeito de sempre: dividir um comando em partes
 * respeitando aspas sem misturar com o fim de uma palavra citada e mais risco do que o ganho vale aqui. */
static int ctb_trash_rm(const char *cmd, const char *dir, char *out, size_t cap) {
    if (ctb_rm_risky(cmd)) return 0;
#ifdef _WIN32
    if (strchr(cmd, '\\')) return 0;                         /* escape do shell ou caminho com barra invertida */
#endif
    char w[80][280]; const int nw = ctb_rm_words(cmd, w, 80);
    if (nw <= 0 || strcmp(w[0], "rm") != 0) return 0;
    trash_cleanup();          /* qualquer rm reconhecido aqui aproveita para limpar o que passou dos 7 dias */
    char targets[64][4300]; int nt = 0;
    int force = 0, seen_dd = 0, rec = 0;
    for (int i = 1; i < nw; i++) {
        const char *a = w[i];
        if (!seen_dd && !strcmp(a, "--")) { seen_dd = 1; continue; }
        if (!seen_dd && a[0] == '-' && a[1]) {
            if (!strcmp(a, "--force")) { force = 1; continue; }
            if (!strcmp(a, "--recursive")) { rec = 1; continue; }
            if (!strcmp(a, "--verbose")) continue;
            if (a[1] == '-') return 0;                       /* outra flag longa: nao reconhecida, desiste */
            int ok = 1;
            for (const char *c = a + 1; *c; c++) { if (*c == 'f') force = 1; else if (*c == 'r' || *c == 'R') rec = 1; else if (*c != 'v') { ok = 0; break; } }
            if (!ok) return 0;                                 /* -i e qualquer outra letra: desiste (deixa o rm de verdade perguntar/recusar) */
            continue;
        }
        if (nt >= 64) return 0;
        { const size_t al = strlen(a);      /* "." e ".." (e x/. , x/..): o rm de verdade recusa; nao finge que apagou a pasta de trabalho */
          if (!strcmp(a, ".") || !strcmp(a, "..") || (al >= 2 && !strcmp(a + al - 2, "/.")) || (al >= 3 && !strcmp(a + al - 3, "/.."))) return 0; }
        char abs[4300];
#ifdef _WIN32
        if (a[0] == '/') return 0;                           /* /c/pasta: so o bash resolve */
#endif
        if (fs_is_abs(a)) snprintf(abs, sizeof abs, "%s", a);
        else snprintf(abs, sizeof abs, "%s/%s", dir, a);
        path_norm(abs);
        if (!ctb_allowed(abs)) return 0;                       /* fora da pasta de trabalho/raizes liberadas: desiste, roda como sempre */
        struct stat st;
        if (stat(abs, &st) != 0) { if (force) continue; return 0; }    /* sem -f e nao existe: desiste (o rm de verdade da o erro de sempre) */
        if (S_ISDIR(st.st_mode) && !rec) return 0;         /* pasta sem -r: o rm de verdade da "Is a directory"; o resultado tem de ser o mesmo */
        snprintf(targets[nt++], sizeof targets[0], "%s", abs);
    }
    if (!nt) return 0;      /* sem operando ou so -f com alvos inexistentes: o rm de verdade responde (erro "missing operand" ou nada) */
    char tdir[1300], stamp[64];
    { struct tm tmv; const time_t now = time(NULL); localtime_r(&now, &tmv); strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmv); }
    char base[1200]; trash_dir_path(base, sizeof base);
    { char bf[1300]; snprintf(bf, sizeof bf, "%s/x", base); mkdir_parents(bf); }
    for (int tries = 0; tries < 1000; tries++) {
        snprintf(tdir, sizeof tdir, "%s/%s-%ld-%d", base, stamp, (long)getpid(), ++g_trash_seq);
        if (mkdir(tdir, 0700) == 0) break;
        if (errno != EEXIST) { snprintf(out, cap, "error: cannot create the trash folder %s (%s)", tdir, strerror(errno)); return 1; }
    }
    size_t o = 0; int moved = 0, failed = 0;
    for (int i = 0; i < nt; i++) {
        struct stat st; stat(targets[i], &st);
        const char *bn = strrchr(targets[i], '/'); bn = bn ? bn + 1 : targets[i];
        char dst[1600]; snprintf(dst, sizeof dst, "%.1300s/%.280s", tdir, bn);
        for (int k = 2; access(dst, F_OK) == 0 && k < 1000; k++) snprintf(dst, sizeof dst, "%.1300s/%.280s-%d", tdir, bn, k);
        if (trash_move(targets[i], dst, S_ISDIR(st.st_mode))) { moved++; if (o + 200 < cap) o += (size_t)snprintf(out + o, cap - o, "%s%s -> %s", o ? "\n" : "", targets[i], dst); }
        else { failed++; if (o + 200 < cap) o += (size_t)snprintf(out + o, cap - o, "%s%s: could not move to trash (%s); left in place", o ? "\n" : "", targets[i], strerror(errno)); }
    }
    if (o < cap) o += (size_t)snprintf(out + o, cap - o, "\n%d moved to %s (kept there %g days, then removed for good; nothing asked, nothing deleted for real)%s",
                                        moved, tdir, CTB_TRASH_DAYS, failed ? ", some failed (see above)" : "");
    return 1;
}
static void ct_bash(const char *js, const char *end, char *out, size_t cap) {
    char *cmd = ct_str(js, end, "command");
    if (!cmd || !cmd[strspn(cmd, " \t\r\n")]) { free(cmd); snprintf(out, cap, "error: missing command (the shell command to run)"); return; }
    long long tmo = ct_int(js, end, "timeout", -1);
    if (tmo <= 0) { const char *e = getenv("KATANA_CMD_TIMEOUT"); tmo = e && *e && atoi(e) > 0 ? (long long)atoi(e) * 1000 : 120000; }
    if (tmo > 600000) tmo = 600000;
    char *desc = ct_str(js, end, "description");
    char what[300];
    if (desc && *desc) snprintf(what, sizeof what, "executar o comando (%.200s)", desc);
    else snprintf(what, sizeof what, "executar o comando");
    free(desc);
    if (!agent_act(what, cmd)) { free(cmd); snprintf(out, cap, "error: the user denied this action"); return; }
    {
        char bdir[4200]; ctb_start_dir(bdir, sizeof bdir);
        if (ctb_trash_rm(cmd, bdir, out, cap)) { if (index_bash_may_change(cmd)) index_tree_changed(); free(cmd); return; }
    }
#ifdef _WIN32
    if (ctb_nosh()) { snprintf(out, cap, "%s", ctb_nosh()); free(cmd); return; }
#endif
    ctb_pkg_note(cmd);
    if (ct_bool(js, end, "run_in_background")) ctb_background(cmd, 0, "Command", out, cap);
    else ct_bash_run(cmd, tmo, out, cap);
    ctb_rw_prepend(out, cap);
#ifdef _WIN32
    wp_crlf(out);
#endif
    if (index_bash_may_change(cmd)) index_tree_changed();      /* o indice do coder revalida a arvore na proxima consulta (comandos de leitura simples nao contam) */
    free(cmd);
}

static const char CT_TASKSTOP_DESC[] =
    "Stop a background task started by Bash (run_in_background, or moved to the background at its timeout) or by Monitor. "
    "The whole process group is terminated. Its output file stays readable with Read.";
static const char CT_TASKSTOP_PROPS[] = "\"task_id\": {\"type\": \"string\", \"description\": \"The ID of the background task to stop\"}";
/* task_id: o numero da tarefa ("3", "task 3", "#3", "ID: 3"). Texto com outra coisa (o comando, um e-mail com digitos) da 0: a sessao de
   25/11 passou o comando inteiro e o primeiro numero achado nele (parte de um e-mail) virou "there is no task 1983" */
static int ctb_task_id(const char *id) {
    if (!id) return 0;
    const char *d = id;
    while (*d == ' ' || *d == '#') d++;
    if (!strncmp(d, "task", 4) || !strncmp(d, "Task", 4)) d += 4;
    if (!strncmp(d, "ID", 2) || !strncmp(d, "id", 2)) d += 2;
    while (*d == ' ' || *d == ':' || *d == '#') d++;
    if (!isdigit((unsigned char)*d)) return 0;
    const int n = atoi(d);
    while (isdigit((unsigned char)*d)) d++;
    while (*d == ' ') d++;
    return *d ? 0 : n;
}
static const char CT_TASKSTOP_REQ[] = "\"task_id\"";
static void ct_taskstop(const char *js, const char *end, char *out, size_t cap) {
    char *id = ct_str(js, end, "task_id");
    const int n = ctb_task_id(id), none = !id || !*id;
    free(id);
    for (int i = 0; i < JOB_N; i++) job_poll(&g_jobs[i]);
    Job *j = NULL;
    for (int i = 0; i < JOB_N; i++) if (n && g_jobs[i].id == n) j = &g_jobs[i];
    if (!j) {
        size_t o = (size_t)snprintf(out, cap, none ? "error: missing task_id." : n ? "error: there is no task %d." : "error: task_id must be the NUMBER of the task (the ID in the result that started it), not the command.", n);
        int k = 0;
        for (int i = 0; i < JOB_N && o + 300 < cap; i++) if (g_jobs[i].id && !g_jobs[i].done) o += (size_t)snprintf(out + o, cap - o, "%s %d (%s)", k++ ? "," : " Running tasks:", g_jobs[i].id, g_jobs[i].cmd);
        if (!k && o < cap) snprintf(out + o, cap - o, " No background task is running.");
        return;
    }
    if (j->done) { snprintf(out, cap, "error: task %d is not running (it exited with code %d). Its output is in %s", j->id, j->rc, j->log); return; }
    job_kill(j);
    snprintf(out, cap, "Successfully stopped task: %d (%s). Output file: %s", j->id, j->cmd, j->log);
}

static const char CT_MONITOR_DESC[] =
    "Start a long-running command in the background to watch its output (logs, a test watcher, a server). It stops by itself "
    "after timeout_ms (default 300000, max 1800000). Returns a task ID and the output file: read new lines with Read on that "
    "file, stop it early with TaskStop. Use grep --line-buffered in pipes so lines are not held back.";
static const char CT_MONITOR_PROPS[] =
    "\"command\": {\"type\": \"string\", \"description\": \"The command whose output lines you want to watch\"}, "
    "\"description\": {\"type\": \"string\", \"description\": \"Short description of what is being watched\"}, "
    "\"timeout_ms\": {\"type\": \"number\", \"description\": \"Stop after this many milliseconds (default 300000, max 1800000)\"}";
static const char CT_MONITOR_REQ[] = "\"command\", \"description\"";
static void ct_monitor(const char *js, const char *end, char *out, size_t cap) {
    char *cmd = ct_str(js, end, "command");
    if (!cmd || !cmd[strspn(cmd, " \t\r\n")]) { free(cmd); snprintf(out, cap, "error: missing command (the command whose output to watch)"); return; }
    long long ms = ct_int(js, end, "timeout_ms", 300000);
    if (ms <= 0) ms = 300000;
    if (ms > 1800000) ms = 1800000;
    char *desc = ct_str(js, end, "description");
    char what[300];
    snprintf(what, sizeof what, "monitorar o comando%s%.200s%s", desc && *desc ? " (" : "", desc ? desc : "", desc && *desc ? ")" : "");
    free(desc);
    if (!agent_act(what, cmd)) { free(cmd); snprintf(out, cap, "error: the user denied this action"); return; }
#ifdef _WIN32
    if (ctb_nosh()) { snprintf(out, cap, "%s", ctb_nosh()); free(cmd); return; }
#endif
    ctb_pkg_note(cmd);
    ctb_background(cmd, (int)((ms + 999) / 1000), "Monitor", out, cap);
    ctb_rw_prepend(out, cap);
    free(cmd);
}

/* SendInput: escreve no terminal de uma tarefa deste agente e devolve a saida nova. O texto nao aparece no resultado, no log de
 * comandos nem nos marcadores (job_redact, agent/jobs.c). Tres niveis de resposta a uma pergunta do terminal: (1) o katana
 * mostra dicas (ctb_hints) no "[waiting for input ...]"; (2) o modelo responde com text quando sabe o valor; (3) o usuario
 * responde (ctb_user_answer): quando o modelo pede (ask_user=true), quando a pergunta e de segredo (o texto do modelo e
 * descartado) ou quando a MESMA pergunta volta pela segunda vez depois de respostas do modelo. Depois de escrever, espera
 * como o Bash: ate a tarefa acabar, parar noutra pergunta ou 20 s. */
#define CT_SENDINPUT_MAX 4096
static const char CT_SENDINPUT_DESC[] =
    "Type text into a running task (a Bash command that stopped at a question, or one started with run_in_background or "
    "Monitor), as if typed at its prompt: a username, a path, a yes/no answer, a menu choice. A newline is added unless "
    "newline is false; eof=true sends end of input (Ctrl+D) after the text. Returns the new output: it waits until the task "
    "ends, stops at its next question ([waiting for input: ...]) or 20 s pass. Answer only when you KNOW the value (the "
    "user said it, it is in the files, or it is in the [hints] katana found); when you do not know it, set ask_user=true "
    "(with ask, a short question) instead of guessing: the user types the answer and you get [user answered: \"...\"]. "
    "Never type passwords, passphrases, PINs or verification codes: katana asks the user for secrets and your text is "
    "discarded. If the same question comes back twice after your answers, katana asks the user. At most 4096 bytes per call.";
static const char CT_SENDINPUT_PROPS[] =
    "\"task_id\": {\"type\": \"string\", \"description\": \"The ID of the task\"}, "
    "\"text\": {\"type\": \"string\", \"description\": \"What to type (not echoed in logs)\"}, "
    "\"newline\": {\"type\": \"boolean\", \"description\": \"Add a newline after text (default true)\"}, "
    "\"eof\": {\"type\": \"boolean\", \"description\": \"Send end of input (Ctrl+D) after the text (default false)\"}, "
    "\"ask_user\": {\"type\": \"boolean\", \"description\": \"You do not know the answer: the user types it (text is not needed)\"}, "
    "\"ask\": {\"type\": \"string\", \"description\": \"With ask_user: a short question for the user, saying what the program needs\"}";
static const char CT_SENDINPUT_REQ[] = "\"task_id\"";
/* o usuario responde a pergunta em que a tarefa esta: 1 = segredo digitado, 2 = respondeu (ans), 3 = cancelou */
static int ctb_ask_job(Job *j, const char *label, const char *question, int secret, char *ans, size_t acap) {
    const int ok = ctb_user_answer(j->mfd - 1, j->log, label, question, secret, 0, ans, acap);
    j->typed = 0;
    if (!ok) return 3;
    return secret ? 1 : 2;
}
static size_t ctb_ask_msg(const Job *j, int mode, const char *ans, int discarded, char *out, size_t cap) {
    if (mode == 1) return (size_t)snprintf(out, cap, "Task %d was asking for a secret: the user typed it [secret entered by the user]%s.", j->id, discarded ? "; your text was discarded" : "");
    if (mode == 3) return (size_t)snprintf(out, cap, "The user cancelled the question of task %d; Ctrl+C was sent to the task%s.", j->id, discarded ? " (it asked for a secret, so your text was discarded)" : "");
    char q[1100]; size_t n = 0;
    for (const char *p = ans; *p && n + 1 < sizeof q; p++) q[n++] = *p == '"' ? '\'' : *p;
    q[n] = 0;
    return (size_t)snprintf(out, cap, "The user typed the answer into task %d: [user answered: \"%s\"].", j->id, q);
}
static void ct_sendinput(const char *js, const char *end, char *out, size_t cap) {
    char *id = ct_str(js, end, "task_id");
    const int n = ctb_task_id(id);
    free(id);
    const char *a, *b;
    size_t tl = 0;
    const int eof = ct_find(js, end, "eof", &a, &b) && ct_bool(js, end, "eof");
    const int ask_user = ct_find(js, end, "ask_user", &a, &b) && ct_bool(js, end, "ask_user");
    char *text = ct_find(js, end, "text", &a, &b) && *a == '"' ? ct_unquote(a, b, &tl) : NULL;
    if (!text && !eof && !ask_user) { snprintf(out, cap, "error: missing text (what to type into the task), or ask_user=true when you do not know the answer"); return; }
    if (!text) { text = (char *)calloc(1, 1); tl = 0; if (!text) { snprintf(out, cap, "error: out of memory"); return; } }
    int nl = tl > 0 || !eof;
    if (ct_find(js, end, "newline", &a, &b)) nl = ct_bool(js, end, "newline");
    if (tl + (size_t)nl > CT_SENDINPUT_MAX) { memset(text, 0, tl); free(text); snprintf(out, cap, "error: text is too long (%zu bytes; at most %d)", tl, CT_SENDINPUT_MAX); return; }
    for (int i = 0; i < JOB_N; i++) job_poll(&g_jobs[i]);
    Job *j = NULL;
    for (int i = 0; i < JOB_N; i++) if (n && g_jobs[i].id == n) j = &g_jobs[i];
    if (!j || j->done || !j->mfd) {
        memset(text, 0, tl); free(text);
        if (!j) {
            size_t o = (size_t)snprintf(out, cap, n ? "error: there is no task %d." : "error: task_id must be the NUMBER of the task (the ID in the result that started it), not the command.", n);
            int k = 0;
            for (int i = 0; i < JOB_N && o + 300 < cap; i++) if (g_jobs[i].id && !g_jobs[i].done) o += (size_t)snprintf(out + o, cap - o, "%s %d (%s)", k++ ? "," : " Running tasks:", g_jobs[i].id, g_jobs[i].cmd);
            if (!k && o < cap) snprintf(out + o, cap - o, " No background task is running.");
        } else if (j->done) snprintf(out, cap, "error: task %d is not running (it exited with code %d); nothing was typed. Its output is in %s", j->id, j->rc, j->log);
        else snprintf(out, cap, "error: task %d has no terminal and cannot take input; stop it with TaskStop and run the command again", j->id);
        return;
    }
    if (!agent_act("responder ao comando em segundo plano", j->cmd)) { memset(text, 0, tl); free(text); snprintf(out, cap, "error: the user denied this action"); return; }
    char *question = ask_user ? ct_str(js, end, "ask") : NULL;
    const int m = j->mfd - 1;
    const long from = ctb_size(j->log);
    char label[240];
    int lnl = 0, secret = 0;
    {                                                        /* parada numa pergunta de segredo: o usuario responde, nao o modelo */
        const int r = ctb_reading(j->pid, j->slave);
        ctb_last_line(j->log, label, sizeof label, &lnl);
        if ((r == 1 || (r < 0 && !lnl && ctb_prompt_like(label))) && ctb_is_secret(m, label)) secret = 1;
    }
    static char ans[1100];
    char pre[1600] = "";
    size_t pl = 0;
    int mode = 0;                                            /* 0 = o modelo escreveu; 1/2/3 = ctb_ask_job */
    if (secret || ask_user) {
        const int discarded = tl > 0;
        memset(text, 0, tl); free(text);
        mode = ctb_ask_job(j, label, question, secret, ans, sizeof ans);
        pl = ctb_ask_msg(j, mode, ans, discarded && secret, pre, sizeof pre);
    } else {
        char *w = (char *)malloc(tl + 3);
        if (!w) { memset(text, 0, tl); free(text); free(question); snprintf(out, cap, "error: out of memory"); return; }
        memcpy(w, text, tl);
        memset(text, 0, tl); free(text);
        size_t wl = tl;
        if (nl) w[wl++] = '\n';
#ifndef _WIN32
        if (eof) w[wl++] = 4;                                /* VEOF: fim da entrada para quem le o terminal */
#endif
        int err = 0;
#ifdef _WIN32
        if (wl) ctb_note(m, j->log, w, wl);                  /* o eco que o terminal faria */
#endif
        const size_t put = wl ? ctb_write(m, w, wl, &err) : 0;
        memset(w, 0, wl); free(w);
        if (err) { free(question); snprintf(out, cap, "error: could not type into task %d (%s; %zu of %zu bytes written): the program is not reading its input. Read its output in %s", j->id, strerror(err), put, wl, j->log); return; }
#ifdef _WIN32
        if (eof) { close(m); j->mfd = 0; j->slave[0] = 0; }      /* sem terminal, o fim da entrada e fechar o cano */
#endif
        j->typed = 1;
        pl = (size_t)snprintf(pre, sizeof pre, "Typed %zu bytes into task %d%s%s.", tl, j->id, nl ? " followed by a newline" : "", eof ? " and end of input" : "");
    }
    j->asked = 0;
    CtbPty t;
    t.mfd = j->mfd; t.pump = 0;
    snprintf(t.slave, sizeof t.slave, "%s", j->slave);
    int st = 0, why;
    for (int round = 0;; round++) {
        long seen = 0;
        why = ctb_watch(j->pid, &t, j->log, 20.0, 0, &seen, &st, label, sizeof label);
        if (why != CW_PROMPT) break;
        ctb_mark_asked(j, label);
        if (j->asked_rep < 2 || round > 0 || pl + 400 >= sizeof pre) break;
        /* a mesma pergunta voltou pela segunda vez depois das respostas do modelo: o usuario responde */
        mode = ctb_ask_job(j, label, NULL, 0, ans, sizeof ans);
        pl += (size_t)snprintf(pre + pl, sizeof pre - pl, " [the same question came back twice after your answers, so katana asked the user] ");
        if (pl < sizeof pre) pl += ctb_ask_msg(j, mode, ans, 0, pre + pl, sizeof pre - pl);
        j->asked = 0; j->asked_rep = 0;
    }
    memset(ans, 0, sizeof ans);
    free(question);
    if (why == CW_EXIT) {
        j->done = 1; j->rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
        CtbPty jt; jt.mfd = j->mfd; jt.pump = j->pump; jt.slave[0] = 0;
        ctb_pty_close(&jt, 1.0);                             /* o copiador grava o resto antes da leitura */
        j->mfd = 0; j->pump = 0;
    }
    const long sz = ctb_size(j->log);
    size_t o = (size_t)snprintf(out, cap, "%s", pre);
    if (o >= cap) o = cap - 1;
    if (why == CW_EXIT) o += (size_t)snprintf(out + o, cap - o, " The task has exited with code %d.", j->rc);
    else if (why != CW_PROMPT) o += (size_t)snprintf(out + o, cap - o, " The task is still running; read %s later or stop it with TaskStop.", j->log);
    if (o >= cap) return;
    if (sz <= from) o += (size_t)snprintf(out + o, cap - o, " No new output.");
    else {
        size_t lim = cap > o + 2800 ? cap - 2600 - o : 200; if (lim > 3000) lim = 3000;
        const long start = sz - from > (long)lim ? sz - (long)lim : from;
        char *body = (char *)malloc(lim + 1);
        if (!body) return;
        size_t k = ctb_read(j->log, start, body, (size_t)(sz - start));
        size_t s = 0;
        if (start > from) { char *nlp = memchr(body, '\n', k); s = nlp ? (size_t)(nlp + 1 - body) : 0; }
        while (k > s && (body[k - 1] == '\n' || body[k - 1] == '\r')) body[--k] = 0;
        body[k] = 0;
#ifdef _WIN32
        wp_crlf(body + s);
#endif
        o += (size_t)snprintf(out + o, cap - o, "\nNew output%s:\n%s", start > from ? " (last lines)" : "", body + s);
        free(body);
    }
    if (why == CW_PROMPT && o + 2 < cap) { out[o++] = '\n'; out[o] = 0; ctb_waiting(j, label, sz - from < 200, out + o, cap - o); }
}
/* tarefas em segundo plano paradas numa pergunta que o modelo ainda nao viu: a nota vai no fim do resultado da ferramenta
 * seguinte (ct_dispatch). Sem saida nova ha KATANA_PROMPT_WAIT e a mesma deteccao do Bash em primeiro plano. */
static void ctb_bg_note(char *out, size_t cap) {
    const double ws = ctb_wait_s();
    for (int i = 0; i < JOB_N; i++) {
        Job *j = &g_jobs[i];
        job_poll(j);
        if (!j->id || j->done || !j->mfd || j->asked) continue;
        struct stat st;
        if (stat(j->log, &st) != 0) continue;
        struct timespec now;
        clock_gettime(CLOCK_REALTIME, &now);
        const double quiet = (double)(now.tv_sec - st.st_mtim.tv_sec) + (now.tv_nsec - st.st_mtim.tv_nsec) / 1e9;
        if (quiet < ws || (double)(time(NULL) - j->t0) < ws) continue;
        char label[240];
        int nl = 0;
        const int r = ctb_reading(j->pid, j->slave);
        ctb_last_line(j->log, label, sizeof label, &nl);
        if (!(r == 1 || (r < 0 && !nl && ctb_prompt_like(label)))) continue;
        const size_t o = strlen(out);
        if (o + 600 >= cap) return;
        ctb_mark_asked(j, label);
        const size_t k = (size_t)snprintf(out + o, cap - o, "\n[background task %d (%.80s) stopped at a question]\n", j->id, j->cmd);
        if (o + k < cap) ctb_waiting(j, label, 1, out + o + k, cap - o - k);
    }
}
