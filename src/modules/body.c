/* ---------- modulo body: corpos: pessoa pelo plugin do Blender, animal por GLB do usuario, roupa, armadura e conferidor (docs/body/models.md) ---------- */
#include "body/all.c"

static const ModCmd MOD_BODY_CMDS[] = {
    {"body", body_main, "  katana body check <modelo.glb>   confere um personagem 3D (malha, esqueleto, pesos, roupa) e grava uma folha de imagens\n"
                        "  katana body make '<pedido em JSON>' <saida.glb>   pessoa realista (plugin do Blender) ou animal de um modelo seu, com roupa ou armadura\n"},
};
static const StMaker MOD_BODY_PART = {ST_MAKER_BODY, 0, NULL, NULL};
static const ModPlug MOD_BODY_PLUGS[] = { {"studio.part", &MOD_BODY_PART} };      /* o estudio acha o corpo por aqui; o modulo nao depende dele */
static const Module MOD_body = {
    .name = "body",
    .desc = "realistic 3D characters: people through the Blender plugin, your own models, clothes, armor, and a character check",
    MOD_LIST(cmds, MOD_BODY_CMDS),
    MOD_LIST(plugs, MOD_BODY_PLUGS),
    .data = "reads and writes the .glb and .png files named in the command; runs Blender (KATANA_BLENDER) to make a person",
};
