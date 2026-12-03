/* ---------- TodoWrite (TaskCreate/Update/List/Get foram removidas, ver docs/tools-review.md) ----------
 * Uma lista so, por baixo: a de agent/todo.c (g_todo, linhas "[ ] texto" e "[x] texto"), que o desktop desenha como
 * cartao pelo marcador de todo_ui(). Aqui a lista tem mais detalhe (id, estado de tres valores, descricao, forma
 * "em andamento") e a cada mudanca o texto de g_todo e refeito e todo_ui() emitido. Se algo de fora (uma conversa
 * nova, a interface) mexer em g_todo, a diferenca e percebida e a lista estruturada e refeita a partir dele. */
#define CT_TASK_MAX 64
typedef struct { int id; int st; char subject[300]; char desc[1000]; char active[300]; int rec; char cname[40]; char cargs[700]; } CtTask;     /* cname/cargs: chamada anexada ao passo ("=> Ferramenta args"; cargs vazio = incompleta) */     /* st: 0 pendente, 1 andando, 2 feita; rec: so anotada (TaskCreate), ninguem comecou */
static CtTask g_ct_tasks[CT_TASK_MAX];
static int g_ct_ntasks, g_ct_nextid = 1;
static char g_ct_rendered[13000];                 /* o que escrevemos em g_todo por ultimo */
static const char *const CT_ST_NAME[3] = { "pending", "in_progress", "completed" };
static int g_ct_nochange;                         /* a ultima chamada do TodoWrite nao mudou nada (lista igual reenviada, done=N repetido); o laco usa (N11) */
/* para o laco: 1 se a ultima chamada nao mudou nada; *complete = ha lista e todos os passos estao feitos */
static int ct_todo_state(int *complete) {
    int d = 0; for (int i = 0; i < g_ct_ntasks; i++) d += g_ct_tasks[i].st == 2;
    if (complete) *complete = g_ct_ntasks > 0 && d == g_ct_ntasks;
    return g_ct_nochange;
}

static void ct_task_render(void) {
    size_t o = 0;
    {   /* mais passos prontos que antes (por done=N ou por reescrever a lista): fronteira de etapa (context.c) */
        static int was; int d = 0;
        for (int i = 0; i < g_ct_ntasks; i++) d += g_ct_tasks[i].st == 2;
        if (d > was) g_cp_step = 1;
        was = d;
    }
    for (int i = 0; i < g_ct_ntasks; i++) {
        const CtTask *t = &g_ct_tasks[i];
        if (o + 200 >= sizeof g_todo) break;
        o += (size_t)snprintf(g_todo + o, sizeof g_todo - o, "%s %.180s\n", t->st == 2 ? "[x]" : "[ ]", t->subject);
    }
    g_todo[o] = 0;
    snprintf(g_ct_rendered, sizeof g_ct_rendered, "%s", g_todo);
    g_todo_touched = 1;
    todo_ui();
}
/* antes de qualquer operacao: se g_todo mudou por fora, refaz a lista a partir dele */
static void ct_task_sync(void) {
    if (strcmp(g_todo, g_ct_rendered) == 0) return;
    g_ct_ntasks = 0;
    if (!g_todo[0]) g_ct_nextid = 1;
    for (const char *p = g_todo; *p && g_ct_ntasks < CT_TASK_MAX; ) {
        const char *e = strchr(p, '\n');
        const size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l >= 4) {
            CtTask *t = &g_ct_tasks[g_ct_ntasks++];
            memset(t, 0, sizeof *t);
            t->id = g_ct_nextid++;
            t->st = p[1] == 'x' ? 2 : 0;
            snprintf(t->subject, sizeof t->subject, "%.*s", (int)(l - 4), p + 4);
        }
        if (!e) break;
        p = e + 1;
    }
    snprintf(g_ct_rendered, sizeof g_ct_rendered, "%s", g_todo);
}
static int ct_st_parse(const char *s) { for (int i = 0; i < 3; i++) if (s && strcmp(s, CT_ST_NAME[i]) == 0) return i; return -1; }
static void ct_cpy(char *dst, size_t cap, const char *s) { snprintf(dst, cap, "%s", s ? s : ""); for (char *p = dst; *p; p++) if (*p == '\n' || *p == '\r' || *p == '\t') *p = ' '; }
static int ct_task_count(int st) { int n = 0; for (int i = 0; i < g_ct_ntasks; i++) n += g_ct_tasks[i].st == st; return n; }

