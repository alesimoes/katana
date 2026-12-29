/* ---------- estudio, ver: o katana olha o que criou, sem programa de fora (docs/studio/view.md) ----------
 * Um GLB vira imagem (folha de vistas, volta completa, quadros de uma animacao) feita aqui na CPU, ou uma pagina que abre no navegador. */
#include "studio/api.h"
#include "studio/view/math.c"       /* vetores, matrizes, quaternios */
#include "studio/view/gltf.c"       /* leitura do GLB */
#include "studio/view/pose.c"       /* animacao, pele, formas -> vertices do mundo */
#include "studio/view/raster.c"     /* camera, texturas, passada de profundidade */
#include "studio/view/light.c"      /* luz de dentro: raios, sombra das lampadas, luz indireta, espelho */
#include "studio/view/shade.c"      /* material, luz, sombra, uma vista */
#include "studio/view/sheet.c"      /* letras, esqueleto, PNG */
#include "studio/view/make.c"       /* o pedido e a pagina */
#define ST_MAKER_VIEW view_make, "sheet|turntable|animation|page", "pictures (.png) or a 3D page (.html) of a model file", "{\"kind\":\"sheet\",\"glb\":\"parts/hero.glb\"}"
