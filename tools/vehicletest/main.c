/* programa isolado do gerador de veiculos, sem o resto do katana: sh tools/vehicletest/build.sh */
#include "engine/base.c"
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
static const uint8_t *map_file(const char *p, int64_t *n) { const int fd = open(p, O_RDONLY); struct stat st; if (fd < 0 || fstat(fd, &st) || !st.st_size) { if (fd >= 0) close(fd); return NULL; } void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd); *n = st.st_size; return m == MAP_FAILED ? NULL : m; }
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
#include "studio/vehicle/all.c"
