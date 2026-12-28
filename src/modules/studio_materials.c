/* ---------- modulo studio_materials: materiais e texturas do estudio (docs/studio/materials.md) ---------- */
#include "studio/mat/all.c"
static const StMaker MOD_STUDIO_MATERIALS_PART = {ST_MAKER_MAT, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_MATERIALS_PLUGS[] = { {"studio.part", &MOD_STUDIO_MATERIALS_PART} };
static const Module MOD_studio_materials = {
    .name = "studio_materials",
    .desc = "game studio: PBR materials and textures, put on imported models",
    .needs = "studio",
    MOD_LIST(plugs, MOD_STUDIO_MATERIALS_PLUGS),
    .data = "~/.katana/cache/textures",
};
