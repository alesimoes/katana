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
static void mkdir_parents(const char *file) { char d[4300]; snprintf(d, sizeof d, "%s", file); for (char *q = d + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(d, 0755); *q = '/'; } }
#include "studio/vehicle/all.c"
#ifndef VEHICLETEST_NO_MAIN
int main(int argc, char **argv) { return vh_main(argc - 1, argv + 1); }      /* os mesmos argumentos de katana studio vehicle */
#endif
