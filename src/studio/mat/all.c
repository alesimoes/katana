/* ---------- studio/mat/all.c: materiais e texturas do estudio (docs/studio/materials.md), na ordem em que as partes dependem ----------
 * Incluido por src/katana.c depois de compute/deflate.c, vision/jpeg.c e tools/render.c, e pelo teste isolado tools/mattest (MTL_ALONE).
 * O katana compila com -ffast-math; aqui as contas ficam como escritas: a mesma semente tem de dar os mesmos bytes. */
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "core.c"       /* erro, memoria, threads, sorteio, JSON, PNG, borrado */
#include "gen.c"        /* geradores periodicos: ruido, celulas, tijolos, tecido, trico, madeira, fios, formas soltas */
#include "graph.c"      /* linguagem do grafo: filtros, leitura e calculo */
#include "derive.c"     /* normal, oclusao por raios, rugosidade; imagem -> textura sem emenda */
#include "presets.c"    /* materiais prontos */
#include "glb.c"        /* GLB: leitura, escrita, material embutido, UV por caixa, formas */
#include "link.c"       /* gerador de imagem da casa */
#include "make.c"       /* entrada: contrato de studio/api.h */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
