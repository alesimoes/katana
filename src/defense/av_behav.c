/* ---------- defense/av_behav.c: deteccao por comportamento, so leitura (op=behavior e op=changes) ----------
 * Nada depende de assinatura: o que conta e de onde o programa roda, quem o abriu, o que ele tem aberto, com quem fala e o que mudou no disco.
 * Le /proc duas vezes com um intervalo, para medir processador e ver conexoes curtas. Nenhum processo e parado nem alterado. Um sinal e uma
 * pergunta: programa legitimo tambem tem um ou outro. Sem administrador, os processos dos outros usuarios aparecem so em parte. */
#ifdef __linux__
#include <signal.h>
typedef struct { int pid, ppid, uid, shell, server, jit, browser, seen, nc, targets, syn, tcp0, tcp1, ports[4], np; char *exe, *cmd, comm[32]; unsigned long long cpu0, cpu1; uint32_t tgt[64]; char peer[4][60]; AvRes *r; } AvProc;
typedef struct { unsigned long ino; int st, rport, lport, pub; uint32_t h; char peer[60]; } AvSock;
typedef struct { AvProc *p; int n, cap; AvSock *k; int nk, ck; unsigned long pk[256]; int npk; long hidden_fd; } AvBh;
static char *av_proc_text(int pid, const char *what, size_t max, size_t *n) { char p[64]; snprintf(p, sizeof p, "/proc/%d/%s", pid, what); size_t k = 0; char *t = (char *)av_slurp(p, max, &k, NULL); if (n) *n = k; return t; }
static int av_name_in(const char *b, const char *list) { const size_t l = strlen(b); for (const char *p = list; *p; ) { const size_t k = strcspn(p, "|"); if (k && p[k - 1] == '*' ? !strncmp(b, p, k - 1) : k == l && !strncmp(b, p, k)) return 1; p += k; if (*p) p++; } return 0; }
#define AVB_SHELL "sh|bash|dash|zsh|ksh|ash|busybox|fish"
#define AVB_INTERP "python*|perl*|ruby*|php*|node|lua*|pwsh"
#define AVB_SERVER "nginx|apache2|httpd|php-fpm*|lighttpd|caddy|postgres|mysqld|mariadbd|redis-server|valkey-server|memcached|mongod|tomcat*|named|vsftpd|proftpd|smbd|exim4|master"
#define AVB_DOC "soffice.bin|oosplash|evince|okular|xreader|atril|acroread|FoxitReader|thunderbird*|eog|vlc|mpv"
#define AVB_BROWSER "chrome|chromium*|firefox*|brave*|msedge|vivaldi*|opera|librewolf|zen*|thunderbird*"
/* nome do programa sem a pasta nem " (deleted)" */
static const char *av_exe_name(const char *x, char *o, size_t cap) { snprintf(o, cap, "%s", av_basename(x)); char *d = strstr(o, " (deleted)"); if (d) *d = 0; return o; }
static AvProc *av_bh_find(AvBh *b, int pid) { int lo = 0, hi = b->n - 1; while (lo <= hi) { const int m = (lo + hi) / 2; if (b->p[m].pid == pid) return &b->p[m]; if (b->p[m].pid < pid) lo = m + 1; else hi = m - 1; } return NULL; }
static int av_bh_cmp(const void *a, const void *b) { return ((const AvProc *)a)->pid - ((const AvProc *)b)->pid; }
static int av_bh_stat(int pid, int *ppid, unsigned long long *cpu, char *comm) {
    char *t = av_proc_text(pid, "stat", 1023, NULL); if (!t) return 0;
    char *a = strchr(t, '('), *e = strrchr(t, ')'); unsigned long long u = 0, s = 0; int pp = 0, ok = 0; if (a && e && e > a) { if (comm) snprintf(comm, 32, "%.*s", (int)(e - a - 1 < 31 ? e - a - 1 : 31), a + 1); ok = sscanf(e + 2, "%*c %d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu", &pp, &u, &s) == 3; }
    if (ppid) *ppid = pp;
    *cpu = u + s; free(t); return ok;
}
static void av_bh_procs(AvBh *b) {
    DIR *d = opendir("/proc"); if (!d) return;
    for (struct dirent *e; (e = readdir(d)); ) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        AvProc v = {.pid = atoi(e->d_name)}; if (!av_bh_stat(v.pid, &v.ppid, &v.cpu0, v.comm)) continue;
        char p[64], x[4200]; struct stat st; snprintf(p, sizeof p, "/proc/%d", v.pid); v.uid = stat(p, &st) == 0 ? (int)st.st_uid : -1;
        snprintf(p, sizeof p, "/proc/%d/exe", v.pid); const ssize_t k = readlink(p, x, sizeof x - 1); if (k > 0) { x[k] = 0; v.exe = strdup(x); }
        size_t n; char *t = av_proc_text(v.pid, "cmdline", 4000, &n); if (t) { for (size_t i = 0; i + 1 < n; i++) if (!t[i]) t[i] = ' '; v.cmd = strdup(t); free(t); }
        if (b->n == b->cap) { const int c = b->cap ? b->cap * 2 : 512; AvProc *q = realloc(b->p, (size_t)c * sizeof *q); if (!q) { free(v.exe); free(v.cmd); break; } b->p = q; b->cap = c; }
        v.r = calloc(1, sizeof *v.r); if (!v.r) break;
        char nb[256]; const char *nm = v.exe ? av_exe_name(v.exe, nb, sizeof nb) : v.comm; v.shell = av_name_in(nm, AVB_SHELL) ? 2 : av_name_in(nm, AVB_INTERP) ? 1 : 0; v.server = av_name_in(nm, AVB_SERVER) || av_name_in(v.comm, AVB_SERVER); v.browser = av_name_in(nm, AVB_BROWSER);
        b->p[b->n++] = v;
    }
    closedir(d); if (b->n) qsort(b->p, (size_t)b->n, sizeof *b->p, av_bh_cmp);
}
/* endereco de /proc/net/tcp[6] -> texto; 1 = publico */
static int av_bh_addr(const char *hex, char *o, size_t cap, uint32_t *h) {
    const size_t l = strcspn(hex, ":"); unsigned w[4] = {0}; uint8_t a[4];
    if (l == 8) { if (sscanf(hex, "%8X", &w[0]) != 1) return 0; } else if (l == 32) { if (sscanf(hex, "%8X%8X%8X%8X", &w[0], &w[1], &w[2], &w[3]) != 4) return 0; } else return 0;
    *h = w[0] ^ w[1] * 31u ^ w[2] * 17u ^ w[3] * 131u;
    if (l == 32 && !(w[0] == 0 && w[1] == 0 && w[2] == 0xFFFF0000u)) {
        int k = 0; for (int i = 0; i < 4; i++) k += snprintf(o + k, cap - (size_t)k, "%s%x:%x", i ? ":" : "", (w[i] & 0xFF) << 8 | (w[i] >> 8 & 0xFF), (w[i] >> 16 & 0xFF) << 8 | w[i] >> 24);
        const unsigned b0 = w[0] & 0xFF; return !(b0 == 0xFE || b0 == 0xFC || b0 == 0xFD || (!w[0] && !w[1] && !w[2]));
    }
    const unsigned v = l == 32 ? w[3] : w[0]; for (int i = 0; i < 4; i++) a[i] = (uint8_t)(v >> 8 * i);
    snprintf(o, cap, "%u.%u.%u.%u", a[0], a[1], a[2], a[3]); return !(a[0] == 10 || a[0] == 127 || a[0] == 0 || (a[0] == 172 && a[1] >= 16 && a[1] < 32) || (a[0] == 192 && a[1] == 168) || (a[0] == 169 && a[1] == 254) || (a[0] == 100 && a[1] >= 64 && a[1] < 128));
}
static void av_bh_socks(AvBh *b) {
    static const char *const F[] = {"/proc/net/tcp", "/proc/net/tcp6"}; b->nk = 0;
    for (int f = 0; f < 2; f++) {
        FILE *h = fopen(F[f], "r"); char l[400]; if (!h) continue;
        while (fgets(l, sizeof l, h) && b->nk < 100000) {
            char la[40], ra[40]; unsigned lp, rp, st; unsigned long ino; if (sscanf(l, " %*d: %39[0-9A-Fa-f]:%X %39[0-9A-Fa-f]:%X %X %*s %*s %*s %*s %*s %lu", la, &lp, ra, &rp, &st, &ino) != 6 || !ino) continue;
            if (b->nk == b->ck) { const int c = b->ck ? b->ck * 2 : 512; AvSock *q = realloc(b->k, (size_t)c * sizeof *q); if (!q) break; b->k = q; b->ck = c; }
            AvSock *s = &b->k[b->nk]; memset(s, 0, sizeof *s); s->ino = ino; s->st = (int)st; s->rport = (int)rp; s->lport = (int)lp; char t[50]; s->pub = av_bh_addr(ra, s->peer, sizeof s->peer - 8, &s->h); snprintf(t, sizeof t, ":%u", rp); strcat(s->peer, t); b->nk++;
        }
        fclose(h);
    }
}
static const AvSock *av_bh_sock(const AvBh *b, unsigned long ino) { for (int i = 0; i < b->nk; i++) if (b->k[i].ino == ino) return &b->k[i]; return NULL; }
static int av_mine_port(int p) { static const int M[] = {3333, 4444, 5555, 6666, 7777, 9999, 14433, 14444, 45560, 45700, 0}; for (int i = 0; M[i]; i++) if (M[i] == p) return 1; return 0; }
/* arquivos abertos de um processo: rede, teclado, cofres de senha do navegador, captura de pacotes */
static void av_bh_fds(AvBh *b, AvProc *v) {
    char p[80], x[1100]; snprintf(p, sizeof p, "/proc/%d/fd", v->pid); DIR *d = opendir(p); if (!d) { if (errno == EACCES) b->hidden_fd++; return; }
    char nb[256]; const char *nm = v->exe ? av_exe_name(v->exe, nb, sizeof nb) : v->comm; const int sysd = v->exe && (!strncmp(v->exe, "/usr/", 5) || !strncmp(v->exe, "/lib", 4) || !strncmp(v->exe, "/bin/", 5) || !strncmp(v->exe, "/sbin/", 6));
    int cnt = 0; for (struct dirent *e; (e = readdir(d)) && cnt < 5000; cnt++) {
        if (e->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "/proc/%d/fd/%.20s", v->pid, e->d_name); const ssize_t k = readlink(p, x, sizeof x - 1); if (k <= 0) continue;
        x[k] = 0; const int fd = atoi(e->d_name);
        if (!strncmp(x, "socket:[", 8)) {
            const unsigned long ino = strtoul(x + 8, NULL, 10); const AvSock *s = av_bh_sock(b, ino);
            for (int i = 0; i < b->npk; i++) if (b->pk[i] == ino && !av_name_in(nm, "NetworkManager|dhclient|dhcpcd|wpa_supplicant|systemd-network*|iwd|avahi-daemon|lldpd|tcpdump|dumpcap|wireshark|suricata|snort")) av_hit(v->r, 25, 0, "packet-capture", "reads every packet of the network card [T1040]");
            if (!s) continue;
            if (fd == 0) v->tcp0 = 1;
            if (fd == 1) v->tcp1 = 1;
            if (s->st == 10) continue;
            v->nc++; if (s->st == 2) v->syn++;
            if (s->rport && s->st != 10) {
                int dup = 0; for (int i = 0; i < v->targets && i < 64; i++) dup |= v->tgt[i] == s->h;
                if (!dup) { if (v->targets < 64) v->tgt[v->targets] = s->h; if (s->pub && v->np < 4) { snprintf(v->peer[v->np], sizeof v->peer[0], "%s", s->peer); v->ports[v->np++] = s->rport; } v->targets++; }
                if (av_mine_port(s->rport) && s->pub && !v->browser) av_hit(v->r, 25, 0, "mining-port", "connected to %s, a port often used by coin mining pools [T1496.001]", s->peer);
            }
        }
        else if (!strncmp(x, "/dev/input/event", 16)) { if (!sysd) av_hit(v->r, 40, 0, "reads-keyboard", "has the keyboard or mouse device open (%s) and is not a program of the system [T1056.001]", x); else if (v->shell || !av_name_in(nm, "Xorg|gnome-shell|kwin*|systemd-logind|libinput*|acpid|sway|Hyprland|weston|mutter*|thermald|upowerd|triggerhappy|inputattach|keyd|input-remapper*|evtest")) av_hit(v->r, v->shell ? 40 : 8, 0, "reads-keyboard", "has the keyboard or mouse device open (%s) [T1056.001]", x); }
        else if (!v->browser && (strstr(x, av_un("/Login D~ata")) || strstr(x, av_un("/key4.d~b")) || strstr(x, av_un("/logins.js~on")) || strstr(x, av_un("/cookies.sql~ite")) || (strstr(x, "/Cookies") && strstr(x, "/.config/")))) av_hit(v->r, 50, 0, "opens-browser-passwords", "is not a browser and has open %s [T1555.003]", x);
        else if (strstr(x, "/etc/shadow") || strstr(x, "/proc/kcore")) av_hit(v->r, 30, 0, "opens-secrets", "has open %s [T1003]", x);
        else if (!strncmp(x, "/proc/", 6) && strlen(x) > 4 && !strcmp(x + strlen(x) - 4, "/mem") && !av_name_in(nm, "gdb|lldb*|strace|perf|rr")) av_hit(v->r, 25, 0, "opens-memory", "has the memory of another process open: %s [T1055]", x);
    }
    closedir(d);
}
static void av_bh_maps(AvProc *v) {
    char p[64]; snprintf(p, sizeof p, "/proc/%d/maps", v->pid); FILE *f = fopen(p, "r"); if (!f) return;
    char l[1400]; int rwx = 0, n2 = 0;
    while (fgets(l, sizeof l, f) && n2++ < 60000) {
        char pr[8]; int at = 0; if (sscanf(l, "%*s %7s %*s %*s %*s %n", pr, &at) != 1 || !at) continue;
        if (pr[2] != 'x') continue;
        char *x = l + at; x[strcspn(x, "\n")] = 0;
        if (pr[1] == 'w' && !*x) rwx++;
        if (av_temp_path(x) && (!v->exe || strcmp(x, v->exe))) av_hit(v->r, strstr(x, "/#") ? 8 : 30, 0, "library-from-temp", "runs code of a file in a temporary folder: %s [T1574.006]", x);
        else if (!strncmp(x, "/memfd:", 7) && !strstr(x, "doublemapper") && !strstr(x, "libffi") && !strstr(x, "jit") && !strstr(x, "JIT") && strncmp(v->exe ? v->exe : "", "/memfd:", 7)) av_hit(v->r, 12, 0, "library-from-memory", "runs code of an object that exists only in memory: %s [T1620]", x);
    }
    fclose(f);
    if (rwx && !v->browser && v->shell != 1) av_hit(v->r, 6, 0, "writable-code-memory", "%d area(s) of memory writable and executable at once, with no file (language engines do it; injected code too) [T1055]", rwx);
}
static void av_bh_env(AvProc *v) {
    char p[64]; snprintf(p, sizeof p, "/proc/%d/environ", v->pid); struct stat st; const int fd = av_open(p, &st); if (fd < 0) return;
    static uint8_t b[65537]; const size_t n = av_read_n(fd, b, sizeof b - 1); b[n] = 0; close(fd);
    for (size_t i = 0; i < n; i += strlen((char *)b + i) + 1) { const char *e = (char *)b + i; if (!strncmp(e, "LD_PRELOAD=", 11) && e[11]) { const int bad = av_temp_path(e + 11) || strstr(e, "/dev/shm/") || strstr(e, "/tmp/"); av_hit(v->r, bad ? 45 : 8, 0, "preload", "a library was forced into it: %.160s [T1574.006]", e + 11); } }
}
static void av_bh_judge(AvBh *b, AvProc *v, double secs, long hz) {
    char nb[256], pb[256]; const char *x = v->exe ? v->exe : "", *nm = *x ? av_exe_name(x, nb, sizeof nb) : v->comm; AvRes *r = v->r;
    if (*x) av_exe_signs(r, x, v->cmd && *v->cmd ? v->cmd : " ");
    AvProc *q = av_bh_find(b, v->ppid);
    if (v->shell && q && q != v) {
        const char *pn = q->exe ? av_exe_name(q->exe, pb, sizeof pb) : q->comm;
        if (q->server) av_hit(r, v->shell == 2 ? 45 : 20, 0, "shell-from-server", "started by the server program %s: usual after a break-in by a site or database (some sites and jobs do it on purpose) [T1505.003, T1059]", pn);
        else if (av_name_in(pn, AVB_DOC)) av_hit(r, 40, 0, "shell-from-document", "started by %s, a program that shows documents [T1203, T1204.002]", pn);
    }
    if (v->shell && v->tcp0 && v->tcp1) av_hit(r, 65, 0, "shell-on-network", "its input and output are a network connection%s%s: someone types from outside [T1059.004]", v->np ? " with " : "", v->np ? v->peer[0] : "");
    if (*x && av_name_in(v->comm, "sshd|systemd|cron|crond|dbus-daemon|rsyslogd|udevd|systemd-*|kworker*|ksoftirqd*|kthreadd|init|agetty|login") && strncmp(x, "/usr/", 5) && strncmp(x, "/lib", 4) && strncmp(x, "/bin/", 5) && strncmp(x, "/sbin/", 6) && strncmp(x, "/nix/", 5) && strncmp(x, "/snap/", 6) && strncmp(x, "/gnu/", 5)) av_hit(r, 45, 0, "false-system-name", "has the name of a system program (%s) and runs from %s [T1036.005]", v->comm, x);
    if (v->cmd && *v->cmd) {      /* a linha de comando pelas regras de script; e o arquivo que o interpretador executa, nao qualquer caminho citado */
        AvRes *c = calloc(1, sizeof *c); if (c) { av_analyze(c, (const uint8_t *)v->cmd, strlen(v->cmd), "command", AVK_SCRIPT, 1); for (int i = 0; i < c->nf; i++) av_hit(r, c->f[i].pts, c->f[i].known, c->f[i].id, "command line: %s", c->f[i].txt); free(c); }
        const char *a = v->cmd + strcspn(v->cmd, " "); a += strspn(a, " "); char w[400]; snprintf(w, sizeof w, "%.*s", (int)strcspn(a, " "), a);
        if (v->shell && av_temp_path(w) && strncmp(w, "/run/", 5)) av_hit(r, 30, 0, "script-from-temp", "runs a script of a temporary folder: %s [T1059]", w);
    }
    if (v->targets > 40 && !v->browser) av_hit(r, v->syn * 2 > v->targets ? 50 : 15, 0, "many-targets", "%d different addresses at once, %d still without answer: scan or spread, or a program that shares files [T1046]", v->targets, v->syn);
    if (v->np && (av_temp_path(x) || !strncmp(x, "/memfd:", 7) || strstr(x, " (deleted)"))) av_hit(r, strstr(x, " (deleted)") && !av_temp_path(x) ? 8 : 25, 0, "odd-place-and-network", "runs from an odd place and talks to %s [T1071.001]", v->peer[0]);
    if (v->np && v->shell == 2) av_hit(r, 15, 0, "shell-with-network", "a shell with its own connection to %s", v->peer[0]);
    const double cpu = secs > 0 && hz > 0 && v->cpu1 >= v->cpu0 && v->seen ? 100.0 * (double)(v->cpu1 - v->cpu0) / (double)hz / secs : 0;
    if (cpu > 90) { av_hit(r, 0, 0, "processor", "using %.0f%% of a processor core now", cpu); if (r->pts >= 25) av_hit(r, 15, 0, "busy-and-odd", "uses the processor without pause and has other signs: possible mining [T1496.001]"); }
    char *t = av_proc_text(v->pid, "status", 8000, NULL), *k = t ? strstr(t, "TracerPid:") : NULL; if (k && atoi(k + 10) > 0) av_hit(r, 12, 0, "being-traced", "process %d controls it as a debugger does [T1055]", atoi(k + 10));
    free(t); (void)nm;
}
/* o que o nucleo mostra de um jeito e esconde de outro */
static void av_bh_hidden(AvOut *o, AvBh *b, int *sus) {
    char *mo = NULL; size_t n = 0; mo = (char *)av_slurp("/proc/self/mounts", 1 << 20, &n, NULL); int hp = 0; for (char *l = mo; l && *l; ) { char *e = strchr(l, '\n'); if (e) *e = 0; if (strstr(l, " /proc proc ") && strstr(l, "hidepid=") && !strstr(l, "hidepid=0") && !strstr(l, "hidepid=off")) hp = 1; l = e ? e + 1 : NULL; }
    free(mo); int found = 0, mx = b->n ? b->p[b->n - 1].pid : 0;
    if (hp) av_p(o, "hidden processes: not checked (this system shows each user only their own)\n");
    else {
        for (int pid = 2; pid < mx + 3000 && !av_late(); pid++) {
            if (av_bh_find(b, pid) || (kill(pid, 0) != 0 && errno != EPERM)) continue;      /* kill com sinal 0 so pergunta se existe */
            char *t = av_proc_text(pid, "status", 8000, NULL), *g = t ? strstr(t, "Tgid:") : NULL; const int tg = g ? atoi(g + 5) : -1; free(t);
            if (tg >= 0 && tg != pid) continue;      /* linha de execucao de um processo visivel */
            usleep(20000); if (kill(pid, 0) != 0 && errno != EPERM) continue;
            DIR *d = opendir("/proc"); int vis = 0; for (struct dirent *e; d && (e = readdir(d)); ) vis |= atoi(e->d_name) == pid; if (d) closedir(d);
            t = av_proc_text(pid, "status", 8000, NULL); g = t ? strstr(t, "Tgid:") : NULL; const int t2 = g ? atoi(g + 5) : -1; free(t);
            if (vis || (t2 >= 0 && t2 != pid) || (kill(pid, 0) != 0 && errno != EPERM)) continue;
            if (found++ < 10) av_p(o, "SUSPICIOUS: process %d exists but does not appear in the list: something hides it [T1014]\n", pid);
        }
        if (!found) av_p(o, "hidden processes: none found by comparing two ways of asking\n"); else *sus += found;
    }
    /* modulos: /sys/module com initstate = carregavel; tem de estar tambem em /proc/modules */
    char *pm = (char *)av_slurp("/proc/modules", 4 << 20, &n, NULL); DIR *d = opendir("/sys/module"); int hm = 0, nm = 0; if (pm && *pm) for (struct dirent *e; d && (e = readdir(d)); ) {
        if (e->d_name[0] == '.') continue;
        char p[400], w[300]; snprintf(p, sizeof p, "/sys/module/%.255s/initstate", e->d_name); if (access(p, F_OK) != 0) continue;
        nm++; snprintf(w, sizeof w, "%.255s ", e->d_name); int ok = 0; for (const char *q = pm; q && *q; ) { if (!strncmp(q, w, strlen(w))) { ok = 1; break; } q = strchr(q, '\n'); if (q) q++; }
        if (!ok) { usleep(50000); size_t m; char *p2 = (char *)av_slurp("/proc/modules", 4 << 20, &m, NULL); ok = access(p, F_OK) != 0 || (p2 && strstr(p2, w)); free(p2); }
        if (!ok) { hm++; (*sus)++; av_p(o, "SUSPICIOUS: kernel module %s is loaded and is not in the list of modules [T1014, T1547.006]\n", AV_CLEAN(e->d_name)); }
    }
    if (d) closedir(d);
    if (!hm) av_p(o, "hidden kernel modules: none (%d compared)\n", nm);
    char ot[600] = ""; int no = 0; for (char *l = pm; l && *l; ) { char *e = strchr(l, '\n'); if (e) *e = 0; const char *tf = strrchr(l, '('); if (tf && (strchr(tf, 'O') || strchr(tf, 'E') || strchr(tf, 'F'))) { const size_t k = strlen(ot); if (no++ < 20 && k + 60 < sizeof ot) snprintf(ot + k, sizeof ot - k, "%s%.*s %s", k ? ", " : "", (int)strcspn(l, " "), l, tf); } l = e ? e + 1 : NULL; }
    if (no) av_p(o, "kernel modules from outside the system (O), without signature (E) or forced (F): %s. Normal for video and virtual machine drivers; ask about the others.\n", AV_CLEAN(ot));
    free(pm);
}
static int av_op_behavior(AvOut *o, int seconds, int all) {
    if (!av_rules_init()) return av_err(o, "%s", g_avr.err);
    if (seconds < 1 || seconds > 120) seconds = 3;
    AvBh b = {0}; g_av_deadline = av_now() + seconds + 60; const double t0 = av_now(); const long hz = sysconf(_SC_CLK_TCK);
    { FILE *f = fopen("/proc/net/packet", "r"); char l[300]; while (f && fgets(l, sizeof l, f) && b.npk < 256) { unsigned long ino; if (sscanf(l, "%*x %*d %*d %*x %*d %*d %*u %*u %lu", &ino) == 1) b.pk[b.npk++] = ino; } if (f) fclose(f); }
    av_bh_procs(&b); av_bh_socks(&b); for (int i = 0; i < b.n; i++) if (b.p[i].pid != getpid()) { av_bh_fds(&b, &b.p[i]); av_bh_maps(&b.p[i]); av_bh_env(&b.p[i]); }
    const double t1 = av_now(); if (t1 - t0 < seconds) usleep((useconds_t)((seconds - (t1 - t0)) * 1e6));
    const double secs = av_now() - t0; for (int i = 0; i < b.n; i++) b.p[i].seen = av_bh_stat(b.p[i].pid, NULL, &b.p[i].cpu1, NULL);
    int sus = 0, look = 0; const int me = getpid();
    AvPvs s = {.root = ""};
    for (int i = 0; i < b.n; i++) { AvProc *v = &b.p[i]; if (v->pid == me) continue; av_bh_judge(&b, v, secs, hz); if (v->r->pts < 10 && !(all && v->r->nf)) continue;
        char w[1200]; const AvProc *q = av_bh_find(&b, v->ppid); snprintf(w, sizeof w, "process %d, user %d, started by %d (%s): %.900s", v->pid, v->uid, v->ppid, q ? q->comm : "?", v->cmd && *v->cmd ? v->cmd : v->comm); AvPv *z = av_pv(&s, "process", v->exe ? v->exe : v->comm, w); if (z) { *z->r = *v->r; z->mtime = 0; if (z->r->pts >= AV_SUSPECT) sus++; else if (z->r->pts >= 10) look++; } }
    av_p(o, "Behaviour of %d processes and %d connections, watched for %.0f s (nothing was changed): %d suspicious, %d worth a look\n", b.n, b.nk, secs, sus, look);
    av_bh_hidden(o, &b, &sus);
    if (b.hidden_fd) av_p(o, "Seen only in part: %ld process(es) of other users. Run `sudo katana malware behavior` in a terminal to include them.\n", b.hidden_fd);
    if (av_late()) av_p(o, "INCOMPLETE: stopped by the time limit.\n");
    g_av_deadline = 0; if (s.n) qsort(s.v, (size_t)s.n, sizeof *s.v, av_pv_cmp);
    av_pv_print(o, &s, all); av_pv_free(&s);
    { AvProc *top[3] = {0}; for (int i = 0; i < b.n; i++) { AvProc *v = &b.p[i]; if (!v->seen || v->cpu1 < v->cpu0) continue; for (int k = 0; k < 3; k++) if (!top[k] || v->cpu1 - v->cpu0 > top[k]->cpu1 - top[k]->cpu0) { for (int j = 2; j > k; j--) top[j] = top[j - 1]; top[k] = v; break; } }
      av_p(o, "\nmost processor now:"); for (int k = 0; k < 3; k++) if (top[k]) av_p(o, " %s (%d) %.0f%%;", AV_CLEAN(top[k]->comm), top[k]->pid, 100.0 * (double)(top[k]->cpu1 - top[k]->cpu0) / (double)(hz > 0 ? hz : 100) / secs); av_p(o, "\n"); }
    av_p(o, "Not checked: programs loaded in the network filter of the kernel (eBPF), memory contents, what happened before now. One sign alone is a question for the user, not a proof; do not stop a process without asking: its memory is evidence. Next: op=analyze on the program, op=persistence, op=guide topic=behaviour.\n");
    for (int i = 0; i < b.n; i++) { free(b.p[i].exe); free(b.p[i].cmd); free(b.p[i].r); }
    free(b.p); free(b.k); av_end(o, 1); return 0;
}
#else
static int av_op_behavior(AvOut *o, int seconds, int all) { (void)seconds; (void)all; return av_err(o, "op=behavior reads /proc and works only on Linux; op=persistence and op=scan work here"); }
#endif

