/* ---------- studio/geo/all.c: nucleo de geometria do estudio (docs/studio/geometry.md), na ordem em que as partes dependem ----------
 * Incluido por src/katana.c e pelo teste isolado tools/geotest/main.c (nao depende do resto do katana).
 * O katana compila com -ffast-math; aqui as contas precisam da ordem escrita e das margens de erro. */
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "studio/api.h"
#include "geo.h"
#include "core.c"       /* malha, mapa de arestas, conferencia */
#include "cdt.c"        /* triangulacao com arestas obrigatorias */
#include "poly.c"       /* poligonos com furos, extrusao, torno, varredura */
#include "bvh.c"        /* raio, ponto mais proximo, dentro ou fora, cruzamentos */
#include "subdiv.c"     /* Loop, Catmull-Clark */
#include "prim.c"       /* primitivas */
#include "normal.c"     /* normais e tangentes */
#include "simplify.c"   /* simplificacao e niveis de detalhe */
#include "boolean.c"    /* booleanas exatas */
#include "repair.c"     /* conserto */
#include "remesh.c"     /* triangulos iguais, campos, voxels */
#include "uv.c"         /* planificacao e empacotamento */
#include "glb.c"        /* cena, GLB */
#include "kinds.c"      /* pecas que o modelo pede pelo nome */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
