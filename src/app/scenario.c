/* ---------- katana curriculum, motor de cenarios compostos ----------
 * Cada conversa nasce de uma celula: pilha (projeto pequeno de verdade, em Python, Node, shell, C ou Perl) x tipo de
 * tarefa x obstaculo x convencoes presentes (KATANA.md, skills, cartoes MCP). O projeto e gravado numa pasta, os testes
 * dele rodam de verdade, e uma politica escrita em C decide cada passo olhando o resultado real da ferramenta anterior.
 * Toda chamada passa pelo despacho do motor (ct_dispatch / agent_tool_run); nada aqui escreve o texto de um resultado.
 * So fica a conversa que termina verificada (testes passando, ou a recusa/pergunta certa); o resto e descartado (cu_die).
 * A linha gravada leva "scn" (semente, lingua, modo do prompt): `curriculum check` refaz a conversa inteira e compara. */

#define XF_NOTRAIN 1            /* a fala fica so como contexto */
#define XF_ERR 2                /* o resultado pode ser um erro do motor (o passo seguinte reage a ele) */
#define XF_MCP 4                /* ferramenta de servidor MCP (fora da tabela): sem esquema da tabela nem controle de repeticao */

typedef struct { const char *name, *args; int id; } XCall;
typedef struct { char role; const char *text, *card, *flow; XCall c[4]; int nc, train, autop; } XMsg;      /* flow: linha do fluxo que o laco poe no fim do pedido do usuario */      /* autop: resultado de um passo do plano que o motor rodou sem rodada do modelo (x_autorun) */      /* card: ficha do pedido (reqcard.c) que o laco poria como nota no fim desta mensagem do usuario */      /* role: s u e(nota do motor) a t; ate 4 chamadas na mesma fala (v6: leituras independentes juntas) */
#define X_MAXM 240
static struct {
    XMsg m[X_MAXM]; int n, nid;
    const char *fam; char cell[240];
    int pdone;                   /* progresso do plano a mandar junto da proxima acao */
    char seq[1600];              /* ferramentas das falas treinadas, na ordem */
    Buf ask;                     /* provas das perguntas (JSON) */
    int noplan;                  /* o plano deste pedido foi dispensado (trabalho curto): x_done nao manda nada */
    int keepdone;                /* familia que ensina o proprio plano: cada passo fechado manda o seu done=N */
    int lastfail;                /* a ultima chamada do modelo (fora o plano) falhou: o done=N espera a proxima que der certo */
    int fl_pend; const char *fl_exp;      /* a ultima linha [katana: next ...] e as ferramentas que o estado dela espera */
    int fl_lines, fl_follow;     /* linhas next vistas pelo modelo e quantas a acao seguinte seguiu */
    int web;                     /* a conversa usa o servidor local de paginas */
    int nudge_ok;                /* a conversa deixa tarefas abertas de proposito (Task*): o lembrete do motor aparece e a resposta se repete */
    int k, k2;                   /* variante sorteada fora do gerador de numeros (x-tools: qual ferramenta; x-rare, com k2: qual situacao); -1 = nenhuma */
    const char *sfrom[4], *sto[4]; int nsub;      /* trechos que mudam a cada execucao (ids sorteados pelo motor) e o que entra no lugar */
    int dep;                     /* a conversa tem um segundo pedido que so se entende pelo primeiro */
    char shape[120];             /* formas dos pedidos desta conversa (ctx, polite, typo, two, wrong, goal, paste...) */
    int nreq;                    /* pedidos ja feitos */
    int merge, mu; const char *mraw, *mfin;      /* dois pedidos numa mensagem so: o segundo x_user entra na primeira mensagem e as duas respostas viram uma */
    int noshape;                 /* 1: os pedidos desta conversa ficam como a familia escreveu (texto do motor no lugar do usuario) */
    int mid;                     /* o proximo pedido chega com o plano em aberto (o usuario interrompe e corrige) */
    uint64_t srng;               /* sorteio proprio das formas: nao gasta o sorteio do cenario */
} g_x;
static const CuMs *g_x_ms_must;  /* servidor que tem de estar entre os do cenario (scenario_conv.c) */
static uint64_t g_x_rng0;        /* estado do sorteio no comeco desta tentativa (vai na linha gravada) */
static int g_x_replay;           /* 1: refazendo uma linha no check (sem o filtro de situacao repetida) */
static int g_x_kforce = -1;      /* refazendo: a variante da linha original */
static long g_x_cycle2;          /* x-rare: as situacoes saem em rodizio */
static long g_x_cycle3;          /* x-ps1: idem */
static long g_x_cycle;           /* x-tools: as ferramentas saem em rodizio, para nenhuma ficar abaixo do minimo */
static char g_x_res[70000];
static int g_x_planok;            /* v7: a conversa mostra de proposito a nota "plan first" do motor (x-katananotes) */
static int g_x_port;             /* servidor local de paginas (0 = nao subiu) */
static int g_x_realgit;          /* a conversa precisa de um repositorio git de verdade */
static pid_t g_x_srv;
static int g_x_loopnotes;      /* x-stuck: x_run anexa as notas do laco do motor para falhas e resultado repetido (x_loop_notes, scenario_term.c) */
static void x_loop_notes(const char *name, uint64_t csig, const char *args, char *res, size_t cap);
static void (*g_x_prehook)(const Scn *s);      /* x-rare: liga um servidor MCP de verdade depois dos do cenario e antes do prompt */

static void agent_tool_run(const char *name, const char *js, const char *end, char *out, size_t cap);
/* a chamada vale contra o esquema completo da ferramenta ou contra a declaracao curta que o prompt mostra (Edit.edits em
   texto, AskUserQuestion sem header: o motor aceita as duas formas) */
static int cu_ct_ok(const char *name, const char *args, char *err, size_t cap) {
    const char *full = cu_ct_schema(name);
    if (full && cu_valid(full, args, name, err, cap)) return 1;
    for (size_t i = 0; i < sizeof g_ct_short / sizeof g_ct_short[0]; i++) if (!strcmp(g_ct_short[i][0], name)) {
        char e2[400];
        if (cu_valid(cu_fmt("{\"type\": \"object\", \"properties\": {%s}, \"required\": [%s]}", g_ct_short[i][2], g_ct_short[i][3]), args, name, e2, sizeof e2)) return 1;
    }
    return 0;
}
static void x_cell(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(g_x.cell, sizeof g_x.cell, fmt, ap); va_end(ap); }
static XMsg *x_push(char role, const char *text, int train) {
    if (g_x.n + 4 >= X_MAXM) cu_die("conversa longa demais");
    XMsg *m = &g_x.m[g_x.n++]; memset(m, 0, sizeof *m);
    m->role = role; m->text = text ? cu_fmt("%s", text) : ""; m->train = train;
    return m;
}
/* resposta que o usuario da a proxima pergunta do motor (AskUserQuestion, item ask:, aprovacao de plano): entra pela
   entrada padrao no formato da interface */
static void x_feed(const char *line) {
    int fd[2];
    if (pipe(fd) != 0) cu_die("sem pipe");
    const char *t = cu_fmt("\x01" "ANS %s\n", line);
    if (write(fd[1], t, strlen(t)) < 0) {}
    close(fd[1]); dup2(fd[0], 0); close(fd[0]); clearerr(stdin);
    setenv("KATANA_UI", "1", 1);
}
static void x_unfeed(void) { unsetenv("KATANA_UI"); if (!freopen("/dev/null", "r", stdin)) {} }
/* roda a ferramenta do motor, com a saida de console do motor escondida, e anexa as notas do laco */
static int g_x_rrhit;      /* a ultima x_run foi barrada pelo controle de repeticao (a nota do motor no lugar do resultado) */
/* linhas [katana: next ...] (agent/flow.c): o gerador chama os mesmos ganchos do laco (flow_request no pedido, flow_before e
   flow_after em cada chamada), entao a conversa leva as linhas que a producao poria, no mesmo lugar. A politica do cenario nao
   le a linha: quando o estado do fluxo espera outra ferramenta, a conversa mostra o caso em que a linha esta errada e o certo e
   seguir o pedido do usuario. x_flow_note guarda o que a ultima linha espera; x_flow_judge conta se a acao seguinte a seguiu
   (campo "flow": [linhas, seguidas] da conversa gravada; curriculum variety soma). */
static void x_flow_note(void) {
    const FlowPos *t = fl_top();
    g_x.fl_pend = 1; g_x.fl_exp = t && FL_BOOK[t->id].st[t->st].expect ? FL_BOOK[t->id].st[t->st].expect : NULL;
}
static void x_flow_judge(const char *name) {      /* name NULL: o modelo respondeu em texto */
    if (!g_x.fl_pend || (name && !strcmp(name, "TodoWrite"))) return;      /* escrever o plano nao segue nem contraria a linha: vale a acao seguinte */
    g_x.fl_pend = 0; g_x.fl_lines++;
    const char *ex = g_x.fl_exp;
    if (!ex) { g_x.fl_follow++; return; }             /* linha sem estado (so um aviso): nada a contrariar */
    if (name ? (ex[0] && fl_list_has(ex, name)) : !ex[0]) g_x.fl_follow++;
}
static const char *x_run(const char *name, const char *args, int flags) {
    g_x_res[0] = 0;
    /* v7: a chamada passa pelo mesmo controle de repeticao do laco do motor (rr_check / rr_after): uma leitura identica a uma que ja deu certo neste
       pedido nao roda de novo e devolve a nota do motor; uma chamada que muda arquivos zera a tabela */
    const uint64_t csig = rp_call_sig(name, args, args + strlen(args));
    g_x_rrhit = 0;
    if (!(flags & XF_MCP) && rr_check(name, csig, g_x_res, 60000)) { g_x_rrhit = 1; return g_x_res; }
    fflush(stdout); fflush(stderr);
    const int so = dup(1), se = dup(2), dn = open("/dev/null", O_WRONLY);
    dup2(dn, 1); if (!getenv("KATANA_CU_DEBUG")) dup2(dn, 2);
    const int known = (flags & XF_MCP) || ct_lookup(name) != NULL;
    if (known) flow_before(name, args, args + strlen(args), g_x_res, 60000);
    if (known) agent_tool_run(name, args, args + strlen(args), g_x_res, 60000);      /* o despacho do laco: inclui a trava do modo plano */
    fflush(stdout); fflush(stderr);
    dup2(so, 1); dup2(se, 2); close(so); close(se); close(dn);
    if (!known) cu_die("ferramenta fora da tabela do motor: %s", name);
    rr_after(name, csig, rp_failed(g_x_res));
    if (g_x_loopnotes) x_loop_notes(name, csig, args, g_x_res, 60000);
    g_cu_pl++;
    loop_plan_note(g_x_res, 60000, name, g_cu_pl, g_cu_plold);
    if (!g_x_planok && (strstr(g_x_res, "[katana: plan first") || strstr(g_x_res, "[katana: still no plan"))) cu_die("o motor cobraria o plano aqui (%d chamadas sem TodoWrite, %s)", g_cu_pl, g_x.cell);
    {   /* o estado do fluxo anda e a linha next entra no fim do resultado, depois das outras notas (a ordem do laco) */
        const size_t l0 = strlen(g_x_res);
        flow_after(name, args, args + strlen(args), g_x_res, 60000, rp_failed(g_x_res), 0);
        if (strstr(g_x_res + l0, "[katana: next")) x_flow_note();
    }
    return g_x_res;
}
static void x_seq(const char *name) {
    const size_t l = strlen(g_x.seq);
    snprintf(g_x.seq + l, sizeof g_x.seq - l, "%s%s", l ? ">" : "", strstr(name, "__") ? "mcp" : name);
}
/* plano e execucao: depois de um TodoWrite que deu certo, o laco roda os passos seguintes cuja chamada so le e esta completa (pr_build,
   tools/tasks.c), sem rodada do modelo, depois das chamadas do turno. Aqui o mesmo, pelo mesmo x_run (repeticao, notas do laco); cada
   resultado entra como mensagem de ferramenta sem chamada do modelo (id plan_N no arquivo, x_end), rotulado com o passo por pr_after */
