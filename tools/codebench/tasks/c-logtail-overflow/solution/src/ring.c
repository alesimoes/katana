#include <stdlib.h>
#include <string.h>
#include "ring.h"

int ring_init(Ring *r, size_t cap) {
    r->cap = cap;
    r->head = 0;
    r->count = 0;
    r->slot = calloc(cap, sizeof *r->slot);
    r->lineno = calloc(cap, sizeof *r->lineno);
    return r->slot && r->lineno ? 0 : -1;
}

int ring_push(Ring *r, const char *line, size_t len, long lineno) {
    char *copy = malloc(len + 1);
    if (!copy) return -1;
    memcpy(copy, line, len);
    copy[len] = 0;
    size_t at = (r->head + r->count) % r->cap;
    if (r->count == r->cap) {          /* cheio: descarta a mais antiga */
        free(r->slot[r->head]);
        at = r->head;
        r->head = (r->head + 1) % r->cap;
    } else {
        r->count++;
    }
    r->slot[at] = copy;
    r->lineno[at] = lineno;
    return 0;
}

const char *ring_get(const Ring *r, size_t i, long *lineno) {
    if (i >= r->count) return NULL;
    size_t at = (r->head + i) % r->cap;
    if (lineno) *lineno = r->lineno[at];
    return r->slot[at];
}

void ring_free(Ring *r) {
    for (size_t i = 0; i < r->cap; i++) free(r->slot[i]);
    free(r->slot);
    free(r->lineno);
    memset(r, 0, sizeof *r);
}
