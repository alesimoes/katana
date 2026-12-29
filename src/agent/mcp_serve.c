/* ---------- katana mcp serve: o katana como servidor MCP (docs/studio/mcp.md) ----------
 * Expoe as ferramentas de arquivos e busca do proprio katana (Read, Write, Edit, Grep, Find, Symbols, NotebookEdit), so com --allow-shell
 * Bash, e as do estudio (Studio*, Game*, Render) dos modulos ligados; --studio deixa so estas. Find e Symbols consultam o indice
 * da pasta; LSP nao entra (sobe servidores de linguagem externos, fora do que o serve promete). Quem chama e o cliente MCP de outro programa; o katana nao pergunta nada a ninguem aqui:
 *  - as regras never e ask do KATANA.md da pasta valem (never recusa; ask recusa, porque nao ha a quem perguntar);
 *  - os caminhos ficam presos a pasta de trabalho (cwd, --cwd, --root) ou, fora do --studio e do --http, as roots que o cliente declarar (roots/list);
 *  - Bash nao e preso a pasta (um shell faz qualquer coisa): por isso so liga com --allow-shell, e nunca por HTTP.
 * O protocolo anda num descritor proprio (copia do stdout original); o stdout das ferramentas vai para o stderr e o stdin
 * das ferramentas e /dev/null, assim nada que uma ferramenta imprima estraga o protocolo nem consome mensagens.
 * Revisoes do protocolo: 2026-07-28 (sem sessao, versao em cada pedido) e, com initialize, 2025-11-25, 2025-06-18 e 2025-03-26.
 * As partes: mcp_work.c (as chamadas do estudio como trabalhos) e mcp_http.c (o transporte HTTP). */
#define MCPS_MAXROOT 8
typedef struct { const char *name, *title; int ro, destr, idem, open, shell; } McpsTool;
static const McpsTool g_mcps_tools[] = {
    {"Read", "Read a file", 1, 0, 1, 0, 0},
    {"Grep", "Search file contents", 1, 0, 1, 0, 0},
    {"Find", "Find where something is in the code", 1, 0, 1, 0, 0},
    {"Symbols", "Query the symbol index (definitions, references, callers, outline)", 1, 0, 1, 0, 0},
    {"Write", "Write a file", 0, 1, 1, 0, 0},
    {"Edit", "Edit a file", 0, 0, 0, 0, 0},
    {"NotebookEdit", "Edit a notebook cell", 0, 0, 0, 0, 0},
    {"Bash", "Run a shell command", 0, 1, 0, 1, 1},
    {NULL, NULL, 0, 0, 0, 0, 0}
};
static char g_mcps_root[MCPS_MAXROOT][4200];
static int g_mcps_nroot, g_mcps_shell, g_mcps_readonly, g_mcps_only, g_mcps_roots, g_mcps_init, g_mcps_out = 1;      /* only: --studio */

