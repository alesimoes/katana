#include <string.h>
#include "table.h"

static const char *cell(const Table *t, int r, int c) {
    const char *s = t->cells[(size_t)r * TSV_MAXCOLS + c];
    return s ? s : "";
}

/* largura de exibicao do texto */
static int text_width(const char *s) {
    return (int)strlen(s);
}

/* escreve s cortado em w caracteres (com "~" no lugar do ultimo se cortou) e completa com espacos ate w */
static void put_cell(FILE *out, const char *s, int w) {
    int n = text_width(s);
    if (n > w) {
        fwrite(s, 1, (size_t)(w - 1), out);
        fputc('~', out);
        return;
    }
    fputs(s, out);
    for (int i = n; i < w; i++) fputc(' ', out);
}

void table_print(FILE *out, const Table *t, int maxw) {
    int widths[TSV_MAXCOLS] = {0};
    for (int r = 0; r < t->rows; r++)
        for (int c = 0; c < t->cols; c++) {
            int w = text_width(cell(t, r, c));
            if (w > maxw) w = maxw;
            if (w > widths[c]) widths[c] = w;
        }
    for (int r = 0; r < t->rows; r++) {
        for (int c = 0; c < t->cols; c++) {
            if (c) fputs(" | ", out);
            if (c == t->cols - 1) {                 /* ultima coluna sem espacos no fim */
                const char *s = cell(t, r, c);
                if (text_width(s) > maxw) put_cell(out, s, maxw); else fputs(s, out);
            } else put_cell(out, cell(t, r, c), widths[c]);
        }
        fputc('\n', out);
    }
}
