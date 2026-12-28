/* ---------- games/poker_all.c: estudo de poker (ferramenta Poker, docs/poker.md), na ordem em que as partes dependem ----------
 * Incluido por src/katana.c depois de math/all.c (memoria, prazo, argumentos e entrada da ferramenta) e pelo teste isolado
 * tools/pokertest/main.c. Ferramenta de ESTUDO: nao le tela nem imagem, nao acompanha partida, nao identifica jogadores. */
#include "poker_core.c"     /* funcoes puras: avaliador, percentis, Monte Carlo, contas, perfis (tambem no jogo do navegador) */
#include "poker_range.c"    /* texto, intervalos, argumentos */
#include "poker_equity.c"   /* equidade, probabilidades, outs */
#include "poker_push.c"     /* pote, EV, ICM, push/fold, tamanhos */
#include "poker_solve.c"    /* solver de turn e river */
#include "poker_train.c"    /* mesa de treino contra bots */
#include "poker_review.c"   /* revisao do historico depois da sessao */
static const XmOp g_pk_ops[] = {
    {"evaluate", "hands", "hand | hands [list], board?", "name of the best hand and who wins", pko_evaluate},
    {"equity", "hands", "hands [2 to 10 hands or ranges], board?, dead?, exact?, iters?, seed?", "winning chances, exact when feasible, else Monte Carlo", pko_equity},
    {"odds", "hands", "hand, board?", "exact chance of each made hand by street", pko_odds},
    {"outs", "hands", "hand, board (3 or 4 cards), villain? (hand or range)", "cards that improve you or put you ahead", pko_outs},
    {"frequencies", "hands", "cards (5, 6 or 7)", "exact count of every hand category", pko_frequencies},
    {"pot_odds", "decisions", "pot (bet included), call, equity? | hand + villain + board?", "equity needed, EV of calling, minimum defence, implied odds", pko_pot_odds},
    {"ev", "decisions", "pot, call | bet, fold?, equity | hand + villain + board?", "expected value of a call or a bet", pko_ev},
    {"bet_size", "decisions", "street, position, stack, pot, board?, facing?, limpers?", "usual sizes by position and stack; geometric sizes", pko_bet_size},
    {"icm", "tournaments", "stacks, payouts, hero?, villain?, dead?", "prize value of stacks; equity needed for an all-in", pko_icm},
    {"push_fold", "tournaments", "stack + behind? | stacks (opener ... big blind), sb?, ante?, payouts?, others?, hand?", "all-in or fold equilibrium", pko_push_fold},
    {"solve", "solver", "board (4 or 5 cards), oop, ip (ranges), pot, stack, bets?, raises?, max_raises?, path?, hand?, accuracy?, rows?", "turn or river equilibrium by CFR+, with exploitability", pko_solve},
    {"review", "after the session", "file (one finished session you played), limit?", "your mistakes and tendencies, and those of that table", pko_review},
    {"train", "practice against bots", "action (start, act, hint, status, next, end), move?, bots? (count or [nit, tag, lag, station, maniac, balanced]), stack?, hints?, seed?", "a table where every opponent is a bot, with live advice", pko_train},
};
static const XmTool g_pk_tool = {"Poker", g_pk_ops, (int)(sizeof g_pk_ops / sizeof g_pk_ops[0]),
    "Cards: Ah Kd Tc. Ranges: 22+, ATs+, KQo, A5s-A2s, AhKh, 20%, random. Study only: no screen or image input, no advice for a game in progress, no player tracking."};
/* pedidos fora do limite param aqui, com o motivo */
static int pk_refuse(const char *js, const char *end, char *out, size_t cap) {
    static const char *const k[] = {"\"image\"", "\"screenshot\"", "\"screen\"", "\"live\"", "\"window\"", "\"player_name\"", "\"database\"", NULL};
    for (int i = 0; k[i]; i++) for (const char *p = js; p + strlen(k[i]) <= end; p++) if (!strncmp(p, k[i], strlen(k[i]))) {
        const char *q = p + strlen(k[i]); while (q < end && isspace((unsigned char)*q)) q++;
        if (q < end && *q == ':') { snprintf(out, cap, "error: Poker is a study tool and does not take %s: it reads no screen or picture of a table, follows no game in progress and identifies no player. Use op review on the history of a finished session, or op train to practise against bots with live advice.", k[i]); return 1; }
    }
    return 0;
}
static int pk_run(const char *js, const char *end, char *out, size_t cap) { return pk_refuse(js, end, out, cap) ? 1 : xm_run_tool(&g_pk_tool, js, end, out, cap); }
#include "poker_test.c"     /* autoteste: katana poker selftest */
static int pk_cli(int argc, char **argv) {
    if (argc && !strcmp(argv[0], "selftest")) return pk_selftest(argc > 1 && !strcmp(argv[1], "-v"));
    if (argc > 1) { char o[600]; if (pk_refuse(argv[1], argv[1] + strlen(argv[1]), o, sizeof o)) { printf("%s\n", o); return 1; } }
    if (!argc) { char *none[] = {"{}"}; return xm_cli_tool(&g_pk_tool, 1, none); }
    return xm_cli_tool(&g_pk_tool, argc, argv);
}
