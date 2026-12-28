/* ---------- uioe/card.c: os cartoes de conector externo (docs/uioe.md 3.8.5, fase U10) ----------
 * Um servidor MCP so entra na rota de antes do modelo com um CARTAO: um arquivo de texto que diz o que as ferramentas dele significam.
 *   ~/.katana/connectors/<nome>.conn (usuario) e <raiz do projeto>/.katana/connectors/<nome>.conn (projeto; so com a pasta .katana na raiz).
 * Aqui: ler, conferir (`katana uioe connector check`), casar o pedido com uma consulta nomeada, preencher os argumentos tipados e contar o uso.
 * Quem chama o servidor e conn_ext.c. Nada aqui inicia um servidor nem sai da maquina.
 * Decisoes do implementador:
 *   - `about:` numa consulta e `words:` no cartao dizem em que palavras do pedido eles valem (o documento nao tinha como ligar "faturamento" a
 *     `revenue_by_customer`); o nome da consulta e as colunas de `returns` tambem contam.
 *   - o tipo do argumento vem do nome dele: period, date, words, question, amount/number/limit; qualquer outro nome e um nome proprio do pedido.
 *   - `auto: all` vale o mesmo que `schema, named`: sem consulta nomeada nao ha como preencher argumentos de uma ferramenta qualquer.
 *   - cartao de PROJETO decide o que sai da maquina para um servidor do usuario, entao so vale depois de `katana uioe connector trust NOME` (caminho e
 *     conteudo, no mesmo arquivo de confianca do mcp.json); antes disso ele fica como `auto: none`.
 *   - consulta chamada `entities(column)`: a lista de valores das colunas de `entities:`, para reconhecer o nome citado no pedido. */
#define UX_MAXCARD 12
#define UX_MAXQ 12
enum { UXA_SCHEMA = 1, UXA_NAMED = 2 };
typedef struct { char name[48]; char arg[6][24]; int narg; char tool[64]; char args[600]; char col[14][32]; int ncol; char about[300]; } UxQuery;
typedef struct {
    char name[40], file[1300], server[48], id[56];
    UioeDomain domain; uint32_t answers; int sensitive, autob, sends, rate_min, rate_day, timeout_ms, cache_s;      /* sends: 0 none, 1 terms, 2 question */
    int wr; char reads[300];      /* wr: 1 = write: confirm; reads: ferramentas que o dono declara de leitura */
    char date[32], words[300]; char ent[4][64]; int nent;
    UxQuery q[UX_MAXQ]; int nq;
    char err[8][160]; int nerr; int project, untrusted;
    char (*val)[64]; int nval; double val_t;      /* valores das colunas de `entities:` (memoria da sessao) */
} UxCard;
static UxCard *g_ux; static int g_nux;

