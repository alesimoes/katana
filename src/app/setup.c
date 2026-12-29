/* ---------- katana setup: deixa a maquina pronta (docs/setup.md) ----------
 * katana setup [pasta] [--yes] [--all] [--with LISTA] [--only LISTA] [--no-models]     modelos: mostra a maquina, o plano e baixa
 *              [--studio] [--work PASTA]     estudio: programas de que precisa, pasta de trabalho, guia, modelos de imagem e 3D
 *              [--mcp]                       registra `katana mcp serve --studio` nos assistentes achados nesta conta
 * katana setup --remove-mcp                  tira esse registro (so o que aponta para este programa)
 * katana setup --check                       so o diagnostico; nada muda
 * Os instaladores (desktop-qt/packaging) chamam este comando. Ordem: o que e rapido primeiro, os downloads por ultimo, o diagnostico no fim.
 * Sem terminal e sem --yes nenhum modelo e baixado: so sai o plano. */

/* ======== o registro nos clientes MCP: o texto do arquivo e editado no lugar, o resto fica byte a byte ======== */
#define SU_NAME "katana-studio"
enum { SU_SAME, SU_CHANGED, SU_NONE, SU_OTHER, SU_BAD };      /* ja estava | mudou | nao ha entrada | a entrada e de outro programa | arquivo que nao sei editar */

static void su_slash(char *p) {
#ifdef _WIN32
    wc_slashes(p);
#else
    (void)p;
#endif
}
static char *su_dup(const char *s, size_t n) { char *o = xalloc(n + 1, 1); memcpy(o, s, n); return o; }
static char *su_cat3(const char *a, size_t n, const char *mid, const char *z) { Buf b = {0}; buf_add(&b, a, n); buf_str(&b, mid); buf_str(&b, z); char *o = su_dup(b.p ? b.p : "", b.n); free(b.p); return o; }

/* o membro key de um objeto: onde comeca a chave (*ks), o valor (*vs) e o fim dele; n = quantos membros ha. 0 = objeto malformado */
static int su_member(const char *obj, const char *key, const char **ks, const char **vs, const char **ve, int *n) {
    const char *p = mcp_ws(obj + 1); *ks = *vs = *ve = NULL; *n = 0;
    if (*p == '}') return 1;
    for (;;) {
        char k[200]; const char *a = mcp_ws(p), *v, *e;
        if (*a != '"' || !(e = mcp_member(a, k, sizeof k, &v)) || e == v) return 0;
        ++*n; if (!strcmp(k, key)) { *ks = a; *vs = v; *ve = e; }      /* repetida: vale a ultima, como nos leitores de JSON */
        p = mcp_ws(e);
        if (*p == '}') return 1;
        if (*p++ != ',') return 0;
    }
}
/* a entrada (valor JSON) e deste programa? */
static int su_json_mine(const char *v, const char *cmd) { char *c = mcp_dupstr(mcp_get(v, "command")); const int ok = c && !strcmp(c, cmd); free(c); return ok; }
static int su_json_eq(const char *a, const char *b) {      /* iguais fora os espacos: o Claude Code regrava o arquivo dele com outra formatacao */
    McpB x = {0}, y = {0}; mcp_compact(a, &x); mcp_compact(b, &y); const int eq = x.p && y.p && !strcmp(x.p, y.p); free(x.p); free(y.p); return eq;
}
/* entry = valor a gravar, NULL = remover. Devolve o texto novo (SU_CHANGED) ou NULL com o motivo em *st */
static char *su_json(const char *txt, const char *entry, const char *cmd, int *st) {
    const char *r = txt; if (!strncmp(r, "\xef\xbb\xbf", 3)) r += 3;
    r = mcp_ws(r); *st = SU_BAD;
    if (!*r) {
        if (!entry) { *st = SU_NONE; return NULL; }
        Buf b = {0}; buf_str(&b, "{\n  \"mcpServers\": {\n    \"" SU_NAME "\": "); buf_str(&b, entry); buf_str(&b, "\n  }\n}\n"); *st = SU_CHANGED; return b.p;
    }
    const char *re = *r == '{' ? mcp_skip(r) : NULL, *ks, *vs, *ve; int n;
    if (!re || *mcp_ws(re) || !su_member(r, "mcpServers", &ks, &vs, &ve, &n)) return NULL;
    char *o = NULL;
    if (!vs) {
        if (!entry) { *st = SU_NONE; return NULL; }
        Buf b = {0}; buf_str(&b, "\n  \"mcpServers\": {\n    \"" SU_NAME "\": "); buf_str(&b, entry); buf_str(&b, n ? "\n  }," : "\n  }\n");
        o = su_cat3(txt, (size_t)(r + 1 - txt), b.p, n ? r + 1 : mcp_ws(r + 1)); free(b.p);
    } else {
        const char *obj = vs; if (*obj != '{' || !su_member(obj, SU_NAME, &ks, &vs, &ve, &n)) return NULL;
        if (vs && *vs != '{') return NULL;
        if (entry && vs) {
            if (su_json_eq(vs, entry)) { *st = SU_SAME; return NULL; }
            o = su_cat3(txt, (size_t)(vs - txt), entry, ve);
        } else if (entry) {
            Buf b = {0}; buf_str(&b, "\n    \"" SU_NAME "\": "); buf_str(&b, entry); buf_str(&b, n ? "," : "\n  ");
            o = su_cat3(txt, (size_t)(obj + 1 - txt), b.p, n ? obj + 1 : mcp_ws(obj + 1)); free(b.p);
        } else {
            if (!vs) { *st = SU_NONE; return NULL; }
            if (!su_json_mine(vs, cmd)) { *st = SU_OTHER; return NULL; }
            const char *a = ks, *z = ve, *q = mcp_ws(ve);
            if (*q == ',') { z = q + 1; while (a > obj + 1 && isspace((unsigned char)a[-1])) a--; }      /* leva a virgula de depois e o espaco de antes */
            else { while (a > obj + 1 && isspace((unsigned char)a[-1])) a--; if (a[-1] == ',') a--; else z = q; }      /* a ultima: a virgula de antes */
            o = su_cat3(txt, (size_t)(a - txt), "", z);
        }
    }
    /* confere antes de alguem gravar: o texto novo ainda e um objeto inteiro, com (ou sem) a entrada */
    const char *t = o; if (!strncmp(t, "\xef\xbb\xbf", 3)) t += 3;
    t = mcp_ws(t); const char *e = mcp_skip(t), *g = e && !*mcp_ws(e) ? mcp_get(mcp_get(t, "mcpServers"), SU_NAME) : NULL;
    if (!e || *mcp_ws(e) || (entry ? !g || strncmp(g, entry, strlen(entry)) : g != NULL)) { free(o); return NULL; }
    *st = SU_CHANGED; return o;
}

