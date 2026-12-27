/* ---------- body/all.c: corpos (docs/studio/architecture.md, contrato em src/studio/api.h) ----------
 * Entrada unica do modulo; cada parte tem o seu arquivo de inclusao. Os testes ficam fora do binario (tools/motiontest). */
#include "studio/api.h"
#include "motion_all.c"       /* colisao, movimento, superficie, marchas (docs/body/engines.md) */
#ifndef ST_MAKER_BODY
#define ST_MAKER_BODY MO_MAKER
#endif
