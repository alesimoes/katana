#ifndef RING_H
#define RING_H

#include <stddef.h>

/* guarda as ultimas cap linhas (copias); a mais antiga sai quando enche */
typedef struct {
    char **slot;
    long *lineno;
    size_t cap, head, count;
} Ring;

int ring_init(Ring *r, size_t cap);
int ring_push(Ring *r, const char *line, size_t len, long lineno);
/* i = 0 e a mais antiga guardada */
const char *ring_get(const Ring *r, size_t i, long *lineno);
void ring_free(Ring *r);

#endif