/* TOML (Codex, Grok Build): a tabela [mcp_servers.katana-studio] vai do cabecalho ate o proximo cabecalho que nao seja dela */
static int su_toml_head(const char *l, size_t n, char *name, size_t cap) {      /* a linha e um cabecalho de tabela? nome sem espacos e aspas */
    while (n && (*l == ' ' || *l == '\t')) l++, n--;
    if (n < 3 || *l != '[') return 0;
    size_t k = 0, i = 1; if (l[1] == '[') i = 2;
    for (; i < n && l[i] != ']'; i++) if (!strchr(" \t\"'", l[i]) && k + 1 < cap) name[k++] = l[i];
    name[k] = 0; if (i >= n) return 0;
    while (i < n && l[i] == ']') i++;
    while (i < n && strchr(" \t\r", l[i])) i++;
    return i >= n || l[i] == '#';
}
static char *su_toml(const char *txt, const char *block, const char *cmd, int *st) {
    static const char T[] = "mcp_servers." SU_NAME; const char *a = NULL, *z = NULL; *st = SU_BAD; int top = 1;
    for (const char *l = txt, *nx; *l; l = nx) {
        const char *e = strchr(l, '\n'); const size_t n = e ? (size_t)(e - l) : strlen(l); nx = e ? e + 1 : l + n;
        char h[300]; const char *w = l; while (*w == ' ' || *w == '\t') w++;
        if (su_toml_head(l, n, h, sizeof h)) {
            const int mine = !strcmp(h, T) || (!strncmp(h, T, sizeof T - 1) && h[sizeof T - 1] == '.'); top = 0;
            if (mine && (z || (!a && strcmp(h, T)))) return NULL;      /* partida em dois lugares */
            if (mine && !a) a = l; else if (!mine && a && !z) z = l;
        } else if ((!a || z) && *w != '#') {      /* outras escritas do mesmo: mcp_servers = {...}, mcp_servers.x = ..., katana-studio = {...} */
            if (top && !strncmp(w, "mcp_servers", 11)) return NULL;
            if (!strncmp(w, SU_NAME, sizeof SU_NAME - 1) || !strncmp(w, "\"" SU_NAME "\"", sizeof SU_NAME + 1)) return NULL;
        }
    }
    if (a && !z) z = a + strlen(a);
    if (a) while (z > a && z[-1] == '\n' && z - 1 > a && z[-2] == '\n') z--;      /* as linhas vazias de antes do proximo ficam */
    if (!a) {
        if (!block) { *st = SU_NONE; return NULL; }
        const size_t n = strlen(txt); Buf b = {0}; buf_str(&b, !n ? "" : txt[n - 1] == '\n' ? "\n" : "\n\n"); buf_str(&b, block);
        char *o = su_cat3(txt, n, b.p, ""); free(b.p); *st = SU_CHANGED; return o;
    }
    Buf c = {0}; buf_str(&c, "command = "); lc_json_str(&c, cmd); buf_str(&c, "\n");
    char *cur = su_dup(a, (size_t)(z - a)); const int mine = strstr(cur, c.p) != NULL, same = block && !strcmp(cur, block); free(cur); free(c.p);
    if (same) { *st = SU_SAME; return NULL; }
    if (!block && !mine) { *st = SU_OTHER; return NULL; }
    size_t n = (size_t)(a - txt); if (!block && n > 1 && txt[n - 1] == '\n' && txt[n - 2] == '\n') n--;
    *st = SU_CHANGED; return su_cat3(txt, n, block ? block : "", z);
}

/* copia de seguranca ao lado e troca de uma vez; o modo do arquivo (0600 no do Claude Code) vale para os tres */
static int su_put(const char *path, const char *data, size_t n, int mode) {
    remove(path); const int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, mode); if (fd < 0) return 0;
    FILE *f = fdopen(fd, "wb"); if (!f) { close(fd); return 0; }
    const int ok = fwrite(data, 1, n, f) == n; return fclose(f) == 0 && ok;
}
static int su_save(const char *path, const char *old, size_t on, const char *txt, char *bak, size_t cap) {
    char real[4400], t[4500]; struct stat st; int mode = 0600; bak[0] = 0;
    if (!old) { mkdir_parents(path); snprintf(real, sizeof real, "%s", path); }
    else {
        char r[PATH_MAX + 1]; if (!realpath(path, r) || stat(r, &st)) return 0;      /* arquivo que e um link: troca o alvo, o link fica */
        snprintf(real, sizeof real, "%s", r); mode = (int)(st.st_mode & 0777);
        char ts[40]; const time_t now = time(NULL); strftime(ts, sizeof ts, "%Y%m%d-%H%M%S", localtime(&now));
        snprintf(bak, cap, "%s.katana-%s.bak", path, ts);
        for (int i = 2; access(bak, F_OK) == 0 && i < 100; i++) snprintf(bak, cap, "%s.katana-%s-%d.bak", path, ts, i);
        if (!su_put(bak, old, on, mode)) return 0;
    }
    snprintf(t, sizeof t, "%s.katana-new", real);
    if (!su_put(t, txt, strlen(txt), mode) || rename(t, real)) { remove(t); return 0; }
    return 1;
}

