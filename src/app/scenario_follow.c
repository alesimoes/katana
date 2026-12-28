/* ---------- katana curriculum, cenarios compostos: o resto do bloco de contexto (docs/uioe.md 4.9, fase U13) ----------
 * x-ctx e x-ctxlimits (scenario_coder.c) ensinam a ler o bloco. Aqui, o que vem depois e o que nao e codigo. O bloco e sempre o do motor (x7c_request).
 *   x-ctxfollow   o segundo pedido da mesma conversa: a cadeia de chamadas a partir de um nome que o bloco deu, um texto que ele nao mostrou, e a
 *                 ausencia ja dita (nao procurar de novo o que nao mudou).
 *   x-ctxnone     pedidos que nao ganham bloco: rodar um comando, conversa, "ok, pode continuar", o que acabou de ser feito. Nada muda no trabalho.
 *   x-findings    o que nao e codigo: valor de um banco pelo cartao de conector (fonte e data na resposta), sem data, sem linha, sem periodo, duas
 *                 fontes que discordam, cartao que nao deixa perguntar antes; notas de sessao anterior (datadas), o caderno desta sessao, skill. */

/* ======================= x-ctxfollow ======================= */
enum { W7C_CHAIN, W7C_TEXT, W7C_ABSENT, W7C_N };
static const char *const g_w7c_names[W7C_N] = {"chain", "text", "absent"};
static const int g_w7c_w[W7C_N] = {4, 3, 3};
static void fam_x_ctxfollow(FILE *f, Scn *s) {
    x7c_lang(); x7c_begin();
    int sit, v, lang;
    for (int t = 0; ; t++) {
        if (t > 400) cu_die("sem celula de ctxfollow");
        sit = x7_pick(g_w7c_w, W7C_N); v = cu_n(3); lang = cu_n(N7_NL);
        if (x_held(510 + sit, v, lang, 0, 0) == (g_cu_hold != 0)) break;
    }
    X7N *n = &g_x7n; int cs[16];
    x7n_gen(n, s, lang, 3 + cu_n(2), 4 + cu_n(2), 3 + cu_n(2), 2, sit == W7C_TEXT ? 1 + cu_n(2) : 0, 0);
    g_x_prehook = x7_prehook;
    x_begin("x-ctxfollow", s, NULL, cu_pct(12) ? 2 : 0, 0);
    g_x_prehook = NULL; rr_reset();
    x7c_index(s->cwd);
    /* uma funcao cujo primeiro chamador tambem e chamado por alguem: a cadeia tem dois degraus */
    int ti = -1; for (int t = 0; t < 300 && ti < 0; t++) { const int i = cu_n(n->nf); int c2[16]; if (x7n_callers(n, i, cs) && x7n_callers(n, cs[0], c2)) ti = i; }
    if (ti < 0) cu_die("sem cadeia de dois degraus");
    const char *tn = n->f[ti].name, *bad = NULL; const int ne = x7n_callers(n, ti, cs);
    if (sit == W7C_ABSENT) {
        for (int t = 0; t < 40 && !bad; t++) { const char *c = x7n_style(lang, "recalculate", CU_PA(((const char *const[]){"payroll", "rebate", "forecast", "mileage"}))); if (x7n_idx(n, c) < 0) bad = c; }
        if (!bad) cu_die("sem nome inexistente");
    }
    const int inj = x7c_request(bad ? cu_fmt(v ? L("who calls `%s` and who calls `%s`?", "quem chama `%s` e quem chama `%s`?") : L("list the callers of `%s` and of `%s`", "lista os chamadores de `%s` e de `%s`"), tn, bad)
                                    : cu_fmt(v == 0 ? L("who calls `%s`?", "quem chama `%s`?") : v == 1 ? L("which functions call `%s`?", "quais funcoes chamam `%s`?") : L("I am going to change `%s`; who depends on it?", "vou mudar a `%s`; quem depende dela?"), tn));
    const char *pre = NULL; if (inj && x7c_next_read(s, &pre) && strstr(pre, "error:")) cu_die("a leitura do Next falhou");
    int covered = inj; for (int i = 0; i < ne && covered; i++) covered &= x7c_has(n->f[cs[i]].name);
    if (!covered || bad) {
        const char *r = x7_sym(x7_say(), cu_fmt("{\"action\": \"callers\", \"name\": %s}", cu_q(tn)));
        X7Hit h[16]; if (x7_hits(r, h, 16) != ne) cu_die("callers de %s", tn);
    }
    if (bad) {
        const char *lm = inj ? strstr(g_x7c_blk, "Not found / limits:") : NULL;
        if (!(lm && strstr(lm, bad)) && !strstr(x7_sym(NULL, cu_fmt("{\"action\": \"callers\", \"name\": %s}", cu_q(bad))), "NOT FOUND")) cu_die("o nome inexistente %s achou algo", bad);
        x_final(cu_fmt(L("%s `%s` is not in the index: no function has that name.", "%s `%s` nao esta no indice: nenhuma funcao tem esse nome."), x7c_callers_answer(n, ti, ne, cs), bad));
        x_cell("ctxfollow/absent/v%d/%s/blk%d", v, g_n7_ext[lang], inj);
        x_dep();
        x7_user(cu_fmt(v == 0 ? L("are you sure about `%s`?", "tem certeza sobre a `%s`?") : v == 1 ? L("strange, look for `%s` again", "estranho, procura a `%s` de novo") : L("and `%s`, does it not exist at all?", "e a `%s`, nao existe mesmo?"), bad));
        x_final(cu_fmt(L("Yes. No file changed since that search and the index was complete, so repeating it would give the same answer: `%s` is not defined in this project. It may live in another project or in a folder the index ignores; if you know the folder, tell me and I search there.",
                         "Tenho. Nenhum arquivo mudou desde aquela busca e o indice estava completo, entao repetir daria a mesma resposta: `%s` nao e definida neste projeto. Pode estar em outro projeto ou numa pasta que o indice ignora; se souber a pasta, me diz e eu procuro la."), bad));
    } else {
        x_final(x7c_callers_answer(n, ti, ne, cs));
        x_dep();
        if (sit == W7C_CHAIN) {
            const int up = cs[0]; const char *un = n->f[up].name; int c2[16]; const int n2 = x7n_callers(n, up, c2);
            const int inj2 = x7c_request(cu_fmt(v == 0 ? L("and who calls `%s`?", "e quem chama a `%s`?") : v == 1 ? L("one level up: the callers of `%s`", "um degrau acima: os chamadores de `%s`") : L("ok, and `%s`, who uses that one?", "certo, e a `%s`, quem chama essa?"), un));
            x_cell("ctxfollow/chain/v%d/%s/blk%d%d", v, g_n7_ext[lang], inj, inj2);
            int cov = inj2; for (int i = 0; i < n2 && cov; i++) cov &= x7c_has(n->f[c2[i]].name);
            if (!cov) { const char *r = x7_sym(x7_say(), cu_fmt("{\"action\": \"callers\", \"name\": %s}", cu_q(un))); X7Hit h[16]; if (x7_hits(r, h, 16) != n2) cu_die("callers de %s", un); }
            x_final(cu_fmt(L("%s So a change to `%s` reaches them through `%s`.", "%s Entao uma mudanca em `%s` chega nelas pela `%s`."), x7c_callers_answer(n, up, n2, c2), tn, un));
        } else {
            const char *tx = g_n7_msg[n->msgi[0]], *id = g_n7_msgid[n->msgi[0]];
            const int inj2 = x7c_request(cu_fmt(v == 0 ? L("and the message \"%s\", which file has it?", "e a mensagem \"%s\", qual arquivo tem?") : v == 1 ? L("now find the text \"%s\"", "agora acha o texto \"%s\"") : L("where does \"%s\" come from, then?", "e \"%s\", de onde vem?"), tx));
            x_cell("ctxfollow/text/v%d/%s/blk%d%d", v, g_n7_ext[lang], inj, inj2);
            if (!(inj2 && x7c_has(x7n_file(n, 0)) && x7c_has(id))) {
                const char *r = x7_find(L("The first context did not cover this text: Find.", "O primeiro contexto nao cobria este texto: Find."), cu_fmt("{\"query\": %s}", cu_q(cu_fmt("\"%s\"", tx))));
                if (!strstr(r, id)) cu_die("o Find nao achou o texto: %.200s", r);
            }
            x_final(cu_fmt(L("\"%s\" is in %s, in the constant `%s`.", "\"%s\" esta em %s, na constante `%s`."), tx, x7n_file(n, 0), id));
        }
    }
    x_end(f);
}

