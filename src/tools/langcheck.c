/* ---------- tools/langcheck.c: compila ou analisa o arquivo depois de Write e Edit (docs/languages.md) ----------
 * code_check (agent/code.c) ve so a sintaxe de python, shell, json, js, php e ruby. Aqui entra o verificador de tipos ou de erros da
 * linguagem, quando existe na maquina: gcc/clang -fsyntax-only, cargo check ou rustc, go vet, javac, swiftc -typecheck, tsc --noEmit, ruff ou
 * pyflakes, shellcheck. Nada e gerado no projeto fora o que a propria ferramenta guarda (target/ do cargo, o cache do go), nada e baixado da rede.
 *   - C, C++, Java, shell e python: um arquivo por vez. Na primeira vez que o arquivo muda, a versao anterior tambem e analisada: o que ja
 *     estava la nao e cobrado como novo, e um arquivo que ja nao compilava sozinho (pedaco de unidade unica, cabecalho de fora) fica quieto.
 *   - Rust, Go, TypeScript, Swift: o projeto (ou o pacote) inteiro; os erros do arquivo editado vem primeiro.
 * Sem a ferramenta, uma nota por linguagem e por conversa diz que nada foi compilado e o que instalar. Passou do prazo: aquele verificador
 * para ate o fim da conversa. KATANA_LANGCHECK=0 desliga (KATANA_LANG=0 tambem); KATANA_LANGCHECK_S muda o prazo em segundos. */
#ifndef _WIN32
#define LC_FILES 64
static struct { char path[1100]; int quiet, n; uint64_t key[40]; } g_lcf[LC_FILES];      /* o que ja estava no arquivo antes da primeira mudanca */
static int g_lcf_n;
static unsigned g_lc_told, g_lc_slow;      /* por linguagem: nota de ferramenta ausente ja dada; verificador que passou do prazo */
static char *g_lc_old; static size_t g_lc_oldn; static char g_lc_oldp[4300];      /* versao anterior do ultimo arquivo gravado */

static int lc_off(void) { const char *e = getenv("KATANA_LANGCHECK"); return (e && !strcmp(e, "0")) || lg_off(); }
static void lc_reset(void) { g_lcf_n = 0; g_lc_told = g_lc_slow = 0; free(g_lc_old); g_lc_old = NULL; g_lc_oldp[0] = 0; }
/* chamado por ct_f_save antes de gravar */
static void lc_before(const char *abs) {
    free(g_lc_old); g_lc_old = NULL; g_lc_oldn = 0; snprintf(g_lc_oldp, sizeof g_lc_oldp, "%s", abs);
    struct stat st;
    if (lc_off() || lg_by_ext(abs) < 0 || stat(abs, &st) || !S_ISREG(st.st_mode) || st.st_size > (4 << 20)) return;
    FILE *f = fopen(abs, "rb"); if (!f) return;
    if ((g_lc_old = (char *)malloc((size_t)st.st_size + 1))) { g_lc_oldn = fread(g_lc_old, 1, (size_t)st.st_size, f); g_lc_old[g_lc_oldn] = 0; }
    fclose(f);
}

/* ---- linhas de diagnostico: caminho:linha[:coluna]: texto, ou caminho(linha,coluna): texto ---- */
typedef struct { const char *s; size_t n; const char *msg; int here, warn; uint64_t key; } LcDiag;
static const char *lc_msg(const char *s, const char *e) {
    for (const char *p = s + 1; p < e; p++) {
        if (*p != ':' && *p != '(') continue;
        const char *q = p + 1; if (q >= e || !isdigit((unsigned char)*q)) continue;
        while (q < e && (isdigit((unsigned char)*q) || *q == ',' || *q == ':' || *q == ')')) q++;
        if (q[-1] != ':') continue;
        while (q < e && *q == ' ') q++;
        return q < e ? q : NULL;
    }
    return NULL;
}
static int lc_parse(char *o, const char *base, LcDiag *d, int max) {
    int n = 0; const size_t bl = strlen(base);
    for (char *s = o; *s && n < max;) {
        const size_t l = strcspn(s, "\n"); const char *m = isspace((unsigned char)*s) ? NULL : lc_msg(s, s + l);
        if (m && strncmp(m, "note:", 5) && strncmp(m, "help:", 5) && strncmp(m, "remark:", 7)) {
            LcDiag *x = &d[n]; x->s = s; x->n = l; x->msg = m;
            x->warn = !strncmp(m, "warning", 7);
            const char *b = strstr(s, base);
            x->here = b && b < m && (b[bl] == ':' || b[bl] == '(') && (b == s || b[-1] == '/' || b[-1] == ' ');
            uint64_t h = 1469598103934665603ull;
            for (const char *p = m; p < s + l; p++) if (!isdigit((unsigned char)*p)) h = (h ^ (unsigned char)*p) * 1099511628211ull;
            x->key = h; n++;
        }
        s += l; if (*s) s++;
    }
    return n;
}

