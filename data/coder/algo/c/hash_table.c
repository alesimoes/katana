#include <stdlib.h>
#include <string.h>

/* string -> long, open addressing with linear probing; zero-initialise */
typedef struct { char *key; long val; } Slot;
typedef struct { Slot *s; size_t cap, n; } Map;

static size_t hash_str(const char *k) {      /* FNV-1a; not for hostile keys */
    unsigned long long h = 1469598103934665603ULL;
    for (; *k; k++) { h ^= (unsigned char)*k; h *= 1099511628211ULL; }
    return (size_t)h;
}

static size_t find_slot(const Map *m, const char *k) {
    size_t i = hash_str(k) & (m->cap - 1);
    while (m->s[i].key && strcmp(m->s[i].key, k)) i = (i + 1) & (m->cap - 1);
    return i;
}

static int grow(Map *m) {
    Map b = {calloc(m->cap ? m->cap * 2 : 16, sizeof(Slot)), m->cap ? m->cap * 2 : 16, m->n};
    if (!b.s) return -1;
    for (size_t i = 0; i < m->cap; i++) if (m->s[i].key) b.s[find_slot(&b, m->s[i].key)] = m->s[i];
    free(m->s);
    *m = b;
    return 0;
}

int map_set(Map *m, const char *k, long v) {
    if (4 * (m->n + 1) > 3 * m->cap && grow(m)) return -1;
    size_t i = find_slot(m, k);
    if (!m->s[i].key) {
        size_t l = strlen(k) + 1;
        if (!(m->s[i].key = malloc(l))) return -1;
        memcpy(m->s[i].key, k, l);
        m->n++;
    }
    m->s[i].val = v;
    return 0;
}

/* pointer to the value, or NULL */
long *map_get(const Map *m, const char *k) {
    if (!m->cap) return NULL;
    size_t i = find_slot(m, k);
    return m->s[i].key ? &m->s[i].val : NULL;
}

/* deletion without tombstones: shift back the entries of the same run */
int map_del(Map *m, const char *k) {
    if (!m->cap) return 0;
    size_t i = find_slot(m, k), mask = m->cap - 1;
    if (!m->s[i].key) return 0;
    free(m->s[i].key);
    for (size_t j = (i + 1) & mask; m->s[j].key; j = (j + 1) & mask) {
        size_t home = hash_str(m->s[j].key) & mask;
        if (((j - home) & mask) >= ((j - i) & mask)) { m->s[i] = m->s[j]; i = j; }
    }
    m->s[i].key = NULL;
    m->n--;
    return 1;
}

void map_free(Map *m) {
    for (size_t i = 0; i < m->cap; i++) free(m->s[i].key);
    free(m->s);
    memset(m, 0, sizeof *m);
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    Map m = {0};
    long ref[300];
    char k[16];
    for (int i = 0; i < 300; i++) ref[i] = -1;
    for (int t = 0; t < 20000; t++) {
        int i = rand() % 300, op = rand() % 3;
        snprintf(k, sizeof k, "k%d", i);
        if (op == 0) { assert(map_set(&m, k, t) == 0); ref[i] = t; }
        else if (op == 1) { assert(map_del(&m, k) == (ref[i] >= 0)); ref[i] = -1; }
        else { long *v = map_get(&m, k); assert(ref[i] < 0 ? !v : v && *v == ref[i]); }
    }
    map_free(&m);
    puts("ok");
    return 0;
}