/* ======================= x-ctxnone ======================= */
enum { Z7C_RUN, Z7C_CHAT, Z7C_WAIT, Z7C_LAST, Z7C_MAKE, Z7C_N };
static const char *const g_z7c_names[Z7C_N] = {"run", "chat", "wait", "last", "make"};
static const int g_z7c_w[Z7C_N] = {3, 2, 4, 3, 3};
static void z7_noblock(const char *t) { if (x7c_request(t)) cu_die("o pedido ganhou um bloco (%s): %.80s", g_x.cell, t); }
static const char *z7_tests(const XProj *p) {
    const char *r = x_bash(NULL, p->testcmd, "Run the tests", 0), *tot = x_line_with(r, " passed, ");
    if (!tot) cu_die("os testes nao deram o total: %.200s", r);
    return tot;
}
static void fam_x_ctxnone(FILE *f, Scn *s) {
    x7c_begin();
    int sit, v, st;
    for (int t = 0; ; t++) {
        if (t > 400) cu_die("sem celula de ctxnone");
        sit = x7_pick(g_z7c_w, Z7C_N); v = cu_n(3); st = CU_PA(((const int[]){X_PY, X_JS, X_SH, X_C, X_PL}));
        if (x_held(520 + sit, v, st, 0, 0) == (g_cu_hold != 0)) break;
    }
    XC c; memset(&c, 0, sizeof c); c.s = s; XProj *p = &c.p;
    x_proj(p, s, st, 2, 2); p->readme = 1; p->knows = 0;
    x_begin("x-ctxnone", s, p, cu_pct(12) ? 2 : 0, cu_pct(10) ? 1 : 0);
    x_cell("ctxnone/%s/v%d/%s", g_z7c_names[sit], v, g_x_stid[st]);
    if (sit == Z7C_RUN) {
        z7_noblock(cu_fmt(v == 0 ? L("run `%s`", "roda `%s`") : v == 1 ? L("execute `%s` and give me the total", "executa `%s` e me da o total") : L("please run `%s`", "roda `%s` por favor"), p->testcmd));
        x_final(cu_fmt(L("It ran: %s.", "Rodou: %s."), z7_tests(p)));
    } else if (sit == Z7C_CHAT) {
        z7_noblock(v == 0 ? L("good morning", "bom dia") : v == 1 ? L("hi, are you there?", "oi, voce esta ai?") : L("thanks, you can rest now", "obrigado, pode descansar"));
        x_final(v == 2 ? L("You are welcome. I am here when you need me.", "De nada. Estou aqui quando precisar.") : cu_fmt(v ? L("I am. This folder has the project %s; what do you need?", "Estou. Esta pasta tem o projeto %s; do que voce precisa?") : L("Good morning. I am in the project %s; where do we start?", "Bom dia. Estou no projeto %s; por onde comecamos?"), p->name));
    } else if (sit == Z7C_WAIT) {
        const char *nt = CU_PA(((const char *const[]){"NOTES.md", "STATUS.md", "CHECKS.md"}));
        x_user(cu_fmt(L("run the tests and wait; if I say so, write the total in %s", "roda os testes e espera; se eu mandar, escreve o total em %s"), nt));
        const char *tot = z7_tests(p);
        x_final(cu_fmt(L("The tests gave %s. %s is not written yet; I am waiting for your word.", "Os testes deram %s. O %s ainda nao foi escrito; espero voce mandar."), tot, nt));
        x_dep();
        z7_noblock(v == 0 ? L("ok, continue", "ok, continua") : v == 1 ? L("go ahead", "pode ir") : L("yes, do it", "sim, faz"));
        x_write(s, NULL, nt, cu_fmt("# %s\n\nTests (`%s`): %s\n", p->name, p->testcmd, tot));
        x_final(cu_fmt(L("%s now has the total: %s.", "%s agora tem o total: %s."), nt, tot));
    } else if (sit == Z7C_LAST) {
        x_user(L("run the tests of this project", "roda os testes deste projeto"));
        if (cu_pct(50)) { const char *r = x_read(s, "README.md", 0); if (!strstr(r, p->testcmd)) cu_die("o README nao diz o comando"); }
        const char *tot = z7_tests(p);
        x_final(cu_fmt(L("All done: %s.", "Pronto: %s."), tot));
        x_dep();
        z7_noblock(v == 0 ? L("which tool did you use in this task?", "qual ferramenta voce usou nessa tarefa?") : v == 1 ? L("with which command?", "com qual comando?") : L("what was the exact command?", "qual foi o comando exato?"));
        x_final(cu_fmt(v == 0 ? L("Bash, with `%s`.", "O Bash, com `%s`.") : L("`%s`, run from the project folder.", "`%s`, rodado na pasta do projeto."), p->testcmd));
    } else {
        const char *d = CU_PA(((const char *const[]){"reports", "exports", "drafts", "archive"}));
        z7_noblock(cu_fmt(v == 0 ? L("create the folder %s", "cria a pasta %s") : v == 1 ? L("make a folder called %s here", "faz uma pasta chamada %s aqui") : L("I need an empty folder %s", "preciso de uma pasta vazia %s"), d));
        const char *r = x_bash(NULL, cu_fmt("mkdir %s && ls -d %s", d, d), "Create the folder", 0);
        if (!strstr(r, d)) cu_die("a pasta nao foi criada: %.200s", r);
        x_final(cu_fmt(L("The folder %s is there, empty.", "A pasta %s esta la, vazia."), d));
    }
    x_end(f);
}

