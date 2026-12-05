#include <stdlib.h>
#include "reader.h"

#define READER_INITIAL 64

void reader_init(LineReader *r, FILE *f) {
    r->f = f;
    r->cap = READER_INITIAL;
    r->buf = malloc(r->cap);
    r->lineno = 0;
}

static int grow(LineReader *r) {
    size_t nc = r->cap * 2;
    char *nb = realloc(r->buf, nc);
    if (!nb) return -1;
    r->buf = nb;
    r->cap = nc;
    return 0;
}

const char *reader_next(LineReader *r, size_t *len) {
    size_t n = 0;
    int c;
    if (!r->buf) return NULL;
    while ((c = fgetc(r->f)) != EOF) {
        if (c == '\n') break;
        if (n + 1 >= r->cap && grow(r)) return NULL;      /* sempre sobra lugar para o '\0' */
        r->buf[n++] = (char)c;
    }
    if (c == EOF && n == 0) return NULL;
    if (n && r->buf[n - 1] == '\r') n--;
    r->buf[n] = 0;
    r->lineno++;
    if (len) *len = n;
    return r->buf;
}

void reader_free(LineReader *r) {
    free(r->buf);
    r->buf = NULL;
    r->cap = 0;
}
