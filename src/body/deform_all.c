/* ---------- body/deform_all.c: deformacao (docs/body/deform.md), na ordem em que as partes dependem ----------
 * Pele, musculo, gordura, roupa, armadura, penas e materiais. Incluido por src/body/all.c e por tools/deformtest/main.c;
 * nao depende do resto do katana nem dos outros modulos de src/body: conversa com eles por GLB (docs/body/rig.md).
 * O katana compila com -ffast-math; aqui a ordem das somas e as comparacoes ficam como escritas (o mesmo pedido da os mesmos bytes). */
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "studio/api.h"
#include "deform_core.c"     /* vetor, quaternio, matriz, memoria e erro do pedido, JSON */
#include "deform_mesh.c"     /* malha, BVH, distancia com sinal, intersecao, surface nets, corte */
#include "deform_glb.c"      /* GLB de entrada e de saida, PNG */
#include "deform_skin.c"     /* esqueleto, papeis das juntas, animacao, skinning linear e quaternio dual */
#include "deform_soft.c"     /* musculo de volume constante, balanco da gordura */
#include "deform_cloth.c"    /* tecido XPBD, contato, atrito */
#include "deform_mat.c"      /* materiais e texturas */
#include "deform_feather.c"  /* penas */
#include "deform_wear.c"     /* molde das roupas e pesos */
#include "deform_armor.c"    /* placas rigidas articuladas */
#include "deform_dummy.c"    /* bonecos simples */
#include "deform_make.c"     /* o pedido inteiro: corpo entra, corpo vestido sai */
#include "deform_studio.c"   /* contrato do estudio: tipos dressed e cloth */
#pragma GCC diagnostic pop
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
