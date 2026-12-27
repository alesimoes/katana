/* ---------- coder/codegenrun.c: Codegen, executor isolado (docs/codegen.md, "Isolated runner") ----------
 * Compila e roda o codigo gerado com os `test` da especificacao, sem confiar nele. Sem programa externo e sem privilegio, tres travas do nucleo:
 *   Landlock   arquivos: le e executa so as pastas do sistema e a da ferramenta (python3, node, gcc, go); a pasta do teste e so leitura para o
 *              programa (o compilador grava nela); o resto do disco, /proc e /home nao abrem. Rede TCP, sinais e sockets abstratos para fora: negados;
 *   seccomp    sockets, ptrace, montagem, io_uring, sessao nova, memoria compartilhada e troca de dono, modo ou data de arquivo; no programa tambem
 *              processo novo (threads podem);
 *   rlimit     CPU, memoria de dados, tamanho de arquivo, descritores; mais o prazo de relogio, que mata o grupo inteiro.
 * Ambiente limpo (nenhuma variavel do dono), entrada fechada, descritores fechados. Se alguma trava falta neste nucleo, NADA roda e o resultado diz
 * por que (CGR_NOBOX): nunca ha execucao sem isolamento.
 *
 * Uso: cgx_run(nome do alvo, codigo, testes, quantos testes, flags, &r). Sem testes, so confere que compila (C e Go).
 * So libc: compila tambem sozinho com tools/codegen/codegencli.c. */
enum { CGR_RAN = 0, CGR_NOTOOL, CGR_NOBOX, CGR_BUILD, CGR_FAILED };
enum { CGR_STRICT = 1, CGR_SAN = 2 };          /* STRICT: gofmt e go vet, aviso do compilador C conta como falha (testes do gerador); SAN: ASan e UBSan no C */
typedef struct {
    int status, ntest, pass, fail, missing, odd, timeout, rc; double secs;
    char tool[40], detail[2400];               /* detail: as linhas dos testes que falharam, ou o fim da saida quando o programa caiu */
} CgxRun;

#if defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__))
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <dirent.h>
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <linux/filter.h>
#include <linux/seccomp.h>

/* ---- Landlock: numeros e estruturas do nucleo (o cabecalho do sistema pode ser mais velho que o nucleo) ---- */
#define CGL_CREATE 444
#define CGL_ADD 445
#define CGL_RESTRICT 446
#define CGL_EXEC (1ull << 0)
#define CGL_WRITE (1ull << 1)
#define CGL_READ (1ull << 2)
#define CGL_DIR (1ull << 3)
#define CGL_TRUNC (1ull << 14)
#define CGL_IOCTL (1ull << 15)
#define CGL_RO (CGL_EXEC | CGL_READ | CGL_DIR)
typedef struct { uint64_t fs, net, scope; } CglAttr;
typedef struct __attribute__((packed)) { uint64_t allowed; int32_t fd; } CglPath;

#ifndef O_PATH                       /* so com _GNU_SOURCE no cabecalho; o katana nao define */
#define O_PATH 010000000
#endif
static int cgl_abi(void) { const long v = syscall(CGL_CREATE, NULL, 0, 1); return v < 0 ? 0 : (int)v; }
static void cgl_allow(int rs, const char *path, uint64_t rights) {
    const int fd = open(path, O_PATH | O_CLOEXEC); struct stat st;
    if (fd < 0) return;                                             /* a pasta nao existe nesta maquina: nada a liberar */
    if (fstat(fd, &st) == 0) {
        if (!S_ISDIR(st.st_mode)) rights &= CGL_EXEC | CGL_READ | CGL_WRITE | CGL_TRUNC | CGL_IOCTL;
        CglPath p = { rights, fd }; if (syscall(CGL_ADD, rs, 1, &p, 0) != 0) { /* sem a regra o caminho fica negado, que e o lado seguro */ }
    }
    close(fd);
}

