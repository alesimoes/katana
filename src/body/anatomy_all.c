/* ---------- body/anatomy_all.c: a parte de anatomia (docs/body/rig.md, docs/body/anatomy.md) ----------
 * O que oferece aos vizinhos de src/body: an_build, an_free, an_bone (anatomy.h), an_glb_write e an_make. */
#include <stdarg.h>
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
#include "body/anatomy_glb.c"         /* GLB com esqueleto, pesos, musculos e medidas */
#include "body/anatomy_make.c"        /* o pedido do estudio */
#pragma GCC pop_options