/* ---- execucao ---- */
static int lc_secs(void) { const char *e = getenv("KATANA_LANGCHECK_S"); const int v = e ? atoi(e) : 0; return v > 0 && v <= 600 ? v : 0; }
/* roda cmd (ja com aspas) dentro de dir; 124 = prazo */
static char *lc_run(const char *dir, const char *cmd, int secs, int *rc) {
    char qd[4400]; size_t n; const int lim = lc_secs() ? lc_secs() : secs;
    if (!shq(dir, qd, sizeof qd)) return NULL;
    const size_t cap = strlen(cmd) + strlen(qd) + 200; char *c = (char *)malloc(cap); if (!c) return NULL;
    snprintf(c, cap, "cd %s && LC_ALL=C.UTF-8 NO_COLOR=1 timeout -k 1 %d %s 2>&1 </dev/null", qd, lim, cmd);
    char *o = run_capture(c, 60000, rc, &n);
    free(c);
    if (*rc == 137) *rc = 124;
    return o;
}
/* a pasta mais proxima de file, para cima, que tem um dos nomes (separados por '|'); para na raiz do repositorio */
static int lc_up(const char *file, const char *names, char *dir, size_t cap) {
    snprintf(dir, cap, "%s", file);
    for (;;) {
        char *sl = strrchr(dir, '/'); if (!sl || sl == dir) return 0;
        *sl = 0;
        for (const char *p = names; *p;) {
            const size_t l = strcspn(p, "|"); char f[4500]; snprintf(f, sizeof f, "%.4200s/%.*s", dir, (int)l, p);
            if (access(f, F_OK) == 0) return 1;
            p += l; if (*p) p++;
        }
        char g[4500]; snprintf(g, sizeof g, "%.4200s/.git", dir); if (access(g, F_OK) == 0) return 0;
    }
}
/* programa: o do projeto (rel dentro de root, que so roda sem KATANA_CONFIRM=1: e codigo do projeto) ou o do PATH, entre aspas em out */
static int lc_prog(const char *root, const char *rel, const char *name, char *out, size_t cap) {
    char f[4600]; const char *cf = getenv("KATANA_CONFIRM");
    if (root && rel && !(cf && atoi(cf))) { snprintf(f, sizeof f, "%.4200s/%s", root, rel); if (access(f, X_OK) == 0) return shq(f, out, cap); }
    return diag_which(name, f, sizeof f) && shq(f, out, cap);
}

