/* reuse: chamada de leitura identica a uma feita antes NESTA CONVERSA (nao so neste pedido), cujo resultado inteiro ainda esta no
 * contexto do modelo: nao roda de novo nem cola o resultado outra vez; o laco devolve a nota KN_REUSE. A tabela por pedido do laco
 * (rr_*, loop.c) cobre o pedido atual; esta cobre os pedidos anteriores. Uma entrada sai quando o resultado sai do contexto
 * (ah_mask tira o resultado: ru_forget; compactacao, resultados encolhidos, /new: ru_clear via rd_forget_all), quando uma ferramenta
 * que muda coisas roda (Grep, Find, Symbols, MCP e Agent podem dar outro resultado; Read confere o arquivo; a web fica) e, no Read,
 * quando o arquivo mudou (tamanho ou data). KATANA_REUSE=0 desliga. */
typedef struct { uint64_t sig; char name[48], key[200], path[1024]; long long size, mt; } RuEnt;
#define RU_MAX 256
static RuEnt g_ru[RU_MAX];
static int g_ru_n;
static int ru_on(void) { const char *e = getenv("KATANA_REUSE"); return !(e && atoi(e) == 0); }
static void ru_clear(void) { g_ru_n = 0; }
/* tamanho e data do arquivo (0 = nao existe) */
static int ru_stat(const char *p, long long *size, long long *mt) {
    struct stat st;
    if (!p[0] || stat(p, &st) != 0) return 0;
    *size = (long long)st.st_size;
#if defined(__linux__)
    *mt = (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
#else
    *mt = (long long)st.st_mtime;
#endif
    return 1;
}
/* o resultado de `name` sobre `key` (o assunto como ah_call_key o le) saiu do contexto; key vazio: todas as chamadas da ferramenta */
static void ru_forget(const char *name, const char *key) {
    for (int i = 0; i < g_ru_n; )
        if (!strcmp(g_ru[i].name, name) && (!key || !key[0] || !strcmp(g_ru[i].key, key) || !strncmp(g_ru[i].key, key, strlen(key) > 190 ? 190 : strlen(key)))) g_ru[i] = g_ru[--g_ru_n];
        else i++;
}
/* ferramenta que muda coisas rodou: as leituras que dependem do estado dos arquivos (fora o Read, que confere o proprio arquivo) e a web nao valem mais */
static void ru_mutated(void) {
    for (int i = 0; i < g_ru_n; )
        if (strcmp(g_ru[i].name, "Read") && strcmp(g_ru[i].name, "WebFetch") && strcmp(g_ru[i].name, "WebSearch")) g_ru[i] = g_ru[--g_ru_n];
        else i++;
}
/* a chamada deu certo: guarda. path: o arquivo do Read (absoluto), para conferir mudanca */
static void ru_add(const char *name, uint64_t sig, const char *key, const char *path) {
    if (!ru_on()) return;
    for (int i = 0; i < g_ru_n; i++) if (g_ru[i].sig == sig) { g_ru[i] = g_ru[--g_ru_n]; break; }
    if (g_ru_n == RU_MAX) { memmove(g_ru, g_ru + 1, sizeof(RuEnt) * (RU_MAX - 1)); g_ru_n--; }
    RuEnt *e = &g_ru[g_ru_n];
    memset(e, 0, sizeof *e); e->sig = sig;
    snprintf(e->name, sizeof e->name, "%s", name);
    snprintf(e->key, sizeof e->key, "%.199s", key ? key : "");
    for (char *c = e->key; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
    if (path && path[0]) { snprintf(e->path, sizeof e->path, "%s", path); if (!ru_stat(e->path, &e->size, &e->mt)) return; }
    g_ru_n++;
}
/* 1 = a mesma chamada ja foi feita nesta conversa e o resultado continua no contexto, igual */
static int ru_hit(uint64_t sig) {
    if (!ru_on()) return 0;
    for (int i = 0; i < g_ru_n; i++) if (g_ru[i].sig == sig) {
        if (g_ru[i].path[0]) {
            long long sz = 0, mt = 0;
            if (g_ru[i].key[0] && !fs_is_abs(g_ru[i].key)) {      /* caminho relativo: depois de trocar de pasta pode ser outro arquivo */
                char ab[4200];
                if (!realpath(g_ru[i].key, ab) || strcmp(ab, g_ru[i].path)) { g_ru[i] = g_ru[--g_ru_n]; return 0; }
            }
            if (!ru_stat(g_ru[i].path, &sz, &mt) || sz != g_ru[i].size || mt != g_ru[i].mt) { g_ru[i] = g_ru[--g_ru_n]; return 0; }      /* o arquivo mudou: roda de novo */
        }
        return 1;
    }
    return 0;
}