typedef struct { const char *name; char file[4300]; int toml, type, timeout; } SuClient;
static int su_client(SuClient *v, int n, const char *name, const char *dir, const char *file, int found, int toml, int type, int timeout) {
    if (!found || n >= 8) return n;
    v[n].name = name; snprintf(v[n].file, sizeof v[n].file, "%.2100s/%.2100s", dir, file); su_slash(v[n].file); v[n].toml = toml; v[n].type = type; v[n].timeout = timeout; return n + 1;
}
/* os clientes que ja existem nesta conta (docs/studio/mcp.md); quem nao tem pasta de configuracao nao ganha uma */
static int su_clients(SuClient *v) {
    char h[1024], d[2100]; const char *e; int n = 0; lc_home(h, sizeof h);
    if ((e = getenv("CLAUDE_CONFIG_DIR")) && *e) n = su_client(v, n, "Claude Code", e, ".claude.json", lc_isdir(e), 0, 1, 0);
    else { char f[1200]; snprintf(f, sizeof f, "%s/.claude.json", h); snprintf(d, sizeof d, "%s/.claude", h); n = su_client(v, n, "Claude Code", h, ".claude.json", lc_isfile(f) || lc_isdir(d), 0, 1, 0); }
#ifdef _WIN32
    if ((e = getenv("APPDATA")) && *e) { snprintf(d, sizeof d, "%.1000s/Claude", e); n = su_client(v, n, "Claude Desktop", d, "claude_desktop_config.json", lc_isdir(d), 0, 0, 0); }
    if ((e = getenv("LOCALAPPDATA")) && *e) {      /* a versao da loja guarda a configuracao na pasta do pacote */
        char pk[1100]; snprintf(pk, sizeof pk, "%.1000s/Packages", e); DIR *q = opendir(pk); struct dirent *x;
        while (q && (x = readdir(q))) if (!strncmp(x->d_name, "Claude_", 7)) { snprintf(d, sizeof d, "%s/%.300s/LocalCache/Roaming/Claude", pk, x->d_name); n = su_client(v, n, "Claude Desktop (store)", d, "claude_desktop_config.json", lc_isdir(d), 0, 0, 0); }
        if (q) closedir(q);
    }
#elif defined(__APPLE__)
    snprintf(d, sizeof d, "%s/Library/Application Support/Claude", h); n = su_client(v, n, "Claude Desktop", d, "claude_desktop_config.json", lc_isdir(d), 0, 0, 0);
#else
    if ((e = getenv("XDG_CONFIG_HOME")) && *e) snprintf(d, sizeof d, "%.1000s/Claude", e); else snprintf(d, sizeof d, "%s/.config/Claude", h);
    n = su_client(v, n, "Claude Desktop", d, "claude_desktop_config.json", lc_isdir(d), 0, 0, 0);
#endif
    if ((e = getenv("CODEX_HOME")) && *e) snprintf(d, sizeof d, "%.1000s", e); else snprintf(d, sizeof d, "%s/.codex", h);
    n = su_client(v, n, "Codex, ChatGPT desktop", d, "config.toml", lc_isdir(d), 1, 0, 120);
    snprintf(d, sizeof d, "%s/.grok", h); n = su_client(v, n, "Grok Build", d, "config.toml", lc_isdir(d), 1, 0, 0);
    snprintf(d, sizeof d, "%s/.gemini", h); n = su_client(v, n, "Gemini CLI", d, "settings.json", lc_isdir(d), 0, 0, 120000);
    return n;
}
/* o programa que o cliente vai chamar. Dentro de um AppImage o caminho real some quando ele fecha: vale o arquivo .AppImage, com a palavra cli */
static int su_command(char *out, size_t cap) {
    const char *ai = getenv("APPIMAGE"), *ad = getenv("APPDIR"); if (!exe_path(out, cap)) { out[0] = 0; return 0; }
    if (ai && *ai && ad && *ad && !strncmp(out, ad, strlen(ad)) && lc_isfile(ai)) { snprintf(out, cap, "%s", ai); return 1; }
    su_slash(out); return 0;
}
static char *su_entry(const SuClient *c, const char *cmd, int cli, const char *work) {
    Buf b = {0}; char t[60];
    if (c->toml) { buf_str(&b, "[mcp_servers." SU_NAME "]\ncommand = "); lc_json_str(&b, cmd); buf_str(&b, "\nargs = ["); }
    else { buf_str(&b, c->type ? "{\"type\": \"stdio\", \"command\": " : "{\"command\": "); lc_json_str(&b, cmd); buf_str(&b, ", \"args\": ["); }
    if (cli) buf_str(&b, "\"cli\", ");
    buf_str(&b, "\"mcp\", \"serve\", \"--studio\", \"--cwd\", "); lc_json_str(&b, work); buf_str(&b, "]");
    if (c->toml) { if (c->timeout) { snprintf(t, sizeof t, "\ntool_timeout_sec = %d", c->timeout); buf_str(&b, t); } buf_str(&b, "\n"); }
    else { if (c->timeout) { snprintf(t, sizeof t, ", \"timeout\": %d", c->timeout); buf_str(&b, t); } buf_str(&b, "}"); }
    return b.p;
}
/* work NULL = tirar o registro. Devolve quantos falharam; *done = em quantos a entrada esta (ou de quantos saiu) */
static int su_mcp(const char *work, int *done) {
    SuClient v[8]; const int n = su_clients(v); char cmd[4400]; const int cli = su_command(cmd, sizeof cmd); int bad = 0; *done = 0;
    printf("\nMCP server \"" SU_NAME "\" (%s, on this computer only, no network port)\n", work ? "register" : "remove");
    if (!cmd[0]) { printf("  error: cannot find the path of this program\n"); return 1; }
    if (!n) printf("  no assistant found in this account (Claude Code, Claude Desktop, Codex, Grok Build, Gemini CLI). Install one and run: katana setup --mcp\n");
    for (int i = 0; i < n; i++) {
        size_t on = 0; const int had = lc_exists(v[i].file); char *old = had ? lc_slurp(v[i].file, &on) : NULL, bak[4500] = "", *e = work ? su_entry(&v[i], cmd, cli, work) : NULL; int st = SU_BAD;
        char *o = (had && !old) || (old && strlen(old) != on) ? NULL : v[i].toml ? su_toml(old ? old : "", e, cmd, &st) : su_json(old ? old : "", e, cmd, &st);
        printf("  %-24s ", v[i].name);
        if (st == SU_SAME) { printf("already registered: %s\n", v[i].file); ++*done; }
        else if (st == SU_NONE) printf("nothing to remove\n");
        else if (st == SU_OTHER) printf("left alone: the entry in %s belongs to another copy of katana\n", v[i].file);
        else if (st == SU_BAD) { bad++; printf("NOT changed: %s is not in a form this command can edit safely%s%s\n", v[i].file, e ? ". Add by hand:\n    " SU_NAME ": " : "", e ? e : ""); }
        else if (!su_save(v[i].file, old, on, o, bak, sizeof bak)) { bad++; printf("NOT changed: cannot write %s\n", v[i].file); }
        else { ++*done; printf("%s: %s%s%s\n", work ? "registered" : "removed", v[i].file, bak[0] ? "\n                           backup: " : "", bak); }
        free(o); free(old); free(e);
    }
    if (work && *done) printf("  Restart the assistants that are open so that they see it.\n");
    return bad;
}

