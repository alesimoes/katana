/* ---------- modulo studio_gpu: cabelo do estudio em curvas com massa interna (docs/studio/hair.md) ----------
 * O desenho de katana studio draw e a referencia na CPU; a camada da placa (vk.c, hair.c) esta em src/studio/gpu e ainda nao e usada por este comando. */
#ifndef _WIN32
#include "studio/gpu/all.c"
#include "studio/gpu/tech.c"
static const StMaker MOD_STUDIO_GPU_PART = {NULL, "", "a character with hair in curves", "", 1, "draw", sg_main};
static const StTech MOD_STUDIO_GPU_HAIR = {"hair", sg_tech_hair, NULL, "hair in curves over an inner mass", "StudioHair(file=\"parts/hero/hero.glb\", style=\"long wavy\", color=\"brown\", out=\"parts/hero/hero.kgroom\")"};
static const ModPlug MOD_STUDIO_GPU_PLUGS[] = { {"studio.part", &MOD_STUDIO_GPU_PART}, {"studio.tech", &MOD_STUDIO_GPU_HAIR} };
#endif
static const Module MOD_studio_gpu = {
    .name = "studio_gpu",
    .desc = "game studio: hair, eyebrows and lashes in curves, and the portrait of a character",
    .needs = "studio,studio_view",
#ifndef _WIN32
    MOD_LIST(plugs, MOD_STUDIO_GPU_PLUGS),
#endif
};
