/* ---------- modulo studio_horse: cavalos por codigo, com esqueleto, andamentos e cavaleiro na sela (docs/studio/horse.md) ---------- */
#include "studio/horse/all.c"
#include "studio/horse/order.c"      /* o pedido em palavras, os fatos para o jogo e o cavaleiro */
static const StMaker MOD_STUDIO_HORSE_PART = {NULL, "", "a horse made by the engine, with saddle, skeleton, gaits, and the movements of its rider", "", 1, "horse", ho_main};
static const ModPlug MOD_STUDIO_HORSE_PLUGS[] = { {"studio.part", &MOD_STUDIO_HORSE_PART} };
#include "studio/horse/tool.c"
static const CtTool MOD_STUDIO_HORSE_TOOLS[] = {
    {"StudioHorse", ct_sthorse, 0, CT_STHORSE_DESC, CT_STHORSE_PROPS, "\"request\"", CTF_STEP, NULL, "*"},      /* outras chaves (docs/studio/horse.md) passam */
};
static const Module MOD_studio_horse = {
    .name = "studio_horse",
    .desc = "game studio: horses made by the engine from a short request, with skeleton, gaits, tack, and a rider bound to the saddle in every gait, with sword and bow",
    .needs = "studio, studio_geo, studio_import, studio_motion",
    MOD_LIST(tools, MOD_STUDIO_HORSE_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_HORSE_PLUGS),
    .request = ho_hint,
    .data = "the folder it is given",
};