/* ---- seccomp ---- */
#ifdef __x86_64__
#define CGS_ARCH 0xC000003Eu
#else
#define CGS_ARCH 0xC00000B7u
#endif
#define CGS_MAX 220
#define CGS_ERR(e) (SECCOMP_RET_ERRNO | ((e) & SECCOMP_RET_DATA))
typedef struct { struct sock_filter f[CGS_MAX]; int n; } CgsProg;
static void cgs_op(CgsProg *p, unsigned code, unsigned k, int jt, int jf) { if (p->n < CGS_MAX) p->f[p->n++] = (struct sock_filter){ (unsigned short)code, (unsigned char)jt, (unsigned char)jf, k }; }
static void cgs_deny(CgsProg *p, long nr, int err) { if (nr < 0) return; cgs_op(p, BPF_JMP | BPF_JEQ | BPF_K, (unsigned)nr, 0, 1); cgs_op(p, BPF_RET | BPF_K, CGS_ERR(err), 0, 0); }
/* nega quando o argumento 0 (32 bits baixos) nao e zero: as chamadas que mexem em OUTRO processo pelo numero */
static void cgs_deny_other(CgsProg *p, long nr) {
    if (nr < 0) return;
    cgs_op(p, BPF_JMP | BPF_JEQ | BPF_K, (unsigned)nr, 0, 4);
    cgs_op(p, BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[0]), 0, 0);
    cgs_op(p, BPF_JMP | BPF_JEQ | BPF_K, 0, 1, 0);
    cgs_op(p, BPF_RET | BPF_K, CGS_ERR(EPERM), 0, 0);
    cgs_op(p, BPF_RET | BPF_K, SECCOMP_RET_ALLOW, 0, 0);
}
static void cgs_build(CgsProg *p, int procs, int scoped) {
    p->n = 0;
    cgs_op(p, BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch), 0, 0);
    cgs_op(p, BPF_JMP | BPF_JEQ | BPF_K, CGS_ARCH, 1, 0);
    cgs_op(p, BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS, 0, 0);
    cgs_op(p, BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr), 0, 0);
#ifdef __x86_64__
    cgs_op(p, BPF_JMP | BPF_JGE | BPF_K, 0x40000000u, 0, 1);        /* ABI x32: os mesmos servicos com outros numeros */
    cgs_op(p, BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS, 0, 0);
#endif
    static const long always[] = {
        SYS_socket, SYS_connect, SYS_bind, SYS_listen, SYS_ptrace, SYS_process_vm_readv, SYS_process_vm_writev, SYS_mount, SYS_umount2, SYS_pivot_root,
        SYS_chroot, SYS_setns, SYS_unshare, SYS_bpf, SYS_perf_event_open, SYS_keyctl, SYS_add_key, SYS_request_key, SYS_userfaultfd, SYS_setsid, SYS_setpgid,
        SYS_shmget, SYS_msgget, SYS_semget, SYS_mq_open, SYS_mq_unlink, SYS_setpriority, SYS_ioprio_set, SYS_open_by_handle_at, SYS_personality,
        SYS_init_module, SYS_finit_module, SYS_kexec_load, SYS_kcmp,
        425 /* io_uring_setup */, 426, 427, 428 /* open_tree */, 429 /* move_mount */, 430 /* fsopen */, 432 /* fsmount */, 424 /* pidfd_send_signal */,
        434 /* pidfd_open */, 438 /* pidfd_getfd */, 440 /* process_madvise */, 442 /* mount_setattr */, 448 /* process_mrelease */ };
    static const long run_only[] = {
#ifdef __x86_64__
        SYS_fork, SYS_vfork, SYS_chmod, SYS_chown, SYS_lchown, SYS_utime, SYS_utimes, SYS_futimesat,
#endif
        SYS_fchmod, SYS_fchmodat, SYS_fchown, SYS_fchownat, SYS_utimensat, SYS_setxattr, SYS_lsetxattr, SYS_fsetxattr, SYS_removexattr, SYS_lremovexattr,
        SYS_fremovexattr, 452 /* fchmodat2 */, 463 /* setxattrat */, 466 /* removexattrat */, 469 /* file_setattr */ };
    for (size_t i = 0; i < sizeof always / sizeof always[0]; i++) cgs_deny(p, always[i], EPERM);
    if (!scoped) { cgs_deny(p, SYS_kill, EPERM); cgs_deny(p, SYS_tkill, EPERM); cgs_deny(p, SYS_tgkill, EPERM); cgs_deny(p, SYS_rt_sigqueueinfo, EPERM); cgs_deny(p, SYS_rt_tgsigqueueinfo, EPERM); }
    if (!procs) {
        for (size_t i = 0; i < sizeof run_only / sizeof run_only[0]; i++) cgs_deny(p, run_only[i], EPERM);
        cgs_deny(p, 435 /* clone3 */, ENOSYS);                      /* a libc volta para clone, que da para conferir */
        cgs_op(p, BPF_JMP | BPF_JEQ | BPF_K, SYS_clone, 0, 4);
        cgs_op(p, BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[0]), 0, 0);
        cgs_op(p, BPF_JMP | BPF_JSET | BPF_K, 0x00010000u /* CLONE_THREAD */, 1, 0);
        cgs_op(p, BPF_RET | BPF_K, CGS_ERR(EPERM), 0, 0);
        cgs_op(p, BPF_RET | BPF_K, SECCOMP_RET_ALLOW, 0, 0);
    }
    /* por ultimo: as conferencias com argumento terminam o filtro */
    cgs_deny_other(p, SYS_prlimit64); cgs_deny_other(p, SYS_sched_setaffinity); cgs_deny_other(p, SYS_sched_setscheduler); cgs_deny_other(p, SYS_sched_setattr); cgs_deny_other(p, SYS_sched_setparam);
    cgs_op(p, BPF_RET | BPF_K, SECCOMP_RET_ALLOW, 0, 0);
}

