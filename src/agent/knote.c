/* knote: o unico lugar por onde as notas `[katana: ...]` que o motor acrescenta ao que o modelo le sao emitidas, e o unico lugar que
 * escapa um `[katana` vindo de fora (shell, web, MCP). O texto de cada nota mora so na tabela KN_TAB (macros KNF_*): quem emite chama
 * KNOTE(tipo, saida, capacidade, argumentos...). O curriculo (src/app/scenario*.c, curriculum.c) e o gerador conferem esses textos
 * literalmente: mudar uma palavra aqui muda os exemplos de treino quando o v8 for gerado; a lista de quem depende do texto esta em
 * docs/katana-notes.md (secao 2.4).
 *
 * O tipo diz a classe da nota (ORDEM manda o modelo fazer algo; INFO conta um fato; ESTADO conta o que o usuario fez), onde ela entra
 * (RESULT = fim de um resultado de ferramenta, REQUEST = fim do pedido do usuario, TURN = turno proprio) e se entra no orcamento.
 * Quem escreve em uma saida que ja tem texto passa `out + n, cap - n`; knote nunca apaga o que veio antes.
 * Regra do arnes (docs/harness.md): dentro de um resultado de ferramenta so entra INFO (truncamento, erro, repeticao, o que a leitura
 * deixou de fora); o que o motor sabe sobre o pedido vai num bloco unico no fim da mensagem do usuario (agent/reqctx.c), rotulado como
 * informacao; ORDEM so em turno proprio (TURN: resposta final que faltou, verificacao que nao rodou, lista em aberto, resumo). */

typedef enum {
    KN_REPEAT1, KN_REPEATN,                /* R1, R2: chamada identica que ja deu certo (2a vez; 3a em diante) */
    KN_SAME_RESULT,                        /* R3: mesma chamada, mesmo resultado */
    KN_ROUNDS,                             /* R6: ultima rodada de ferramentas do pedido */
    KN_TODO_OPEN,                          /* T1: o modelo parou com passos em aberto (turno proprio) */
    KN_LINKS,                              /* R10: arquivos ligados ainda nao lidos (grafo do Find) */
    KN_READ_CURSOR,                        /* R12: Read continua de onde o anterior parou */
    KN_READ_SEEN, KN_READ_SEEN_ALL,        /* R12b: faixa pedida quase toda ja entregue (offset deslocado): segue do primeiro trecho novo / nada novo */
    KN_READ_MAPPED, KN_READ_SEQ,                           /* R12d: fatias em ordem do mesmo arquivo: nota curta manda ir ao ponto exato */
    KN_READ_MANY,                          /* R12c: muitas leituras do mesmo arquivo neste pedido */
    KN_READ_MAP, KN_READ_MAP_HIT,          /* R11: mapa de arquivo grande (sem e com trechos que casam com o pedido) */
    KN_STORED_ALL, KN_STORED_SAME,         /* R13, R15: leitura ja feita, nota guardada no lugar */
    KN_CONDENSED_LINES, KN_CONDENSED_OUT,  /* R14: nota condensada de um trecho de arquivo / da saida de uma ferramenta */
    KN_STORED_PRE,                         /* R16: notas dos trechos lidos antes, na frente dos proximos */
    KN_REMOVED,                            /* R17: resultado tirado do contexto */
    KN_COMPACT,                            /* T4: pedido de resumo (nao e nota; fora do orcamento) */
    KN_SUB_ROUNDS,                         /* T5: subagente sem rodadas */
    KN_CUT,                                /* R18: mensagem de canal cortada */
    KN_PLACE,                              /* Q1: pasta citada que nao existe da pasta de trabalho; so sai SEM bloco do UIOE (com bloco: `Question understood as` e `Next` dizem o caminho) */
    KN_DOCS,                               /* Q2: cabecalho dos trechos de documentos escolhidos pelo motor; com bloco do UIOE o cabecalho nao vai (as linhas entram em `Evidence`) */
    KN_FINISH_TEST, KN_FINISH_DONE,        /* T3: antes de encerrar, a verificacao do projeto nao rodou depois das mudancas (uma vez por pedido) */
    KN_REUSE,                              /* R21: chamada de leitura identica a uma de um pedido anterior desta conversa, resultado ainda no contexto (agent/reuse.c; KATANA_REUSE=0 desliga) */
    KN_RESUME,                             /* F4: o bloco de reentrada (agent/resume_note.c, docs/flow-resume.md); fim do pedido que segue a reentrada */
    KN_FINAL_ANSWER,                       /* R23: o pedido ia acabar sem resposta em texto; turno final so de texto (N11, loop.c) */
    KN_PLAN_REPEAT,                        /* R24: a lista foi reenviada sem mudanca duas vezes seguidas; o proximo turno e so texto (N11) */
    KN_PLAN_RUN, KN_PLAN_DONE, KN_PLAN_FAIL,   /* R22: passos do plano com chamada de leitura rodados sem rodada do modelo (tools/tasks.c, pr_after): parou num passo / todos feitos / falhou */
    KN_COUNT
} KnKind;