/* ======== modelos ======== */
static int dir_has_prefix(const char *dir, const char *pre) {
    DIR *d = opendir(dir); struct dirent *de; int hit = 0;
    while (d && !hit && (de = readdir(d))) hit = ci_ncmp(de->d_name, pre, (int)strlen(pre)) == 0;
    if (d) closedir(d);
    return hit;
}
static int setup_ask(const char *q, int def) {      /* 2 = escolher um por um (c) */
    char l[64];
    printf("%s [%s] ", q, def ? "Y/n" : "y/N"); fflush(stdout);
    if (!fgets(l, sizeof l, stdin)) return def;
    if (l[0] == 'y' || l[0] == 'Y' || l[0] == 's' || l[0] == 'S') return 1;
    if (l[0] == 'n' || l[0] == 'N') return 0;
    if (l[0] == 'c' || l[0] == 'C') return 2;
    return def;
}
static double setup_left_gb(const CatItem *c, const char *dir) {
    int in; const long long have = cat_have(c, dir, &in);
    return in ? 0.0 : (cat_total(c) - have) / 1073741824.0;
}
static int su_in_list(const char *list, const char *w) {      /* w esta na lista separada por virgula */
    const size_t n = strlen(w);
    for (const char *p = list; p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL) if (!strncmp(p, w, n) && (!p[n] || p[n] == ',')) return 1;
    return 0;
}
/* o que baixar: sel[i] = 1 para os itens marcados. Devolve se ja ha um modelo de conversa do catalogo na pasta */
static int su_pick(const char *dir, const HwInfo *h, int all, int studio, const char *with, const char *only, int *sel) {
    const CatItem *best = cat_best(h); int have_llm = 0;
    for (int i = 0; i < N_CAT; i++) { int in; cat_have(&g_cat[i], dir, &in); if (in && !strcmp(g_cat[i].kind, "llm")) have_llm = 1; }
    _Static_assert(sizeof g_cat / sizeof g_cat[0] <= 64, "catalogo maior que sel");
    for (int i = 0; i < N_CAT; i++) {
        const CatItem *c = &g_cat[i];
        const int llm = !strcmp(c->kind, "llm");
        if (llm) sel[i] = (c == best && !have_llm);
        else if (!strcmp(c->kind, "image") || !strcmp(c->kind, "3d")) sel[i] = all || studio;
        else if (!strcmp(c->kind, "vision")) {      /* o projetor so serve ao modelo dele (qwen4-vision, qwen4-...): instalado ou escolhido agora */
            char pre[64]; snprintf(pre, sizeof pre, "%s", c->id); char *v = strstr(pre, "vision"); if (v) *v = 0;
            sel[i] = dir_has_prefix(dir, pre); for (int k = 0; k < i; k++) if (sel[k] && !strncmp(g_cat[k].id, pre, strlen(pre))) sel[i] = 1;
        } else sel[i] = 1;
        if (with && (su_in_list(with, c->id) || (su_in_list(with, c->kind) && (!llm || c == best)))) sel[i] = 1;      /* acrescenta ao padrao */
        if (all && !llm) sel[i] = 1;
        if (only) sel[i] = su_in_list(only, c->id) || su_in_list(only, c->kind);
        int in; cat_have(c, dir, &in);
        if (in || (llm && cat_fit(c, h) == 0)) sel[i] = 0;
    }
    return have_llm;
}
/* 0 = feito (ou pulado pela pessoa), 1 = algo nao foi baixado */
static int setup_models(const char *dir, const HwInfo *h, int yes, int all, int studio, const char *with, const char *only) {
    const int tty = K_ISATTY(0);
    const CatItem *best = cat_best(h);
    int sel[64] = {0}; const int have_llm = su_pick(dir, h, all, studio, with, only, sel);
    if (!best && !have_llm && !only) {
        printf("No language model in the catalog fits this machine (minimum 24 GB of RAM).\n");
        if (!studio) return 1;
        printf("The studio still works from another assistant, through MCP.\n\n");
    }
    printf("    %-18s %-9s %9s %9s  %s\n", "item", "kind", "size", "to fetch", "status");
    double need_gb = 0;
    for (int i = 0; i < N_CAT; i++) {
        const CatItem *c = &g_cat[i];
        int in; const long long have = cat_have(c, dir, &in);
        const char *st = in ? "installed" : (!strcmp(c->kind, "llm") && cat_fit(c, h) == 0) ? "does not fit in RAM" : have > 0 ? "partial (resumes)" : "not installed";
        printf("[%c] %-18s %-9s %6.1f GB %6.1f GB  %s%s\n", sel[i] ? 'x' : ' ', c->id, c->kind, cat_total(c) / 1073741824.0, setup_left_gb(c, dir), st, c == best ? " (recommended)" : "");
        printf("      %s\n", c->note);
        if (sel[i]) need_gb += setup_left_gb(c, dir);
    }
    if (!tty && !yes) {
        printf("\nPlan: download %.1f GB (marked [x]) with %.1f GB free. Run `katana setup --yes` to do it (add --with image or --with 3d for those models, or --all).\n", need_gb, h->disk_gb);
        return 0;
    }
    if (!yes) {
        printf("\n"); int one = !studio;
        if (studio && need_gb > 0) {
            char q[300]; snprintf(q, sizeof q, "Total to download: %.1f GB; free in %s: %.1f GB.\nDownload the marked items now? It can be stopped and continued later. n = skip, c = choose one by one", need_gb, dir, h->disk_gb);
            const int a = setup_ask(q, 1); if (!a) { printf("Models skipped. To download later: katana setup --studio\n"); return 0; } one = a == 2;
        }
        for (int i = 0; one && i < N_CAT; i++) {
            const CatItem *c = &g_cat[i];
            int in; cat_have(c, dir, &in);
            if (in || (!strcmp(c->kind, "llm") && c != best)) continue;
            char q[200]; snprintf(q, sizeof q, "Download %s (%.1f GB)?", c->name, setup_left_gb(c, dir));
            sel[i] = setup_ask(q, sel[i]) != 0;
        }
    }
    need_gb = 0;
    for (int i = 0; i < N_CAT; i++) if (sel[i]) need_gb += setup_left_gb(&g_cat[i], dir);
    if (need_gb == 0) printf("\nNothing to download.\n");
    else if (h->disk_gb > 0 && need_gb + 0.5 > h->disk_gb) {
        printf("\nNot enough disk: %.1f GB needed, %.1f GB free in %s. Free some space or pick fewer items.\n", need_gb, h->disk_gb, dir);
        return 1;
    }
    g_pull_human = 1;
    for (int i = 0; i < N_CAT; i++) {
        if (!sel[i]) continue;
        printf("\n== %s ==\n", g_cat[i].name); fflush(stdout);
        if (pull_cmd(g_cat[i].id, dir) != 0) { printf("\nsetup stopped; run `katana setup` again to resume.\n"); return 1; }
    }
    return 0;
}

