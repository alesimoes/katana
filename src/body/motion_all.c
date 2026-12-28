/* ---------- body/motion_all.c: movimento e colisao (docs/body/engines.md), na ordem em que as partes dependem ----------
 * Incluido por src/modules/studio_motion.c e pelo teste isolado tools/motiontest/main.c (o modulo nao depende do resto do katana).
 * Unidades: metro, segundo, quilograma, radiano. Y para cima, frente do personagem em +Z, esquerda em +X (glTF 2.0).
 * Escrito a partir da literatura (referencias em docs/body/engines.md); nenhum codigo de motor de jogo foi lido ou copiado.
 * O katana compila com -ffast-math; aqui as comparacoes com infinito e a ordem das somas precisam ficar como escritas. */
#include <stddef.h>
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"      /* biblioteca: nem toda funcao e chamada pelo maker */
#include "motion_base.c"      /* vetor, quaternio, transformacao, gerador aleatorio, memoria */
#include "motion_shape.c"     /* formas convexas: nucleo mais raio, suporte, caixa envolvente, inercia */
#include "motion_broad.c"     /* fase larga: varredura e poda, arvore dinamica de caixas */
#include "motion_narrow.c"    /* fase estreita: GJK, EPA, SAT com recorte, varredura continua */
#include "motion_surface.c"   /* materiais de superficie, combinacao de atrito, rampa e frenagem */
#include "motion_world.c"     /* cenario estatico: raio, varredura, sobreposicao; rampas, escadas, relevo */
#include "motion_rigid.c"     /* corpos rigidos com impulsos sequenciais */
#include "motion_character.c" /* controlador de personagem com capsula */
#include "motion_skel.c"      /* esqueletos: humano, cachorro, gato, cavalo, ave */
#include "motion_ik.c"        /* cinematica inversa: dois ossos, FABRIK */
#include "motion_gait.c"      /* marchas, voo e as outras animacoes do formato comum */
#include "motion_glb.c"       /* exportacao glTF 2.0 binario */
#include "motion_make.c"      /* o maker do estudio */
#pragma GCC diagnostic pop
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