static void mcps_send(const char *msg) {
    const size_t n = strlen(msg);
    size_t o = 0;
    while (o < n) { const ssize_t w = write(g_mcps_out, msg + o, n - o); if (w <= 0) { if (w < 0 && errno == EINTR) continue; return; } o += (size_t)w; }
    if (write(g_mcps_out, "\n", 1) < 0) { /* sem leitor: o proximo read acaba */ }
}
/* de onde veio um pedido e para onde vai a resposta */
typedef struct { int http, conn, modern, newsess; unsigned gen; char sess[40]; const char *hver, *hmethod, *hname; } McpsReq;      /* h*: cabecalhos HTTP, so enquanto o pedido e lido */
typedef struct { const char *name, *title; int ro; const char *desc, *props, *req; } McpsOwn;      /* ferramenta do proprio servidor */
static int mcps_handle(const McpsReq *q, const char *o);
static int mcps_studio(const char *name);
static int mcps_paths_ok(const char *v, char *out, size_t cap);
#ifndef _WIN32
static void mcph_reply(const McpsReq *q, const char *msg, int status);
static void mcph_defer(const McpsReq *q);
static void mcph_note(const McpsReq *q, const char *msg);
#else
static void mcph_reply(const McpsReq *q, const char *msg, int status) { (void)q; (void)msg; (void)status; }
#endif
static void mcps_out(const McpsReq *q, const char *msg, int status) { if (q->http) mcph_reply(q, msg, status); else mcps_send(msg); }
static void mcps_error(const McpsReq *q, const char *idraw, size_t il, int code, const char *msg, const char *data) {
    McpB r = {0};
    mcp_bputs(&r, "{\"jsonrpc\":\"2.0\",\"id\":"); mcp_bput(&r, idraw, il);
    char t[40]; snprintf(t, sizeof t, ",\"error\":{\"code\":%d,\"message\":", code); mcp_bputs(&r, t); mcp_besc(&r, msg);
    if (data) { mcp_bputs(&r, ",\"data\":"); mcp_bputs(&r, data); }
    mcp_bputs(&r, "}}");
    mcps_out(q, r.p, q->modern ? code == -32601 ? 404 : 400 : 200); free(r.p);
}
static void mcps_result(const McpsReq *q, const char *idraw, size_t il, const char *result) {      /* result: um objeto JSON */
    McpB r = {0};
    mcp_bputs(&r, "{\"jsonrpc\":\"2.0\",\"id\":"); mcp_bput(&r, idraw, il); mcp_bputs(&r, ",\"result\":");
    if (q->modern) { mcp_bputs(&r, "{\"resultType\":\"complete\""); if (strcmp(result, "{}")) mcp_bputs(&r, ","); result++; }
    mcp_bputs(&r, result); mcp_bputs(&r, "}");
    mcps_out(q, r.p, 200); free(r.p);
}
#ifndef _WIN32
static void mcps_defer(const McpsReq *q) { if (q->http) mcph_defer(q); }
static void mcps_note(const McpsReq *q, const char *msg) { if (q->http) mcph_note(q, msg); else if (msg) mcps_send(msg); }      /* msg NULL: so para a conexao nao parecer morta */
#endif
/* caminho normalizado sem "." e ".."; links resolvidos no que ja existe. 0 se nao deu */
static int mcps_resolve(const char *path, char *out, size_t cap) {
    char abs[4600], norm[4600];
    if (fs_is_abs(path)) snprintf(abs, sizeof abs, "%s", path);
    else { char cwd[4200]; if (!getcwd(cwd, sizeof cwd)) return 0; snprintf(abs, sizeof abs, "%s/%s", cwd, path); }
    size_t n = 0;
    norm[0] = 0;
    for (char *save = NULL, *t = strtok_r(abs, "/", &save); t; t = strtok_r(NULL, "/", &save)) {
        if (!strcmp(t, ".") || !*t) continue;
        if (!strcmp(t, "..")) { while (n && norm[n - 1] != '/') n--; if (n) n--; norm[n] = 0; continue; }
        n += (size_t)snprintf(norm + n, sizeof norm - n, "/%s", t);
    }
    if (!n) snprintf(norm, sizeof norm, "/");
    /* realpath do maior prefixo que existe, depois o resto */
    char head[4600], rest[4600] = "", real[4600];
    snprintf(head, sizeof head, "%s", norm);
    for (;;) {
        if (realpath(head, real)) break;
        char *sl = strrchr(head, '/');
        if (!sl) return 0;
        snprintf(rest + 0, 1, "%s", "");
        char tmp[4600]; snprintf(tmp, sizeof tmp, "%s%s", sl, rest); snprintf(rest, sizeof rest, "%s", tmp);
        if (sl == head) { head[1] = 0; if (!realpath("/", real)) return 0; break; }
        *sl = 0;
    }
    snprintf(out, cap, "%s%s", real, strcmp(real, "/") ? rest : (rest[0] ? rest : ""));
    if (!out[0]) snprintf(out, cap, "/");
    return 1;
}
static int mcps_inside(const char *path) {
    char r[4600];
    if (!mcps_resolve(path, r, sizeof r)) return 0;
    for (int i = 0; i < g_mcps_nroot; i++) {
        const size_t l = strlen(g_mcps_root[i]);
        if (!strncmp(r, g_mcps_root[i], l) && (r[l] == 0 || r[l] == '/' || l == 1)) return 1;
    }
    return 0;
}
static void mcps_add_root(const char *p) {
    char r[4600];
    if (g_mcps_nroot >= MCPS_MAXROOT || !realpath(p, r) || strlen(r) >= sizeof g_mcps_root[0]) return;
    snprintf(g_mcps_root[g_mcps_nroot++], sizeof g_mcps_root[0], "%s", r);
}
/* roots/list do cliente: troca as raizes; devolve quantas valeram */
static void mcps_roots_from(const char *res) {
    const char *arr = res ? mcp_get(res, "roots") : NULL;
    if (!arr || *arr != '[') return;
    char old[MCPS_MAXROOT][4200]; const int on = g_mcps_nroot;
    memcpy(old, g_mcps_root, sizeof old);
    g_mcps_nroot = 0;
    const char *v, *np;
    for (const char *p = arr + 1; (np = mcp_elem(p, &v)) != NULL; p = np) {
        char *u = mcp_dupstr(mcp_get(v, "uri"));
        if (u && !strncmp(u, "file://", 7)) {
            char dec[4200]; size_t k = 0;
            for (const char *q = u + 7; *q && k + 1 < sizeof dec; q++) {
                if (*q == '%' && isxdigit((unsigned char)q[1]) && isxdigit((unsigned char)q[2])) { char h[3] = {q[1], q[2], 0}; dec[k++] = (char)strtol(h, NULL, 16); q += 2; }
                else dec[k++] = *q;
            }
            dec[k] = 0;
            mcps_add_root(dec);
        }
        free(u);
    }
    if (!g_mcps_nroot) { memcpy(g_mcps_root, old, sizeof old); g_mcps_nroot = on; return; }
    if (!mcps_inside(".") && chdir(g_mcps_root[0]) != 0) { /* fica onde esta */ }
}
/* confere os caminhos dos argumentos; 1 = ok, senao out recebe o motivo */
static int mcps_args_ok(const char *js, const char *end, char *out, size_t cap) {
    static const char *const keys[] = {"file_path", "path", "file", "notebook_path", "pattern", "glob", NULL};
    for (int i = 0; keys[i]; i++) {
        char *v = ct_str(js, end, keys[i]);
        if (!v) continue;
        const int pat = !strcmp(keys[i], "pattern") || !strcmp(keys[i], "glob");
        int ok = 1;
        if (pat) { if (fs_is_abs(v) || strstr(v, "../") || !strcmp(v, "..")) ok = fs_is_abs(v) ? mcps_inside(v) && !strstr(v, "..") : 0; }
        else if (v[0]) ok = mcps_inside(v);
        if (!ok) { snprintf(out, cap, "error: %.200s is outside the folders this katana server may use (%s); use a path inside the working folder", v, g_mcps_root[0]); free(v); return 0; }
        free(v);
    }
    return 1;
}
/* As ferramentas do estudio recebem caminhos em muitos argumentos, tambem dentro de objetos e de chaves que o esquema nao lista. Por isso todo
 * texto do pedido e conferido como se fosse um caminho: relativo que fica dentro (inclusive por link) passa, e um texto comum passa por isso. */
