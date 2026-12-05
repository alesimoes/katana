/* logtail [-n N] [-g TEXTO] [-i] [-v] [-l] ARQUIVO...
 *   ultimas N linhas (padrao 10) que passam no filtro; -g texto, -i sem maiusculas, -v inverte,
 *   -l prefixa o numero da linha. "-" le stdin. Com varios arquivos, cada bloco tem um cabecalho "==> nome <==". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "filter.h"
#include "reader.h"
#include "ring.h"

static void usage(void) {
    fprintf(stderr, "usage: logtail [-n N] [-g TEXT] [-i] [-v] [-l] FILE...\n");
}

static int tail_one(const char *name, size_t n, const Filter *flt, int numbers, int header) {
    FILE *f = strcmp(name, "-") ? fopen(name, "rb") : stdin;
    if (!f) { fprintf(stderr, "logtail: %s: cannot open\n", name); return 1; }
    Ring ring;
    if (ring_init(&ring, n)) { fprintf(stderr, "logtail: out of memory\n"); return 1; }
    LineReader rd;
    reader_init(&rd, f);
    const char *line;
    size_t len;
    while ((line = reader_next(&rd, &len))) {
        if (!filter_match(flt, line)) continue;
        if (ring_push(&ring, line, len, rd.lineno)) { fprintf(stderr, "logtail: out of memory\n"); break; }
    }
    if (header) printf("==> %s <==\n", name);
    for (size_t i = 0; i < ring.count; i++) {
        long ln;
        const char *s = ring_get(&ring, i, &ln);
        if (numbers) printf("%ld:%s\n", ln, s); else printf("%s\n", s);
    }
    reader_free(&rd);
    ring_free(&ring);
    if (f != stdin) fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    size_t n = 10;
    Filter flt = { NULL, 0, 0 };
    int numbers = 0, i = 1;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc) {
            long v = atol(argv[++i]);
            if (v <= 0) { fprintf(stderr, "logtail: -n must be positive\n"); return 2; }
            n = (size_t)v;
        } else if (!strcmp(argv[i], "-g") && i + 1 < argc) flt.pattern = argv[++i];
        else if (!strcmp(argv[i], "-i")) flt.ignore_case = 1;
        else if (!strcmp(argv[i], "-v")) flt.invert = 1;
        else if (!strcmp(argv[i], "-l")) numbers = 1;
        else { usage(); return 2; }
    }
    if (i >= argc) { usage(); return 2; }
    int rc = 0, many = argc - i > 1;
    for (int k = i; k < argc; k++) {
        if (many && k > i) printf("\n");
        rc |= tail_one(argv[k], n, &flt, numbers, many);
    }
    return rc;
}
