/* a ferramenta de cidade inteira (lugar -> mapa, relevo, contornos, fotos, modelo, previas), sem o resto do katana: sh tools/citytest/studio.sh
 * os mesmos argumentos de katana studio city */
#include "engine/base.c"
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
#include <sys/wait.h>
#include "map.inc"
#include "vision/png.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "vision/rgba.c"
#include "json.inc"
#include "studio/geo/all.c"
#include "studio/json.c"
#include "studio/tech/all.c"
static void mkdir_parents(const char *file) { char d[4300]; snprintf(d, sizeof d, "%s", file); for (char *q = d + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(d, 0755); *q = '/'; } }
#include "shq.inc"
#include "in.inc"
#define MTL_ALONE
#include "studio/mat/all.c"
#include "body/world_all.c"
#include "studio/world/dress.c"
#include "body/city_all.c"
#define STT_TOOL(n, ...)
#include "studio/city/tool.c"
#include "studio/city/place.c"
#include "studio/city/heights.c"
#include "studio/city/photo.c"
#include "studio/city/cmd.c"
int main(int argc, char **argv) { return cf_cmd(argc, argv); }
