/* tools/finishtest: katana studio finish e studio import sem o resto do katana: sh tools/finishtest/build.sh <saida> */
#include "engine/base.c"
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "vision/resize.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "json.inc"
#include "studio/api.h"
#include "studio/geo/all.c"
#include "studio/import/all.c"
#include "studio/finish/all.c"
int main(int c, char **v) { return c > 1 && !strcmp(v[1], "import") ? si_main(c - 2, v + 2) : smf_main(c - 1, v + 1); }