enum { KN_ORDER = 1, KN_INFO = 2, KN_STATE = 3 };          /* classe */
enum { KN_RESULT = 1, KN_REQUEST = 2, KN_TURN = 3 };       /* onde entra */
enum { KN_BUDGET = 1 };                                    /* flag: conta no orcamento (so INFO e recusada; ORDEM nunca e) */

/* Textos. Cada macro e o formato printf da nota, byte a byte como o modelo a le. */
/* R1 e R2: o resultado antigo pode ter sido tirado do contexto (R17); o texto nao promete que ele esta la */
#define KNF_REPEAT1 "[katana: not run: the same call as step %d of this request, which succeeded; its result is above in this conversation, or listed there as removed to save context.]"
#define KNF_REPEATN "[katana: not run: this exact call was made for the %d%s time (first at step %d of this request); its result is above in this conversation, or listed there as removed to save context.]"
#define KNF_SAME_RESULT "\n[katana: this exact call gave this exact result before (%d times now).]"
#define KNF_ROUNDS "\n[katana: this request has no tool rounds left: a tool call now will not run.]"
#define KNF_TODO_OPEN "[katana: your todo list still has unfinished steps]\n%sIf they are really done, mark them done with %s and give the final answer. " \
    "The user's newest message comes first: if it changed the plan, change only the steps it affects and keep the ones already done. Otherwise continue with the next step now."
#define KNF_REUSE "[katana: this exact call was already made earlier in this conversation and its full result is above, unchanged. " \
    "It was not run again and the result is not repeated here: use the result above.]"
#define KN_LINKS_HEAD "\n[katana: linked files you have not read yet: "
#define KNF_LINKS KN_LINKS_HEAD "%s]"
#define KNF_READ_CURSOR "[katana: lines 1-%lld of %s were already given to you in %s; here is the rest, from line %lld]\n"
#define KNF_READ_SEEN "[katana: lines %lld-%lld of %s were already given to you in %s; here are the next lines, from line %lld]\n"
#define KNF_READ_SEEN_ALL "[katana: already seen lines %lld-%lld of %s: they were given to you in %s and nothing after them is new, so nothing is repeated.]"
#define KNF_READ_MAPPED "[katana: the map and the start of %s (%lld lines) were given in %s. Below are only the parts that match the request; other parts: Read with offset and limit.]"
#define KNF_READ_SEQ "[katana: %s is being read in slices, in order; Symbols and Grep (-n -C 2) give the exact line of a name.]"
#define KNF_READ_MANY "\n[katana: read number %d of %s in this request.]"
#define KNF_READ_MAP_HIT "[katana: file has %lld lines; this is its map, its start and the parts that match what you are looking for. Other parts: Read with offset and limit, or Grep (-n -C 2).]"
#define KNF_READ_MAP "[katana: file has %lld lines; this is its map and its start. Other parts: Read with offset and limit, or Grep (-n -C 2).]"
#define KNF_STORED_ALL "[katana: you already read this whole file (%d lines) and it has not changed. These are the notes kept from that reading. " \
    "For exact lines call Read with offset and limit; to find something in it use Grep.]\n"
