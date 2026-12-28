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
static int b64_val(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1; }
static uint8_t *gm_b64(const char *s, size_t *n) { uint8_t *o = xalloc(strlen(s) / 4 * 3 + 4, 1); size_t k = 0; uint32_t a = 0; int b = 0; for (; *s && *s != '=' && *s != '"'; s++) { const int v = b64_val((unsigned char)*s); if (v < 0) continue; a = a << 6 | (uint32_t)v; b += 6; if (b >= 8) { b -= 8; o[k++] = (uint8_t)(a >> b); } } o[k] = 0; if (n) *n = k; return o; }
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "studio/import/all.c"
int main(int c, char **v) { return si_main(c - 1, v + 1); }