/* ---- C e C++: so as opcoes que mudam a leitura do codigo (-I -D -U -std ...) saem do compile_commands.json; nada que rode um programa ---- */
static void lc_flag(char *o, size_t cap, const char *a) { char q[2200]; const size_t l = strlen(o); if (shq(a, q, sizeof q) && l + strlen(q) + 2 < cap) snprintf(o + l, cap - l, " %s", q); }
static void lc_take(const char *w, const char **pend, char *o, size_t cap) {
    static const char *const two[] = {"-I", "-D", "-U", "-isystem", "-iquote", "-include", "-idirafter", NULL}, *const pre[] = {"-I", "-D", "-U", "-std=", "-isystem", "-iquote", NULL},
        *const one[] = {"-fopenmp", "-pthread", "-fcoroutines", "-fno-exceptions", "-fno-rtti", "-fms-extensions", "-ffreestanding", "-funsigned-char", "-mavx2", "-mavx", "-mfma", "-mf16c", "-msse4.2", "-march=native", NULL};
    if (*pend) { lc_flag(o, cap, *pend); lc_flag(o, cap, w); *pend = NULL; return; }
    for (int i = 0; two[i]; i++) if (!strcmp(w, two[i])) { *pend = two[i]; return; }
    for (int i = 0; pre[i]; i++) if (!strncmp(w, pre[i], strlen(pre[i]))) { lc_flag(o, cap, w); return; }
    for (int i = 0; one[i]; i++) if (!strcmp(w, one[i])) { lc_flag(o, cap, w); return; }
}
/* a linha de comando em palavras (aspas e barra invertida do shell), no proprio buffer */
static void lc_words(char *s, const char **pend, char *o, size_t cap) {
    while (*s) {
        while (*s == ' ' || *s == '\t') s++;
        if (!*s) return;
        char *w = s, *d = s, q = 0;
        for (; *s && (q || (*s != ' ' && *s != '\t')); s++) {
            if (q && *s == q) q = 0;
            else if (!q && (*s == '"' || *s == '\'')) q = *s;
            else if (*s == '\\' && s[1] && q != '\'') *d++ = *++s;
            else *d++ = *s;
        }
        const int more = *s != 0; *d = 0;
        lc_take(w, pend, o, cap);
        if (more) s++;
    }
}
/* 1 = achou a entrada do arquivo (flags e dir preenchidos); 0 = sem banco; -1 = ha banco e o arquivo nao esta nele */
static int lc_ccdb(const char *abs, const char *root, char *flags, size_t fcap, char *dir, size_t dcap) {
    static const char *const at[] = {"compile_commands.json", "build/compile_commands.json", "out/compile_commands.json", NULL};
    char *js = NULL;
    for (int i = 0; at[i] && !js; i++) {
        char p[4500]; struct stat st; snprintf(p, sizeof p, "%.4200s/%s", root, at[i]);
        if (stat(p, &st) == 0 && st.st_size < (64 << 20)) js = mcp_slurp(p, NULL);
    }
    if (!js) return 0;
    int r = -1; const char *it, *np, *base = strrchr(abs, '/') + 1;
    if (!strstr(js, base)) { free(js); return -1; }
    const char *p0 = js + strspn(js, " \r\n\t");
    if (*p0 == '[') for (const char *p = p0 + 1; r < 0 && (np = mcp_elem(p, &it)) != NULL; p = np) {
        const char *fv = mcp_get(it, "file"); char *f = fv ? mcp_dupstr(fv) : NULL, *d = NULL, full[4400], rf[4400];
        const char *dv = mcp_get(it, "directory"); if (dv) d = mcp_dupstr(dv);
        if (f && d) {
            if (f[0] == '/') snprintf(full, sizeof full, "%s", f); else snprintf(full, sizeof full, "%.2100s/%.2100s", d, f);
            if (!strcmp(full, abs) || (!strcmp(strrchr(full, '/') + 1, base) && realpath(full, rf) && !strcmp(rf, abs))) {
                const char *av = mcp_get(it, "arguments"), *cv = mcp_get(it, "command"), *pend = NULL;
                r = 1; snprintf(dir, dcap, "%s", d);
                if (av && *av == '[') { const char *a, *ap; for (const char *q = av + 1; (ap = mcp_elem(q, &a)) != NULL; q = ap) { char *w = mcp_dupstr(a); if (w) lc_take(w, &pend, flags, fcap); free(w); } }
                else if (cv) { char *c = mcp_dupstr(cv); if (c) lc_words(c, &pend, flags, fcap); free(c); }
            }
        }
        free(f); free(d);
    }
    free(js);
    return r;
}
/* um arquivo que outro inclui com #include "x.c" nao compila sozinho */
static int lc_included(const char *root, const char *base) {
    char re[700], q[800], c[1200], qr[4400]; int rc = 1; snprintf(re, sizeof re, "#[[:space:]]*include[[:space:]]+\"([^\"]*/)?%.300s\"", base);
    if (!shq(re, q, sizeof q) || !shq(root, qr, sizeof qr)) return 0;
    snprintf(c, sizeof c, "grep -rlsE -m1 --include='*.c' --include='*.cc' --include='*.cpp' --include='*.cxx' --include='*.h' --exclude-dir=.git --exclude-dir=node_modules %s . | head -1", q);
    char w[2000], qw[1700]; if (!shq(c, qw, sizeof qw)) return 0;
    snprintf(w, sizeof w, "sh -c %s", qw);
    char *o = lc_run(root, w, 3, &rc); const int hit = o && o[0] && rc != 124; free(o);
    return hit;
}

