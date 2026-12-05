#ifndef READER_H
#define READER_H

#include <stdio.h>
#include <stddef.h>

typedef struct {
    FILE *f;
    char *buf;
    size_t cap;
    long lineno;
} LineReader;

void reader_init(LineReader *r, FILE *f);
/* proxima linha sem o '\n' (e sem '\r' final); NULL no fim. O ponteiro vale ate a proxima chamada. */
const char *reader_next(LineReader *r, size_t *len);
void reader_free(LineReader *r);

#endif
