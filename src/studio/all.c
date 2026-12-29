/* ---------- studio: jogos feitos pelo proprio katana (docs/studio/architecture.md) ----------
 * Incluido por src/modules/studio.c; as partes sao modulos proprios e chegam pelo encaixe studio.part (api.h). */
#include "studio/api.h"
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
#include "studio/ship.c"      /* do modelo ao recurso de FiveM instalado: katana studio ship */
#include "studio/cycle.c"     /* jogar, corrigir, abrir a pagina; katana studio */
