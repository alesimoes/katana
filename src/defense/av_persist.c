/* ---------- defense/av_persist.c: o que esta maquina inicia sozinha (so leitura) ----------
 * Lugares onde uma praga se deixa para voltar depois de reiniciar: servicos e timers do systemd, cron, inicializacao da sessao, arquivos do
 * shell, ld.so.preload, chaves de ssh, sudoers, udev, modulos do nucleo, PAM, ganchos de pacotes, inicio do Python, contas, extensoes de navegador e de editor, processos rodando de lugar estranho, LaunchAgents do macOS.
 * root= examina outro disco montado (a maquina suspeita desligada, lida por uma limpa: o jeito mais confiavel). */
typedef struct { char place[28], *path, *what; AvRes *r; long long mtime; } AvPv;
typedef struct { AvPv *v; int n, cap; long denied; const char *root; } AvPvs;
#define AV_PVMAX 20000
static AvPv *av_pv(AvPvs *s, const char *place, const char *path, const char *what) {
    if (s->n >= AV_PVMAX) return NULL;
    if (s->n == s->cap) { const int c = s->cap ? s->cap * 2 : 128; AvPv *q = realloc(s->v, (size_t)c * sizeof *q); if (!q) return NULL; s->v = q; s->cap = c; }
    AvPv *v = &s->v[s->n]; AvRes *r = calloc(1, sizeof *r); if (!r) return NULL;
    memset(v, 0, sizeof *v); snprintf(v->place, sizeof v->place, "%s", place); v->path = strdup(path); v->what = strdup(what); v->r = r;
    struct stat st; if (lstat(path, &st) == 0) { v->mtime = (long long)st.st_mtime; if (S_ISREG(st.st_mode) && (st.st_mode & 022) && st.st_uid == 0) av_hit(r, 15, 0, "writable-by-others", "users other than root can change this startup file"); }
    s->n++; return v;
}
static void av_join(char *o, size_t cap, const char *root, const char *p) { snprintf(o, cap, "%s%s", root, p); }
static int av_temp_path(const char *p) { return !strncmp(p, "/tmp/", 5) || !strncmp(p, "/var/tmp/", 9) || !strncmp(p, "/dev/shm/", 9) || !strncmp(p, "/private/tmp/", 13) || !strncmp(p, "/run/user/", 10); }
static char *g_av_clean[1024]; static int g_av_nclean;      /* programas ja examinados sem suspeita nesta chamada */
/* o comando que o item roda: regras de script no texto, lugar do programa, e o proprio programa examinado */
static void av_cmd(AvPvs *s, AvRes *r, const char *cmd, int deep) {
    AvRes *c = calloc(1, sizeof *c); if (!c) return;
    av_analyze(c, (const uint8_t *)cmd, strlen(cmd), "command", AVK_SCRIPT, 1);
    for (int i = 0; i < c->nf; i++) av_hit(r, c->f[i].pts, c->f[i].known, c->f[i].id, "%s", c->f[i].txt);
    memset(c, 0, sizeof *c);
    if ((av_ifind(cmd, strlen(cmd), "curl ") >= 0 || av_ifind(cmd, strlen(cmd), "wget ") >= 0) && (strstr(cmd, "| sh") || strstr(cmd, "|sh") || strstr(cmd, "| bash") || strstr(cmd, "|bash") || strstr(cmd, "|/bin/") || strstr(cmd, "| /bin/"))) av_hit(r, 60, 0, "download-at-startup", "downloads from the internet and runs it, every time it starts");
    int checked = 0;
    for (const char *p = cmd; *p; ) {
        p += strspn(p, " \t\"'=;&|()<>@-+!:"); const size_t l = strcspn(p, " \t\"'=;&|()<>"); if (!l) break;
        if (*p == '/' && l < 1000) {
            char w[1001]; snprintf(w, sizeof w, "%.*s", (int)l, p);
            if (av_temp_path(w) && strncmp(w, "/run/", 5)) av_hit(r, 40, 0, "runs-from-temp", "uses a file in a temporary folder: %s", w);
            const char *h = strstr(w, "/."); static const char *const OK[] = {"/.local/", "/.config/", "/.cargo/", "/.nvm/", "/.npm", "/.pyenv/", "/.rustup/", "/.asdf/", "/.bun/", "/.deno/", "/.oh-my-zsh", "/.fzf", "/.profile", "/.bash", "/.zsh", "/.sdkman/", "/.cache/", "/.vscode", "/.steam", "/.katana/", "/.var/app/", NULL};
            if (h && h[2] != '.' && h[2] != '/' && h[2]) { int ok = 0; for (int i = 0; OK[i]; i++) ok |= !strncmp(h, OK[i], strlen(OK[i])); if (!ok) av_hit(r, 12, 0, "hidden-folder", "runs from a hidden folder: %s", w); }
            char f[4200]; av_join(f, sizeof f, s->root, w); struct stat st;
            if (deep && checked < 3 && strncmp(w, "/dev/", 5) && stat(f, &st) == 0 && S_ISREG(st.st_mode)) {
                checked++; if (st.st_mode & 002) av_hit(r, 35, 0, "program-writable", "anyone can change the program it runs: %s", w);
                char *rp = realpath(f, NULL), hx[65]; int done = 0; memset(c, 0, sizeof *c);
                for (int i = 0; rp && i < g_av_nclean; i++) done |= !strcmp(g_av_clean[i], rp);      /* o mesmo interpretador aparece em dezenas de itens */
                if (rp && !done && st.st_size < 32 << 20 && av_file(rp, c, hx, &st)) { if (c->known || c->pts >= AV_SUSPECT) av_merge(r, c, w); else if (g_av_nclean < 1024) { g_av_clean[g_av_nclean++] = rp; rp = NULL; } }
                free(rp);
            }
        }
        p += l;
    }
    free(c);
}
typedef void (*AvPvFile)(AvPvs *s, const char *place, const char *path);
static void av_pv_dir(AvPvs *s, const char *place, const char *dir, const char *suf, AvPvFile f, int depth) {
    DIR *d = opendir(dir); if (!d) { if (errno == EACCES) s->denied++; return; }
    for (struct dirent *e; (e = readdir(d)); ) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, ".placeholder")) continue;
        char p[4300]; if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue;
        struct stat st; if (lstat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (depth > 0) av_pv_dir(s, place, p, suf, f, depth - 1); continue; }
        if (*suf && !av_iends(p, suf) && !(strcmp(suf, ".service") == 0 && av_iends(p, ".conf"))) continue;
        if (S_ISLNK(st.st_mode)) {      /* ativacao de servico: o arquivo apontado e lido na pasta dele. Interessa o que aponta para fora do sistema */
            char t[4200]; const ssize_t k = readlink(p, t, sizeof t - 1); if (k <= 0) continue; t[k] = 0;
            if (t[0] == '/' && strncmp(t, "/usr/", 5) && strncmp(t, "/lib/", 5) && strncmp(t, "/etc/", 5) && strcmp(t, "/dev/null") && strncmp(t, "/snap/", 6) && strncmp(t, "/run/", 5) && strncmp(t, "/var/lib/", 9)) { AvPv *v = av_pv(s, place, p, t); if (v) { av_hit(v->r, 10, 0, "link-outside", "points outside the system folders: %s", t); av_cmd(s, v->r, t, 1); } }
            continue;
        }
        if (S_ISREG(st.st_mode)) f(s, place, p);
    }
    closedir(d);
}
static char *av_text(AvPvs *s, const char *path) { size_t n; char *t = (char *)av_slurp(path, 2 << 20, &n, NULL); if (!t && errno == EACCES) s->denied++; if (t) for (size_t i = 0; i < n; i++) if (!t[i]) t[i] = ' '; return t; }
/* chave=valor de um .service, .timer, .desktop: uma entrada com todos os comandos */
static void av_pv_unit(AvPvs *s, const char *place, const char *path) {
    char *t = av_text(s, path), w[3000] = ""; size_t o = 0; if (!t) return;
    static const char *const K[] = {"ExecStart=", "ExecStartPre=", "ExecStartPost=", "ExecStop=", "ExecReload=", "Exec=", "Environment=LD_PRELOAD", "Environment=\"LD_PRELOAD", NULL}; int hid = 0;
    for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) { while (*l == ' ' || *l == '\t') l++; for (int i = 0; K[i]; i++) if (!strncmp(l, K[i], strlen(K[i])) && o + 20 < sizeof w) { o += (size_t)snprintf(w + o, sizeof w - o, "%s%s", o ? " ; " : "", i >= 6 ? l : l + strlen(K[i])); if (o >= sizeof w) o = sizeof w - 1; } if (!strncmp(l, "Hidden=true", 11)) hid = 1; }
    free(t); if (!w[0]) return;
    AvPv *v = av_pv(s, place, path, w); if (!v) return;
    av_cmd(s, v->r, w, 1);
    if (strstr(w, "LD_PRELOAD")) av_hit(v->r, 25, 0, "preload", "forces a library into the program");
    if (hid) av_hit(v->r, 0, 0, "disabled", "marked as hidden (does not start)");
}
static void av_pv_cron(AvPvs *s, const char *place, const char *path) {      /* cada linha e uma entrada */
    char *t = av_text(s, path); if (!t) return;
    for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) {
        while (*l == ' ' || *l == '\t') l++;
        if (!*l || *l == '#') continue;
        const size_t nm = strspn(l, "ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz"); if (nm && l[nm] == '=') { if (!strncmp(l, "LD_PRELOAD", 10)) { AvPv *v = av_pv(s, place, path, l); if (v) av_hit(v->r, 50, 0, "preload", "forces a library into every program"); } continue; }
        AvPv *v = av_pv(s, place, path, l); if (v) av_cmd(s, v->r, l, 1);
    }
    free(t);
}
static void av_pv_script(AvPvs *s, const char *place, const char *path) {      /* o arquivo inteiro e um programa */
    char hx[65]; struct stat st; AvPv *v = av_pv(s, place, path, "(script or program run at startup)"); if (!v) return;
    if (!av_file(path, v->r, hx, &st)) { s->denied++; return; }
}
static void av_pv_shell(AvPvs *s, const char *place, const char *path) {      /* so as linhas com sinal viram entrada; o arquivo inteiro conta uma vez */
    char *t = av_text(s, path); if (!t) return;
    AvPv *v = av_pv(s, place, path, "(read by the shell at login)"); int ln = 0; const int i0 = s->n - 1; (void)v;
    for (char *l = t; l && *l; ) {
        char *e = strchr(l, '\n'); if (e) *e = 0;
        ln++; while (*l == ' ' || *l == '\t') l++;
        if (*l && *l != '#' && i0 >= 0) {
            AvRes *c = calloc(1, sizeof *c); if (!c) break;
            av_cmd(s, c, l, 0);
            if (!strncmp(l, "alias sudo=", 11) || !strncmp(l, "alias su=", 9) || !strncmp(l, "sudo()", 6) || !strncmp(l, "function sudo", 13)) av_hit(c, 45, 0, "fake-sudo", "replaces sudo: can record the password");
            if (strstr(l, "LD_PRELOAD=")) av_hit(c, 35, 0, "preload", "forces a library into every program");
            if (c->pts >= 25) { char w[40]; snprintf(w, sizeof w, "line %d", ln); av_merge(s->v[i0].r, c, w); }
            free(c);
        }
        l = e ? e + 1 : NULL;
    }
    free(t);
}
static void av_pv_keys(AvPvs *s, const char *place, const char *path) {      /* quem entra por ssh sem senha: so o tipo e o comentario, nunca a chave */
    char *t = av_text(s, path); if (!t) return;
    for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) {
        while (*l == ' ') l++;
        if (!*l || *l == '#') continue;
        const char *k = strstr(l, "ssh-"), *k2 = strstr(l, "ecdsa-"), *k3 = strstr(l, "sk-"); if (!k || (k2 && k2 < k)) k = k2; if (!k) k = k3; if (!k) continue;
        const char *b = strchr(k, ' '), *c = b ? strchr(b + 1, ' ') : NULL; char w[400]; snprintf(w, sizeof w, "key %.*s, comment: %.200s", (int)strcspn(k, " "), k, c ? c + 1 : "(none)");
        AvPv *v = av_pv(s, place, path, w); if (v && k > l) av_hit(v->r, 5, 0, "key-options", "has options before the key (a forced command or limits): read the line");
    }
    free(t);
}
static void av_pv_grep(AvPvs *s, const char *place, const char *path, const char *need, int pts, const char *id, const char *why) {
    char *t = av_text(s, path); if (!t) return;
    for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) { while (*l == ' ' || *l == '\t') l++; if (!*l || *l == '#' || (*need && !strstr(l, need))) continue; AvPv *v = av_pv(s, place, path, l); if (v) { av_hit(v->r, pts, 0, id, "%s", why); av_cmd(s, v->r, l, 1); } }
    free(t);
}
static void av_pv_udev(AvPvs *s, const char *place, const char *path) { char *t = av_text(s, path); if (!t) return; for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) { const char *q = strstr(l, "RUN+="); if (!q) q = strstr(l, "RUN="); if (*l == '#' || !q) continue; AvPv *v = av_pv(s, place, path, q); if (v) av_cmd(s, v->r, strchr(q, '=') + 1, 1); } free(t); }
static void av_pv_sudo(AvPvs *s, const char *place, const char *path) { av_pv_grep(s, place, path, "NOPASSWD", 5, "sudo-without-password", "gives administrator power without asking for a password"); }

