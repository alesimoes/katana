#ifndef HASHMAP_H
#define HASHMAP_H
#include <stddef.h>

typedef struct HmEntry {
    char *key;
    long value;
    struct HmEntry *next;
} HmEntry;

typedef struct {
    HmEntry **buckets;
    size_t nbuckets;
    size_t count;
} HashMap;

void hm_init(HashMap *m);
void hm_free(HashMap *m);
long *hm_get(HashMap *m, const char *key);          /* NULL se nao existe */
long *hm_put(HashMap *m, const char *key);          /* cria com 0 se nao existe */
int hm_del(HashMap *m, const char *key);            /* 1 se removeu */
size_t hm_keys(HashMap *m, const char **out, size_t cap);
#endif
