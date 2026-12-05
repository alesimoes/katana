#ifndef INI_H
#define INI_H

#include <stddef.h>

typedef struct {
    char *section;
    char *key;
    char *value;
} IniEntry;

typedef struct {
    IniEntry *v;
    size_t n, cap;
} Ini;

/* Le o arquivo; devolve 0 se ok, -1 se nao abriu ou se ha erro de formato (err recebe a mensagem). */
int ini_load(Ini *ini, const char *path, char *err, size_t errcap);
/* NULL se nao existe. Secoes e chaves comparadas sem diferenciar maiusculas. */
const char *ini_get(const Ini *ini, const char *section, const char *key);
void ini_free(Ini *ini);

#endif
