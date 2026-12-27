/* ---------- body/all.c: corpos (docs/body/rig.md, docs/body/anatomy.md) ----------
 * Incluido por src/katana.c antes de studio/all.c, e pelo teste isolado tools/bodytest/main.c. */
#include "studio/api.h"
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#include "body/anatomy.h"
#include "body/anatomy_core.c"        /* vetores, ossos, curvas, leitura do pedido */
#include "body/anatomy_data.c"        /* medidas publicadas do corpo humano */
#include "body/anatomy_field.c"       /* a carne como campo implicito, perimetros */
#include "body/anatomy_mesh.c"        /* malha a partir do campo, costura, reducao, volume */
#include "body/anatomy_skin.c"        /* pesos de pele, olhos */
#include "body/anatomy_human.c"       /* humano: medidas, ossos, musculos, rosto, maos, pes */
#include "body/anatomy_build.c"       /* junta as etapas */
#include "body/anatomy_quad.c"        /* cachorro, gato, cavalo */
#include "body/anatomy_bird.c"        /* aves, com penas de voo */
#pragma GCC pop_options
