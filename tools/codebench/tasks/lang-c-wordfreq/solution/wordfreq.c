#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char *word; size_t count; } Slot;
typedef struct { Slot *v; size_t cap, n; } Table;      /* open addressing, cap is a power of two */

static size_t hash(const char *s) {
    uint64_t h = 1469598103934665603u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211u;
    return (size_t)(h ^ (h >> 32));
}
static size_t slot_of(const Table *t, const char *w) {
    size_t i = hash(w) & (t->cap - 1);
    while (t->v[i].word && strcmp(t->v[i].word, w) != 0) i = (i + 1) & (t->cap - 1);
    return i;
}
static int grow(Table *t) {
    Table b = {NULL, t->cap ? t->cap * 2 : 1024, t->n};
    if (b.cap < t->cap) return -1;
    b.v = calloc(b.cap, sizeof *b.v);
    if (!b.v) return -1;
    for (size_t i = 0; i < t->cap; i++) if (t->v[i].word) b.v[slot_of(&b, t->v[i].word)] = t->v[i];
    free(t->v);
    *t = b;
    return 0;
}
static int add(Table *t, const char *w, size_t len) {
    if (t->n * 2 >= t->cap && grow(t)) return -1;
    Slot *s = &t->v[slot_of(t, w)];
    if (!s->word) {
        s->word = malloc(len + 1);
        if (!s->word) return -1;
        memcpy(s->word, w, len + 1);
        t->n++;
    }
    s->count++;
    return 0;
}
static int by_count(const void *pa, const void *pb) {
    const Slot *a = pa, *b = pb;
    if (a->count != b->count) return a->count < b->count ? 1 : -1;
    return strcmp(a->word, b->word);
}
static int read_words(Table *t) {
    char *w = NULL;
    size_t len = 0, cap = 0;
    int c, rc = -1;
    do {
        c = getchar();
        if (len + 1 >= cap) {
            const size_t nc = cap ? cap * 2 : 64;
            char *p = realloc(w, nc);
            if (!p) goto done;
            w = p; cap = nc;
        }
        if (c != EOF && c < 128 && isalnum(c)) w[len++] = (char)tolower(c);
        else if (len) {
            w[len] = 0;
            if (add(t, w, len)) goto done;
            len = 0;
        }
    } while (c != EOF);
    rc = ferror(stdin) ? -1 : 0;
done:
    free(w);
    return rc;
}

int main(int argc, char **argv) {
    size_t limit = SIZE_MAX;
    if (argc > 1) {
        char *end;
        errno = 0;
        const long v = strtol(argv[1], &end, 10);
        if (argc > 2 || !isdigit((unsigned char)argv[1][0]) || *end || errno || v < 1 || v > INT_MAX) {
            fputs("usage: wordfreq [N]\n", stderr);
            return 2;
        }
        limit = (size_t)v;
    }
    Table t = {0};
    int rc = 1;
    if (read_words(&t)) {
        fputs("wordfreq: read error or out of memory\n", stderr);
        goto done;
    }
    size_t n = 0;
    for (size_t i = 0; i < t.cap; i++) if (t.v[i].word) {
        const Slot s = t.v[i];
        t.v[i].word = NULL;
        t.v[n++] = s;
    }
    if (n) qsort(t.v, n, sizeof *t.v, by_count);
    for (size_t i = 0; i < n && i < limit; i++) printf("%zu %s\n", t.v[i].count, t.v[i].word);
    if (fflush(stdout) == 0 && !ferror(stdout)) rc = 0;
done:
    for (size_t i = 0; i < t.cap; i++) free(t.v[i].word);
    free(t.v);
    return rc;
}