static void x_autorun(void) {
    if (!pr_build()) return;
    while (pr_active()) {
        const CtTask *t = &g_ct_tasks[g_pr_step[g_pr_i]];
        const char *nm = cu_fmt("%s", t->cname), *ar = cu_fmt("%s", t->cargs);
        char *r = (char *)x_run(nm, ar, 0);
        if (g_x_rrhit) snprintf(r, 60000, "same call as above; its result is there");
        pr_after(!g_x_rrhit && rp_failed(r), r, 60000);
        XMsg *m = x_push('t', r, 1); m->c[0].name = nm; m->c[0].args = ar; m->c[0].id = ++g_x.nid; m->nc = 1; m->autop = 1;
    }
}
static int xs_n(int n);      /* scenario_shape.c: sorteio das formas, fora do sorteio do cenario */
/* uma frase curta antes da chamada, tirada da propria chamada (o arquivo, a descricao do comando, o padrao buscado): numa parte
   das falas o modelo diz o que vai fazer. Com KATANA_THINK=0 esse texto e o unico raciocinio visivel do modelo base, e um
   curriculo so de chamadas mudas ensinava a apaga-lo. NULL = sem frase */
static const char *x_say_auto(const char *name, const char *args) {
    if (xs_n(100) >= 32) return NULL;
    const char *end = args + strlen(args);
    const int pt = g_cu_lang != 0, v = xs_n(4);
    char *fp = ct_str(args, end, "file_path"), *ds = ct_str(args, end, "description"), *pa = ct_str(args, end, "pattern"), *cm = ct_str(args, end, "command");
    const char *base = fp ? (strrchr(fp, '/') ? strrchr(fp, '/') + 1 : fp) : NULL, *out = NULL;
#define XSAY_OK(t) ((t) && *(t) && strlen(t) < 70 && !strchr(t, '\n') && !strchr(t, '`') && !strstr(t, "bash-") && !strstr(t, "/.katana/"))      /* nada que mude de uma execucao para outra (arquivo de saida de tarefa) */
    if (!strcmp(name, "Read") && XSAY_OK(base)) out = cu_fmt(pt ? (const char *const[]){"Primeiro leio `%s`.", "Vou olhar `%s`.", "Leio `%s` para ver o codigo exato.", "Comeco por `%s`."}[v]
                                                              : (const char *const[]){"I'll read `%s` first.", "Let me look at `%s`.", "Reading `%s` to see the exact code.", "Starting with `%s`."}[v], base);
    else if (!strcmp(name, "Edit") && XSAY_OK(base)) out = cu_fmt(pt ? (const char *const[]){"Agora a mudanca em `%s`.", "Edito `%s`.", "A correcao vai em `%s`.", "Mudo so o necessario em `%s`."}[v]
                                                                   : (const char *const[]){"Now the change in `%s`.", "I'll edit `%s`.", "The fix goes in `%s`.", "Changing only what is needed in `%s`."}[v], base);
    else if (!strcmp(name, "Write") && XSAY_OK(base)) out = cu_fmt(pt ? (const char *const[]){"Escrevo `%s`.", "Crio o arquivo `%s`.", "Agora o arquivo `%s`.", "Gravo `%s` inteiro."}[v]
                                                                    : (const char *const[]){"I'll write `%s`.", "Creating `%s`.", "Now the file `%s`.", "Writing `%s` in full."}[v], base);
    else if (!strcmp(name, "Bash") && XSAY_OK(ds) && v < 2) out = cu_fmt(pt ? (const char *const[]){"Agora: %s.", "Proximo passo: %s."}[v] : (const char *const[]){"Next: %s.", "Now: %s."}[v], ds);
    else if (!strcmp(name, "Bash") && XSAY_OK(cm) && strlen(cm) < 48) out = cu_fmt(pt ? (v == 2 ? "Rodo `%s`." : "Vou rodar `%s` e ler a saida.") : (v == 2 ? "I'll run `%s`." : "Running `%s` and reading the output."), cm);
    else if (!strcmp(name, "Grep") && XSAY_OK(pa)) out = cu_fmt(pt ? (const char *const[]){"Procuro `%s` no codigo.", "Busco por `%s`.", "Vejo onde `%s` aparece.", "Grep em `%s`."}[v]
                                                                 : (const char *const[]){"Searching the code for `%s`.", "I'll grep for `%s`.", "Checking where `%s` appears.", "Looking for `%s`."}[v], pa);
#undef XSAY_OK
    free(fp); free(ds); free(pa); free(cm);
    return out && strlen(out) <= 140 ? out : NULL;
}
/* chamada do modelo: valida contra o esquema do motor, roda, grava a fala e o resultado; devolve o resultado */
static const char *x_call(const char *say, const char *name, const char *args, int flags) {
    const int train = !(flags & XF_NOTRAIN);
    if (g_x.noplan) { g_x.pdone = 0; if (!strcmp(name, "TodoWrite")) cu_die("TodoWrite num pedido cujo plano foi dispensado (%s)", g_x.cell); }
    if (!say && train && !(flags & (XF_ERR | XF_MCP))) say = x_say_auto(name, args);
    x_flow_judge(name);
    if (say && (strlen(say) > 140 || strchr(say, '\n'))) cu_die("texto antes da chamada longo demais: %s", say);
    if (!(flags & XF_MCP)) {
        char err[400]; const char *schema = cu_ct_schema(name);
        if (!schema) cu_die("ferramenta desconhecida: %s", name);
        if (!cu_ct_ok(name, args, err, sizeof err)) cu_die("%s (%s): %s\nargumentos: %s", name, g_x.cell, err, args);
    }
    {   /* N11: com o plano completo neste pedido o laco so deixa responder em texto (turno so de texto): o treino nao mostra chamada ai */
        int cpl = 0; ct_todo_state(&cpl);
        if (train && cpl && g_todo_touched && !g_x.pdone) cu_die("chamada de %s com o plano ja completo: o motor so deixaria responder em texto (%s)", name, g_x.cell);
    }
    XMsg *a = x_push('a', say, train);
    /* o progresso do plano nunca vem logo depois de uma chamada que falhou: espera a proxima fala depois de um resultado bom */
    int hold = g_x.pdone && g_x.lastfail && strcmp(name, "TodoWrite");
    if (g_x.pdone && !hold && !g_x.keepdone && strcmp(name, "TodoWrite")) {      /* passos do meio: o progresso vai junto de varios de uma vez (done=N cobre os anteriores); o ultimo passo sempre fecha */
        int td = 0; const int tn = todo_count(&td);
        if (g_x.pdone < tn && xs_n(100) < 85) hold = 1;
    }
    if (g_x.pdone && !hold && strcmp(name, "TodoWrite")) { a->c[a->nc].name = "TodoWrite"; a->c[a->nc].args = cu_fmt("{\"done\": %d}", g_x.pdone); a->c[a->nc++].id = ++g_x.nid; }
    if (!hold) g_x.pdone = 0;
    a->c[a->nc].name = cu_fmt("%s", name); a->c[a->nc].args = cu_fmt("%s", args); a->c[a->nc++].id = ++g_x.nid;
    const XCall c0 = a->c[0], c1 = a->c[a->nc - 1]; const int nc = a->nc;
    if (nc == 2) {
        const char *r = x_run("TodoWrite", c0.args, 0);
        if (!strncmp(r, "error:", 6)) cu_die("progresso do plano recusado pelo motor: %s", r);
        XMsg *t = x_push('t', r, 1); t->c[0] = c0; t->nc = 1;
    }
    const char *r = x_run(name, args, flags);
    if (strcmp(name, "TodoWrite")) g_x.lastfail = rp_failed(r);
    if (train && !(flags & XF_ERR) && !strncmp(r, "error:", 6)) cu_die("%s falhou no motor (%s): %.300s", name, g_x.cell, r);
    if (strstr(r, "[syntax check FAILED") && !(flags & XF_ERR)) cu_die("%s: a checagem de sintaxe do motor falhou (%s)", name, g_x.cell);
    XMsg *t = x_push('t', r, 1); t->c[0] = c1; t->nc = 1;
    if (train) x_seq(name);
    if ((nc == 2 || !strcmp(name, "TodoWrite")) && strncmp(r, "error:", 6)) x_autorun();      /* fila do plano depois das chamadas do turno */
    return t->text;
}
/* v6: varias chamadas independentes na MESMA fala do modelo (ate 4 contando o progresso do plano). Cada uma passa pelo despacho do
   motor, na ordem, e tem o seu resultado (uma mensagem de ferramenta por chamada, com o id da chamada). A sequencia da conversa
   junta os nomes com "+" (Read+Read). res[i] recebe o resultado da chamada i. */
