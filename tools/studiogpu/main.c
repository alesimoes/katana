/* o renderizador do estudio como programa isolado: sh tools/studiogpu/build.sh; mesmos argumentos de `katana studio draw` */
#include "engine/base.c"
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
static const uint8_t *map_file(const char *p, int64_t *n) { (void)p; (void)n; return NULL; }      /* so a escrita do PNG e usada aqui */
#include "vision/rgba.c"
static float f16_to_f32(uint16_t h) { return _cvtsh_ss(h); }      /* no katana vem do motor */
#include "json.inc"
#include "studio/geo/all.c"
#include "studio/view/all.c"
#include "studio/gpu/all.c"
int main(int argc, char **argv) { return sg_main(argc - 1, argv + 1); }
