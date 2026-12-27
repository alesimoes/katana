/* ---------- tools/langguide.c: guias por linguagem e a entrega deles na hora certa (docs/languages.md) ----------
 * Um arquivo por linguagem em data/coder/lang (secoes "## nome"). Tres caminhos ate o modelo:
 *   1. cartao (## card, menos de 600 bytes) no bloco de contexto do pedido, quando o pedido e de codigo e cita a linguagem ou a pasta e
 *      de um projeto dela (lg_request); se nao foi por ai, junto do primeiro Write/Edit de um arquivo dela (lg_after_write);
 *   2. ferramenta LanguageGuide(language, topic?): o guia sem os exemplos, ou uma secao, com o que existe nesta maquina;
 *   3. dica da causa quando a saida de um compilador e reconhecida (agent/langhint.c).
 * Cada cartao sai uma vez por conversa. KATANA_LANG=0 desliga guia, cartoes e a verificacao depois de editar (langcheck.c);
 * KATANA_LANG_DIR troca a pasta. */
typedef struct { const char *id, *name, *exts, *words, *tools; } LgLang;
static const LgLang LG[] = {
    {"c", "C", " c h ", " c89 c99 c11 c17 c23 ", "gcc clang make cmake clang-tidy valgrind"},
    {"cpp", "C++", " cc cpp cxx hpp hh hxx ", " c++ cpp cplusplus ", "g++ clang++ make cmake clang-tidy valgrind"},
    {"rust", "Rust", " rs ", " rust cargo rustc ", "rustc cargo cargo-clippy rustfmt"},
    {"python", "Python", " py pyi ", " python python3 pytest django flask fastapi ", "python3 pytest ruff mypy pyright"},
    {"javascript", "JavaScript", " js mjs cjs jsx ", " javascript js node nodejs node.js ", "node npm npx"},
    {"typescript", "TypeScript", " ts mts cts tsx ", " typescript ts tsx ", "node npm tsc"},
    {"java", "Java", " java ", " java ", "java javac mvn gradle"},
    {"go", "Go", " go ", " golang ", "go gofmt gopls gcc"},
    {"csharp", "C#", " cs ", " c# csharp .net dotnet ", "dotnet"},
    {"kotlin", "Kotlin", " kt kts ", " kotlin ", "kotlinc java gradle"},
    {"swift", "Swift", " swift ", " swift swiftui ", "swift swiftc"},
    {"sql", "SQL", " sql ", " sql postgres postgresql mysql sqlite mariadb ", "sqlite3 psql mysql python3"},
    {"shell", "Shell", " sh bash ", " bash shellscript ", "bash shellcheck dash"},
    {"php", "PHP", " php ", " php laravel symfony ", "php composer"},
};
#define LG_N ((int)(sizeof LG / sizeof LG[0]))
static const char *coder_kb_default_dir(void);      /* coder/kb.c */
static unsigned g_lg_sent[2];                       /* cartoes ja entregues: [0] agente principal, [1] subagente */
static void lg_reset(void) { g_lg_sent[0] = g_lg_sent[1] = 0; }
static int lg_off(void) { const char *e = getenv("KATANA_LANG"); return e && !strcmp(e, "0"); }

static int lg_word_in(const char *list, const char *w) {      /* w inteiro numa lista " a b c " */
    char q[48]; if (!*w || strlen(w) > 40) return 0;
    snprintf(q, sizeof q, " %s ", w);
    return strstr(list, q) != NULL;
}
static int lg_by_ext(const char *path) {
    const char *b = strrchr(path, '/'); b = b ? b + 1 : path;
    const char *d = strrchr(b, '.'); if (!d || d == b) return -1;
    char e[16]; size_t n = 0; for (d++; *d && n + 1 < sizeof e; d++) e[n++] = (char)tolower((unsigned char)*d);
    e[n] = 0;
    for (int i = 0; i < LG_N; i++) if (lg_word_in(LG[i].exts, e)) return i;
    return -1;
}
static int lg_by_id(const char *id) { for (int i = 0; i < LG_N; i++) if (!strcmp(LG[i].id, id)) return i; return -1; }
/* nome como o modelo escreve: id, nome, extensao ou apelido */
static int lg_by_name(const char *s) {
    char w[48]; size_t n = 0;
    while (isspace((unsigned char)*s)) s++;
    for (; *s && n + 1 < sizeof w; s++) w[n++] = (char)tolower((unsigned char)*s);
    while (n && isspace((unsigned char)w[n - 1])) n--;
    w[n] = 0;
    const char *p = w[0] == '.' && strcmp(w, ".net") ? w + 1 : w;
    for (int i = 0; i < LG_N; i++) if (!strcmp(LG[i].id, p) || !strcasecmp(LG[i].name, p)) return i;
    for (int i = 0; i < LG_N; i++) if (lg_word_in(LG[i].exts, p) || lg_word_in(LG[i].words, p)) return i;
    return -1;
}