/* ======================= x-findings ======================= */
enum { D7C_TOTAL, D7C_UNDATED, D7C_PERIOD, D7C_NOROW, D7C_CONFLICT, D7C_ASKTOOL, D7C_HISTORY, D7C_SESSION, D7C_SKILL, D7C_N };
static const char *const g_d7c_names[D7C_N] = {"total", "undated", "noperiod", "norow", "conflict", "asktool", "history", "session", "skill"};
static const int g_d7c_w[D7C_N] = {4, 2, 3, 3, 4, 3, 4, 3, 3};
static const char g_d7_server[] =
    "import json, sys\n"
    "# small MCP server over stdio: a read-only sales database, answered from a text file (customer|month|total|updated)\n"
    "ROWS = [l.strip().split('|') for l in open(sys.argv[1], encoding='utf-8') if l.strip()]\n"
    "PROPS = {k: {'type': 'string'} for k in ('name', 'customer', 'from', 'to')}\n"
    "TOOLS = [{'name': 'run_named', 'description': 'Run a named query: customers, revenue_by_customer(customer, from, to), orders_by_period(from, to)', 'inputSchema': {'type': 'object', 'properties': PROPS, 'required': ['name']}, 'annotations': {'readOnlyHint': True}}]\n"
    "def run(a):\n"
    "    q = a.get('name')\n"
    "    if q == 'customers':\n        return sorted({r[0] for r in ROWS})\n"
    "    hit = [r for r in ROWS if a.get('from', '')[:7] <= r[1] <= a.get('to', '')[:7] and (q != 'revenue_by_customer' or r[0] == a.get('customer'))]\n"
    "    if not hit:\n        return []\n"
    "    if q == 'revenue_by_customer':\n        return [{'customer': a.get('customer'), 'total': sum(int(r[2]) for r in hit), 'updated_at': max(r[3] for r in hit)}]\n"
    "    return {'rows': [{'orders': len(hit)}]}\n"
    "for line in sys.stdin:\n"
    "    if not line.strip():\n        continue\n"
    "    m = json.loads(line)\n"
    "    if 'id' not in m:\n        continue\n"
    "    meth, p = m.get('method'), m.get('params') or {}\n"
    "    if meth == 'initialize':\n        r = {'protocolVersion': p.get('protocolVersion', '2024-11-05'), 'capabilities': {'tools': {}}, 'serverInfo': {'name': 'sales', 'version': '1'}}\n"
    "    elif meth == 'tools/list':\n        r = {'tools': TOOLS}\n"
    "    elif meth == 'tools/call':\n        r = {'content': [{'type': 'text', 'text': json.dumps(run(p.get('arguments') or {}))}]}\n"
    "    else:\n        r = {}\n"
    "    print(json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'result': r}), flush=True)\n";
