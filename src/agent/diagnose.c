/* ---------- diagnostico de comandos: uma dica curta junto do erro ----------
 * Quando um comando falha, o motor reconhece as causas comuns na saida (programa que nao existe, modulo que falta,
 * caminho errado, permissao, porta ocupada, pip bloqueado pelo sistema, processo morto) e acrescenta UMA dica com o
 * proximo passo. O modelo pequeno deixa de repetir o mesmo comando e passa a corrigir a causa.
 * N9 (2026-12-03): a dica conhece a maquina (diag_which, diag_py): no agente.log de 7 dias, 30 de 221 Bash falharam e quase
 * todas por ambiente (python sem python3, pip recusado pelo PEP 668, modulo do Node que e um caminho, adb sem aparelho,
 * codigo 143). A dica diz a alternativa que funciona AQUI (venv disponivel ou nao, .venv ja existente, pipx, pacote do apt). */
static const char *g_diag_dir;     /* pasta onde o comando terminou (o Bash informa); NULL = getcwd */

/* 1 se name e um executavel no PATH do Bash (PATH do katana mais as pastas usuais do usuario); caminho em full */
static int diag_which(const char *name, char *full, size_t cap) {
#ifdef _WIN32
    return win_which(name, full, cap);
#else
    char dirs[8][600]; int nd = 0;
    const char *h = getenv("HOME");
    if (h && *h) {
        static const char *const rel[] = { ".local/bin", ".cargo/bin", "go/bin", NULL };
        for (int i = 0; rel[i] && nd < 7; i++) snprintf(dirs[nd++], sizeof dirs[0], "%.560s/%s", h, rel[i]);
    }
    snprintf(dirs[nd++], sizeof dirs[0], "/usr/local/go/bin");
    const char *p = getenv("PATH");
    if (!p || !*p) p = "/usr/local/bin:/usr/bin:/bin";
    char f[1300];
    for (const char *q = p; ; ) {
        const size_t k = strcspn(q, ":");
        if (k && k < 1000) {
            snprintf(f, sizeof f, "%.*s/%s", (int)k, q, name);
            if (access(f, X_OK) == 0) { if (full) snprintf(full, cap, "%s", f); return 1; }
        }
        q += k; if (!*q) break; q++;
    }
    for (int i = 0; i < nd; i++) {
        snprintf(f, sizeof f, "%s/%s", dirs[i], name);
        if (access(f, X_OK) == 0) { if (full) snprintf(full, cap, "%s", f); return 1; }
    }
    return 0;
#endif
}
/* o python3 da maquina, sondado uma vez por processo (um python3 -I curto): managed = PEP 668 (pip install no sistema e
 * recusado), venv = python3 -m venv funciona (no Debian/Ubuntu falta sem o pacote python3-venv), pipmod = python3 -m pip
 * existe. ok = 0 quando nao ha python3 ou a sonda nao respondeu (as dicas usam o caso comum: venv disponivel). */