static const char CT_TODOWRITE_DESC[] =
    "Your plan for a job of 3 or more steps. Write it once: todos, one step per line ([x] done, [>] in progress, nothing for pending). "
    "After that send only done=N (how many steps are finished) in the same turn as the next step's call, never in a turn of its own; do not resend the list. "
    "A step whose call you already know can end with => Tool args (Read path, Grep pattern, Find words, or a JSON object): katana runs those read-only steps one after another and returns all their results. "
    "The array of {content, status, activeForm} is also accepted, but the lines are cheaper.";
static const char CT_TODOWRITE_PROPS[] =
    "\"todos\": {\"type\": \"array\", \"description\": \"The plan, sent once (a string with one step per line is also accepted)\", \"items\": {\"type\": \"object\", \"properties\": {"
    "\"content\": {\"type\": \"string\", \"description\": \"What to do, in the imperative (Run the tests)\"}, "
    "\"status\": {\"type\": \"string\", \"enum\": [\"pending\", \"in_progress\", \"completed\"]}, "
    "\"activeForm\": {\"type\": \"string\", \"description\": \"The same task while it runs (Running the tests)\"}}, "
    "\"required\": [\"content\", \"status\", \"activeForm\"]}}, "
    "\"done\": {\"type\": \"integer\", \"description\": \"Without todos: how many steps of the current list are finished; the next one becomes the step in progress\"}";
static const char CT_TODOWRITE_REQ[] = "";
static void pr_call_parse(const char *s, size_t n, char *name, size_t ncap, char *args, size_t acap);
/* marca de visto em UTF-8 (U+2713, U+2714, U+2705, U+2611, U+2612 nao): devolve o tamanho em bytes, 0 se nao e */
static int ct_check_glyph(const char *p, size_t l) {
    if (l < 3 || (unsigned char)p[0] != 0xE2) return 0;
    const unsigned char b = (unsigned char)p[1], c = (unsigned char)p[2];
    if (b == 0x9C && (c == 0x93 || c == 0x94 || c == 0x85)) return 3;
    if (b == 0x98 && c == 0x91) return 3;
    return 0;
}
/* o texto comeca com uma palavra de "feito" (sem caixa): done, already done, completed, ja feito, feito, concluido, ok */
static int ct_done_word(const char *p, size_t l) {
    static const char *const w[] = {"already done", "done", "completed", "complete", "finished", "ja feito", "j\xc3\xa1 feito", "feito", "concluido", "conclu\xc3\xad" "do", "ok", NULL};
    for (int i = 0; w[i]; i++) {
        const size_t wl = strlen(w[i]);
        if (l < wl || strncasecmp(p, w[i], wl)) continue;
        if (l == wl || !isalnum((unsigned char)p[wl])) return 1;
    }
    return 0;
}
/* tira do passo as marcas de feito que o modelo escreve no texto em vez de [x] (sessoes de 2026-12: "1. Reproduzir ... \xe2\x9c\x93",
   "~~Ler o arquivo~~", "Somar (ja feito: resultado = 1)", "Checar login: OK"). Devolve 1 se achou alguma; pp e pl ficam com o texto limpo */