/* ======== o que mais o estudio usa ======== */
#ifdef _WIN32
static int g_su_git;      /* o Git acabou de ser instalado: o win_sh so procura uma vez por processo */
static int su_has_sh(void) { return g_su_git || win_sh() != NULL; }
#endif
/* programas que faltam: o que tem conserto por comando oficial do sistema e feito (com --yes no Windows, onde nao pede senha) ou oferecido */
static void su_fix(int yes) {
    const int tty = K_ISATTY(0);
#ifdef _WIN32
    if (!su_has_sh() && (yes || tty)) {
        if (!win_which("winget", NULL, 0)) { printf("Git for Windows is missing and winget is not here to install it: https://git-scm.com/download/win\n"); return; }
        if (yes || setup_ask("Git for Windows is missing (the studio and the agent run commands with its shell). Install it now with winget?", 1)) {
            char *av[] = {"winget", "install", "--id", "Git.Git", "-e", "--source", "winget", "--scope", "user", "--accept-package-agreements", "--accept-source-agreements", NULL};
            WinProc w; int rc = -1; fflush(stdout);
            if (win_spawn_argv(&w, av, WP_OUT_KEEP | WP_ERR_KEEP)) { while (!win_exited(&w, 0, &rc)) sleep(1); win_close(&w, 0); }
            g_su_git = !rc; printf(rc ? "winget could not install Git (code %d): https://git-scm.com/download/win\n" : "Git for Windows installed.\n", rc);
        }
    }
#else
    (void)yes; if (diag_which("curl", NULL, 0)) return;
    static const char *const P[][2] = {{"apt-get", "sudo apt-get install -y curl"}, {"dnf", "sudo dnf install -y curl"}, {"pacman", "sudo pacman -S --noconfirm curl"}, {"zypper", "sudo zypper install -y curl"}, {"apk", "sudo apk add curl"}};
    for (int i = 0; i < 5; i++) if (diag_which(P[i][0], NULL, 0)) {
        char q[200]; snprintf(q, sizeof q, "curl is missing (downloads need it). Run: %s ?", P[i][1]);
        if (!tty) printf("curl is missing (downloads need it). Run: %s\n", P[i][1]); else if (setup_ask(q, 1) && system(P[i][1])) printf("curl was not installed\n");
        return;
    }
    printf("curl is missing (downloads need it): install it with the package manager of the system\n");
#endif
}
/* a pasta de trabalho: --work, a ultima usada (studio= no katana.cfg) ou ~/katana-studio; nunca a pasta pessoal nem a raiz. Caminho absoluto em out */
static int su_work(const char *want, int make, char *out, size_t cap) {
    char d[4200], h[1024], hr[PATH_MAX + 1], r[PATH_MAX + 1]; lc_home(h, sizeof h);
    if (want) snprintf(d, sizeof d, "%s", want); else if (!lc_cfg_get("studio", d, sizeof d)) snprintf(d, sizeof d, "%s/katana-studio", h);
    su_slash(d); if (make) mkdirs(d);
    if (!lc_isdir(d) || !realpath(d, r)) { snprintf(out, cap, "%s", d); return 0; }
    snprintf(out, cap, "%s", r);
    if (fs_is_root(r) || (realpath(h, hr) && !strcmp(hr, r))) { fprintf(stderr, "katana setup: %s is too wide for a working folder; choose another with --work\n", r); return 0; }
    return 1;
}
/* o guia no AGENTS.md da pasta de trabalho, pelo comando do modulo do estudio (o nucleo nao depende dele); o texto que ele mostra nao interessa aqui */
static int su_guide(const char *work) {
    const ModCmd *c; if (mod_cmd_owner("studio", &c) < 0) return 0;
    char *av[] = {"katana", "studio", "guide", "--write", (char *)work, NULL};
#ifdef _WIN32
    const int dn = open("NUL", O_WRONLY);
#else
    const int dn = open("/dev/null", O_WRONLY);
#endif
    fflush(stdout); const int so = dup(1); if (so < 0 || dn < 0) return 0;
    dup2(dn, 1); const int rc = mod_run_cmd(5, av); fflush(stdout); dup2(so, 1); close(so); close(dn);
    return rc == 0;
}

