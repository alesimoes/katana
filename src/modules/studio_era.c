/* ---------- modulo studio_era: lugares inventados de outras epocas; a primeira e a medieval (docs/studio/medieval.md) ---------- */
#include "studio/era/tool.c"
static const StMaker MOD_STUDIO_ERA_PART = {se_make, ERA_KINDS, ERA_HELP, ERA_SAMPLE, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_ERA_PLUGS[] = { {"studio.part", &MOD_STUDIO_ERA_PART} };
static const CtTool MOD_STUDIO_ERA_TOOLS[] = {
    {"StudioEra", ct_stera, 0, CT_STERA_DESC, CT_STERA_PROPS, "\"kind\", \"out\"", CTF_STEP, NULL, "*"},      /* outras chaves da descricao passam: a parte confere */
};
static const Module MOD_studio_era = {
    .name = "studio_era",
    .desc = "game studio: invented places of other ages, medieval first: castle with moat and drawbridge, village, church, tavern, smithy, fields, all furnished",
    .needs = "studio, studio_materials, studio_tech, studio_world, studio_city",
    MOD_LIST(tools, MOD_STUDIO_ERA_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_ERA_PLUGS),
};
