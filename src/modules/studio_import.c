/* ---------- modulo studio_import: modelos de fora viram pecas de jogo (docs/studio-import.md) ---------- */
#include "studio/import/all.c"
#include "studio/import/tool.c"
#ifndef _WIN32
static const StMaker MOD_STUDIO_IMPORT_PART = {ST_MAKER_IMPORT, 0, "import", si_main};
static const ModPlug MOD_STUDIO_IMPORT_PLUGS[] = { {"studio.part", &MOD_STUDIO_IMPORT_PART} };
#endif
static const CtTool MOD_STUDIO_IMPORT_TOOLS[] = {
    {"StudioModel", ct_stmodel, 0, CT_STMODEL_DESC, CT_STMODEL_PROPS, "\"file\"", CTF_STEP},
    {"StudioAnimation", ct_stanim, 0, CT_STANIM_DESC, CT_STANIM_PROPS, "\"op\", \"file\", \"out\"", CTF_STEP},
    {"StudioScene", ct_stscene, 0, CT_STSCENE_DESC, CT_STSCENE_PROPS, "\"project\", \"scene\", \"file\"", CTF_STEP},
    {"StudioExport", ct_stexport, 0, CT_STEXPORT_DESC, CT_STEXPORT_PROPS, "\"engine\", \"project\", \"file\"", CTF_STEP},
};
static const Module MOD_studio_import = {
    .name = "studio_import",
    .desc = "game studio: models made elsewhere (GLB, glTF, OBJ, FBX) become game parts, with every triangle kept",
    .needs = "studio",
    MOD_LIST(tools, MOD_STUDIO_IMPORT_TOOLS),
#ifndef _WIN32
    MOD_LIST(plugs, MOD_STUDIO_IMPORT_PLUGS),
#endif
};