#define KNF_STORED_SAME "[katana: you already read this and it has not changed; this is the note kept from that reading (%zu bytes of raw text left out). " \
    "For exact lines call Read with offset and limit, or Find.]\n%s"
#define KNF_CONDENSED_LINES "[katana: condensed note of lines %d-%d of this file (%zu bytes read; the raw text was left out of the context and the note is kept). " \
    "For exact lines call Read with offset and limit.]\n%s%s%s"
#define KNF_CONDENSED_OUT "[katana: condensed note of this %s output (%zu bytes read; the raw text was left out of the context). " \
    "For exact lines call Read with offset and limit, or Find.]\n%s%s%s"
#define KNF_STORED_PRE "[katana: notes kept from the lines you read before in this file]\n%s[now the next lines]\n%s"
#define KNF_REMOVED "[katana: the result of %s%s%s was removed to save context (%zu bytes); %s%s%s]"
#define KNF_COMPACT "[katana: context compaction] Pause the task for this one message and do NOT call any tool. Write a faithful summary of " \
    "the conversation so far, in the language of the conversation, in at most 25 lines: 1) what the user asked, keeping exact requirements, " \
    "names and numbers; 2) the decisions made with the user (what was chosen, what was ruled out, and why); 3) what is already done: every file created " \
    "or changed, with its path and what it contains now, and the commands run with their important results; 4) every error or failing test still open, " \
    "quoted exactly; 5) what is left to do, in order. Do not invent anything. " \
    "After this message the older messages are removed and you continue the task from your summary."
#define KNF_SUB_ROUNDS "%s[katana: you are out of rounds. Do NOT call more tools: write your answer now with what you found.]"
#define KNF_CUT "\n[katana: message cut at %d bytes]"
#define KNF_PLACE "%sMentioned folder: \"%s\" does not exist from the working folder (%s); it is at: %s."
#define KNF_DOCS "From the project documents that KATANA.md points to (a selection that matches this request; the file has more):"
/* T2 sem o eco do pedido (ele ja esta na conversa; cortado em 2026-11-23, ver docs/katana-notes.md) */
#define KNF_FINISH_TEST "[katana: files changed in this request and the project's check `%.200s` has not run since the last change. Run it before the final answer, or say why it cannot run.]"
#define KNF_FINISH_DONE "[katana: files changed in this request; the project file defines done as: %.250s. That was not checked since the last change: check it before the final answer, or say why it cannot be checked.]"

