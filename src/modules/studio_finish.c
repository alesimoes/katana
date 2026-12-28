/* ---------- modulo studio_finish: qualquer modelo 3D pronto para jogo ou FiveM com um comando so (docs/studio/finish.md) ---------- */
#include "studio/finish/all.c"
#include "studio/finish/tool.c"
static const StMaker MOD_STUDIO_FINISH_PART = {NULL, "", "any model ready for a game", "", 1, "finish", smf_main};
static const ModPlug MOD_STUDIO_FINISH_PLUGS[] = { {"studio.part", &MOD_STUDIO_FINISH_PART} };
static const CtTool MOD_STUDIO_FINISH_TOOLS[] = {
    {"StudioFinish", ct_stfin, 0, CT_STFIN_DESC, CT_STFIN_PROPS, "\"file\", \"class\", \"out\"", CTF_STEP},
};
static const Module MOD_studio_finish = {
    .name = "studio_finish",
    .desc = "game studio: any model, also a heavy mesh made from a photo, becomes a game asset: clean mesh, UV, baked textures, distance copies, collision, scale, pivot, wheels",
    .needs = "studio,studio_geo,studio_import",
    MOD_LIST(tools, MOD_STUDIO_FINISH_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_FINISH_PLUGS),
    .data = "the folder it is given",
};
