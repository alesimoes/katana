/* a ferramenta de outras epocas inteira (cena, texturas, plantas, fotografias), sem o resto do katana: sh tools/eratest/build.sh
 *   eratest make realm saida.glb '{"seed":7,"previews":3}'
 *   eratest shot saida.glb foto.png  X Y Z  X Y Z  [azimute do sol] [caminhos por pixel] */
#include "engine/base.c"
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
#include <sys/wait.h>
#include "../citytest/map.inc"
#include "vision/png.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "vision/rgba.c"
#include "../citytest/json.inc"
#include "studio/geo/all.c"
#include "studio/json.c"
#include "studio/tech/all.c"
static void mkdir_parents(const char *file) { char d[4300]; snprintf(d, sizeof d, "%s", file); for (char *q = d + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(d, 0755); *q = '/'; } }
#include "../citytest/shq.inc"
#include "../citytest/in.inc"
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
#include "studio/era/tool.c"
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "shot")) return cf_cmd(argc, argv);
    if (argc < 4 || strcmp(argv[1], "make")) { printf("eratest make <kind> <out.glb> [json] | eratest shot <glb> <png> ex ey ez ax ay az [sun] [spp]\n"); return 2; }
    const char *js = argc > 4 ? argv[4] : "{}"; char e[200]; StJ *j = sj_parse(js, strlen(js), e, sizeof e); if (!j) { printf("error: %s\n", e); return 1; } const StJ *z = sj_get(j, "size"); StGot g; StAsk a = {"part", argv[2], js, argv[3], {0, 0, 0}, (uint64_t)sj_d(j, "seed", 1), (long)sj_d(j, "max_tris", 0)}; if (sj_len(z) == 3) { a.size[0] = z->kid->n; a.size[1] = z->kid->next->n; a.size[2] = z->last->n; }
    const int ok = se_make(&a, &g); if (ok) printf("%s\n", g.note); else printf("error: %s\nnext: %s\n", g.error, g.next); sj_free(j); return !ok;
}