typedef struct { int done, ok, managed, venv, pipmod; } DiagPy;
static DiagPy g_diag_py;
static const DiagPy *diag_py(void) {
    if (g_diag_py.done) return &g_diag_py;
    g_diag_py.done = 1; g_diag_py.venv = 1;
    char py[1300];
    if (!diag_which("python3", py, sizeof py) || strchr(py, '\'') || strchr(py, '"')) return &g_diag_py;
    char c[1700], to[1300];
    if (!diag_which("timeout", to, sizeof to) || strchr(to, '\'')) to[0] = 0;
    snprintf(c, sizeof c, "%s%s%s'%s' -I -c 'import os,sysconfig,importlib.util as u;f=u.find_spec;"
             "print(\"kt-py\",int(os.path.exists(os.path.join(sysconfig.get_path(\"stdlib\"),\"EXTERNALLY-MANAGED\"))),"
             "int(f(\"ensurepip\") is not None and f(\"venv\") is not None),int(f(\"pip\") is not None))' 2>/dev/null", to[0] ? "'" : "", to, to[0] ? "' 5 " : "", py);
    FILE *f = popen(c, "r");
    if (!f) return &g_diag_py;
    char line[200] = "";
    if (!fgets(line, sizeof line, f)) line[0] = 0;
    pclose(f);
    int a, b, d;
    if (sscanf(line, "kt-py %d %d %d", &a, &b, &d) == 3) { g_diag_py.ok = 1; g_diag_py.managed = a; g_diag_py.venv = b; g_diag_py.pipmod = d; }
    return &g_diag_py;
}
/* 1 se a pasta do comando tem <rel> */
static int diag_has(const char *rel) {
    char cwd[1100], f[1400];
    const char *d = g_diag_dir && *g_diag_dir ? g_diag_dir : getcwd(cwd, sizeof cwd);
    if (!d) return 0;
    snprintf(f, sizeof f, "%.1100s/%s", d, rel);
    return access(f, F_OK) == 0;
}
/* pacotes de um `pip install ...` do comando (sem as opcoes; -r arquivo fica), ou "<package>" */
static void diag_pip_pkgs(const char *cmd, char *o, size_t cap) {
    o[0] = 0;
    const char *p = strstr(cmd, "install");
    size_t n = 0;
    while (p) {
        p += 7;
        int req = 0;
        for (;;) {
            while (*p == ' ' || *p == '\t') p++;
            if (!*p || strchr(";&|)\n<>", *p)) break;
            const size_t l = strcspn(p, " \t;&|)\n<>");
            const int opt = *p == '-';
            if (req || !opt) { if (n + l + 2 < cap) n += (size_t)snprintf(o + n, cap - n, "%s%.*s", n ? " " : "", (int)l, p); }
            else if ((l == 2 && !strncmp(p, "-r", 2)) || (l == 13 && !strncmp(p, "--requirement", 13))) { if (n + 4 < cap) n += (size_t)snprintf(o + n, cap - n, "%s-r", n ? " " : ""); req = 1; p += l; continue; }
            req = 0;
            p += l;
        }
        if (n) break;
        p = strstr(p, "install");
    }
    if (!n) snprintf(o, cap, "<package>");
}
/* nome do pacote do pip para um modulo importado (os casos em que os nomes diferem) */
static const char *diag_pip_name(const char *mod) {
    static const char *const m[] = { "yaml", "pyyaml", "cv2", "opencv-python", "PIL", "pillow", "sklearn", "scikit-learn",
        "bs4", "beautifulsoup4", "dateutil", "python-dateutil", "dotenv", "python-dotenv", "fitz", "pymupdf", "docx", "python-docx",
        "serial", "pyserial", "usb", "pyusb", "magic", "python-magic", "jwt", "pyjwt", "Crypto", "pycryptodome", NULL };
    for (int i = 0; m[i]; i += 2) if (!strcmp(mod, m[i])) return m[i + 1];
    return mod;
}
/* como instalar pacotes do Python nesta maquina, em uma frase (o pip do sistema e recusado aqui) */
static void diag_venv_way(const char *pkgs, char *o, size_t cap) {
    const DiagPy *py = diag_py();
    const int apt = diag_which("apt-get", NULL, 0), pipx = diag_which("pipx", NULL, 0);
    if (diag_has(".venv/bin/pip")) snprintf(o, cap, "This folder already has .venv: .venv/bin/pip install %s, then run with .venv/bin/python (activate does not carry to the next Bash call).", pkgs);
    else if (py->venv) snprintf(o, cap, "Create a virtual environment here and use it: python3 -m venv .venv && .venv/bin/pip install %s, then run with .venv/bin/python (activate does not carry to the next Bash call).%s", pkgs, pipx ? " For a command-line program, pipx install <name> also works." : "");
    else snprintf(o, cap, "python3 -m venv does not work here (%s). Install that once, then python3 -m venv .venv && .venv/bin/pip install %s; or use the distribution package%s.%s",
                  apt ? "the python3-venv package is missing: sudo apt install python3-venv" : "the venv/ensurepip modules are missing", pkgs,
                  apt ? " (sudo apt install python3-<name>)" : "", pipx ? " For a command-line program, pipx install <name> also works." : "");
}
/* /usr/lib/command-not-found (Ubuntu/Debian): 1 = o pacote do apt que instala o programa em pkg; 2 = o programa existe fora
 * do PATH, caminho em pkg; 0 = nada */
