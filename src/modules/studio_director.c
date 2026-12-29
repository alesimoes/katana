/* ---------- modulo studio_director: o projeto de jogo: lugares, elenco, historia e missoes que crescem com o dono (docs/studio/director.md) ---------- */
#include "studio/director/all.c"
static const StMaker MOD_STUDIO_DIRECTOR_PART = {NULL, "", "a game project: places, cast, chapters and missions, built as a Godot game or a FiveM resource", "", 1, "project", dr_main_cmd};
static const ModPlug MOD_STUDIO_DIRECTOR_PLUGS[] = { {"studio.part", &MOD_STUDIO_DIRECTOR_PART} };
#include "studio/director/tool.c"
static const CtTool MOD_STUDIO_DIRECTOR_TOOLS[] = {
    {"GameProject", ct_gproject, 0, CT_GPROJ_DESC, CT_GPROJ_PROPS, "\"op\"", CTF_STEP, NULL, "*"},
    {"GameThing", ct_gthing, 0, CT_GTHING_DESC, CT_GTHING_PROPS, "\"type\", \"name\"", CTF_STEP, NULL, "*"},      /* outros campos (docs/studio/director.md) passam */
    {"GameChapter", ct_gchapter, 0, CT_GCHAP_DESC, CT_GCHAP_PROPS, "\"title\"", CTF_STEP, NULL, "*"},
    {"GameMission", ct_gmission, 0, CT_GMISS_DESC, CT_GMISS_PROPS, "\"title\"", CTF_STEP, NULL, "*"},
};
static const ModSkill MOD_STUDIO_DIRECTOR_SKILLS[] = { {"game-project", NULL, dr_skill_text} };
static const Module MOD_studio_director = {
    .name = "studio_director",
    .desc = "game studio: a game project with city, cast, chapters and missions that grows by conversation, playable in Godot",
    .needs = "studio",
    MOD_LIST(tools, MOD_STUDIO_DIRECTOR_TOOLS),
    MOD_LIST(skills, MOD_STUDIO_DIRECTOR_SKILLS),
    MOD_LIST(plugs, MOD_STUDIO_DIRECTOR_PLUGS),
    .data = "the project folder it is given",
};