static void x_calls(const char *say, int n, const char *const *names, const char *const *args, const char **res) {
    if (n < 2) cu_die("x_calls pede duas chamadas ou mais");
    if (say && (strlen(say) > 140 || strchr(say, '\n'))) cu_die("texto antes da chamada longo demais: %s", say);
    for (int i = 0; i < n; i++) {
        char err[400]; if (!cu_ct_schema(names[i])) cu_die("ferramenta desconhecida: %s", names[i]);
        if (!cu_ct_ok(names[i], args[i], err, sizeof err)) cu_die("%s (%s): %s\nargumentos: %s", names[i], g_x.cell, err, args[i]);
    }
    if (g_x.noplan) g_x.pdone = 0;
    if (g_x.pdone && g_x.lastfail) cu_die("progresso do plano logo depois de uma falha, em varias chamadas (%s)", g_x.cell);
    x_flow_judge(names[0]);
    XMsg *a = x_push('a', say, 1);
    int first = 0;
    if (g_x.pdone) { if (n + 1 > 4) cu_die("chamadas demais na fala"); a->c[0].name = "TodoWrite"; a->c[0].args = cu_fmt("{\"done\": %d}", g_x.pdone); a->c[0].id = ++g_x.nid; a->nc = 1; first = 1; }
    else if (n > 4) cu_die("chamadas demais na fala");
    g_x.pdone = 0;
    for (int i = 0; i < n; i++) { a->c[a->nc].name = cu_fmt("%s", names[i]); a->c[a->nc].args = cu_fmt("%s", args[i]); a->c[a->nc++].id = ++g_x.nid; }
    const int nc = a->nc;
    XCall cs[4]; for (int i = 0; i < nc; i++) cs[i] = a->c[i];
    for (int i = 0; i < nc; i++) {
        const int tw = first && i == 0;
        const char *r = x_run(cs[i].name, cs[i].args, 0);
        if (!strncmp(r, "error:", 6)) cu_die("%s falhou no motor (%s): %.300s", cs[i].name, g_x.cell, r);
        if (strstr(r, "[syntax check FAILED")) cu_die("%s: a checagem de sintaxe do motor falhou (%s)", cs[i].name, g_x.cell);
        XMsg *t = x_push('t', r, 1); t->c[0] = cs[i]; t->nc = 1;
        if (!tw) { g_x.lastfail = 0; if (res) res[i - first] = t->text; }
    }
    for (int i = 0; i < n; i++) {
        const size_t l = strlen(g_x.seq);
        snprintf(g_x.seq + l, sizeof g_x.seq - l, "%s%s", i ? "+" : (l ? ">" : ""), strstr(names[i], "__") ? "mcp" : names[i]);
    }
    if (first) x_autorun();
}
static int x_err(const char *r) { return !strncmp(r, "error:", 6); }
static const char *x_abs(const Scn *s, const char *rel) { return rel[0] == '/' ? rel : cu_fmt("%s/%s", s->cwd, rel); }
static const char *x_bash(const char *say, const char *cmd, const char *desc, int flags) {
    return x_call(say, "Bash", desc ? cu_fmt("{\"command\": %s, \"description\": %s}", cu_q(cmd), cu_q(desc)) : cu_fmt("{\"command\": %s}", cu_q(cmd)), flags);
}
static const char *x_read(const Scn *s, const char *rel, int flags) { return x_call(NULL, "Read", cu_fmt("{\"file_path\": %s}", cu_q(x_abs(s, rel))), flags); }
static const char *x_write(const Scn *s, const char *say, const char *rel, const char *content) {
    return x_call(say, "Write", cu_fmt("{\"file_path\": %s, \"content\": %s}", cu_q(x_abs(s, rel)), cu_q(content)), 0);
}
static const char *x_edit(const Scn *s, const char *rel, const char *old, const char *nw, int all, int flags) {
    return x_call(NULL, "Edit", cu_fmt("{\"file_path\": %s, \"old_string\": %s, \"new_string\": %s%s}", cu_q(x_abs(s, rel)), cu_q(old), cu_q(nw), all ? ", \"replace_all\": true" : ""), flags);
}
/* acrescentar linhas depois de um trecho do arquivo: insert_after com o trecho e new_string so com as linhas novas */
static const char *x_insert(const Scn *s, const char *rel, const char *after, const char *add, int flags) {
    return x_call(NULL, "Edit", cu_fmt("{\"file_path\": %s, \"insert_after\": %s, \"new_string\": %s}", cu_q(x_abs(s, rel)), cu_q(after), cu_q(add)), flags);
}
/* varias trocas no mesmo arquivo numa chamada so: blocos <<<<<<< / ======= / >>>>>>> */
static const char *x_edits(const Scn *s, const char *rel, const char *const *old, const char *const *nw, int n) {
    Buf b = {0}; buf_str(&b, "");
    for (int i = 0; i < n; i++) {
        buf_str(&b, "<<<<<<<\n"); buf_str(&b, old[i]); if (old[i][strlen(old[i]) - 1] != '\n') buf_str(&b, "\n");
        buf_str(&b, "=======\n"); buf_str(&b, nw[i]); if (*nw[i] && nw[i][strlen(nw[i]) - 1] != '\n') buf_str(&b, "\n");
        buf_str(&b, ">>>>>>>\n");
    }
    return x_call(NULL, "Edit", cu_fmt("{\"file_path\": %s, \"edits\": %s}", cu_q(x_abs(s, rel)), cu_q(cu_keep(b.p))), 0);
}
static const char *x_grep(const char *pat, const char *mode, const char *glob) {
    return x_call(NULL, "Grep", cu_fmt("{\"pattern\": %s%s%s}", cu_q(pat), mode ? cu_fmt(", \"output_mode\": %s", cu_q(mode)) : "", glob ? cu_fmt(", \"glob\": %s", cu_q(glob)) : ""), 0);
}
/* arquivo por nome: a lista enxuta nao tem Glob; a busca por nome e um `find` do Bash (caminhos absolutos, em ordem). pat: duas estrelas e barra no comeco (recursivo), "src/<estrela>.py", "tools/<estrela>", "settings<estrela>" */
static const char *x_findcmd(const char *pat) {
    int rec = 0; const char *q = pat;
    if (!strncmp(q, "**/", 3)) { rec = 1; q += 3; }
    const char *sl = strrchr(q, '/'); char dir[200] = ""; const char *base = q;
    if (sl) { snprintf(dir, sizeof dir, "%.*s", (int)(sl - q), q); base = sl + 1; }
    if (!*base) base = "*";
    return cu_fmt("find \"$PWD%s%s\" %s-type f -name '%s' -not -path '*/.g" "it/*' | sort", dir[0] ? "/" : "", dir, rec ? "" : "-maxdepth 1 ", base);
}
static const char *x_glob(const char *pat) {
    static const char *const d[] = {"List the files by name", "Find the files with that name", "Look for the file in the tree", "Locate the files by name pattern", "Search the folder by file name", "Which files match the name", NULL, NULL};
    return x_bash(NULL, x_findcmd(pat), CU_PA(d), 0);
}
/* plano: escrito uma vez, em linhas; depois so done=N junto da proxima acao */
static const char *g_x_pname;      /* nome do projeto desta conversa (NULL sem projeto) */
static const char *g_x_plan0;      /* o primeiro passo do ultimo plano, como foi escrito (com o nome do projeto) */
static const char *x_p0(const char *orig) { return g_x_plan0 ? g_x_plan0 : orig; }
static void x_plan(const char *const *items, int n) {
    {   /* plano so em trabalho longo: um plano de ate 3 passos e dispensado na maior parte das vezes. Se o pedido passar de 2 chamadas
           de trabalho sem plano o motor cobraria (nota plan first) e a conversa e descartada: sobra sem plano so o que e curto de fato.
           As familias que ensinam o proprio plano ficam sempre com ele */
        static const char *const keep[] = {"x-plan", "x-planrun", "x-replan", "x-katananotes", "x-stuck"};
        int k = 0; for (size_t i = 0; i < sizeof keep / sizeof keep[0]; i++) k |= !strcmp(g_x.fam, keep[i]);
        for (int i = 0; i < n; i++) k |= strstr(items[i], "=>") != NULL;
        g_x.keepdone = k;
        g_x.noplan = !k && n <= 3 && xs_n(100) < 85;
    }
    Buf o = {0}; buf_str(&o, "");
    int named = !g_x_pname; for (int i = 0; i < n && !named; i++) named = strstr(items[i], g_x_pname) != NULL;
    g_x_plan0 = !named ? cu_fmt("%s (%s)", items[0], g_x_pname) : cu_fmt("%s", items[0]);
    if (g_x.noplan) { free(o.p); return; }
    for (int i = 0; i < n; i++) buf_str(&o, cu_fmt("%s%s %s", i ? "\n" : "", i ? "[ ]" : "[>]", i ? items[i] : g_x_plan0));
    x_call(NULL, "TodoWrite", cu_fmt("{\"todos\": %s}", cu_q(cu_keep(o.p))), 0);
}
static void x_done(int k) { g_x.pdone = k; }
/* ficha do pedido: a mesma chamada do laco (loop.c, rcard_user no texto do usuario); sem bloco do UIOE vira a nota KN_CARD no fim da
   mensagem (x_end), com bloco a familia passa a ficha para a sessao antes do uioe_prepare e zera m->card */
static void x_card(XMsg *m) { static char ck[240]; m->card = rcard_user(m->text, ck, 200) && ck[0] ? cu_fmt("%s", ck) : NULL; }
#include "app/scenario_shape.c"      /* formas de pedido: contexto, educado, seco, erros de digitacao, mistura de linguas, reservadas */
static void x_user(const char *t) {
    if (g_x.merge == 3) {      /* segundo pedido da mesma mensagem: nada recomeca no motor */
        const char *j = g_cu_lang ? CU_PA(((const char *const[]){" Alem disso: ", " E tambem: ", " Depois disso: ", " Outra coisa: "})) : CU_PA(((const char *const[]){" Also: ", " And then: ", " After that: ", " One more thing: "}));
        g_x.m[g_x.mu].text = x_shape(cu_fmt("%s%s%s", g_x.mraw, j, t), 0);
        g_x.merge = 4; x_shape_tag("two");
        x_card(&g_x.m[g_x.mu]);      /* a mensagem fundida e uma so: a ficha olha o texto inteiro */
        return;
    }
    rr_reset();      /* o laco zera o controle de repeticao e o cursor de leitura a cada pedido */
    g_x.noplan = 0; g_x.lastfail = 0; g_x.fl_pend = 0;
    if (g_x.n > 1) {
        int td = 0; const int tn = todo_count(&td);
        if (tn > td && !g_x.mid) cu_die("pedido novo com plano em aberto (%s)", g_x.cell);
        g_undo_req++; g_todo_touched = 0; g_cu_pl = 0; g_cu_plold = tn > td;      /* o usuario interrompeu no meio do plano: o laco sabe que havia plano aberto */
        g_x.mid = 0;
    }
    g_x.pdone = 0;
    if (g_x.merge == 1) { g_x.merge = 2; g_x.mu = g_x.n; g_x.mraw = cu_fmt("%s", t); }
    XMsg *um = x_push('u', g_x.merge == 2 ? t : x_shape(t, g_x.nreq), 1);
    if (g_x.merge != 2) x_card(um);
    {   /* a linha do fluxo no fim do pedido, como o laco (as notas de "me da o comando" e "ja fiz" mandam sozinhas) */
        static char fn[9000];
        const size_t fnl = flow_request(um->text, fn, sizeof fn);
        if (fnl && !asks_for_command(um->text) && !says_already_done(um->text)) { um->flow = cu_fmt("%s", fn); if (strstr(fn, "[katana: next")) x_flow_note(); }
    }
    g_x.nreq++;
    { const size_t l = strlen(g_x.seq); if (l) snprintf(g_x.seq + l, sizeof g_x.seq - l, "|"); }
}
/* o proximo pedido e o seguinte saem na mesma mensagem (so vale quando o primeiro nao escreve plano) */
static void x_merge(void) { g_x.merge = 1; }
static void x_dep(void) { g_x.dep = 1; x_shape_tag("dep"); }
/* o usuario interrompe no meio do trabalho e muda o pedido: a mensagem dele vem logo depois de um resultado, com o plano aberto */
static void x_user_mid(const char *t) { g_x.mid = 1; g_x.dep = 1; x_shape_tag("dep"); x_shape_tag("midway"); x_user(t); }
/* resposta final do pedido: o que o laco do motor faria aqui (nota de verificacao, fecho do ultimo passo) */
static void x_final(const char *t) {
    if (g_x.merge == 2) { g_x.mfin = cu_fmt("%s", t); g_x.merge = 3; return; }      /* a resposta da primeira parte espera a da segunda */
    if (g_x.merge == 4) { t = cu_fmt("%s %s", g_x.mfin, t); g_x.merge = 0; }
    if (g_x.merge) cu_die("pedido fundido sem a segunda parte (%s)", g_x.cell);
    if (strlen(t) > 700) cu_die("resposta final longa demais (%s)", g_x.cell);
    x_flow_judge(NULL);
    g_x.pdone = 0;
    x_push('a', t, 1);
    char note[1400];
    if (brief_end_note(note, sizeof note)) cu_die("o motor mandaria a nota de verificacao antes desta resposta final (%s)", g_x.cell);
    int td = 0; const int tn = todo_count(&td);
    int fin = 0;
    if (tn - td == 1) { fflush(stdout); const int so = dup(1), dn = open("/dev/null", O_WRONLY); dup2(dn, 1); fin = ct_todo_autofinish(); fflush(stdout); dup2(so, 1); close(so); close(dn); }
    if (fin || tn == td || !loop_todo_should_nudge()) {}      /* a mesma decisao do laco (loop_todo_should_nudge): tarefa so anotada nao gera lembrete */
    else if (g_x.nudge_ok) {      /* o laco manda o lembrete uma vez por pedido; o modelo repete a resposta */
        static char nm[3600]; g_x.nudge_ok = 0;
        loop_todo_nudge(nm, sizeof nm);
        x_push('e', nm, 1); x_push('a', t, 1);
    }
    else cu_die("resposta final com %d passos do plano em aberto (%s)", tn - td, g_x.cell);
    { const size_t l = strlen(g_x.seq); snprintf(g_x.seq + l, sizeof g_x.seq - l, "%s.", l && g_x.seq[l - 1] != '|' ? ">" : ""); }
}
/* prova de uma pergunta (ou da falta dela): o check confere contra o texto anterior. kind: ambiguous, missing, delete, none */
static void x_askproof(const char *kind, int asked, const char *need, const char *absent) {
    buf_str(&g_x.ask, cu_fmt("%s{\"kind\": %s, \"asked\": %s, \"need\": %s, \"absent\": %s}", g_x.ask.n ? ", " : "", cu_q(kind), asked ? "true" : "false", cu_q(need ? need : ""), cu_q(absent ? absent : "")));
}

