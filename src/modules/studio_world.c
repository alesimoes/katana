/* ---------- modulo studio_world: ambientes urbanos e rurais do estudio (docs/studio/world.md) ---------- */
#include "body/world_all.c"
#include "studio/world/tool.c"
#ifndef _WIN32
#include "studio/world/dress.c"
static const StMaker MOD_STUDIO_WORLD_PART = {wd_make, WD_KINDS, WORLD_HELP, WORLD_SAMPLE, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_WORLD_PLUGS[] = { {"studio.part", &MOD_STUDIO_WORLD_PART} };
#endif
static const CtTool MOD_STUDIO_WORLD_TOOLS[] = {
    {"StudioWorld", ct_stworld, 0, CT_STWORLD_DESC, CT_STWORLD_PROPS, "\"kind\", \"out\"", CTF_STEP, NULL, "*"},      /* outras chaves da descricao passam: a parte confere */
};
static const Module MOD_studio_world = {
    .name = "studio_world",
    .desc = "game studio: cities, hillsides, farms, terrain and buildings, with your realistic models and textures in them",
    .needs = "studio, studio_materials",
    MOD_LIST(tools, MOD_STUDIO_WORLD_TOOLS),
#ifndef _WIN32
    MOD_LIST(plugs, MOD_STUDIO_WORLD_PLUGS),
#endif
};
