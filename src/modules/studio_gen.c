/* ---------- modulo studio_gen: pessoa, objeto, veiculo ou cenario pronto com um pedido so; a qualidade mora no codigo (docs/studio/generate.md) ---------- */
#ifndef _WIN32
#include "studio/gen/all.c"
static const StMaker MOD_STUDIO_GEN_PART = {NULL, "", "a finished person, object, vehicle or scene", "", 1, "generate", sn_main};
static const ModPlug MOD_STUDIO_GEN_PLUGS[] = { {"studio.part", &MOD_STUDIO_GEN_PART} };
#endif
#include "studio/gen/tool.c"
static const CtTool MOD_STUDIO_GEN_TOOLS[] = {
    {"StudioCharacter", ct_stchar, 0, CT_STCHAR_DESC, CT_STCHAR_PROPS, "\"out\"", CTF_STEP, NULL, "*"},      /* outras chaves (docs/studio/generate.md) passam */
    {"StudioGenerate", ct_stgen, 0, CT_STGEN_DESC, CT_STGEN_PROPS, "\"kind\", \"model\", \"out\"", CTF_STEP, NULL, "*"},
};
static const Module MOD_studio_gen = {
    .name = "studio_gen",
    .desc = "game studio: finished characters, objects, vehicles and scenes from one request, with the quality chosen by the program",
    .needs = "studio,studio_import",
    MOD_LIST(tools, MOD_STUDIO_GEN_TOOLS),
#ifndef _WIN32
    MOD_LIST(plugs, MOD_STUDIO_GEN_PLUGS),
#endif
    .data = "the folder it is given; people come from the module body, hair from studio_gpu, pictures from studio_view",
};
