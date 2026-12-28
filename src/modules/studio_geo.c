/* ---------- modulo studio_geo: geometria do estudio (docs/studio/geometry.md). As pecas que ela gera sao dado de teste, nao asset de jogo ---------- */
#include "studio/geo/all.c"
static const StMaker MOD_STUDIO_GEO_PART = {ST_MAKER_GEO, 1, NULL, NULL};
static const ModPlug MOD_STUDIO_GEO_PLUGS[] = { {"studio.part", &MOD_STUDIO_GEO_PART} };
static const Module MOD_studio_geo = {
    .name = "studio_geo",
    .desc = "game studio: geometry processing; its generated shapes are test data, not game assets",
    .needs = "studio",
    MOD_LIST(plugs, MOD_STUDIO_GEO_PLUGS),
};
