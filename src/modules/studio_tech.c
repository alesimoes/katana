/* ---------- modulo studio_tech: tecnicas de imagem do estudio: camadas, microrrelevo, tecido, splats, volumes (docs/studio/techniques.md) ---------- */
#include "studio/tech/all.c"
static const ModCmd MOD_STUDIO_TECH_CMDS[] = {
    {"studio-tech", tq_main, "  katana studio-tech shade|...   tecnicas de imagem do estudio, com imagem de referencia (katana studio-tech mostra todas)\n"},
};
static const Module MOD_studio_tech = {
    .name = "studio_tech",
    .desc = "studio techniques: layered materials, micro displacement, cloth, splats, volumes, with CPU reference pictures",
    MOD_LIST(cmds, MOD_STUDIO_TECH_CMDS),
};