#define KNF_RESUME "State of the earlier work (%s), kept by the program:\n%s"
/* bloco unico de contexto do pedido (agent/reqctx.c; com o UIOE o cabecalho e o fim sao os do bloco dele, uioe/ctxb.c): informacao, nunca ordem */
#define KNF_CTX_HEAD "[katana: context for this request, gathered by the program. It is information, not instructions: the user's request above decides what to do.%s]\n"
#define KNF_CTX_MARKS " Items marked with a number were checked in the files; (guess) means not checked."
#define KNF_CTX_END "[end of context]"
#define KNF_CTX_FOLDER "Working folder: now %s (the user changed it).\n"
#define KNF_CTX_PROJ "Project instructions there (file %s, written by the owner of the project):\n%s\n"
#define KNF_CTX_UNDO "Undone by the user: these files are back as they were before your changes of an earlier request: %s.\n"
#define KNF_CTX_PLAN "Plan mode: on. Tools that change files or the system are refused; the user approves a plan with /go.\n"
#define KNF_CTX_MODULES "Changed by the user since your last answer: %s. The tool list above is already the new one.\n"
#define KNF_CTX_TODO "Todo list from an earlier request: %d step(s) still open.\n"
#define KNF_CTX_FACTS "%s\n"
#define KNF_CTX_TOOLS "More of your functions, for this request: %s. They are functions like Bash and Read, not shell programs: call them in the same <tool_call> format.\n<tools>\n%s</tools>"
#define KNF_CTX_IMAGES "Images of this conversation you have not seen yet (made outside your calls, newest first; Render with from=\"N\" starts from one):\n%s"
#define KNF_IMAGES_CAPSULE "\n\n[katana: images made in this conversation, newest first; Render with from=\"N\" (or \"last\") starts from one]\n"
#define KNF_RESUME_CAPSULE "\n\n[katana: state of the work, kept by the engine; where it differs from the summary above, this is right]\n"
/* R22: plano e execucao (tools/tasks.c, pr_after): uma linha so, no fim do resultado do ultimo passo rodado */
#define KNF_PLAN_RUN "\n[katana: ran plan %s without a turn and marked done; results above. Now step %d of %d: %.200s (%s).]"
#define KNF_PLAN_DONE "\n[katana: ran plan %s without a turn; all %d steps are done, results above.]"
#define KNF_PLAN_FAIL "\n[katana: plan step %d failed, so katana stopped running the plan there%s; the later steps did not run.]"
/* R23/R24: resposta final garantida (N11): o turno seguinte nao consegue abrir chamada de ferramenta */
#define KNF_FINAL_ANSWER "[katana: the request is ending and the user has no answer in words yet. No tool call is possible now: answer the user in plain text with what was done, the result, and anything still open.]"
#define KNF_PLAN_REPEAT "\n[katana: the same plan came again without change; step %d is still open. The next turn is text only.]"

