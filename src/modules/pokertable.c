/* ---------- modulo pokertable: a mesa de poker contra bots no navegador (katana game poker; docs/games.md) ---------- */
#include "games/table.c"

static const GameReady MOD_POKERTABLE_GAME = { "poker", "katana game poker [<folder>] [--no-open]   play poker against bots in the browser, with play money\n", gm_poker };
static const ModPlug MOD_POKERTABLE_PLUGS[] = { {"game.ready", &MOD_POKERTABLE_GAME} };
static const Module MOD_pokertable = {
    .name = "pokertable",
    .desc = "a poker table against bots in the browser, with play money (katana game poker)",
    .needs = "game",
    MOD_LIST(plugs, MOD_POKERTABLE_PLUGS),
    .data = "~/.katana/games/poker",
};
