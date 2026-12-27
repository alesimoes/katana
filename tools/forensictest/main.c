/* programa de teste isolado da analise de arquivos (sem o resto do katana): sh tools/forensictest/build.sh
 *   forensictest <acao> <arquivo> [nome=valor ...]     uma chamada da ferramenta
 *   forensictest fuzz <rodadas> <semente> <arquivo...>  entradas mutadas em todas as acoes (usar com os sanitizadores)
 *   forensictest rawdis x86|x86_32|a64 <arquivo>        desmonta bytes crus, uma instrucao por linha (comparado com um desmontador de referencia) */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/random.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
static void die(const char *f) { fprintf(stderr, "%s\n", f); exit(3); }
static void *xalloc(size_t n, size_t z) { void *p = calloc(n ? n : 1, z ? z : 1); if (!p) die("memoria"); return p; }
#include "../../src/vision/png.c"
#include "sha2.inc"      /* recortado de src/agent/devtools.c por build.sh */
#include "../../src/compute/cybase.c"
#include "../../src/compute/hash.c"
#include "../../src/forensic/all.c"
#include "fuzz.c"
int main(int argc, char **argv) {
    static char out[1 << 20];
    if (argc > 3 && !strcmp(argv[1], "fuzz")) return fuzz_main(argc - 2, argv + 2);
    if (argc > 3 && !strcmp(argv[1], "rawdis")) return rawdis_main(argv[2], argv[3]);
    if (argc < 3) { fprintf(stderr, "uso: forensictest <acao> <arquivo> [nome=valor ...]\n"); return 2; }
    BxReq r; memset(&r, 0, sizeof r); r.action = argv[1]; r.path = argv[2];
    for (int i = 3; i < argc; i++) {
        char *e = strchr(argv[i], '='); if (!e) continue; *e = 0; const char *k = argv[i], *v = e + 1;
        if (!strcmp(k, "part")) r.part = v; else if (!strcmp(k, "member")) r.member = v; else if (!strcmp(k, "other")) r.other = v; else if (!strcmp(k, "pattern")) r.pattern = v; else if (!strcmp(k, "spec")) r.spec = v;
        else if (!strcmp(k, "format")) r.format = v; else if (!strcmp(k, "arch")) r.arch = v; else if (!strcmp(k, "symbol")) r.symbol = v; else if (!strcmp(k, "offset")) r.offset = v; else if (!strcmp(k, "size")) r.size = v; else if (!strcmp(k, "addr")) r.addr = v;
        else if (!strcmp(k, "from")) r.from = atol(v); else if (!strcmp(k, "limit")) r.limit = atol(v); else if (!strcmp(k, "min")) r.min = atol(v); else { fprintf(stderr, "argumento desconhecido: %s\n", k); return 2; }
    }
    bx_run(&r, out, sizeof out); fputs(out, stdout); if (out[0] && out[strlen(out) - 1] != '\n') putchar('\n');
    return !strncmp(out, "error:", 6);
}