/* o comando para o arquivo src (o proprio, ou a copia da versao anterior). 1 pronto; 0 sem ferramenta; -1 nao se aplica */
typedef struct { char cmd[24000], dir[4400], label[40]; int secs, whole; } LcCmd;
static int lc_build(int lang, const char *abs, const char *src, const char *tmp, LcCmd *c) {
    char q[4500], qt[1200], p[4800], root[4400], adir[4400]; const char *id = LG[lang].id;
    snprintf(adir, sizeof adir, "%s", abs); *strrchr(adir, '/') = 0; if (!adir[0]) snprintf(adir, sizeof adir, "/");
    snprintf(c->dir, sizeof c->dir, "%s", adir); c->whole = 0; c->secs = 15;
    if (!shq(src, q, sizeof q) || !shq(tmp, qt, sizeof qt)) return -1;
    if (!strcmp(id, "c") || !strcmp(id, "cpp")) {
        const int cpp = id[1] == 'p'; const char *e = strrchr(abs, '.');
        if (e[1] == 'h' || e[1] == 'H') return -1;      /* cabecalho: quem o inclui e que diz se esta certo */
        const char *cc = NULL; static const char *const pc[] = {"gcc", "clang", "cc", NULL}, *const pp[] = {"g++", "clang++", "c++", NULL};
        for (const char *const *k = cpp ? pp : pc; *k && !cc; k++) if (diag_which(*k, NULL, 0)) cc = *k;
        if (!cc || !lc_prog(NULL, NULL, cc, p, sizeof p)) return 0;
        char fl[3500] = "", qd[4500]; int db = 0;
        if (!lc_up(abs, "compile_commands.json|build/compile_commands.json|out/compile_commands.json|.git|CMakeLists.txt|Makefile|meson.build", root, sizeof root)) {
            if (!lc_up(abs, ".git", root, sizeof root)) snprintf(root, sizeof root, "%s", adir);
        }
        db = lc_ccdb(abs, root, fl, sizeof fl, c->dir, sizeof c->dir);
        if (db < 0) return -1;
        if (!db) {
            if (lc_included(root, strrchr(abs, '/') + 1)) return -1;
            static const char *const inc[] = {"", "/include", "/src", NULL};
            for (int i = 0; inc[i]; i++) { char d[4500]; snprintf(d, sizeof d, "-I%.4300s%s", root, inc[i]); if (access(d + 2, F_OK) == 0) lc_flag(fl, sizeof fl, d); }
        }
        shq(adir, qd, sizeof qd);
        snprintf(c->cmd, sizeof c->cmd, "%s -x %s -fsyntax-only -Wall -fdiagnostics-color=never -iquote %s%s %s", p, cpp ? "c++" : "c", qd, fl, q);
        snprintf(c->label, sizeof c->label, "%s -fsyntax-only", cc);
        return 1;
    }
    if (!strcmp(id, "rust")) {
        const char *cf = getenv("KATANA_CONFIRM");
        c->secs = 60; c->whole = 1;
        if (lc_up(abs, "Cargo.toml", root, sizeof root)) {      /* roda build.rs e macros do projeto: com KATANA_CONFIRM=1 fica para o Bash, que pergunta */
            if (cf && atoi(cf)) return -1;
            if (!lc_prog(NULL, NULL, "cargo", p, sizeof p)) return 0;
            snprintf(c->dir, sizeof c->dir, "%s", root);
            snprintf(c->cmd, sizeof c->cmd, "%s check --offline --quiet --message-format=short --color=never", p); snprintf(c->label, sizeof c->label, "cargo check");
            return 1;
        }
        if (!lc_prog(NULL, NULL, "rustc", p, sizeof p)) return 0;
        char *t = mcp_slurp(src, NULL); const int lib = !t || !strstr(t, "fn main("); free(t);
        snprintf(c->cmd, sizeof c->cmd, "%s --edition 2021 --crate-type %s --crate-name check --emit=metadata --error-format=short --color=never --out-dir %s %s", p, lib ? "lib" : "bin", qt, q);
        snprintf(c->label, sizeof c->label, "rustc"); return 1;
    }
    if (!strcmp(id, "go")) {
        if (!lc_prog(NULL, NULL, "go", p, sizeof p)) return 0;
        c->secs = 40; c->whole = 1;
        const int mod = lc_up(abs, "go.mod", root, sizeof root);
        snprintf(c->cmd, sizeof c->cmd, "env GOFLAGS=-mod=readonly GOPROXY=off GOTOOLCHAIN=local %s vet %s", p, mod ? "." : q); snprintf(c->label, sizeof c->label, "go vet");
        return 1;
    }
    if (!strcmp(id, "java")) {
        if (!lc_prog(NULL, NULL, "javac", p, sizeof p)) return 0;
        c->secs = 25;
        char sp[4400]; snprintf(sp, sizeof sp, "%s", adir);      /* raiz das fontes: a pasta menos o pacote */
        char *t = mcp_slurp(src, NULL); const char *k = t; char pk[300] = "";
        while (k && *k) { if (!strncmp(k, "package ", 8)) { snprintf(pk, sizeof pk, "/%.*s", (int)strcspn(k + 8, "; \r\n"), k + 8); break; } k = strchr(k, '\n'); if (k) k++; }
        free(t); for (char *x = pk; *x; x++) if (*x == '.') *x = '/';
        const size_t a = strlen(sp), b = strlen(pk); if (b && a > b && !strcmp(sp + a - b, pk)) sp[a - b] = 0;
        char qs[4500], cp[2000] = ""; shq(sp, qs, sizeof qs);
        if (lc_up(abs, "pom.xml|build.gradle|build.gradle.kts|lib", root, sizeof root) && strlen(root) < 400) {
            char j[1900], qj[1950]; snprintf(j, sizeof j, "%s/target/classes:%s/build/classes/java/main:%s/lib/*", root, root, root); if (shq(j, qj, sizeof qj)) snprintf(cp, sizeof cp, " -cp %s", qj);
        }
        snprintf(c->cmd, sizeof c->cmd, "%s -proc:none -implicit:none -encoding UTF-8 -d %s -sourcepath %s%s %s", p, qt, qs, cp, q); snprintf(c->label, sizeof c->label, "javac");
        return 1;
    }
    if (!strcmp(id, "swift")) {
        if (!lc_prog(NULL, NULL, "swiftc", p, sizeof p)) return 0;
        c->secs = 40; c->whole = 1;
        char tgt[4400]; snprintf(tgt, sizeof tgt, "%s", adir);      /* pacote: a pasta do alvo (Sources/NOME); senao a pasta do arquivo */
        if (lc_up(abs, "Package.swift", root, sizeof root) && !strcmp(strrchr(abs, '/'), "/Package.swift")) return -1;
        const size_t rl = strlen(root);
        if (!strncmp(abs, root, rl) && (!strncmp(abs + rl, "/Sources/", 9) || !strncmp(abs + rl, "/Tests/", 7))) {
            const char *s = strchr(abs + rl + 1, '/') + 1, *z = strchr(s, '/'); if (z) snprintf(tgt, sizeof tgt, "%.*s", (int)(z - abs), abs);
            if (!strncmp(abs + rl, "/Tests/", 7)) return -1;      /* os testes importam o modulo construido */
        }
        char *t = mcp_slurp(src, NULL); const int lib = t && strstr(t, "@main") != NULL; free(t);
        char qg[4500], in[5400], qi[5600]; if (!shq(tgt, qg, sizeof qg) || strlen(qg) > 2000) return -1;
        snprintf(in, sizeof in, "find %s -name '*.swift' ! -name Package.swift -print0 | xargs -0 %s -typecheck%s -module-name Check", qg, p, lib ? " -parse-as-library" : "");
        if (!shq(in, qi, sizeof qi)) return -1;
        snprintf(c->cmd, sizeof c->cmd, "sh -c %s", qi); snprintf(c->label, sizeof c->label, "swiftc -typecheck");
        return 1;
    }
    if (!strcmp(id, "typescript")) {
        char nm[4400]; const int hn = lc_up(abs, "node_modules/.bin/tsc", nm, sizeof nm), pj = lc_up(abs, "tsconfig.json", root, sizeof root);
        if (!lc_prog(hn ? nm : NULL, "node_modules/.bin/tsc", "tsc", p, sizeof p)) return 0;
        c->secs = 40; c->whole = 1;
        if (pj) { snprintf(c->dir, sizeof c->dir, "%s", root); snprintf(c->cmd, sizeof c->cmd, "%s --noEmit --pretty false -p .", p); }
        else snprintf(c->cmd, sizeof c->cmd, "%s --noEmit --pretty false --strict --skipLibCheck --target es2022 --module esnext --moduleResolution bundler %s", p, q);
        snprintf(c->label, sizeof c->label, "tsc --noEmit"); return 1;
    }
    if (!strcmp(id, "python")) {
        char vr[4400]; const int v = lc_up(abs, ".venv", vr, sizeof vr);
        if (lc_prog(v ? vr : NULL, ".venv/bin/ruff", "ruff", p, sizeof p)) {
            snprintf(c->cmd, sizeof c->cmd, "%s check --quiet --no-cache --isolated --select E9,F63,F7,F811,F82 --output-format concise %s", p, q); snprintf(c->label, sizeof c->label, "ruff"); return 1;
        }
        if (lc_prog(v ? vr : NULL, ".venv/bin/pyflakes", "pyflakes", p, sizeof p)) { snprintf(c->cmd, sizeof c->cmd, "%s %s", p, q); snprintf(c->label, sizeof c->label, "pyflakes"); return 1; }
        return 0;
    }
    if (!strcmp(id, "shell")) {
        if (!lc_prog(NULL, NULL, "shellcheck", p, sizeof p)) return 0;
        snprintf(c->cmd, sizeof c->cmd, "%s -S warning -f gcc %s", p, q); snprintf(c->label, sizeof c->label, "shellcheck"); return 1;
    }
    if (!strcmp(id, "csharp")) return diag_which("dotnet", NULL, 0) ? -1 : 0;      /* lentos demais para cada edicao: o guia diz o comando, e a nota de fim de pedido cobra */
    if (!strcmp(id, "kotlin")) return diag_which("kotlinc", NULL, 0) || lc_up(abs, "gradlew", root, sizeof root) ? -1 : 0;
    if (!strcmp(id, "php")) return diag_which("php", NULL, 0) ? -1 : 0;            /* php -l ja rodou em code_check */
    return -1;
}
static const char *lc_install(const char *id) {
    static const char *const t[][2] = {
        {"c", "no C compiler here, so this file was NOT compiled. Install: sudo apt install build-essential"},
        {"cpp", "no C++ compiler here, so this file was NOT compiled. Install: sudo apt install build-essential"},
        {"rust", "no Rust toolchain here (cargo, rustc), so this file was NOT compiled. Install, without root: https://rustup.rs"},
        {"go", "Go is not installed here, so this file was NOT compiled. Install: https://go.dev/doc/install"},
        {"java", "no JDK here (javac), so this file was NOT compiled. Install: sudo apt install default-jdk"},
        {"swift", "no Swift toolchain here, so this file was NOT compiled. Install, without root: https://www.swift.org/install/"},
        {"typescript", "no tsc here, so the types were NOT checked. In the project: npm install --save-dev typescript, then npx tsc --noEmit"},
        {"python", "only the syntax was checked; ruff also finds undefined names. In the project: python3 -m venv .venv && .venv/bin/pip install ruff"},
        {"shell", "only the syntax was checked; shellcheck finds quoting mistakes. Install: sudo apt install shellcheck"},
        {"csharp", "no .NET SDK here, so this file was NOT compiled. Install: https://learn.microsoft.com/dotnet/core/install/linux"},
        {"kotlin", "no Kotlin compiler or Gradle wrapper here, so this file was NOT compiled. Install, without root: https://sdkman.io then sdk install kotlin"},
        {"php", "PHP is not installed here, so not even the syntax was checked. Install: sudo apt install php-cli"}};
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) if (!strcmp(t[i][0], id)) return t[i][1];
    return NULL;
}

