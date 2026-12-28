/* ---------- modulo studio_view: ver o que foi criado: renderizador na CPU e pagina 3D (docs/studio/view.md) ---------- */
#include "studio/view/all.c"
static const StMaker MOD_STUDIO_VIEW_PART = {ST_MAKER_VIEW, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_VIEW_PLUGS[] = { {"studio.part", &MOD_STUDIO_VIEW_PART} };
static const Module MOD_studio_view = {
    .name = "studio_view",
    .desc = "game studio: pictures and a 3D page of a model file",
    .needs = "studio",
    MOD_LIST(plugs, MOD_STUDIO_VIEW_PLUGS),
};