/* ---- uma etapa dentro do isolamento ---- */
#define CGB_NRO 6
typedef struct {
    const char *dir; char *const *argv; char *const *envp;
    char ro[CGB_NRO][PATH_MAX]; int nro;       /* pastas a mais, so leitura (a da ferramenta) */
    const char *rw;                             /* pasta a mais com gravacao (cache do Go) */
    int build, proc, cpu, wall; long long mem;  /* build: e o compilador (processos e gravacao na pasta); proc: le /proc (ASan) */
} CgxBox;
static double cgr_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static void cgr_lim(int what, long long v) { const struct rlimit r = { (rlim_t)v, (rlim_t)v }; setrlimit(what, &r); }
#define CGB_NOBOX 125
#define CGB_NOEXEC 126

/* devolve 0 (rodou; rc e timeout preenchidos) ou -1 (o isolamento nao pode ser montado: nada rodou) */
static int cgr_pipe(int p[2]) { if (pipe(p) != 0) return -1; fcntl(p[0], F_SETFD, FD_CLOEXEC); fcntl(p[1], F_SETFD, FD_CLOEXEC); return 0; }
static int cgx_box_exec(const CgxBox *b, CgxB *out, size_t maxout, int *rc, int *timeout, char *why, size_t wcap) {
    const int abi = cgl_abi(); *rc = -1; *timeout = 0;
    if (abi < 3) { snprintf(why, wcap, "this kernel has no usable Landlock (version %d, needed 3)", abi); return -1; }
    const uint64_t all = ((1ull << (abi >= 5 ? 16 : 15)) - 1);
    const CglAttr at = { all, abi >= 4 ? 3 : 0, abi >= 6 ? 3 : 0 };
    const int rs = (int)syscall(CGL_CREATE, &at, (size_t)(abi >= 6 ? 24 : abi >= 4 ? 16 : 8), 0);
    if (rs < 0) { snprintf(why, wcap, "Landlock refused the rules (%s)", strerror(errno)); return -1; }
    static const char *const sys[] = { "/usr", "/lib", "/lib64", "/bin", "/sbin", "/etc/alternatives", "/etc/ld.so.cache", "/etc/ld.so.conf", "/etc/ld.so.conf.d", "/etc/localtime", "/etc/ssl/openssl.cnf" };
    for (size_t i = 0; i < sizeof sys / sizeof sys[0]; i++) cgl_allow(rs, sys[i], CGL_RO);
    for (int i = 0; i < b->nro; i++) cgl_allow(rs, b->ro[i], CGL_RO);
    cgl_allow(rs, "/dev/null", CGL_READ | CGL_WRITE | CGL_TRUNC | (abi >= 5 ? CGL_IOCTL : 0));
    cgl_allow(rs, "/dev/zero", CGL_READ); cgl_allow(rs, "/dev/urandom", CGL_READ); cgl_allow(rs, "/dev/random", CGL_READ);
    if (b->proc) cgl_allow(rs, "/proc", CGL_READ | CGL_DIR);
    cgl_allow(rs, b->dir, b->build ? all & ~CGL_IOCTL : CGL_RO);
    if (b->rw) cgl_allow(rs, b->rw, all & ~CGL_IOCTL);
    CgsProg sp; cgs_build(&sp, b->build, abi >= 6);
    if (sp.n >= CGS_MAX) { close(rs); snprintf(why, wcap, "internal: the system call filter is too long"); return -1; }
    const struct sock_fprog fp = { (unsigned short)sp.n, sp.f };
    int pf[2]; if (cgr_pipe(pf) != 0) { close(rs); snprintf(why, wcap, "pipe: %s", strerror(errno)); return -1; }
    const int dn = open("/dev/null", O_RDWR | O_CLOEXEC);
    fflush(stdout); fflush(stderr);
    /* vfork: o katana pode ter dezenas de GB mapeados e fork copiaria as tabelas. O filho so faz chamadas de sistema, com tudo ja preparado */
    const pid_t pid = vfork();
    if (pid == 0) {
        setsid();
        if (dn < 0 || dup2(dn, 0) < 0 || dup2(pf[1], 1) < 0 || dup2(pf[1], 2) < 0 || chdir(b->dir) != 0) _exit(CGB_NOBOX);
        cgr_lim(RLIMIT_CPU, b->cpu); cgr_lim(RLIMIT_CORE, 0); cgr_lim(RLIMIT_NOFILE, 256); cgr_lim(RLIMIT_FSIZE, b->build ? 256ll << 20 : 0);
        if (b->mem) cgr_lim(RLIMIT_DATA, b->mem);
        setpriority(PRIO_PROCESS, 0, 10);
        signal(SIGPIPE, SIG_DFL); signal(SIGINT, SIG_DFL); signal(SIGTERM, SIG_DFL); signal(SIGHUP, SIG_DFL);
        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0 || syscall(CGL_RESTRICT, rs, 0) != 0) _exit(CGB_NOBOX);
        if (syscall(436 /* close_range */, 3u, ~0u, 0u) != 0) _exit(CGB_NOBOX);
        if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &fp, 0, 0) != 0) _exit(CGB_NOBOX);
        execve(b->argv[0], b->argv, b->envp);
        _exit(CGB_NOEXEC);
    }
    close(pf[1]); close(rs); if (dn >= 0) close(dn);
    if (pid < 0) { close(pf[0]); snprintf(why, wcap, "vfork: %s", strerror(errno)); return -1; }