static int mcps_str_ok(const char *s) {
    char p[4100]; s += strspn(s, " \t\r\n@");
    if (!strncasecmp(s, "file:", 5) || (s[0] == '~' && (s[1] == '/' || !s[1]))) return 0;
    if (strlen(s) < 4000) { if (!mcps_inside(s[0] ? s : ".")) return 0; } else if (s[0] == '/') return 0;
    for (size_t n; *s; s += n + (s[n] != 0)) {      /* listas: "a.hgt,/x/b.tif", "tree=/x" */
        n = strcspn(s, ",;=|\"'\r\n"); const char *q = s; size_t l = n; while (l && isspace((unsigned char)*q)) { q++; l--; }
        int up = 0; for (size_t i = 0; i + 1 < l; i++) if (q[i] == '.' && q[i + 1] == '.' && (!i || q[i - 1] == '/') && (i + 2 == l || q[i + 2] == '/')) up = 1;
        if (!up && !(l && q[0] == '/') && !(l > 1 && q[0] == '~' && q[1] == '/')) continue;
        if (l >= sizeof p || q[0] == '~') return 0;
        memcpy(p, q, l); p[l] = 0; if (!mcps_inside(p)) return 0;
    }
    return 1;
}
static int mcps_walk(const char *v, int depth, char *bad, size_t cap) {      /* 1 = ok; bad: o texto recusado, vazio se o JSON esta estragado */
    const char *x, *n; char k[128]; bad[0] = 0; v = mcp_ws(v); if (depth > 40 || !mcp_skip(v)) return 0;
    if (*v == '"') {
        const char *e = mcp_skip(v); for (const char *p = v; p + 6 <= e; p++) if (!strncmp(p, "\\u0000", 6)) return 0;
        char *s = mcp_dupstr(v); const char *w = s ? mcp_ws(s) : ""; int ok = mcps_str_ok(w);
        if (!ok) snprintf(bad, cap, "%.200s", w); else if (*w == '{' || *w == '[') { ok = !mcp_skip(w) || mcps_walk(w, depth + 1, bad, cap); }      /* objeto mandado como texto */
        free(s); return ok;
    }
    if (*v == '{') { for (const char *p = v + 1; (n = mcp_member(p, k, sizeof k, &x)); p = n) { if (!mcps_str_ok(k)) { snprintf(bad, cap, "%s", k); return 0; } if (!mcps_walk(x, depth + 1, bad, cap)) return 0; } }
    else if (*v == '[') for (const char *p = v + 1; (n = mcp_elem(p, &x)); p = n) if (!mcps_walk(x, depth + 1, bad, cap)) return 0;
    return 1;
}
static int mcps_paths_ok(const char *v, char *out, size_t cap) {
    char bad[300]; if (*mcp_ws(v) == '{' && mcps_walk(v, 0, bad, sizeof bad)) return 1;
    if (*mcp_ws(v) != '{' || !bad[0]) snprintf(out, cap, "error: the arguments are not a valid JSON object");
    else snprintf(out, cap, "error: %.200s is outside the folder this katana server may use (%.300s). Use a path relative to it, without going up", bad, g_mcps_root[0]);
    return 0;
}
/* ferramenta do estudio, de um modulo ligado */
static int mcps_studio_name(const char *n) { return !strncmp(n, "Studio", 6) || !strncmp(n, "Game", 4) || !strcmp(n, "Render"); }
static int mcps_studio(const char *name) {
    const char *n, *d, *p, *r; if (g_mcps_readonly || !mcps_studio_name(name)) return 0;
    for (int k = 0; ct_tool_info(k, &n, &d, &p, &r); k++) if (!strcmp(n, name)) return 1;
    return 0;
}
#include "agent/mcp_work.c"
#ifndef _WIN32
#include "agent/mcp_http.c"
#endif
static const McpsTool *mcps_find(const char *name) {
    if (g_mcps_only) return NULL;
    for (int i = 0; g_mcps_tools[i].name; i++) {
        const McpsTool *t = &g_mcps_tools[i];
        if (strcmp(t->name, name)) continue;
        if (t->shell && !g_mcps_shell) return NULL;
        if (g_mcps_readonly && !t->ro) return NULL;
        return t;
    }
    return NULL;
}
static void mcps_tool_json(McpB *o, const char *name, const char *title, const char *desc, const char *tail, const char *props, const char *req, const char *hints) {
    McpB d = {0}; mcp_bputs(&d, desc); if (tail) mcp_bputs(&d, tail);
    if (o->n && o->p[o->n - 1] != '[') mcp_bputs(o, ",");
    mcp_bputs(o, "{\"name\":"); mcp_besc(o, name);
    mcp_bputs(o, ",\"title\":"); mcp_besc(o, title);
    mcp_bputs(o, ",\"description\":"); mcp_besc(o, d.p); free(d.p);
    mcp_bputs(o, ",\"inputSchema\":{\"type\":\"object\",\"properties\":{"); mcp_bputs(o, props); mcp_bputs(o, "}");
    if (req && req[0]) { mcp_bputs(o, ",\"required\":["); mcp_bputs(o, req); mcp_bputs(o, "]"); }
    mcp_bputs(o, "},\"annotations\":{"); mcp_bputs(o, hints); mcp_bputs(o, "}}");
}
static void mcps_hints(char *a, size_t cap, int ro, int destr, int idem, int open) { snprintf(a, cap, "\"readOnlyHint\":%s,\"destructiveHint\":%s,\"idempotentHint\":%s,\"openWorldHint\":%s", ro ? "true" : "false", destr ? "true" : "false", idem ? "true" : "false", open ? "true" : "false"); }
/* ---- o guia das ferramentas (encaixe "guide", docs/studio/guide.md): instrucoes, recursos, prompts e StudioGuide saem da mesma fonte ---- */
static int mcps_has(const char *n) {
    int own = !strcmp(n, "StudioGuide");
#ifndef _WIN32
    for (int i = 0; MCPW_OWN[i].name; i++) own |= !strcmp(MCPW_OWN[i].name, n);
#endif
    return own ? mcps_studio("Studio") : mcps_studio(n);
}
static const ModGuide *mcps_guide(void) { mod_poll(); return mcps_studio("Studio") ? mod_plug("guide", 0) : NULL; }
#define MCPS_URI "katana://guide"
static void mcps_guide_tool(McpB *o) {
    const ModGuide *g = mcps_guide(); if (!g) return;
    McpB d = {0}; char a[200]; ModTopic t; int n = 0; mcp_bputs(&d, "How to use this studio: which tool for which request, recipes from end to end, and one page per tool with examples, what comes back, how long it takes, errors and limits. Call it before the first use of a tool. topic: a recipe (");
    for (int i = 0; g->topic(i, mcps_has, &t); i++) if (t.recipe) { if (n++) mcp_bputs(&d, ", "); mcp_bputs(&d, t.name); }
    mcp_bputs(&d, "), the name of a tool, or the request of the user in his words. Without topic: the index. It makes nothing and answers at once.");
    mcps_hints(a, sizeof a, 1, 0, 1, 0); mcps_tool_json(o, "StudioGuide", "The guide of the studio", d.p, NULL, "\"topic\": {\"type\": \"string\", \"description\": \"Like car, fivem, StudioMake, or: quero um personagem com espada\"}", "", a); free(d.p);
}
/* resources e prompts; 0 = nao e daqui */
static int mcps_guide_rpc(const McpsReq *q, const char *iv, size_t il, const char *m, const char *pr) {
    const ModGuide *g = !strncmp(m, "resources/", 10) || !strncmp(m, "prompts/", 8) ? mcps_guide() : NULL; if (!g) return 0;
    McpB r = {0}; ModTopic t; const char *const cache = q->modern ? ",\"ttlMs\":60000,\"cacheScope\":\"private\"}" : "}";
    if (!strcmp(m, "resources/list")) {
        mcp_bputs(&r, "{\"resources\":[{\"uri\":\"" MCPS_URI "\",\"name\":\"guide\",\"title\":\"Studio guide: index\",\"description\":\"The rules, and which recipe or tool serves which request\",\"mimeType\":\"text/markdown\"}");
        for (int i = 0; g->topic(i, mcps_has, &t); i++) { mcp_bputs(&r, ",{\"uri\":\"" MCPS_URI "/"); mcp_bputs(&r, t.name); mcp_bputs(&r, "\",\"name\":"); mcp_besc(&r, t.name); mcp_bputs(&r, ",\"title\":"); mcp_besc(&r, t.title); mcp_bputs(&r, ",\"description\":"); mcp_besc(&r, t.about); mcp_bputs(&r, ",\"mimeType\":\"text/markdown\"}"); }
        mcp_bputs(&r, "]"); mcp_bputs(&r, cache);
    } else if (!strcmp(m, "resources/templates/list")) { mcp_bputs(&r, "{\"resourceTemplates\":[]"); mcp_bputs(&r, cache); }
    else if (!strcmp(m, "prompts/list")) {
        int n = 0; mcp_bputs(&r, "{\"prompts\":[");
        for (int i = 0; g->topic(i, mcps_has, &t); i++) if (t.recipe) { if (n++) mcp_bputs(&r, ","); mcp_bputs(&r, "{\"name\":"); mcp_besc(&r, t.name); mcp_bputs(&r, ",\"title\":"); mcp_besc(&r, t.title); mcp_bputs(&r, ",\"description\":"); mcp_besc(&r, t.about); mcp_bputs(&r, ",\"arguments\":[{\"name\":\"request\",\"description\":\"What you want, in your own words\",\"required\":false}]}"); }
        mcp_bputs(&r, "]"); mcp_bputs(&r, cache);
    } else {
        const int read = !strcmp(m, "resources/read"); if (!read && strcmp(m, "prompts/get")) return 0;
        char *w = pr ? mcp_dupstr(mcp_get(pr, read ? "uri" : "name")) : NULL; const size_t ul = sizeof MCPS_URI - 1; const char *id = !w ? NULL : !read ? w : strncmp(w, MCPS_URI, ul) ? NULL : !w[ul] ? "" : w[ul] == '/' ? w + ul + 1 : NULL; int ok = read && id && !*id;
        for (int i = 0; id && !ok && g->topic(i, mcps_has, &t); i++) ok = !strcmp(t.name, id) && (read || t.recipe);
        if (!ok) { McpB d = {0}; if (read) { mcp_bputs(&d, "{\"uri\":"); mcp_besc(&d, w ? w : ""); mcp_bputs(&d, "}"); } mcps_error(q, iv, il, read && !q->modern ? -32002 : -32602, read ? "Resource not found" : "unknown prompt", d.p); free(d.p); free(w); return 1; }
        char *x = g->text(id, "mcp", mcps_has);
        if (read) { mcp_bputs(&r, "{\"contents\":[{\"uri\":"); mcp_besc(&r, w); mcp_bputs(&r, ",\"mimeType\":\"text/markdown\",\"text\":"); mcp_besc(&r, x); mcp_bputs(&r, "}]"); mcp_bputs(&r, cache); }
        else {
            const char *a = pr ? mcp_get(pr, "arguments") : NULL; char *rq = a ? mcp_dupstr(mcp_get(a, "request")) : NULL; McpB c = {0}; mcp_bputs(&c, "Use the studio tools to do this, following the recipe below.\n\nRequest: "); mcp_bputs(&c, rq && *rq ? rq : "(ask me what I want before you start)"); mcp_bputs(&c, "\n\n"); mcp_bputs(&c, x);
            mcp_bputs(&r, "{\"description\":"); mcp_besc(&r, t.about); mcp_bputs(&r, ",\"messages\":[{\"role\":\"user\",\"content\":{\"type\":\"text\",\"text\":"); mcp_besc(&r, c.p); mcp_bputs(&r, "}}]}"); free(c.p); free(rq);
        }
        free(x); free(w);
    }
    mcps_result(q, iv, il, r.p); free(r.p); return 1;
}
static void mcps_tools_list(McpB *o, int modern) {
    const char *name, *desc, *props, *req; char a[200];
    mcp_bputs(o, modern ? "{\"ttlMs\":60000,\"cacheScope\":\"private\",\"tools\":[" : "{\"tools\":[");
    mod_poll();
    for (int i = 0; g_mcps_tools[i].name; i++) {
        const McpsTool *t = &g_mcps_tools[i];
        if (!mcps_find(t->name)) continue;
        for (int k = 0; ct_tool_info(k, &name, &desc, &props, &req); k++) if (!strcmp(name, t->name)) { mcps_hints(a, sizeof a, t->ro, t->destr, t->idem, t->open); mcps_tool_json(o, name, t->title, desc, NULL, props, req, a); break; }
    }
    mcps_guide_tool(o);
    int own = 0; char tail[300] = " Paths are relative to the working folder of this server.";
#ifndef _WIN32
    if (g_mcps_wait > 0) snprintf(tail, sizeof tail, " Paths are relative to the working folder of this server. If it needs more than %d s the answer is a task id: get the result with StudioTaskStatus.", g_mcps_wait);
#endif
    for (int k = 0; ct_tool_info(k, &name, &desc, &props, &req); k++) {
        if (!mcps_studio(name)) continue;
        char title[80]; size_t t = 0; for (const char *c = name; *c && t + 2 < sizeof title; c++) { if (c != name && isupper((unsigned char)*c)) title[t++] = ' '; title[t++] = *c; } title[t] = 0;
        static const char RD[] = "Then look at the file with Read. "; const char *r = strstr(desc, RD); McpB d = {0}; mcp_bput(&d, desc, r ? (size_t)(r - desc) : strlen(desc)); if (r) mcp_bputs(&d, r + strlen(RD));      /* la fora a imagem ja vem na resposta */
        mcps_hints(a, sizeof a, 0, 0, 0, !strcmp(name, "StudioCity") || !strcmp(name, "GameProject")); mcps_tool_json(o, name, title, d.p, tail, props, req, a); free(d.p); own = 1;
    }
#ifndef _WIN32
    for (int i = 0; own && MCPW_OWN[i].name; i++) { const McpsOwn *t = &MCPW_OWN[i]; mcps_hints(a, sizeof a, t->ro, 0, t->ro, 0); mcps_tool_json(o, t->name, t->title, t->desc, NULL, t->props, t->req, a); }
#endif
    (void)own; mcp_bputs(o, "]}");
}
/* capacidades, identidade e instrucoes: o fim comum das respostas de initialize e server/discover */
static void mcps_about(McpB *r, int modern) {
    const char *id = g_mcps_only ? "{\"name\":\"katana-studio\",\"title\":\"katana studio: 3D objects, cities, characters and games\",\"version\":\"0.2\"}" : "{\"name\":\"katana\",\"title\":\"katana file, search and studio tools\",\"version\":\"0.2\"}";
    const ModGuide *g = mcps_guide();
    mcp_bputs(r, g ? "\"capabilities\":{\"tools\":{\"listChanged\":false},\"resources\":{},\"prompts\":{}}," : "\"capabilities\":{\"tools\":{\"listChanged\":false}},"); mcp_bputs(r, modern ? "\"_meta\":{\"io.modelcontextprotocol/serverInfo\":" : "\"serverInfo\":"); mcp_bputs(r, id); mcp_bputs(r, modern ? "}," : ",");
    McpB t = {0}; char *ab = g ? g->text("about", "mcp", mcps_has) : NULL; mcp_bputs(&t, ab ? ab : ""); free(ab);
    if (!g_mcps_only) mcp_bputs(&t, g_mcps_shell ? "Files, search and a shell, limited to the working folder by path (the shell is not limited). The KATANA.md rules of the folder apply." : "Files and search, limited to the working folder. The KATANA.md rules of the folder apply.");
    mcp_bputs(r, "\"instructions\":"); mcp_besc(r, t.p); free(t.p);
}
#define MCPS_MODERN "2026-07-28"
static const char MCPS_SUPPORTED[] = "[\"" MCPS_MODERN "\",\"2025-11-25\",\"2025-06-18\",\"2025-03-26\"]";
static int mcps_version(const char *v) { char q[60]; snprintf(q, sizeof q, "\"%.50s\"", v); return v[0] && strstr(MCPS_SUPPORTED, q) != NULL; }
/* uma mensagem JSON-RPC (objeto que comeca em o). 0 = nada a responder (notificacao, ou resposta do cliente) */
static int mcps_handle(const McpsReq *rq, const char *o) {
    McpsReq q = *rq; const char *iv = mcp_get(o, "id"), *mv = mcp_get(o, "method"), *pr = mcp_get(o, "params"), *meta = pr ? mcp_get(pr, "_meta") : NULL;
    char m[100] = "", pv[60] = ""; if (mv && *mv == '"') mcp_dec(mv, m, sizeof m);
    if (!mv) {                                          /* resposta ao nosso roots/list */
        const char *rs = mcp_get(o, "result");
        if (g_mcps_roots && iv && rs && !strncmp(iv, "\"katana-roots\"", 14)) mcps_roots_from(rs);
        return 0;
    }
    if (!iv) {
        if (g_mcps_roots && (!strcmp(m, "notifications/initialized") || !strcmp(m, "notifications/roots/list_changed"))) mcps_send("{\"jsonrpc\":\"2.0\",\"id\":\"katana-roots\",\"method\":\"roots/list\"}");
#ifndef _WIN32
        if (!strcmp(m, "notifications/cancelled") && (!q.http || q.sess[0])) { const char *r = pr ? mcp_get(pr, "requestId") : NULL, *e = r ? mcp_skip(r) : NULL; if (e) mcpw_gone(&q, r, (size_t)(e - r), 1); }
#endif
        return 0;
    }
    const char *ie = *iv == '"' || *iv == '-' || isdigit((unsigned char)*iv) ? mcp_skip(iv) : NULL; const size_t il = ie ? (size_t)(ie - iv) : 0;
    if (!il) { mcps_error(&q, "null", 4, -32600, "the id must be a string or a number", NULL); return 1; }
    { const char *v = meta ? mcp_get(meta, "io.modelcontextprotocol/protocolVersion") : NULL; if (v && *v == '"') { mcp_dec(v, pv, sizeof pv); q.modern = 1; } }
    if ((q.modern && strcmp(pv, MCPS_MODERN)) || (q.http && !q.modern && q.hver[0] && (!mcps_version(q.hver) || !strcmp(q.hver, MCPS_MODERN)))) {
        q.modern = 1;      /* o erro leva o codigo HTTP dessa revisao */
        if (!pv[0] && !strcmp(q.hver, MCPS_MODERN)) { mcps_error(&q, iv, il, -32020, "Header mismatch: MCP-Protocol-Version needs the same version in params._meta", NULL); return 1; }
        McpB d = {0}; mcp_bputs(&d, "{\"supported\":"); mcp_bputs(&d, MCPS_SUPPORTED); mcp_bputs(&d, ",\"requested\":"); mcp_besc(&d, pv[0] ? pv : q.hver); mcp_bputs(&d, "}"); mcps_error(&q, iv, il, -32022, "Unsupported protocol version", d.p); free(d.p); return 1;
    }
    char *tn = !strcmp(m, "tools/call") && pr ? mcp_dupstr(mcp_get(pr, "name")) : NULL;
    char *hn = tn ? strdup(tn) : pr && !strcmp(m, "resources/read") ? mcp_dupstr(mcp_get(pr, "uri")) : pr && !strcmp(m, "prompts/get") ? mcp_dupstr(mcp_get(pr, "name")) : NULL; const int other = q.http && q.modern && hn && strcmp(q.hname, hn); free(hn);
    if (q.http && q.modern && (strcmp(q.hver, pv) || strcmp(q.hmethod, m) || other)) { mcps_error(&q, iv, il, -32020, "Header mismatch: MCP-Protocol-Version, Mcp-Method and Mcp-Name must be present and equal to the body", NULL); free(tn); return 1; }
    if (!strcmp(m, "initialize") && !q.modern) {
        const char *v = pr ? mcp_get(pr, "protocolVersion") : NULL, *cp = pr ? mcp_get(pr, "capabilities") : NULL; char ver[60] = "2025-11-25", t[120];
        if (v && *v == '"') { char c[60]; mcp_dec(v, c, sizeof c); if (mcps_version(c) && strcmp(c, MCPS_MODERN)) snprintf(ver, sizeof ver, "%s", c); }
        if (!q.http && !g_mcps_only) g_mcps_roots = cp && mcp_get(cp, "roots") != NULL;
        g_mcps_init = 1;
#ifndef _WIN32
        if (q.http) { unsigned char b[16] = {0}; FILE *u = fopen("/dev/urandom", "rb"); if (u) { if (fread(b, 1, sizeof b, u) != sizeof b) b[0] = 0; fclose(u); } for (int i = 0; i < 16; i++) snprintf(q.sess + 2 * i, 3, "%02x", b[i]); q.newsess = 1; }      /* so separa os pedidos de um cliente dos de outro; quem autoriza e a chave */
#endif
        McpB r = {0}; snprintf(t, sizeof t, "{\"protocolVersion\":\"%s\",", ver); mcp_bputs(&r, t); mcps_about(&r, 0); mcp_bputs(&r, "}"); mcps_result(&q, iv, il, r.p); free(r.p);
    }
    else if (!strcmp(m, "ping")) mcps_result(&q, iv, il, "{}");
    else if (!strcmp(m, "server/discover") && q.modern) { McpB r = {0}; mcp_bputs(&r, "{\"supportedVersions\":"); mcp_bputs(&r, MCPS_SUPPORTED); mcp_bputs(&r, ",\"ttlMs\":60000,\"cacheScope\":\"private\","); mcps_about(&r, 1); mcp_bputs(&r, "}"); mcps_result(&q, iv, il, r.p); free(r.p); }
    else if (!q.http && !q.modern && !g_mcps_init) mcps_error(&q, iv, il, -32002, "not initialized", NULL);
    else if (!strcmp(m, "tools/list")) { McpB r = {0}; mcps_tools_list(&r, q.modern); mcps_result(&q, iv, il, r.p); free(r.p); }
    else if (!strcmp(m, "tools/call")) {
        static char res[TOOL_WEB + 512];
        const McpsTool *t = tn ? mcps_find(tn) : NULL; const int st = tn && !t && mcps_studio(tn); int own = 0; const char *av = pr ? mcp_get(pr, "arguments") : NULL, *ae = av && *av == '{' ? mcp_skip(av) : NULL;
#ifndef _WIN32
        for (int i = 0; tn && mcps_studio("Studio") && MCPW_OWN[i].name; i++) own |= !strcmp(MCPW_OWN[i].name, tn);
#endif
        char *args = ae ? strndup(av, (size_t)(ae - av)) : strdup("{}"); McpB r = {0}; const ModGuide *g = tn && !strcmp(tn, "StudioGuide") ? mcps_guide() : NULL;
        if (g) { char *w = ct_str(args, args + strlen(args), "topic"), *x = g->text(w, "mcp", mcps_has); mcps_text_result(&r, x, !strncmp(x, "error", 5)); mcps_result(&q, iv, il, r.p); free(w); free(x); }
        else if (!t && !st && !own) mcps_error(&q, iv, il, -32602, "unknown tool", NULL);
        else if (t) {
            res[0] = 0;
            if (mcps_args_ok(args, args + strlen(args), res, sizeof res)) agent_tool(tn, args, args + strlen(args), res, sizeof res);
            mcps_text_result(&r, res, !strncmp(res, "error", 5)); mcps_result(&q, iv, il, r.p);
        }
        else if (st && !mcps_paths_ok(args, res, sizeof res)) { mcps_text_result(&r, res, 1); mcps_result(&q, iv, il, r.p); }
#ifdef _WIN32
        else { mcpw_run(&r, tn, args); mcps_result(&q, iv, il, r.p); }      /* sem processos filhos: responde no fim */
#else
        else if (own) mcpw_own(&q, iv, il, tn, args, meta ? mcp_get(meta, "progressToken") : NULL);
        else mcpw_call(&q, iv, il, tn, args, meta ? mcp_get(meta, "progressToken") : NULL, 1);
#endif
        free(r.p); free(args);
    }
    else if (!mcps_guide_rpc(&q, iv, il, m, pr)) mcps_error(&q, iv, il, -32601, "method not found", NULL);
    free(tn);
    return 1;
}
#ifndef _WIN32
static volatile sig_atomic_t g_mcps_quit;
static void mcps_on_quit(int s) { (void)s; g_mcps_quit = 1; }
/* o laco dos dois transportes: linhas em pin (-1 = nenhum), conexoes HTTP e trabalhos */
static void mcps_loop(int pin) {
    static struct pollfd p[8 + MCPH_CONNS + 2 * MCPW_JOBS]; McpB in = {0}; char b[65536]; mcp_bput(&in, "", 0);
    const int sg[3] = {SIGTERM, SIGINT, SIGHUP}; for (int i = 0; i < 3; i++) { struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_handler = mcps_on_quit; sigemptyset(&sa.sa_mask); sigaction(sg[i], &sa, NULL); }      /* sem SA_RESTART: o poll volta */
    while (!g_mcps_quit) {
        int n = 0; if (pin >= 0) p[n++] = (struct pollfd){pin, POLLIN, 0};
        n += mcph_fds(p + n, MCPH_CONNS + 2); n += mcpw_fds(p + n, 2 * MCPW_JOBS);
        if (poll(p, (nfds_t)n, mcpw_busy() ? 100 : 5000) < 0 && errno != EINTR) break;
        if (pin >= 0 && p[0].revents) {
            const ssize_t k = read(pin, b, sizeof b); if (k < 0 && errno == EINTR) continue;
            if (k <= 0) break;      /* o cliente fechou: os trabalhos param junto */
            mcp_bput(&in, b, (size_t)k); size_t at = 0;
            for (char *e; (e = memchr(in.p + at, '\n', in.n - at)); at = (size_t)(e - in.p) + 1) { *e = 0; const char *o = strchr(in.p + at, '{'); const McpsReq q = {0}; if (o) mcps_handle(&q, o); }
            memmove(in.p, in.p + at, in.n - at + 1); in.n -= at; if (in.n > ((size_t)8 << 20)) break;
        }
        mcpw_tick(); mcph_tick();
    }
    mcpw_stop(); free(in.p);
}
#endif
#define MCPS_USAGE "usage: katana mcp serve [--studio] [--cwd DIR] [--root DIR]... [--read-only] [--allow-shell] [--wait SECONDS]\n" \
    "                        [--http PORT [--token-file FILE] [--origin URL]...]\n" \
    "  --studio   only the 3D and game studio tools, no files and no shell (docs/studio/mcp.md)\n" \
    "  --wait     a studio call that needs longer answers with a task id (default 50; 0 = wait for the end)\n" \
    "  --http     MCP over HTTP on 127.0.0.1, with a token; 0 chooses a free port\n"