static int ct_strip_done(const char **pp, size_t *pl) {
    const char *p = *pp; size_t l = *pl; int done = 0;
    for (int again = 1; again && l; ) {
        again = 0;
        size_t g;
        while (l && (p[l - 1] == ' ' || p[l - 1] == '\t' || p[l - 1] == '\r')) l--;
        if (l >= 3 && (g = (size_t)ct_check_glyph(p + l - 3, 3))) { l -= g; done = again = 1; continue; }      /* visto no fim */
        if ((g = (size_t)ct_check_glyph(p, l))) { p += g; l -= g; while (l && *p == ' ') { p++; l--; } done = again = 1; continue; }      /* visto no comeco */
        if (l >= 5 && p[0] == '[' && (g = (size_t)ct_check_glyph(p + 1, l - 1)) && p[1 + g] == ']') { p += 2 + g; l -= 2 + g; while (l && *p == ' ') { p++; l--; } done = again = 1; continue; }
        if (l > 4 && p[0] == '~' && p[1] == '~') {      /* ~~riscado~~ (o resto da linha pode vir depois) */
            size_t k = 2; while (k + 1 < l && !(p[k] == '~' && p[k + 1] == '~')) k++;
            if (k + 1 < l) { p += 2; l = k - 2; done = again = 1; continue; }      /* o que vier depois do riscado e anotacao: fica fora */
        }
        if (l > 2 && p[l - 1] == ')') {      /* "(ja feito: ...)", "(done)", "(already done, result 1)" no fim */
            size_t k = l - 1; int dp = 1;
            while (k > 0 && dp) { k--; if (p[k] == ')') dp++; else if (p[k] == '(') dp--; }
            if (!dp && k > 0) {
                const char *in = p + k + 1; size_t il = l - 1 - (k + 1);
                while (il && *in == ' ') { in++; il--; }
                if (ct_done_word(in, il) || ct_check_glyph(in, il)) {
                    l = k; while (l && (p[l - 1] == ' ' || p[l - 1] == '-' || p[l - 1] == ':')) l--;
                    done = again = 1; continue;
                }
            }
        }
        {   /* ": OK", " - OK", " - done", ": feito" no fim */
            size_t k = l;
            while (k && isalpha((unsigned char)p[k - 1])) k--;
            const size_t wl = l - k;
            if (wl && wl <= 9 && k >= 2 && ct_done_word(p + k, wl)) {
                size_t j = k; while (j && p[j - 1] == ' ') j--;
                if (j > 1 && (p[j - 1] == ':' || p[j - 1] == '-')) {
                    size_t nl = j - 1; while (nl && p[nl - 1] == ' ') nl--;
                    if (nl) { l = nl; done = again = 1; continue; }
                }
            }
        }
    }
    *pp = p; *pl = l;
    return done;
}
/* plano em linhas de texto: um passo por linha; [x] feito, [>] ou [~] em andamento, [ ] ou nada pendente
   (aceita "- ", "* ", "1. " na frente). Mais barato que o array JSON (docs/call-formats.md). Devolve quantos passos. */