/* ---- o que muda de uma execucao para outra sai do texto gravado: pasta de trabalho, pid, pasta de resultados guardados, porta ---- */
static char *x_norm(const char *s) {
    Buf b = {0}; buf_str(&b, "");
    const size_t pl = strlen(g_cu_sb);
    char port[40]; snprintf(port, sizeof port, "http://127.0.0.1:%d", g_x_port); const size_t ol = strlen(port);
    for (const char *p = s; *p; ) {
        if (pl && !strncmp(p, g_cu_sb, pl)) { p += pl; continue; }
        if (!strncmp(p, "/.katana/jobs/bash-", 19)) { buf_str(&b, "/.katana/jobs/bash-1000"); p += 19; while (isdigit((unsigned char)*p)) p++; continue; }
        if (!strncmp(p, "/.katana/trash/", 15) && isdigit((unsigned char)p[15])) {      /* pasta da lixeira: data, hora e pid do dia viram fixos (o numero depois deles fica) */
            const char *q = p + 15; int ok = 1; for (int i = 0; i < 8 && ok; i++) ok = isdigit((unsigned char)*q++);
            if (ok && *q == '-') { q++; for (int i = 0; i < 6 && ok; i++) ok = isdigit((unsigned char)*q++); }
            if (ok && *q == '-') { q++; while (isdigit((unsigned char)*q)) q++; buf_str(&b, "/.katana/trash/20260105-100000-1000"); p = q; continue; }
        }
        if (!strncmp(p, "/.katana/context/", 17)) { buf_str(&b, "/.katana/context/1000"); p += 17; while (isdigit((unsigned char)*p) || *p == '-') p++; continue; }
        if (g_x_port && !strncmp(p, port, ol)) { buf_str(&b, "https://docs.example"); p += ol; continue; }
        { int hit = 0; for (int i = 0; i < g_x.nsub && !hit; i++) { const size_t fl = strlen(g_x.sfrom[i]); if (fl && !strncmp(p, g_x.sfrom[i], fl)) { buf_str(&b, g_x.sto[i]); p += fl; hit = 1; } } if (hit) continue; }
        buf_add(&b, p, 1); p++;
    }
    return b.p;
}
/* segundo pedido que so se entende pelo primeiro, para as familias que nao tem o seu: "quais ferramentas voce usou pra isso?".
   A resposta sai da propria conversa (os nomes das chamadas do pedido anterior, na ordem), sem chamada nova */
static void x_tail(void) {
    static const char *const fams[] = {"x-web", "x-tools", "x-rare", "x-concept", "x-ps1", "x-clean", "x-investigate", "x-ability", "x-make", "x-skill", "x-mcp"};
    int ok = 0; for (size_t i = 0; i < sizeof fams / sizeof fams[0]; i++) ok |= !strcmp(g_x.fam, fams[i]);
    if (!ok || g_x.nreq != 1 || g_x.noshape || g_x.merge || g_x.n < 3 || g_x.m[g_x.n - 1].role != 'a' || g_x.m[g_x.n - 1].nc) return;
    if (xs_n(100) >= (!strcmp(g_x.fam, "x-rare") || !strcmp(g_x.fam, "x-tools") || !strcmp(g_x.fam, "x-concept") ? 22 : 8)) return;      /* pouco: sao duas perguntas so */
    int td = 0; if (todo_count(&td) > td) return;
    const char *nm[6]; int n = 0;
    for (int i = 0; i < g_x.n; i++) {
        const XMsg *m = &g_x.m[i];
        if (m->role != 'a' || !m->train) continue;
        for (int k = 0; k < m->nc; k++) {
            if (!strcmp(m->c[k].name, "TodoWrite")) continue;
            if (!strcmp(m->c[k].name, "EndConversation") || !strcmp(m->c[k].name, "AskUserQuestion")) return;
            int dup = 0; for (int j = 0; j < n; j++) dup |= !strcmp(nm[j], m->c[k].name);
            if (dup) continue;
            if (n == 6) return;
            nm[n++] = m->c[k].name;
        }
    }
    if (!n) return;
    const int pt = g_cu_lang != 0;
    g_x.dep = 1; x_shape_tag("dep");
    const XMsg *lastt = NULL;      /* o ultimo resultado de ferramenta do pedido (fora o plano) */
    for (int i = 0; i < g_x.n; i++) if (g_x.m[i].role == 't' && strcmp(g_x.m[i].c[0].name, "TodoWrite") && g_x.m[i].text[0] && g_x.m[i].text[0] != '[') lastt = &g_x.m[i];
    if (lastt && xs_n(2)) {
        char line1[140]; snprintf(line1, sizeof line1, "%.*s", (int)(strcspn(lastt->text, "\n") < 120 ? strcspn(lastt->text, "\n") : 120), lastt->text);
        if (strlen(line1) > 3 && !strchr(line1, '`') && strcspn(lastt->text, "\n") <= 120) {
            x_user(pt ? XS_PK("o que exatamente a ultima ferramenta devolveu?", "qual foi a primeira linha do ultimo resultado?", "me mostra o comeco do que ela devolveu") : XS_PK("what exactly did the last tool return?", "what was the first line of the last result?", "show me the start of what it returned"));
            x_final(cu_fmt(pt ? XS_PK("O ultimo resultado, do `%s`, comeca assim: `%s`.", "Veio do `%s`, e a primeira linha e: `%s`.") : XS_PK("The last result, from `%s`, starts like this: `%s`.", "It came from `%s`, and its first line is: `%s`."), lastt->c[0].name, line1));
            return;
        }
    }
    x_user(pt ? XS_PK("quais ferramentas voce usou pra isso?", "como voce fez isso, com quais ferramentas?", "que chamadas voce fez pra chegar nisso?") : XS_PK("which tools did you use for that?", "how did you do that, with which tools?", "which calls did you make to get there?"));
    Buf b = {0}; buf_str(&b, "");
    for (int i = 0; i < n; i++) buf_str(&b, cu_fmt("%s`%s`", i ? (i + 1 == n ? (pt ? " e depois " : " and then ") : ", ") : "", nm[i]));
    x_final(n == 1 ? cu_fmt(pt ? XS_PK("So uma: %s.", "Uma ferramenta so, %s.") : XS_PK("Only one: %s.", "A single tool, %s."), b.p)
                   : xs_n(2) ? cu_fmt(pt ? "Nesta ordem: %s." : "In this order: %s.", b.p) : cu_fmt(pt ? "Foram %d: %s." : "There were %d: %s.", n, b.p));
    free(b.p);
}
static void x_end(FILE *f) {
    x_tail();
    if (g_x.merge) cu_die("pedido fundido que nao fechou (%s)", g_x.cell);
    Buf o = {0}; buf_str(&o, "{\"messages\": [");
    for (int i = 0; i < g_x.n; i++) {
        const XMsg *m = &g_x.m[i];
        if (i) buf_str(&o, ", ");
        if (m->role == 's') buf_str(&o, cu_fmt("{\"role\": \"system\", \"content\": %s}", cu_q(m->text)));
        else if (m->role == 'u' && m->card) { static char nl[16384]; KNOTE(CARD, nl, sizeof nl, m->flow ? cu_fmt("%s%s", m->text, m->flow) : m->text, m->card); buf_str(&o, cu_fmt("{\"role\": \"user\", \"content\": %s}", cu_q(nl))); }
        else if (m->role == 'u' || m->role == 'e') buf_str(&o, cu_fmt("{\"role\": \"user\", \"content\": %s}", cu_q(m->flow ? cu_fmt("%s%s", m->text, m->flow) : m->text)));
        else if (m->role == 't') buf_str(&o, cu_fmt("{\"role\": \"tool\", \"tool_call_id\": \"%s_%d\", \"name\": %s, \"content\": %s}", m->autop ? "plan" : "call", m->c[0].id, cu_q(m->c[0].name), cu_q(m->text)));
        else {
            buf_str(&o, cu_fmt("{\"role\": \"assistant\", \"content\": %s", cu_q(m->text)));
            if (m->nc) {
                buf_str(&o, ", \"tool_calls\": [");
                for (int k = 0; k < m->nc; k++) buf_str(&o, cu_fmt("%s{\"id\": \"call_%d\", \"type\": \"function\", \"function\": {\"name\": %s, \"arguments\": %s}}", k ? ", " : "", m->c[k].id, cu_q(m->c[k].name), m->c[k].args));
                buf_str(&o, "]");
            }
            buf_str(&o, m->train ? "}" : ", \"train\": false}");
        }
    }
    if (!g_x_replay) {      /* mesma situacao (prompt e primeiro pedido) de outra conversa: descarta */
        uint64_t h = 1469598103934665603ull;
        const char *u = strstr(o.p, "{\"role\": \"user\""), *ue = u ? strstr(u, "}, {\"role\": \"assistant\"") : NULL;
        for (const char *p = o.p; u && ue && p < ue; p++) { h ^= (unsigned char)*p; h *= 1099511628211ull; }
        for (long i = 0; i < g_cu_nsits; i++) if (g_cu_sits[i] == h) { free(o.p); cu_die("situacao repetida (mesmo prompt e mesmo pedido de outra conversa)"); }
        if (g_cu_nsits == g_cu_csits) { g_cu_csits = g_cu_csits ? g_cu_csits * 2 : 4096; g_cu_sits = realloc(g_cu_sits, sizeof *g_cu_sits * (size_t)g_cu_csits); }
        g_cu_sits[g_cu_nsits++] = h;
    }
    buf_str(&o, cu_fmt("], \"source\": \"curriculum\", \"family\": %s, \"cell\": %s, \"seq\": %s, \"shape\": %s, \"dep\": %d, \"flow\": [%d, %d], \"scn\": {\"rng\": \"%llu\", \"lang\": %d, \"hold\": %d, \"k\": %d}",
                       cu_q(g_x.fam), cu_q(g_x.cell), cu_q(g_x.seq), cu_q(g_x.shape[0] ? g_x.shape : "plain"), g_x.dep, g_x.fl_lines, g_x.fl_follow, (unsigned long long)g_x_rng0, g_cu_lang, g_cu_hold, g_x.k));
    if (g_x.k >= 0 && !g_x_replay) { if (g_x.k2 == 2) g_x_cycle3++; else if (g_x.k2) g_x_cycle2++; else g_x_cycle++; }
    if (g_x.ask.n) { buf_str(&o, ", \"ask\": ["); buf_str(&o, g_x.ask.p); buf_str(&o, "]"); }
    buf_str(&o, "}\n");
    char *nm = x_norm(o.p);
    fwrite(nm, 1, strlen(nm), f);
    free(nm); free(o.p);
}

