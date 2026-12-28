/* ---------- uioe/pin.c: a rota fixada antes de ler conteudo (docs/security.md, linha T2 de docs/plan.md) ----------
 * O roteador decide as fontes so com o texto do usuario. Aqui a decisao vira uma lista fechada, copiada antes da primeira chamada de conector:
 *   - um conector que sai da maquina ou devolve texto de fora so roda se estiver na lista;
 *   - depois que algum texto de fora foi lido, NENHUM conector fora da lista roda, nem os locais;
 *   - um endereco dito "digitado pelo usuario" (web.fetch com depth 1) tem de estar mesmo no pedido.
 * A lista e uma copia: mudar os passos da rota depois da leitura nao abre uma fonte. O endereco da pagina escolhida entre os resultados da busca
 * vem do conteudo (o passo `best` ja estava na rota): a fonte e fixa, o endereco nao. */
static void uioe_pin(UioeRecall *rc, const UioeRoute *rt) {
    rc->npin = 0; rc->outside = 0; rc->pinned = 1;
    for (int i = 0; i < rt->nstep && rc->npin < 24; i++) if (!rt->step[i].status && rt->step[i].conn[0]) snprintf(rc->pin[rc->npin++], sizeof rc->pin[0], "%s", rt->step[i].conn);
}
static int uioe_pin_ok(UioeCtx *cx, const UioeRecall *rc, const char *id, const UioeCall *q, char *why, size_t cap) {
    if (!rc->pinned) return 1;                         /* fachada do Find: um conector local por vez, sem rota */
    const int ix = uioe_find_conn(cx->s, id); const uint32_t fl = ix >= 0 ? cx->s->reg[ix].flags : UCF_UNTRUSTED;
    const int ext = (fl & (UCF_LEAVES_MACHINE | UCF_UNTRUSTED)) != 0;
    if (ext && !strcmp(id, "web.fetch") && q->depth) {
        const char *u = !strncmp(q->arg, "https://", 8) ? q->arg + 8 : q->arg;      /* www.x ganhou https:// no pipeline */
        if (cx->s->cur && !strstr(cx->s->cur->ask.text, u)) { snprintf(why, cap, "route pinned: this address is not in the user's request"); return 0; }
    }
    if (!ext && !rc->outside) return 1;
    for (int i = 0; i < rc->npin; i++) if (!strcmp(rc->pin[i], id)) return 1;
    snprintf(why, cap, "route pinned before reading: %s is not in it%s", id, rc->outside ? " and outside content was already read" : "");
    return 0;
}
static void uioe_pin_read(UioeCtx *cx, UioeRecall *rc, const char *id, const UioeResult *res) {
    const int ix = uioe_find_conn(cx->s, id);
    if (ix < 0 || !res->nnode || !(cx->s->reg[ix].flags & UCF_UNTRUSTED)) return;
    rc->outside = 1; grd_uioe(id, res->sent);
}