static void fl_fold(const char *s, char *o, size_t cap);      /* agent/flow.c: minusculas sem acento */
static char *ux_trim(char *s) { while (*s == ' ' || *s == '\t') s++; size_t l = strlen(s); while (l && (s[l - 1] == ' ' || s[l - 1] == '\t' || s[l - 1] == '\r' || s[l - 1] == '\n')) s[--l] = 0; return s; }
static void ux_err(UxCard *c, const char *fmt, ...) { if (c->nerr >= 8) return; va_list ap; va_start(ap, fmt); vsnprintf(c->err[c->nerr++], sizeof c->err[0], fmt, ap); va_end(ap); }
static int ux_has(const char *list, const char *w) {      /* w e um item da lista separada por virgula ou espaco? */
    const size_t l = strlen(w);
    for (const char *p = list; (p = strcasestr(p, w)) != NULL; p++) if ((p == list || p[-1] == ' ' || p[-1] == ',') && (!p[l] || p[l] == ' ' || p[l] == ',')) return 1;
    return 0;
}
static int ux_secs(const char *v) { const int n = atoi(v); while (isdigit((unsigned char)*v) || *v == ' ') v++; return !strncmp(v, "min", 3) || (*v == 'm' && !v[1]) ? n * 60 : *v == 'h' ? n * 3600 : *v == 'd' ? n * 86400 : n; }
static int ux_split(const char *v, char *out, size_t rows, size_t w) {      /* "a, b, c" -> linhas de largura w */
    int n = 0;
    while (*v && (size_t)n < rows) { while (*v == ' ' || *v == ',') v++; const size_t l = strcspn(v, ","); if (!l) break; char t[200]; snprintf(t, sizeof t, "%.*s", (int)(l < 199 ? l : 199), v); snprintf(out + (size_t)n * w, w, "%s", ux_trim(t)); if (out[(size_t)n * w]) n++; v += l; }
    return n;
}
static int ux_argtype(const char *a) {      /* 1 periodo, 2 data, 3 palavras, 4 pergunta, 5 numero, 0 nome proprio */
    return !strcmp(a, "period") ? 1 : !strcmp(a, "date") ? 2 : !strcmp(a, "words") ? 3 : !strcmp(a, "question") ? 4 : !strcmp(a, "amount") || !strcmp(a, "number") || !strcmp(a, "limit") ? 5 : 0;
}
static int ux_is_fixed(const UxQuery *q) { return !strcmp(q->name, "schema") || !strcmp(q->name, "entities"); }
static void ux_check(UxCard *c) {
    if (!c->server[0]) ux_err(c, "missing \"server:\" (the name of the MCP server)");
    if ((int)c->domain < 0) { ux_err(c, "missing or unknown \"domain:\" (data, legal, finance, research, files, mail or calendar)"); c->domain = UD_DATA; }
    if (!c->nq) ux_err(c, "no \"query name(args):\"; without one only the tool of the server can be suggested");
    for (int i = 0; i < c->nq; i++) { const UxQuery *q = &c->q[i];
        if (!q->tool[0]) ux_err(c, "query %s: missing \"tool:\"", q->name);
        if (q->args[0] && (q->args[0] != '{' || !mcp_skip(q->args))) ux_err(c, "query %s: \"args:\" is not a closed {...} object", q->name);
        for (const char *p = q->args; (p = strchr(p, '$')) != NULL; p++) { char v[24]; size_t l = 0; while (l < 23 && (isalnum((unsigned char)p[1 + l]) || p[1 + l] == '_')) { v[l] = p[1 + l]; l++; } v[l] = 0;
            int ok = 0; for (int j = 0; j < q->narg; j++) if (!strcmp(q->arg[j], v)) ok = 1;
            if (!ok) ux_err(c, "query %s: $%s is not one of its arguments", q->name, v); }
        for (int j = 0; j < q->narg; j++) if (ux_argtype(q->arg[j]) == 4 && c->sends != 2) ux_err(c, "query %s takes the question, but \"sends:\" is not question: it will never be called", q->name); }
}
static int ux_load_file(UxCard *c, const char *path, int project) {
    memset(c, 0, sizeof *c); size_t len = 0; char *t = mcp_slurp(path, &len); if (!t) return 0;
    snprintf(c->file, sizeof c->file, "%.1299s", path); const char *b = strrchr(path, '/'); snprintf(c->name, sizeof c->name, "%.39s", b ? b + 1 : path); char *dot = strrchr(c->name, '.'); if (dot) *dot = 0;
    c->domain = (UioeDomain)-1; c->sends = 1; c->rate_min = 30; c->rate_day = 500; c->timeout_ms = 5000; c->project = project;
    UxQuery *q = NULL;
    for (char *l = t, *nx; l && *l; l = nx) {
        nx = strchr(l, '\n'); if (nx) *nx++ = 0;
        for (char *h = l; (h = strchr(h, '#')) != NULL; h++) if (h == l || h[-1] == ' ' || h[-1] == '\t') { *h = 0; break; }
        const int ind = *l == ' ' || *l == '\t'; char *s = ux_trim(l); if (!*s) continue;
        if (!ind && !strncmp(s, "query ", 6)) {
            if (c->nq >= UX_MAXQ) { ux_err(c, "more than %d queries: the rest is ignored", UX_MAXQ); q = NULL; continue; }
            q = &c->q[c->nq++]; char *o = strchr(s, '('), *e = o ? strchr(o, ')') : NULL;
            if (!e) { ux_err(c, "query line without (args): %.60s", s); snprintf(q->name, sizeof q->name, "%.47s", s + 6); continue; }
            *o = *e = 0; snprintf(q->name, sizeof q->name, "%.47s", ux_trim(s + 6)); q->narg = ux_split(o + 1, q->arg[0], 6, sizeof q->arg[0]); continue; }
        char *co = strchr(s, ':'); if (!co) { ux_err(c, "line without \"key:\": %.60s", s); continue; }
        *co = 0; char *k = ux_trim(s), *v = ux_trim(co + 1);
        if (ind) {
            if (!q) { ux_err(c, "indented \"%s:\" outside a query", k); continue; }
            if (!strcmp(k, "tool")) { char *a = strstr(v, "args:"); if (a) { *a = 0; snprintf(q->args, sizeof q->args, "%s", ux_trim(a + 5)); } snprintf(q->tool, sizeof q->tool, "%.63s", ux_trim(v)); }
            else if (!strcmp(k, "args")) snprintf(q->args, sizeof q->args, "%s", v);
            else if (!strcmp(k, "about")) snprintf(q->about, sizeof q->about, "%s", v);
            else if (!strcmp(k, "returns")) { char *o = strchr(v, '('), *e = o ? strrchr(o, ')') : NULL; if (e) { *e = 0; q->ncol = ux_split(o + 1, q->col[0], 14, sizeof q->col[0]); } }
            else ux_err(c, "query %s: unknown field \"%.30s\"", q->name, k);
            continue; }
        q = NULL;
        if (!strcmp(k, "server")) snprintf(c->server, sizeof c->server, "%.47s", v);
        else if (!strcmp(k, "domain")) { for (int i = 0; i <= UD_CALENDAR; i++) if (i != UD_CODE && !strcmp(v, g_uioe_domname[i])) c->domain = (UioeDomain)i; }
        else if (!strcmp(k, "answers")) { c->answers = (ux_has(v, "fact") ? UQ_FACT_OF_RECORD : 0) | (ux_has(v, "aggregate") ? UQ_AGGREGATE : 0) | (ux_has(v, "schema") ? UQ_SCHEMA : 0) | (ux_has(v, "clause") ? UQ_CLAUSE : 0) | (ux_has(v, "quote") ? UQ_QUOTE : 0) | (ux_has(v, "document") ? UQ_DOC : 0); if (!c->answers) ux_err(c, "\"answers:\" has no known capability (fact, aggregate, schema, clause, quote)"); }
        else if (!strcmp(k, "sensitive")) c->sensitive = !strcmp(v, "yes");
        else if (!strcmp(k, "auto")) { c->autob = ux_has(v, "all") ? UXA_SCHEMA | UXA_NAMED : (ux_has(v, "schema") ? UXA_SCHEMA : 0) | (ux_has(v, "named") ? UXA_NAMED : 0); if (!c->autob && !ux_has(v, "none")) ux_err(c, "\"auto:\" is none, schema, named or all"); }
        else if (!strcmp(k, "sends")) { if (!strcmp(v, "none")) c->sends = 0; else if (!strcmp(v, "question")) c->sends = 2; else if (strcmp(v, "terms")) { ux_err(c, "\"sends:\" is none, terms or question"); c->sends = 0; } }
        else if (!strcmp(k, "rate")) { const char *m = strstr(v, "/min"), *d = strstr(v, "/day"); if (!m && !d) ux_err(c, "\"rate:\" is like 30/min, 500/day"); if (m) { while (m > v && isdigit((unsigned char)m[-1])) m--; c->rate_min = atoi(m); } if (d) { while (d > v && isdigit((unsigned char)d[-1])) d--; c->rate_day = atoi(d); } }
        else if (!strcmp(k, "timeout")) { const int n = ux_secs(v); c->timeout_ms = (n < 1 ? 1 : n > 60 ? 60 : n) * 1000; }
        else if (!strcmp(k, "cache")) c->cache_s = ux_secs(v);
        else if (!strcmp(k, "date")) snprintf(c->date, sizeof c->date, "%.31s", v);
        else if (!strcmp(k, "write")) { c->wr = !strcmp(v, "confirm"); if (!c->wr && strcmp(v, "none")) ux_err(c, "\"write:\" is none or confirm"); }
        else if (!strcmp(k, "reads")) snprintf(c->reads, sizeof c->reads, "%s", v);
        else if (!strcmp(k, "words")) snprintf(c->words, sizeof c->words, "%s", v);
        else if (!strcmp(k, "entities")) c->nent = ux_split(v, c->ent[0], 4, sizeof c->ent[0]);
        else ux_err(c, "unknown field \"%.40s\"", k);
    }
    free(t); snprintf(c->id, sizeof c->id, "mcp:%s", c->server); ux_check(c);
    return 1;
}
static int ux_hash(const char *path, char *hex) { size_t n = 0; char *t = mcp_slurp(path, &n); if (!t) return 0; sha_hex(t, n, hex); free(t); return 1; }
static void ux_load_dir(const char *dir, int project) {
#ifndef _WIN32
    struct dirent **v = NULL; const int n = scandir(dir, &v, NULL, alphasort);
    for (int i = 0; i < n; i++) {
        const size_t l = strlen(v[i]->d_name);
        if (l > 5 && !strcmp(v[i]->d_name + l - 5, ".conn") && g_nux < UX_MAXCARD) {
            char p[1500]; snprintf(p, sizeof p, "%.1200s/%.255s", dir, v[i]->d_name); UxCard *c = &g_ux[g_nux];
            if (ux_load_file(c, p, project)) {
                int dup = 0; for (int j = 0; j < g_nux; j++) if (c->server[0] && !strcmp(g_ux[j].server, c->server)) dup = 1;      /* o do usuario vale mais que o do projeto */
                if (dup) { ux_err(c, "another card already describes server %s: this one is not used", c->server); c->autob = 0; c->id[0] = 0; }
                if (project) { char hex[72]; if (!ux_hash(p, hex) || !mcp_trusted(p, hex)) { c->untrusted = 1; c->autob = 0; } }
                g_nux++; } }
        free(v[i]); }
    free(v);
#else
    (void)dir; (void)project;
#endif
}
static void ux_load(const char *root) {
    if (!g_ux) g_ux = (UxCard *)calloc(UX_MAXCARD, sizeof *g_ux);
    if (!g_ux) return;
    for (int i = 0; i < g_nux; i++) free(g_ux[i].val);
    g_nux = 0; char h[1024], d[1300]; agent_home(h, sizeof h); snprintf(d, sizeof d, "%s/.katana/connectors", h); ux_load_dir(d, 0);
    if (root && *root && strcmp(root, h)) { snprintf(d, sizeof d, "%.1200s/.katana/connectors", root); ux_load_dir(d, 1); }
}
static UxCard *ux_by_id(const char *id) { for (int i = 0; i < g_nux; i++) if (g_ux[i].id[0] && !strcmp(g_ux[i].id, id)) return &g_ux[i]; return NULL; }
static UxQuery *ux_query(UxCard *c, const char *name) { for (int i = 0; i < c->nq; i++) if (!strcmp(c->q[i].name, name)) return &c->q[i]; return NULL; }

