/* ---------- uioe/conn_ext.c: a chamada de um conector externo com cartao (docs/uioe.md 3.8.5, fases U10 a U12) ----------
 * Uma consulta nomeada (ou a do esquema) vira UMA chamada de ferramenta MCP com argumentos tipados. Nunca texto livre para o servidor interpretar, nunca
 * uma ferramenta que nao seja somente leitura de um servidor do usuario (mcpx_plan_ok), diga o cartao o que disser. O resultado vira nos UN_FACT:
 *   name = servidor, sig = "consulta(argumentos)", text = as colunas, vkey = a data do dado, cls = record | clause | quote | schema.
 * Confianca pelo tipo: linha de consulta nomeada 90, clausula 80, valor de API externa 70, esquema 50; sem data, no maximo 40. Sem campo `date:` no cartao
 * vale a hora da leitura, menos em `finance`: cotacao sem a sua hora nao vale nada (U12).
 * So entram as colunas que `returns:` declara. UioeCall: arg = o rotulo da consulta (tambem a chave da memoria), arg2 = o nome da consulta. */
static int g_ux_json_n;
static void ux_cell(const char *v, char *o, size_t cap) {      /* valor JSON -> texto numa linha */
    char *s = *v == '"' ? mcp_dupstr(v) : NULL; const char *e = mcp_skip(v); size_t n = 0;
    if (s) { for (const char *p = s; *p && n + 1 < cap; p++) o[n++] = (unsigned char)*p < 32 ? ' ' : *p; free(s); }
    else if (e && strncmp(v, "null", 4)) for (const char *p = v; p < e && n + 1 < cap; p++) o[n++] = *p == '\n' ? ' ' : *p;
    o[n] = 0;
}
static void ux_node(UioeResult *r, const UxCard *c, const UxQuery *q, const char *disp, const char *text, const char *date) {
    if (!*text || r->nnode >= 8) { r->total++; return; }
    UioeNode *x = ur_node(r); if (!x) return;
    const int schema = !strcmp(q->name, "schema"); r->total++;
    x->kind = UN_FACT; x->line0 = x->line1 = r->nnode; snprintf(x->name, sizeof x->name, "%s", c->server); snprintf(x->sig, sizeof x->sig, "%.159s", disp); snprintf(x->cls, sizeof x->cls, "%s", schema ? "schema" : c->domain == UD_LEGAL ? "clause" : c->domain == UD_FINANCE ? "quote" : "record");
    ur_set_text(x, text); x->conf = schema ? 50 : c->domain == UD_LEGAL ? 80 : c->domain == UD_FINANCE ? 70 : 90;
    if (*date) snprintf(x->vkey, sizeof x->vkey, "%.40s", date);
    else if (schema || (!c->date[0] && c->domain != UD_FINANCE)) { time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm); strftime(x->vkey, sizeof x->vkey, "read %Y-%m-%d %H:%M", &tm); }
    else if (x->conf > 40) x->conf = 40;
    x->tier = schema ? 3 : 1; x->step = 1; x->relevance = 80 - r->nnode; x->ver = UV_NONE; x->sens = (uint8_t)c->sensitive;
    snprintf(x->how, sizeof x->how, "%.40s of the MCP server %.40s, by the connector card %.40s", schema ? "schema line" : "row of a named query", c->server, c->name);
}
static void ux_row(UioeResult *r, const UxCard *c, const UxQuery *q, const char *disp, const char *v) {      /* um item: objeto ou texto */
    char text[700] = "", date[48] = "", key[64], cell[300]; size_t n = 0; g_ux_json_n++;
    if (*v != '{') { ux_cell(v, text, sizeof text); }
    else { const char *mv, *np; for (const char *p = v + 1; (np = mcp_member(p, key, sizeof key, &mv)) != NULL; p = np) {
        ux_cell(mv, cell, sizeof cell); if (!cell[0]) continue;
        if (c->date[0] && !strcmp(key, c->date)) { snprintf(date, sizeof date, "%.47s", cell); continue; }
        int keep = !q->ncol; for (int i = 0; i < q->ncol; i++) if (!strcmp(q->col[i], key)) keep = 1;
        if (!keep || strstr(disp, cell)) continue;      /* coluna nao declarada; ou um argumento, que ja esta no rotulo */
        n += (size_t)snprintf(text + n, n < sizeof text ? sizeof text - n : 0, "%s%s %s", n ? "; " : "", key, cell); if (n >= sizeof text) n = sizeof text - 1; } }
    if (!date[0] && c->date[0]) { const char *d = strstr(text, c->date); if (d && *v != '{') { d += strlen(c->date); while (*d == '=' || *d == ':' || *d == ' ') d++; snprintf(date, sizeof date, "%.*s", (int)strcspn(d, ";, \t"), d); } }
    ux_node(r, c, q, disp, text, date);
}
static int ux_json(UioeResult *r, const UxCard *c, const UxQuery *q, const char *disp, const char *t) {      /* 1 = era JSON */
    t = mcp_ws(t); if (*t != '[' && *t != '{') return 0;
    const char *arr = *t == '[' ? t : NULL, *v, *np; g_ux_json_n = 0;
    if (!arr) { static const char *const k[] = {"rows", "items", "results", "data", "result", NULL}; for (int i = 0; k[i] && !arr; i++) { const char *g = mcp_get(t, k[i]); if (g && *g == '[') arr = g; } }
    if (arr) { for (const char *p = arr + 1; (np = mcp_elem(p, &v)) != NULL; p = np) ux_row(r, c, q, disp, v); return g_ux_json_n || *mcp_ws(arr + 1) == ']'; }
    if (!mcp_skip(t)) return 0;
    ux_row(r, c, q, disp, t); return 1;
}
/* chama a ferramenta da consulta; o texto do resultado, sem a linha de aviso, em out. Devolve UR_* */
static int ux_invoke(UxCard *c, const UxQuery *q, const char *js, char *out, size_t cap, char *note, size_t ncap) {
    char tool[160]; snprintf(tool, sizeof tool, "%s__%s", c->server, q->tool); int nm, nd;
    mcp_init(0); int tj = -1; McpSrv *s = mcp_resolve(tool, &tj);
    if (!s) { snprintf(note, ncap, "no MCP server named %s is configured", c->server); return UR_UNAVAILABLE; }
    if (!s->alive && !s->was_ok) { snprintf(note, ncap, "the MCP server %s is not running (%.100s)", c->server, s->err); return UR_UNAVAILABLE; }
    if (tj < 0) { snprintf(note, ncap, "the MCP server %s has no tool %s", c->server, q->tool); return UR_UNAVAILABLE; }
    if (!mcpx_plan_ok(tool)) { snprintf(note, ncap, "%s is not declared read-only by a server of the user's own configuration: never called before the model", tool); return UR_UNAVAILABLE; }
    ux_count(c, 0, &nm, &nd);
    if (nd >= c->rate_day || nm >= c->rate_min) { snprintf(note, ncap, "%s limit reached (%d calls per %s)", nd >= c->rate_day ? "daily" : "per-minute", nd >= c->rate_day ? c->rate_day : c->rate_min, nd >= c->rate_day ? "day" : "minute"); return UR_UNAVAILABLE; }
    ux_count(c, 1, &nm, &nd);
    McpB w = {0}; mcp_bputs(&w, "{\"arguments\":"); mcp_bputs(&w, js); mcp_bputs(&w, "}"); g_mcp_ms_cap = c->timeout_ms; mcp_call(tool, w.p, out, cap); g_mcp_ms_cap = 0; free(w.p);
    char *b = !strncmp(out, "[external content", 17) ? strchr(out, '\n') : NULL; if (b) memmove(out, b + 1, strlen(b + 1) + 1);
    if (!strncmp(out, "error:", 6)) { const int to = strstr(out, "got no answer") != NULL; snprintf(note, ncap, "%.*s", (int)(strcspn(out, "\n") < 180 ? strcspn(out, "\n") : 180), out + 7); return to ? UR_TIMEOUT : UR_ERROR; }
    return UR_OK;
}
/* a lista de valores das colunas de `entities:` (consulta `entities(column)`), lida uma vez e guardada na memoria pelo prazo de `cache:` */
static void ux_values(UxCard *c) {
    UxQuery *q = ux_query(c, "entities"); if (!q || !c->nent || !(c->autob & UXA_NAMED)) return;
    if (c->val_t > 0 && now_sec() - c->val_t < (c->cache_s > 60 ? c->cache_s : 60)) return;
    c->val_t = now_sec(); c->nval = 0; if (!c->val) c->val = calloc(256, sizeof *c->val);
    if (!c->val) return;
    for (int e = 0; e < c->nent; e++) {
        McpB js = {0}; char disp[160], miss[160], note[220]; UioeAsk *none = (UioeAsk *)calloc(1, sizeof *none); char *out = (char *)malloc(8000);
        if (none && out && ux_fill(c, q, none, c->ent[e], &js, disp, sizeof disp, miss, sizeof miss) && ux_invoke(c, q, js.p, out, 8000, note, sizeof note) == UR_OK) {
            const char *t = mcp_ws(out), *arr = *t == '[' ? t : *t == '{' ? mcp_get(t, "values") : NULL, *v, *np;
            if (arr && *arr == '[') { for (const char *p = arr + 1; (np = mcp_elem(p, &v)) != NULL && c->nval < 256; p = np) if (*v == '"') { ux_cell(v, c->val[c->nval], 64); if (c->val[c->nval][0]) c->nval++; } }
            else for (char *sv = NULL, *l = strtok_r(out, "\n", &sv); l && c->nval < 256; l = strtok_r(NULL, "\n", &sv)) if (*l && *l != '[') snprintf(c->val[c->nval++], 64, "%.63s", ux_trim(l)); }
        free(js.p); free(none); free(out); }
}
static int cx_ext(UioeCtx *cx, const UioeCall *q, UioeResult *r) {
    char id[60]; snprintf(id, sizeof id, "%s", q->arg2); char *bar = strchr(id, ' '); if (bar) *bar = 0;
    UxCard *c = ux_by_id(id); UxQuery *u = c && bar ? ux_query(c, bar + 1) : NULL; const UioeAsk *a = &cx->s->cur->ask;
    snprintf(r->source, sizeof r->source, "%s", id);
    if (!u) { r->status = UR_UNAVAILABLE; snprintf(r->note, sizeof r->note, "no such query in the card"); return r->status; }
    McpB js = {0}; char disp[220], miss[200]; char *out = (char *)malloc(8000);
    if (!out || !ux_fill(c, u, a, NULL, &js, disp, sizeof disp, miss, sizeof miss)) { free(out); free(js.p); r->status = UR_UNAVAILABLE; snprintf(r->note, sizeof r->note, "%s", out ? miss : "out of memory"); return r->status; }
    r->status = ux_invoke(c, u, js.p, out, 8000, r->note, sizeof r->note);
    if (r->status != UR_UNAVAILABLE) snprintf(r->sent, sizeof r->sent, "%s %.150s", u->tool, js.p);      /* exatamente o que saiu do processo */
    if (r->status == UR_OK) {
        char *tr = strstr(out, "\n[truncated:"); if (tr) { *tr = 0; snprintf(r->limits, sizeof r->limits, "the result was cut by size: rows may be missing"); }
        char *st = strstr(out, "[structured] ");
        if (!ux_json(r, c, u, disp, out) && !(st && ux_json(r, c, u, disp, st + 13))) for (char *sv = NULL, *l = strtok_r(out, "\n", &sv); l; l = strtok_r(NULL, "\n", &sv)) { l = ux_trim(l); if (*l && strcmp(l, "(no output)")) { McpB e = {0}; mcp_besc(&e, l); ux_row(r, c, u, disp, e.p); free(e.p); } }
        if (r->total > r->nnode) snprintf(r->limits, sizeof r->limits, "%d row(s) returned, the first %d are shown", r->total, r->nnode);
        if (!r->nnode) { r->status = UR_EMPTY; snprintf(r->notfound, sizeof r->notfound, "%s returned no row", disp); } }
    free(out); free(js.p); return r->status;
}
