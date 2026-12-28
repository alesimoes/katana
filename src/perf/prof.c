/* ---------- perf/prof.c: perfil de execucao (medida) ----------
 * Com permissao do sistema usa o perf (contadores do processador). Sem ela (perf_event_paranoid acima de 2, padrao do Ubuntu) usa o
 * amostrador proprio: ptrace no programa que ele mesmo iniciou, parando cada thread que gastou CPU a cada ~1 ms para ler o endereco da
 * instrucao. O peso de cada amostra e o tempo de CPU gasto desde a anterior (schedstat). O endereco vira funcao e linha pelo addr2line. */
#include <poll.h>
#include <sys/resource.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
static volatile sig_atomic_t g_pf_int;
static void pf_onint(int s) { (void)s; g_pf_int = 1; }
/* comando simples recebe exec, para o shell nao entrar na medida */
static char *pf_execcmd(const char *cmd) {
    const size_t n = strlen(cmd) + 8; char *o = (char *)malloc(n); if (!o) return NULL; while (isspace((unsigned char)*cmd)) cmd++;
    const size_t w = strcspn(cmd, " \t"); const int plain = !strpbrk(cmd, ";|&<>()$`\n{}") && !memchr(cmd, '=', w) && !(w == 2 && !strncmp(cmd, "cd", 2));
    snprintf(o, n, "%s%s", plain ? "exec " : "", cmd); return o;
}
/* roda o comando uma vez: parede, CPU (com os filhos) e memoria. A saida vai para out. 0 so quando nao deu para rodar ou passou do tempo */
static int pf_run1(const char *cmd, const char *out, double limit, double *wall, double *user, double *sys, int *rc, struct rusage *ru) {
    char *ec = pf_execcmd(cmd); const int of = open(out, O_WRONLY | O_TRUNC | O_CREAT | O_CLOEXEC, 0600), dn = open("/dev/null", O_RDONLY | O_CLOEXEC); if (!ec || of < 0) { free(ec); if (of >= 0) close(of); if (dn >= 0) close(dn); return pf_err("cannot start the command"); }
    struct sigaction sa, old; memset(&sa, 0, sizeof sa); sa.sa_handler = pf_onint; sigaction(SIGINT, &sa, &old); g_pf_int = 0;
    fflush(stdout); fflush(stderr); const double t0 = pf_now(); const pid_t pid = fork();
    if (pid == 0) { setsid(); signal(SIGINT, SIG_DFL); if (dn >= 0) dup2(dn, 0); dup2(of, 1); dup2(of, 2); execl("/bin/sh", "sh", "-c", ec, (char *)NULL); _exit(127); }
    free(ec); close(of); if (dn >= 0) close(dn); if (pid < 0) { sigaction(SIGINT, &old, NULL); return pf_err("fork: %s", strerror(errno)); }
    PF_KID(pid); int st = 0, late = 0; pid_t w;
#if defined(__linux__) && defined(SYS_pidfd_open)
    const int pf = (int)syscall(SYS_pidfd_open, pid, 0);      /* espera sem ficar perguntando: nao suja a medida */
#else
    const int pf = -1;
#endif
    for (;;) {
        if (pf >= 0) { struct pollfd p = { pf, POLLIN, 0 }; const double left = limit - (pf_now() - t0); poll(&p, 1, left > 0 ? (int)(left * 1000) + 1 : 0); } else usleep(300);
        w = wait4(pid, &st, WNOHANG, ru); if (w == pid || (w < 0 && errno != EINTR)) break;
        if (g_pf_int || pf_now() - t0 > limit) { late = g_pf_int ? 2 : 1; kill(-pid, SIGKILL); w = wait4(pid, &st, 0, ru); break; }
    }
    *wall = pf_now() - t0; if (pf >= 0) close(pf);
    PF_KID(0); sigaction(SIGINT, &old, NULL); *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    *user = (double)ru->ru_utime.tv_sec + 1e-6 * (double)ru->ru_utime.tv_usec; *sys = (double)ru->ru_stime.tv_sec + 1e-6 * (double)ru->ru_stime.tv_usec;
    if (late) return pf_err(late == 2 ? "interrupted" : "the command took more than %.0f s and was stopped: use a smaller input or a larger seconds=", limit);
    return 1;
}
static void pf_tail(const char *path, PfOut *o, const char *what) {
    char b[1601]; FILE *f = fopen(path, "rb"); if (!f) return; fseek(f, 0, SEEK_END); const long z = ftell(f); fseek(f, z > 1600 ? z - 1600 : 0, SEEK_SET); const size_t k = fread(b, 1, 1600, f); fclose(f); b[k] = 0; if (k) pf_p(o, "%s\n%s%s", what, b, b[k - 1] == '\n' ? "" : "\n");
}
static void pf_loadnote(PfOut *o) { double l[1]; const long n = sysconf(_SC_NPROCESSORS_ONLN); if (getloadavg(l, 1) == 1 && n > 0 && l[0] > 0.6 * (double)n) pf_p(o, "The machine is busy: load %.1f on %ld logical CPUs. Other programs share the caches and the cores, so times are longer and vary more.\n", l[0], n); }
#ifdef __linux__
#include <elf.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/user.h>
#ifndef PTRACE_EVENT_STOP
#define PTRACE_EVENT_STOP 128
#endif
typedef struct { uint64_t off, va; int mod; double w; int n; int line, idx; char fn[160], in[120], file[300]; } PfHot;      /* fn: funcao do binario; in: funcao embutida na linha */
typedef struct { char path[600]; } PfMod;
typedef struct { uint64_t a, b, off; int mod; } PfSeg;
typedef struct { int tid, tg, pend; double cpu, due; } PfThr;
typedef struct { PfHot *h; int nh, ch; int *ht; int cht; PfMod *m; int nm, cm; double total; long samples; double wall; int rc, timedout, nthr; const char *backend; char note[400]; char out[300]; } PfProf;
static void pf_prof_free(PfProf *p) { free(p->h); free(p->ht); free(p->m); if (p->out[0]) unlink(p->out); memset(p, 0, sizeof *p); }
static int pf_mod(PfProf *p, const char *path) { for (int i = 0; i < p->nm; i++) if (!strcmp(p->m[i].path, path)) return i; if (!pf_grow((void **)&p->m, &p->cm, p->nm, sizeof *p->m)) return -1; snprintf(p->m[p->nm].path, sizeof p->m[0].path, "%s", path); return p->nm++; }
static int pf_sample(PfProf *p, int mod, uint64_t off, double w) {
    if (mod < 0) return 0;
    if (p->nh * 2 >= p->cht) { const int c = p->cht ? p->cht * 2 : 4096; int *q = (int *)malloc((size_t)c * sizeof *q); if (!q) return 0; memset(q, -1, (size_t)c * sizeof *q); for (int i = 0; i < p->nh; i++) { size_t z = (size_t)((p->h[i].off * 0x9E3779B97F4A7C15ull >> 20) + (unsigned)p->h[i].mod) & (size_t)(c - 1); while (q[z] >= 0) z = (z + 1) & (size_t)(c - 1); q[z] = i; } free(p->ht); p->ht = q; p->cht = c; }
    size_t z = (size_t)((off * 0x9E3779B97F4A7C15ull >> 20) + (unsigned)mod) & (size_t)(p->cht - 1); while (p->ht[z] >= 0 && (p->h[p->ht[z]].off != off || p->h[p->ht[z]].mod != mod)) z = (z + 1) & (size_t)(p->cht - 1);
    if (p->ht[z] < 0) { if (!pf_grow((void **)&p->h, &p->ch, p->nh, sizeof *p->h)) return 0; PfHot *h = &p->h[p->nh]; memset(h, 0, sizeof *h); h->off = off; h->mod = mod; p->ht[z] = p->nh++; }
    PfHot *h = &p->h[p->ht[z]]; h->w += w; h->n++; p->total += w; p->samples++; return 1;
}
static double pf_oncpu(int tg, int tid) {      /* segundos de CPU da thread */
    char t[80], b[80]; snprintf(t, sizeof t, "/proc/%d/task/%d/schedstat", tg, tid); const int fd = open(t, O_RDONLY | O_CLOEXEC); if (fd < 0) return -1;
    const ssize_t k = read(fd, b, sizeof b - 1); close(fd); if (k <= 0) return -1; b[k] = 0; return strtod(b, NULL) * 1e-9;
}
static int pf_tgid(int tid) { char t[60], l[200]; int r = tid; snprintf(t, sizeof t, "/proc/%d/status", tid); FILE *f = fopen(t, "r"); if (!f) return tid; while (fgets(l, sizeof l, f)) if (sscanf(l, "Tgid: %d", &r) == 1) break; fclose(f); return r; }
typedef struct { int tg; PfSeg *m; int n, c; } PfAs;      /* espaco de enderecos de um processo */
static void pf_maps(PfProf *p, PfAs *s) {
    char t[60], l[1400]; snprintf(t, sizeof t, "/proc/%d/maps", s->tg); FILE *f = fopen(t, "r"); s->n = 0; if (!f) return;
    while (fgets(l, sizeof l, f)) {
        unsigned long long a, b, o; char pr[8]; int k = 0; if (sscanf(l, "%llx-%llx %7s %llx %*s %*s %n", &a, &b, pr, &o, &k) < 4 || pr[2] != 'x') continue;
        char *nm = l + k; nm[strcspn(nm, "\n")] = 0; if (!pf_grow((void **)&s->m, &s->c, s->n, sizeof *s->m)) break;
        PfSeg *m = &s->m[s->n++]; m->a = a; m->b = b; m->off = o; m->mod = pf_mod(p, *nm ? nm : "[code generated at run time]");
    }
    fclose(f);
}
static void pf_hit_ip(PfProf *p, PfAs **as, int *nas, int *cas, int tg, uint64_t ip, double w) {
    PfAs *s = NULL; for (int i = 0; i < *nas; i++) if ((*as)[i].tg == tg) s = &(*as)[i];
    if (!s) { if (!pf_grow((void **)as, cas, *nas, sizeof **as)) return; s = &(*as)[(*nas)++]; memset(s, 0, sizeof *s); s->tg = tg; }
    for (int pass = 0; pass < 2; pass++) { for (int i = 0; i < s->n; i++) if (ip >= s->m[i].a && ip < s->m[i].b) { pf_sample(p, s->m[i].mod, ip - s->m[i].a + s->m[i].off, w); return; } if (!pass) pf_maps(p, s); }
    pf_sample(p, pf_mod(p, "[unknown]"), 0, w);
}
static int pf_ip(int tid, uint64_t *ip) {
    struct user_regs_struct r; struct iovec v = { &r, sizeof r }; if (ptrace(PTRACE_GETREGSET, tid, (void *)(uintptr_t)NT_PRSTATUS, &v) != 0) return 0;
#if defined(__x86_64__)
    *ip = r.rip; return 1;
#elif defined(__aarch64__)
    *ip = r.pc; return 1;
#else
    (void)ip; return 0;
#endif
}
static int pf_addthr(PfThr **t, int *n, int *c, int tid) { for (int i = 0; i < *n; i++) if ((*t)[i].tid == tid) return 1; if (!pf_grow((void **)t, c, *n, sizeof **t)) return 0; PfThr *x = &(*t)[(*n)++]; memset(x, 0, sizeof *x); x->tid = tid; x->tg = pf_tgid(tid); return 1; }
/* o amostrador. So espera pelos filhos deste programa (waitpid por numero): nao mexe nos outros filhos do katana */
static int pf_ptrace(PfProf *p, const char *cmd, double limit) {
    int go[2]; if (pipe(go) != 0) return pf_err("pipe: %s", strerror(errno));
    char *ec = pf_execcmd(cmd); const int of = open(p->out, O_WRONLY | O_TRUNC | O_CLOEXEC), dn = open("/dev/null", O_RDONLY | O_CLOEXEC); if (!ec || of < 0) { free(ec); if (of >= 0) close(of); if (dn >= 0) close(dn); close(go[0]); close(go[1]); return pf_err("cannot start the program"); }
    fflush(stdout); fflush(stderr); const pid_t pid = fork();
    if (pid == 0) {
        setsid(); char b; if (dn >= 0) dup2(dn, 0); dup2(of, 1); dup2(of, 2); close(go[1]); if (read(go[0], &b, 1) != 1) _exit(126);
        close(go[0]); execl("/bin/sh", "sh", "-c", ec, (char *)NULL); _exit(127);
    }
    free(ec); close(go[0]); close(of); if (dn >= 0) close(dn); if (pid < 0) { close(go[1]); return pf_err("fork: %s", strerror(errno)); }
    PF_KID(pid);
    if (ptrace(PTRACE_SEIZE, pid, 0, (void *)(uintptr_t)(PTRACE_O_TRACECLONE | PTRACE_O_TRACEFORK | PTRACE_O_TRACEVFORK | PTRACE_O_TRACEEXEC | PTRACE_O_EXITKILL)) != 0) { const int e = errno; close(go[1]); kill(pid, SIGKILL); waitpid(pid, NULL, 0); PF_KID(0); return pf_err("the system does not allow ptrace here (%s), so there is no way to sample the program", strerror(e)); }
    PfThr *t = NULL; int nt = 0, ct = 0, st = 0, root = 0; PfAs *as = NULL; int nas = 0, cas = 0; pf_addthr(&t, &nt, &ct, pid);
    struct sigaction sa, old; memset(&sa, 0, sizeof sa); sa.sa_handler = pf_onint; sigaction(SIGINT, &sa, &old); g_pf_int = 0;
    const double t0 = pf_now(); if (write(go[1], "g", 1) != 1) kill(pid, SIGKILL);
    close(go[1]); unsigned rng = (unsigned)pid * 2654435761u; int killed = 0; p->nthr = 1;
    while (nt) {
        const double now = pf_now(); if (!killed && (g_pf_int || now - t0 > limit)) { killed = 1; p->timedout = g_pf_int ? 2 : 1; kill(-pid, SIGKILL); for (int i = 0; i < nt; i++) kill(t[i].tg, SIGKILL); }
        for (int i = 0; i < nt; i++) if (!killed && !t[i].pend) {      /* gastou CPU desde a ultima amostra: pede para parar */
            const double c = pf_oncpu(t[i].tg, t[i].tid); if (c < 0) continue;
            if (c - t[i].cpu > 2e-5) { t[i].due = c - t[i].cpu; t[i].cpu = c; if (ptrace(PTRACE_INTERRUPT, t[i].tid, 0, 0) == 0) t[i].pend = 1; }
        }
        for (int spin = 0; spin < 60; spin++) {
            int pend = 0, got = 0;
            for (int i = 0; i < nt; i++) {
                int s; const pid_t w = waitpid(t[i].tid, &s, WNOHANG | __WALL); if (w == 0) { pend |= t[i].pend; continue; }
                if (w < 0 && errno == EINTR) continue;
                got = 1; const int tid = t[i].tid;
                if (w < 0 || WIFEXITED(s) || WIFSIGNALED(s)) { if (tid == pid && w > 0) { st = s; root = 1; } t[i--] = t[--nt]; continue; }
                const int sg = WSTOPSIG(s), ev = s >> 16, was = t[i].pend;
                t[i].pend = 0;      /* qualquer parada consome o PTRACE_INTERRUPT: uma que chegue antes (exec, sinal) nao deixa a thread esperando para sempre */
                if (ev == PTRACE_EVENT_CLONE || ev == PTRACE_EVENT_FORK || ev == PTRACE_EVENT_VFORK) { unsigned long nw = 0; if (ptrace(PTRACE_GETEVENTMSG, tid, 0, &nw) == 0 && nw) { pf_addthr(&t, &nt, &ct, (int)nw); if (nt > p->nthr) p->nthr = nt; } ptrace(PTRACE_CONT, tid, 0, 0); }
                else if (ev == PTRACE_EVENT_EXEC) { for (int k = 0; k < nas; k++) if (as[k].tg == t[i].tg) as[k].n = 0; ptrace(PTRACE_CONT, tid, 0, 0); }
                else if (ev == PTRACE_EVENT_STOP) {
                    uint64_t ip; if (was && pf_ip(tid, &ip)) pf_hit_ip(p, &as, &nas, &cas, t[i].tg, ip, t[i].due);
                    if (sg == SIGSTOP || sg == SIGTSTP || sg == SIGTTIN || sg == SIGTTOU) ptrace(PTRACE_LISTEN, tid, 0, 0); else ptrace(PTRACE_CONT, tid, 0, 0);
                } else ptrace(PTRACE_CONT, tid, 0, (void *)(uintptr_t)(sg == SIGTRAP ? 0 : sg));
            }
            if (!nt || (!pend && !got)) break;
            if (!got) usleep(20);
        }
        rng = rng * 1664525u + 1013904223u; if (nt) usleep(600 + rng % 800);      /* passo irregular: nao entra em fase com o programa */
    }
    p->wall = pf_now() - t0; sigaction(SIGINT, &old, NULL); if (!root) waitpid(pid, &st, WNOHANG); PF_KID(0);
    p->rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    for (int i = 0; i < nas; i++) free(as[i].m);
    free(as); free(t); return 1;
}
static int pf_paranoid(void) { FILE *f = fopen("/proc/sys/kernel/perf_event_paranoid", "r"); int v = 99; if (f) { if (fscanf(f, "%d", &v) != 1) v = 99; fclose(f); } return v; }
static int pf_perfok(char *why, size_t cap) {
    why[0] = 0; const char *e = getenv("KATANA_PERF_BACKEND"); if (e && !strcmp(e, "ptrace")) { snprintf(why, cap, "KATANA_PERF_BACKEND=ptrace"); return 0; }
    if (!pf_which("perf")) { snprintf(why, cap, "the perf program is not installed"); return 0; }
    const int p = pf_paranoid(); if (p > 2 && geteuid() != 0 && !(e && !strcmp(e, "perf"))) { snprintf(why, cap, "the system denies perf to normal users (kernel.perf_event_paranoid=%d; \"sudo sysctl kernel.perf_event_paranoid=2\" allows it until the next boot)", p); return 0; }
    return 1;
}
static int pf_perfrec(PfProf *p, const char *cmd, double limit) {
    char d[300], qd[340], qo[340]; if (!pf_tmp(d, sizeof d)) return 0;
    char *ec = pf_execcmd(cmd); const size_t k = (ec ? strlen(ec) : 0) * 5 + 2000; char *c = (char *)malloc(k), *q = (char *)malloc(k); int rc = -1, ok = 0; pf_q(d, qd, sizeof qd); pf_q(p->out, qo, sizeof qo);
    if (ec && c && q && pf_q(ec, q, k)) {
        const double t0 = pf_now(); snprintf(c, k, "perf record -q -e cycles:u -F 1999 -o %s -- timeout -s KILL %.0f sh -c %s >%s 2>&1 </dev/null", qd, limit, q, qo);
        char *o = PF_SH(c, (int)limit + 20, 65536, &rc); free(o); p->wall = pf_now() - t0; p->rc = rc; p->timedout = rc == 137;
        snprintf(c, k, "perf script -i %s -F ip,dso,dsoff 2>/dev/null", qd); int r2 = -1; o = PF_SH(c, 120, (size_t)96 << 20, &r2);
        for (char *l = o, *nx; l && *l; l = nx) {      /* "    55d0c7a1 (/caminho/prog+0x11d3)": deslocamento no arquivo */
            nx = strchr(l, '\n'); if (nx) *nx++ = 0;
            char *b = strchr(l, '('), *e = strrchr(l, ')'); if (!b || !e || e < b) continue;
            *e = 0; char *x = strstr(b, "+0x"); for (char *z = x; z; z = strstr(z + 1, "+0x")) x = z;
            const uint64_t off = x ? strtoull(x + 3, NULL, 16) : 0; if (x) *x = 0; pf_sample(p, pf_mod(p, b + 1), off, 1); ok = 1;
        }
        free(o);
    }
    free(ec); free(c); free(q); unlink(d); char old[320]; snprintf(old, sizeof old, "%s.old", d); unlink(old); return ok;
}
static int pf_hotcmp(const void *a, const void *b) { const PfHot *x = (const PfHot *)a, *y = (const PfHot *)b; return x->w < y->w ? 1 : x->w > y->w ? -1 : x->off < y->off ? -1 : x->off > y->off; }
/* deslocamento no arquivo -> endereco do ELF */
static int pf_off2va(const char *path, PfHot *h, int n, int mod) {
    FILE *f = fopen(path, "rb"); Elf64_Ehdr e; if (!f) return 0;
    if (fread(&e, sizeof e, 1, f) != 1 || memcmp(e.e_ident, ELFMAG, 4) || e.e_ident[4] != ELFCLASS64 || e.e_phentsize != sizeof(Elf64_Phdr) || e.e_phnum > 200) { fclose(f); return 0; }
    Elf64_Phdr ph[200]; if (fseek(f, (long)e.e_phoff, SEEK_SET) != 0 || fread(ph, sizeof *ph, e.e_phnum, f) != e.e_phnum) { fclose(f); return 0; }
    fclose(f); for (int i = 0; i < n; i++) if (h[i].mod == mod) { h[i].va = h[i].off; for (int k = 0; k < e.e_phnum; k++) if (ph[k].p_type == PT_LOAD && h[i].off >= ph[k].p_offset && h[i].off < ph[k].p_offset + ph[k].p_filesz) h[i].va = h[i].off - ph[k].p_offset + ph[k].p_vaddr; }
    return 1;
}
static void pf_symbolize(PfProf *p) {
    qsort(p->h, (size_t)p->nh, sizeof *p->h, pf_hotcmp); free(p->ht); p->ht = NULL; p->cht = 0; const int have = pf_which("addr2line"); if (!have) snprintf(p->note + strlen(p->note), sizeof p->note - strlen(p->note), " addr2line (package binutils) is missing: addresses only.");
    const int top = p->nh < 6000 ? p->nh : 6000;
    for (int m = 0; m < p->nm; m++) {
        const char *path = p->m[m].path; for (int i = 0; i < p->nh; i++) if (p->h[i].mod == m) snprintf(p->h[i].fn, sizeof p->h[i].fn, "%s", *path == '[' ? path : "?");
        if (*path != '/' || !pf_off2va(path, p->h, p->nh, m) || !have) continue;
        char t[300], qt[340], qp[1300], cmd[1900]; if (!pf_tmp(t, sizeof t)) return;
        FILE *f = fopen(t, "w"); int any = 0; if (f) { for (int i = 0; i < top; i++) if (p->h[i].mod == m) { fprintf(f, "0x%llx\n", (unsigned long long)p->h[i].va); any = 1; } fclose(f); }
        char *o = NULL; int rc = -1; if (any && pf_q(t, qt, sizeof qt) && pf_q(path, qp, sizeof qp)) { snprintf(cmd, sizeof cmd, "addr2line -a -f -i -C -e %s <%s 2>/dev/null", qp, qt); o = PF_SH(cmd, 120, (size_t)64 << 20, &rc); }
        unlink(t); int i = -1, first = 0; char fn[200] = "";
        for (char *l = o, *nx; l && *l; l = nx) {
            nx = strchr(l, '\n'); if (nx) *nx++ = 0;
            if (l[0] == '0' && l[1] == 'x') { for (i++; i < top && p->h[i].mod != m; i++) ; if (i >= top) break; first = 1; continue; }
            if (i < 0) continue;
            PfHot *h = &p->h[i]; snprintf(fn, sizeof fn, "%s", l); if (!nx) break;
            l = nx; nx = strchr(l, '\n'); if (nx) *nx++ = 0;      /* arquivo:linha */
            if (first) { char *d = strstr(l, " (disc"); if (d) *d = 0; char *c = strrchr(l, ':'); if (c && isdigit((unsigned char)c[1]) && strncmp(l, "??", 2)) { h->line = atoi(c + 1); *c = 0; snprintf(h->file, sizeof h->file, "%s", l); } snprintf(h->in, sizeof h->in, "%.119s", fn); first = 0; }
            if (strcmp(fn, "??")) snprintf(h->fn, sizeof h->fn, "%.159s", fn);      /* a ultima da pilha de embutidas e a funcao de verdade */
        }
        free(o);
    }
}
typedef struct { char k[480]; double w; int n, i; } PfAgg;
static int pf_aggcmp(const void *a, const void *b) { const PfAgg *x = (const PfAgg *)a, *y = (const PfAgg *)b; return x->w < y->w ? 1 : x->w > y->w ? -1 : strcmp(x->k, y->k); }
static PfAgg *pf_agg(const PfProf *p, int lines, int *n) {
    PfAgg *a = NULL; int c = 0; *n = 0;
    for (int i = 0; i < p->nh; i++) {
        const PfHot *h = &p->h[i]; char k[480]; if (lines) { if (!h->line) continue; snprintf(k, sizeof k, "%s:%d", h->file, h->line); } else if (*h->fn == '?') snprintf(k, sizeof k, "(no name)\t%d", h->mod); else snprintf(k, sizeof k, "%s\t%d", h->fn, h->mod);
        int j = 0; while (j < *n && strcmp(a[j].k, k)) j++;
        if (j == *n) { if (*n >= 4000) continue; if (!pf_grow((void **)&a, &c, *n, sizeof *a)) return a; memset(&a[j], 0, sizeof *a); snprintf(a[j].k, sizeof a[j].k, "%s", k); a[j].i = i; (*n)++; }
        a[j].w += h->w; a[j].n += h->n;
    }
    if (a) qsort(a, (size_t)*n, sizeof *a, pf_aggcmp);
    return a;
}
static double pf_pm(double w, const PfProf *p) { const double q = w / p->total; return 196 * sqrt(q * (1 - q) / (double)p->samples); }      /* 95%, em pontos: amostragem simples */
static int pf_profile(const PfReq *r, const PfCpu *c, PfOut *o) {
    if (!r->command || !*r->command) return pf_err("command is missing: the program to run, with its arguments (build it with -g so that samples get line numbers)");
    PfProf p; memset(&p, 0, sizeof p); if (!pf_tmp(p.out, sizeof p.out)) return 0;
    const double lim = r->seconds > 0 ? (double)(r->seconds > 300 ? 300 : r->seconds) : 30; char why[300]; int ok = 0;
    if (pf_perfok(why, sizeof why)) { ok = pf_perfrec(&p, r->command, lim); p.backend = "perf, user-mode cycles"; if (!ok) { snprintf(why, sizeof why, "perf recorded no samples"); char keep[300]; memcpy(keep, p.out, sizeof keep); p.out[0] = 0; pf_prof_free(&p); memcpy(p.out, keep, sizeof keep); } }
    if (!ok) { if (!pf_ptrace(&p, r->command, lim)) { pf_prof_free(&p); return 0; } p.backend = "katana's own sampler, about one sample per ms of CPU"; }
    if (p.rc == 127 || p.rc == 126) { pf_p(o, "error: the program could not be run (exit code %d)\n", p.rc); pf_tail(p.out, o, "Its output:"); pf_prof_free(&p); return 1; }
    pf_p(o, "PROFILE (measured) of: %s\nSampling: %s", r->command, p.backend); if (!ok) pf_p(o, " (%s)", why);
    pf_p(o, "\n%ld samples, %.2f s of wall time", p.samples, p.wall); if (!ok) pf_p(o, ", %.2f s of CPU seen", p.total); pf_p(o, ", exit code %d%s\n", p.rc, p.timedout == 2 ? " (interrupted: the profile covers the part that ran)" : p.timedout ? " (stopped at the time limit, seconds=: the profile covers the part that ran)" : ""); pf_loadnote(o);
    if (p.rc && !p.timedout) pf_tail(p.out, o, "The program failed. End of its output:");
    if (p.samples < 20) { pf_p(o, "Too few samples to say anything: the program used too little CPU. Give it more work (a larger input, or repeat the hot function in a loop).\n"); if (!p.samples) { pf_prof_free(&p); return 1; } }
    pf_symbolize(&p); if (*p.note) pf_p(o, "Note:%s\n", p.note);
    int nf, nl; PfAgg *f = pf_agg(&p, 0, &nf), *l = pf_agg(&p, 1, &nl); const int top = r->limit > 0 ? (int)r->limit : 12;
    pf_p(o, "\nBy function (share of the CPU time, +- the 95%% sampling error in points):\n");
    for (int i = 0; i < nf && i < top; i++) { if (f[i].w < p.total * .002) break; char *t = strchr(f[i].k, '\t'); const int m = t ? atoi(t + 1) : 0; if (t) *t = 0; pf_p(o, "  %5.1f%% +-%4.1f  %s  [%s]\n", 100 * f[i].w / p.total, pf_pm(f[i].w, &p), f[i].k, pf_base(p.m[m].path)); }
    if (nl) { pf_p(o, "\nBy source line:\n"); for (int i = 0; i < nl && i < top; i++) { if (l[i].w < p.total * .005) break; const PfHot *h = &p.h[l[i].i]; pf_p(o, "  %5.1f%% +-%4.1f  %s:%d  %.100s\n", 100 * l[i].w / p.total, pf_pm(l[i].w, &p), pf_base(h->file), h->line, pf_srcline(h->file, h->line)); } }
    else pf_p(o, "\nNo line numbers: build the program with -g (it does not change the generated code).\n");
    /* a funcao mais quente que tem codigo num arquivo: instrucoes com amostras, laco quente e achados */
    int bi = -1; for (int i = 0; i < nf && i < 3 && bi < 0; i++) if (*f[i].k != '(' && *f[i].k != '[') { const PfHot *h = &p.h[f[i].i]; if (*p.m[h->mod].path == '/') bi = i; }
    if (bi >= 0 && pf_which("objdump")) {
        const PfHot *z = &p.h[f[bi].i]; uint64_t lo = UINT64_MAX, hi = 0; for (int i = 0; i < p.nh; i++) if (p.h[i].mod == z->mod && !strcmp(p.h[i].fn, z->fn)) { if (p.h[i].va < lo) lo = p.h[i].va; if (p.h[i].va > hi) hi = p.h[i].va; }
        if (hi - lo > 1 << 18) { lo = z->va > 1 << 16 ? z->va - (1 << 16) : 0; hi = z->va + (1 << 16); }
        PfAsm a; memset(&a, 0, sizeof a); a.mainf = -1; a.bin = 1; char q[1300]; pf_q(p.m[z->mod].path, q, sizeof q); int isa = 0; pf_elf(p.m[z->mod].path, &isa); a.isa = isa == 1;
        /* recua um pouco para pegar o inicio do laco: o objdump alinha pelo simbolo quando ele existe */
        char sym[700]; snprintf(sym, sizeof sym, "%s", z->fn); char qs[800]; const int cname = strspn(sym, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.") == strlen(sym) && pf_q(sym, qs, sizeof qs);
        if (cname) snprintf(a.cmd, sizeof a.cmd, "objdump -d -l --no-show-raw-insn%s --disassemble=%.300s %.900s", a.isa ? "" : " -M intel", qs, q); else snprintf(a.cmd, sizeof a.cmd, "objdump -d -l --no-show-raw-insn%s --start-address=0x%llx --stop-address=0x%llx %.900s", a.isa ? "" : " -M intel", (unsigned long long)lo, (unsigned long long)hi + 64, q);
        if ((a.buf = pf_ccrun(a.cmd, 0)) && pf_parse_dump(&a) && a.n) {
            for (int i = 0; i < a.nfile; i++) if (z->line && !strcmp(pf_base(a.file[i]), pf_base(z->file))) a.mainf = i;
            pf_loops(&a); double *w = (double *)calloc((size_t)a.n, sizeof *w);
            if (w) {
                for (int i = 0; i < p.nh; i++) if (p.h[i].mod == z->mod && p.h[i].w > 0) { int x = 0, y = a.n; while (x < y) { const int m = (x + y) / 2; if (a.v[m].addr < p.h[i].va) x = m + 1; else y = m; } if (x < a.n && a.v[x].addr == p.h[i].va) w[x] += p.h[i].w; }
                pf_p(o, "\nHottest instructions of %s (a sample lands on the instruction that was waiting to finish, often one after the slow one):\n", z->fn);
                for (int k = 0; k < 10; k++) { int b = 0; for (int i = 1; i < a.n; i++) if (w[i] > w[b]) b = i; if (w[b] < p.total * .01) break; pf_p(o, "  %5.1f%%  %llx  line %d  %s\n", 100 * w[b] / p.total, (unsigned long long)a.v[b].addr, a.v[b].line, a.v[b].t); w[b] = -w[b]; }
                for (int i = 0; i < a.n; i++) if (w[i] < 0) w[i] = -w[i];
                int bl = -1; double bw = 0; for (int i = 0; i < a.nlp; i++) if (a.lp[i].inner) { double s = 0; for (int k = a.lp[i].a; k <= a.lp[i].b; k++) s += w[k]; if (s > bw) { bw = s; bl = i; } }
                if (bl >= 0 && bw > .1 * p.total) {
                    pf_p(o, "\nHottest loop: %.1f%% of the CPU time (measured). ", 100 * bw / p.total);
                    if (c && c->isa == a.isa) { pf_p(o, "What limits it, by the cost tables (%s; an ESTIMATE, with all data in L1 and no wrong branch):\n", pf_src(c)); pf_loop_show(&a, &a.lp[bl], c, 0, o); } else pf_p(o, "\n");
                    PfHits *h = (PfHits *)calloc(1, sizeof *h); if (h) {
                        PfAsm one = a; one.lp = &a.lp[bl]; one.nlp = 1; pf_smell_asm(&one, NULL, c && c->isa == a.isa ? c : NULL, h);
                        PfText tx; if (z->line && (!strcmp(pf_ext(z->file), "c") || pf_iscpp(z->file)) && pf_text_load(&tx, z->file)) { PfHits *g = (PfHits *)calloc(1, sizeof *g); if (g) { pf_smell_src(&tx, g); for (int i = 0; i < g->n; i++) if (h->n < 80 && a.lp[bl].l0 && g->v[i].line <= a.lp[bl].l1 && g->v[i].l1 >= a.lp[bl].l0) h->v[h->n++] = g->v[i]; free(g); } pf_text_free(&tx); }
                        if (h->n) { pf_p(o, "\nCostly patterns in that loop:"); pf_hits_show(h, z->line ? z->file : p.m[z->mod].path, NULL, 0, 6, o); } free(h);
                    }
                }
                free(w);
            }
        }
        pf_asm_free(&a);
    }
    pf_p(o, "\nNext: change one thing, keep the old build, and measure both with action=compare.\n");
    free(f); free(l); pf_prof_free(&p); return 1;
}
/* contadores: perf stat; sem permissao, so o que o sistema conta por processo */
static int pf_counters(const PfReq *r, PfOut *o) {
    if (!r->command || !*r->command) return pf_err("command is missing: the program to run");
    char why[300]; const int lim = r->seconds > 0 ? (int)(r->seconds > 300 ? 300 : r->seconds) : 60;
    if (pf_perfok(why, sizeof why)) {
        char t[300], qt[340]; if (!pf_tmp(t, sizeof t)) return 0; pf_q(t, qt, sizeof qt); char *ec = pf_execcmd(r->command); const size_t k = (ec ? strlen(ec) : 0) * 5 + 900; char *c = (char *)malloc(k), *q = (char *)malloc(k); int rc = -1; char *out = NULL;
        if (ec && c && q && pf_q(ec, q, k)) { snprintf(c, k, "perf stat -x, -o %s -e cycles:u,instructions:u,branches:u,branch-misses:u,cache-references:u,cache-misses:u,L1-dcache-loads:u,L1-dcache-load-misses:u -- sh -c %s </dev/null", qt, q); out = PF_SH(c, lim, 4000, &rc); }
        size_t n = 0; char *s = pf_slurp(t, 65536, &n); unlink(t); double v[8]; for (int i = 0; i < 8; i++) v[i] = -1; static const char *const nm[] = {"cycles", "instructions", "branches", "branch-misses", "cache-references", "cache-misses", "L1-dcache-loads", "L1-dcache-load-misses"}; int any = 0;
        for (char *l = s, *nx; l && *l; l = nx) { nx = strchr(l, '\n'); if (nx) *nx++ = 0; if (!isdigit((unsigned char)*l)) continue; const double x = strtod(l, NULL); const char *e = strchr(l, ','); if (!e || !(e = strchr(e + 1, ','))) continue; for (int i = 0; i < 8; i++) { const size_t z = strlen(nm[i]); if (!strncmp(e + 1, nm[i], z) && (e[1 + z] == ':' || e[1 + z] == ',')) { v[i] = x; any = 1; } } }
        free(ec); free(c); free(q); free(out); free(s);
        if (any) {
            pf_p(o, "COUNTERS (measured by perf stat, user mode) of: %s\nexit code %d\n", r->command, rc); for (int i = 0; i < 8; i++) if (v[i] >= 0) pf_p(o, "  %-22s %.0f\n", nm[i], v[i]); else pf_p(o, "  %-22s not available on this processor\n", nm[i]);
            if (v[0] > 0 && v[1] >= 0) pf_p(o, "instructions per cycle: %.2f\n", v[1] / v[0]); if (v[2] > 0 && v[3] >= 0) pf_p(o, "wrong branches: %.2f%% of the branches, %.2f per 1000 instructions\n", 100 * v[3] / v[2], v[1] > 0 ? 1000 * v[3] / v[1] : 0.0); if (v[6] > 0 && v[7] >= 0) pf_p(o, "L1 data misses: %.2f%% of the loads\n", 100 * v[7] / v[6]); if (v[4] > 0 && v[5] >= 0) pf_p(o, "last-level misses: %.2f%% of the references to it\n", 100 * v[5] / v[4]);
            return 1;
        }
        snprintf(why, sizeof why, "perf returned no counter (a virtual machine often has none)");
    }
    double w, u, sy; int rc; struct rusage ru; char t[300]; if (!pf_tmp(t, sizeof t)) return 0;
    const int ok = pf_run1(r->command, t, lim, &w, &u, &sy, &rc, &ru); if (!ok) { unlink(t); return 0; }
    pf_p(o, "COUNTERS (measured) of: %s\nNo hardware counters: %s. What the system counts for each process:\n  exit code %d\n  wall time %.3f s, user %.3f s, system %.3f s\n  peak memory %ld KB\n  page faults %ld without disk, %ld with disk\n  gave up the CPU %ld times, lost it %ld times\n", r->command, why, rc, w, u, sy, ru.ru_maxrss, ru.ru_minflt, ru.ru_majflt, ru.ru_nvcsw, ru.ru_nivcsw); pf_loadnote(o);
    if (rc) pf_tail(t, o, "End of its output:");
    unlink(t); pf_p(o, "Cycles, instructions, branch and cache misses need the counters; they are not estimated here.\n"); return 1;
}
#else
static int pf_profile(const PfReq *r, const PfCpu *c, PfOut *o) { (void)r; (void)c; (void)o; return pf_err("profile works only on Linux"); }
static int pf_counters(const PfReq *r, PfOut *o) { (void)r; (void)o; return pf_err("counters works only on Linux"); }
#endif
