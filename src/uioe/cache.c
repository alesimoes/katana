/* ---------- uioe/cache.c: a memoria de resultados de conector (docs/uioe.md 3.6.3) ----------
 * Por sessao, so em memoria: 256 entradas e 4 MB, sai a usada ha mais tempo. Chave: conector, argumentos, pasta de busca. Vale enquanto:
 *   code.*                                       o MANIFEST do indice e o mesmo (tamanho e mtime em ns): o resultado e funcao dele
 *   file.*, docs.search, place.*                 nenhuma mudanca foi avisada na arvore (index_epoch: Edit, Write, Bash que pode gravar, vigia) e o prazo do proprio indice nao passou
 *   history.search, skill.match, howto.recipes   60 s
 *   mcp:*                                        o prazo `cache:` do cartao (0 = nunca)
 * Nunca entram: session.facts, memory.recall (mudam a cada passo), web.* (tem memoria propria) e docs.select. So resultado completo (ok ou vazio) e guardado, tambem
 * quando a chamada passou do prazo: a segunda vez sai na hora. O que vem daqui e relido na verificacao como qualquer outro resultado. */
#define UCA_MAX 256
#define UCA_BYTES (4 << 20)
typedef struct { uint64_t h; char *key; UioeResult r; uint64_t gen; double t, ttl; uint64_t tick; size_t bytes; } UioeCacheEnt;
struct UioeCache { UioeCacheEnt e[UCA_MAX]; int n; size_t bytes; uint64_t tick; int hits, misses; };
static void uca_drop(struct UioeCache *C, int i) { UioeCacheEnt *e = &C->e[i]; C->bytes -= e->bytes; free(e->key); ur_free(&e->r); *e = C->e[--C->n]; }
static void uca_free(struct UioeCache *C) { if (!C) return; while (C->n) uca_drop(C, C->n - 1); free(C); }
/* 0 = nao guardar; senao gen e ttl (segundos; 0 = sem prazo) */
static int uca_policy(const UioeCtx *cx, const char *id, uint64_t *gen, double *ttl) {
    *gen = 0; *ttl = 0; if (cx->fault[0]) return 0;
    if (!strncmp(id, "code.", 5)) {
#ifndef _WIN32
        IndexLoc L; index_resolve(cx->root, 0, &L); char m[4600]; snprintf(m, sizeof m, "%s/MANIFEST", L.store); struct stat st; if (stat(m, &st) != 0) return 0;
        *gen = (uint64_t)st.st_mtim.tv_sec * 1000000007ull ^ (uint64_t)st.st_mtim.tv_nsec << 8 ^ (uint64_t)st.st_size ^ (uint64_t)st.st_ino << 40; return 1;
#else
        return 0;
#endif
    }
    if (!strncmp(id, "file.", 5) || !strcmp(id, "docs.search") || !strncmp(id, "place.", 6)) { *gen = index_epoch(cx->root, ttl); return *ttl > 0; }
    if (!strcmp(id, "history.search") || !strcmp(id, "skill.match") || !strcmp(id, "howto.recipes")) { *ttl = 60; return 1; }
    if (!strncmp(id, "mcp:", 4)) { const UxCard *c = ux_by_id(id); *ttl = c ? c->cache_s : 0; return *ttl > 0; }
    return 0;
}
static char *uca_key(const UioeCtx *cx, const char *id, const UioeCall *q, uint64_t *h) {
    const UioeRequest *r = cx->s->cur; const int byask = !strcmp(id, "history.search") || !strcmp(id, "skill.match") || !strcmp(id, "howto.recipes");      /* estes leem o pedido, nao so os argumentos */
    const size_t cap = 4200; char *k = (char *)malloc(cap); if (!k) return NULL;
    snprintf(k, cap, "%s|%s|%s|%s|%u|%d|%d|%d|%d|%d|%s", id, cx->root, q->arg, q->arg2, q->cap, q->limit, q->depth, q->line, q->tier, byask ? r->cls.sesscue : 0, byask ? r->ask.text : "");
    *h = 1469598103934665603ULL; for (const char *p = k; *p; p++) *h = (*h ^ (unsigned char)*p) * 1099511628211ULL;
    return k;
}
static int uca_copy(UioeResult *d, const UioeResult *s) {
    *d = *s; d->node = NULL; d->edge = NULL; d->capn = s->nnode; d->cape = s->nedge;
    if (s->nnode) { d->node = (UioeNode *)malloc(sizeof(UioeNode) * (size_t)s->nnode); if (!d->node) goto bad; memcpy(d->node, s->node, sizeof(UioeNode) * (size_t)s->nnode); }
    if (s->nedge) { d->edge = (UioeEdge *)malloc(sizeof(UioeEdge) * (size_t)s->nedge); if (!d->edge) goto bad; memcpy(d->edge, s->edge, sizeof(UioeEdge) * (size_t)s->nedge); }
    return 1;
bad: free(d->node); free(d->edge); memset(d, 0, sizeof *d); return 0;
}
static int uca_get(UioeCtx *cx, const char *id, const UioeCall *q, UioeResult *res) {
    struct UioeCache *C = cx->s->cache; uint64_t gen, h; double ttl; if (!C || !uca_policy(cx, id, &gen, &ttl)) return 0;
    char *k = uca_key(cx, id, q, &h); if (!k) return 0;
    int hit = 0;
    for (int i = 0; i < C->n; i++) { UioeCacheEnt *e = &C->e[i]; if (e->h != h || strcmp(e->key, k)) continue;
        if (e->gen != gen || (e->ttl > 0 && now_sec() - e->t > e->ttl)) { uca_drop(C, i); break; }
        if (uca_copy(res, &e->r)) { res->from_cache = 1; res->sent[0] = 0; e->tick = ++C->tick; hit = 1; }
        break; }
    free(k); if (hit) C->hits++; else C->misses++;
    return hit;
}
static void uca_put(UioeCtx *cx, const char *id, const UioeCall *q, const UioeResult *res) {
    uint64_t gen, h; double ttl; if ((res->status != UR_OK && res->status != UR_EMPTY) || !uca_policy(cx, id, &gen, &ttl)) return;
    if (!cx->s->cache) cx->s->cache = (struct UioeCache *)calloc(1, sizeof(struct UioeCache));
    struct UioeCache *C = cx->s->cache; if (!C) return;
    char *k = uca_key(cx, id, q, &h); if (!k) return;
    const size_t b = sizeof(UioeCacheEnt) + strlen(k) + sizeof(UioeNode) * (size_t)res->nnode + sizeof(UioeEdge) * (size_t)res->nedge;
    for (int i = 0; i < C->n; i++) if (C->e[i].h == h && !strcmp(C->e[i].key, k)) { uca_drop(C, i); break; }
    while (C->n && (C->n >= UCA_MAX || C->bytes + b > UCA_BYTES)) { int o = 0; for (int i = 1; i < C->n; i++) if (C->e[i].tick < C->e[o].tick) o = i; uca_drop(C, o); }
    UioeCacheEnt *e = &C->e[C->n]; memset(e, 0, sizeof *e);
    if (b > UCA_BYTES || !uca_copy(&e->r, res)) { free(k); return; }
    e->h = h; e->key = k; e->gen = gen; e->ttl = ttl; e->t = now_sec(); e->tick = ++C->tick; e->bytes = b; C->bytes += b; C->n++;
}