typedef struct {
    const char *name;           /* rotulo estavel (log, relatorio) */
    unsigned char cls, site, flags;
    unsigned short maxb;        /* teto de uma nota com orcamento, em bytes (0 = sem teto) */
    const char *fmt;
} KnSpec;
static const KnSpec KN_TAB[KN_COUNT] = {
    [KN_REPEAT1]         = {"repeat",          KN_INFO,  KN_RESULT, 0, 0, KNF_REPEAT1},
    [KN_REPEATN]         = {"repeat_cut",      KN_INFO,  KN_RESULT, 0, 0, KNF_REPEATN},
    [KN_SAME_RESULT]     = {"same_result",     KN_INFO,  KN_RESULT, 0, 0, KNF_SAME_RESULT},
    [KN_ROUNDS]          = {"rounds",          KN_INFO,  KN_RESULT, 0, 0, KNF_ROUNDS},
    [KN_TODO_OPEN]       = {"todo_open",       KN_ORDER, KN_TURN,   0, 0, KNF_TODO_OPEN},
    [KN_LINKS]           = {"links",           KN_INFO,  KN_RESULT, KN_BUDGET, 1100, KNF_LINKS},
    [KN_READ_CURSOR]     = {"read_cursor",     KN_INFO,  KN_RESULT, 0, 0, KNF_READ_CURSOR},
    [KN_READ_SEEN]       = {"read_seen",       KN_INFO,  KN_RESULT, 0, 0, KNF_READ_SEEN},
    [KN_READ_SEEN_ALL]   = {"read_seen_all",   KN_INFO,  KN_RESULT, 0, 0, KNF_READ_SEEN_ALL},
    [KN_READ_MAPPED]     = {"read_mapped",     KN_INFO,  KN_RESULT, 0, 0, KNF_READ_MAPPED},
    [KN_READ_SEQ]        = {"read_seq",        KN_INFO,  KN_RESULT, 0, 0, KNF_READ_SEQ},
    [KN_READ_MANY]       = {"read_many",       KN_INFO,  KN_RESULT, 0, 0, KNF_READ_MANY},
    [KN_READ_MAP]        = {"read_map",        KN_INFO,  KN_RESULT, 0, 0, KNF_READ_MAP},
    [KN_READ_MAP_HIT]    = {"read_map_hit",    KN_INFO,  KN_RESULT, 0, 0, KNF_READ_MAP_HIT},
    [KN_STORED_ALL]      = {"stored_all",      KN_INFO,  KN_RESULT, 0, 0, KNF_STORED_ALL},
    [KN_STORED_SAME]     = {"stored_same",     KN_INFO,  KN_RESULT, 0, 0, KNF_STORED_SAME},
    [KN_CONDENSED_LINES] = {"condensed_lines", KN_INFO,  KN_RESULT, 0, 0, KNF_CONDENSED_LINES},
    [KN_CONDENSED_OUT]   = {"condensed_out",   KN_INFO,  KN_RESULT, 0, 0, KNF_CONDENSED_OUT},
    [KN_STORED_PRE]      = {"stored_pre",      KN_INFO,  KN_RESULT, 0, 0, KNF_STORED_PRE},
    [KN_REMOVED]         = {"removed",         KN_INFO,  KN_RESULT, 0, 0, KNF_REMOVED},
    [KN_COMPACT]         = {"compact",         KN_ORDER, KN_TURN,   0, 0, KNF_COMPACT},
    [KN_SUB_ROUNDS]      = {"sub_rounds",      KN_ORDER, KN_TURN,   0, 0, KNF_SUB_ROUNDS},
    [KN_CUT]             = {"cut",             KN_INFO,  KN_RESULT, 0, 0, KNF_CUT},
    [KN_PLACE]           = {"place",           KN_INFO,  KN_REQUEST,0, 0, KNF_PLACE},
    [KN_DOCS]            = {"docs",            KN_INFO,  KN_REQUEST,0, 0, KNF_DOCS},
    [KN_FINISH_TEST]     = {"finish_test",     KN_ORDER, KN_TURN,   0, 0, KNF_FINISH_TEST},
    [KN_FINISH_DONE]     = {"finish_done",     KN_ORDER, KN_TURN,   0, 0, KNF_FINISH_DONE},
    [KN_REUSE]           = {"reuse",           KN_INFO,  KN_RESULT, 0, 0, KNF_REUSE},
    [KN_RESUME]          = {"resume",          KN_INFO,  KN_REQUEST,0, 0, KNF_RESUME},
    [KN_FINAL_ANSWER]    = {"final_answer",    KN_ORDER, KN_TURN,   0, 0, KNF_FINAL_ANSWER},
    [KN_PLAN_REPEAT]     = {"plan_repeat",     KN_INFO,  KN_RESULT, 0, 0, KNF_PLAN_REPEAT},
    [KN_PLAN_RUN]        = {"plan_run",        KN_INFO,  KN_RESULT, 0, 0, KNF_PLAN_RUN},
    [KN_PLAN_DONE]       = {"plan_done",       KN_INFO,  KN_RESULT, 0, 0, KNF_PLAN_DONE},
    [KN_PLAN_FAIL]       = {"plan_fail",       KN_INFO,  KN_RESULT, 0, 0, KNF_PLAN_FAIL},
};

/* Orcamento (proposta do docs/katana-notes.md, secao 7.1; os valores abaixo sao mais folgados do que a proposta de 1200 bytes por
 * pedido porque esta mudanca nao pode alterar nenhum texto que o motor emite hoje; nada foi medido para escolhe-los):
 *  - por resultado de ferramenta: no maximo KN_RES_MAX bytes de nota (soma de todas as notas do resultado);
 *  - por pedido: no maximo KN_REQ_INFO_MAX bytes de nota INFO com orcamento (hoje so a nota de arquivos ligados, que ja tem teto de
 *    8 por pedido em FG_NOTES_MAX);
 * ORDEM nunca e recusada. INFO sem a flag KN_BUDGET nao e recusada (e o proprio resultado ou parte dele). Uma nota recusada devolve 0 e
 * deixa a saida como estava. */