/* erros que so dizem que o arquivo nao se compila sozinho: dependencia que o verificador nao enxerga */
static int lc_blind(const char *id, const char *m, size_t n) {
    char t[400]; snprintf(t, sizeof t, "%.*s", (int)(n < 399 ? n : 399), m);
    if (!strcmp(id, "java")) return strstr(t, "package ") && strstr(t, "does not exist");
    if (!strcmp(id, "swift")) return strstr(t, "no such module") != NULL;
    if (!strcmp(id, "c") || !strcmp(id, "cpp")) return strstr(t, "fatal error") && (strstr(t, "No such file") || strstr(t, "file not found"));
    return 0;
}
/* analisa a versao anterior do arquivo, uma vez por arquivo e conversa: guarda o que ja estava la */
static int lc_base(int lang, const char *abs, const char *tmp) {
    for (int i = 0; i < g_lcf_n; i++) if (!strcmp(g_lcf[i].path, abs)) return i;
    if (strlen(abs) >= sizeof g_lcf[0].path) return -1;
    const int at = g_lcf_n < LC_FILES ? g_lcf_n++ : 0;
    memset(&g_lcf[at], 0, sizeof g_lcf[at]); snprintf(g_lcf[at].path, sizeof g_lcf[at].path, "%s", abs);
    if (!g_lc_old || strcmp(g_lc_oldp, abs)) return at;      /* arquivo novo: tudo e do modelo */
    char p[4600]; snprintf(p, sizeof p, "%s/old", tmp); mkdir(p, 0700);
    snprintf(p, sizeof p, "%s/old%s", tmp, strrchr(abs, '/'));
    FILE *f = fopen(p, "wb"); if (!f) return at;
    fwrite(g_lc_old, 1, g_lc_oldn, f); fclose(f);
    static LcCmd c; int rc = 0;
    if (lc_build(lang, abs, p, tmp, &c) != 1 || c.whole) return at;
    char *o = lc_run(c.dir, c.cmd, c.secs, &rc); if (!o) return at;
    static LcDiag d[200]; const int n = lc_parse(o, strrchr(abs, '/') + 1, d, 200); int err = 0, undecl = 0;
    for (int i = 0; i < n; i++) {
        if (g_lcf[at].n < 40) g_lcf[at].key[g_lcf[at].n++] = d[i].key;
        if (d[i].warn) continue;
        err++;
        char t[300]; snprintf(t, sizeof t, "%.*s", (int)(d[i].s + d[i].n - d[i].msg < 299 ? d[i].s + d[i].n - d[i].msg : 299), d[i].msg);
        if (strstr(t, "undeclared") || strstr(t, "unknown type name") || strstr(t, "was not declared") || strstr(t, "implicit declaration") || strstr(t, "cannot find symbol") || lc_blind(LG[lang].id, t, strlen(t))) undecl++;
    }
    const int comp = strcmp(LG[lang].id, "python") && strcmp(LG[lang].id, "shell");
    if (comp && ((err && undecl == err && err > 2) || err >= 12 || (n && lc_blind(LG[lang].id, d[0].msg, (size_t)(d[0].s + d[0].n - d[0].msg))))) g_lcf[at].quiet = 1;
    free(o);
    return at;
}
static void lc_rmtmp(const char *tmp) { char q[1200], c[1300]; if (shq(tmp, q, sizeof q)) { snprintf(c, sizeof c, "rm -rf %s", q); if (system(c)) {} } }

