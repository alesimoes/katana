/* ---------- studio/fivem: um .glb vira recurso de servidor FiveM (docs/studio/fivem.md) ----------
 * Aqui: conferir o modelo contra o que o jogo aceita, escrever manifesto e metas, conferir os binarios do jogo que o plugin plugins/fivem
 * gera. O katana nao escreve .yft/.ytd: isso e do programa externo, que fica fora do repositorio. Prefixo fv_. */
#include "studio/fivem/check.c"      /* o modelo e os binarios */
#include "studio/fivem/meta.c"       /* fxmanifest.lua e os .meta */
#include "studio/fivem/cmd.c"        /* katana studio fivem */
#include "studio/fivem/tool.c"       /* ferramenta StudioFivem */
