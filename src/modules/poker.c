/* ---------- modulo poker: estudo de poker (ferramenta Poker, katana poker; docs/poker.md) ---------- */
#include "games/poker_all.c"             /* usa a base de math/ (memoria, prazo, argumentos e entrada da ferramenta) */
#include "games/tool.c"                  /* Poker: o estudo de poker como ferramenta */

static const CtTool MOD_POKER_TOOLS[] = {
    {"Poker", ct_poker, 0, CT_POKER_DESC, CT_POKER_PROPS, CT_POKER_REQ, 0, "input", "*"},
};
static const ModCmd MOD_POKER_CMDS[] = {
    {"poker", pk_cli, "  katana poker <op> '<json>'    estudo de poker: chances, ICM, solver, revisao, treino contra bots (selftest)\n"},
};
static const Module MOD_poker = {
    .name = "poker",
    .desc = "poker study: exact odds, ICM, solver, review of finished sessions, training against bots",
    .needs = "math",
    MOD_LIST(tools, MOD_POKER_TOOLS),
    MOD_LIST(cmds, MOD_POKER_CMDS),
    .data = "~/.katana/poker-train.txt (the hand in the training table)",
};