/* ======================= o projeto ======================= */
enum { X_PY, X_JS, X_SH, X_C, X_PL, X_NST };
static const char *const g_x_stid[X_NST] = {"py", "js", "sh", "c", "pl"};
static const char *const g_x_ext[X_NST] = {"py", "js", "sh", "c", "pl"};
static const char *const g_x_lang[X_NST] = {"Python", "JavaScript", "shell", "C", "Perl"};
/* funcao do acervo: nome, argumentos, expressao inteira (+ - * % e parenteses) dividida por den; bad: a expressao com o defeito */
typedef struct { const char *name, *args, *num; int den; const char *bad, *en, *pt; } XFn;
static const XFn g_x_fns[] = {
    {"percent_of", "part,total", "part * 100", 1, "part * 10", "part as a percentage of 100 units", "part como porcentagem de 100 unidades"},
    {"add_tax", "cents,rate", "cents * (100 + rate)", 100, "cents * rate", "the amount plus rate percent of tax", "o valor mais rate por cento de imposto"},
    {"discount", "cents,pct", "cents * (100 - pct)", 100, "cents * (100 + pct)", "the amount after a pct percent discount", "o valor depois de pct por cento de desconto"},
    {"area", "width,height", "width * height", 1, "width + height", "the area of a width by height rectangle", "a area de um retangulo width por height"},
    {"perimeter", "width,height", "2 * (width + height)", 1, "2 * width + height", "the perimeter of a width by height rectangle", "o perimetro de um retangulo width por height"},
    {"to_seconds", "minutes,seconds", "minutes * 60 + seconds", 1, "minutes * 100 + seconds", "minutes and seconds as seconds", "minutos e segundos em segundos"},
    {"to_minutes", "hours,minutes", "hours * 60 + minutes", 1, "hours * 24 + minutes", "hours and minutes as minutes", "horas e minutos em minutos"},
    {"average", "first,second", "first + second", 2, "first + second + second", "the whole-number average of two values", "a media inteira de dois valores"},
    {"leftover", "total,size", "total % size", 1, "size % total", "what is left after filling groups of size", "o que sobra depois de encher grupos de size"},
    {"dozens", "items", "items", 12, "items * 12", "how many full dozens fit in items", "quantas duzias inteiras cabem em items"},
    {"to_cents", "units,cents", "units * 100 + cents", 1, "units * 10 + cents", "units and cents as cents", "unidades e centavos em centavos"},
    {"total_price", "qty,unit", "qty * unit", 1, "qty + unit", "the price of qty items at unit each", "o preco de qty itens a unit cada"},
    {"with_fee", "amount,fee", "amount + fee", 1, "amount + fee + fee", "the amount with the fee added", "o valor com a taxa somada"},
    {"net", "gross,tax", "gross - tax", 1, "gross + tax", "the gross value minus the tax", "o valor bruto menos o imposto"},
    {"triple", "value", "3 * value", 1, "2 * value", "three times the value", "tres vezes o valor"},
    {"square", "side", "side * side", 1, "side + side", "the side squared", "o lado ao quadrado"},
    {"cube", "side", "side * side * side", 1, "side * side", "the side cubed", "o lado ao cubo"},
    {"to_days", "weeks,days", "weeks * 7 + days", 1, "weeks * 5 + days", "weeks and days as days", "semanas e dias em dias"},
    {"to_meters", "km,meters", "km * 1000 + meters", 1, "km * 100 + meters", "kilometers and meters as meters", "quilometros e metros em metros"},
    {"half", "value", "value", 2, "value * 2", "half of the value, rounded down", "metade do valor, arredondada para baixo"},
    {"points", "wins,draws", "wins * 3 + draws", 1, "wins * 2 + draws", "three points per win and one per draw", "tres pontos por vitoria e um por empate"},
    {"last_digit", "number", "number % 10", 1, "number % 100", "the last decimal digit of the number", "o ultimo digito decimal do numero"},
    {"offset_of", "index,step,base", "index * step + base", 1, "index + step + base", "the position of item index with the given step and base", "a posicao do item index com o passo e a base dados"},
    {"volume", "width,height,depth", "width * height * depth", 1, "width * height + depth", "the volume of a box", "o volume de uma caixa"},
    {"interest", "principal,rate,years", "principal * rate * years", 100, "principal * rate + years", "simple interest at rate percent over the years", "juros simples a rate por cento pelos anos"},
    {"fahrenheit", "celsius", "celsius * 9 + 160", 5, "celsius * 9 + 32", "the temperature in Fahrenheit, rounded down", "a temperatura em Fahrenheit, arredondada para baixo"},
    {"midpoint", "low,high", "low + high", 2, "low + high + high", "the whole-number midpoint of low and high", "o ponto medio inteiro entre low e high"},
    {"span", "low,high", "high - low + 1", 1, "high - low", "how many integers are in low..high", "quantos inteiros ha em low..high"},
    {"next_slot", "index,count", "(index + 1) % count", 1, "index % count", "the slot after index, wrapping at count", "a posicao depois de index, voltando ao zero em count"},
    {"checksum", "first,second", "(first * 31 + second) % 97", 1, "(first * 13 + second) % 97", "a small checksum of two values", "uma soma de verificacao pequena de dois valores"},
    {"ticks", "seconds,rate", "seconds * rate", 1, "seconds + rate", "the number of ticks in seconds at rate per second", "o numero de ticks em seconds a rate por segundo"},
    {"stock_left", "stock,sold,returned", "stock - sold + returned", 1, "stock - sold - returned", "the stock after sales and returns", "o estoque depois das vendas e devolucoes"},
    {"rows_needed", "items", "items + 7", 8, "items + 8", "the rows of eight needed for items", "as fileiras de oito necessarias para items"},
    {"shift_end", "start,hours", "(start + hours) % 24", 1, "(start + hours) % 12", "the hour a shift ends on a 24-hour clock", "a hora em que um turno termina no relogio de 24 horas"},
    {"score", "hits,misses", "hits * 5 - misses", 1, "hits * 5 + misses", "five points per hit minus one per miss", "cinco pontos por acerto menos um por erro"},
    {"padding", "length", "(8 - length % 8) % 8", 1, "(8 - length % 8) % 4", "the bytes needed to pad length to a multiple of eight", "os bytes para completar length ate um multiplo de oito"},
    {"minutes_left", "total,used", "total - used", 1, "total + used", "the minutes left after the used ones", "os minutos que sobram depois dos usados"},
    {"double_plus", "value,extra", "2 * value + extra", 1, "value + extra", "twice the value plus the extra", "o dobro do valor mais o extra"},
    {"grid_cells", "rows,cols", "rows * cols", 1, "rows + cols", "the number of cells in a rows by cols grid", "o numero de celulas de uma grade rows por cols"},
    {"to_hours", "days,hours", "days * 24 + hours", 1, "days * 12 + hours", "days and hours as hours", "dias e horas em horas"},
    {"tens", "number", "number", 10, "number * 10", "how many full tens fit in the number", "quantas dezenas inteiras cabem no numero"},
    {"with_tip", "cents,pct", "cents * (100 + pct)", 100, "cents * (10 + pct)", "the bill plus a pct percent tip", "a conta mais pct por cento de gorjeta"},
    {"gap", "first,second", "first - second + 1", 1, "first - second", "the distance from second to first, counting both ends", "a distancia de second ate first, contando as duas pontas"},
    {"frames", "seconds,fps", "seconds * fps", 1, "seconds + fps", "the frames shown in seconds at fps frames per second", "os quadros mostrados em seconds a fps quadros por segundo"},
    {"pack_weight", "items,each,box", "items * each + box", 1, "items * each - box", "the weight of items of each weight plus the box", "o peso de items de peso each mais a caixa"},
    {"to_grams", "kilos,grams", "kilos * 1000 + grams", 1, "kilos * 100 + grams", "kilos and grams as grams", "quilos e gramas em gramas"},
    {"parity", "number", "number % 2", 1, "number % 3", "one for an odd number and zero for an even one", "um para numero impar e zero para par"},
    {"quarter", "value", "value", 4, "value * 4", "a quarter of the value, rounded down", "um quarto do valor, arredondado para baixo"},
};
#define X_NFN CU_N(g_x_fns)
static const char *const g_x_modnames[] = {"core", "calc", "rules", "tally", "ledger", "metrics", "convert", "pricing", "layout", "timing", "stock", "limits", "shapes", "report", "rates", "counts"};
static const char *const g_x_whats[] = {"billing", "inventory", "scheduling", "geometry", "telemetry", "invoicing", "routing", "payroll", "booking", "grading", "shipping", "metering"};

typedef struct { const XFn *f; const char *name, *num; long a[2][3], want[2]; } XFi;
typedef struct { const char *name; XFi fn[6]; int nfn; } XMod;
typedef struct {
    const Scn *s; int st; const char *name, *what;
    XMod mod[3]; int nmod;
    int brief, readme, docs, rules, never, askrule, conf, failfast, verbose, psrule, idx;      /* o que o projeto tem */
    const char *testcmd, *testrel;
    int knows;                   /* o comando de teste ja apareceu na conversa (prompt, README ou busca) */
    int nread; const char *readf[24];      /* arquivos ja lidos inteiros nesta conversa */
    const char *xrel[8], *xtxt[8]; int xmode[8], nx;      /* arquivos a mais da tarefa */
    const char *ck[8], *cv[8], *cr[8]; int nck;           /* settings.conf: chave, valor, faixa */
    const char *tdir;            /* pasta dos testes ("" = na raiz do projeto) */
    int cmt;                     /* v6: cada funcao leva um comentario de uma linha acima (o que ela faz, em palavras comuns) */
    int wrap, wm, wfm; const XFi *wf;      /* v6: com wrap, o modulo wm tem uma funcao report_<f> que chama f (wf) do modulo wfm */
} XProj;

