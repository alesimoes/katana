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

/* resto da linha so pode ser espaco ou comentario */
static int only_comment(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    return !*p || *p == ';' || *p == '#';
}

/* valor depois do '=': entre aspas (com escapes) ou cru ate um comentario precedido de espaco.
 * Devolve 0 ok, -1 com why preenchido. */
static int parse_value(char *raw, char *out, size_t cap, const char **why) {
    char *v = raw;
    while (*v == ' ' || *v == '\t') v++;
    size_t n = 0;
    if (*v == '"') {
        char *p = v + 1;
        for (;;) {
            char c = *p++;
            if (!c) { *why = "unterminated quote"; return -1; }
            if (c == '"') break;
            if (c == '\\') {
                char e = *p++;
                if (e == 'n') c = '\n';
                else if (e == 't') c = '\t';
                else if (e == '"' || e == '\\') c = e;
                else { *why = "unknown escape"; return -1; }
            }
            if (n + 1 < cap) out[n++] = c;
        }
        out[n] = 0;
        if (!only_comment(p)) { *why = "text after closing quote"; return -1; }
        return 0;
    }
    for (char *p = v; *p; p++)
        if ((*p == ';' || *p == '#') && p > v && (p[-1] == ' ' || p[-1] == '\t')) { *p = 0; break; }
    snprintf(out, cap, "%s", str_trim(v));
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
            if (!close || !only_comment(close + 1)) {
                snprintf(err, errcap, "%s:%d: bad section header", path, lineno);
                fclose(f);
                return -1;
            }
            *close = 0;
            snprintf(section, sizeof section, "%s", str_trim(s + 1));
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq || eq == s) {
            snprintf(err, errcap, "%s:%d: expected key = value", path, lineno);
            fclose(f);
            return -1;
        }
        *eq = 0;
        char *key = str_trim(s);
        const char *why = "";
        if (parse_value(eq + 1, value, sizeof value, &why)) {
            snprintf(err, errcap, "%s:%d: %s", path, lineno, why);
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
