/* ---------- modulo studio_city: cidade real a partir do OpenStreetMap e de um relevo (docs/studio/city.md) ---------- */
#include "body/city_all.c"
#include "studio/city/tool.c"
static const StMaker MOD_STUDIO_CITY_PART = {ct_city_make, "citymap", CITY_HELP, CITY_SAMPLE, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_CITY_PLUGS[] = { {"studio.part", &MOD_STUDIO_CITY_PART} };
static const CtTool MOD_STUDIO_CITY_TOOLS[] = {
    {"StudioCity", ct_stcity, 0, CT_STCITY_DESC, CT_STCITY_PROPS, "\"map\", \"out\"", CTF_STEP, NULL, "*"},      /* outras chaves da descricao passam: a parte confere */
};
static const Module MOD_studio_city = {
    .name = "studio_city",
    .desc = "game studio: a real place from OpenStreetMap and relief files, with its streets, buildings and water",
    .needs = "studio, studio_materials, studio_world",
    MOD_LIST(tools, MOD_STUDIO_CITY_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_CITY_PLUGS),
};
