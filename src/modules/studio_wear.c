/* ---------- modulo studio_wear: o guarda-roupa: qualquer roupa descrita em palavras, em qualquer pessoa do estudio (docs/body/wardrobe.md) ---------- */
#include "studio/wear/cmd.c"
static const StMaker MOD_STUDIO_WEAR_PART = {NULL, "", "any clothing from words, cut to a person", "", 1, "wear", sw_main};
static const ModPlug MOD_STUDIO_WEAR_PLUGS[] = { {"studio.part", &MOD_STUDIO_WEAR_PART} };
#include "studio/wear/tool.c"
static const CtTool MOD_STUDIO_WEAR_TOOLS[] = {
    {"StudioWear", ct_stwear, 0, CT_STWEAR_DESC, CT_STWEAR_PROPS, "", CTF_STEP},
};
static const Module MOD_studio_wear = {
    .name = "studio_wear",
    .desc = "game studio: the wardrobe: any clothing described in words (medieval, modern, armor, shoes, hats), cut to any person, reusable and ready for FiveM",
    .needs = "studio,studio_import,studio_gen",
    MOD_LIST(tools, MOD_STUDIO_WEAR_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_WEAR_PLUGS),
    .data = "the folder it is given; more pieces in ~/.katana/wear/*.wear; people come from the module body",
};