/* ---- contadores: ~/.katana/connectors/<nome>.count ("day AAAA-MM-DD N" e "min MINUTO N"); valem entre processos ---- */
static void ux_count(const UxCard *c, int take, int *nmin, int *nday) {
    char h[1024], p[1200], day[16], ld[16] = ""; agent_home(h, sizeof h); snprintf(p, sizeof p, "%s/.katana/connectors/%s.count", h, c->name);
    const time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm); strftime(day, sizeof day, "%Y-%m-%d", &tm); const long mn = (long)(now / 60); long lm = 0; int nd = 0, nm = 0;
    FILE *f = fopen(p, "rb"); if (f) { if (fscanf(f, "day %15s %d min %ld %d", ld, &nd, &lm, &nm) != 4) nd = nm = 0; fclose(f); }
    if (strcmp(ld, day)) nd = 0;
    if (lm != mn) nm = 0;
    if (take) { nd++; nm++; uioe_mkdir_parent(p); const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0600); if (fd >= 0) { char b[80]; const int n = snprintf(b, sizeof b, "day %s %d\nmin %ld %d\n", day, nd, mn, nm); if (write(fd, b, (size_t)n) != n) nd = nd; close(fd); } }
    *nmin = nm; *nday = nd;
}
static int uioe_av_ext(const UioeConnector *s, const char *root, char *why, size_t cap) {
    (void)root; const UxCard *c = ux_by_id(s->id); if (!c) { snprintf(why, cap, "no connector card"); return 0; }
    int nm, nd; ux_count(c, 0, &nm, &nd); char rt[90]; snprintf(rt, sizeof rt, "rate %d/%d this minute, %d/%d today", nm, c->rate_min, nd, c->rate_day);
    if (c->untrusted) { snprintf(why, cap, "project card not trusted yet (katana uioe connector trust %s); %s", c->name, rt); return 0; }
    if (!c->autob) { snprintf(why, cap, "card %s allows no call before the model (auto: none); %s", c->name, rt); return 0; }
    snprintf(why, cap, "card %s, auto %s%s%s; %s", c->name, c->autob & UXA_SCHEMA ? "schema" : "", c->autob == 3 ? ", " : "", c->autob & UXA_NAMED ? "named" : "", rt); return 1;
}
static void ux_register(UioeSession *s) {      /* um conector por cartao, no lugar da linha generica `mcp:<server>` */
    char cwd[4200]; if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
    ux_load(cwd); int first = 1;
    for (int i = 0; i < g_nux; i++) { UxCard *c = &g_ux[i]; if (!c->id[0] || !c->server[0]) continue;
        const UioeConnector k = {c->id, c->answers ? c->answers : UQ_FACT_OF_RECORD, UC_PROCESS, c->domain == UD_LEGAL ? 80 : c->domain == UD_FINANCE ? 70 : 90, -1, UCF_READONLY | UCF_UNTRUSTED | UCF_LEAVES_MACHINE, c->timeout_ms, "1", g_uioe_domname[c->domain], uioe_av_ext, NULL};
        if (first) { first = 0; for (int j = 0; j < s->nreg; j++) if (!strcmp(s->reg[j].id, "mcp:<server>")) { s->reg[j] = k; goto next; } }
        uioe_register(s, &k);
next:;  }
}

