/* tabfmt [-w LARGURA] < arquivo.tsv : imprime um TSV como tabela alinhada (largura maxima padrao 20) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "table.h"
#include "tsv.h"

int main(int argc, char **argv) {
    int maxw = 20;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-w") && i + 1 < argc) maxw = atoi(argv[++i]);
        else { fprintf(stderr, "usage: tabfmt [-w WIDTH] < file.tsv\n"); return 2; }
    }
    if (maxw < 2) { fprintf(stderr, "tabfmt: width must be at least 2\n"); return 2; }
    Table t;
    if (tsv_read(stdin, &t)) { fprintf(stderr, "tabfmt: out of memory\n"); return 1; }
    table_print(stdout, &t, maxw);
    tsv_free(&t);
    return 0;
}
