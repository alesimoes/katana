#include <stdlib.h>
#include <string.h>
#include "tsv.h"

static char *dup_n(const char *s, size_t n) {
    char *d = malloc(n + 1);
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

int tsv_read(FILE *f, Table *t) {
    memset(t, 0, sizeof *t);
    char line[8192];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (t->rows == t->cap) {
            int nc = t->cap ? t->cap * 2 : 16;
            char **nv = realloc(t->cells, (size_t)nc * TSV_MAXCOLS * sizeof *nv);
            if (!nv) return -1;
            t->cells = nv;
            t->cap = nc;
        }
        char **row = t->cells + (size_t)t->rows * TSV_MAXCOLS;
        for (int c = 0; c < TSV_MAXCOLS; c++) row[c] = NULL;
        int c = 0;
        const char *p = line;
        for (;;) {
            const char *tab = strchr(p, '\t');
            size_t n = tab ? (size_t)(tab - p) : strlen(p);
            if (c < TSV_MAXCOLS) row[c++] = dup_n(p, n);
            if (!tab) break;
            p = tab + 1;
        }
        if (c > t->cols) t->cols = c;
        t->rows++;
    }
    return 0;
}

void tsv_free(Table *t) {
    for (int r = 0; r < t->rows; r++)
        for (int c = 0; c < TSV_MAXCOLS; c++) free(t->cells[(size_t)r * TSV_MAXCOLS + c]);
    free(t->cells);
    memset(t, 0, sizeof *t);
}
