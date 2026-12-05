#include "store.h"
#include "util.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t lower_bound(const Store *s, const char *key) {
    size_t lo = 0, hi = s->n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (strcmp(s->e[mid].key, key) < 0) lo = mid + 1; else hi = mid;
    }
    return lo;
}

Entry *store_find(Store *s, const char *key) {
    size_t i = lower_bound(s, key);
    return i < s->n && !strcmp(s->e[i].key, key) ? &s->e[i] : NULL;
}

void store_set(Store *s, const char *key, const char *value) {
    size_t i = lower_bound(s, key);
    if (i < s->n && !strcmp(s->e[i].key, key)) {
        free(s->e[i].value);
        s->e[i].value = xstrdup(value);
        s->dirty = 1;
        return;
    }
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 16;
        s->e = xrealloc(s->e, s->cap * sizeof *s->e);
    }
    memmove(&s->e[i + 1], &s->e[i], (s->n - i) * sizeof *s->e);
    s->e[i].key = xstrdup(key);
    s->e[i].value = xstrdup(value);
    s->n++;
    s->dirty = 1;
}

int store_del(Store *s, const char *key) {
    size_t i = lower_bound(s, key);
    if (i >= s->n || strcmp(s->e[i].key, key)) return 0;
    free(s->e[i].key);
    free(s->e[i].value);
    memmove(&s->e[i], &s->e[i + 1], (s->n - i - 1) * sizeof *s->e);
    s->n--;
    s->dirty = 1;
    return 1;
}

static char *read_line(FILE *f) {
    size_t cap = 128, n = 0;
    char *b = xmalloc(cap);
    int c;
    while ((c = fgetc(f)) != EOF && c != '\n') {
        if (n + 1 >= cap) b = xrealloc(b, cap *= 2);
        b[n++] = (char)c;
    }
    if (c == EOF && n == 0) { free(b); return NULL; }
    b[n] = 0;
    return b;
}

int store_open(Store *s, const char *path) {
    memset(s, 0, sizeof *s);
    s->path = xstrdup(path);
    FILE *f = fopen(path, "r");
    if (!f) return errno == ENOENT ? 0 : -1;
    char *line;
    int lineno = 0;
    while ((line = read_line(f))) {
        lineno++;
        if (!line[0] || line[0] == '#') { free(line); continue; }
        char *tab = strchr(line, '\t');
        if (!tab) {
            fprintf(stderr, "kvtool: %s:%d: linha sem tabulacao, ignorada\n", path, lineno);
            free(line);
            continue;
        }
        *tab = 0;
        char *v = unescape_field(tab + 1);
        if (key_valid(line)) store_set(s, line, v);
        free(v);
        free(line);
    }
    fclose(f);
    s->dirty = 0;
    return 0;
}

int store_save(Store *s) {
    if (!s->dirty) return 0;
    size_t pl = strlen(s->path) + 5;
    char *tmp = xmalloc(pl);
    snprintf(tmp, pl, "%s.tmp", s->path);
    FILE *f = fopen(tmp, "w");
    if (!f) { free(tmp); return -1; }
    fputs("# kvtool v1\n", f);
    for (size_t i = 0; i < s->n; i++) {
        char *v = escape_field(s->e[i].value);
        fprintf(f, "%s\t%s\n", s->e[i].key, v);
        free(v);
    }
    if (fclose(f) != 0 || rename(tmp, s->path) != 0) { free(tmp); return -1; }
    free(tmp);
    s->dirty = 0;
    return 0;
}

void store_close(Store *s) {
    for (size_t i = 0; i < s->n; i++) { free(s->e[i].key); free(s->e[i].value); }
    free(s->e);
    free(s->path);
    memset(s, 0, sizeof *s);
}