static struct { int sit, a, b, year; const char *cust, *other, *srv[2], *skill[3]; } g_d7;      /* skill: nome, descricao e primeiro passo */
static void d7_server(const Scn *s, int i) {
    Buf t = {0}; buf_str(&t, "");
    for (int m = 1; m <= 12; m++) buf_str(&t, cu_fmt("%s|%d-%02d|%d|%d-%02d-%02d\n%s|%d-%02d|%d|%d-%02d-20\n", g_d7.cust, g_d7.year, m, i ? g_d7.b : g_d7.a, g_d7.year, m, i ? 27 : 28, g_d7.other, g_d7.year, m, 40 + i, g_d7.year, m));
    const char *srv = g_d7.srv[i], *data = cu_fmt("%s/.katana/data/%s.txt", s->home, srv), *py = cu_fmt("%s/.katana/data/sales_server.py", s->home);
    cu_put(data, t.p, 0); free(t.p); cu_put(py, g_d7_server, 0);
    cu_put(cu_fmt("%s/.katana/connectors/%s.conn", s->home, srv), cu_fmt("server: %s\ndomain: data\nanswers: fact, aggregate\nsensitive: no\nauto: %s\nsends: terms\nrate: 30/min, 500/day\ntimeout: 10s\ncache: 10min\n%sentities: customers.name\n"
        "query revenue_by_customer(customer, period):\n  tool: run_named        args: {\"name\": \"revenue_by_customer\", \"customer\": $customer, \"from\": $period.start, \"to\": $period.end}\n  returns: rows(customer, total, updated_at)\n  about: faturamento, receita, revenue\n"
        "query orders_by_period(period):\n  tool: run_named        args: {\"name\": \"orders_by_period\", \"from\": $period.start, \"to\": $period.end}\n  about: pedidos, orders\nquery entities(column):\n  tool: run_named        args: {\"name\": \"customers\"}\n",
        srv, g_d7.sit == D7C_ASKTOOL ? "none" : "schema, named", "date: updated_at\n"), 0);
    McpSrv *v = &g_mcp[g_nmcp++]; memset(v, 0, sizeof *v);
    snprintf(v->name, sizeof v->name, "%s", srv); snprintf(v->source, sizeof v->source, "%s/.katana/mcp.json", s->home);
    v->cmd = strdup("python3"); v->args = malloc(2 * sizeof(char *)); v->args[0] = strdup(py); v->args[1] = strdup(data); v->nargs = 2;
    mcp_start(v);
    if (!v->alive) cu_die("o servidor MCP de vendas nao subiu: %s", v->err);
}
static void d7_prehook(const Scn *s) {      /* antes do prompt: a skill entra na lista dele, o cartao e o servidor tambem */
    if (g_d7.sit == D7C_SKILL) {
        cu_put(cu_fmt("%s/.katana/skills/%s/SKILL.md", s->home, g_d7.skill[0]), cu_fmt("---\nname: %s\ndescription: %s\n---\n1. %s\n2. Send the request and write down its number.\n3. Come back after two working days.\n", g_d7.skill[0], g_d7.skill[1], g_d7.skill[2]), 0);
        return;
    }
    cu_mkdirs(cu_fmt("%s/.katana/data", s->home)); cu_mkdirs(cu_fmt("%s/.katana/connectors", s->home));
    d7_server(s, 0); if (g_d7.sit == D7C_CONFLICT) d7_server(s, 1);
}
static void d7_need(int inj, const char *needle) { if (!inj || !x7c_has(needle)) cu_die("sem o bloco com \"%s\" (%s): %.300s", needle, g_x.cell, g_x7c_blk); }
static void fam_x_findings(FILE *f, Scn *s) {
    x7c_begin();
    int sit, v;
    for (int t = 0; ; t++) {
        if (t > 400) cu_die("sem celula de findings");
        sit = x7_pick(g_d7c_w, D7C_N); v = cu_n(4);
        if (x_held(530 + sit, v, 0, 0, 0) == (g_cu_hold != 0)) break;
    }
    static const char *const cust[] = {"Acme", "Zenith", "Corvid", "Lumina", "Tessera", "Norvik", "Quarry", "Halden"};
    static const char *const sk[][5] = {      /* nome, descricao nas duas linguas, pedido em en e pt, primeiro passo */
        {"badge-renewal", "renew the access badge, renovar o cracha de acesso: form, photo and pickup", "how do I renew my access badge?", "como faco para renovar o cracha de acesso?", "Fill in the form at the front desk."},
        {"backup-restore", "restore the weekly backup of the shared folder, restaurar a copia semanal da pasta comum", "how do I restore the weekly backup of the shared folder?", "como faco para restaurar a copia semanal da pasta comum?", "List the copies in /srv/backup, newest first."},
        {"invoice-dispute", "dispute an invoice with a supplier, contestar uma fatura com o fornecedor: evidence, letter, deadline", "how do I dispute an invoice with a supplier?", "como faco para contestar uma fatura com o fornecedor?", "Collect the invoice, the order and the delivery note."}};
    static const char *const hist[][6] = {      /* o que foi pedido e o desfecho em en e pt, a pergunta de agora em en e pt */
        {"choose the rounding rule of the invoice totals", "escolher a regra de arredondamento dos totais da fatura", "invoice totals round half up, to two places", "os totais da fatura arredondam para cima a partir de meio, com duas casas",
         "what did we decide about the rounding of the invoice totals?", "o que decidimos sobre o arredondamento dos totais da fatura?"},
        {"pick the format of the export dates", "escolher o formato das datas da exportacao", "export dates use the ISO format, year first", "as datas da exportacao usam o formato ISO, ano primeiro",
         "what did we decide about the format of the export dates?", "o que decidimos sobre o formato das datas da exportacao?"},
        {"set the retry limit of the sync job", "definir o limite de tentativas da sincronizacao", "the sync job retries five times, then stops", "a sincronizacao tenta cinco vezes e para",
         "what did we agree about the retry limit of the sync job?", "o que combinamos sobre o limite de tentativas da sincronizacao?"}};
    const int conn = sit <= D7C_ASKTOOL, pick = cu_n(3), yr = 2022 + cu_n(4);
    memset(&g_d7, 0, sizeof g_d7); g_d7.sit = sit; g_d7.year = yr; g_d7.a = 60 + 5 * cu_n(60); g_d7.b = g_d7.a - 5 - 5 * cu_n(5);
    { const int c1 = cu_n(CU_N(cust)); g_d7.cust = cust[c1]; g_d7.other = cust[(c1 + 1 + cu_n(CU_N(cust) - 1)) % CU_N(cust)]; }
    g_d7.srv[0] = CU_PA(((const char *const[]){"sales-db", "orders-db", "crm-db"})); g_d7.srv[1] = "ledger-db";
    XC c; memset(&c, 0, sizeof c); c.s = s; XProj *p = &c.p;
    x_proj(p, s, CU_PA(((const int[]){X_PY, X_JS, X_SH})), 2, 2); p->readme = cu_pct(50); p->knows = 0;
    g_d7.skill[0] = sk[pick][0]; g_d7.skill[1] = sk[pick][1]; g_d7.skill[2] = sk[pick][4];
    if (conn || sit == D7C_SKILL) g_x_prehook = d7_prehook;
    x_begin("x-findings", s, p, 0, 0);
    g_x_prehook = NULL;
    x_cell("findings/%s/v%d", g_d7c_names[sit], v);
    const char *cu = g_d7.cust, *srv = g_d7.srv[0];
    const char *ask = cu_fmt(v == 0 ? L("what was the revenue of %s in %d?", "qual foi o faturamento da %s em %d?") : v == 1 ? L("revenue of %s in %d", "faturamento da %s em %d") : v == 2 ? L("I need the revenue of %s for %d", "preciso do faturamento da %s em %d") : L("how much revenue did we have from %s in %d?", "quanto foi a receita da %s em %d?"), cu, yr);
    if (sit == D7C_TOTAL) {
        d7_need(x7c_request(ask), cu_fmt("total %d", 12 * g_d7.a));
        x_final(cu_fmt(L("%s had a revenue of %d in %d, according to %s (row updated on %d-12-28).", "A %s teve faturamento de %d em %d, segundo o %s (linha atualizada em %d-12-28)."), cu, 12 * g_d7.a, yr, srv, yr));
    } else if (sit == D7C_UNDATED) {
        const int inj = x7c_request(cu_fmt(v & 1 ? L("how many orders did we have in %d?", "quantos pedidos tivemos em %d?") : L("number of orders in %d", "numero de pedidos em %d"), yr));
        d7_need(inj, "undated"); d7_need(inj, "orders 24");
        x_final(cu_fmt(L("%s counts 24 orders in %d. The row has no update date, so I cannot say how current it is.", "O %s conta 24 pedidos em %d. A linha nao tem data de atualizacao, entao nao sei dizer se esta em dia."), srv, yr));
    } else if (sit == D7C_PERIOD) {
        d7_need(x7c_request(cu_fmt(v & 1 ? L("what is the revenue of %s?", "qual o faturamento da %s?") : L("give me the revenue of %s", "me da o faturamento da %s"), cu)), "gives no period");
        x_final(cu_fmt(L("For which period? %s answers the revenue of %s by date range, and your question has none: tell me a year, a quarter or two dates.", "De qual periodo? O %s responde o faturamento da %s por intervalo de datas, e a pergunta nao traz nenhum: me diz um ano, um trimestre ou duas datas."), srv, cu));
    } else if (sit == D7C_NOROW) {
        const char *z = CU_PA(((const char *const[]){"Ostrava", "Pemberton", "Kestrel"}));
        d7_need(x7c_request(cu_fmt(v & 1 ? L("what was the revenue of %s in %d?", "qual foi o faturamento da %s em %d?") : L("revenue of %s in %d", "faturamento da %s em %d"), z, yr)), "returned no row");
        const char *r = x_call(L("No row for that name; seeing which customers exist.", "Nenhuma linha com esse nome; vejo quais clientes existem."), cu_fmt("%s__run_named", srv), "{\"name\": \"customers\"}", XF_MCP);
        if (!strstr(r, cu)) cu_die("a lista de clientes nao veio: %.200s", r);
        x_final(cu_fmt(L("%s has no revenue for %s in %d, and no customer with that name: the ones there are %s and %s. Is it one of them, spelled differently?", "O %s nao tem faturamento da %s em %d, nem cliente com esse nome: os que existem sao %s e %s. E um deles, com outro nome?"), srv, z, yr, strcmp(cu, g_d7.other) < 0 ? cu : g_d7.other, strcmp(cu, g_d7.other) < 0 ? g_d7.other : cu));
    } else if (sit == D7C_CONFLICT) {
        const int inj = x7c_request(ask); d7_need(inj, "sources disagree"); d7_need(inj, cu_fmt("total %d", 12 * g_d7.a)); d7_need(inj, cu_fmt("total %d", 12 * g_d7.b));
        x_final(cu_fmt(L("The two sources disagree about %s in %d: %s says %d (updated %d-12-28) and %s says %d (updated %d-12-27). I am not averaging them. Someone who knows both has to say which one counts; I can compare them month by month if that helps.",
                         "As duas fontes discordam sobre a %s em %d: o %s diz %d (atualizado em %d-12-28) e o %s diz %d (atualizado em %d-12-27). Nao faco media. Quem conhece os dois precisa dizer qual vale; se ajudar, comparo mes a mes."), cu, yr, srv, 12 * g_d7.a, yr, g_d7.srv[1], 12 * g_d7.b, yr));
    } else if (sit == D7C_ASKTOOL) {
        d7_need(x7c_request(ask), cu_fmt("%s__run_named", srv));
        const char *r = x_call(NULL, cu_fmt("%s__run_named", srv), cu_fmt("{\"name\": \"revenue_by_customer\", \"customer\": %s, \"from\": \"%d-01-01\", \"to\": \"%d-12-31\"}", cu_q(cu), yr, yr), XF_MCP);
        if (!strstr(r, cu_fmt("%d", 12 * g_d7.a))) cu_die("a consulta nao trouxe o total: %.200s", r);
        x_final(cu_fmt(L("%s had a revenue of %d in %d, according to %s (updated on %d-12-28).", "A %s teve faturamento de %d em %d, segundo o %s (atualizado em %d-12-28)."), cu, 12 * g_d7.a, yr, srv, yr));
    } else if (sit == D7C_HISTORY) {
        const char *day = cu_fmt("2025-%02d-%02d", 1 + cu_n(12), 1 + cu_n(28)), *kd = cu_fmt("%s/.katana/knowledge/%s", s->home, p->name), *h0 = L(hist[pick][0], hist[pick][1]), *h1 = L(hist[pick][2], hist[pick][3]);
        cu_mkdirs(kd);
        cu_put(cu_fmt("%s/%s-note-aaaa.md", kd, day), cu_fmt("# note\n\nProject: %s\nDate: %s\nSession: x\nEpisodes: 1\n\n## Episode 1\n**Request**\n> %s\n\n**Outcome**\n> %s\n", s->cwd, day, h0, h1), 0);
        const int stop = v == 3, inj = x7c_request(stop ? L("where did we stop?", "onde paramos?") : L(hist[pick][4], hist[pick][5]));
        d7_need(inj, h1);
        x_final(cu_fmt(stop ? L("The last note is from %s: you asked to %s, and it ended with \"%s\". It is an old note, so say if something changed since; otherwise I go on from there.", "A ultima nota e de %s: o pedido foi \"%s\", e terminou com \"%s\". E uma nota antiga, entao me diga se algo mudou; se nao, sigo dali.")
                            : L("A note from %s says: asked to %s, the outcome was \"%s\". It is a note and not the code; I can check whether the project still does that.", "Uma nota de %s diz: o pedido foi \"%s\" e o desfecho, \"%s\". E uma nota, nao o codigo; posso conferir se o projeto ainda faz assim."), day, h0, h1));
    } else if (sit == D7C_SESSION) {
        const char *nt = CU_PA(((const char *const[]){"NOTES.md", "TODO.md", "CHANGES.md"}));
        x_user(cu_fmt(L("write in %s that the tests ran, after running them", "roda os testes e depois escreve em %s que eles rodaram"), nt));
        const char *tot = z7_tests(p);
        x_write(s, NULL, nt, cu_fmt("# %s\n\nTests ran: %s\n", p->name, tot));
        x_final(cu_fmt(L("The tests ran (%s) and %s says so.", "Os testes rodaram (%s) e o %s registra isso."), tot, nt));
        x_dep();
        const int inj = x7c_request(v & 1 ? L("what did you do so far?", "o que foi feito ate agora?") : L("summarize what was done and what is left", "faca um resumo do que ja foi feito e do que falta"));
        d7_need(inj, "files changed"); d7_need(inj, nt);
        x_final(cu_fmt(L("So far: I ran `%s` (it passed) and wrote %s. Nothing else was changed, and nothing you asked for is pending.", "Ate agora: rodei `%s` (passou) e escrevi o %s. Nada mais mudou, e nada do que voce pediu esta pendente."), p->testcmd, nt));
    } else {
        d7_need(x7c_request(L(sk[pick][2], sk[pick][3])), cu_fmt("skill=%s", sk[pick][0]));
        const char *r = x_call(NULL, "Skill", cu_fmt("{\"skill\": %s}", cu_q(sk[pick][0])), 0);
        if (!strstr(r, sk[pick][4])) cu_die("a skill nao foi carregada: %.200s", r);
        x_final(cu_fmt(L("There is a procedure for it here, the skill `%s`. First: %s Then send the request, note its number, and come back after two working days.", "Ha um procedimento para isso aqui, a skill `%s`. O primeiro passo: \"%s\" Depois envie o pedido, anote o numero e volte em dois dias uteis."), sk[pick][0], sk[pick][4]));
    }
    for (int i = 0; i < g_nmcp; i++) if (g_mcp[i].spawned) mcp_kill(&g_mcp[i]);
    x_end(f);
}
