/* tools/importtest: o modulo de importacao do estudio fora do katana, para compilar em segundos.
 *   gcc -O2 -I src -o /caminho/importtest tools/importtest/main.c -lm && importtest selftest
 * Os mesmos argumentos de `katana studio import`. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static void die(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); exit(1); }
static void *xalloc(size_t n, size_t s) { void *p = calloc(n ? n : 1, s); if (!p) die("out of memory"); return p; }
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
static void pool_for(void (*f)(void *, int, int), void *x, int n, int step) { (void)step; f(x, 0, n); }      /* sem as threads do motor */
#include "vision/resize.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "studio/import/all.c"
int main(int c, char **v) { return si_main(c - 1, v + 1); }