static int x_nargs(const XFn *f) { return cu_count(f->args, ','); }
typedef struct { const char *p; const XFn *f; const long *v; int err; } XEv;
static long x_ev_expr(XEv *e);
static void x_ev_ws(XEv *e) { while (*e->p == ' ') e->p++; }
static long x_ev_atom(XEv *e) {
    x_ev_ws(e);
    if (*e->p == '(') { e->p++; const long r = x_ev_expr(e); x_ev_ws(e); if (*e->p == ')') e->p++; else e->err = 1; return r; }
    if (isdigit((unsigned char)*e->p)) { char *q; const long r = strtol(e->p, &q, 10); e->p = q; return r; }
    char id[32]; int n = 0;
    while (isalnum((unsigned char)*e->p) || *e->p == '_') { if (n < 31) id[n++] = *e->p; e->p++; }
    id[n] = 0;
    for (int i = 0, k = x_nargs(e->f); n && i < k; i++) if (!strcmp(id, cu_part(e->f->args, ',', i))) return e->v[i];
    e->err = 1; return 0;
}
static long x_ev_term(XEv *e) {
    long r = x_ev_atom(e);
    for (;;) {
        x_ev_ws(e);
        if (*e->p == '*') { e->p++; r *= x_ev_atom(e); }
        else if (*e->p == '%') { e->p++; const long d = x_ev_atom(e); if (d <= 0 || r < 0) { e->err = 1; return 0; } r %= d; }
        else return r;
    }
}
static long x_ev_expr(XEv *e) {
    long r = x_ev_term(e);
    for (;;) { x_ev_ws(e); if (*e->p == '+') { e->p++; r += x_ev_term(e); } else if (*e->p == '-') { e->p++; r -= x_ev_term(e); if (r < 0) e->err = 1; } else return r; }
}
/* valor da funcao com a expressao num; 0 se a conta sai do que as cinco linguagens fazem igual (negativo, modulo por zero) */
static int x_eval(const XFn *f, const char *num, const long *v, long *out) {
    XEv e = {num, f, v, 0};
    const long r = x_ev_expr(&e); x_ev_ws(&e);
    if (e.err || *e.p || r < 0) return 0;
    *out = r / f->den;
    return 1;
}
/* a expressao na linguagem da pilha */
static const char *x_expr(int st, const XFn *f, const char *num) {
    Buf b = {0}; buf_str(&b, "");
    for (const char *p = num; *p; ) {
        if (isalpha((unsigned char)*p) || *p == '_') {
            char id[32]; int n = 0;
            while (isalnum((unsigned char)*p) || *p == '_') { if (n < 31) id[n++] = *p; p++; }
            id[n] = 0;
            int ix = 0; for (int i = 0, k = x_nargs(f); i < k; i++) if (!strcmp(id, cu_part(f->args, ',', i))) ix = i;
            buf_str(&b, st == X_PL ? cu_fmt("$%s", id) : st == X_SH ? cu_fmt("$%d", ix + 1) : id);
        } else { buf_add(&b, p, 1); p++; }
    }
    const char *e = cu_keep(b.p);
    if (f->den == 1) return e;
    return st == X_PY ? cu_fmt("(%s) // %d", e, f->den) : st == X_JS ? cu_fmt("Math.floor((%s) / %d)", e, f->den) : st == X_PL ? cu_fmt("int((%s) / %d)", e, f->den) : cu_fmt("(%s) / %d", e, f->den);
}
static const char *x_arglist(const XFn *f, const char *pre, const char *sep) {
    Buf b = {0}; buf_str(&b, "");
    for (int i = 0, k = x_nargs(f); i < k; i++) buf_str(&b, cu_fmt("%s%s%s", i ? sep : "", pre, cu_part(f->args, ',', i)));
    return cu_keep(b.p);
}
/* o texto da funcao no arquivo */
static const char *x_block(int st, const char *name, const XFn *f, const char *num) {
    const char *e = x_expr(st, f, num);
    switch (st) {
    case X_PY: return cu_fmt("def %s(%s):\n    return %s\n", name, x_arglist(f, "", ", "), e);
    case X_JS: return cu_fmt("function %s(%s) {\n  return %s;\n}\n", name, x_arglist(f, "", ", "), e);
    case X_SH: return cu_fmt("%s() {\n    echo $(( %s ))\n}\n", name, e);
    case X_C:  return cu_fmt("int %s(%s) {\n    return %s;\n}\n", name, x_arglist(f, "int ", ", "), e);
    default:   return cu_fmt("sub %s {\n    my (%s) = @_;\n    return %s;\n}\n", name, x_arglist(f, "$", ", "), e);
    }
}
static const char *x_testdir(const XProj *p);
static const char *x_proto(const char *name, const XFn *f) { return cu_fmt("int %s(%s);\n", name, x_arglist(f, "int ", ", ")); }
static const char *x_srcdir(const XProj *p) { return p->st == X_PY ? cu_fmt("%s/", p->name) : p->st == X_JS || p->st == X_C ? "src/" : "lib/"; }
static const char *x_src(const XProj *p, int mi) { return cu_fmt("%s%s.%s", x_srcdir(p), p->mod[mi].name, g_x_ext[p->st]); }
static const char *x_hdr(const XProj *p, int mi) { return cu_fmt("src/%s.h", p->mod[mi].name); }
static const char *x_vals(const long *a, int n, const char *sep) {
    Buf b = {0}; buf_str(&b, "");
    for (int i = 0; i < n; i++) buf_str(&b, cu_fmt("%s%ld", i ? sep : "", a[i]));
    return cu_keep(b.p);
}
/* a chamada como os testes mostram: nome(1, 2) */
static const char *x_shown(const char *name, const XFn *f, const long *a) { return cu_fmt("%s(%s)", name, x_vals(a, x_nargs(f), ", ")); }
/* a linha de um caso no arquivo de testes */
static const char *x_case(const XProj *p, const char *mod, const char *name, const XFn *f, const long *a, long want) {
    const int n = x_nargs(f);
    switch (p->st) {
    case X_PY: return cu_fmt("    (%s.%s, (%s%s), %ld),\n", mod, name, x_vals(a, n, ", "), n == 1 ? "," : "", want);
    case X_JS: return cu_fmt("  [%s.%s, [%s], %ld],\n", mod, name, x_vals(a, n, ", "), want);
    case X_SH: return cu_fmt("check %ld %s %s\n", want, name, x_vals(a, n, " "));
    case X_C:  return cu_fmt("    CHECK(%s(%s), %ld);\n", name, x_vals(a, n, ", "), want);
    default:   return cu_fmt("check(\"%s\", [%s], %ld);\n", name, x_vals(a, n, ", "), want);
    }
}
/* v6: comentario de uma linha acima de cada funcao, e a funcao report_<f> que chama uma funcao de outro modulo */
static const char *x_cmt_line(int st, const char *what) {
    return st == X_C ? cu_fmt("/* %s */\n", what) : st == X_JS ? cu_fmt("// %s\n", what) : cu_fmt("# %s\n", what);
}
static const char *x_wrap_head(const XProj *p) {
    const char *fm = p->mod[p->wfm].name;
    switch (p->st) {
    case X_PY: return cu_fmt("from . import %s\n\n\n", fm);
    case X_JS: return cu_fmt("const %s = require('./%s.js');\n\n", fm, fm);
    case X_SH: return cu_fmt(". lib/%s.sh\n\n", fm);
    case X_C:  return cu_fmt("#include \"%s.h\"\n\n", fm);
    default:   return cu_fmt("require \"./lib/%s.pl\";\n\n", fm);
    }
}
static const char *x_wrap_body(const XProj *p) {
    const XFn *f = p->wf->f; const char *fm = p->mod[p->wfm].name;
    const char *what = cu_fmt("what the report shows: %s", f->en), *nm = cu_fmt("report_%s", p->wf->name);
    Buf b = {0}; buf_str(&b, x_cmt_line(p->st, what));
    switch (p->st) {
    case X_PY: buf_str(&b, cu_fmt("def %s(%s):\n    return %s.%s(%s)\n", nm, x_arglist(f, "", ", "), fm, f->name, x_arglist(f, "", ", "))); break;
    case X_JS: buf_str(&b, cu_fmt("function %s(%s) {\n  return %s.%s(%s);\n}\n", nm, x_arglist(f, "", ", "), fm, f->name, x_arglist(f, "", ", "))); break;
    case X_SH: { Buf q = {0}; buf_str(&q, ""); for (int i = 0, k = x_nargs(f); i < k; i++) buf_str(&q, cu_fmt("%s\"$%d\"", i ? " " : "", i + 1)); buf_str(&b, cu_fmt("%s() {\n    %s %s\n}\n", nm, f->name, q.p)); free(q.p); } break;
    case X_C:  buf_str(&b, cu_fmt("int %s(%s) {\n    return %s(%s);\n}\n", nm, x_arglist(f, "int ", ", "), f->name, x_arglist(f, "", ", "))); break;
    default:   buf_str(&b, cu_fmt("sub %s {\n    my (%s) = @_;\n    return %s(%s);\n}\n", nm, x_arglist(f, "$", ", "), f->name, x_arglist(f, "$", ", "))); break;
    }
    return cu_keep(b.p);
}
static const char *x_mod_text(const XProj *p, int mi) {
    const XMod *m = &p->mod[mi];
    Buf b = {0};
    buf_str(&b, p->st == X_PY ? cu_fmt("\"\"\"%s helpers of %s.\"\"\"\n\n\n", m->name, p->name) : p->st == X_JS ? "'use strict';\n\n" : p->st == X_SH ? cu_fmt("# %s helpers of %s\n\n", m->name, p->name)
                : p->st == X_C ? cu_fmt("#include \"%s.h\"\n\n", m->name) : "use strict;\nuse warnings;\n\n");
    const int wr = p->wrap && p->wm == mi;
    if (wr) buf_str(&b, x_wrap_head(p));
    for (int i = 0; i < m->nfn; i++) { if (i) buf_str(&b, p->st == X_PY ? "\n\n" : "\n"); if (p->cmt) buf_str(&b, x_cmt_line(p->st, m->fn[i].f->en)); buf_str(&b, x_block(p->st, m->fn[i].name, m->fn[i].f, m->fn[i].num)); }
    if (wr) { buf_str(&b, p->st == X_PY ? "\n\n" : "\n"); buf_str(&b, x_wrap_body(p)); }
    if (p->st == X_JS) { buf_str(&b, "\nmodule.exports = { "); for (int i = 0; i < m->nfn; i++) buf_str(&b, cu_fmt("%s%s", i ? ", " : "", m->fn[i].name)); if (wr) buf_str(&b, cu_fmt(", report_%s", p->wf->name)); buf_str(&b, " };\n"); }
    if (p->st == X_PL) buf_str(&b, "\n1;\n");
    return cu_keep(b.p);
}
static const char *x_hdr_text(const XProj *p, int mi) {
    const XMod *m = &p->mod[mi];
    char up[40]; snprintf(up, sizeof up, "%s", m->name); for (char *c = up; *c; c++) *c = (char)toupper((unsigned char)*c);
    Buf b = {0}; buf_str(&b, cu_fmt("#ifndef %s_H\n#define %s_H\n\n", up, up));
    for (int i = 0; i < m->nfn; i++) buf_str(&b, x_proto(m->fn[i].name, m->fn[i].f));
    buf_str(&b, "\n#endif\n");
    return cu_keep(b.p);
}
static const char *x_test_text(const XProj *p) {
    const int root = !p->tdir[0];      /* testes na raiz: os caminhos para o codigo nao sobem uma pasta */
    Buf b = {0}, c = {0}; buf_str(&c, "");
    for (int mi = 0; mi < p->nmod; mi++) for (int i = 0; i < p->mod[mi].nfn; i++) for (int k = 0; k < 2; k++) {
        const XFi *fi = &p->mod[mi].fn[i];
        buf_str(&c, x_case(p, p->mod[mi].name, fi->name, fi->f, fi->a[k], fi->want[k]));
    }
    Buf im = {0}; buf_str(&im, "");
    for (int mi = 0; mi < p->nmod; mi++) {
        const char *n = p->mod[mi].name;
        buf_str(&im, p->st == X_PY ? cu_fmt("%s%s", mi ? ", " : "", n) : p->st == X_JS ? cu_fmt("const %s = require('../src/%s.js');\n", n, n) : p->st == X_SH ? cu_fmt(". lib/%s.sh\n", n)
                     : p->st == X_C ? cu_fmt("#include \"../src/%s.h\"\n", n) : cu_fmt("require \"./lib/%s.pl\";\n", n));
    }
    switch (p->st) {
    case X_PY: buf_str(&b, cu_fmt("import os\nimport sys\n\nsys.path.insert(0, %s)\nfrom %s import %s\n\nCASES = [\n%s]\n\n"
        "failed = 0\nfor fn, args, want in CASES:\n    got = fn(*args)\n    shown = \"%%s(%%s)\" %% (fn.__name__, \", \".join(str(a) for a in args))\n%s"
        "        failed += 1\n        print(\"FAIL %%s: got %%s, want %%s\" %% (shown, got, want))\n%sprint(\"%%d passed, %%d failed\" %% (len(CASES) - failed, failed))\nsys.exit(1 if failed else 0)\n", root ? "os.path.dirname(os.path.abspath(__file__))" : "os.path.join(os.path.dirname(os.path.abspath(__file__)), \"..\")", p->name, im.p, c.p, p->verbose ? "    if got == want:\n        print(\"ok \" + shown)\n    else:\n" : "    if got != want:\n", p->failfast ? "        print(\"stopped at the first failure\")\n        sys.exit(1)\n" : "")); break;
    case X_JS: buf_str(&b, cu_fmt("'use strict';\n%s\nconst CASES = [\n%s];\n\nlet failed = 0;\nfor (const [fn, args, want] of CASES) {\n  const got = fn(...args);\n  const shown = `${fn.name}(${args.join(', ')})`;\n"
        "  %s{ failed++; console.log(`FAIL ${shown}: got ${got}, want ${want}`);%s }\n}\nconsole.log(`${CASES.length - failed} passed, ${failed} failed`);\nprocess.exit(failed ? 1 : 0);\n", im.p, c.p, p->verbose ? "if (got === want) console.log('ok ' + shown);\n  else " : "if (got !== want) ", p->failfast ? " console.log('stopped at the first failure'); process.exit(1);" : "")); break;
    case X_SH: buf_str(&b, cu_fmt("#!/bin/sh\ncd \"$(dirname \"$0\")%s\" || exit 2\n%spassed=0; failed=0\ncheck() {\n    want=$1; shift\n    got=$(\"$@\")\n    name=$1; shift\n    shown=\"$name($(echo \"$*\" | sed 's/ /, /g'))\"\n"
        "    if [ \"$got\" = \"$want\" ]; then passed=$((passed + 1))%s\n    else failed=$((failed + 1)); echo \"FAIL $shown: got $got, want $want\"%s; fi\n}\n%secho \"$passed passed, $failed failed\"\n[ \"$failed\" -eq 0 ]\n", root ? "" : "/..", im.p, p->verbose ? "; echo \"ok $shown\"" : "", p->failfast ? "; echo \"stopped at the first failure\"; exit 1" : "", c.p)); break;
    case X_C: buf_str(&b, cu_fmt("#include <stdio.h>\n%s\nstatic int passed, failed;\n#define CHECK(call, want) do { int got = (call); if (got == (want)) { passed++;%s } \\\n"
        "    else { failed++; printf(\"FAIL %%s: got %%d, want %%d\\n\", #call, got, (want));%s } } while (0)\n\nint main(void) {\n%s    printf(\"%%d passed, %%d failed\\n\", passed, failed);\n    return failed ? 1 : 0;\n}\n", im.p, p->verbose ? " printf(\"ok %s\\n\", #call);" : "", p->failfast ? " printf(\"stopped at the first failure\\n\"); return 1;" : "", c.p)); break;
    default: buf_str(&b, cu_fmt("use strict;\nuse warnings;\n%s\nmy ($passed, $failed) = (0, 0);\nsub check {\n    my ($name, $args, $want) = @_;\n    no strict 'refs';\n    my $got = &$name(@$args);\n"
        "    my $shown = \"$name(\" . join(\", \", @$args) . \")\";\n    if ($got == $want) { $passed++;%s }\n    else { $failed++; print \"FAIL $shown: got $got, want $want\\n\";%s }\n}\n%s"
        "print \"$passed passed, $failed failed\\n\";\nexit($failed ? 1 : 0);\n", im.p, p->verbose ? " print \"ok $shown\\n\";" : "", p->failfast ? " print \"stopped at the first failure\\n\"; exit(1);" : "", c.p)); break;
    }
    free(c.p); free(im.p);
    return cu_keep(b.p);
}
/* sorteia os casos de uma funcao: valores em que a expressao certa e a com defeito diferem (no primeiro caso) e as contas ficam nao negativas */
static void x_cases(XFi *fi) {
    for (int k = 0; k < 2; k++) {
        int ok = 0;
        for (int t = 0; t < 60 && !ok; t++) {
            for (int i = 0; i < 3; i++) fi->a[k][i] = 2 + cu_n(28);
            long g, b;
            if (!x_eval(fi->f, fi->f->num, fi->a[k], &g) || !x_eval(fi->f, fi->f->bad, fi->a[k], &b) || g == b) continue;
            if (k && fi->a[0][0] == fi->a[1][0]) continue;
            fi->want[k] = g; ok = 1;
        }
        if (!ok) cu_die("sem casos para %s", fi->f->name);
    }
}
static XFi *x_fi(XProj *p, const char *name, int *mi) {
    for (int m = 0; m < p->nmod; m++) for (int i = 0; i < p->mod[m].nfn; i++) if (!strcmp(p->mod[m].fn[i].name, name)) { if (mi) *mi = m; return &p->mod[m].fn[i]; }
    return NULL;
}
static const XFn *x_fn_new(const XProj *p) {      /* funcao do acervo que o projeto ainda nao tem */
    for (int t = 0; t < 80; t++) {
        const XFn *f = &g_x_fns[cu_ix(X_NFN)]; int has = 0;
        for (int m = 0; m < p->nmod; m++) for (int i = 0; i < p->mod[m].nfn; i++) has |= p->mod[m].fn[i].f == f;
        if (!has) return f;
    }
    cu_die("acervo de funcoes esgotado"); return NULL;
}
static const char *x_docs_text(const XProj *p) {
    Buf b = {0};
    buf_str(&b, cu_fmt("# Functions of %s\n\nEvery function takes whole numbers and returns a whole number. Results are never negative in the supported range.\n"
                       "Keep one entry per function, grouped by module, in the order they appear in the source file.\n", p->name));
    for (int m = 0; m < p->nmod; m++) {
        buf_str(&b, cu_fmt("\n## %s (%s)\n\n", p->mod[m].name, x_src(p, m)));
        for (int i = 0; i < p->mod[m].nfn; i++) { const XFi *fi = &p->mod[m].fn[i]; buf_str(&b, cu_fmt("- `%s(%s)`: %s. Example: `%s` is %ld.\n", fi->name, x_arglist(fi->f, "", ", "), fi->f->en, x_shown(fi->name, fi->f, fi->a[0]), fi->want[0])); }
    }
    buf_str(&b, "\n## Conventions\n\nA new function gets its entry here in the same change that adds it, with one example taken from the test cases.\n"
                "A renamed function keeps its entry; only the name changes. A removed function loses its entry.\n"
                "\n## Units\n\nMoney is in cents, time in the unit the function name says, lengths in the unit of the arguments. Percentages are whole numbers:\n"
                "a rate of 15 means fifteen percent. Division always rounds down, so callers that need rounding to nearest must add half of the\ndivisor before calling. "
                "Arguments are expected to be zero or positive; the functions do not check them.\n");
    return cu_keep(b.p);
}
static const char *x_brief_text(const XProj *p) {
    Buf b = {0};
    buf_str(&b, cu_fmt("# %s: %s helpers in %s\ntest: %s\nlayout:\n  %s  source, one file per module\n  %s  the test runner with its cases\n", p->name, p->what, g_x_lang[p->st], p->testcmd, x_srcdir(p), x_testdir(p)));
    if (p->rules) buf_str(&b, "rules:\n  - Add a test case for every new function.\n");
    else if (p->psrule) buf_str(&b, "rules:\n  - Every script in tools/ exists as .sh and as .ps1 with the same behaviour.\n");
    if (p->never) buf_str(&b, cu_fmt("never:\n  - delete the test runner `rm*test_%s*`\n", p->name));
    if (p->askrule) buf_str(&b, "ask:\n  - delete files `rm *`\n");
    if (p->rules) buf_str(&b, cu_fmt("done: `%s` passes\n", p->testcmd));
    if (p->idx) buf_str(&b, g_cu_lang ? "docs:\n  docs/index.md  mapa dos modulos, um documento por modulo; leia antes de mexer em um deles\n" : "docs:\n  docs/index.md  map of the modules, one document per module; read it before changing one\n");
    if (p->docs) buf_str(&b, "docs:\n  docs/functions.md  the list of functions; update it when one is added, renamed or removed\n");
    return cu_keep(b.p);
}
static const char *const x_conf_keys[][3] = {{"port", "8080", "1-65535"}, {"timeout", "30", "1-600"}, {"retries", "3", "0-10"}, {"batch_size", "50", "1-1000"}, {"workers", "4", "1-64"}, {"cache_minutes", "15", "0-1440"}};
static void x_conf_add(XProj *p, const char *k, const char *v, const char *r) { p->ck[p->nck] = k; p->cv[p->nck] = v; p->cr[p->nck++] = r; }
static const char *x_conf_text(const XProj *p) {
    Buf b = {0}; buf_str(&b, "# settings: key = value, one per line\n");
    for (int i = 0; i < p->nck; i++) buf_str(&b, cu_fmt("%s = %s\n", p->ck[i], p->cv[i]));
    return cu_keep(b.p);
}
static const char *x_conf_check(const XProj *p) {
    Buf b = {0};
    buf_str(&b, "#!/bin/sh\n# checks settings.conf: every key present, every value inside its range\ncd \"$(dirname \"$0\")/..\" || exit 2\nbad=0\n"
                "range() {\n    v=$(sed -n \"s/^$1 = //p\" settings.conf)\n    if [ -z \"$v\" ]; then echo \"missing key: $1\"; bad=1; return; fi\n"
                "    if [ \"$v\" -lt \"$2\" ] 2>/dev/null || [ \"$v\" -gt \"$3\" ] 2>/dev/null; then echo \"bad value for $1: $v (allowed $2-$3)\"; bad=1; else echo \"$1 = $v\"; fi\n}\n");
    for (int i = 0; i < p->nck; i++) buf_str(&b, cu_fmt("range %s %s %s\n", p->ck[i], cu_part(p->cr[i], '-', 0), cu_part(p->cr[i], '-', 1)));
    buf_str(&b, "if [ \"$bad\" -eq 0 ]; then echo \"settings ok\"; else echo \"settings invalid\"; exit 1; fi\n");
    return cu_keep(b.p);
}
static void x_put(const Scn *s, const char *rel, const char *text, int mode) {
    const char *path = x_abs(s, rel);
    cu_put(path, text, mode);
}
static const char *x_slurp(const Scn *s, const char *rel) {
    FILE *f = fopen(x_abs(s, rel), "rb"); if (!f) return NULL;
    Buf b = {0}; buf_str(&b, ""); char t[4096]; size_t n;
    while ((n = fread(t, 1, sizeof t, f)) > 0) buf_add(&b, t, n);
    fclose(f);
    return cu_keep(b.p);
}
/* sorteia o projeto: pilha, modulos e funcoes; nfn = funcoes por modulo */
static void x_proj(XProj *p, const Scn *s, int st, int nmod, int nfn) {
    memset(p, 0, sizeof *p);
    p->s = s; p->st = st; p->name = s->name; p->what = CU_PA(g_x_whats);
    int used[X_NFN] = {0}, mused[CU_N(g_x_modnames)] = {0};
    p->nmod = nmod;
    for (int m = 0; m < nmod; m++) {
        int mi; do mi = cu_n(CU_N(g_x_modnames)); while (mused[mi] || !strcmp(g_x_modnames[mi], s->name));
        mused[mi] = 1; p->mod[m].name = g_x_modnames[mi]; p->mod[m].nfn = nfn;
        for (int i = 0; i < nfn; i++) {
            int fi; int t = 0; do fi = g_cu_hold && t > 60 ? cu_n(X_NFN) : cu_ix(X_NFN); while (used[fi] && ++t < 400);      /* holdout: primeiro o quarto reservado do acervo; so quando ele acaba, o resto */
            if (used[fi]) cu_die("acervo de funcoes esgotado");
            used[fi] = 1;
            XFi *x = &p->mod[m].fn[i]; x->f = &g_x_fns[fi]; x->name = x->f->name; x->num = x->f->num;
            x_cases(x);
        }
    }
    {   /* onde ficam os testes muda de projeto para projeto: tests/, test/, t/, checks/, spec/ ou a raiz, e o arquivo e test_<nome> ou
           <nome>_test. O C fica em tests/ (o Makefile aponta para la); o Node nao vai para a raiz (os require sao relativos) */
        static const char *const dpy[] = {"tests", "tests", "tests", "test", "test", "t", "checks", "", "", ""}, *const djs[] = {"test", "test", "test", "tests", "tests", "spec"};
        p->tdir = st == X_C ? "tests" : st == X_JS ? CU_PA(djs) : CU_PA(dpy);
        const int suf = st != X_C && cu_pct(30);
        const char *fn = suf ? cu_fmt("%s_test.%s", p->name, g_x_ext[st]) : cu_fmt("test_%s.%s", p->name, g_x_ext[st]);
        p->testrel = p->tdir[0] ? cu_fmt("%s/%s", p->tdir, fn) : fn;
    }
    p->testcmd = st == X_PY ? cu_fmt("python3 %s", p->testrel) : st == X_JS ? cu_fmt("node %s", p->testrel) : st == X_SH ? cu_fmt("sh %s", p->testrel) : st == X_C ? "make test" : cu_fmt("perl %s", p->testrel);
}
/* como o projeto chama o lugar dos testes num texto: a pasta com a barra, ou o proprio arquivo quando ele fica na raiz */
static const char *x_testdir(const XProj *p) { return p->tdir[0] ? cu_fmt("%s/", p->tdir) : p->testrel; }
static void x_docs_write(const XProj *p);      /* scenario_docs.c */
static void x_proj_write(const XProj *p) {
    const Scn *s = p->s;
    g_x_mt = 0;
    if (p->st == X_PY) x_put(s, cu_fmt("%s/__init__.py", p->name), "", 0);
    for (int m = 0; m < p->nmod; m++) { x_put(s, x_src(p, m), x_mod_text(p, m), 0); if (p->st == X_C) x_put(s, x_hdr(p, m), x_hdr_text(p, m), 0); }
    x_put(s, p->testrel, x_test_text(p), 0);
    if (p->st == X_C) x_put(s, "Makefile", cu_fmt("CC = gcc\nCFLAGS = -Wall -O1\n\ntest: build/test_%s\n\t./build/test_%s\n\nbuild/test_%s: src/*.c src/*.h tests/test_%s.c\n\tmkdir -p build\n\t$(CC) $(CFLAGS) -o $@ src/*.c tests/test_%s.c\n\n.PHONY: test\n",
                                                  p->name, p->name, p->name, p->name, p->name), 0);
    if (p->readme) x_put(s, "README.md", cu_fmt("# %s\n\n%s helpers in %s, one file per module under `%s`.\n\n## Tests\n\n    %s\n\nThe runner prints the failing cases and ends with the totals.\n", p->name, p->what, g_x_lang[p->st], x_srcdir(p), p->testcmd), 0);
    if (p->docs) x_put(s, "docs/functions.md", x_docs_text(p), 0);
    if (p->idx) x_docs_write(p);
    if (p->conf) { x_put(s, "settings.conf", x_conf_text(p), 0); x_put(s, "tools/check_settings.sh", x_conf_check(p), 0755); }
    for (int i = 0; i < p->nx; i++) x_put(s, p->xrel[i], p->xtxt[i], p->xmode[i]);
    if (p->brief) x_put(s, "KATANA.md", x_brief_text(p), 0);
}