#ifdef CGX_INC_KATANA
    reap_add(pid); g_fg_pid = pid; g_cmd_int = 0;                    /* o vigia e o Ctrl+C do agente valem aqui tambem */
    struct sigaction sa, old; memset(&sa, 0, sizeof sa); sa.sa_handler = cmd_on_sigint; sigemptyset(&sa.sa_mask); sigaction(SIGINT, &sa, &old);
#endif
    const double t0 = cgr_now(); int st = 0, exited = 0; char buf[8192];
    for (;;) {
        if (cgr_now() - t0 >= b->wall) { *timeout = 1; break; }
#ifdef CGX_INC_KATANA
        if (g_cmd_int) { *timeout = 2; break; }
#endif
        if (!exited && waitpid(pid, &st, WNOHANG) == pid) exited = 1;
        struct pollfd p = { pf[0], POLLIN, 0 };
        const int w = poll(&p, 1, exited ? 50 : 100);
        if (w > 0) {
            const ssize_t n = read(pf[0], buf, sizeof buf);
            if (n > 0) { if (out->n < maxout) cgx_bn(out, buf, (size_t)n < maxout - out->n ? (size_t)n : maxout - out->n); }
            else if (n == 0 || (errno != EINTR && errno != EAGAIN)) break;
        } else if (w == 0 && exited) break;
    }
    close(pf[0]);
    if (!exited && !*timeout) {                                      /* fechou a saida: ainda tem o resto do prazo para terminar */
        while (cgr_now() - t0 < b->wall && !(exited = waitpid(pid, &st, WNOHANG) == pid)) usleep(5000);
        if (!exited) *timeout = 1;
    }
    kill(-pid, SIGKILL);                                             /* o grupo inteiro: setsid e setpgid sao negados la dentro */
    if (!exited) waitpid(pid, &st, 0);