static int ct_todo_lines(const char *txt, CtTask *nt, char *out, size_t cap) {
    int n = 0;
    for (const char *p = txt; *p; ) {
        const char *e = strchr(p, '\n');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        const char *nx = e ? e + 1 : p + l;
        while (l && (*p == ' ' || *p == '\t' || *p == '-' || *p == '*')) { p++; l--; }
        while (l && isdigit((unsigned char)*p)) { p++; l--; }
        while (l && (*p == '.' || *p == ')' || *p == ' ')) { p++; l--; }
        int st = 0;
        if (l >= 3 && p[0] == '[' && p[2] == ']') {
            st = (p[1] == 'x' || p[1] == 'X') ? 2 : (p[1] == '>' || p[1] == '~') ? 1 : 0;
            p += 3; l -= 3;
        }
        while (l && *p == ' ') { p++; l--; }
        while (l && (p[l - 1] == ' ' || p[l - 1] == '\r')) l--;
        char cn[40] = "", ca[700] = "";
        {   /* chamada anexada ao passo: "texto => Ferramenta args" (plano e execucao, pr_build) */
            const char *ar = NULL;
            for (size_t k = 0; k + 2 < l; k++) if (p[k] == '=' && p[k + 1] == '>' && (k == 0 || p[k - 1] == ' ')) { ar = p + k; break; }
            if (ar) {
                pr_call_parse(ar + 2, (size_t)(p + l - ar - 2), cn, sizeof cn, ca, sizeof ca);
                l = (size_t)(ar - p);
                while (l && p[l - 1] == ' ') l--;
            }
        }
        if (ct_strip_done(&p, &l)) st = 2;      /* visto, riscado, "(ja feito ...)", ": OK", " - done" escritos no texto: vale como [x] e sai do texto */
        if (l) {
            if (n == CT_TASK_MAX) { snprintf(out, cap, "error: too many tasks (at most %d); merge or drop some", CT_TASK_MAX); return -1; }
            char line[512]; snprintf(line, sizeof line, "%.*s", (int)(l < 500 ? l : 500), p);
            nt[n].st = st;
            snprintf(nt[n].cname, sizeof nt[n].cname, "%s", cn); snprintf(nt[n].cargs, sizeof nt[n].cargs, "%s", ca);
            ct_cpy(nt[n].subject, sizeof nt[n].subject, line);
            ct_cpy(nt[n].active, sizeof nt[n].active, line);
            n++;
        }
        p = nx;
    }
    if (!n) snprintf(out, cap, "error: todos has no steps (one step per line: [x] done, [>] in progress, [ ] pending)");
    return n;
}
static void ct_todo_commit(CtTask *nt, int n, char *out, size_t cap);
/* ---------- plano e execucao (docs/tools.md, TodoWrite) ----------
 * Um passo do plano pode trazer a chamada que o modelo ja sabe: "Ler a config => Read src/a.c". Depois de gravar o plano (ou de
 * done=N), o laco roda em seguida, sem rodada do modelo, os passos consecutivos a partir do atual cuja chamada so le e esta completa,
 * pelo mesmo caminho das chamadas do modelo (repeticao, reuso, tabela de leituras, limites de tamanho). Para no primeiro passo sem
 * chamada, com chamada que muda coisas ou incompleta, ou na primeira falha. Cada resultado vai rotulado com o passo, e o passo que
 * deu certo fica feito. Escrita, Bash e envio pela rede nunca rodam assim: continuam sendo rodada do modelo. */
#define PR_MAX 16
static int g_pr_step[PR_MAX], g_pr_n, g_pr_i, g_pr_halt, g_pr_first;
static int g_pr_stop, g_pr_why;     /* passo (base 0) onde a fila parou e motivo: 0 a lista acabou, 1 sem chamada, 2 muda coisas, 3 incompleta, 4 limite da fila */
static char g_pr_buf[PR_MAX * 900];

