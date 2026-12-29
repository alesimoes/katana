/* ---------- body/world_all.c: ambientes urbanos e rurais procedurais (tipos do estudio; docs/studio/world.md) ----------
 * Incluido por src/modules/studio_world.c e pelo teste isolado tools/worldtest/main.c; nao depende do resto do katana. Prefixos wo_/Wo/WO_.
 * Metros, Y para cima, frente de cada objeto em +Z (glTF). O mesmo pedido com a mesma semente grava os mesmos bytes: por isso
 * as contas saem do -ffast-math e do FMA automatico do resto do binario. */
#include "../studio/api.h"
#pragma GCC push_options
#pragma GCC optimize("no-fast-math", "fp-contract=off")
#ifdef __clang__
#pragma float_control(precise, on, push)
#pragma clang fp contract(off)
#endif
#include "world_core.c"      /* memoria, erro, aleatorio por semente, ruido */
#include "world_scale.c"     /* medidas humanas com fonte; materiais por superficie */
#include "world_part.c"      /* pecas (caixa, cilindro, copa, prisma), entidades, registros para a conferencia */
#include "world_terrain.c"   /* relevo, erosao, drenagem, rios */
#include "world_nature.c"    /* arvores, arbustos, pedras, distribuicao */
#include "world_furniture.c" /* mobiliario urbano */
#include "world_shape.c"     /* formas curvas: caixa arredondada, almofada, torneado, cano, perfil */
#include "world_items.c"     /* moveis e objetos de dentro de casa */
#include "world_house.c"     /* paredes com vaos, lajes, escadas, janelas */
#include "world_rooms.c"     /* arranjo por comodo, acabamento, luminarias */
#include "world_plan.c"      /* um andar, telhado, planta, construcao inteira */
#include "world_facade.c"    /* acabamento da fachada por estilo: molduras, base, cornijas, telhas, calhas */
#include "world_city.c"      /* quarteiroes, calcadas, lotes */
#include "world_hill.c"      /* moradias densas de encosta */
#include "world_rural.c"     /* fazenda: estrada, ponte, sede, lavouras, cercas */
#include "world_era_core.c"  /* outras epocas (docs/studio/medieval.md): tabela, paredes, torres, telhados */
#include "world_era_prop.c"  /* objetos e moveis de epoca */
#include "world_era_house.c" /* casas, taverna, ferraria, igreja, moinho, salao, torre de menagem */
#include "world_era_realm.c" /* castelo, fosso, vila, campos: o lugar inteiro */
#include "world_check.c"     /* invariantes medidos na geometria pronta */
#include "world_glb.c"       /* grava o GLB */
#include "world_make.c"      /* tipos, parametros, nivel de detalhe dentro do teto de triangulos */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
