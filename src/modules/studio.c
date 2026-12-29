/* ---------- modulo studio: jogos inteiros a partir de uma descricao (docs/studio/architecture.md) ----------
 * So a espinha: descricao, fases, conferencia, jogador automatico. As partes (importacao, materiais, som, ...) sao modulos proprios,
 * studio_<parte>.c, que se encaixam em "studio.part"; a espinha funciona com qualquer combinacao delas. */
#include "studio/play/all.c"            /* play.h e o pacote .kpak, comuns a simulacao, desenho e conferencia (docs/studio/pack.md) */
#include "studio/all.c"                 /* katana studio: monta, confere, joga e corrige */
#include "studio/tool.c"                /* a ferramenta Studio */
#include "studio/compare.c"             /* katana studio compare: duas tecnicas contra uma referencia */
#include "studio/tools.c"               /* uma ferramenta por capacidade; as das partes estao no modulo de cada uma */
#include "studio/guide/guide.c"        /* o guia das ferramentas, para qualquer agente (docs/studio/guide.md) */
static const StMaker *stu_part_at(int k) { return mod_plug("studio.part", k); }
static const StTech *stu_tech_at(int k) { return mod_plug("studio.tech", k); }
static const StMaker MOD_STUDIO_COMPARE = {NULL, "", "two techniques for a part, or two pictures, against a reference picture", "", 1, "compare", stu_compare_cmd};
static const StMaker MOD_STUDIO_GUIDE = {NULL, "", "the guide: which tool for which request, recipes, one page per tool", "", 1, "guide", gd_main};
static const ModPlug MOD_STUDIO_PLUGS[] = { {"studio.part", &MOD_STUDIO_COMPARE}, {"studio.part", &MOD_STUDIO_GUIDE}, {"guide", &GD_GUIDE} };

static const CtTool MOD_STUDIO_TOOLS[] = {
    {"Studio", ct_studio, 0, CT_STUDIO_DESC, CT_STUDIO_PROPS, CT_STUDIO_REQ, CTF_STEP, "game!"},
    {"StudioParts", ct_stparts, 0, CT_STPARTS_DESC, CT_STPARTS_PROPS, "\"op\"", CTF_STEP},
    {"StudioCompare", ct_stcomp, 0, CT_STCOMP_DESC, CT_STCOMP_PROPS, "\"reference\", \"a\", \"b\", \"out\"", CTF_STEP},
    {"StudioHair", ct_sthair, 0, CT_STHAIR_DESC, CT_STHAIR_PROPS, "\"file\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioLight", ct_stlight, 0, CT_STLIGHT_DESC, CT_STLIGHT_PROPS, "\"out\"", CTF_STEP, NULL, "*"},
    {"StudioClusters", ct_stclus, 0, CT_STCLUS_DESC, CT_STPARTFILE_PROPS, "\"file\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioDisplacement", ct_stdisp, 0, CT_STDISP_DESC, CT_STPARTFILE_PROPS, "\"file\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioCurves", ct_stcurv, 0, CT_STCURV_DESC, CT_STPARTFILE_PROPS, "\"file\", \"part\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioSplats", ct_stspla, 0, CT_STSPLA_DESC, CT_STSPLA_PROPS, "\"file\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioVolume", ct_stvolu, 0, CT_STVOLU_DESC, CT_STEFFECT_PROPS, "\"look\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioParticles", ct_stpart, 0, CT_STPART_DESC, CT_STEFFECT_PROPS, "\"look\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioLayers", ct_stlaye, 0, CT_STLAYE_DESC, CT_STPARTFILE_PROPS, "\"file\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioCloth", ct_stclot, 0, CT_STCLOT_DESC, CT_STPARTFILE_PROPS, "\"file\", \"out\"", CTF_STEP, NULL, "*"},
    {"StudioMechanics", ct_stmech, 0, CT_STMECH_DESC, CT_STMECH_PROPS, "\"kind\", \"out\"", CTF_STEP, "game!"},
    {"StudioTest", ct_sttest, 0, CT_STTEST_DESC, CT_STTEST_PROPS, "\"folder\"", CTF_STEP},
};
static const ModCmd MOD_STUDIO_CMDS[] = {
    {"studio", studio_main, "  katana studio make|status|catalog|glb|import|draw   jogos inteiros a partir de uma descricao, jogados e corrigidos sozinhos (katana studio help)\n"},
};
static const ModSkill MOD_STUDIO_SKILLS[] = { {"studio", NULL, studio_skill_text}, {"studio-guide", NULL, gd_skill_index, gd_skill} };
static const Module MOD_studio = {
    .name = "studio",
    .desc = "game studio: a whole game from a description, built, checked, played and repaired by the program",
    MOD_LIST(tools, MOD_STUDIO_TOOLS),
    MOD_LIST(cmds, MOD_STUDIO_CMDS),
    MOD_LIST(skills, MOD_STUDIO_SKILLS),
    MOD_LIST(plugs, MOD_STUDIO_PLUGS),
    .data = "the project folder it is given",
};