static int diag_cnf(const char *name, char *pkg, size_t cap) {
    pkg[0] = 0;
    if (access("/usr/lib/command-not-found", X_OK) != 0 || !name[0] || strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._+-") != strlen(name)) return 0;
    char c[1700], to[1300];
    if (!diag_which("timeout", to, sizeof to) || strchr(to, '\'')) to[0] = 0;
    snprintf(c, sizeof c, "%s%s%s/usr/lib/command-not-found -- '%s' 2>&1", to[0] ? "'" : "", to, to[0] ? "' 3 " : "", name);
    FILE *f = popen(c, "r");
    if (!f) return 0;
    char line[400];
    int r = 0, places = 0;
    while (!r && fgets(line, sizeof line, f)) {
        char *p;
        if (strstr(line, "available in the following places")) { places = 1; continue; }
        if (places && (p = strstr(line, " * /"))) { p += 3; p[strcspn(p, " \r\n")] = 0; snprintf(pkg, cap, "%s", p); r = 2; }
        else if ((p = strstr(line, "sudo apt install "))) { p += 17; p[strcspn(p, " \t\r\n#")] = 0; if (*p) { snprintf(pkg, cap, "%s", p); r = 1; } }
    }
    pclose(f);
    return r;
}
/* copia para w a palavra que termina em `e` (letras, digitos, . _ + -); "" se nao houver */
static void diag_word_before(const char *s, const char *e, char *w, size_t cap) {
    const char *b = e;
    while (b > s && (isalnum((unsigned char)b[-1]) || strchr("._+-", b[-1]))) b--;
    snprintf(w, cap, "%.*s", (int)((size_t)(e - b) < cap - 1 ? (size_t)(e - b) : cap - 1), b);
}
/* copia o texto entre aspas simples ou duplas depois de p */
static void diag_quoted(const char *p, char *w, size_t cap) {
    w[0] = 0;
    while (*p && *p != '\'' && *p != '"' && *p != '\n') p++;
    if (*p != '\'' && *p != '"') return;
    const char q = *p++;
    size_t n = 0;
    while (*p && *p != q && *p != '\n' && n + 1 < cap) w[n++] = *p++;
    w[n] = 0;
}
static int cc_hint(int rc, const char *body, const char *cmd, char *out, size_t cap);      /* diagcc.c: erros de compilacao e de ligacao */
static void cmd_hint(int rc, int timedout, const char *body, const char *cmd, char *out, size_t cap) {
    if (strstr(body, "no devices/emulators found") || strstr(body, "error: device unauthorized") || strstr(body, "error: device offline")) {
        snprintf(out, cap, "\n[hint: no Android device is usable (none connected, not authorized or offline). Ask the user to connect it by USB with USB debugging on and to accept the prompt on the phone; check with adb devices -l. Do not retry, reboot or wait in a loop]");
        return;
    }
    if (rc == 0 && !timedout) return;
    char w[128] = "", cwd[1024] = "", way[900], pk[300];
    const char *p;
    const int has_sudo = sudo_word(cmd);
    const int pw = pw_detect(body);
    if (pw == 1 && has_sudo) { snprintf(out, cap, "\n[hint: sudo did not get a password (the dialog was cancelled or is not available). Do not retry; tell the user what needs root and why]"); return; }
    if (pw == 1) { snprintf(out, cap, "\n[hint: this program asks for a password or passphrase on a terminal and Bash has no keyboard. If the command can take the secret from a pipe or a file, use that; if only the user knows the secret, ask the user]"); return; }
    if ((p = strstr(body, "ModuleNotFoundError: No module named"))) {
        diag_quoted(p, w, sizeof w);
        char *dot = strchr(w, '.'); if (dot) *dot = 0;
        const char *pn = diag_pip_name(w);
        if (diag_has(".venv/bin/python") && !strstr(cmd, ".venv/")) { snprintf(out, cap, "\n[hint: the Python module %s is missing for the python you ran, but this folder has .venv: run with .venv/bin/python (and if it is missing there too: .venv/bin/pip install %s)]", w, pn); return; }
        if (diag_py()->managed) { diag_venv_way(pn, way, sizeof way); snprintf(out, cap, "\n[hint: the Python module %s is missing. If it is a file of this project, check the folder you ran from and the import path. If it is a library: plain pip install is refused on this machine (externally managed). %s]", w, way); return; }
        snprintf(out, cap, "\n[hint: the Python module %s is missing. If it is a file of this project, check the folder you ran from and the import path; if it is a library, install it with Bash: pip install %s]", w, pn);
        return;
    }
    if ((p = strstr(body, "Cannot find module"))) {
        diag_quoted(p, w, sizeof w);
        if (fs_is_abs(w) || w[0] == '.') {
            const char *ext = strrchr(w, '.');
            const char *run = ext && !strcmp(ext, ".sh") ? " It is a shell script: run it with bash, not node." : ext && !strcmp(ext, ".py") ? " It is a Python script: run it with python3, not node." : "";
            snprintf(out, cap, "\n[hint: %s is a file path and Node did not find it: the file does not exist there. List the folder with Bash ls (or use Find) before trying another name.%s]", w, run);
        } else if (diag_has("package.json"))
            snprintf(out, cap, "\n[hint: Node cannot find the package %s. Install the project dependencies with npm install in this folder (or npm install %s)]", w, w);
        else
            snprintf(out, cap, "\n[hint: Node cannot find the package %s and this folder has no package.json. Run from the project folder, or create one here: npm init -y && npm install %s]", w, w);
        return;
    }
    if (strstr(body, "externally-managed-environment")) {
        diag_pip_pkgs(cmd, pk, sizeof pk);
        diag_venv_way(pk, way, sizeof way);
        snprintf(out, cap, "\n[hint: the system Python refuses pip install (externally managed, PEP 668). %s Do not add --break-system-packages unless the user asks for it]", way);
        return;
    }
    if (cc_hint(rc, body, cmd, out, cap)) return;
    if ((p = strstr(body, ": command not found")) || (rc == 127 && (p = strstr(body, ": not found")))) {
        diag_word_before(body, p, w, sizeof w);
        if (!strcmp(w, "python") && diag_which("python3", NULL, 0)) { snprintf(out, cap, "\n[hint: this machine has no `python`, only python3: run the same command with python3]"); return; }
        if (!strcmp(w, "pip") || !strcmp(w, "pip3")) {
            const DiagPy *py = diag_py();
            diag_pip_pkgs(cmd, pk, sizeof pk);
            diag_venv_way(pk, way, sizeof way);
            if (!strcmp(w, "pip") && diag_which("pip3", NULL, 0)) snprintf(out, cap, "\n[hint: no `pip` here, but pip3 exists: use pip3 (or python3 -m pip).%s%s]", py->managed ? " Installing into the system Python is refused on this machine; " : "", py->managed ? way : "");
            else if (py->pipmod) snprintf(out, cap, "\n[hint: no %s command here, but the module works: use python3 -m pip.%s%s]", w, py->managed ? " Installing into the system Python is refused on this machine; " : "", py->managed ? way : "");
            else snprintf(out, cap, "\n[hint: pip is not installed for the system Python. %s]", way);
            return;
        }
        if (w[0]) {
            const int r = diag_cnf(w, pk, sizeof pk);
            if (r == 2) { snprintf(out, cap, "\n[hint: %s exists at %s but that folder is not in PATH: call it with the full path]", w, pk); return; }
            if (r == 1) { snprintf(out, cap, "\n[hint: the program %s is not installed. It comes in the apt package %s: sudo apt install %s (sudo opens a password dialog for the user), or use another tool that exists; do not repeat the same command]", w, pk, pk); return; }
        }
        snprintf(out, cap, "\n[hint: the program %s is not installed or not in PATH. Check with: command -v %s. Install it with Bash (apt, pip, npm or cargo) or use another tool that exists; do not repeat the same command]", w[0] ? w : "you called", w[0] ? w : "<name>");
        return;
    }
    if (lang_err_hint(body, out, cap)) return;      /* erro de compilador reconhecido (langhint.c) */
    if (strstr(body, "Address already in use") || strstr(body, "EADDRINUSE")) {
        snprintf(out, cap, "\n[hint: the port is taken by another process. Find it with: ss -ltnp | grep :<port> ; stop that process or choose another port]");
        return;
    }
    if (strstr(body, "Could not get lock") || strstr(body, "dpkg frontend lock")) {
        snprintf(out, cap, "\n[hint: another package manager is running. Wait for it to finish (check with: pgrep -a apt) and try once more; do not delete the lock files]");
        return;
    }
    if (strstr(body, "No space left on device")) { snprintf(out, cap, "\n[hint: the disk is full. Check with: df -h . ; tell the user before deleting anything]"); return; }
    if (rc == 126 || (pw == 2 && strstr(cmd, "./"))) {
        snprintf(out, cap, "\n[hint: the file is not executable. Run it through its interpreter (bash file.sh, python3 file.py) or make it executable with chmod +x]");
        return;
    }
    if (pw == 2) {
        if (has_sudo) snprintf(out, cap, "\n[hint: permission denied even with sudo: check the path and the owner (ls -ld) and tell the user what blocks it]");
        else snprintf(out, cap, "\n[hint: permission denied. If this really needs root, run the same command with sudo in front: a password dialog opens for the user. If it is your own file, check the owner and mode with ls -l]");
        return;
    }
    if (strstr(body, "bin/activate") && strstr(body, "No such file or directory")) {
        diag_venv_way("<package>", way, sizeof way);
        snprintf(out, cap, "\n[hint: there is no virtual environment at that path. Each Bash call is a new shell, so activate does not carry over anyway: call .venv/bin/python and .venv/bin/pip directly. %s]", diag_has(".venv/bin/python") ? "This folder has .venv." : way);
        return;
    }
    if (strstr(body, "No such file or directory")) {
        if (g_diag_dir && *g_diag_dir) snprintf(cwd, sizeof cwd, "%s", g_diag_dir);
        else if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
        snprintf(out, cap, "\n[hint: a path in this command does not exist. The command ran in %s; check the names with Bash ls or Find before trying again]", cwd[0] ? cwd : "the working folder");
        return;
    }
    if (rc == 137) { snprintf(out, cap, "\n[hint: the process was killed (signal 9), usually out of memory. Use smaller input or less parallelism]"); return; }
    if (rc == 139) { snprintf(out, cap, "\n[hint: the program crashed with a segmentation fault (signal 11): this is a bug in the program, not in the command line]"); return; }
    if (rc == 143 && !timedout) {
        if (strstr(cmd, "kill")) snprintf(out, cap, "\n[hint: exit 143 = stopped by SIGTERM. A kill/pkill/killall in this command matched the process that ran it. Check whether the target is gone with pgrep -af <pattern> instead of running the same command again]");
        else snprintf(out, cap, "\n[hint: exit 143 = stopped by SIGTERM from outside (TaskStop, another process or a time limit); the command did not fail by itself. For a long job use run_in_background=true and read its output file]");
        return;
    }
    if (rc == 124 && !timedout) { snprintf(out, cap, "\n[hint: exit 124 = the `timeout` inside this command stopped it at its limit. Give it a longer limit, or start a long job with run_in_background=true and read its output file later]"); return; }
}
