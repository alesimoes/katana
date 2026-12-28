/* ---------- modulo game: esqueleto, verificacao sem tela e sprites de jogos; plugins de motor (docs/games.md) ---------- */
#include "studio/game/all.c"            /* mecanicas, fases provadas e balanceamento (docs/studio/gameplay.md); antes de game.c, que usa GAME_MECHANICS */
#include "app/game.c"                  /* katana game: esqueleto, verificacao sem tela e sprites de jogos; plugins de motor de jogo (docs/games.md) */

static const ModSkill MOD_GAME_SKILLS[] = { {"game-new", NULL, game_skill_text} };
static const ModCmd MOD_GAME_CMDS[] = {
    {"game", game_main, "  katana game new|check|sprite|sheet|engines|setup   jogos: esqueleto que ja roda, verificacao sem tela, sprites (katana game help)\n"},
};
static const Module MOD_game = {
    .name = "game",
    .desc = "games: a skeleton that runs, a check without a screen, sprites and engine plugins",
    MOD_LIST(cmds, MOD_GAME_CMDS),
    MOD_LIST(skills, MOD_GAME_SKILLS),
    .data = "~/.katana/plugins (game engines), ~/.katana/skills/game-new",
};