#ifdef CGX_INC_KATANA
    g_fg_pid = 0; sigaction(SIGINT, &old, NULL);
#endif
    if (!out->p) cgx_bs(out, "");
    *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    if (*rc == CGB_NOBOX && !out->n) { snprintf(why, wcap, "the isolation could not be applied"); return -1; }
    return 0;
}

/* ---- ferramentas de cada alvo ---- */
/* caminho real do primeiro executavel com um destes nomes no PATH; 0 se nenhum */
static int cgr_which(const char *const *names, char *real, size_t cap) {
    const char *path = getenv("PATH"); if (!path || !*path) path = "/usr/local/bin:/usr/bin:/bin";
    for (int i = 0; names[i]; i++) for (const char *p = path; *p;) {
        const size_t l = strcspn(p, ":"); char f[PATH_MAX], r[PATH_MAX]; struct stat st;
        if (l && l + strlen(names[i]) + 2 < sizeof f) {
            snprintf(f, sizeof f, "%.*s/%s", (int)l, p, names[i]);
            if (access(f, X_OK) == 0 && realpath(f, r) && stat(r, &st) == 0 && S_ISREG(st.st_mode) && strlen(r) < cap) { snprintf(real, cap, "%s", r); return 1; }
        }
        p += l; if (*p) p++;
    }
    return 0;
}
/* libera a instalacao da ferramenta quando ela nao fica em /usr: a pasta acima de bin/, nunca a home, uma pasta acima dela nem ~/.local */
static void cgr_root(CgxBox *b, const char *real) {
    if (!strncmp(real, "/usr/", 5) || b->nro >= CGB_NRO) return;
    char r[PATH_MAX]; snprintf(r, sizeof r, "%s", real);
    for (int k = 0; k < 2; k++) { char *s = strrchr(r, '/'); if (s) *s = 0; }
    const char *home = getenv("HOME"); char hr[PATH_MAX], loc[PATH_MAX + 16]; int wide = !r[0] || !home || !*home || !realpath(home, hr);
    if (!wide) { const size_t l = strlen(r); snprintf(loc, sizeof loc, "%s/.local", hr); wide = !strcmp(r, loc) || (!strncmp(hr, r, l) && (hr[l] == '/' || !hr[l])); }
    snprintf(b->ro[b->nro++], PATH_MAX, "%s", wide ? real : r);
}
static void cgr_rmtree(const char *dir, int depth) {
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char f[PATH_MAX]; struct stat st; if (snprintf(f, sizeof f, "%s/%s", dir, e->d_name) >= (int)sizeof f) continue;
            if (lstat(f, &st) == 0 && S_ISDIR(st.st_mode) && depth < 16) cgr_rmtree(f, depth + 1); else unlink(f);
        }
        closedir(d);
    }
    rmdir(dir);
}
static int cgr_put(const char *dir, const char *name, const char *a, const char *sep, const char *b) {
    char f[PATH_MAX]; snprintf(f, sizeof f, "%s/%s", dir, name); FILE *o = fopen(f, "wb"); if (!o) return 0;
    const int ok = fputs(a, o) >= 0 && fputs(sep, o) >= 0 && fputs(b, o) >= 0; return fclose(o) == 0 && ok;
}
static void cgr_detail(CgxRun *r, const char *p, size_t n) {
    const size_t l = strlen(r->detail); if (l + 2 >= sizeof r->detail) return;
    if (n > sizeof r->detail - l - 2) n = sizeof r->detail - l - 2;
    memcpy(r->detail + l, p, n); r->detail[l + n] = 0; if (n && p[n - 1] != '\n') strcat(r->detail, "\n");
}
static void cgr_tail(CgxRun *r, const CgxB *o, size_t max) { const char *p = o->p ? o->p : ""; size_t n = o->n; if (n > max) { p += n - max; n = max; const char *e = (const char *)memchr(p, '\n', n); if (e && (size_t)(e + 1 - p) < n) { n -= (size_t)(e + 1 - p); p = e + 1; } } cgr_detail(r, p, n); }
/* conta `test N: ok|FAIL ...`. Cada numero uma vez e em ordem: o programa tambem escreve nessa saida, e uma linha imitada marca o resultado (odd) */
static void cgr_count(CgxRun *r, const CgxB *o) {
    int next = 1;
    for (const char *p = o->p ? o->p : ""; *p;) {
        const char *e = strchr(p, '\n'); const size_t l = e ? (size_t)(e - p) : strlen(p); int n = 0, k = 0;
        if (l > 6 && sscanf(p, "test %d: %n", &n, &k) == 1 && k > 0) {
            const int ok = l == (size_t)k + 2 && !strncmp(p + k, "ok", 2), bad = !strncmp(p + k, "FAIL", 4);
            if (ok || bad) {
                if (n != next || n > r->ntest) r->odd = 1; else { next++; if (ok) r->pass++; else r->fail++; }
                if (bad) cgr_detail(r, p, l < 400 ? l : 400);
            }
        }
        p += l; if (*p) p++;
    }
    r->missing = r->ntest - r->pass - r->fail; if (r->missing < 0) r->missing = 0;
}
static int cgr_mkdirs(char *p) { for (char *s = p + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(p, 0700); *s = '/'; } mkdir(p, 0700); return access(p, W_OK) == 0; }

