/* ---------- studio/horse/all.c: cavalo por codigo, com andamentos e cavaleiro (docs/studio/horse.md) ---------- */
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "studio/horse/body.c"      /* o corpo como campo; ossos e pesos */
#include "studio/horse/mesh.c"      /* pele, casco, olho: malha */
#include "studio/horse/coat.c"      /* pelagem e texturas */
#include "studio/horse/hair.c"      /* crina e rabo */
#include "studio/horse/tack.c"      /* sela e arreios */
#include "studio/horse/gait.c"      /* andamentos */
#include "studio/horse/make.c"      /* do pedido ao modelo */
#include "studio/horse/rider.c"     /* o cavaleiro na sela */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