/* ---- o pedido e uma pergunta para um cartao? ---- */
static const char *const g_ux_cue_data[] = {"faturamento", "receita", "vendas", "pedidos", "clientes", "cliente", "estoque", "fornecedor", "banco de dados", "sql", "revenue", "sales", "orders", "customers", "customer", "inventory", "supplier", "database", NULL};
static const char *const g_ux_cue_legal[] = {"lei", "leis", "artigo", "clausula", "clausulas", "contrato", "contratos", "jurisprudencia", "decreto", "sumula", "norma", "law", "statute", "clause", "contract", "regulation", "ruling", NULL};
static const char *const g_ux_cue_finance[] = {"cotacao", "cotacoes", "cambio", "dolar", "euro", "acoes", "ticker", "bolsa", "selic", "juros", "dividendo", "dividendos", "quote", "stock", "share price", "exchange rate", "interest rate", NULL};
static const char *const g_ux_cue_mail[] = {"email", "emails", "e mail", "e mails", "caixa de entrada", "inbox", "remetente", "mail", "mails", "gmail", "nao lidos", "unread", NULL};
static const char *const g_ux_cue_calendar[] = {"agenda", "calendario", "compromisso", "compromissos", "reuniao", "reunioes", "calendar", "meeting", "meetings", "appointment", "appointments", NULL};
static int ux_wmatch(const char *w, const char *t) {      /* igual, ou o mesmo radical a partir de 5 letras ("cliente", "clientes") */
    size_t i = 0; while (w[i] && w[i] == t[i]) i++;
    return (!w[i] && !t[i]) || (i >= 5 && strlen(w) - i <= 2 && strlen(t) - i <= 2);
}
static int ux_words_in(const UioeWords *W, const char *list) {      /* quantas palavras do pedido estao na lista (separada por virgula, espaco ou _) */
    int n = 0; char f[700]; fl_fold(list, f, sizeof f);
    for (char *sv = NULL, *t = strtok_r(f, " ,_", &sv); t; t = strtok_r(NULL, " ,_", &sv)) if (strlen(t) >= 3 && strcmp(t, "by") && strcmp(t, "the")) for (int i = 0; i < W->n; i++) if (ux_wmatch(W->w[i], t)) { n++; break; }
    return n;
}
/* escolhe ate 2 cartoes e, em cada um, a consulta que melhor casa (-1 = nenhuma: so o esquema ou o nome da ferramenta). Devolve quantos cartoes */
static int ux_match(const UioeWords *W, short out[2][2], UioeDomain *dom, char *why, size_t wcap) {
    int n = 0, best[2] = {0, 0};
    for (int i = 0; i < g_nux; i++) {
        UxCard *c = &g_ux[i]; if (!c->id[0]) continue;
        int bq = -1, bs = 0;
        for (int j = 0; j < c->nq; j++) { const UxQuery *q = &c->q[j]; if (ux_is_fixed(q) || !q->tool[0]) continue;
            const int s = 3 * ux_words_in(W, q->about) + 3 * ux_words_in(W, q->name); int cs = 0; for (int k = 0; k < q->ncol; k++) cs += ux_words_in(W, q->col[k]) > 0;
            if (s && s + cs > bs) { bs = s + cs; bq = j; } }
        const char *const *cue = c->domain == UD_DATA ? g_ux_cue_data : c->domain == UD_LEGAL ? g_ux_cue_legal : c->domain == UD_FINANCE ? g_ux_cue_finance : c->domain == UD_MAIL ? g_ux_cue_mail : c->domain == UD_CALENDAR ? g_ux_cue_calendar : NULL;
        int dc = 0; for (int k = 0; cue && cue[k]; k++) if (uw_find(W, 0, W->n, cue[k], NULL) >= 0) dc++;
        dc += ux_words_in(W, c->words);
        const int sc = bq >= 0 ? 10 + bs : dc >= 2 ? dc : 0; if (!sc) continue;
        const int at = n < 1 || sc > best[0] ? 0 : 1;
        if (at == 0 && n >= 1) { out[1][0] = out[0][0]; out[1][1] = out[0][1]; best[1] = best[0]; }
        if (at == 1 && n == 2 && sc <= best[1]) continue;
        out[at][0] = (short)i; out[at][1] = (short)bq; best[at] = sc; if (n < 2) n++;
    }
    if (n == 2 && (g_ux[out[0][0]].domain != g_ux[out[1][0]].domain || (out[0][1] >= 0 && out[1][1] < 0))) n = 1;      /* a segunda fonte so entra quando responde a mesma coisa */
    if (n) { const UxCard *c = &g_ux[out[0][0]]; *dom = c->domain; if (out[0][1] >= 0) snprintf(why, wcap, "connector card %s: query %s", c->name, c->q[out[0][1]].name); else snprintf(why, wcap, "connector card %s: words of its domain (%s)", c->name, g_uioe_domname[c->domain]); }
    return n;
}

