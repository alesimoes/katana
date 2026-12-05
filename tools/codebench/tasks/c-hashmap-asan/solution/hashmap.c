#include "hashmap.h"
#include <stdlib.h>
#include <string.h>

static unsigned long hash(const char *s) {
    unsigned long h = 5381;
    while (*s) h = h * 33 + (unsigned char)*s++;
    return h;
}

void hm_init(HashMap *m) {
    m->nbuckets = 8;
    m->count = 0;
    m->buckets = calloc(m->nbuckets, sizeof *m->buckets);
}

void hm_free(HashMap *m) {
    for (size_t i = 0; i < m->nbuckets; i++) {
        HmEntry *e = m->buckets[i];
        while (e) {
            HmEntry *n = e->next;
            free(e->key);
            free(e);
            e = n;
        }
    }
    free(m->buckets);
    m->buckets = NULL;
    m->nbuckets = m->count = 0;
}

static void resize(HashMap *m) {
    HmEntry **old = m->buckets;
    size_t oldn = m->nbuckets;
    m->nbuckets *= 2;
    m->buckets = calloc(m->nbuckets, sizeof *m->buckets);
    for (size_t i = 0; i < oldn; i++) {
        HmEntry *e = old[i];
        while (e) {
            HmEntry *n = e->next;
            size_t b = hash(e->key) % m->nbuckets;
            e->next = m->buckets[b];
            m->buckets[b] = e;
            e = n;
        }
    }
    free(old);
}

long *hm_get(HashMap *m, const char *key) {
    for (HmEntry *e = m->buckets[hash(key) % m->nbuckets]; e; e = e->next)
        if (!strcmp(e->key, key)) return &e->value;
    return NULL;
}

long *hm_put(HashMap *m, const char *key) {
    long *v = hm_get(m, key);
    if (v) return v;
    if (m->count + 1 > m->nbuckets * 3 / 4) resize(m);
    size_t b = hash(key) % m->nbuckets;
    HmEntry *e = malloc(sizeof *e);
    e->key = strdup(key);
    e->value = 0;
    e->next = m->buckets[b];
    m->buckets[b] = e;
    m->count++;
    return &e->value;
}

int hm_del(HashMap *m, const char *key) {
    HmEntry **pp = &m->buckets[hash(key) % m->nbuckets];
    for (; *pp; pp = &(*pp)->next) {
        if (!strcmp((*pp)->key, key)) {
            HmEntry *e = *pp;
            *pp = e->next;
            free(e->key);
            free(e);
            m->count--;
            return 1;
        }
    }
    return 0;
}

size_t hm_keys(HashMap *m, const char **out, size_t cap) {
    size_t n = 0;
    for (size_t i = 0; i < m->nbuckets; i++)
        for (HmEntry *e = m->buckets[i]; e; e = e->next)
            if (n < cap) out[n++] = e->key;
    return n;
}
