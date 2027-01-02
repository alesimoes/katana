/* ---------- studio/import/all.c: modelos de fora viram pecas de jogo (docs/studio-import.md) ----------
 * Um GLB, glTF, OBJ ou FBX (do Tripo ou de outro lugar) e limpo, posto em escala, reduzido e, se for gente, ganha esqueleto e passo; se for
 * veiculo, ganha rodas que giram e vai dirigivel para o Godot, o Unreal ou o motor do estudio. Modulo studio_import (src/modules/). */
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#ifdef __clang__
#pragma float_control(precise, on, push)
#endif
#include "studio/api.h"
#include "studio/import/base.c"
#include "studio/import/gltf.c"
#include "studio/import/formats.c"
#include "studio/import/mesh.c"
#include "studio/import/rig.c"
#include "studio/import/motion.c"
#include "studio/import/view.c"
#include "studio/import/vehicle.c"
#include "studio/import/look.c"
#include "studio/import/hold.c"
#include "studio/import/style.c"
#include "studio/import/check.c"
#include "studio/import/export.c"
#include "studio/import/lods.c"
#include "studio/import/cmd.c"
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