/* ---- arquivo do guia ---- */
static char *lg_load(int i) {
    char p[4400]; const char *e = getenv("KATANA_LANG_DIR");
    if (e && *e) snprintf(p, sizeof p, "%s/%s.md", e, LG[i].id); else snprintf(p, sizeof p, "%s/../lang/%s.md", coder_kb_default_dir(), LG[i].id);
    return mcp_slurp(p, NULL);
}
/* secao "## name": inicio em *s, tamanho devolvido (0 = nao ha) */
static size_t lg_section(const char *t, const char *name, const char **s) {
    char h[48]; const int hl = snprintf(h, sizeof h, "\n## %.40s\n", name);
    const char *a = strstr(t, h); if (!a) return 0;
    a += hl; const char *z = strstr(a, "\n## "); if (!z) z = a + strlen(a);
    while (z > a && isspace((unsigned char)z[-1])) z--;
    *s = a; return (size_t)(z - a);
}
/* cartao da linguagem i em out, marcado como entregue; 0 = ja entregue, desligado ou sem arquivo */
static size_t lg_card(int i, char *out, size_t cap) {
    const int sub = g_ct_depth > 1;
    if (i < 0 || lg_off() || (g_lg_sent[sub] >> i & 1u)) return 0;
    char *t = lg_load(i); if (!t) return 0;
    const char *s; const size_t n = lg_section(t, "card", &s); size_t o = 0;
    if (n && n + 160 < cap) {
        o = (size_t)snprintf(out, cap, "%s notes (LanguageGuide(\"%s\") has idioms, mistakes, memory, concurrency, check, errors, example):\n%.*s", LG[i].name, LG[i].id, (int)n, s);
        g_lg_sent[sub] |= 1u << i;
    }
    free(t);
    return o;
}

/* ---- linguagem da pasta: marcador do projeto, senao a extensao mais comum em . src lib app ---- */
static void lg_count(const char *dir, int *cnt) {
    DIR *d = opendir(dir); if (!d) return;
    struct dirent *e; int n = 0;
    while ((e = readdir(d)) && n++ < 600) { const int i = e->d_name[0] == '.' ? -1 : lg_by_ext(e->d_name); if (i >= 0) cnt[i]++; }
    closedir(d);
}
static int lg_project(void) {
    static const char *const mk[][2] = {{"Cargo.toml", "rust"}, {"go.mod", "go"}, {"Package.swift", "swift"}, {"composer.json", "php"}, {"tsconfig.json", "typescript"},
        {"package.json", "javascript"}, {"pyproject.toml", "python"}, {"requirements.txt", "python"}, {"setup.py", "python"}, {"pom.xml", "java"}};
    for (size_t k = 0; k < sizeof mk / sizeof mk[0]; k++) if (access(mk[k][0], R_OK) == 0) return lg_by_id(mk[k][1]);
    if (access("build.gradle.kts", R_OK) == 0 || access("build.gradle", R_OK) == 0)
        return lg_by_id(access("src/main/java", R_OK) == 0 || access("app/src/main/java", R_OK) == 0 ? "java" : "kotlin");
    int cnt[LG_N] = {0}, best = -1;
    static const char *const dirs[] = {".", "src", "lib", "app"};
    for (int k = 0; k < 4; k++) lg_count(dirs[k], cnt);
    const int h = lg_by_id("c"), pp = lg_by_id("cpp");
    if (cnt[pp]) { cnt[pp] += cnt[h]; cnt[h] = 0; }      /* .h de um projeto C++ */
    for (int i = 0; i < LG_N; i++) if (cnt[i] && (best < 0 || cnt[i] > cnt[best])) best = i;
    return best;
}