/* lugares menos lembrados: modulos do nucleo, login (PAM), ganchos do gerenciador de pacotes, bibliotecas, contas, inicio do Python */
static void av_pv_mods(AvPvs *s, const char *place, const char *path) { char *t = av_text(s, path); if (!t) return; for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) { while (*l == ' ' || *l == '\t') l++; if (*l && *l != '#' && *l != ';') av_pv(s, place, path, l); } free(t); }
static void av_pv_modprobe(AvPvs *s, const char *place, const char *path) { char *t = av_text(s, path); if (!t) return; for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) { while (*l == ' ' || *l == '\t') l++; if (strncmp(l, "install ", 8)) continue; const char *c = strchr(l + 8, ' '); if (!c || strstr(c, "/bin/true") || strstr(c, "/bin/false")) continue; AvPv *v = av_pv(s, place, path, l); if (v) av_cmd(s, v->r, c, 1); } free(t); }
static void av_pv_pam(AvPvs *s, const char *place, const char *path) {
    char *t = av_text(s, path); if (!t) return;
    for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) {
        while (*l == ' ' || *l == '\t') l++;
        if (!*l || *l == '#') continue;
        const char *x = strstr(l, "pam_exec.so"), *a = strstr(l, " /"); if (!a) a = strstr(l, "\t/");
        const int odd = a && strstr(a, ".so") && strncmp(a + 1, "/lib/", 5) && strncmp(a + 1, "/lib64/", 7) && strncmp(a + 1, "/usr/lib", 8);
        if (!x && !odd) continue;
        AvPv *v = av_pv(s, place, path, l); if (!v) continue;
        if (x) { av_hit(v->r, strstr(l, "expose_authtok") ? 50 : 15, 0, "login-runs-program", "%s at every login", strstr(l, "expose_authtok") ? "hands the typed password to a program" : "runs a program"); av_cmd(s, v->r, x + 11, 1); }
        if (odd) av_hit(v->r, 45, 0, "login-module-outside", "a login module outside the system folders can record or accept passwords");
    }
    free(t);
}
static void av_pv_apt(AvPvs *s, const char *place, const char *path) { char *t = av_text(s, path); if (!t) return; for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) { while (*l == ' ' || *l == '\t') l++; if (*l == '/' || *l == '#' || (!strstr(l, "Invoke") && !strstr(l, "Pre-Install-Pkgs"))) continue; AvPv *v = av_pv(s, place, path, l); if (v) av_cmd(s, v->r, l, 1); } free(t); }
static void av_pv_ldconf(AvPvs *s, const char *place, const char *path) { char *t = av_text(s, path); if (!t) return; for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) { while (*l == ' ') l++; if (*l != '/') continue; const int tmp = av_temp_path(l), home = !strncmp(l, "/home/", 6); AvPv *v = av_pv(s, place, path, l); if (v && (tmp || home)) av_hit(v->r, tmp ? 50 : 20, 0, "library-folder", "every program looks for libraries in %s folder", tmp ? "a temporary" : "a user's"); } free(t); }
static void av_pv_pth(AvPvs *s, const char *place, const char *path) {
    char *t = av_text(s, path); if (!t) return;
    const char *b = av_basename(path); const int cust = !strcmp(b, "sitecustomize.py") || !strcmp(b, "usercustomize.py");
    if (cust) { AvPv *v = av_pv(s, place, path, "(runs each time Python starts)"); if (v) { av_hit(v->r, 5, 0, "python-startup", "runs each time Python starts"); av_cmd(s, v->r, t, 0); } free(t); return; }
    for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) { if (strncmp(l, "import ", 7) && strncmp(l, "import\t", 7)) continue; AvPv *v = av_pv(s, place, path, l); if (!v) continue; av_cmd(s, v->r, l, 0); const size_t n = strlen(l); if (av_ifind(l, n, "exec(") >= 0 && (av_ifind(l, n, "base64") >= 0 || av_ifind(l, n, "urlopen") >= 0 || av_ifind(l, n, "zlib") >= 0 || av_ifind(l, n, "subprocess") >= 0)) av_hit(v->r, 55, 0, "python-startup", "decodes or downloads code and runs it each time Python starts"); }
    free(t);
}
static void av_pv_python(AvPvs *s, const char *lib) {      /* <lib>/python3.X/{site,dist}-packages: so os arquivos de inicio */
    DIR *d = opendir(lib); if (!d) return;
    for (struct dirent *e; (e = readdir(d)); ) if (!strncmp(e->d_name, "python", 6)) { static const char *const P[] = {"site-packages", "dist-packages"}; for (int i = 0; i < 2; i++) { char q[2300]; snprintf(q, sizeof q, "%.1800s/%.200s/%s", lib, e->d_name, P[i]); av_pv_dir(s, "python startup", q, ".pth", av_pv_pth, 0); av_pv_dir(s, "python startup", q, "customize.py", av_pv_pth, 0); } }
    closedir(d);
}
static void av_pv_passwd(AvPvs *s, const char *place, const char *path) {
    char *t = av_text(s, path); if (!t) return;
    for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) {
        const size_t u = strcspn(l, ":"); const char *q = l[u] ? strchr(l + u + 1, ':') : NULL; if (!q) continue;
        const long id = atol(q + 1); const char *sh = strrchr(l, ':') + 1; const int in = *sh && !strstr(sh, "nologin") && !strstr(sh, "/false") && !strstr(sh, "/sync"); char w[200]; snprintf(w, sizeof w, "user %.*s, number %ld, shell %.60s", (int)(u < 60 ? u : 60), l, id, sh);
        const int two = !id && (u != 4 || strncmp(l, "root", 4)), nopw = q - (l + u) == 1; if (!two && !nopw && !(in && id > 0 && id < 1000 && strstr(sh, "sh"))) continue;
        AvPv *v = av_pv(s, place, path, w); if (!v) continue;
        if (two) av_hit(v->r, 60, 0, "second-root", "another user with the power of root");
        if (nopw) av_hit(v->r, 50, 0, "no-password", "enters without a password");
        if (!two && !nopw) av_hit(v->r, 10, 0, "service-user-with-shell", "an account of the system that can open a session");
    }
    free(t);
}
/* sinais num comando do Windows (tarefa agendada, chave Run) */
static void av_win_cmd(AvPvs *s, AvRes *r, const char *w) {
    av_cmd(s, r, w, 0); const size_t l = strlen(w);
    if (av_ifind(w, l, "\\appdata\\") >= 0 || av_ifind(w, l, "\\temp\\") >= 0 || av_ifind(w, l, "%appdata%") >= 0 || av_ifind(w, l, "\\users\\public\\") >= 0) av_hit(r, 25, 0, "runs-from-user-folder", "runs from a user or temporary folder (some updaters do it too)");
    if (av_ifind(w, l, "powershell") >= 0 || av_ifind(w, l, "mshta") >= 0 || av_ifind(w, l, "wscript") >= 0 || av_ifind(w, l, "rundll32") >= 0) av_hit(r, 10, 0, "starts-interpreter", "starts an interpreter or a program that runs the code of others");
}
/* disco do Windows montado: pastas de inicializacao e tarefas agendadas (XML em UTF-16) */
static void av_pv_wintask(AvPvs *s, const char *place, const char *path) {
    size_t n; uint8_t *t = av_slurp(path, 2 << 20, &n, NULL); if (!t) { if (errno == EACCES) s->denied++; return; }
    size_t m = 0; if (n > 2 && t[0] == 0xFF && t[1] == 0xFE) { for (size_t i = 2; i + 1 < n; i += 2) t[m++] = t[i + 1] || !t[i] ? '?' : t[i]; t[m] = 0; } else { m = n; for (size_t i = 0; i < n; i++) if (!t[i]) t[i] = ' '; }
    char w[1200] = ""; for (const char *p = (char *)t; (p = strstr(p, "<Command>")); ) { p += 9; const char *e = strstr(p, "</Command>"); if (!e) break; const char *a = strstr(e, "<Arguments>"), *b = a ? strstr(a, "</Arguments>") : NULL; const size_t k = strlen(w); snprintf(w + k, sizeof w - k, "%s%.*s %.*s", k ? " ; " : "", (int)(e - p > 400 ? 400 : e - p), p, b ? (int)(b - a - 11 > 400 ? 400 : b - a - 11) : 0, b ? a + 11 : ""); p = e; }
    free(t); if (!w[0]) return;
    AvPv *v = av_pv(s, place, path, w); if (!v) return;
    av_win_cmd(s, v->r, w);
}
static void av_pv_windows(AvPvs *s, const char *rt) {
    char p[2600]; struct stat st; snprintf(p, sizeof p, "%.1000s/Windows/System32", rt); if (stat(p, &st) != 0) return;
    snprintf(p, sizeof p, "%.1000s/Windows/System32/Tasks", rt); av_pv_dir(s, "windows task", p, "", av_pv_wintask, 8);
    snprintf(p, sizeof p, "%.1000s/ProgramData/Microsoft/Windows/Start Menu/Programs/StartUp", rt); av_pv_dir(s, "windows startup folder", p, "", av_pv_script, 0);
    char u[1100]; snprintf(u, sizeof u, "%.1000s/Users", rt); DIR *d = opendir(u);
    for (struct dirent *e; d && (e = readdir(d)); ) if (e->d_name[0] != '.') { snprintf(p, sizeof p, "%.1000s/%.255s/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/Startup", u, e->d_name); av_pv_dir(s, "windows startup folder", p, "", av_pv_script, 0); }
    if (d) closedir(d);
}