static void lc_check(int lang, const char *abs, char *out, size_t cap) {
    const char *id = LG[lang].id, *base = strrchr(abs, '/') + 1; const unsigned bit = 1u << lang;
    if (g_lc_slow & bit) return;
    size_t o = strlen(out); if (o + 1800 > cap) return;
    const char *td = getenv("TMPDIR"); char tmp[1000]; snprintf(tmp, sizeof tmp, "%.900s/katana-check-XXXXXX", td && *td ? td : "/tmp");
    if (!mkdtemp(tmp)) return;
    static LcCmd c; char *r = NULL; int rc = 0; static LcDiag d[300];
    const int b = lc_build(lang, abs, abs, tmp, &c);
    if (b == 0 && !(g_lc_told & bit) && lc_install(id)) { g_lc_told |= bit; snprintf(out + o, cap - o, "\n[check: %s. Say so to the user if it matters for this work.]", lc_install(id)); }
    if (b != 1) goto done;
    const int secs = c.secs; const int whole = c.whole; char label[40]; snprintf(label, sizeof label, "%s", c.label);
    if (!(r = lc_run(c.dir, c.cmd, secs, &rc))) goto done;
    if (rc == 124) { g_lc_slow |= bit; snprintf(out + o, cap - o, "\n[check: %s did not finish in %d s and will not run by itself again in this conversation; run it with Bash]", label, lc_secs() ? lc_secs() : secs); goto done; }
    if (rc == 126 || rc == 127) goto done;
    const int n = lc_parse(r, base, d, 300);
    if (!n) {
        if (!rc) snprintf(out + o, cap - o, "\n[check, %s: ok]", label);
        else if (whole) { const char *l = r + strspn(r, "\n "); snprintf(out + o, cap - o, "\n[check: %s could not run: %.*s]", label, (int)(strcspn(l, "\n") < 240 ? strcspn(l, "\n") : 240), l); }
        goto done;
    }
    int at = -1;
    if (!whole && (at = lc_base(lang, abs, tmp)) >= 0 && g_lcf[at].quiet) goto done;
    int show[8], ns = 0, fresh = 0, old = 0, other = 0, blind = -1;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n; i++) {      /* primeiro os erros, depois os avisos do proprio arquivo */
        if (d[i].warn != pass) continue;
        if (lc_blind(id, d[i].msg, (size_t)(d[i].s + d[i].n - d[i].msg))) { if (blind < 0) blind = i; continue; }
        if (!d[i].here && (pass || whole)) { if (!pass) other++; continue; }
        int was = 0; if (at >= 0) for (int k = 0; k < g_lcf[at].n; k++) if (g_lcf[at].key[k] == d[i].key) was = 1;
        if (was) { old++; continue; }
        fresh++; if (ns < 6) show[ns++] = i;
    }
    if (blind >= 0) {      /* falta o que o arquivo usa: os outros erros sao consequencia */
        if (at >= 0) for (int k = 0; k < g_lcf[at].n; k++) if (g_lcf[at].key[k] == d[blind].key) goto done;
        snprintf(out + o, cap - o, "\n[check: not compiled alone: %.*s. If you still have to create it, go on; otherwise check with the project build.]", (int)(d[blind].s + d[blind].n - d[blind].msg < 200 ? d[blind].s + d[blind].n - d[blind].msg : 200), d[blind].msg);
        goto done;
    }
    if (!fresh && !other) { snprintf(out + o, cap - o, old ? "\n[check, %s: nothing new; %d problem%s that was there before the edit]" : "\n[check, %s: ok]", label, old, old == 1 ? "" : "s"); goto done; }
    if (fresh) o += (size_t)snprintf(out + o, cap - o, "\n[check, %s: %d problem%s in this file%s. Fix the first one now (a name defined in a file you have not written yet is expected)]", label, fresh, fresh == 1 ? "" : "s", old ? " after the edit" : "");
    else o += (size_t)snprintf(out + o, cap - o, "\n[check, %s: this file is fine; %d error%s in other files, the first ones:]", label, other, other == 1 ? "" : "s");
    if (!fresh) for (int i = 0; i < n && ns < 3; i++) if (!d[i].here && !d[i].warn) show[ns++] = i;
    for (int i = 0; i < ns && o + 340 < cap; i++) {
        const LcDiag *x = &d[show[i]]; const char *s = x->s; size_t l = x->n;
        const size_t dl = strlen(c.dir); if (l > dl && !strncmp(s, c.dir, dl) && s[dl] == '/') { s += dl + 1; l -= dl + 1; }
        const char *px = strstr(s, ": module lookup disabled"); if (px && px < s + l) l = (size_t)(px - s);
        if (l > 260) { l = 260; while (l && ((unsigned char)s[l] & 0xC0) == 0x80) l--; }
        o += (size_t)snprintf(out + o, cap - o, "\n%.*s", (int)l, s);
    }
    if (fresh > ns && o + 40 < cap) o += (size_t)snprintf(out + o, cap - o, "\n(%d more)", fresh - ns);
    if (fresh && other && o + 60 < cap) snprintf(out + o, cap - o, "\n(and %d error%s in other files)", other, other == 1 ? "" : "s");
done:
    free(r); lc_rmtmp(tmp);
}
#else
static void lc_before(const char *abs) { (void)abs; }
static void lc_reset(void) { }
#endif

/* depois de um Write ou Edit que gravou (ct_dispatch): verificacao e, se a linguagem ainda nao teve cartao nesta conversa, o cartao */
static void lg_after_write(const char *file, char *out, size_t cap) {
    if (lg_off() || !file || !*file) return;
    const int i = lg_by_ext(file); if (i < 0) return;
#ifndef _WIN32
    char abs[4300];
    if (!lc_off() && !strstr(out, "[syntax check FAILED") && g_lc_oldp[0] && realpath(g_lc_oldp, abs)) {      /* so quando algo foi gravado (lc_before) */
        snprintf(g_lc_oldp, sizeof g_lc_oldp, "%s", abs);
        lc_check(i, abs, out, cap);
    }
    g_lc_oldp[0] = 0;
#endif
    static char cd[1400]; const size_t o = strlen(out);
    if (o + sizeof cd < cap && lg_card(i, cd, sizeof cd)) snprintf(out + o, cap - o, "\n[%s]", cd);
}