/* uma etapa: roda argv; 1 se pode seguir. Em falha preenche status e detail */
static int cgr_step(CgxBox *b, char *const *argv, CgxB *o, CgxRun *r) {
    char why[200] = ""; b->argv = argv;
    if (cgx_box_exec(b, o, 1 << 20, &r->rc, &r->timeout, why, sizeof why) != 0) { r->status = CGR_NOBOX; snprintf(r->detail, sizeof r->detail, "%s", why); return 0; }
    if (b->build && (r->rc != 0 || r->timeout)) { r->status = CGR_BUILD; if (r->timeout) snprintf(r->detail, sizeof r->detail, "the compiler passed %d s\n", b->wall); cgr_tail(r, o, 1600); return 0; }
    return 1;
}
#define CGR_ARGV(...) ((char *const[]){ __VA_ARGS__, NULL })
#define CGA(s) ((char *)(s))

static int cgx_run(const char *target, const char *code, const char *tests, int ntest, int flags, CgxRun *r) {
    memset(r, 0, sizeof *r); r->ntest = ntest; r->status = CGR_FAILED;
    const int py = !strcmp(target, "python"), js = !strcmp(target, "javascript"), ts = !strcmp(target, "typescript"), c = !strcmp(target, "c"), go = !strcmp(target, "go");
    const int check = !tests || !*tests; if (check) tests = "";
    char bin[PATH_MAX], tsc[PATH_MAX] = "", dir[PATH_MAX], gc[PATH_MAX + 16] = ""; CgxBox b; memset(&b, 0, sizeof b);
    const char *const names[5][4] = { {"python3", NULL}, {"node", NULL}, {"gcc", "cc", "clang", NULL}, {"go", NULL}, {"tsc", NULL} };
    const int which = py ? 0 : js || ts ? 1 : c ? 2 : 3;
    snprintf(r->tool, sizeof r->tool, "%s", names[which][0]);
    if (!cgr_which(names[which], bin, sizeof bin)) { r->status = CGR_NOTOOL; return 0; }
    { const char *bs = strrchr(bin, '/'); if (!py && !go) snprintf(r->tool, sizeof r->tool, "%.39s", bs ? bs + 1 : bin); }
    cgr_root(&b, bin);
    if (ts) {
        const char *e = getenv("KATANA_CODEGEN_TSC");
        if (!(e && *e && realpath(e, tsc)) && !cgr_which(names[4], tsc, sizeof tsc)) { snprintf(r->tool, sizeof r->tool, "tsc"); r->status = CGR_NOTOOL; return 0; }
        cgr_root(&b, tsc);
    }
    const char *td = getenv("TMPDIR"); if (!td || !*td) td = "/tmp";
    snprintf(dir, sizeof dir, "%s/katana-codegen-XXXXXX", td);
    if (!mkdtemp(dir)) { snprintf(r->detail, sizeof r->detail, "cannot create a temporary folder in %s", td); return 0; }
    { char rp[PATH_MAX]; if (realpath(dir, rp)) snprintf(dir, sizeof dir, "%s", rp); }
    if (go) {
        const char *e = getenv("GOCACHE"), *h = getenv("HOME");
        if (e && e[0] == '/') snprintf(gc, sizeof gc, "%s", e); else if (h && *h) snprintf(gc, sizeof gc, "%s/.katana/codegen-gocache", h);
        if (!gc[0] || !cgr_mkdirs(gc)) snprintf(gc, sizeof gc, "%s/gocache", dir);
    }
    char eh[PATH_MAX + 16], et[PATH_MAX + 16], ec[PATH_MAX + 32], ep[PATH_MAX + 16];
    snprintf(eh, sizeof eh, "HOME=%s", dir); snprintf(et, sizeof et, "TMPDIR=%s", dir); snprintf(ec, sizeof ec, "GOCACHE=%s", gc); snprintf(ep, sizeof ep, "GOPATH=%s/gopath", dir);
    char *const env[] = { CGA("PATH=/usr/local/bin:/usr/bin:/bin"), eh, et, CGA("LANG=C.UTF-8"), CGA("LC_ALL=C.UTF-8"), CGA("PYTHONHASHSEED=0"),
        CGA("GO111MODULE=off"), CGA("GOFLAGS="), CGA("GOENV=off"), CGA("GOTOOLCHAIN=local"), CGA("GOPROXY=off"), CGA("CGO_ENABLED=0"), CGA("GOTELEMETRY=off"), ec, ep, NULL };
    b.dir = dir; b.envp = env; b.cpu = 10; b.wall = 15; b.mem = 1ll << 30;
    CgxB o = {0}; const double t0 = cgr_now(); int go_on = 1, warned = 0;
    char *const *prog = NULL; char *const run_bin[] = { CGA("./t"), NULL };
    char *const run_py[] = { bin, CGA("-I"), CGA("-B"), CGA("t.py"), NULL };
    char *const run_js[] = { bin, CGA("--max-old-space-size=512"), CGA("t.js"), NULL }, *const run_ts[] = { bin, CGA("--max-old-space-size=512"), CGA("out/t.js"), NULL };
    if (!cgr_put(dir, py ? "t.py" : js ? "t.js" : ts ? "t.ts" : c ? "t.c" : "t.go", code, go ? "\n" : "\n\n", tests) || !cgr_put(dir, "package.json", "{\"type\": \"commonjs\"}", "\n", "")) {
        snprintf(r->detail, sizeof r->detail, "cannot write to %.900s", dir); go_on = 0;
    } else if (py) prog = run_py;
    else if (js) prog = run_js;
    else {                                                           /* compilador: processos e gravacao so na pasta do teste (e no cache do Go) */
        CgxBox k = b; k.build = 1; k.cpu = 120; k.wall = go ? 180 : 60; k.mem = 4ll << 30;
        if (ts) { go_on = cgr_step(&k, CGR_ARGV(bin, tsc, CGA("--strict"), CGA("--target"), CGA("es2022"), CGA("--module"), CGA("commonjs"), CGA("--lib"), CGA("es2022,dom"), CGA("--skipLibCheck"), CGA("--outDir"), CGA("out"), CGA("t.ts")), &o, r); prog = run_ts; }
        else if (c) {
            const int san = flags & CGR_SAN; if (san) k.mem = 0;
            if (check) go_on = cgr_step(&k, CGR_ARGV(bin, CGA("-std=c99"), CGA("-Wall"), CGA("-Wextra"), CGA("-Wpedantic"), CGA("-fsyntax-only"), CGA("t.c")), &o, r);
            else if (san) go_on = cgr_step(&k, CGR_ARGV(bin, CGA("-std=c99"), CGA("-Wall"), CGA("-Wextra"), CGA("-Wpedantic"), CGA("-O1"), CGA("-g"), CGA("-fsanitize=address,undefined"), CGA("-fno-sanitize-recover=undefined"), CGA("t.c"), CGA("-o"), CGA("t"), CGA("-lm")), &o, r);
            else go_on = cgr_step(&k, CGR_ARGV(bin, CGA("-std=c99"), CGA("-Wall"), CGA("-Wextra"), CGA("-Wpedantic"), CGA("-O1"), CGA("t.c"), CGA("-o"), CGA("t"), CGA("-lm")), &o, r);
            if (go_on && o.n && (flags & CGR_STRICT)) { warned = 1; cgr_tail(r, &o, 600); }
            if (san) { b.proc = 1; b.mem = 0; }
        } else {
            k.rw = gc;
            if (flags & CGR_STRICT) {
                char fmt[PATH_MAX]; const char *const gf[] = { "gofmt", NULL };
                if (cgr_which(gf, fmt, sizeof fmt)) { cgr_root(&k, fmt); go_on = cgr_step(&k, CGR_ARGV(fmt, CGA("-l"), CGA("t.go")), &o, r); if (go_on && o.n) { warned = 1; snprintf(r->detail, sizeof r->detail, "gofmt changes t.go\n"); } o.n = 0; }
            }
            if (go_on && (check || (flags & CGR_STRICT))) go_on = cgr_step(&k, CGR_ARGV(bin, CGA("vet"), CGA("t.go")), &o, r);
            if (go_on && !check) go_on = cgr_step(&k, CGR_ARGV(bin, CGA("build"), CGA("-o"), CGA("t"), CGA("t.go")), &o, r);
        }
        if (!prog) prog = run_bin;
        o.n = 0; if (o.p) o.p[0] = 0;
    }
    if (go_on && check) { r->status = CGR_RAN; }
    else if (go_on && cgr_step(&b, prog, &o, r)) {
        r->status = CGR_RAN; cgr_count(r, &o);
        if (r->timeout) cgr_detail(r, r->timeout == 2 ? "stopped by the user" : "stopped: the time limit passed", r->timeout == 2 ? 19 : 30);
        else if (r->missing) { char t[80]; snprintf(t, sizeof t, "the program ended early (exit code %d):", r->rc); cgr_detail(r, t, strlen(t)); cgr_tail(r, &o, 700); }
        if (warned) r->fail++;
    }
    r->secs = cgr_now() - t0;
    free(o.p); cgr_rmtree(dir, 0);
    return r->status == CGR_RAN && !r->fail && !r->missing && !r->odd;
}
#else
static int cgx_run(const char *target, const char *code, const char *tests, int ntest, int flags, CgxRun *r) {
    (void)target; (void)code; (void)tests; (void)flags; memset(r, 0, sizeof *r); r->ntest = ntest; r->status = CGR_NOBOX;
    snprintf(r->detail, sizeof r->detail, "generated code runs isolated only on Linux (x86_64, aarch64)"); return 0;
}
#endif