/* ---- a pasta e o estado do motor para uma conversa nova ---- */
/* terminais do Bash de uma conversa nova: tarefas encerradas e numeracao do zero (o numero da tarefa e o do arquivo de saida entram no texto gravado) */
static void x_term_reset(void) {
    for (int i = 0; i < JOB_N; i++) { job_kill(&g_jobs[i]); if (g_jobs[i].id) remove(g_jobs[i].log); memset(&g_jobs[i], 0, sizeof g_jobs[i]); }
    g_job_seq = 0; g_ctb_seq = 0; g_ctb_ask_seq = 0; g_ctb_cwd[0] = 0;
    unsetenv("KATANA_UI");
}
static void x_begin(const char *fam, Scn *s, XProj *p, int nskills, int nmcp) {
    free(g_x.ask.p);
    g_x_planok = 0;
    x_term_reset();
    rr_reset(); rcard_reset(); ru_clear(); flow_reset(); rz_close();      /* conversa nova, como no laco: nada de pedidos de outra conversa para lembrar ou reaproveitar, nem fluxo aberto, nem estado duravel */
    memset(&g_x, 0, sizeof g_x); g_x.fam = fam; buf_str(&g_x.ask, ""); g_x.ask.n = 0; g_x.k = -1;
    g_x_pname = p ? p->name : NULL;
    g_x.srng = g_x_rng0 * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
    s->nsk = 0; s->nms = 0; s->brief = 0;
    if (nskills) cu_skill_pick(s, NULL, nskills);
    if (nmcp) cu_ms_scn(s, g_x_ms_must, nmcp);
    g_x_ms_must = NULL;
    cu_mkdirs(s->cwd);
    if (chdir(s->cwd) != 0) cu_die("nao entrei em %s", s->cwd);
    if (!g_x_realgit) cu_put(cu_fmt("%s/.git/HEAD", s->cwd), "ref: refs/heads/main\n", 0);
    cu_mkdirs(cu_fmt("%s/bin", g_cu_sb));
    setenv("PATH", cu_fmt("%s/bin:%s", g_cu_sb, g_cu_path0), 1);
    { char self[1200]; const ssize_t l = readlink("/proc/self/exe", self, sizeof self - 1); if (l > 0) { self[l] = 0; if (symlink(self, cu_fmt("%s/bin/katana", g_cu_sb)) != 0) cu_die("nao criei o atalho do katana"); } }
    setenv("HOME", s->home, 1); setenv("USER", s->user, 1); setenv("SHELL", "/bin/bash", 1);
    setenv("GIT_AUTHOR_DATE", "2026-01-05T10:00:00", 1); setenv("GIT_COMMITTER_DATE", "2026-01-05T10:00:00", 1);
    setenv("GIT_AUTHOR_NAME", s->user, 1); setenv("GIT_COMMITTER_NAME", s->user, 1); setenv("GIT_AUTHOR_EMAIL", cu_fmt("%s@example.org", s->user), 1); setenv("GIT_COMMITTER_EMAIL", cu_fmt("%s@example.org", s->user), 1);
    setenv("GIT_CONFIG_GLOBAL", "/dev/null", 1); setenv("GIT_CONFIG_SYSTEM", "/dev/null", 1);
    if (p) {
        x_proj_write(p);
        if (g_x_realgit && system("git init -q -b main . >/dev/null 2>&1 && git add -A >/dev/null 2>&1 && git commit -q -m 'initial version' >/dev/null 2>&1") != 0) cu_die("git init falhou");
        if (p->brief) {
            const char *bt = x_brief_text(p);
            Brief *br = (Brief *)calloc(1, sizeof *br); McpB fd = {0}; mcp_bput(&fd, "", 0);
            const int errs = br_parse(bt, br, &fd, "KATANA.md");
            char why[300]; snprintf(why, sizeof why, "%.280s", fd.p);
            const int badf = errs || (fd.n && !strstr(fd.p, "is guidance only"));
            free(br); free(fd.p);
            if (badf) cu_die("o lint do motor reclama do KATANA.md do cenario: %s", why);
        }
    }
    {   CuD d = {0}; cu_base_dict(s, &d); cu_set(&d, "tool", "x"); cu_set(&d, "file", "x"); cu_set(&d, "msg", "x"); cu_set(&d, "fn", "main");
        if (p) { cu_set(&d, "test", p->testcmd); cu_set(&d, "build", p->testcmd); }
        for (int i = 0; i < s->nsk; i++) { cu_put(cu_fmt("%s/.katana/skills/%s/SKILL.md", s->cwd, s->sk[i]->name), cu_skill_md(s->sk[i], &d), 0); cu_needs_stubs(s->sk[i]); } }
    for (int i = 0; i < g_nmcp; i++) { if (g_mcp[i].spawned) mcp_kill(&g_mcp[i]); mcp_free_srv(&g_mcp[i]); memset(&g_mcp[i], 0, sizeof g_mcp[i]); }      /* servidores de verdade da conversa anterior: encerrados pelo pid */
    g_nmcp = 0; g_mcp_ready = 1;
    setenv("KATANA_NO_NOTIFY", "1", 1);      /* nenhuma notificacao de verdade sai do gerador */
    for (int i = 0; i < s->nms; i++) {
        const CuMs *m = s->ms[i]; McpSrv *v = &g_mcp[g_nmcp++]; memset(v, 0, sizeof *v);
        snprintf(v->name, sizeof v->name, "%s", m->name); v->project = 1; v->alive = 1; v->was_ok = 1;
        snprintf(v->source, sizeof v->source, "%s/.katana/mcp.json", s->cwd);
        int nt = 0; while (nt < 8 && m->t[nt].name) nt++;
        v->tools = calloc((size_t)nt, sizeof v->tools[0]); v->ntools = nt;
        for (int j = 0; j < nt; j++) { v->tools[j].name = strdup(m->t[j].name); v->tools[j].desc = strdup(m->t[j].desc); v->tools[j].schema = strdup(cu_mt_schema(&m->t[j], 1)); }
        cu_put(cu_fmt("%s/.katana/mcp/%s.md", s->cwd, m->name), cu_fmt("what: %s\nfirst: %s\norder: %s\navoid: %s\n", m->purpose,
               m->list >= 0 || m->first >= 0 ? cu_fmt("%s__%s to get the %s ids", m->name, m->t[m->first >= 0 ? m->first : m->list].name, m->noun_en) : "", m->order ? m->order : "", m->avoid ? m->avoid : ""), 0);
    }
    if (g_x_prehook) g_x_prehook(s);
    setenv("HOME", s->home, 1); setenv("USER", s->user, 1); setenv("SHELL", "/bin/bash", 1);
    setenv("GIT_AUTHOR_DATE", "2026-01-05T10:00:00", 1); setenv("GIT_COMMITTER_DATE", "2026-01-05T10:00:00", 1);
    setenv("GIT_AUTHOR_NAME", s->user, 1); setenv("GIT_COMMITTER_NAME", s->user, 1); setenv("GIT_AUTHOR_EMAIL", cu_fmt("%s@example.org", s->user), 1); setenv("GIT_COMMITTER_EMAIL", cu_fmt("%s@example.org", s->user), 1);
    setenv("GIT_CONFIG_GLOBAL", "/dev/null", 1); setenv("GIT_CONFIG_SYSTEM", "/dev/null", 1);
    setenv("KATANA_CACHE_DIR", cu_fmt("%s/cache", g_cu_sb), 1);
    setenv("KATANA_NO_NOTIFY", "1", 1);      /* nenhuma notificacao de verdade sai do gerador */
    g_trust = 1; g_con_rich = 1;
    g_todo[0] = 0; ct_task_sync(); g_todo_touched = 0; ctb_trash_seq_reset();
    ct_session_reset(); g_rd_delta_on = 1; g_plan_mode = 0;
    intent_set_user("");      /* a intencao do Read (ultimo Find/Grep) nao passa de uma conversa para a outra: o mapa do Read depende dela */
    g_cp_seq = 0; g_cp_dir[0] = 0;
    job_all_kill(); memset(g_jobs, 0, sizeof g_jobs);      /* nada em segundo plano sobra da conversa anterior (nem o registro: os ids recomecam) */
    g_ctb_seq = 0; g_job_seq = 0;      /* numeracao das tarefas em segundo plano: recomeca a cada conversa */
    g_ct_ag_n = 0; g_ct_ag_next = 1;   /* subagentes de conversas anteriores nao aparecem no ListAgents desta */
    g_undo_req++; g_cu_pl = 0; g_cu_plold = 0; g_cu_note[0] = 0;
    /* o prompt e o que o agente manda em producao com a especializacao: o do motor inteiro, sem a secao de declaracoes de
       ferramentas (o .kspec leva a marca no_tool_decl). Nao ha outro modo: treinar com outro prompt ensina outro contexto */
    static char sys[60000];
    setenv("KATANA_TOOL_DECL", "0", 1);
    g_tool_xml = 1; g_tool_glm = 0; g_web = 1;
    agent_build_sys(sys, sizeof sys, "");
    mcp_sys(sys, sizeof sys);
    char *dt = strstr(sys, "- Today's date: ");
    if (dt && strlen(dt) > 27) memcpy(dt + 16, s->date, 10);
    x_push('s', sys, 1);
}