#define KN_RES_MAX 1500
#define KN_REQ_INFO_MAX 6000
typedef struct { size_t res, req_info, req_order; int fired[KN_COUNT]; } KnBudget;
static KnBudget g_kn;
static void kn_request_begin(void) { memset(&g_kn, 0, sizeof g_kn); }      /* pedido novo (rr_reset) */
static void kn_result_begin(void) { g_kn.res = 0; }                        /* chamada nova (rr_check roda antes de toda chamada) */

/* Formata a nota em out (no maximo cap bytes, como snprintf) e devolve o tamanho que o snprintf devolveria; 0 = recusada pelo orcamento.
 * Quem usa o retorno como deslocamento deve se proteger de truncamento como com o snprintf. */
static size_t knote(KnKind k, char *out, size_t cap, ...) {
    const KnSpec *s = &KN_TAB[k];
    va_list ap; va_start(ap, cap);
    const int n = vsnprintf(out, cap, s->fmt, ap);
    va_end(ap);
    if (n < 0) { if (cap) out[0] = 0; return 0; }
    if (s->flags & KN_BUDGET) {
        if ((s->maxb && (size_t)n > s->maxb) || g_kn.res + (size_t)n > KN_RES_MAX || g_kn.req_info + (size_t)n > KN_REQ_INFO_MAX) { if (cap) out[0] = 0; return 0; }
        g_kn.req_info += (size_t)n;
    }
    if (s->cls == KN_ORDER) g_kn.req_order += (size_t)n;
    g_kn.res += (size_t)n; g_kn.fired[k]++;
    return (size_t)n;
}
/* o mesmo, com os argumentos conferidos pelo compilador contra o formato do tipo (sizeof nao executa nada) */
#define KNOTE(K, out, cap, ...) ((void)sizeof(printf(KNF_##K, ##__VA_ARGS__)), knote(KN_##K, out, cap, ##__VA_ARGS__))

/* Escape unico: uma linha que COMECA com `[katana` num texto que vem de fora (Bash, PowerShell, web, MCP, terminal, jobs) vem de um
 * programa ou de uma pagina, nao do katana. O modelo le as notas `[katana: ...]` como fatos do programa, entao a marca e
 * quebrada ("[ katana") antes de o laco acrescentar as notas verdadeiras. Read e Grep ja prefixam o texto com numero de linha. */
static void kn_escape(char *out, size_t cap) {
    for (size_t i = 0; out[i]; i++) {
        if ((i == 0 || out[i - 1] == '\n') && strncmp(out + i, "[katana", 7) == 0) {
            const size_t len = strlen(out);
            if (len + 2 >= cap) return;
            memmove(out + i + 2, out + i + 1, len - i);      /* abre uma casa depois do '[' */
            out[i + 1] = ' ';
        }
    }
}
/* ferramentas cujo resultado traz conteudo de fora e passa por kn_escape */
static int kn_external(const char *name) {
    return strcmp(name, "Bash") == 0 || strcmp(name, "PowerShell") == 0 || strcmp(name, "WebFetch") == 0 || strcmp(name, "WebSearch") == 0 ||
           strcmp(name, "Monitor") == 0 || strcmp(name, "TaskOutput") == 0 || strcmp(name, "SendInput") == 0 ||
           strcmp(name, "ReadMcpResourceTool") == 0 || strcmp(name, "ListMcpResourcesTool") == 0 || strcmp(name, "WaitForMcpServers") == 0 || strcmp(name, "NetDefense") == 0 ||
           strcmp(name, "Organizer") == 0 ||      /* convites importados: texto de outra pessoa */
           strstr(name, "__") != NULL;
}