static int mcps_serve_cli(int argc, char **argv) {
    const char *cwd = NULL, *token = NULL; int port = -1, wait = -1;
    const char *roots[MCPS_MAXROOT]; int nr = 0;
    for (int i = 0; i < argc; i++) {
        const char *v = i + 1 < argc ? argv[i + 1] : NULL; char *e = NULL;
        if (!strcmp(argv[i], "--allow-shell")) g_mcps_shell = 1;
        else if (!strcmp(argv[i], "--read-only")) g_mcps_readonly = 1;
        else if (!strcmp(argv[i], "--studio")) g_mcps_only = 1;
        else if (!strcmp(argv[i], "--cwd") && v) { cwd = v; i++; }
        else if (!strcmp(argv[i], "--root") && v && nr < MCPS_MAXROOT) { roots[nr++] = v; i++; }
        else if (!strcmp(argv[i], "--token-file") && v) { token = v; i++; }
#ifndef _WIN32
        else if (!strcmp(argv[i], "--origin") && v && g_mcph_norg < 8) { g_mcph_org[g_mcph_norg++] = v; i++; }
#endif
        else if (!strcmp(argv[i], "--wait") && v && isdigit((unsigned char)*v) && (wait = (int)strtol(v, &e, 10)) >= 0 && !*e) i++;
        else if (!strcmp(argv[i], "--http") && v && isdigit((unsigned char)*v) && (port = (int)strtol(v, &e, 10)) >= 0 && port < 65536 && !*e) i++;
        else { fputs(MCPS_USAGE, stderr); return 2; }
    }
    if (g_mcps_only && (g_mcps_shell || g_mcps_readonly)) { fprintf(stderr, "katana mcp serve: --studio does not go with --allow-shell or --read-only\n"); return 2; }
    if (port >= 0 && g_mcps_shell) { fprintf(stderr, "katana mcp serve: a shell is never offered over HTTP\n"); return 2; }
#ifdef _WIN32
    if (port >= 0) { fprintf(stderr, "katana mcp serve: --http is not available on Windows yet; use stdio\n"); return 2; }
    (void)token;
#else
    if (wait >= 0) g_mcps_wait = wait;
#endif
    if (cwd && chdir(cwd) != 0) { fprintf(stderr, "katana mcp serve: cannot enter %s\n", cwd); return 1; }
    { char c[4200]; if (!getcwd(c, sizeof c)) return 1; if (!nr) mcps_add_root(c); for (int i = 0; i < nr; i++) mcps_add_root(roots[i]); }
    if (!g_mcps_nroot) { fprintf(stderr, "katana mcp serve: no usable folder\n"); return 1; }
    if (g_mcps_only || port >= 0) {      /* um cliente que nao diz a pasta comeca em / ou na pasta pessoal: ali ficam as chaves do usuario */
        char h[1024], hr[4600]; agent_home(h, sizeof h); if (!realpath(h, hr)) hr[0] = 0;
        for (int i = 0; i < g_mcps_nroot; i++) if (!strcmp(g_mcps_root[i], "/") || !strcmp(g_mcps_root[i], hr)) { fprintf(stderr, "katana mcp serve: %s is too wide for a working folder. Create a folder for the studio and give it with --cwd DIR\n", g_mcps_root[i]); return 1; }
        if (g_mcps_only && !mcps_studio("Studio")) { fprintf(stderr, "katana mcp serve: the studio is off (katana module on studio)\n"); return 1; }
    }
#ifndef _WIN32
    if (port >= 0 && (!mcph_key(token) || !mcph_listen(port))) return 1;
#endif
    /* protocolo em descritores proprios; as ferramentas ficam com stdout=stderr e stdin=/dev/null */
    const int pin = dup(0);
    g_mcps_out = dup(1);
    if (pin < 0 || g_mcps_out < 0) return 1;
    fcntl(pin, F_SETFD, FD_CLOEXEC); fcntl(g_mcps_out, F_SETFD, FD_CLOEXEC);
    dup2(2, 1);
    { int dn = open("/dev/null", O_RDONLY); if (dn >= 0) { dup2(dn, 0); close(dn); } }
    unsetenv("KATANA_UI");
    snprintf(g_alog_origin, sizeof g_alog_origin, "mcp-serve");      /* uso real: outro programa chama as ferramentas do katana */
    signal(SIGPIPE, SIG_IGN);
    fprintf(stderr, "katana mcp serve: folder %s%s%s (MCP " MCPS_MODERN ", 2025-11-25)\n", g_mcps_root[0], g_mcps_only ? ", studio only" : g_mcps_shell ? ", shell ON" : ", shell off", g_mcps_readonly ? ", read-only" : "");
#ifndef _WIN32
    setenv("KATANA_LINEBUF", "1", 1);      /* os filhos soltam o andamento linha a linha (app/main.c) */
    mcps_loop(port >= 0 ? -1 : pin);
#else
    FILE *in = fdopen(pin, "r");
    if (!in) return 1;
    static char line[1 << 20]; const McpsReq q = {0};
    while (fgets(line, sizeof line, in)) { const char *o = strchr(line, '{'); if (o) mcps_handle(&q, o); }
#endif
    return 0;
}