/* o diagnostico: o que esta pronto e o que falta, com o comando que resolve. Devolve quantas faltas impedem alguma coisa */
static int g_su_miss;
static void su_line(int ok, const char *what, const char *detail, const char *fix) {      /* ok: 1 pronto, 0 falta, 2 opcional */
    if (!ok) g_su_miss++;
    printf("  [%s] %-22s %s%s%s\n", ok == 1 ? "ok" : ok ? "--" : "!!", what, detail, ok != 1 && fix ? "  -> " : "", ok != 1 && fix ? fix : "");
}
static int su_registered(char *out, size_t cap) {      /* nomes dos clientes em que a entrada deste programa esta */
    SuClient v[8]; const int n = su_clients(v); char cmd[4400]; int k = 0; su_command(cmd, sizeof cmd); out[0] = 0;
    for (int i = 0; i < n; i++) {
        char *t = lc_slurp(v[i].file, NULL), *o; int st = SU_BAD; if (!t) continue;
        o = v[i].toml ? su_toml(t, NULL, cmd, &st) : su_json(t, NULL, cmd, &st); free(o); free(t);
        if (st == SU_CHANGED) { const size_t l = strlen(out); snprintf(out + l, cap - l, "%s%s", k++ ? "; " : "", v[i].name); }
    }
    return k;
}
static int su_check(const char *dir, const HwInfo *h, const char *work, int workok) {
    char t[4600]; g_su_miss = 0; printf("\nDiagnosis\n");
    int llm = 0, img = 0, d3 = 0, n3 = 0;
    for (int i = 0; i < N_CAT; i++) { int in; cat_have(&g_cat[i], dir, &in); const char *k = g_cat[i].kind; llm += in && !strcmp(k, "llm"); img += in && !strcmp(k, "image"); if (!strcmp(k, "3d")) { n3++; d3 += in; } }
    snprintf(t, sizeof t, "%s", h->gpu[0] ? h->gpu : "none found"); su_line(h->gpu[0] ? 1 : 2, "graphics card", t, "pictures and 3D from a photo need one; install the driver of the maker (with Vulkan)");
    su_line(diag_which("curl", NULL, 0), "curl", diag_which("curl", NULL, 0) ? "found" : "missing", "downloads need it");
#ifdef _WIN32
    su_line(su_has_sh(), "Git for Windows", su_has_sh() ? "found" : "missing", "https://git-scm.com/download/win");
#endif
    su_line(diag_which("godot", NULL, 0) || diag_which("godot4", NULL, 0) ? 1 : 2, "Godot (optional)", diag_which("godot", NULL, 0) || diag_which("godot4", NULL, 0) ? "found" : "not found", "only for games in Godot: https://godotengine.org/download");
    LcModelFile mv[4]; if (!llm) llm = lc_models_scan(dir, mv, 4) > 0;
    su_line(llm ? 1 : cat_best(h) ? 0 : 2, "conversation model", llm ? "installed" : cat_best(h) ? "missing" : "none fits this machine", cat_best(h) ? "katana setup" : "use the studio from another assistant (MCP)");
    su_line(img > 0, "picture model", img ? "installed" : "missing", "katana setup --studio");
    su_line(d3 == n3, "photo to 3D models", d3 == n3 ? "installed" : "missing", "katana setup --studio");
    snprintf(t, sizeof t, "%s/AGENTS.md", work); const int guide = workok && lc_isfile(t);
    su_line(workok, "studio folder", work, "katana setup --studio"); su_line(guide, "studio guide", guide ? "written in AGENTS.md" : "missing", "katana setup --studio");
    const int k = su_registered(t, sizeof t); su_line(k ? 1 : 2, "MCP server", k ? t : "not registered in any assistant", "katana setup --mcp");
    if (g_su_miss) printf("%d item(s) missing (!!). Run the command shown to complete; what is ready works meanwhile.\n", g_su_miss); else printf("Everything is ready.\n");
    return g_su_miss;
}

