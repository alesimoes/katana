/* ---------- reqctx: o bloco unico de contexto de cada pedido (docs/harness.md) ----------
 * Tudo o que o motor sabe sobre o pedido e o modelo nao ve sozinho entra em UM bloco, sempre no mesmo lugar: depois do texto do usuario,
 * no fim da mensagem dele. O bloco e rotulado como informacao; quem decide o que fazer e o pedido. Cada item so entra quando muda alguma
 * coisa para este pedido (pasta trocada, arquivos desfeitos, modo plano, lista antiga em aberto, reentrada, pasta citada achada em outro
 * lugar, trechos de documentos ou o que o UIOE recuperou). Sem item, nada e acrescentado.
 * O bloco vai so no fim: nada que o modelo ja leu e reescrito, entao o prefixo do cache KV continua valendo (o prompt so cresce no fim).
 * Com o bloco do UIOE (uioe/ctxb.c), o cabecalho e o fim sao os dele e os itens daqui entram logo depois do cabecalho. */
typedef struct {
    const char *folder;          /* pasta nova depois de /cd (NULL: nao mudou) */
    const char *proj_path, *proj_text;      /* instrucoes do projeto da pasta nova */
    const char *undo;            /* arquivos que o /undo devolveu */
    int plan_mode;               /* modo plano ligado */
    const char *modules;         /* modulos ligados ou desligados no meio da conversa (module/registry.c) */
    int todo_open;               /* passos em aberto da lista de um pedido anterior */
    const char *resume;          /* estado do trabalho de antes (reentrada; resume_note.c) */
    const char *facts;           /* o que os modulos acrescentam a este pedido (gancho request; module/registry.c) */
    const char *tools;           /* declaracao das ferramentas que servem ao pedido (reqtools.c) */
    const char *images;          /* imagens feitas fora das chamadas do modelo, que ele ainda nao viu (images.c) */
    const char *place;           /* pasta citada que existe em outro lugar (locate.c; uma linha por pasta) */
    const char *docs;            /* trechos dos documentos do projeto escolhidos para o pedido (docsel.c) */
    const char *uioe;            /* bloco inteiro do UIOE (cabecalho ... [end of context]) */
} RqCtx;

/* os itens, um por linha, na ordem fixa; devolve os bytes */
static size_t rq_items(const RqCtx *x, char *out, size_t cap) {
    size_t o = 0;
#define RQ(...) do { if (o + 2 < cap) { const int k_ = snprintf(out + o, cap - o, __VA_ARGS__); if (k_ > 0) o += (size_t)k_ < cap - o ? (size_t)k_ : cap - o - 1; } } while (0)
    if (x->folder && x->folder[0]) RQ(KNF_CTX_FOLDER, x->folder);
    if (x->proj_text && x->proj_text[0]) RQ(KNF_CTX_PROJ, x->proj_path ? x->proj_path : "KATANA.md", x->proj_text);
    if (x->undo && x->undo[0]) RQ(KNF_CTX_UNDO, x->undo);
    if (x->plan_mode) RQ("%s", KNF_CTX_PLAN);
    if (x->modules && x->modules[0]) RQ(KNF_CTX_MODULES, x->modules);
    if (x->todo_open > 0) RQ(KNF_CTX_TODO, x->todo_open);
    if (x->resume && x->resume[0]) RQ("%s\n", x->resume);
    if (x->facts && x->facts[0]) RQ(KNF_CTX_FACTS, x->facts);
    if (x->tools && x->tools[0]) RQ("%s\n", x->tools);
    if (x->images && x->images[0]) RQ(KNF_CTX_IMAGES, x->images);
    if (!x->uioe) {
        if (x->place && x->place[0]) RQ("%s\n", x->place);
        if (x->docs && x->docs[0]) RQ("%s\n", x->docs);
    }
#undef RQ
    return o;
}

/* o bloco pronto para ir depois do texto do usuario (sem a linha em branco da frente); 0 = nada a dizer */
static size_t rq_block(const RqCtx *x, char *out, size_t cap) {
    if (!cap) return 0;
    out[0] = 0;
    static char it[24000];
    const size_t ni = rq_items(x, it, sizeof it);
    size_t o = 0;
    if (x->uioe && x->uioe[0]) {
        const char *nl = strchr(x->uioe, '\n');
        const size_t hl = nl ? (size_t)(nl - x->uioe) + 1 : strlen(x->uioe);
        if (hl + ni + strlen(x->uioe + hl) + 1 > cap) return 0;
        memcpy(out, x->uioe, hl); o = hl;
        memcpy(out + o, it, ni); o += ni;
        snprintf(out + o, cap - o, "%s", x->uioe + hl);
        return strlen(out);
    }
    if (!ni) return 0;
    o = (size_t)snprintf(out, cap, KNF_CTX_HEAD, "");
    if (o + ni + sizeof KNF_CTX_END > cap) { out[0] = 0; return 0; }
    memcpy(out + o, it, ni); o += ni;
    snprintf(out + o, cap - o, "%s", KNF_CTX_END);
    return strlen(out);
}

/* acrescenta o bloco no fim da mensagem (line, capacidade cap); 1 se coube */
static int rq_append(char *line, size_t cap, const RqCtx *x) {
    static char blk[32000];
    const size_t n = rq_block(x, blk, sizeof blk);
    if (!n) return 0;
    const size_t l = strlen(line);
    if (l + n + 3 > cap) return 0;
    snprintf(line + l, cap - l, "\n\n%s", blk);
    return 1;
}