/* ---- argumentos tipados ---- */
static void ux_perlabel(const UioeAsk *a, char *o, size_t cap) {      /* 2026-Q3, 2026-10, 2026, ou as duas datas */
    int y0, m0, d0, y1, m1, d1; o[0] = 0;
    if (sscanf(a->per0, "%d-%d-%d", &y0, &m0, &d0) != 3 || sscanf(a->per1, "%d-%d-%d", &y1, &m1, &d1) != 3) return;
    const int whole = y0 == y1 && d0 == 1 && d1 >= 28;
    if (whole && m0 == 1 && m1 == 12) snprintf(o, cap, "%d", y0);
    else if (whole && m0 == m1) snprintf(o, cap, "%d-%02d", y0, m0);
    else if (whole && m1 == m0 + 2 && m0 % 3 == 1) snprintf(o, cap, "%d-Q%d", y0, (m0 + 2) / 3);
    else if (!strcmp(a->per0, a->per1)) snprintf(o, cap, "%s", a->per0);
    else snprintf(o, cap, "%s..%s", a->per0, a->per1);
}
/* o nome proprio do pedido: um valor da lista do servidor, um texto entre aspas, ou uma ou mais palavras com maiuscula que nao abrem a frase */
static int ux_name(const UxCard *c, const UioeAsk *a, int nth, char *o, size_t cap) {
    o[0] = 0; char ft[2100]; fl_fold(a->text, ft, sizeof ft); int k = 0;
    for (int i = 0; i < c->nval; i++) { char fv[70]; fl_fold(c->val[i], fv, sizeof fv); const size_t l = strlen(fv); if (l < 2) continue;
        for (const char *p = ft; (p = strstr(p, fv)) != NULL; p++) if ((p == ft || !isalnum((unsigned char)p[-1])) && !isalnum((unsigned char)p[l])) { if (k++ == nth) { snprintf(o, cap, "%s", c->val[i]); return 1; } break; } }
    if (k) return 0;
    for (int i = 0; i < a->nent; i++) if (a->ent[i].kind == UK_LITERAL && k++ == nth) { snprintf(o, cap, "%s", a->ent[i].text); return 1; }
    int start = 1; size_t n = 0;
    for (const char *p = a->text;; ) {
        while (*p == ' ') p++;
        const size_t l = strcspn(p, " \n\t"); if (!l && !*p) break;
        size_t wl = l; while (wl && strchr(".,;:!?)\"'", p[wl - 1])) wl--;
        char w[64], fw[70]; snprintf(w, sizeof w, "%.*s", (int)(wl < 63 ? wl : 63), p); fl_fold(w, fw, sizeof fw);
        const int cap1 = (isupper((unsigned char)w[0]) || ((unsigned char)w[0] == 0xC3 && (unsigned char)w[1] < 0xA0)) && !start && wl >= 2 && !ui_month(fw);
        if (cap1) { n += (size_t)snprintf(o + n, n < cap ? cap - n : 0, "%s%s", n ? " " : "", w); if (n >= cap) n = cap - 1; }
        const int end = wl < l;
        if (n && (!cap1 || end || !p[l])) { if (k++ == nth) return 1; n = 0; o[0] = 0; }
        start = end && strchr(".!?:", p[wl]) != NULL; p += l; if (*p == '\n') start = 1; while (*p == '\n' || *p == '\t') p++;
    }
    if (n && k == nth) return 1;
    o[0] = 0; return 0;
}
/* preenche a consulta: js = o objeto de argumentos; disp = "consulta(Acme, 2026-Q3)". 0 = falta algo, em miss */
static int ux_fill(const UxCard *c, const UxQuery *q, const UioeAsk *a, const char *column, McpB *js, char *disp, size_t dcap, char *miss, size_t mcap) {
    char val[6][420], per[40]; int nname = 0; size_t d = (size_t)snprintf(disp, dcap, "%s(", q->name); ux_perlabel(a, per, sizeof per); miss[0] = 0;
    for (int i = 0; i < q->narg; i++) { val[i][0] = 0; const int ty = ux_argtype(q->arg[i]);
        if (c->sends == 0 && !column) { if (ty == 3) continue; snprintf(miss, mcap, "the card sends nothing of the request (sends: none) and the query needs %s", q->arg[i]); return 0; }
        if (column) snprintf(val[i], sizeof val[0], "%s", column);
        else if (ty == 1) snprintf(val[i], sizeof val[0], "%s", per);
        else if (ty == 2) snprintf(val[i], sizeof val[0], "%s", a->per0);
        else if (ty == 3) { size_t o = 0; for (int j = 0; j < a->nterms && o + 60 < sizeof val[0]; j++) o += (size_t)snprintf(val[i] + o, sizeof val[0] - o, "%s%s", o ? " " : "", a->terms[j]); }
        else if (ty == 4) { if (c->sends == 2) snprintf(val[i], sizeof val[0], "%.419s", a->text); }
        else if (ty == 5) { for (int j = 0; j < a->nent && !val[i][0]; j++) if (a->ent[j].kind == UK_AMOUNT) { size_t o = 0; for (const char *p = a->ent[j].text; *p && o < 30; p++) if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) val[i][o++] = *p; val[i][o] = 0; } if (!val[i][0] && !strcmp(q->arg[i], "limit")) snprintf(val[i], sizeof val[0], "10"); }
        else ux_name(c, a, nname++, val[i], sizeof val[0]);
        if (!val[i][0]) { snprintf(miss, mcap, "the request gives no %s", q->arg[i]); return 0; }
        if (d < dcap) d += (size_t)snprintf(disp + d, dcap - d, "%s%.60s", i ? ", " : "", ty == 4 ? "the question" : val[i]); }
    if (d < dcap) snprintf(disp + d, dcap - d, ")");
    mcp_bput(js, "", 0); const char *p = q->args[0] ? q->args : "{}";
    while (*p) {
        if (*p == '"') { const char *e = mcp_skip(p); if (!e) return 0; mcp_bput(js, p, (size_t)(e - p)); p = e; continue; }
        if (*p != '$') { mcp_bput(js, p++, 1); continue; }
        char v[24]; size_t l = 0; for (p++; l < 23 && (isalnum((unsigned char)*p) || *p == '_'); p++) v[l++] = *p; v[l] = 0;
        int ix = -1; for (int i = 0; i < q->narg; i++) if (!strcmp(q->arg[i], v)) ix = i;
        const int ty = ix >= 0 ? ux_argtype(v) : 0;
        if (ty == 1 && !strncmp(p, ".start", 6)) { mcp_besc(js, a->per0); p += 6; }
        else if (ty == 1 && !strncmp(p, ".end", 4)) { mcp_besc(js, a->per1); p += 4; }
        else if (ty == 1) { mcp_bputs(js, "{\"start\":"); mcp_besc(js, a->per0); mcp_bputs(js, ",\"end\":"); mcp_besc(js, a->per1); mcp_bputs(js, "}"); }
        else if (ty == 5) mcp_bputs(js, val[ix]);
        else if (ix >= 0) mcp_besc(js, val[ix]); else mcp_bputs(js, "null");
    }
    return 1;
}
/* o nome da ferramenta como o modelo a ve */
static void ux_toolname(const UxCard *c, int qi, char *o, size_t cap) {
    const char *t = qi >= 0 && qi < c->nq ? c->q[qi].tool : ""; for (int i = 0; i < c->nq && !*t; i++) if (!ux_is_fixed(&c->q[i])) t = c->q[i].tool;
    if (!*t && c->nq) t = c->q[0].tool;
    const char *pre = "mcp__"; for (int i = 0; i < g_nmcp; i++) if (!strcmp(g_mcp[i].name, c->server)) pre = g_mcp[i].prefix;
    if (*t) snprintf(o, cap, "%s%s__%s", pre, c->server, t); else snprintf(o, cap, "a tool of the MCP server %s", c->server);
}
/* ---- e-mail e calendario de fora (docs/organizer.md) ----
 * Um servidor com cartao de dominio mail ou calendar e somente leitura: uma ferramenta que nao e de leitura so roda com `write: confirm` no cartao do
 * usuario e uma confirmacao a cada chamada. Sem cartao, um servidor que parece de e-mail ou calendario tem a mesma regra, sem como escrever. */