static int setup_cmd(int argc, char **argv) {
    const char *dir = NULL, *with = NULL, *only = NULL, *want = NULL;
    int yes = 0, all = 0, studio = 0, mcp = 0, rm = 0, check = 0, models = 1, bad = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--yes") || !strcmp(argv[i], "-y")) yes = 1;
        else if (!strcmp(argv[i], "--all")) all = 1;
        else if (!strcmp(argv[i], "--studio")) studio = 1;
        else if (!strcmp(argv[i], "--mcp")) mcp = 1;
        else if (!strcmp(argv[i], "--remove-mcp")) rm = 1;
        else if (!strcmp(argv[i], "--check")) check = 1;
        else if (!strcmp(argv[i], "--no-models")) models = 0;
        else if (!strcmp(argv[i], "--with") && i + 1 < argc) with = argv[++i];
        else if (!strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
        else if (!strcmp(argv[i], "--work") && i + 1 < argc) want = argv[++i];
        else if (argv[i][0] != '-') dir = argv[i];
        else {
            fprintf(stderr, "katana setup: opcao desconhecida: %s\nuso: katana setup [pasta] [--yes] [--all] [--with vision,embedder,image,3d] [--only LISTA] [--no-models]\n"
                "                    [--studio] [--work PASTA] [--mcp] | --remove-mcp | --check\n", argv[i]);
            return 2;
        }
    }
    int done = 0; if (rm) return su_mcp(NULL, &done) != 0;
    if (mcp && !studio && !dir && !with && !only && !all) models = 0;      /* `katana setup --mcp` sozinho so registra */
    if (only) for (const char *p = only; p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL) {      /* nome errado nao vira "nada a baixar" */
        int ok = 0; for (int i = 0; i < N_CAT; i++) { char w[80]; snprintf(w, sizeof w, "%.*s", (int)strcspn(p, ","), p); ok |= !strcmp(w, g_cat[i].id) || !strcmp(w, g_cat[i].kind); }
        if (!ok) { fprintf(stderr, "katana setup: --only: unknown item in \"%s\" (katana catalog)\n", only); return 2; }
    }
    char work[4500] = "", md[4400]; const int given = dir != NULL;
    if (!dir) dir = models_dir();
    if (!check) mkdirs(dir);
    if (given && !check) {      /* pasta escolhida: o motor e o aplicativo tem de acha-la de qualquer lugar */
        char r[PATH_MAX + 1]; if (realpath(dir, r)) { snprintf(md, sizeof md, "%s", r); dir = md; }
        if (studio && !lc_cfg_set("models", dir)) printf("warning: cannot write models=%s in ~/.katana/katana.cfg\n", dir);
    }
    HwInfo h; hw_probe(&h, dir);
    printf("Machine: %.0f GB RAM, %d cores, GPU: %s%s, %.0f GB free in %s\n\n", h.ram_gb, h.cores, h.gpu[0] ? h.gpu : "none",
           h.gpu[0] ? "" : " (CPU only)", h.disk_gb, dir);
    if (check) return su_check(dir, &h, work, su_work(want, 0, work, sizeof work)) != 0;
    if (studio || mcp) {
        su_fix(yes);
        const int ok = su_work(want, 1, work, sizeof work); if (!ok) { fprintf(stderr, "katana setup: cannot use the folder %s\n", work); return 1; }
        lc_cfg_set("studio", work); const int g = su_guide(work); bad += !g;
        printf("Studio folder: %s (%s)\n", work, g ? "guide in AGENTS.md" : "the guide could not be written");
    }
    if (mcp) bad += su_mcp(work, &done);
    if (studio || mcp) printf("\n");
    if (models) bad += setup_models(dir, &h, yes, all, studio, with, only);
    if (studio) { su_check(dir, &h, work, 1); return bad != 0; }
    if (!models || bad) return bad != 0;
    printf("\nReady. To start:\n  katana            terminal agent in the current folder\n  katana web        the agent in your browser\n  katana-desktop    native desktop app (if installed)\n");
    return 0;
}