#ifdef _WIN32
/* chaves Run e RunOnce do registro: o que cada uma inicia no login */
static void av_pv_run_keys(AvPvs *s) {
    static const char *const K[] = {"Software\\Microsoft\\Windows\\CurrentVersion\\Run", "Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce"};
    for (int i = 0; i < 6; i++) {      /* do usuario, da maquina, e a vista de 32 bits da maquina */
        HKEY k; const HKEY top = i < 2 ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE;
        const LONG e = RegOpenKeyExA(top, K[i & 1], 0, KEY_READ | (i >= 4 ? KEY_WOW64_32KEY : KEY_WOW64_64KEY), &k); if (e != ERROR_SUCCESS) { if (e == ERROR_ACCESS_DENIED) s->denied++; continue; }
        for (DWORD n = 0;; n++) {
            char name[300], val[2100], p[700]; DWORD nl = sizeof name, vl = sizeof val - 1, ty = 0; const LONG r = RegEnumValueA(k, n, name, &nl, NULL, &ty, (BYTE *)val, &vl);
            if (r == ERROR_MORE_DATA) continue;
            if (r != ERROR_SUCCESS) break;
            if (ty != REG_SZ && ty != REG_EXPAND_SZ) continue;
            val[vl] = 0; snprintf(p, sizeof p, "%s\\%s\\%s%s", i < 2 ? "HKCU" : "HKLM", K[i & 1], name, i >= 4 ? " (32 bits)" : ""); AvPv *v = av_pv(s, "registry run key", p, val); if (!v) continue;
            av_win_cmd(s, v->r, val);
        }
        RegCloseKey(k);
    }
}
#endif

