/* ---------- modulo studio_view: ver o que foi criado: renderizador na CPU e pagina 3D (docs/studio/view.md) ---------- */
#include "studio/view/all.c"
#include "studio/view/tool.c"
static const StMaker MOD_STUDIO_VIEW_PART = {ST_MAKER_VIEW, 0, NULL, NULL};
static const ModPlug MOD_STUDIO_VIEW_PLUGS[] = { {"studio.part", &MOD_STUDIO_VIEW_PART} };
static const CtTool MOD_STUDIO_VIEW_TOOLS[] = {
    {"StudioRender", ct_strender, 0, CT_STRENDER_DESC, CT_STRENDER_PROPS, "\"file\", \"out\"", CTF_STEP, NULL, "*"},      /* outras chaves da descricao passam: a parte confere */
};
static const Module MOD_studio_view = {
    .name = "studio_view",
    .desc = "game studio: pictures and a 3D page of a model file",
    .needs = "studio",
    MOD_LIST(tools, MOD_STUDIO_VIEW_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_VIEW_PLUGS),
};