static int ux_word_in(const char *s, const char *const *w) {      /* alguma palavra da lista, inteira, em "send_email", "sendEmail" ou "create-event" */
    char b[300]; size_t n = 0; for (const char *p = s; *p && n + 3 < sizeof b; p++) { if (isupper((unsigned char)*p) && p > s && islower((unsigned char)p[-1])) b[n++] = ' '; b[n++] = isalnum((unsigned char)*p) ? (char)tolower((unsigned char)*p) : ' '; }
    b[n] = 0; for (char *sv = NULL, *t = strtok_r(b, " ", &sv); t; t = strtok_r(NULL, " ", &sv)) for (int i = 0; w[i]; i++) if (!strcmp(t, w[i])) return 1;
    return 0;
}
static const UxCard *ux_personal(const McpSrv *s) { for (int i = 0; i < g_nux; i++) if (g_ux[i].id[0] && !strcmp(g_ux[i].server, s->name) && (g_ux[i].domain == UD_MAIL || g_ux[i].domain == UD_CALENDAR)) return &g_ux[i]; return NULL; }
/* 0 = segue; 1 = perguntar ao usuario; -1 = recusar, motivo em why */
static int ux_gate(const McpSrv *s, int tj, char *why, size_t cap) {
    static const char *const W[] = {"mail", "mails", "email", "emails", "gmail", "imap", "smtp", "outlook", "calendar", "calendars", "caldav", "gcal", "inbox", "mailbox", NULL};
    if (!g_ux) { char cwd[4200]; if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0; ux_load(cwd); }      /* so na primeira vez: recarregar no meio de uma chamada invalidaria os cartoes em uso */
    const char *tn = s->tools[tj].name; const UxCard *c = ux_personal(s);
    if (!c && !ux_word_in(s->name, W) && !ux_word_in(tn, W)) return 0;
    if (mcpx_readonly_trusted(s, tj)) return 0;
    if (c && !c->project && s->tools[tj].destr != 1 && ux_has(c->reads, tn)) return 0;
    if (c && !c->project && c->wr) return 1;
    if (c) snprintf(why, cap, "the connector card %s is read-only (write: none) and %s is not declared read-only. Nothing was sent or changed. Give the user the text to send themselves; only the user can allow it, with `write: confirm` in %s", c->name, tn, c->file);
    else snprintf(why, cap, "%s belongs to a mail or calendar server (%s) without a connector card, so only tools declared read-only run. Nothing was sent or changed. The user can write a card for it (docs/organizer.md)", tn, s->name);
    return -1;
}
/* o resumo do dia diz o que ficou de fora: os servidores de e-mail e calendario, que o modelo consulta a parte */
static void ux_org_note(Buf *b) {
    if (!g_ux) { char cwd[4200]; if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0; ux_load(cwd); }
    for (int i = 0; i < g_nux; i++) if (g_ux[i].id[0] && !g_ux[i].untrusted && (g_ux[i].domain == UD_MAIL || g_ux[i].domain == UD_CALENDAR)) { char l[300]; snprintf(l, sizeof l, "Not included: the user's external %s, on the MCP server %s (read it with its own tools).\n", g_ux[i].domain == UD_MAIL ? "mail" : "calendar", g_ux[i].server); buf_str(b, l); }
}
