/* ---------- modulo studio_physics: fisica de jogo do estudio (docs/studio/physics.md); a fisica cientifica e o modulo physics ---------- */
#include "studio/phys/all.c"
#include "studio/phys/tool.c"
static const StMaker MOD_STUDIO_PHYSICS_PART = {ST_MAKER_PHYS, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_PHYSICS_PLUGS[] = { {"studio.part", &MOD_STUDIO_PHYSICS_PART} };
static const CtTool MOD_STUDIO_PHYSICS_TOOLS[] = {
    {"StudioPhysics", ct_stphys, 0, CT_STPHYS_DESC, CT_STPHYS_PROPS, "\"kind\", \"out\"", CTF_STEP, NULL, "*"},      /* outras chaves da descricao passam: a parte confere */
};
static const Module MOD_studio_physics = {
    .name = "studio_physics",
    .desc = "game studio: rigid bodies, fracture, ragdoll, vehicles and fluids, baked into animations",
    .needs = "studio",
    MOD_LIST(tools, MOD_STUDIO_PHYSICS_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_PHYSICS_PLUGS),
};
