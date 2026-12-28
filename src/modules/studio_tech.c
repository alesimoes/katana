/* ---------- modulo studio_tech: tecnicas de imagem do estudio: camadas, microrrelevo, tecido, splats, volumes (docs/studio/techniques.md) ---------- */
#include "studio/tech/all.c"
#ifndef _WIN32
#include "studio/tech/plug.c"        /* as tecnicas no encaixe studio.tech: as ferramentas do estudio passam a funcionar */
static const ModPlug MOD_STUDIO_TECH_PLUGS[] = { {"studio.tech", &TP_LAYERS}, {"studio.tech", &TP_DISP}, {"studio.tech", &TP_CLOTH}, {"studio.tech", &TP_SPLAT}, {"studio.tech", &TP_VOLUME}, {"studio.tech", &TP_PARTS} };
#endif
static const ModCmd MOD_STUDIO_TECH_CMDS[] = {
    {"studio-tech", tq_main, "  katana studio-tech shade|...   tecnicas de imagem do estudio, com imagem de referencia (katana studio-tech mostra todas)\n"},
};
static const Module MOD_studio_tech = {
    .name = "studio_tech",
    .desc = "studio techniques: layered materials, micro displacement, cloth, splats, volumes, with CPU reference pictures",
    .needs = "studio",
    MOD_LIST(cmds, MOD_STUDIO_TECH_CMDS),
#ifndef _WIN32
    MOD_LIST(plugs, MOD_STUDIO_TECH_PLUGS),
#endif
};
