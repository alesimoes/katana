/* ---------- studio/hard: modelagem de superficie dura (docs/studio/vehicle.md) ----------
 * Serve a veiculos, armaduras, armas e props: superficie-mae densa com vincos -> cortes exatos por curvas projetadas -> painel com fresta,
 * borda arredondada, aba e forro. Usa studio/geo (GeoMesh, triangulacao, varredura, GLB). Metros, Y para cima. Prefixos hs_/Hs. */
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "studio/hard/curve.c"      /* curvas com vinco e raio, poligonos com distancia */
#include "studio/hard/surf.c"       /* superficie-mae: malha com normal, corte, refino */
#include "studio/hard/panel.c"      /* painel: fresta, borda, aba, forro */
#include "studio/hard/part.c"       /* pecas soltas: perfil girado, caixa chanfrada, varredura, instancias */
#include "studio/hard/convex.c"     /* solido convexo para colisao */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
