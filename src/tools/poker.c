/* ---------- tools/poker.c: Poker, o estudo de poker de src/games/ como ferramenta do agente (docs/poker.md) ----------
 * Chamada pelo nome com op e os argumentos da operacao; sem op devolve a lista (nada de inchar o prompt). So estudo: sem imagem nem
 * tela, sem partida em andamento, sem identificar jogadores; conselho ao vivo existe apenas na mesa de treino, onde todos os
 * adversarios sao bots. KATANA_POKER=0 desliga e tira a ferramenta da lista. */
static int pk_off(void) { const char *e = getenv("KATANA_POKER"); return e && atoi(e) == 0; }
static const char CT_POKER_DESC[] =
    "Poker study: exact odds and strategy for No Limit Hold'em, computed instead of guessed. Pass op plus its own arguments; call with no op for the list. "
    "Ops: evaluate, equity, odds, outs, frequencies, pot_odds, ev, bet_size, icm, push_fold, solve (turn or river, CFR), review (history file of a finished session the user "
    "played: mistakes and tendencies), train (a table against bots, with advice). For study away from the table only: never use it for a real game in progress, "
    "a picture or screen of a table, or to identify players; it refuses those, and so should you.";
static const char CT_POKER_PROPS[] =
    "\"op\": {\"type\": \"string\", \"description\": \"The operation, like equity, icm, solve, review, train; omit it to list them all\"}, "
    "\"input\": {\"type\": \"object\", \"description\": \"The operation's arguments, if not given at the top level (like {\\\"hands\\\": [\\\"AhKh\\\", \\\"QQ+\\\"]})\"}, "
    "\"time_ms\": {\"type\": \"integer\", \"description\": \"Time limit for this call in milliseconds (default 20000, max 120000)\"}";
static const char CT_POKER_REQ[] = "";
static void ct_poker(const char *js, const char *end, char *out, size_t cap) {
    if (pk_off()) { snprintf(out, cap, "error: Poker is turned off (KATANA_POKER=0). Unset KATANA_POKER to use it."); return; }
    const char *p = ct_obj(js, end);
    pk_run(p ? p : js, end, out, cap);
}
