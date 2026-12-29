/* ---------- modulo studio_make: qualquer objeto a partir de uma frase, ate o recurso de FiveM (docs/studio/make-object.md) ---------- */
#include "studio/object/words.c"      /* o pedido em palavras */
#include "studio/object/shape.c"      /* taco, caixa, barril e tambor por codigo */
#include "studio/object/cut.c"        /* o objeto recortado da imagem */
#include "studio/object/cmd.c"        /* as etapas: imagem, 3D, acabamento, recurso */
#include "studio/object/tool.c"
static const StMaker MOD_STUDIO_MAKE_PART = {NULL, "", "any object from one sentence, ready for a game or as a FiveM resource", "", 1, "make-object", ob_main};
static const ModPlug MOD_STUDIO_MAKE_PLUGS[] = { {"studio.part", &MOD_STUDIO_MAKE_PART} };
static const CtTool MOD_STUDIO_MAKE_TOOLS[] = {
    {"StudioMake", ct_stmake, 0, CT_STMAKE_DESC, CT_STMAKE_PROPS, "\"request\"", CTF_STEP},
};
static const Module MOD_studio_make = {
    .name = "studio_make",
    .desc = "game studio: any object from one sentence or one photo: picture, 3D shape, finish and FiveM resource in one step",
    .needs = "studio,studio_finish,trellis",
    MOD_LIST(tools, MOD_STUDIO_MAKE_TOOLS),
    MOD_LIST(plugs, MOD_STUDIO_MAKE_PLUGS),
    .request = ob_hint,
    .data = "objects/<name>, or the folder it is given; the resources folder of the FiveM server, when it is configured",
};
