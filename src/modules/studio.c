/* ---------- modulo studio: jogos inteiros a partir de uma descricao, pecas, importacao e o renderizador na placa (docs/studio.md) ---------- */
#include "studio/audio/all.c"            /* som (docs/studio/audio.md), prefixo snd_ */
#include "studio/geo/all.c"              /* geometria e pecas (docs/studio/geometry.md), prefixos geo_/Geo */
#include "studio/mat/all.c"              /* materiais e texturas (docs/studio/materials.md) */
#include "studio/phys/all.c"             /* fisica de jogo (docs/studio/physics.md), prefixo gp_ */
#include "studio/view/all.c"             /* renderizador na CPU e pagina 3D (docs/studio/view.md) */
#include "studio/gpu/all.c"              /* renderizador na placa, em processo proprio (docs/studio/renderer.md) */
#include "studio/play/all.c"             /* play.h e o pacote .kpak (docs/studio/pack.md) */
#include "studio/import/all.c"           /* modelos de fora (docs/studio-import.md) */
#include "studio/module.c"               /* a ferramenta Studio */
#include "studio/all.c"                  /* a espinha (docs/studio/architecture.md); acha as pecas por ST_MAKER_* */

static const CtTool MOD_STUDIO_TOOLS[] = {
    {"Studio", ct_studio, 0, CT_STUDIO_DESC, CT_STUDIO_PROPS, CT_STUDIO_REQ, CTF_WRITE, "game"},
};
static const ModCmd MOD_STUDIO_CMDS[] = {
    {"studio", studio_main, "  katana studio make|status|catalog|glb|import|draw   jogos inteiros a partir de uma descricao, jogados e corrigidos sozinhos (katana studio help)\n"},
};
static const ModSkill MOD_STUDIO_SKILLS[] = { {"studio", NULL, studio_skill_text} };
static const Module MOD_studio = {
    .name = "studio",
    .desc = "whole games from a description, with 3D parts, imported models and the renderer",
    .needs = "game",
    MOD_LIST(tools, MOD_STUDIO_TOOLS),
    MOD_LIST(cmds, MOD_STUDIO_CMDS),
    MOD_LIST(skills, MOD_STUDIO_SKILLS),
};
