/* ---------- studio: jogos feitos pelo proprio katana (docs/studio/architecture.md) ----------
 * Incluido por src/modules/studio.c; as partes sao modulos proprios e chegam pelo encaixe studio.part (api.h). */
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
#include "studio/parts.c"     /* classe de material e tecnica de cada parte */
#include "studio/part.c"      /* katana studio part: uma peca so, conferida */
#include "studio/cycle.c"     /* jogar, corrigir, abrir a pagina; katana studio */
#endif