/* o pedido, em palavras minusculas sem acento separadas por espaco; . + # - _ / ficam dentro da palavra */
static void lg_words(const char *s, char *o, size_t cap) {
    size_t n = 0; o[n++] = ' ';
    for (; *s && n + 3 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == 0xC3 && s[1]) {      /* letras acentuadas do latim-1 em UTF-8 */
            static const char m[] = "aaaaaaaceeeeiiiidnooooo/ouuuuy.saaaaaaaceeeeiiiidnooooo/ouuuuy.y";
            c = (unsigned char)m[(unsigned char)*++s & 63];
        }
        if (isalnum(c) || strchr(".+#-_/", c)) o[n++] = (char)tolower(c);
        else { while (o[n - 1] == '.' && n > 1) n--; if (o[n - 1] != ' ') o[n++] = ' '; }
    }
    while (n > 1 && o[n - 1] == '.') n--;
    if (o[n - 1] != ' ') o[n++] = ' ';
    o[n] = 0;
}
static int lg_any(const char *w, const char *const *v) { for (int i = 0; v[i]; i++) if (strstr(w, v[i])) return 1; return 0; }
/* cartoes para um pedido (ate 2): escrever codigo na linguagem citada, ou na do projeto da pasta. 0 = nada */
static size_t lg_request(const char *req, char *out, size_t cap) {
    out[0] = 0;
    if (lg_off() || !req || !*req) return 0;
    char w[4000]; lg_words(req, w, sizeof w);
    /* verbos de escrever; palavras de codigo. A linguagem citada pede um dos dois; a da pasta pede palavra de codigo e verbo */
    static const char *const verb[] = {" write", " creat", " implement", " add ", " adds ", " fix", " chang", " refactor", " build ", " port ", " convert", " make ", " rewrit", " updat", " improv", " optimi",
        " escrev", " cri", " implement", " adicion", " arrum", " corrig", " consert", " mud", " alter", " refator", " faz", " faca", " mont", " reescrev", " convert", " melhor", " otimiz", " atualiz", " desenvolv", NULL};
    static const char *const noun[] = {" code", " function", " program", " script", " class", " method", " bug", " test", " compil", " api ", " struct", " module", " library", " crate", " query", " queries",
        " codigo", " funcao", " funcoes", " classe", " metodo", " teste", " modulo", " biblioteca", " consulta", " erro", " cli ", " parser", NULL};
    const int v = lg_any(w, verb), k = lg_any(w, noun);
    if (!v && !k) return 0;
    int pick[2], np = 0;
    char *sv = NULL, t[4000], prev[48] = ""; snprintf(t, sizeof t, "%s", w);
    for (char *x = strtok_r(t, " ", &sv); x && np < 2; x = strtok_r(NULL, " ", &sv)) {
        int i = -1;
        for (int q = 0; q < LG_N && i < 0; q++) if (lg_word_in(LG[q].words, x)) i = q;
        if (i < 0) i = lg_by_ext(x);
        /* "c" e "go" sao palavras comuns: so depois de em/in/linguagem ou antes de code/program */
        if (i < 0 && (!strcmp(x, "c") || !strcmp(x, "go")) && lg_word_in(" in em linguagem language codigo programa ", prev)) i = lg_by_id(x);
        if (i < 0 && (!strncmp(x, "c", 2) || !strncmp(x, "go", 3)) && sv && (!strncmp(sv, "code ", 5) || !strncmp(sv, "program ", 8) || !strncmp(sv, "function ", 9))) i = lg_by_id(x);
        if (i >= 0 && !strcmp(LG[i].id, "shell") && strcmp(x, "shellscript") && !k && lg_by_ext(x) < 0) i = -1;      /* "roda no bash" nao e escrever shell */
        if (i >= 0 && !(np && pick[0] == i)) pick[np++] = i;
        snprintf(prev, sizeof prev, "%s", x);
    }
    if (!np && v && k) { const int i = lg_project(); if (i >= 0) pick[np++] = i; }
    size_t o = 0;
    for (int i = 0; i < np; i++) {
        const size_t n = lg_card(pick[i], out + o + (o ? 1 : 0), cap - o - 1);
        if (n) { if (o) out[o] = '\n'; o += n + (o ? 1 : 0); }
    }
    return o;
}

