/* ---------- defense/net/host.c: auditoria desta maquina ----------
 * So leitura: /proc, /sys, /etc e os arquivos do proprio usuario; nada e mudado e nada sai da maquina. Sem root parte fica fechada, e o relatorio
 * diz o que faltou (nunca "esta bom" sobre o que nao foi lido). O argumento root aponta uma copia do sistema (imagem montada, teste). */
typedef struct { NdRep rep; char root[1024]; int live; AuB uids; } NdHostA;
static const char *nd_rp(const NdHostA *A, const char *p) { static char ring[6][4400]; static int at; char *o = ring[at++ % 6]; snprintf(o, 4400, "%s%s", A->root, p); return o; }
static int nd_rd(const NdHostA *A, const char *p, AuB *o) { o->n = 0; return nd_slurp(nd_rp(A, p), 4 << 20, o); }
static int nd_sys(const NdHostA *A, const char *p, char *o, size_t cap) { AuB b = {0}; o[0] = 0; const int ok = nd_rd(A, p, &b); if (ok) snprintf(o, cap, "%.*s", (int)strcspn((char *)b.p, "\n"), (char *)b.p); au_free(&b); return ok; }
static const char *nd_uname(NdHostA *A, unsigned uid) {
    static char o[64]; if (!A->uids.n) nd_rd(A, "/etc/passwd", &A->uids);
    const char *p = (char *)A->uids.p, *l; size_t n; if (p) for (const char *e = p + A->uids.n; nd_line(&p, e, &l, &n);) { char u[40]; unsigned x; if (sscanf(l, "%39[^:]:%*[^:]:%u:", u, &x) == 2 && x == uid) { snprintf(o, sizeof o, "%s", u); return o; } }
    snprintf(o, sizeof o, "uid %u", uid); return o;
}
/* valor de "Chave valor" ou "CHAVE=valor" (sem as aspas) na primeira linha que nao e comentario */
static int nd_conf(const char *s, const char *key, char sep, char *o, size_t cap) {
    const size_t k = strlen(key); const char *p = s, *e = s + strlen(s), *l; size_t n;
    while (nd_line(&p, e, &l, &n)) { while (n && isspace((unsigned char)*l)) { l++; n--; } if (n <= k || strncasecmp(l, key, k)) continue; l += k; n -= k; while (n && isspace((unsigned char)*l)) { l++; n--; } if (sep) { if (!n || *l != sep) continue; l++; n--; }
        while (n && (isspace((unsigned char)*l) || *l == '"')) { l++; n--; } while (n && (isspace((unsigned char)l[n - 1]) || l[n - 1] == '"')) n--; snprintf(o, cap, "%.*s", (int)n, l); return 1; }
    return 0;
}

