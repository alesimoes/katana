#ifndef TSV_H
#define TSV_H

#include <stdio.h>

#define TSV_MAXCOLS 32

typedef struct {
    char **cells;      /* rows * TSV_MAXCOLS, NULL onde a linha tem menos colunas */
    int rows, cols, cap;
} Table;

int tsv_read(FILE *f, Table *t);   /* 0 ok */
void tsv_free(Table *t);

#endif
