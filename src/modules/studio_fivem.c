/* ---------- modulo studio_fivem: um .glb vira recurso de FiveM, com os arquivos do jogo (docs/studio/fivem.md) ---------- */
#include "studio/fivem/all.c"
static const StMaker MOD_STUDIO_FIVEM_PART = {NULL, "", "a FiveM resource from a .glb", "", 1, "fivem", fv_main};
static const ModPlug MOD_STUDIO_FIVEM_PLUGS[] = { {"studio.part", &MOD_STUDIO_FIVEM_PART} };
static const CtTool MOD_STUDIO_FIVEM_TOOLS[] = {
    {"StudioFivem", ct_stfivem, 0, CT_STFIVEM_DESC, CT_STFIVEM_PROPS, "\"file\"", CTF_STEP},
};
static const Module MOD_studio_fivem = {
    .name = "studio_fivem",
    .desc = "game studio: a 3D model becomes a finished FiveM (GTA V) resource: game files, collision, manifest and metas; vehicles, props, interiors, people and clothes",
    .needs = "studio,studio_geo",
    MOD_LIST(tools, MOD_STUDIO_FIVEM_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_FIVEM_PLUGS),
};
