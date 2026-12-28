/* ---------- modulo studio_mechanics: mecanicas, fases provadas e balanceamento (docs/studio/gameplay.md); serve ao estudio e ao katana game new --mechanics ---------- */
#include "studio/game/all.c"
static const StMaker MOD_STUDIO_MECHANICS_PART = {ST_MAKER_GAME, 0, NULL, NULL};
static const GameMech MOD_STUDIO_MECHANICS_GAME = {GAME_MECHANICS};
static const ModPlug MOD_STUDIO_MECHANICS_PLUGS[] = { {"studio.part", &MOD_STUDIO_MECHANICS_PART}, {"game.mechanics", &MOD_STUDIO_MECHANICS_GAME} };
static const Module MOD_studio_mechanics = {
    .name = "studio_mechanics",
    .desc = "ready game mechanics, proved levels and simulated balance, for the studio and for katana game new",
    MOD_LIST(plugs, MOD_STUDIO_MECHANICS_PLUGS),
};
