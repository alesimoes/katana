/* ---------- modulo studio_import: modelos de fora viram pecas de jogo (docs/studio-import.md) ---------- */
#include "studio/import/all.c"
#ifndef _WIN32
static const StMaker MOD_STUDIO_IMPORT_PART = {ST_MAKER_IMPORT, 0, "import", si_main};
static const ModPlug MOD_STUDIO_IMPORT_PLUGS[] = { {"studio.part", &MOD_STUDIO_IMPORT_PART} };
#endif
static const Module MOD_studio_import = {
    .name = "studio_import",
    .desc = "game studio: models made elsewhere (GLB, glTF, OBJ, FBX) become game parts, with every triangle kept",
    .needs = "studio",
#ifndef _WIN32
    MOD_LIST(plugs, MOD_STUDIO_IMPORT_PLUGS),
#endif
};