/* ---- portas em escuta ---- */
typedef struct { int udp, port, pid; NdIp ip; unsigned uid; unsigned long inode; char comm[32], exe[260], unit[80]; } NdPort;
typedef struct { NdPort *v; int n, cap; } NdPorts;
static void nd_ports_read(NdHostA *A, const char *file, int udp, NdPorts *P) {
    AuB b = {0}; if (!nd_rd(A, file, &b)) { au_free(&b); return; }
    const char *p = (char *)b.p, *e = p + b.n, *l; size_t n; nd_line(&p, e, &l, &n);
    while (nd_line(&p, e, &l, &n)) {
        char a[40], r[40]; unsigned port, rp, st, uid; unsigned long ino; char t[400]; snprintf(t, sizeof t, "%.*s", (int)(n > 399 ? 399 : n), l);
        if (sscanf(t, " %*d: %39[0-9A-Fa-f]:%x %39[0-9A-Fa-f]:%x %x %*s %*s %*s %u %*d %lu", a, &port, r, &rp, &st, &uid, &ino) != 7) continue;
        if (udp ? st != 7 || rp : st != 10) continue;
        uint8_t h[16]; const size_t hn = au_unhex(a, h, 16); uint8_t v[16]; for (size_t i = 0; i + 4 <= hn; i += 4) for (int j = 0; j < 4; j++) v[i + (size_t)j] = h[i + 3 - (size_t)j];      /* palavras de 32 bits na ordem da maquina (little-endian) */
        NdPort *x = ND_PUSH(P->v, P->n, P->cap); x->udp = udp; x->port = (int)port; x->uid = uid; x->inode = ino; x->ip = hn == 4 ? nd_ip4(v) : nd_ip6(v); x->pid = 0;
    }
    au_free(&b);
}
static void nd_proc_info(NdHostA *A, int pid, NdPort *x) {
    char p[80], t[600]; x->pid = pid; snprintf(p, sizeof p, "/proc/%d/comm", pid); nd_sys(A, p, x->comm, sizeof x->comm);
    snprintf(p, sizeof p, "/proc/%d/exe", pid); const ssize_t k = readlink(nd_rp(A, p), x->exe, sizeof x->exe - 1); x->exe[k > 0 ? k : 0] = 0;
    snprintf(p, sizeof p, "/proc/%d/cgroup", pid); if (nd_sys(A, p, t, sizeof t)) { char *s = strrchr(t, '/'); if (s && strstr(s, ".s")) snprintf(x->unit, sizeof x->unit, "%.79s", s + 1); else if (strstr(t, "docker") || strstr(t, "libpod")) snprintf(x->unit, sizeof x->unit, "container"); }
}
static void nd_ports_owner(NdHostA *A, NdPorts *P) {
    DIR *d = opendir(nd_rp(A, "/proc")); if (!d) return;
    for (struct dirent *e; (e = readdir(d));) {
        const int pid = atoi(e->d_name); if (pid <= 0) continue;
        char f[400]; snprintf(f, sizeof f, "/proc/%d/fd", pid); char base[1500]; snprintf(base, sizeof base, "%s", nd_rp(A, f)); DIR *q = opendir(base); if (!q) continue;
        for (struct dirent *g; (g = readdir(q));) { char l[1800], t[64]; snprintf(l, sizeof l, "%s/%s", base, g->d_name); const ssize_t k = readlink(l, t, sizeof t - 1); if (k < 9) continue; t[k] = 0; unsigned long ino; if (sscanf(t, "socket:[%lu]", &ino) != 1) continue; for (int i = 0; i < P->n; i++) if (P->v[i].inode == ino && !P->v[i].pid) nd_proc_info(A, pid, &P->v[i]); }
        closedir(q);
    }
    closedir(d);
}
static const struct { int port, udp, sev; const char *name, *why; } g_nd_svc[] = {
    { 22, 0, 0, "SSH", "" }, { 53, 0, 0, "DNS", "" }, { 53, 1, 0, "DNS", "" }, { 80, 0, 0, "HTTP", "" }, { 443, 0, 0, "HTTPS", "" }, { 631, 0, 1, "printing (CUPS)", "a desktop does not need to offer printing to the network" }, { 5353, 1, 0, "mDNS", "" }, { 68, 1, 0, "DHCP client", "" },
    { 21, 0, 2, "FTP", "passwords and files without encryption: use SFTP" }, { 23, 0, 3, "Telnet", "no encryption at all: use SSH" }, { 25, 0, 1, "SMTP", "only a mail server needs it open; confirm it is not an open relay" }, { 69, 1, 2, "TFTP", "no login" }, { 111, 0, 2, "rpcbind", "needed only by old NFS; used for amplification" }, { 111, 1, 2, "rpcbind", "needed only by old NFS; used for amplification" },
    { 137, 1, 1, "NetBIOS", "gives machine names away and allows poisoning" }, { 139, 0, 2, "SMB", "file sharing: keep it inside the local network" }, { 445, 0, 2, "SMB", "file sharing: keep it inside the local network, SMB1 off" }, { 161, 1, 2, "SNMP", "v1 and v2 have no real password: use v3" }, { 389, 0, 2, "LDAP", "use LDAPS and restrict who connects" },
    { 513, 0, 3, "rlogin", "no encryption" }, { 514, 0, 3, "rsh", "no encryption" }, { 873, 0, 2, "rsync", "often without login" }, { 1433, 0, 2, "SQL Server", "a database should only answer to the application" }, { 1883, 0, 2, "MQTT", "usually without login or encryption" }, { 2049, 0, 2, "NFS", "trusts the address of the client" },
    { 2375, 0, 3, "Docker API without TLS", "whoever connects becomes root on this machine" }, { 2379, 0, 3, "etcd", "holds the cluster's secrets" }, { 3000, 0, 1, "development server", "development servers are not made for the network" }, { 3306, 0, 2, "MySQL", "a database should only answer to the application" }, { 3389, 0, 2, "remote desktop", "use it through a VPN" },
    { 5000, 0, 1, "development server", "development servers are not made for the network" }, { 5173, 0, 1, "development server", "development servers are not made for the network" }, { 5432, 0, 2, "PostgreSQL", "a database should only answer to the application" }, { 5555, 0, 3, "Android debugging (adb)", "gives a shell on the device" }, { 5672, 0, 2, "message queue", "should only answer to the application" },
    { 5900, 0, 2, "VNC", "weak login: use it through SSH or a VPN" }, { 5984, 0, 2, "CouchDB", "a database should only answer to the application" }, { 6000, 0, 3, "X11", "other machines can read the screen and the keyboard" }, { 6379, 0, 3, "Redis", "often without a password, and it can write files" }, { 6443, 0, 1, "Kubernetes API", "restrict who connects" },
    { 7001, 0, 2, "application server console", "keep consoles off the network" }, { 8000, 0, 1, "development server", "development servers are not made for the network" }, { 8080, 0, 1, "web application", "confirm it is meant for the network" }, { 8888, 0, 2, "notebook server", "runs code for whoever enters" }, { 9000, 0, 1, "PHP-FPM or console", "PHP-FPM on the network runs code for whoever connects" },
    { 9090, 0, 1, "metrics or web console", "usually without login" }, { 9200, 0, 3, "Elasticsearch", "often without login" }, { 9229, 0, 3, "Node.js debugger", "runs code for whoever connects" }, { 10250, 0, 2, "kubelet", "can run commands in containers" }, { 11211, 0, 3, "memcached", "no login; used for amplification" }, { 11211, 1, 3, "memcached", "no login; used for amplification" }, { 27017, 0, 3, "MongoDB", "often without login" }, { 1900, 1, 1, "SSDP/UPnP", "used for amplification" }, { 123, 1, 0, "NTP", "" },
};
static int nd_portcmp(const void *a, const void *b) { const NdPort *x = a, *y = b; return x->udp != y->udp ? x->udp - y->udp : x->port != y->port ? x->port - y->port : memcmp(x->ip.b, y->ip.b, 16); }
static void nd_h_ports(NdHostA *A) {
    NdPorts P = {0}; NdRep *r = &A->rep; int hidden = 0, loop = 0, open = 0, eph = 0;
    nd_ports_read(A, "/proc/net/tcp", 0, &P); nd_ports_read(A, "/proc/net/tcp6", 0, &P); nd_ports_read(A, "/proc/net/udp", 1, &P); nd_ports_read(A, "/proc/net/udp6", 1, &P);
    if (!P.n) { nd_na(r, "listening ports: /proc/net/tcp could not be read, or nothing listens"); free(P.v); return; }
    nd_ports_owner(A, &P); qsort(P.v, (size_t)P.n, sizeof *P.v, nd_portcmp); AuB *h = &r->head; au_str(h, "\nListening ports (who opened each one):\n");
    for (int i = 0; i < P.n; i++) {
        NdPort *x = &P.v[i]; if (i && !nd_portcmp(x, x - 1) && x->pid == x[-1].pid) continue;
        const int lo = nd_ip_loop(&x->ip), any = nd_ip_any(&x->ip); int s = -1; for (size_t k = 0; k < sizeof g_nd_svc / sizeof *g_nd_svc; k++) if (g_nd_svc[k].port == x->port && g_nd_svc[k].udp == x->udp) s = (int)k;
        if (x->udp && x->port >= 32768 && s < 0) { eph++; continue; }      /* porta temporaria: quase sempre quem pergunta, nao quem serve */
        lo ? loop++ : open++; char who[460]; if (x->pid) snprintf(who, sizeof who, "%s (pid %d, user %s%s%s%s%s)", nd_cs(x->comm, 30), x->pid, nd_uname(A, x->uid), x->exe[0] ? ", " : "", nd_cs(x->exe, 200), x->unit[0] ? ", " : "", nd_cs(x->unit, 78)); else { snprintf(who, sizeof who, "a process of user %s", nd_uname(A, x->uid)); hidden++; }
        au_fmt(h, "  %s %s%s%s:%d  %s%s%s  %s\n", x->udp ? "udp" : "tcp", nd_is4(&x->ip) ? "" : "[", nd_ip(&x->ip), nd_is4(&x->ip) ? "" : "]", x->port, lo ? "this machine only" : any ? "EVERY NETWORK" : nd_ip_multi(&x->ip) ? "group address" : nd_ip_private(&x->ip) ? "local network" : "public address", s >= 0 ? ", usual for " : "", s >= 0 ? g_nd_svc[s].name : "", who);
        if (strstr(x->exe, " (deleted)") && !lo) nd_add(r, ND_MED, "A listening program whose file was deleted or replaced", "After an update, restart the service. If there was no update, investigate: hidden programs do this.", "%s, port %d", who, x->port);
        if (!strncmp(x->exe, "/tmp/", 5) || !strncmp(x->exe, "/dev/shm/", 9) || !strncmp(x->exe, "/var/tmp/", 9)) nd_add(r, ND_HIGH, "A program running from a temporary folder is listening", "If you did not start it, treat it as malware: note the pid and the file, then stop it.", "%s, port %d", who, x->port);
        if (!lo && s >= 0 && g_nd_svc[s].sev && !(i && x[-1].port == x->port && x[-1].udp == x->udp && !nd_ip_loop(&x[-1].ip))) { char f[300]; snprintf(f, sizeof f, "Reason: %s. If other machines do not need it, make it listen on 127.0.0.1 or stop the service; otherwise limit the sources in the firewall.", g_nd_svc[s].why); nd_add(r, g_nd_svc[s].sev, "A sensitive service answers to the network", f, "port %d (usual for %s), %s, opened by %s", x->port, g_nd_svc[s].name, any ? "every network" : nd_ip(&x->ip), who); }
    }
    au_fmt(h, "  %d only for this machine, %d for the network. The port number suggests the service; the program name is what counts.\n", loop, open);
    if (eph) au_fmt(h, "  %d more UDP sockets on temporary ports (32768 and up), usually programs asking, not serving.\n", eph);
    if (hidden) nd_na(r, "the program behind %d port(s) of other users: run `sudo ss -tulpn` to see them", hidden);
    if (A->live) nd_na(r, "ports inside containers and other network namespaces");
    free(P.v);
}
/* ---- firewall ---- */
static void nd_fw_text(NdRep *r, const char *s, size_t n) {      /* saida de "nft list ruleset" ou "iptables-save" */
    const char *p = s, *e = s + n, *l; size_t ln; int in = 0, drop = -1, est = 0, all = 0, rules = 0, isnft = nd_find(s, n, "hook input") != NULL, chain = 0; AuB wide = {0};
    while (nd_line(&p, e, &l, &ln)) {
        if (isnft) {
            if (nd_find(l, ln, "chain ")) chain = 0;
            if (nd_find(l, ln, "hook input")) { chain = 1; in = 1; const int d = nd_find(l, ln, "policy drop") != NULL; if (drop < 0 || d) drop = d; continue; }
            if (!chain) continue;
            rules++; if (nd_find(l, ln, "established")) est = 1;
            size_t a = 0; while (a < ln && isspace((unsigned char)l[a])) a++; if (ln - a >= 6 && !strncmp(l + a, "accept", 6)) all = 1;
            if (ln - a >= 4 && (!strncmp(l + a, "drop", 4) || !strncmp(l + a, "reject", 6))) drop = 1;
        } else {
            if (ln > 7 && !strncmp(l, ":INPUT ", 7)) { in = 1; drop = !strncmp(l + 7, "DROP", 4); }
            if (ln > 9 && !strncmp(l, "-P INPUT ", 9)) { in = 1; drop = !strncmp(l + 9, "DROP", 4); }
            if (ln > 9 && !strncmp(l, "-A INPUT ", 9)) { rules++; if (nd_find(l, ln, "ESTABLISHED")) est = 1; if (ln == 18 && !strncmp(l, "-A INPUT -j ACCEPT", 18)) all = 1; if (ln < 60 && (!strncmp(l, "-A INPUT -j DROP", 16) || !strncmp(l, "-A INPUT -j REJECT", 18))) drop = 1; }
        }
        static const int B[] = { 23, 445, 2375, 3306, 3389, 5432, 5900, 6379, 9200, 11211, 27017 }; for (int i = 0; i < 11; i++) { char k[2][24]; snprintf(k[0], 24, "dport %d ", B[i]); if ((nd_find(l, ln, k[0])) && (nd_find(l, ln, "accept") || nd_find(l, ln, "ACCEPT")) && !nd_find(l, ln, "saddr") && !nd_find(l, ln, "-s ") && !nd_find(l, ln, "iif")) au_fmt(&wide, " %d", B[i]); }
    }
    if (!in) nd_na(r, "incoming rules: no input chain in this rule set (is it the whole output of `nft list ruleset` or `iptables-save`?)");
    else if (all) nd_add(r, ND_HIGH, "The firewall accepts everything that comes in", "Remove the rule that accepts without a condition; end with a drop policy.", "an accept rule without conditions in the input chain");
    else if (drop != 1) nd_add(r, ND_HIGH, "The firewall lets in what no rule mentions", "Set the input policy to drop after allowing established connections, loopback and the ports you use.", "input policy accept, %d rule(s)", rules);
    else nd_ok(r, "input is closed by default (%d rules%s)", rules, est ? "" : ", but none for established connections");
    if (wide.n) nd_add(r, ND_MED, "Sensitive ports open to any source in the firewall", "Add the source addresses that need them.", "ports%s", (char *)wide.p);
    au_free(&wide);
}
static int nd_wanted(NdHostA *A, const char *u) { static const char *const D[] = { "multi-user", "sysinit", "basic", "network-pre" }; struct stat st; for (int i = 0; i < 4; i++) { char p[200]; snprintf(p, sizeof p, "/etc/systemd/system/%s.target.wants/%s", D[i], u); if (!lstat(nd_rp(A, p), &st)) return 1; } return 0; }
static void nd_h_firewall(NdHostA *A, const char *ruleset) {
    NdRep *r = &A->rep; char v[80]; AuB b = {0}; struct stat st;
    if (ruleset) { if (nd_slurp(ruleset, 8 << 20, &b)) nd_fw_text(r, (char *)b.p, b.n); else nd_na(r, "the rule set file %s: cannot be read", ruleset); au_free(&b); return; }
    int on = 0; const int has = nd_rd(A, "/etc/ufw/ufw.conf", &b); const int enabled = has && nd_conf((char *)b.p, "ENABLED", '=', v, sizeof v) && !strcasecmp(v, "yes");
    if (enabled) { on = 1; char pol[40] = "?"; if (nd_rd(A, "/etc/default/ufw", &b)) nd_conf((char *)b.p, "DEFAULT_INPUT_POLICY", '=', pol, sizeof pol); if (!strcasecmp(pol, "ACCEPT")) nd_add(r, ND_HIGH, "ufw is on, but accepts by default", "sudo ufw default deny incoming", "DEFAULT_INPUT_POLICY=ACCEPT in /etc/default/ufw"); else nd_ok(r, "ufw is enabled, default for incoming: %s", pol);
        if (nd_rd(A, "/etc/default/ufw", &b) && nd_conf((char *)b.p, "IPV6", '=', v, sizeof v) && !strcasecmp(v, "no")) nd_add(r, ND_MED, "ufw does not cover IPv6", "Set IPV6=yes in /etc/default/ufw and run sudo ufw reload.", "IPV6=no"); }
    if (nd_wanted(A, "firewalld.service")) { on = 1; nd_ok(r, "firewalld starts with the system"); }
    if (nd_wanted(A, "nftables.service")) { on = 1; if (nd_rd(A, "/etc/nftables.conf", &b)) nd_fw_text(r, (char *)b.p, b.n); }
    int seen = 0;
    if (A->live && geteuid() == 0) { char *const N[] = { "nft", "list", "ruleset", NULL }; b.n = 0; if (nd_exec(N, &b, 0, 4 << 20, 10000) == 0 && b.n) { seen = 1; nd_fw_text(r, (char *)b.p, b.n); } }
    if (!on && !seen) nd_add(r, ND_MED, "No firewall service is set to start", "sudo ufw default deny incoming, sudo ufw allow OpenSSH if you use SSH, then sudo ufw enable. (Behind a home router the machine is still open to the local network.)", "%s, firewalld and nftables services not enabled", has ? "ufw installed with ENABLED=no" : "ufw not installed");
    if (!seen) nd_na(r, "the rules loaded in the kernel need root: run `sudo nft list ruleset > rules.txt` (or iptables-save) and pass ruleset=rules.txt");
    if (!stat(nd_rp(A, "/var/run/docker.sock"), &st) || !stat(nd_rp(A, "/run/docker.sock"), &st)) nd_add(r, ND_LOW, "Published container ports go around ufw", "Publish as 127.0.0.1:8080:80, or put the restriction in the DOCKER-USER chain.", "Docker is present and writes its own rules before ufw's");
    au_free(&b);
}
/* ---- SSH ---- */
typedef struct { char k[40], v[200]; } NdKv;
static void nd_sshd_read(NdHostA *A, const char *path, NdKv *kv, int *n, int depth, int *match) {      /* vale a primeira ocorrencia; Match fica de fora e e avisado */
    AuB b = {0}; if (depth > 4 || !nd_rd(A, path, &b)) { au_free(&b); return; }
    const char *p = (char *)b.p, *e = p + b.n, *l; size_t ln; int inm = 0;
    while (nd_line(&p, e, &l, &ln)) {
        char k[40] = "", v[200] = "", t[400]; snprintf(t, sizeof t, "%.*s", (int)(ln > 399 ? 399 : ln), l); if (sscanf(t, " %39[A-Za-z0-9]%*1[ \t=]%199[^\n]", k, v) < 2 || k[0] == '#') continue;
        char *q = v; while (*q == ' ' || *q == '\t' || *q == '=') q++; size_t vl = strlen(q); while (vl && isspace((unsigned char)q[vl - 1])) q[--vl] = 0;
        if (!strcasecmp(k, "Match")) { inm = strcasecmp(q, "all") != 0; *match += inm; continue; } if (inm) continue;
        if (!strcasecmp(k, "Include")) {
            char d[300]; snprintf(d, sizeof d, "%s%s", *q == '/' ? "" : "/etc/ssh/", q); char *s = strrchr(d, '/'), *g = s ? strchr(s, '*') : NULL;
            if (!g) { nd_sshd_read(A, d, kv, n, depth + 1, match); continue; }
            char suf[80]; snprintf(suf, sizeof suf, "%s", g + 1); *s = 0; struct dirent **de; const int c = scandir(nd_rp(A, d), &de, NULL, alphasort);
            for (int i = 0; i < c; i++) { const size_t a = strlen(de[i]->d_name), z = strlen(suf); if (de[i]->d_name[0] != '.' && a >= z && !strcmp(de[i]->d_name + a - z, suf)) { char f[600]; snprintf(f, sizeof f, "%s/%s", d, de[i]->d_name); nd_sshd_read(A, f, kv, n, depth + 1, match); } free(de[i]); }
            if (c >= 0) free(de);
            continue;
        }
        int dup = 0; for (int i = 0; i < *n; i++) dup |= !strcasecmp(kv[i].k, k); if (!dup && *n < 120) { snprintf(kv[*n].k, 40, "%s", k); snprintf(kv[(*n)++].v, 200, "%s", q); }
    }
    au_free(&b);
}
static const char *nd_kv(const NdKv *kv, int n, const char *k, const char *def) { for (int i = 0; i < n; i++) if (!strcasecmp(kv[i].k, k)) return kv[i].v; return def; }
static void nd_mode(NdRep *r, const char *path, mode_t bad, int sev, const char *title, const char *fix) { struct stat st; if (!stat(path, &st) && (st.st_mode & bad)) nd_add(r, sev, title, fix, "%s has mode %03o", path, (unsigned)st.st_mode & 0777); }
static void nd_h_ssh(NdHostA *A) {
    NdRep *r = &A->rep; NdKv *kv = calloc(120, sizeof *kv); int n = 0, match = 0; struct stat st; if (!kv) die("sem memoria");
    if (stat(nd_rp(A, "/etc/ssh/sshd_config"), &st)) nd_ok(r, "no SSH server configuration on this machine");
    else if (access(nd_rp(A, "/etc/ssh/sshd_config"), R_OK)) nd_na(r, "the SSH server: /etc/ssh/sshd_config cannot be read without root");
    else {
        nd_sshd_read(A, "/etc/ssh/sshd_config", kv, &n, 0, &match); const char *v;
        v = nd_kv(kv, n, "PermitRootLogin", "prohibit-password"); if (!strcasecmp(v, "yes")) nd_add(r, ND_HIGH, "SSH lets root in with a password", "PermitRootLogin no", "PermitRootLogin yes"); else nd_ok(r, "SSH root login: %s", v);
        v = nd_kv(kv, n, "PasswordAuthentication", "yes"); const char *kb = nd_kv(kv, n, "KbdInteractiveAuthentication", "yes");
        if (!strcasecmp(v, "yes")) nd_add(r, ND_MED, "SSH accepts passwords", "After confirming that your key works in another window: PasswordAuthentication no, KbdInteractiveAuthentication no.", "PasswordAuthentication is yes (the default when not written)"); else nd_ok(r, "SSH password login is off%s", !strcasecmp(kb, "yes") ? " (check KbdInteractiveAuthentication: still yes)" : "");
        if (!strcasecmp(nd_kv(kv, n, "PermitEmptyPasswords", "no"), "yes")) nd_add(r, ND_HIGH, "SSH accepts accounts without a password", "PermitEmptyPasswords no", "PermitEmptyPasswords yes");
        if (atoi(nd_kv(kv, n, "MaxAuthTries", "6")) > 6) nd_add(r, ND_LOW, "SSH allows many tries per connection", "MaxAuthTries 4", "MaxAuthTries %s", nd_kv(kv, n, "MaxAuthTries", "6"));
        if (!strcasecmp(nd_kv(kv, n, "X11Forwarding", "no"), "yes")) nd_add(r, ND_LOW, "SSH X11 forwarding is on", "X11Forwarding no, unless you open windows through SSH.", "X11Forwarding yes");
        if (!strcasecmp(nd_kv(kv, n, "GatewayPorts", "no"), "yes")) nd_add(r, ND_LOW, "SSH tunnels open to the whole network", "GatewayPorts no", "GatewayPorts yes");
        static const char *const W[][2] = { { "Ciphers", "cbc|3des|arcfour|blowfish" }, { "MACs", "md5|hmac-sha1|umac-64" }, { "KexAlgorithms", "group1-|group14-sha1|group-exchange-sha1" }, { "HostKeyAlgorithms", "ssh-dss|ssh-rsa" }, { "PubkeyAcceptedAlgorithms", "ssh-dss|ssh-rsa" } };
        for (int i = 0; i < 5; i++) { v = nd_kv(kv, n, W[i][0], ""); if (!*v || *v == '-') continue; for (const char *w = W[i][1]; *w;) { const size_t l = strcspn(w, "|"); char t[40]; snprintf(t, sizeof t, "%.*s", (int)l, w); if (strstr(v, t)) { nd_add(r, ND_MED, "SSH is configured with old algorithms", "Remove the line: the defaults of a current version are good.", "%s has %s", W[i][0], t); break; } w += l + (w[l] == '|'); } }
        if (!nd_kv(kv, n, "AllowUsers", NULL) && !nd_kv(kv, n, "AllowGroups", NULL)) nd_add(r, ND_INFO, "SSH does not limit which accounts may enter", "AllowUsers your-name", "no AllowUsers or AllowGroups");
        if (match) nd_na(r, "%d Match block(s) of sshd_config: they change the rules for some users or addresses; `sudo sshd -T -C user=name` shows the result", match);
        DIR *d = opendir(nd_rp(A, "/etc/ssh")); if (d) { for (struct dirent *e; (e = readdir(d));) { const size_t l = strlen(e->d_name); if (!strncmp(e->d_name, "ssh_host_", 9) && l > 4 && !strcmp(e->d_name + l - 4, "_key")) { char p[400]; snprintf(p, sizeof p, "/etc/ssh/%s", e->d_name); nd_mode(r, nd_rp(A, p), 0077 & ~040, ND_HIGH, "The server's private key can be read by others", "chmod 600 the file, and make a new key"); } } closedir(d); }
    }
    free(kv);
    const char *h = A->live ? getenv("HOME") : NULL; char home[600]; if (h) snprintf(home, sizeof home, "%s", h); else snprintf(home, sizeof home, "%s", nd_rp(A, "/root"));
    char p[1300]; snprintf(p, sizeof p, "%s/.ssh", home); DIR *d = opendir(p); if (!d) return;
    nd_mode(r, p, 022, ND_HIGH, "Other users can write in your .ssh folder", "chmod 700 ~/.ssh"); int clear = 0; AuB names = {0};
    for (struct dirent *e; (e = readdir(d));) {
        snprintf(p, sizeof p, "%s/.ssh/%s", home, e->d_name); AuB b = {0}; if (stat(p, &st) || !S_ISREG(st.st_mode) || st.st_size > 1 << 20 || !nd_slurp(p, 1 << 20, &b)) { au_free(&b); continue; }
        const char *s = (char *)b.p;
        if (!strncmp(s, "-----BEGIN", 10) && strstr(s, "PRIVATE KEY")) {
            if (st.st_mode & 077) nd_add(r, ND_HIGH, "A private key can be read by others", "chmod 600 the file. If the machine has other users, replace the key.", "%s has mode %03o", p, (unsigned)st.st_mode & 0777);
            int enc = strstr(s, "ENCRYPTED") != NULL; const char *k = strstr(s, "OPENSSH PRIVATE KEY-----"); if (k) { char x[64]; k += 24; while (*k == '\n' || *k == '\r') k++; const int xn = nd_b64d(k, strcspn(k, "\n") < 80 ? strcspn(k, "\n") : 80, x, sizeof x); enc = xn > 23 && memcmp(x + 15, "\0\0\0\4none", 8) != 0; }
            if (!enc) { clear++; au_fmt(&names, " %s", nd_cs(e->d_name, 60)); }
        } else if (!strcmp(e->d_name, "authorized_keys")) {
            if (st.st_mode & 022) nd_add(r, ND_HIGH, "Others can add keys that enter your account", "chmod 600 ~/.ssh/authorized_keys", "mode %03o", (unsigned)st.st_mode & 0777);
            int c = 0; const char *q = s, *l; size_t ln; while (nd_line(&q, s + b.n, &l, &ln)) if (ln > 20 && *l != '#') c++;
            if (c) nd_add(r, ND_INFO, "Keys that can enter your account", "Recognise every one; remove the others from ~/.ssh/authorized_keys.", "%d key(s)", c);
            if (strstr(s, "ssh-dss")) nd_add(r, ND_MED, "An old DSA key is accepted", "Replace it with ed25519.", "~/.ssh/authorized_keys");
        } else if (!strcmp(e->d_name, "config")) {
            char v[60]; if (nd_conf(s, "StrictHostKeyChecking", 0, v, sizeof v) && !strcasecmp(v, "no")) nd_add(r, ND_MED, "Your SSH does not check who the server is", "Remove StrictHostKeyChecking no: without the check a machine in the middle can pose as the server.", "~/.ssh/config");
            if (nd_conf(s, "ForwardAgent", 0, v, sizeof v) && !strcasecmp(v, "yes")) nd_add(r, ND_LOW, "Your key agent is offered to servers", "Use ProxyJump in place of ForwardAgent.", "ForwardAgent yes in ~/.ssh/config");
        }
        au_free(&b);
    }
    closedir(d); if (clear) nd_add(r, ND_LOW, "Private keys without a passphrase", "ssh-keygen -p -f <key> adds one; the agent asks only once per session.", "%d:%s", clear, (char *)names.p); au_free(&names);
}
/* ---- atualizacoes ---- */
static void nd_h_updates(NdHostA *A) {
    NdRep *r = &A->rep; AuB b = {0}; struct stat st; char v[120]; const double now = (double)time(NULL);
    if (nd_rd(A, "/etc/os-release", &b)) { if (nd_conf((char *)b.p, "PRETTY_NAME", '=', v, sizeof v)) au_fmt(&r->head, "\nSystem: %s\n", nd_cs(v, 100)); int y, m, d; if (nd_conf((char *)b.p, "SUPPORT_END", '=', v, sizeof v) && sscanf(v, "%d-%d-%d", &y, &m, &d) == 3 && (double)nd_epoch(y, m, d, 0, 0, 0) < now) nd_add(r, ND_HIGH, "The system no longer receives fixes", "Move to a supported version.", "support ended on %s", v); }
    if (!stat(nd_rp(A, "/var/run/reboot-required"), &st) || !stat(nd_rp(A, "/run/reboot-required"), &st)) nd_add(r, ND_MED, "A restart is pending", "Restart: until then the old kernel or libraries are running.", "asked since %s", nd_time((double)st.st_mtime));
    if (!stat(nd_rp(A, "/etc/apt"), &st)) {
        double last = 0; if (!stat(nd_rp(A, "/var/lib/apt/periodic/update-success-stamp"), &st)) last = (double)st.st_mtime; if (!stat(nd_rp(A, "/var/lib/apt/lists/partial"), &st) && (double)st.st_mtime > last) last = (double)st.st_mtime;
        if (last && now - last > 14 * 86400) nd_add(r, ND_MED, "The list of updates is old", "sudo apt update && sudo apt upgrade", "last read %s ago", nd_span(now - last));
        if (A->live) {
            char *const C[] = { "apt-get", "-s", "-o", "Debug::NoLocking=true", "dist-upgrade", NULL }; b.n = 0; const int rc = nd_exec(C, &b, 0, 8 << 20, 40000);
            if (rc) nd_na(r, "pending updates: apt-get -s ended with %d", rc);
            else { int all = 0, sec = 0; AuB nm = {0}; const char *p = (char *)b.p, *e = p + b.n, *l; size_t n; while (nd_line(&p, e, &l, &n)) if (n > 5 && !strncmp(l, "Inst ", 5)) { all++; if (nd_find(l, n, "-security") || nd_find(l, n, "Debian-Security")) { if (sec++ < 12) au_fmt(&nm, " %.*s", (int)strcspn(l + 5, " "), l + 5); } }
                if (sec) nd_add(r, ND_HIGH, "Security updates are waiting", "sudo apt upgrade", "%d of %d pending packages come from the security source:%s%s", sec, all, (char *)nm.p, sec > 12 ? " ..." : ""); else if (all) nd_add(r, ND_LOW, "Updates are waiting", "sudo apt upgrade", "%d packages, none marked as security in the list downloaded %s ago", all, last ? nd_span(now - last) : "?"); else nd_ok(r, "no pending package updates"); au_free(&nm); }
        }
        int un = 0; DIR *d = opendir(nd_rp(A, "/etc/apt/apt.conf.d")); if (d) { for (struct dirent *e; (e = readdir(d));) { char p[400]; snprintf(p, sizeof p, "/etc/apt/apt.conf.d/%s", e->d_name); if (e->d_name[0] == '.' || !nd_rd(A, p, &b)) continue; const char *q = strstr((char *)b.p, "APT::Periodic::Unattended-Upgrade \""); if (q) un = atoi(q + 36) > 0; if (strstr((char *)b.p, "AllowUnauthenticated \"true\"") || strstr((char *)b.p, "AllowInsecureRepositories \"true\"")) nd_add(r, ND_HIGH, "apt accepts packages without a signature", "Remove the option.", "%s", p); } closedir(d); }
        if (un) nd_ok(r, "security updates install by themselves"); else nd_add(r, ND_LOW, "Security updates do not install by themselves", "sudo apt install unattended-upgrades && sudo dpkg-reconfigure unattended-upgrades", "APT::Periodic::Unattended-Upgrade is off or missing");
        d = opendir(nd_rp(A, "/etc/apt/sources.list.d")); if (d) { for (struct dirent *e; (e = readdir(d));) { char p[400]; snprintf(p, sizeof p, "/etc/apt/sources.list.d/%s", e->d_name); if (e->d_name[0] != '.' && nd_rd(A, p, &b) && (strstr((char *)b.p, "trusted=yes") || strstr((char *)b.p, "Trusted: yes"))) nd_add(r, ND_HIGH, "A package source is trusted without a signature", "Use signed-by with the key of the source.", "%s", p); } closedir(d); }
    } else if (A->live) {
        char *const F[] = { "dnf", "-q", "-C", "updateinfo", "list", "--security", NULL }, *const Q[] = { "pacman", "-Qu", NULL }; b.n = 0; int rc = nd_exec(F, &b, 0, 1 << 20, 40000), dn = rc == 0; if (rc == -1 || rc == 127) { b.n = 0; rc = nd_exec(Q, &b, 0, 1 << 20, 20000); }
        int c = 0; for (size_t i = 0; i < b.n; i++) c += b.p[i] == '\n'; if (rc == -1 || rc == 127) nd_na(r, "pending updates: apt, dnf and pacman not found"); else if (c) nd_add(r, dn ? ND_HIGH : ND_MED, dn ? "Security updates are waiting" : "Updates are waiting", dn ? "sudo dnf upgrade --security" : "sudo pacman -Syu", "%d line(s) in the local list", c); else nd_ok(r, "no pending updates in the local list");
    }
    au_free(&b);
}
/* ---- contas, permissoes ---- */
static void nd_wr_dir(NdRep *r, const NdHostA *A, const char *dir, const char *what, int depth) {      /* arquivos de sistema que qualquer um pode mudar */
    char base[1500]; snprintf(base, sizeof base, "%s", nd_rp(A, dir)); struct stat st; if (stat(base, &st)) return;
    if ((st.st_mode & 2) && !(st.st_mode & S_ISVTX)) nd_add(r, ND_HIGH, "Any user can write in a system folder", "sudo chmod o-w the folder", "%s (%s)", dir, what);
    DIR *d = opendir(base); if (!d) return;
    for (struct dirent *e; (e = readdir(d));) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; char p[2000]; snprintf(p, sizeof p, "%s/%s", base, e->d_name); if (lstat(p, &st)) continue; if (S_ISDIR(st.st_mode) && depth > 0) { char q[1300]; if ((size_t)snprintf(q, sizeof q, "%s/%s", dir, e->d_name) < sizeof q) nd_wr_dir(r, A, q, what, depth - 1); } else if (S_ISREG(st.st_mode) && (st.st_mode & 2)) nd_add(r, ND_HIGH, "Any user can change a system file", "sudo chmod o-w the file", "%s/%s (%s)", dir, nd_cs(e->d_name, 100), what); }
    closedir(d);
}
static void nd_h_perms(NdHostA *A) {
    NdRep *r = &A->rep; AuB b = {0}; struct stat st;
    if (nd_rd(A, "/etc/passwd", &b)) { const char *p = (char *)b.p, *e = p + b.n, *l; size_t n; while (nd_line(&p, e, &l, &n)) { char u[40], pw[20] = ""; unsigned id; char t[300]; snprintf(t, sizeof t, "%.*s", (int)(n > 299 ? 299 : n), l); if (sscanf(t, "%39[^:]::%u:", u, &id) == 2) nd_add(r, ND_HIGH, "An account has no password", "sudo passwd <name>, or lock it with sudo passwd -l", "%s in /etc/passwd", u); else if (sscanf(t, "%39[^:]:%19[^:]:%u:", u, pw, &id) != 3) continue; if (!id && strcmp(u, "root")) nd_add(r, ND_HIGH, "Another account has administrator power (uid 0)", "Confirm who created it; normally only root has uid 0.", "%s", u); } }
    if (nd_rd(A, "/etc/shadow", &b)) { const char *p = (char *)b.p, *e = p + b.n, *l; size_t n; while (nd_line(&p, e, &l, &n)) { const char *c = memchr(l, ':', n); if (!c || (size_t)(c - l) + 1 >= n) continue; if (c[1] == ':') nd_add(r, ND_HIGH, "An account has an empty password", "sudo passwd <name>, or lock it with sudo passwd -l", "%.*s", (int)(c - l > 40 ? 40 : c - l), l); else if (!strncmp(c + 1, "$1$", 3)) nd_add(r, ND_MED, "A password is stored with MD5", "Set the password again; the system will use the current method.", "%.*s", (int)(c - l > 40 ? 40 : c - l), l); } } else nd_na(r, "stored passwords (/etc/shadow) and sudo rules: they need root");
    nd_mode(r, nd_rp(A, "/etc/shadow"), 007, ND_HIGH, "The password file is open to every user", "sudo chmod 640 /etc/shadow && sudo chown root:shadow /etc/shadow");
    for (int k = 0; k < 2; k++) { char dir[2][20] = { "/etc/sudoers", "/etc/sudoers.d" }; struct dirent **de = NULL; int c = k ? scandir(nd_rp(A, dir[1]), &de, NULL, alphasort) : 1; for (int i = 0; i < c; i++) { char p[400]; if (k) snprintf(p, sizeof p, "%s/%s", dir[1], de[i]->d_name); else snprintf(p, sizeof p, "%s", dir[0]); if (nd_rd(A, p, &b)) { const char *q = (char *)b.p, *e = q + b.n, *l; size_t n; while (nd_line(&q, e, &l, &n)) if (n && *l != '#' && nd_find(l, n, "NOPASSWD")) nd_add(r, nd_find(l, n, "NOPASSWD: ALL") || nd_find(l, n, "NOPASSWD:ALL") ? ND_MED : ND_LOW, "sudo without a password", "Whoever takes this account becomes root. Remove NOPASSWD, or limit it to one exact command.", "%s: %s", p, nd_clean(l, n, 120)); } if (k) free(de[i]); } if (k && c >= 0) free(de); }
    if (nd_rd(A, "/etc/group", &b)) { static const char *const G[] = { "docker", "lxd", "disk", "sudo", "wheel" }; for (int i = 0; i < 5; i++) { char v[300], k[20]; snprintf(k, sizeof k, "%s:", G[i]); if (!nd_conf((char *)b.p, k, 0, v, sizeof v)) continue; const char *m = strrchr(v, ':'); if (m && m[1]) nd_add(r, i < 3 ? ND_LOW : ND_INFO, i < 3 ? "Membership of this group is the same as being root" : "Accounts that can administer the machine", i < 3 ? "Keep only who needs it; rootless containers avoid the need." : "Confirm the list.", "%s: %s", G[i], nd_cs(m + 1, 160)); } }
    static const char *const S[][2] = { { "/etc/cron.d", "scheduled tasks" }, { "/etc/cron.daily", "scheduled tasks" }, { "/etc/cron.hourly", "scheduled tasks" }, { "/etc/systemd/system", "services" }, { "/etc/profile.d", "runs at login" }, { "/etc/ld.so.conf.d", "library search" }, { "/etc/pam.d", "login" }, { "/etc/ssh", "SSH" } }; for (int i = 0; i < 8; i++) nd_wr_dir(r, A, S[i][0], S[i][1], 1);
    static const char *const F[] = { "/etc/passwd", "/etc/group", "/etc/sudoers", "/etc/crontab", "/etc/hosts", "/etc/ld.so.preload", "/etc/environment" }; for (int i = 0; i < 7; i++) nd_mode(r, nd_rp(A, F[i]), 022 & ~020, ND_HIGH, "Any user can change a system file", "sudo chmod o-w the file");
    if (nd_rd(A, "/etc/ld.so.preload", &b) && b.n > 1) nd_add(r, ND_HIGH, "A library is loaded into every program", "Rare in a normal system and common in hidden malware: find which package owns it (dpkg -S).", "/etc/ld.so.preload: %s", nd_clean((char *)b.p, b.n, 160));
    if (!stat(nd_rp(A, "/tmp"), &st) && (st.st_mode & 2) && !(st.st_mode & S_ISVTX)) nd_add(r, ND_HIGH, "/tmp lets a user delete the files of another", "sudo chmod 1777 /tmp", "mode %04o", (unsigned)st.st_mode & 07777);
    static const char *const B[] = { "/usr/bin", "/usr/local/bin", "/usr/sbin", "/usr/local/sbin", "/bin", "/sbin" }; static const char *const X[] = { "bash", "dash", "sh", "zsh", "env", "find", "vim", "vim.basic", "vi", "nano", "less", "more", "awk", "gawk", "mawk", "perl", "ruby", "node", "php", "gdb", "nmap", "tar", "cp", "mv", "dd", "tee", "sed", "docker", "systemctl", "curl", "wget", "socat", "strace", "make", "git", NULL }; int suid = 0;
    for (int i = 0; i < 4 + (A->live ? 0 : 2); i++) { DIR *d = opendir(nd_rp(A, B[i])); if (!d) continue; for (struct dirent *e; (e = readdir(d));) { char p[600]; snprintf(p, sizeof p, "%s/%s", B[i], e->d_name); if (lstat(nd_rp(A, p), &st) || !S_ISREG(st.st_mode)) continue; if (st.st_mode & 2) nd_add(r, ND_HIGH, "Any user can replace a program", "sudo chmod o-w the file, and reinstall its package", "%s", p); if (!(st.st_mode & S_ISUID)) continue; suid++; int bad = !strncmp(e->d_name, "python", 6) || !strncmp(e->d_name, "perl", 4); for (int k = 0; X[k]; k++) bad |= !strcmp(X[k], e->d_name); if (bad) nd_add(r, ND_HIGH, "A general program runs as its owner for everyone (setuid)", "sudo chmod u-s the file. This gives root to any user, and is a known way to leave a door open.", "%s", p); } closedir(d); }
    nd_ok(r, "%d setuid programs in the program folders", suid);
    if (A->live) {
        const char *h = getenv("HOME"); if (h) { char p[1200]; if (!stat(h, &st) && (st.st_mode & 022)) nd_add(r, ND_HIGH, "Other users can write in your home folder", "chmod go-w ~", "mode %03o", (unsigned)st.st_mode & 0777);
            static const char *const K[] = { ".aws/credentials", ".netrc", ".git-credentials", ".kube/config", ".docker/config.json", ".pgpass", ".npmrc", ".pypirc", ".config/gh/hosts.yml", ".env", ".my.cnf", ".vault-token", ".gnupg" }; for (int i = 0; i < 13; i++) { snprintf(p, sizeof p, "%s/%s", h, K[i]); nd_mode(r, p, 044, i ? ND_MED : ND_HIGH, "A file with keys or passwords can be read by others", "chmod 600 the file"); }
            snprintf(p, sizeof p, "%s/.git-credentials", h); if (!stat(p, &st)) nd_add(r, ND_LOW, "git passwords are stored as plain text", "Use a credential helper with the system keyring, or SSH keys.", "~/.git-credentials"); }
        const char *pt = getenv("PATH"); for (const char *q = pt; q && *q;) { const size_t l = strcspn(q, ":"); char p[1200]; snprintf(p, sizeof p, "%.*s", (int)l, q); if (!l || !strcmp(p, ".")) nd_add(r, ND_MED, "The current folder is in PATH", "Remove the empty item or the dot: a program with the name of a command would run in its place.", "PATH"); else if (!stat(p, &st) && (st.st_mode & 2)) nd_add(r, ND_HIGH, "A PATH folder is open to every user", "chmod o-w the folder", "%s", p); q += l + (q[l] == ':'); }
    }
    au_free(&b);
}
/* ---- nucleo e rede ---- */
static void nd_h_kernel(NdHostA *A) {
    NdRep *r = &A->rep; char v[600]; static const struct { const char *f; int bad, sev; const char *title, *fix; } K[] = {
        { "kernel/randomize_va_space", 0, ND_HIGH, "Memory addresses are not random", "kernel.randomize_va_space=2" }, { "net/ipv4/tcp_syncookies", 0, ND_MED, "No protection against floods of half-open connections", "net.ipv4.tcp_syncookies=1" },
        { "net/ipv4/conf/all/accept_source_route", 1, ND_MED, "Packets may choose their own route", "net.ipv4.conf.all.accept_source_route=0" }, { "net/ipv4/conf/all/accept_redirects", 1, ND_LOW, "Route redirects are accepted", "net.ipv4.conf.all.accept_redirects=0" }, { "net/ipv6/conf/all/accept_redirects", 1, ND_LOW, "IPv6 route redirects are accepted", "net.ipv6.conf.all.accept_redirects=0" },
        { "kernel/kptr_restrict", 0, ND_LOW, "Kernel addresses are visible", "kernel.kptr_restrict=1" }, { "kernel/dmesg_restrict", 0, ND_LOW, "Any user reads the kernel messages", "kernel.dmesg_restrict=1" }, { "kernel/yama/ptrace_scope", 0, ND_LOW, "Programs of a user can read the memory of the others", "kernel.yama.ptrace_scope=1" }, { "kernel/unprivileged_bpf_disabled", 0, ND_MED, "Any user can load kernel programs (BPF)", "kernel.unprivileged_bpf_disabled=1" },
        { "fs/protected_hardlinks", 0, ND_MED, "Link protection is off", "fs.protected_hardlinks=1" }, { "fs/protected_symlinks", 0, ND_MED, "Link protection is off", "fs.protected_symlinks=1" }, { "fs/suid_dumpable", 1, ND_LOW, "Privileged programs leave memory dumps", "fs.suid_dumpable=0" } };
    int read = 0, good = 0; for (size_t i = 0; i < sizeof K / sizeof *K; i++) { char p[120]; snprintf(p, sizeof p, "/proc/sys/%s", K[i].f); if (!nd_sys(A, p, v, sizeof v) || !v[0]) continue; read++; if (atoi(v) == K[i].bad) { char f[200]; snprintf(f, sizeof f, "Write %s in /etc/sysctl.d/90-hardening.conf and run sudo sysctl --system", K[i].fix); nd_add(r, K[i].sev, K[i].title, f, "%s = %s", K[i].f, v); } else good++; }
    if (read) nd_ok(r, "%d of %d kernel settings", good, read); else nd_na(r, "kernel settings: /proc/sys could not be read");
    if (nd_sys(A, "/proc/sys/net/ipv4/ip_forward", v, sizeof v) && atoi(v)) nd_add(r, ND_INFO, "This machine forwards packets between networks", "Normal with containers, virtual machines or a VPN; otherwise net.ipv4.ip_forward=0.", "net.ipv4.ip_forward = 1");
    if (nd_sys(A, "/sys/kernel/security/lsm", v, sizeof v) && !strstr(v, "apparmor") && !strstr(v, "selinux")) nd_add(r, ND_LOW, "No mandatory access control", "Turn on AppArmor or SELinux.", "active: %s", nd_cs(v, 100));
    DIR *d = opendir(nd_rp(A, "/sys/devices/system/cpu/vulnerabilities")); if (d) { AuB m = {0}; int c = 0; for (struct dirent *e; (e = readdir(d));) { char p[400]; if (e->d_name[0] == '.') continue; snprintf(p, sizeof p, "/sys/devices/system/cpu/vulnerabilities/%s", e->d_name); if (nd_sys(A, p, v, sizeof v) && !strncmp(v, "Vulnerable", 10)) { c++; au_fmt(&m, " %s", e->d_name); } } closedir(d); if (c) nd_add(r, ND_MED, "Processor flaws without protection", "Update the kernel and the microcode; remove mitigations=off from the boot line.", "%d:%s", c, (char *)m.p); else nd_ok(r, "no processor flaw is listed as unprotected"); au_free(&m); }
    d = opendir(nd_rp(A, "/sys/class/net")); if (d) { for (struct dirent *e; (e = readdir(d));) { char p[400]; if (e->d_name[0] == '.') continue; snprintf(p, sizeof p, "/sys/class/net/%s/flags", e->d_name); if (!nd_sys(A, p, v, sizeof v) || !(strtoul(v, NULL, 16) & 0x100)) continue; snprintf(p, sizeof p, "/sys/class/net/%s/master", e->d_name); struct stat st; if (!lstat(nd_rp(A, p), &st)) continue; nd_add(r, ND_LOW, "A network card is listening to all traffic", "Normal during a capture; otherwise find the program that turned it on.", "%s", nd_cs(e->d_name, 30)); } closedir(d); }
    AuB b = {0}; if (nd_rd(A, "/proc/net/arp", &b)) { char mac[64][20], ip[64][40]; int n = 0; const char *p = (char *)b.p, *e = p + b.n, *l; size_t ln; nd_line(&p, e, &l, &ln); while (n < 64 && nd_line(&p, e, &l, &ln)) if (sscanf(l, "%39s %*s %*s %19s", ip[n], mac[n]) == 2 && strcmp(mac[n], "00:00:00:00:00:00")) { for (int i = 0; i < n; i++) if (!strcmp(mac[i], mac[n])) nd_add(r, ND_LOW, "Two addresses of the local network lead to the same card", "Normal for a router with two addresses; if one is the gateway and the other a common machine, it is a sign of ARP spoofing.", "%s and %s at %s", ip[i], ip[n], mac[n]); n++; } }
    if (nd_rd(A, "/etc/hosts", &b)) { const char *p = (char *)b.p, *e = p + b.n, *l; size_t ln; while (nd_line(&p, e, &l, &ln)) { char t[300], a[60], h[120]; NdIp x; snprintf(t, sizeof t, "%.*s", (int)(ln > 299 ? 299 : ln), l); if (*t == '#' || sscanf(t, "%59s %119s", a, h) != 2 || !nd_ip_parse(a, strlen(a), &x) || nd_ip_private(&x) || nd_ip_multi(&x) || !strchr(h, '.')) continue; nd_add(r, ND_LOW, "A public name is fixed in /etc/hosts", "If you did not write it, remove it: it sends this machine to an address someone chose.", "%s -> %s", nd_cs(h, 100), a); } }
    au_free(&b);
}
static void nd_op_host(const char *root, const char *ruleset, const char *only, AuB *o) {
    static NdHostA A; memset(&A, 0, sizeof A); A.live = !root || !*root || !strcmp(root, "/");
#ifdef _WIN32
    if (A.live) { au_str(o, "error: op=host reads Linux system files and cannot audit a running Windows. Use MalwareDefense op=persistence and op=harden here, or root=<folder> with the disk of a Linux machine. The other operations work on Windows"); return; }
#endif
    if (!A.live) { snprintf(A.root, sizeof A.root, "%s", root); size_t l = strlen(A.root); while (l && A.root[l - 1] == '/') A.root[--l] = 0; }
    static const char *const S[] = { "ports", "firewall", "ssh", "updates", "permissions", "kernel" }; int any = 0, w[6]; for (int i = 0; i < 6; i++) any |= w[i] = only && nd_has_ci(only, strlen(only), S[i]);
    if (only && *only && !any && strcasecmp(only, "all")) { au_str(o, "error: check takes ports, firewall, ssh, updates, permissions, kernel (one or more, comma separated) or all"); return; }
    for (int i = 0; i < 6; i++) { if (any && !w[i]) continue; if (i == 0) nd_h_ports(&A); else if (i == 1) nd_h_firewall(&A, ruleset); else if (i == 2) nd_h_ssh(&A); else if (i == 3) nd_h_updates(&A); else if (i == 4) nd_h_perms(&A); else nd_h_kernel(&A); }
    au_fmt(o, "Audit of %s, %s UTC, as %s. Read only: nothing was changed.\n", A.live ? "this machine" : A.root, nd_time((double)time(NULL)), geteuid() ? "a normal user" : "root"); nd_print(&A.rep, o); au_free(&A.uids);
}