/* ---------- teste sem arquivos nem rede: katana setup-selftest ---------- */
static int setup_selftest(void) {
    int n = 0, bad = 0, st; char *o, *p; const char *C = "/opt/k a/katana";
#define SU_T(cond, what) do { n++; if (!(cond)) { bad++; printf("FAILED: %s\n", what); } } while (0)
    SuClient c = {"x", "", 0, 1, 0}; char *e = su_entry(&c, C, 0, "C:\\w \"1\"/\xc3\xa7");
    SU_T(strstr(e, "\"--cwd\", \"C:\\\\w \\\"1\\\"/\xc3\xa7\"]}"), "entry is escaped");
    static const char *const J[] = {"", "{}", "{ }\n", "{\"a\": 12345678901234567890, \"b\": [1,2]}", "{\n  \"mcpServers\": {}\n}\n", "{\"mcpServers\": {\"other\": {\"command\": \"x\", \"args\": [\"}\", \"\\\"\"]}}, \"z\": null}", "\xef\xbb\xbf{\"x\": true}"};
    for (size_t i = 0; i < sizeof J / sizeof *J; i++) {
        o = su_json(J[i], e, C, &st); SU_T(o && st == SU_CHANGED, J[i]); if (!o) continue;
        SU_T(!su_json(o, e, C, &st) && st == SU_SAME, "second time: nothing to do");
        SU_T(!su_json(o, NULL, "/other", &st) && st == SU_OTHER, "entry of another program stays");
        p = su_json(o, NULL, C, &st); SU_T(p && st == SU_CHANGED && !strstr(p, SU_NAME), "removed");
        if (i == 3) SU_T(p && strstr(p, "\"a\": 12345678901234567890, \"b\": [1,2]}"), "other keys byte for byte");
        if (i == 5) SU_T(p && !strcmp(p, J[i]), "other servers byte for byte");
        free(p); free(o);
    }
    o = su_json("{\"mcpServers\": {\"" SU_NAME "\": {\"command\": \"/old\"}, \"b\": {}}}", e, C, &st); SU_T(o && !strstr(o, "/old") && strstr(o, "\"b\": {}"), "old path is replaced"); free(o);
    static const char *const B[] = {"[]", "{\"a\": 1", "{// note\n\"a\": 1}", "{\"mcpServers\": []}", "{\"a\": 1} x", "{\"a\" 1}", "{\"mcpServers\": {\"" SU_NAME "\": 3}}"};
    for (size_t i = 0; i < sizeof B / sizeof *B; i++) { o = su_json(B[i], e, C, &st); SU_T(!o && st == SU_BAD, B[i]); free(o); }
    free(e); c.toml = 1; c.timeout = 120; e = su_entry(&c, C, 1, "/w");
    SU_T(!strcmp(e, "[mcp_servers." SU_NAME "]\ncommand = \"/opt/k a/katana\"\nargs = [\"cli\", \"mcp\", \"serve\", \"--studio\", \"--cwd\", \"/w\"]\ntool_timeout_sec = 120\n"), "toml entry");
    static const char *const T[] = {"", "model = \"x\"\n", "a = 1", "# c\n[mcp_servers.other]\ncommand = \"y\"\n\n[tui]\nx = [\n  [1],\n]\n"};
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) {
        o = su_toml(T[i], e, C, &st); SU_T(o && st == SU_CHANGED && !strncmp(o, T[i], strlen(T[i])), "toml: added at the end"); if (!o) continue;
        SU_T(!su_toml(o, e, C, &st) && st == SU_SAME, "toml: second time"); SU_T(!su_toml(o, NULL, "/other", &st) && st == SU_OTHER, "toml: another program");
        p = su_toml(o, NULL, C, &st); SU_T(p && !strstr(p, SU_NAME) && !strncmp(p, T[i], strlen(T[i])), "toml: removed"); free(p); free(o);
    }
    o = su_toml("[mcp_servers.\"" SU_NAME "\"]\ncommand = \"/old\"\n[mcp_servers." SU_NAME ".env]\nA = \"1\"\n\n[z]\nk = 1\n", e, C, &st);
    SU_T(o && !strstr(o, "/old") && !strstr(o, ".env") && strstr(o, "\n\n[z]\nk = 1\n"), "toml: old block replaced, next table kept"); free(o);
    static const char *const U[] = {"mcp_servers = {}\n", "mcp_servers.a.command = \"x\"\n", "[mcp_servers]\n" SU_NAME " = { command = \"x\" }\n"};
    for (size_t i = 0; i < 3; i++) { o = su_toml(U[i], e, C, &st); SU_T(!o && st == SU_BAD, U[i]); free(o); }
    free(e); SU_T(su_in_list("a,bc", "bc") && !su_in_list("a,bc", "b") && !su_in_list("abc", "bc"), "lists");
    {   /* o que e marcado em maquinas inventadas, numa pasta que nao existe */
        static const struct { double ram; int all, studio; const char *with, *only, *want; } M[] = {
            {64, 0, 0, NULL, NULL, "qwen4-35b,qwen4-vision,embeddinggemma-2,"}, {64, 0, 1, NULL, NULL, "qwen4-35b,qwen4-vision,embeddinggemma-2,flux2-klein,trellis2,dinov3,"},
            {30, 0, 0, NULL, NULL, "qwen3.6-35b,qwen3.6-vision,embeddinggemma-2,"}, {24, 0, 0, "image", NULL, "gemma-4-26b,embeddinggemma-2,flux2-klein,"},
            {8, 0, 1, NULL, NULL, "embeddinggemma-2,flux2-klein,trellis2,dinov3,"}, {64, 1, 1, NULL, "dinov3", "dinov3,"} };
        for (size_t m = 0; m < sizeof M / sizeof *M; m++) {
            HwInfo h; memset(&h, 0, sizeof h); h.ram_gb = M[m].ram; int sel[64] = {0}; char got[600] = "";
            su_pick("/no/such/folder", &h, M[m].all, M[m].studio, M[m].with, M[m].only, sel);
            for (int i = 0; i < N_CAT; i++) if (sel[i]) { const size_t l = strlen(got); snprintf(got + l, sizeof got - l, "%s,", g_cat[i].id); }
            SU_T(!strcmp(got, M[m].want), got);
        }
    }
    printf("setup-selftest: %d tests, %d failures\n", n, bad); return bad != 0;
#undef SU_T
}
