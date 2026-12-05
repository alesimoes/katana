#include "limiter.h"
#include <stdlib.h>
#include <string.h>

void lim_init(Limiter *l, uint32_t limit, uint32_t window_ms) {
    memset(l, 0, sizeof *l);
    l->limit = limit;
    l->window_ms = window_ms;
}

void lim_free(Limiter *l) {
    free(l->b);
    memset(l, 0, sizeof *l);
}

static Bucket *find(Limiter *l, const char *client) {
    for (int i = 0; i < l->nb; i++)
        if (!strcmp(l->b[i].client, client)) return &l->b[i];
    if (l->nb == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 16;
        l->b = realloc(l->b, (size_t)l->cap * sizeof *l->b);
    }
    Bucket *k = &l->b[l->nb++];
    memset(k, 0, sizeof *k);
    strncpy(k->client, client, sizeof k->client - 1);
    return k;
}

static int expired(const Limiter *l, const Bucket *k, uint32_t now) {
    return (uint32_t)(now - k->start) >= l->window_ms;      /* diferenca modulo 2^32: vale tambem quando o contador da a volta */
}

int lim_allow(Limiter *l, const char *client, uint32_t now) {
    Bucket *k = find(l, client);
    if (!k->in_use || expired(l, k, now)) {
        k->in_use = 1;
        k->start = now;
        k->used = 0;
    }
    if (k->used >= l->limit) return 0;
    k->used++;
    return 1;
}
