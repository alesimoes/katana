/* ---------- modulo studio_materials: materiais e texturas do estudio (docs/studio/materials.md) ---------- */
#include "studio/mat/all.c"
#include "studio/mat/tool.c"
static const StMaker MOD_STUDIO_MATERIALS_PART = {ST_MAKER_MAT, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_MATERIALS_PLUGS[] = { {"studio.part", &MOD_STUDIO_MATERIALS_PART} };
static const CtTool MOD_STUDIO_MATERIALS_TOOLS[] = {
    {"StudioMaterial", ct_stmat, 0, CT_STMAT_DESC, CT_STMAT_PROPS, "\"material\", \"out\"", CTF_STEP, NULL, "*"},      /* outras chaves da descricao passam: a parte confere */
};
static const Module MOD_studio_materials = {
    .name = "studio_materials",
    .desc = "game studio: PBR materials and textures, put on imported models",
    .needs = "studio",
    MOD_LIST(tools, MOD_STUDIO_MATERIALS_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_MATERIALS_PLUGS),
    .data = "~/.katana/cache/textures",
};
