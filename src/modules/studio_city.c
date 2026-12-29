/* ---------- modulo studio_city: cidade real a partir do OpenStreetMap e de um relevo (docs/studio/city.md) ---------- */
#include "body/city_all.c"
#include "studio/city/tool.c"
#include "studio/city/place.c"      /* nome do lugar -> mapa, relevo, contornos, fotos */
#include "studio/city/heights.c"    /* altura das construcoes medida do alto */
#include "studio/city/photo.c"      /* fotografia da cidade pronta */
#include "studio/city/cmd.c"        /* o comando inteiro */
static const StMaker MOD_STUDIO_CITY_PART = {ct_city_make, "citymap", CITY_HELP, CITY_SAMPLE, 0, "city", cf_verb};
static const ModPlug MOD_STUDIO_CITY_PLUGS[] = { {"studio.part", &MOD_STUDIO_CITY_PART} };
static const CtTool MOD_STUDIO_CITY_TOOLS[] = {
    {"StudioCity", ct_stcity, 0, CT_STCITY_DESC, CT_STCITY_PROPS, "\"out\"", CTF_STEP, NULL, "*"},      /* outras chaves da descricao passam: a parte confere */
};
static const ModSkill MOD_STUDIO_CITY_SKILLS[] = { {"real-city", NULL, ct_city_skill} };
static const Module MOD_studio_city = {
    .name = "studio_city",
    .desc = "game studio: any real place by its name: open map, relief, outlines and photos, turned into streets, buildings and water",
    .needs = "studio, studio_materials, studio_tech, studio_world",
    MOD_LIST(tools, MOD_STUDIO_CITY_TOOLS),
    MOD_LIST(skills, MOD_STUDIO_CITY_SKILLS),
    MOD_LIST(plugs, MOD_STUDIO_CITY_PLUGS),
};
