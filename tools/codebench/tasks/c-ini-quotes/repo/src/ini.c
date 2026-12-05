#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ini.h"
#include "strutil.h"

static int ini_add(Ini *ini, const char *section, const char *key, const char *value) {
    if (ini->n == ini->cap) {
        size_t nc = ini->cap ? ini->cap * 2 : 16;
        IniEntry *nv = realloc(ini->v, nc * sizeof *nv);
        if (!nv) return -1;
        ini->v = nv;
        ini->cap = nc;
    }
    IniEntry *e = &ini->v[ini->n++];
    e->section = str_dup(section);
    e->key = str_dup(key);
    e->value = str_dup(value);
    return 0;
}

/* valor depois do '=': por enquanto so tira os espacos */
static int parse_value(char *raw, char *out, size_t cap) {
    char *v = str_trim(raw);
    snprintf(out, cap, "%s", v);
    return 0;
}

int ini_load(Ini *ini, const char *path, char *err, size_t errcap) {
    memset(ini, 0, sizeof *ini);
    FILE *f = fopen(path, "r");
    if (!f) { snprintf(err, errcap, "%s: cannot open", path); return -1; }
    char line[4096], section[256] = "", value[4096];
    int lineno = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        line[strcspn(line, "\r\n")] = 0;
        char *s = str_trim(line);
        if (!*s || *s == ';' || *s == '#') continue;
        if (*s == '[') {
            char *close = strchr(s, ']');
            if (!close) continue;
            *close = 0;
            snprintf(section, sizeof section, "%s", str_trim(s + 1));
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = str_trim(s);
        if (parse_value(eq + 1, value, sizeof value)) {
            snprintf(err, errcap, "%s:%d: bad value", path, lineno);
            fclose(f);
            return -1;
        }
        ini_add(ini, section, key, value);
    }
    fclose(f);
    return 0;
}

const char *ini_get(const Ini *ini, const char *section, const char *key) {
    const char *found = NULL;
    for (size_t i = 0; i < ini->n; i++)       /* a ultima definicao vale */
        if (str_ieq(ini->v[i].section, section) && str_ieq(ini->v[i].key, key)) found = ini->v[i].value;
    return found;
}

void ini_free(Ini *ini) {
    for (size_t i = 0; i < ini->n; i++) {
        free(ini->v[i].section);
        free(ini->v[i].key);
        free(ini->v[i].value);
    }
    free(ini->v);
    memset(ini, 0, sizeof *ini);
}
