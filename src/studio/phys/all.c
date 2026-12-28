/* ---------- studio/phys/all.c: fisica de jogos do estudio (docs/studio/physics.md), na ordem em que as partes dependem ----------
 * Nao confundir com src/compute/phys_* (fisica cientifica). Incluido por src/katana.c antes de studio/all.c e pelo teste isolado
 * tools/studiophys/main.c; o modulo nao depende do resto do katana. Metros, quilos, segundos; Y para cima; personagem olha para +Z.
 * O katana compila com -ffast-math: aqui a ordem das contas e a escrita, para a mesma entrada dar sempre os mesmos bytes. */
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#elif defined(__GNUC__)
#pragma GCC push_options
#pragma GCC optimize("no-fast-math", "fp-contract=off")
#ifdef __clang__
#pragma float_control(precise, on, push)
#pragma clang fp contract(off)
#endif
#endif
#include "../api.h"
#include "base.c"        /* vetores, quaternios, matrizes, seno e raiz sem libm, sorteio, soma de conferencia */
#include "hull.c"        /* poliedro convexo: caixa, prisma, casco de pontos, corte por plano, massa e inercia */
#include "collide.c"     /* formas, contatos entre pares, raio; gancho para formas de fora */
#include "world.c"       /* mundo: pares, contatos, juntas, subpassos, ilhas e sono */
#include "wind.c"        /* vento: perfil, rajadas, turbulencia sem divergencia, zonas; arrasto */
#include "fracture.c"    /* pedacos de Voronoi, ligacoes, tensao, quebra em corpos */
#include "ragdoll.c"     /* boneco articulado de uma tabela de ossos; gente e quadrupede */
#include "vehicle.c"     /* carro: suspensao, pneu, motor, cambio, freio */
#include "particle.c"    /* particulas */
#include "fluid.c"       /* grade MAC: fumaca e agua (APIC); aguas rasas; empuxo */
#include "make.c"        /* pecas para a espinha: simula, grava o GLB com a animacao */
#if defined(__clang__)
#elif defined(__GNUC__)
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
#endif
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#define ST_MAKER_PHYS gp_make, "shatter|collapse|ragdoll|car|splash|smoke|burst", "simulated parts with a baked animation", "{\"kind\":\"shatter\",\"shape\":\"box\",\"pieces\":12}"
