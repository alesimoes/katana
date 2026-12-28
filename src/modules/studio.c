/* ---------- modulo studio: jogos inteiros a partir de uma descricao (docs/studio/architecture.md) ----------
 * So a espinha: descricao, fases, conferencia, jogador automatico. As partes (importacao, materiais, som, ...) sao modulos proprios,
 * studio_<parte>.c, que se encaixam em "studio.part"; a espinha funciona com qualquer combinacao delas. */
#include "studio/play/all.c"            /* play.h e o pacote .kpak, comuns a simulacao, desenho e conferencia (docs/studio/pack.md) */
#include "studio/all.c"                 /* katana studio: monta, confere, joga e corrige */
#include "studio/tool.c"                /* a ferramenta Studio */
#ifndef _WIN32
static const StMaker *stu_part_at(int k) { return mod_plug("studio.part", k); }
#endif

static const CtTool MOD_STUDIO_TOOLS[] = {
    {"Studio", ct_studio, 0, CT_STUDIO_DESC, CT_STUDIO_PROPS, CT_STUDIO_REQ, CTF_STEP, "game!"},
};
static const ModCmd MOD_STUDIO_CMDS[] = {
    {"studio", studio_main, "  katana studio make|status|catalog|glb|import   jogos inteiros a partir de uma descricao, jogados e corrigidos sozinhos (katana studio help)\n"},
};
static const ModSkill MOD_STUDIO_SKILLS[] = { {"studio", NULL, studio_skill_text} };
static const Module MOD_studio = {
    .name = "studio",
    .desc = "game studio: a whole game from a description, built, checked, played and repaired by the program",
    MOD_LIST(tools, MOD_STUDIO_TOOLS),
    MOD_LIST(cmds, MOD_STUDIO_CMDS),
    MOD_LIST(skills, MOD_STUDIO_SKILLS),
    .data = "the project folder it is given",
};