/* ferramenta que so le e pode rodar sem rodada do modelo */
static int pr_auto(const char *name) {
    static const char *const ro[] = {"Read", "Grep", "Find", "Symbols", "LSP", "WebSearch", "WebFetch", NULL};
    for (int i = 0; ro[i]; i++) if (!strcmp(name, ro[i])) return 1;
    return 0;
}
/* argumento principal da forma curta ("Read src/a.c") */
static const char *pr_main_key(const char *name) {
    static const char *const k[][2] = {{"Read", "file_path"}, {"Grep", "pattern"}, {"Find", "query"}, {"WebSearch", "query"}, {"WebFetch", "url"}, {NULL, NULL}};
    for (int i = 0; k[i][0]; i++) if (!strcmp(name, k[i][0])) return k[i][1];
    return NULL;
}
/* "Ferramenta args" depois de "=>": args e um objeto JSON ou o valor do argumento principal. args vazio = chamada incompleta */
static void pr_call_parse(const char *s, size_t n, char *name, size_t ncap, char *args, size_t acap) {
    name[0] = args[0] = 0;
    while (n && *s == ' ') { s++; n--; }
    size_t k = 0;
    while (k < n && (isalnum((unsigned char)s[k]) || s[k] == '_')) k++;
    if (!k || k >= ncap) return;
    memcpy(name, s, k); name[k] = 0;
    s += k; n -= k;
    while (n && *s == ' ') { s++; n--; }
    while (n && s[n - 1] == ' ') n--;
    if (!n) return;
    if (*s == '{') {      /* objeto JSON: tem de fechar exatamente no fim; reescrito como '{"k": v, "k2": v2}' (a forma do leitor das chamadas) */
        const char *e = ct_skip(s, s + n), *q = s + 1;
        if (e != s + n) return;
        size_t o = (size_t)snprintf(args, acap, "{");
        for (;;) {
            while (q < e && (isspace((unsigned char)*q) || *q == ',')) q++;
            if (q >= e - 1 || *q == '}') break;
            const char *ke = *q == '"' ? ct_skip(q, e) : NULL;
            if (!ke) { args[0] = 0; return; }
            const char *v = ke; while (v < e && (isspace((unsigned char)*v) || *v == ':')) v++;
            const char *ve = ct_skip(v, e);
            if (!ve || ve == v) { args[0] = 0; return; }
            if (o + (size_t)(ke - q) + (size_t)(ve - v) + 8 >= acap) { args[0] = 0; return; }
            o += (size_t)snprintf(args + o, acap - o, "%s%.*s: %.*s", o > 1 ? ", " : "", (int)(ke - q), q, (int)(ve - v), v);
            q = ve;
        }
        if (o == 1) { args[0] = 0; return; }      /* {} nao e chamada completa */
        snprintf(args + o, acap - o, "}");
        return;
    }
    const char *key = pr_main_key(name);
    if (!key) return;
    if (memchr(s, '<', n) && memchr(s, '>', n)) return;      /* ainda e molde (<arquivo>) */
    for (size_t i = 0; i + 2 < n; i++) if (s[i] == '.' && s[i + 1] == '.' && s[i + 2] == '.') return;
    if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') || (s[0] == '`' && s[n - 1] == '`'))) { s++; n -= 2; }
    if (!n) return;
    size_t o = (size_t)snprintf(args, acap, "{\"%s\": \"", key);
    for (size_t i = 0; i < n; i++) {
        if (o + 4 >= acap) { args[0] = 0; return; }
        if (s[i] == '"' || s[i] == '\\') args[o++] = '\\';
        args[o++] = s[i];
    }
    if (o + 3 >= acap) { args[0] = 0; return; }
    args[o++] = '"'; args[o++] = '}'; args[o] = 0;
}
/* monta a fila a partir do passo atual: chamadas no formato generico <tool_call>{json}</tool_call> em g_pr_buf. Devolve quantas */
static int pr_build(void) {
    ct_task_sync();
    g_pr_n = g_pr_i = g_pr_halt = 0; g_pr_buf[0] = 0; g_pr_why = 0;
    int i = 0;
    while (i < g_ct_ntasks && g_ct_tasks[i].st == 2) i++;
    g_pr_first = i;
    size_t o = 0;
    for (; i < g_ct_ntasks; i++) {
        const CtTask *t = &g_ct_tasks[i];
        if (g_pr_n == PR_MAX) { g_pr_why = 4; break; }
        if (!t->cname[0]) { g_pr_why = 1; break; }
        if (!pr_auto(t->cname)) { g_pr_why = 2; break; }
        if (!t->cargs[0]) { g_pr_why = 3; break; }
        o += (size_t)snprintf(g_pr_buf + o, sizeof g_pr_buf - o, "<tool_call>\n{\"name\": \"%s\", \"arguments\": %s}\n</tool_call>\n", t->cname, t->cargs);
        g_pr_step[g_pr_n++] = i;
    }
    g_pr_stop = i;
    return g_pr_n;
}
static int pr_active(void) { return g_pr_i < g_pr_n && !g_pr_halt; }
/* "step 3" ou "steps 2-4" */
static void pr_range(int a, int b, char *o, size_t cap) {
    if (a == b) snprintf(o, cap, "step %d", a + 1); else snprintf(o, cap, "steps %d-%d", a + 1, b + 1);
}
/* depois de cada chamada da fila: rotula o resultado com o passo, marca o passo feito ou para a fila; a ultima leva a nota. 1 = segue */
static int pr_after(int failed, char *res, size_t cap) {
    const int st = g_pr_step[g_pr_i++];
    {   char lb[40]; const int ln = snprintf(lb, sizeof lb, "[plan step %d] ", st + 1);
        const size_t rl = strlen(res);
        if (rl + (size_t)ln + 1 < cap) { memmove(res + ln, res, rl + 1); memcpy(res, lb, (size_t)ln); } }
    char rg[40];
    if (failed) {
        g_pr_halt = 1;
        char ran[80] = "";
        if (st > g_pr_first) { pr_range(g_pr_first, st - 1, rg, sizeof rg); snprintf(ran, sizeof ran, " (%s ran and marked done)", rg); }
        const size_t rl = strlen(res);
        KNOTE(PLAN_FAIL, res + rl, cap - rl, st + 1, ran);
        return 0;
    }
    ct_task_sync();
    if (st < g_ct_ntasks) {
        g_ct_tasks[st].st = 2;
        if (st + 1 < g_ct_ntasks && g_ct_tasks[st + 1].st == 0) g_ct_tasks[st + 1].st = 1;
        ct_task_render();
    }
    if (g_pr_i < g_pr_n) return 1;
    pr_range(g_pr_first, st, rg, sizeof rg);
    const size_t rl = strlen(res);
    if (g_pr_stop >= g_ct_ntasks) { KNOTE(PLAN_DONE, res + rl, cap - rl, rg, g_ct_ntasks); return 1; }
    const CtTask *t = &g_ct_tasks[g_pr_stop];
    char why[120];
    if (g_pr_why == 2) snprintf(why, sizeof why, "%s changes things, so you send that call", t->cname);
    else if (g_pr_why == 3) snprintf(why, sizeof why, "its call is incomplete, so you send it");
    else if (g_pr_why == 4) snprintf(why, sizeof why, "send its call");
    else snprintf(why, sizeof why, "it has no call, so it is yours");
    KNOTE(PLAN_RUN, res + rl, cap - rl, rg, g_pr_stop + 1, g_ct_ntasks, t->subject, why);
    return 1;
}
/* o pedido terminou com so o ultimo passo em aberto: o motor o fecha, sem gastar uma rodada do modelo com isso */
static int ct_todo_autofinish(void) {
    int open = 0, last = -1;
    for (int i = 0; i < g_ct_ntasks; i++) if (g_ct_tasks[i].st != 2) { open++; last = i; }
    if (open != 1 || last != g_ct_ntasks - 1) return 0;
    if (g_ct_tasks[last].rec) return 0;      /* tarefa so anotada a pedido do usuario: responder nao a conclui */
    g_ct_tasks[last].st = 2;
    ct_task_render();
    return 1;
}
static void ct_todowrite(const char *js, const char *end, char *out, size_t cap) {
    const char *a, *b;
    g_ct_nochange = 0;
    if (!ct_find(js, end, "todos", &a, &b) && ct_find(js, end, "done", &a, &b)) {
        /* progresso barato: o plano e escrito uma vez; depois basta dizer quantos passos acabaram (docs/design/10-agent-loop.md) */
        ct_task_sync();
        const int n = g_ct_ntasks;
        long d = (long)ct_int(js, end, "done", 0);
        if (!n) { snprintf(out, cap, "error: there is no task list yet; send todos (one step per line) first"); return; }
        if (d < 0) d = 0;
        if (d > n) d = n;
        int same = 1;
        for (int i = 0; i < n; i++) same &= (g_ct_tasks[i].st == 2) == (i < d);
        g_ct_nochange = same;      /* done=N que ja valia: nada muda (o modelo repetia done=3 com o plano completo) */
        for (int i = 0; i < n; i++) g_ct_tasks[i].st = i < d ? 2 : i == d ? 1 : 0;
        if (!same) ct_task_render();
        if (d < n && same) snprintf(out, cap, "Already recorded: step %ld of %d is next: %.300s. Do it now; send done=%ld together with the call that finishes it.", d + 1, n, g_ct_tasks[d].subject, d + 1);
        else if (d < n) snprintf(out, cap, "Step %ld of %d: %.300s.", d + 1, n, g_ct_tasks[d].subject);
        else if (same) snprintf(out, cap, "Already recorded: all %d steps are completed. No more tool calls: tell the user what was done.", n);
        else snprintf(out, cap, "All %d steps are completed: tell the user what was done.", n);
        return;
    }
    if (ct_find(js, end, "todos", &a, &b) && *a == '"') {          /* plano em linhas */
        char *txt = ct_str(js, end, "todos");
        ct_task_sync();
        CtTask *nt = (CtTask *)calloc(CT_TASK_MAX, sizeof *nt);
        const int n = txt ? ct_todo_lines(txt, nt, out, cap) : 0;
        if (!txt) snprintf(out, cap, "error: todos is empty");
        free(txt);
        if (n > 0) {      /* lista reenviada sem marcador nenhum: os passos que ja estavam feitos ou em andamento continuam assim (nao volta o progresso) */
            int marked = 0;
            for (int i = 0; i < n; i++) if (nt[i].st) marked = 1;
            for (int i = 0; i < n && !marked; i++)
                for (int j = 0; j < g_ct_ntasks; j++) if (g_ct_tasks[j].st && strcmp(g_ct_tasks[j].subject, nt[i].subject) == 0) { nt[i].st = g_ct_tasks[j].st; break; }
        }
        if (n > 0 && ct_find(js, end, "done", &a, &b)) {      /* todos e done na mesma chamada: done diz quantos passos estao feitos (antes era ignorado) */
            long d = (long)ct_int(js, end, "done", 0); if (d < 0) d = 0; if (d > n) d = n;
            for (int i = 0; i < n; i++) if (i < d) nt[i].st = 2; else if (i == d && nt[i].st == 0) nt[i].st = 1;
        }
        if (n > 0) ct_todo_commit(nt, n, out, cap);
        free(nt);
        return;
    }
    if (!ct_find(js, end, "todos", &a, &b) || *a != '[') { snprintf(out, cap, "error: todos must be an array of {content, status, activeForm}, or text with one step per line ([x] done, [>] in progress, [ ] pending)"); return; }
    ct_task_sync();
    CtTask *nt = (CtTask *)calloc(CT_TASK_MAX, sizeof *nt);
    int n = 0;
    const char *p = a + 1;
    for (;;) {
        while (p < b && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= b || *p == ']') break;
        const char *e = ct_skip(p, b);
        if (!e || *p != '{') { snprintf(out, cap, "error: todos[%d] must be an object {content, status, activeForm}", n); free(nt); return; }
        if (n == CT_TASK_MAX) { snprintf(out, cap, "error: too many tasks (at most %d); merge or drop some", CT_TASK_MAX); free(nt); return; }
        char *obj = (char *)malloc((size_t)(e - p) + 1);
        memcpy(obj, p, (size_t)(e - p)); obj[e - p] = 0;
        char *c = ct_str(obj, obj + (e - p), "content"), *s = ct_str(obj, obj + (e - p), "status"), *f = ct_str(obj, obj + (e - p), "activeForm");
        free(obj);
        int bad = 0;
        if (!c || !c[0]) { snprintf(out, cap, "error: todos[%d].content is missing or empty", n); bad = 1; }
        else if (!s) { snprintf(out, cap, "error: todos[%d].status is missing (pending, in_progress or completed)", n); bad = 1; }
        else if (ct_st_parse(s) < 0) { snprintf(out, cap, "error: todos[%d].status is \"%.40s\"; it must be pending, in_progress or completed", n, s); bad = 1; }
        if (!bad) {
            CtTask *t = &nt[n++];
            t->st = ct_st_parse(s);
            ct_cpy(t->subject, sizeof t->subject, c);
            ct_cpy(t->active, sizeof t->active, f && f[0] ? f : c);
        }
        free(c); free(s); free(f);
        if (bad) { free(nt); return; }
        p = e;
    }
    ct_todo_commit(nt, n, out, cap);
    free(nt);
}
/* grava a lista nova no lugar da antiga e escreve o resultado */
static void ct_todo_commit(CtTask *nt, int n, char *out, size_t cap) {
    /* passo concluido nao volta: o modelo reenvia a lista (depois de uma mensagem nova) com os feitos como pendentes e o
       primeiro como [>]; o texto igual ao de um passo ja feito continua feito (senao o motor manda refazer o passo 1) */
    for (int i = 0; i < n; i++)
        for (int j = 0; j < g_ct_ntasks; j++) if (g_ct_tasks[j].st == 2 && nt[i].st != 2 && strcmp(g_ct_tasks[j].subject, nt[i].subject) == 0) { nt[i].st = 2; break; }
    /* plano vazio ou igual nao e progresso: o modelo ficava em laco so reescrevendo a lista (prova de 21/11/2026). A lista igual
       reenviada nao e erro (nao conta como falha): uma nota curta diz o passo atual; o laco decide se o proximo turno e so texto (N11) */
    if (g_ct_ntasks) {
        const int complete = ct_task_count(2) == g_ct_ntasks;
        int same = n == g_ct_ntasks, cur = 0;
        for (int i = 0; i < n && same; i++) same = (nt[i].st == 2) == (g_ct_tasks[i].st == 2) && strcmp(nt[i].subject, g_ct_tasks[i].subject) == 0;
        while (cur < g_ct_ntasks - 1 && g_ct_tasks[cur].st == 2) cur++;
        if (!n && !complete) { snprintf(out, cap, "error: that list is empty and the current one still has open steps. Do step %d of %d: %.300s. When it is finished send done=%d.", cur + 1, g_ct_ntasks, g_ct_tasks[cur].subject, cur + 1); return; }
        if (same && complete) { g_ct_nochange = 1; snprintf(out, cap, "Plan already recorded: all %d steps are completed. No more tool calls: tell the user what was done.", g_ct_ntasks); return; }
        if (same) { g_ct_nochange = 1; snprintf(out, cap, "Plan already recorded; continue with step %d of %d: %.300s. Do not send the list again: send done=%d together with the call that finishes the step. If you cannot do that step yourself (it needs the user's login, a password, an install or a decision), answer the user in words saying what you need.", cur + 1, g_ct_ntasks, g_ct_tasks[cur].subject, cur + 1); return; }
    }
    /* mantem a descricao de quem ja existia com o mesmo texto; ids novos em sequencia */
    for (int i = 0; i < n; i++) {
        nt[i].id = g_ct_nextid++;
        for (int j = 0; j < g_ct_ntasks; j++) if (strcmp(g_ct_tasks[j].subject, nt[i].subject) == 0) { snprintf(nt[i].desc, sizeof nt[i].desc, "%s", g_ct_tasks[j].desc); break; }
    }
    memcpy(g_ct_tasks, nt, sizeof g_ct_tasks[0] * (size_t)n);
    g_ct_ntasks = n;
    ct_task_render();
    const int ip = ct_task_count(1);
    int cur = -1;      /* passo atual: o primeiro em andamento, senao o primeiro pendente */
    for (int i = 0; i < n && cur < 0; i++) if (g_ct_tasks[i].st == 1) cur = i;
    for (int i = 0; i < n && cur < 0; i++) if (g_ct_tasks[i].st == 0) cur = i;
    char nx[400] = "";
    if (cur >= 0) snprintf(nx, sizeof nx, " Now step %d of %d: %.300s. Do it, then mark it completed.", cur + 1, n, g_ct_tasks[cur].subject);
    else if (n) snprintf(nx, sizeof nx, " All steps are completed: tell the user what was done.");
    snprintf(out, cap, "Todos updated: %d tasks (%d completed, %d in progress, %d pending).%s%s", n, ct_task_count(2), ip, ct_task_count(0),
             ip > 1 ? " Warning: more than one task is in_progress; keep exactly one in progress at a time." : "", nx);
}

