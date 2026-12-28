/* programa de teste isolado do analisador de codigo (sem o resto do katana): sh tools/audittest/build.sh
 *   audittest <arquivo ou pasta> [min_confidence 0..2] */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>
#include <math.h>
#include <errno.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include "coder/types.c"
#include "coder/parse.c"
#include "coder/parse2.c"
static int ck_json_is_contract(const char *t, size_t n) { (void)t; (void)n; return 0; }      /* keys.c: nao entra no teste */
static void ck_extract(CP *c) { (void)c; }
/* coder/ignore.c depende do armazem do indice; para o teste basta a parte dos nomes de arquivos de segredo */
#include "ign.inc"
#include "audit/all.c"
int main(int argc, char **argv) {
    static char out[1 << 20];
    if (argc < 2) { fprintf(stderr, "uso: audittest <arquivo ou pasta> [confianca minima 0..2]\n"); return 2; }
    SxReq q; memset(&q, 0, sizeof q); q.path = argv[1]; q.minconf = argc > 2 ? atoi(argv[2]) : 1; q.limit = 4000;
    sx_run(&q, out, sizeof out); fputs(out, stdout);
    return !strncmp(out, "error:", 6);
}
