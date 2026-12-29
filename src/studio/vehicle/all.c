/* ---------- studio/vehicle: veiculos inteiros a partir de parametros (docs/studio/vehicle.md) ----------
 * Usa studio/hard (chapa, corte, fresta) e studio/tech (foto). Prefixos vh_/Vh/VM_/VT_/VB_/VD_. */
#include "studio/hard/all.c"
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "studio/vehicle/spec.c"       /* medidas por tipo */
#include "studio/vehicle/hull.c"       /* superficie-mae */
#include "studio/vehicle/model.c"      /* partes, cortes, vidro */
#include "studio/vehicle/wheel.c"      /* roda, pneu, freio */
#include "studio/vehicle/trim.c"       /* farois, retrovisor, para-lama */
#include "studio/vehicle/wedge.c"      /* picape angular */
#include "studio/vehicle/conv.c"       /* sedan, hatch, esportivo, picape */
#include "studio/vehicle/kit.c"        /* medidas do interior, grades, costura, fitas */
#include "studio/vehicle/cabin.c"      /* painel, volante, console, bancos, cintos, teto */
#include "studio/vehicle/door.c"       /* forro das portas, batentes, colunas */
#include "studio/vehicle/bay.c"        /* motor, porta-malas, cacamba */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
#include "studio/vehicle/render.c"     /* foto de estudio */
#include "studio/vehicle/paint.c"      /* folha de UV, chamas, faixas */
#include "studio/vehicle/build.c"      /* materiais e montagem */
#include "studio/vehicle/request.c"    /* o pedido em JSON */
#include "studio/vehicle/screen.c"     /* textura da navegacao e dos instrumentos */
#include "studio/vehicle/out.c"        /* GLB, copias, colisao, fotos; katana studio vehicle */