/* ---- o que mudou numa pasta: rajadas de gravacao, extensoes novas, programas novos (op=changes) ---- */
typedef struct { long long t; char *path; uint8_t exe; } AvCh;
typedef struct { AvCh *v; int n, cap; long long since; long total; int full; } AvChs;
static int av_ch_visit(const char *path, const struct stat *st, void *u) {
    AvChs *c = u; c->total++; const long long t = (long long)(st->st_mtime > st->st_ctime ? st->st_mtime : st->st_ctime); if (t < c->since || strstr(path, "/.git/")) return 1;      /* ctime: nao se engana com data falsa */
    if (c->n >= 400000) { c->full = 1; return 0; }
    if (c->n == c->cap) { const int k = c->cap ? c->cap * 2 : 1024; AvCh *q = realloc(c->v, (size_t)k * sizeof *q); if (!q) return 0; c->v = q; c->cap = k; }
    c->v[c->n].t = t; c->v[c->n].exe = (st->st_mode & 0111) != 0; c->v[c->n].path = strdup(path); if (!c->v[c->n].path) return 0; c->n++; return 1;
}
static int av_ch_cmp(const void *a, const void *b) { const AvCh *x = a, *y = b; return x->t < y->t ? -1 : x->t > y->t; }
static int av_op_changes(AvOut *o, const char *path, int hours, int seconds) {
    struct stat st; if (lstat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return av_err(o, "%s is not a folder", AV_CLEAN(path));
    if (!av_rules_init()) return av_err(o, "%s", g_avr.err);
    if (hours < 1) hours = 24;
    AvChs c = {.since = (long long)time(NULL) - (long long)hours * 3600}; AvWalk w = {0}; g_av_deadline = av_now() + seconds; av_walk(path, av_ch_visit, &c, &w, 0);
    if (c.n) qsort(c.v, (size_t)c.n, sizeof *c.v, av_ch_cmp);
    av_p(o, "%s: %d of %ld files changed in the last %d h\n", AV_CLEAN(path), c.n, c.total, hours);
    if (w.stopped) av_p(o, "INCOMPLETE: stopped at the limit of %s.\n", c.full ? "changed files" : "time (raise seconds or give a smaller folder)");
    if (w.denied) av_p(o, "NOT examined: %ld without permission\n", w.denied);
    /* rajadas: minutos com muitos arquivos. As cinco maiores, com amostra para ver se o conteudo parece cifrado */
    int used[5], nb = 0, strong = 0;
    for (int k = 0; k < 5; k++) {
        int bi = -1, bn = 0; for (int i = 0; i < c.n; ) { int j = i; while (j < c.n && c.v[j].t / 60 == c.v[i].t / 60) j++; int seen = 0; for (int q = 0; q < nb; q++) seen |= used[q] == i; if (!seen && j - i > bn) { bn = j - i; bi = i; } i = j; }
        if (bi < 0 || bn < 30) break;
        used[nb++] = bi; int enc = 0, smp = 0, doc = 0; const int step = bn / 40 + 1; char ext[8][24] = {{0}}; int ec[8] = {0}, ne = 0, dirs = 0; char last[600] = "";
        for (int i = bi; i < bi + bn; i++) { const char *p = c.v[i].path, *x = av_ext(p); doc += av_doc_ext(x); int f = 0; for (; f < ne; f++) if (!strcasecmp(ext[f], *x ? x : "(none)")) break; if (f < 8) { if (f == ne) { snprintf(ext[ne++], 24, "%.23s", *x ? x : "(none)"); } ec[f]++; }
            char dn[600]; snprintf(dn, sizeof dn, "%.*s", (int)(av_basename(p) - p < 599 ? av_basename(p) - p : 599), p); if (strcmp(dn, last)) { dirs++; snprintf(last, sizeof last, "%s", dn); }
            if ((i - bi) % step == 0) { long long sz; const int e = av_encrypted(p, &sz); if (e >= 0 && sz >= 1024) { smp++; enc += e; } } }
        int bx = 0; for (int f = 1; f < ne; f++) if (ec[f] > ec[bx]) bx = f;
        char d[40]; av_date(c.v[bi].t, d, sizeof d); const int bad = smp >= 8 && enc * 10 > smp * 6; strong += bad;
        av_p(o, "%s %s: %d files in one minute, %d folder change(s), most %s (%d); looks encrypted: %d of %d sampled%s\n    from %s\n", bad ? "STRONG SIGN" : "burst", d, bn, dirs, AV_CLEAN(ext[bx]), ec[bx], enc, smp, bad ? " [T1486]" : "", AV_CLEAN(c.v[bi].path));
    }
    if (!nb) av_p(o, "no burst: never 30 files or more in the same minute\n");
    else if (!strong) av_p(o, "Bursts are normal in installation, compilation, copies, extraction and version control; what matters is a burst nobody can explain.\n");
    else av_p(o, "Many files rewritten at once with random content: disconnect the network and the backup disks now, then op=guide topic=ransomware.\n");
    /* programas novos: os mais recentes primeiro, com veredito */
    int np = 0, show = 0; av_p(o, "\nprograms and scripts changed in this period (newest first):\n");
    for (int i = c.n - 1; i >= 0 && !av_late(); i--) {
        const char *p = c.v[i].path; const char *x = av_ext(p); if (!c.v[i].exe && !av_is_script_name(p) && strcasecmp(x, ".exe") && strcasecmp(x, ".dll") && strcasecmp(x, ".so") && strcasecmp(x, ".lnk")) continue;
        np++; if (show >= 25 && np > 400) continue;
        AvRes *r = calloc(1, sizeof *r); char hx[65]; struct stat s2; if (!r) break;
        const int ok = av_file(p, r, hx, &s2), odd = ok && (r->known || r->pts >= AV_SUSPECT); if (odd || show < 25) { char d[40]; av_date(c.v[i].t, d, sizeof d); show++; av_p(o, "  %s %s (%s)%s%s\n", d, AV_CLEAN(p), ok ? AV_KIND[r->kind] : "not read", odd ? "  " : "", odd ? av_verdict(r) : ""); if (odd) av_print_finds(o, r); }
        free(r);
    }
    if (!np) av_p(o, "  none\n"); else if (np > show) av_p(o, "  ... %d in total\n", np);
    g_av_deadline = 0; for (int i = 0; i < c.n; i++) free(c.v[i].path);
    free(c.v); av_p(o, "Dates come from the file system and include the inode date, so a false old date still appears here. A copied or moved file counts as changed.\n"); av_end(o, 1); return 0;
}