/* ---- ferramenta ---- */
static const char CT_LANGGUIDE_DESC[] =
    "Short guide to write code well in one language: idioms, mistakes to avoid, memory, concurrency, the commands to build, test and check, "
    "how to read the errors, and a tested example. Languages: c, cpp, rust, python, javascript, typescript, java, go, csharp, kotlin, swift, "
    "sql, shell, php. It also says which of the tools are installed on this machine.";
static const char CT_LANGGUIDE_PROPS[] =
    "\"language\": {\"type\": \"string\", \"description\": \"Language name or file extension\"}, "
    "\"topic\": {\"type\": \"string\", \"description\": \"idioms, mistakes, memory, concurrency, check, errors or example; without it, everything but the example\"}";
static const char CT_LANGGUIDE_REQ[] = "\"language\"";
static void ct_languageguide(const char *js, const char *end, char *out, size_t cap) {
    static const char *const sec[] = {"idioms", "mistakes", "memory", "concurrency", "check", "errors", "example", NULL};
    char *lang = ct_str(js, end, "language"), *topic = ct_str(js, end, "topic"), *t = NULL;
    size_t o = 0;
    do {
        if (lg_off()) { snprintf(out, cap, "error: the language guides are off (KATANA_LANG=0)"); break; }
        const int i = lang ? lg_by_name(lang) : -1;
        if (i < 0) {
            o = (size_t)snprintf(out, cap, "error: %s%.40s%s; languages:", lang ? "no guide for \"" : "missing language", lang ? lang : "", lang ? "\"" : "");
            for (int k = 0; k < LG_N; k++) o += (size_t)snprintf(out + o, cap - o, " %s", LG[k].id);
            break;
        }
        int one = -1;
        if (topic && *topic) {
            for (int k = 0; sec[k]; k++) if (!strcasecmp(sec[k], topic)) one = k;
            if (one < 0) { snprintf(out, cap, "error: topic must be idioms, mistakes, memory, concurrency, check, errors or example (or leave it out)"); break; }
        }
        if (!(t = lg_load(i))) { snprintf(out, cap, "error: the guide of %s was not found (data/coder/lang next to the program; KATANA_LANG_DIR changes the folder)", LG[i].name); break; }
        const char *ck = strstr(t, "checked: ");
        o = (size_t)snprintf(out, cap, "%s guide\nexamples: %.*s\non this machine:", LG[i].name, ck ? (int)strcspn(ck + 9, "\n") : 0, ck ? ck + 9 : "");
#ifndef _WIN32
        for (const char *p = LG[i].tools; *p;) {
            const size_t l = strcspn(p, " "); char nm[40]; snprintf(nm, sizeof nm, "%.*s", (int)l, p);
            o += (size_t)snprintf(out + o, cap - o, " %s %s%s", nm, diag_which(nm, NULL, 0) ? "yes" : "NO", p[l] ? "," : "");
            p += l + (p[l] == ' ');
        }
#endif
        for (int k = 0; sec[k]; k++) {
            if (one >= 0 ? k != one : !strcmp(sec[k], "example")) continue;
            const char *s; const size_t n = lg_section(t, sec[k], &s);
            if (n && o + n + 40 < cap) o += (size_t)snprintf(out + o, cap - o, "\n\n%s:\n%.*s", sec[k], (int)n, s);
        }
        if (one < 0 && o + 80 < cap) snprintf(out + o, cap - o, "\n\ntopic=example shows tested code.");
        g_lg_sent[g_ct_depth > 1] |= 1u << i;      /* o cartao seria repeticao */
    } while (0);
    free(lang); free(topic); free(t);
}