/* extensoes de navegador: valor de texto de uma chave, sem leitor de JSON completo (o manifesto e curto e so serve para mostrar) */
static int av_jval(const char *t, const char *key, int top, char *o, size_t cap) {
    char k[80]; snprintf(k, sizeof k, "\"%s\"", key); o[0] = 0; const char *from = t; int dep = 0;
    for (const char *p = t; (p = strstr(p, k)); ) {
        if (top) { int bad = 0; for (; from < p; from++) { if (*from == '"') { for (from++; from < p && *from != '"'; from++) if (*from == '\\') from++; if (from >= p) { bad = 1; break; } } else if (*from == '{' || *from == '[') dep++; else if (*from == '}' || *from == ']') dep--; } if (bad || dep != 1) { p++; continue; } }      /* so no primeiro nivel do objeto */
        p += strlen(k); const char *q = p + strspn(p, " \t\r\n"); if (*q != ':') continue; q++; q += strspn(q, " \t\r\n"); if (*q != '"') continue; q++; size_t n = 0; while (q[n] && q[n] != '"' && n + 1 < cap) { if (q[n] == '\\' && q[n + 1]) n++; n++; } snprintf(o, cap, "%.*s", (int)n, q); return 1; }
    return 0;
}
static void av_pv_chrome(AvPvs *s, const char *prof) {      /* <perfil>/Extensions/<id>/<versao>/manifest.json */
    char d1[4200]; snprintf(d1, sizeof d1, "%s/Extensions", prof); DIR *a = opendir(d1); if (!a) return;
    for (struct dirent *e; (e = readdir(a)); ) {
        if (e->d_name[0] == '.' || strlen(e->d_name) != 32) continue;
        char d2[4600]; snprintf(d2, sizeof d2, "%s/%s", d1, e->d_name); DIR *b = opendir(d2); if (!b) continue;
        for (struct dirent *g; (g = readdir(b)); ) {
            if (g->d_name[0] == '.') continue;
            char m[5200], nm[300], up[300], w[900]; snprintf(m, sizeof m, "%s/%s/manifest.json", d2, g->d_name); size_t n; char *t = (char *)av_slurp(m, 1 << 20, &n, NULL); if (!t) continue;
            av_jval(t, "name", 1, nm, sizeof nm);
            if (!strncmp(nm, "__MSG_", 6)) { char k[120]; snprintf(k, sizeof k, "%.110s", nm + 6); if (strlen(k) > 2) k[strlen(k) - 2] = 0; static const char *const L[] = {"en", "en_US", "pt_BR"}; for (int i = 0; i < 3; i++) { char f[5300]; snprintf(f, sizeof f, "%s/%s/_locales/%s/messages.json", d2, g->d_name, L[i]); size_t mn; char *x = (char *)av_slurp(f, 4 << 20, &mn, NULL); if (!x) continue; char q[130]; snprintf(q, sizeof q, "\"%s\"", k); const long at = av_ifind(x, mn, q); if (at >= 0) av_jval(x + at, "message", 0, nm, sizeof nm); free(x); if (at >= 0) break; } }
            av_jval(t, "update_url", 1, up, sizeof up);
            static const char *const P[] = {"<all_urls>", "\"debugger\"", "\"nativeMessaging\"", "\"proxy\"", "\"cookies\"", "\"webRequestBlocking\"", "\"management\"", "\"clipboardRead\""}; char pl[200] = ""; int np = 0;
            for (int i = 0; i < 8; i++) if (strstr(t, P[i])) { np++; strncat(pl, P[i], sizeof pl - strlen(pl) - 2); strcat(pl, " "); }
            snprintf(w, sizeof w, "%s (%s) %s%s", nm[0] ? nm : "?", e->d_name, np ? "strong permissions: " : "", pl); AvPv *v = av_pv(s, "browser extension", m, w);
            if (v && !strstr(up, "google.com") && !strstr(up, "microsoft.com") && !strstr(up, "opera.com")) av_hit(v->r, 25, 0, "not-from-store", "does not update from a known extension store: installed by hand or by another program");
            if (v && strstr(pl, "all_urls") && strstr(pl, "debugger")) av_hit(v->r, 15, 0, "strong-permissions", "can read and control every page");
            free(t);
        }
        closedir(b);
    }
    closedir(a);
}
static void av_pv_browsers(AvPvs *s, const char *home) {
    static const char *const B[] = {".config/google-chrome", ".config/chromium", ".config/BraveSoftware/Brave-Browser", ".config/microsoft-edge", ".config/vivaldi", ".var/app/com.google.Chrome/config/google-chrome", "snap/chromium/common/chromium", "Library/Application Support/Google/Chrome", "Library/Application Support/BraveSoftware/Brave-Browser", "Library/Application Support/Microsoft Edge", NULL};
    for (int i = 0; B[i]; i++) { char b[2200]; snprintf(b, sizeof b, "%s/%s", home, B[i]); DIR *d = opendir(b); for (struct dirent *e; d && (e = readdir(d)); ) if (!strcmp(e->d_name, "Default") || !strncmp(e->d_name, "Profile ", 8)) { char p[2600]; snprintf(p, sizeof p, "%s/%s", b, e->d_name); av_pv_chrome(s, p); } if (d) closedir(d); }
    static const char *const F[] = {".mozilla/firefox", "snap/firefox/common/.mozilla/firefox", ".var/app/org.mozilla.firefox/.mozilla/firefox", "Library/Application Support/Firefox/Profiles", NULL};
    for (int i = 0; F[i]; i++) {
        char b[2200]; snprintf(b, sizeof b, "%s/%s", home, F[i]); DIR *d = opendir(b);
        for (struct dirent *e; d && (e = readdir(d)); ) {
            if (e->d_name[0] == '.') continue;
            char f[2600]; snprintf(f, sizeof f, "%s/%s/extensions.json", b, e->d_name); size_t n; char *t = (char *)av_slurp(f, 16 << 20, &n, NULL); if (!t) continue;
            for (char *p = t; (p = strstr(p, "\"defaultLocale\":{")); p += 17) { char nm[200], id[200] = "", w[500], src[300] = ""; av_jval(p, "name", 0, nm, sizeof nm); char *back = p; while (back > t && strncmp(back, "{\"id\":\"", 7)) back--; if (!strncmp(back, "{\"id\":\"", 7)) snprintf(id, sizeof id, "%.*s", (int)strcspn(back + 7, "\""), back + 7);
                char *nx = strstr(p + 17, "\"defaultLocale\":{"); const char sv = nx ? *nx : 0; if (nx) *nx = 0; av_jval(p, "sourceURI", 0, src, sizeof src); const int sys = strstr(p, "\"location\":\"app-") && !strstr(p, "\"location\":\"app-profile\""); if (nx) *nx = sv;
                if (sys) continue;
                snprintf(w, sizeof w, "%s (%s)", nm, id); AvPv *v = av_pv(s, "browser extension", f, w); if (v && !strstr(src, "mozilla.org") && !strstr(src, "mozilla.net")) av_hit(v->r, 15, 0, "not-from-store", "has no store address recorded"); }
            free(t);
        }
        if (d) closedir(d);
    }
}
#ifdef __linux__
static void av_exe_signs(AvRes *r, const char *x, const char *c) {      /* x = programa (readlink de /proc/N/exe), c = linha de comando */
    const int del = strstr(x, " (deleted)") != NULL, mem = !strncmp(x, "/memfd:", 7), tmp = av_temp_path(x);
    if (mem) av_hit(r, 40, 0, "runs-from-memory", "the program exists only in memory, with no file (containers and some launchers do it too)");
    if (tmp) av_hit(r, 30, 0, "runs-from-temp", "runs from a temporary folder (portable applications do it too)");
    if (tmp && del) av_hit(r, 30, 0, "deleted-program", "its file was erased while it runs");
    if (c[0] == '[') av_hit(r, 45, 0, "false-kernel-name", "uses a name in brackets, like a kernel task, but has a program file");
}
static void av_pv_procs(AvPvs *s) {
    DIR *d = opendir("/proc"); if (!d) return;
    for (struct dirent *e; (e = readdir(d)); ) {
        if (!isdigit((unsigned char)e->d_name[0])) continue;
        char p[300], x[4200], c[600] = "", w[5000]; snprintf(p, sizeof p, "/proc/%s/exe", e->d_name); const ssize_t k = readlink(p, x, sizeof x - 1); if (k <= 0) { if (errno == EACCES) s->denied++; continue; }
        x[k] = 0; snprintf(p, sizeof p, "/proc/%s/cmdline", e->d_name); size_t n = 0; char *t = (char *)av_slurp(p, 500, &n, NULL); if (t) { for (size_t i = 0; i + 1 < n; i++) if (!t[i]) t[i] = ' '; snprintf(c, sizeof c, "%s", t); free(t); }
        const int del = strstr(x, " (deleted)") != NULL, mem = !strncmp(x, "/memfd:", 7), tmp = av_temp_path(x); if (!tmp && !mem && c[0] != '[' && !(del && av_ifind(c, strlen(c), "stratum") >= 0)) continue;
        snprintf(w, sizeof w, "process %s: %s", e->d_name, c); snprintf(p, sizeof p, "/proc/%s/exe", e->d_name); AvPv *v = av_pv(s, "running process", x, w); if (!v) continue;
        av_exe_signs(v->r, x, c);
    }
    closedir(d);
}
#endif
static int av_pv_cmp(const void *a, const void *b) { const AvPv *x = a, *y = b; if (x->r->pts != y->r->pts) return y->r->pts - x->r->pts; const int c = strcmp(x->place, y->place); return c ? c : strcmp(x->path, y->path); }
static void av_pv_print(AvOut *o, const AvPvs *s, int all) {
    for (int i = 0; i < s->n; i++) {
        AvPv *v = &s->v[i]; if (v->r->pts < 10 && !all) continue;
        char d[40]; av_date(v->mtime, d, sizeof d); av_p(o, "\n[%s, score %d] %s: %s%s%s\n    %.400s\n", v->r->pts >= AV_SUSPECT ? "SUSPICIOUS" : v->r->pts >= 10 ? "look" : "ok", v->r->pts, v->place, AV_CLEAN(v->path), v->mtime ? "  changed " : "", v->mtime ? d : "", AV_CLEAN(v->what)); av_print_finds(o, v->r);
    }
}
static void av_pv_free(AvPvs *s) { for (int i = 0; i < s->n; i++) { free(s->v[i].path); free(s->v[i].what); free(s->v[i].r); } while (g_av_nclean) free(g_av_clean[--g_av_nclean]); free(s->v); s->v = NULL; s->n = 0; }
static int av_op_persistence(AvOut *o, const char *root, int all) {
    if (!av_rules_init()) return av_err(o, "%s", g_avr.err);
    char rt[1000] = ""; struct stat st; if (root && *root && strcmp(root, "/")) { snprintf(rt, sizeof rt, "%s", root); size_t l = strlen(rt); while (l > 1 && rt[l - 1] == '/') rt[--l] = 0; if (stat(rt, &st) != 0 || !S_ISDIR(st.st_mode)) return av_err(o, "root must be the folder where the other disk is mounted"); }
    AvPvs s = {.root = rt}; char p[4300]; g_av_deadline = av_now() + 120;
    #define AV_AT(x) (av_join(p, sizeof p, rt, x), p)
    static const char *const UD[] = {"/etc/systemd/system", "/run/systemd/system", "/usr/local/lib/systemd/system", "/usr/lib/systemd/system", "/etc/systemd/user"};
    for (int i = 0; i < 5; i++) av_pv_dir(&s, "system service", AV_AT(UD[i]), ".service", av_pv_unit, 1);
    if (lstat(AV_AT("/lib"), &st) == 0 && S_ISDIR(st.st_mode)) av_pv_dir(&s, "system service", AV_AT("/lib/systemd/system"), ".service", av_pv_unit, 1);
    av_pv_cron(&s, "cron", AV_AT("/etc/crontab")); av_pv_dir(&s, "cron", AV_AT("/etc/cron.d"), "", av_pv_cron, 0); av_pv_dir(&s, "cron", AV_AT("/var/spool/cron"), "", av_pv_cron, 1); av_pv_dir(&s, "at job", AV_AT("/var/spool/at"), "", av_pv_script, 1);
    static const char *const cron_dirs[] = {"/etc/cron.hourly", "/etc/cron.daily", "/etc/cron.weekly", "/etc/cron.monthly"}; for (int i = 0; i < 4; i++) av_pv_dir(&s, "cron", AV_AT(cron_dirs[i]), "", av_pv_script, 0);
    av_pv_dir(&s, "session startup", AV_AT("/etc/xdg/autostart"), ".desktop", av_pv_unit, 0); av_pv_dir(&s, "init script", AV_AT("/etc/init.d"), "", av_pv_script, 0);
    if (lstat(AV_AT("/etc/rc.local"), &st) == 0) av_pv_script(&s, "init script", p);
    static const char *const SH[] = {"/etc/profile", "/etc/bash.bashrc", "/etc/bashrc", "/etc/zsh/zshrc", "/etc/environment"}; for (int i = 0; i < 5; i++) if (lstat(AV_AT(SH[i]), &st) == 0) av_pv_shell(&s, "shell startup", p);
    av_pv_dir(&s, "shell startup", AV_AT("/etc/profile.d"), "", av_pv_shell, 0);
    if (lstat(AV_AT("/etc/ld.so.preload"), &st) == 0) av_pv_grep(&s, "ld.so.preload", p, "", 50, "preload", "this library is forced into EVERY program: almost no system needs it, and rootkits use it");
    if (lstat(AV_AT("/etc/sudoers"), &st) == 0) av_pv_sudo(&s, "sudo rule", p);
    av_pv_dir(&s, "sudo rule", AV_AT("/etc/sudoers.d"), "", av_pv_sudo, 0); av_pv_dir(&s, "udev rule", AV_AT("/etc/udev/rules.d"), "", av_pv_udev, 0);
    static const char *const GN[] = {"/etc/systemd/system-generators", "/usr/local/lib/systemd/system-generators", "/run/systemd/system-generators", "/etc/NetworkManager/dispatcher.d", "/etc/update-motd.d", "/etc/X11/Xsession.d", "/etc/kernel/postinst.d"}; for (int i = 0; i < 7; i++) av_pv_dir(&s, i < 3 ? "service generator" : i == 3 ? "network script" : i == 4 ? "login message script" : i == 5 ? "session startup" : "kernel update script", AV_AT(GN[i]), "", av_pv_script, 1);
    av_pv_dir(&s, "user service", AV_AT("/usr/lib/systemd/user"), ".service", av_pv_unit, 1);
    av_pv_dir(&s, "kernel module", AV_AT("/etc/modules-load.d"), ".conf", av_pv_mods, 0); av_pv_mods(&s, "kernel module", AV_AT("/etc/modules")); av_pv_dir(&s, "kernel module", AV_AT("/etc/modprobe.d"), ".conf", av_pv_modprobe, 0);
    av_pv_dir(&s, "login rule", AV_AT("/etc/pam.d"), "", av_pv_pam, 0); av_pv_dir(&s, "package manager hook", AV_AT("/etc/apt/apt.conf.d"), "", av_pv_apt, 0); av_pv_dir(&s, "library folder", AV_AT("/etc/ld.so.conf.d"), ".conf", av_pv_ldconf, 0);
    if (lstat(AV_AT("/etc/passwd"), &st) == 0) av_pv_passwd(&s, "account", p);
    av_pv_python(&s, AV_AT("/usr/lib")); av_pv_python(&s, AV_AT("/usr/local/lib")); if (lstat(AV_AT("/etc/ssh/sshrc"), &st) == 0) av_pv_script(&s, "ssh login script", p);
    if (*rt) av_pv_windows(&s, rt);
#ifdef _WIN32
    else { const char *sd = getenv("SystemDrive"); av_pv_windows(&s, sd && *sd ? sd : "C:"); av_pv_run_keys(&s); }
#endif
    static const char *const LA[] = {"/Library/LaunchAgents", "/Library/LaunchDaemons"}; for (int i = 0; i < 2; i++) av_pv_dir(&s, "launch agent", AV_AT(LA[i]), ".plist", av_pv_script, 0);
    /* pastas de usuario: as legiveis em /home, /Users e /root; sem root=, tambem a do usuario atual */
    char (*h)[1100] = calloc(66, sizeof *h); int nh = 0; if (!h) return av_err(o, "out of memory");
    if (!*rt) av_home(h[nh++], 1100);
    static const char *const HR[] = {"/home", "/Users"}; for (int i = 0; i < 2; i++) { DIR *d = opendir(AV_AT(HR[i])); for (struct dirent *e; d && nh < 64 && (e = readdir(d)); ) { if (e->d_name[0] == '.') continue; snprintf(h[nh], 1100, "%.800s/%.255s", p, e->d_name); if (nh && !strcmp(h[nh], h[0]) && !*rt) continue; if (stat(h[nh], &st) == 0 && S_ISDIR(st.st_mode)) nh++; } if (d) closedir(d); }
    snprintf(h[nh], 1100, "%.1099s", AV_AT("/root")); if (strcmp(h[nh], h[0]) || *rt) nh++;
    for (int i = 0; i < nh; i++) {
        char q[4300];
        #define AV_HM(x) (snprintf(q, sizeof q, "%s/%s", h[i], x), q)
        av_pv_dir(&s, "user service", AV_HM(".config/systemd/user"), ".service", av_pv_unit, 1); av_pv_dir(&s, "session startup", AV_HM(".config/autostart"), ".desktop", av_pv_unit, 0); av_pv_dir(&s, "launch agent", AV_HM("Library/LaunchAgents"), ".plist", av_pv_script, 0);
        static const char *const F[] = {".bashrc", ".bash_profile", ".bash_login", ".profile", ".zshrc", ".zprofile", ".zshenv", ".xprofile", ".xsessionrc", ".bash_logout", ".config/fish/config.fish"}; for (int k = 0; k < 11; k++) if (lstat(AV_HM(F[k]), &st) == 0) av_pv_shell(&s, "shell startup", q);
        static const char *const K[] = {".ssh/authorized_keys", ".ssh/authorized_keys2"}; for (int k = 0; k < 2; k++) if (lstat(AV_HM(K[k]), &st) == 0) av_pv_keys(&s, "ssh key", q);
        if (lstat(AV_HM(".ssh/rc"), &st) == 0) av_pv_script(&s, "ssh login script", q);
        av_pv_python(&s, AV_HM(".local/lib")); av_pv_dir(&s, "session startup", AV_HM(".config/plasma-workspace/env"), "", av_pv_script, 0); if (lstat(AV_HM(".gitconfig"), &st) == 0) av_pv_grep(&s, "git hook folder", q, "hooksPath", 8, "git-hooks", "every git command runs scripts from this folder");
        static const char *const ED[] = {".vscode/extensions", ".vscode-oss/extensions", ".cursor/extensions", ".windsurf/extensions"}; for (int k = 0; k < 4; k++) { DIR *d = opendir(AV_HM(ED[k])); for (struct dirent *e; d && (e = readdir(d)); ) if (e->d_name[0] != '.' && strcmp(e->d_name, "extensions.json")) { char m[4600]; snprintf(m, sizeof m, "%.4200s/%.255s", q, e->d_name); av_pv(&s, "editor extension", m, e->d_name); } if (d) closedir(d); }
        av_pv_browsers(&s, h[i]);
        #undef AV_HM
    }
    #undef AV_AT
    free(h);
#ifdef __linux__
    if (!*rt) av_pv_procs(&s);
#endif
    const int late = av_late(); g_av_deadline = 0; if (s.n) qsort(s.v, (size_t)s.n, sizeof *s.v, av_pv_cmp);
    int sus = 0, wk = 0; for (int i = 0; i < s.n; i++) { if (s.v[i].r->pts >= AV_SUSPECT) sus++; else if (s.v[i].r->pts >= 10) wk++; }
    av_p(o, "%s: %d startup items read (nothing was changed): %d suspicious, %d worth a look\n", *rt ? AV_CLEAN(rt) : "This machine", s.n, sus, wk);
    if (s.denied) av_p(o, "NOT examined: %ld place(s) without permission. Run `sudo katana malware persistence` in a terminal to include them.\n", s.denied);
    if (late) av_p(o, "INCOMPLETE: stopped by the time limit.\n");
    av_pv_print(o, &s, all);
    av_p(o, "\nitems by place:"); for (int i = 0; i < s.n; i++) { int first = 1, c = 0; for (int j = 0; j < i; j++) if (!strcmp(s.v[j].place, s.v[i].place)) { first = 0; break; } if (!first) continue; for (int j = i; j < s.n; j++) c += !strcmp(s.v[j].place, s.v[i].place); av_p(o, " %s %d;", s.v[i].place, c); }
    av_p(o, "\nAsk the user about each item before removing anything: an unknown name is not a proof. all=true lists every item. ssh keys and extensions nobody recognizes deserve attention even with no sign.\n");
    av_pv_free(&s); av_end(o, 1); return 0;
}
