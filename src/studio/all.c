/* ---------- studio: jogos feitos pelo proprio katana (docs/studio/architecture.md) ----------
 * Incluido depois de todos os modulos de pecas (src/body, src/studio/<modulo>), que se anunciam por ST_MAKER_* (api.h). */
#include "studio/api.h"
#ifdef _WIN32
static int studio_main(int argc, char **argv) { (void)argc; (void)argv; fprintf(stderr, "katana studio: only on Linux\n"); return 2; }
static char *studio_skill_text(void) { return NULL; }
#else
#ifndef KATANA_BUILD
#define KATANA_BUILD "?"
#endif
#include "studio/json.c"      /* arvore JSON, mescla, arquivos, sorteio com semente */
#include "studio/glb.c"       /* conferencia de GLB */
#include "studio/shape.c"     /* pecas de formas simples */
#include "studio/spec.c"      /* game.json -> descricao completa */
#include "studio/level.c"     /* fases */
#include "studio/build.c"     /* arquivos do projeto, pecas, estado em disco */
#include "studio/cycle.c"     /* jogar, corrigir, abrir a pagina; katana studio */
#endif
