#ifndef STORE_H
#define STORE_H
#include <stddef.h>

typedef struct { char *key, *value; } Entry;

typedef struct {
    char *path;
    Entry *e;
    size_t n, cap;
    int dirty;
} Store;

int store_open(Store *s, const char *path);      /* 0 ok; arquivo inexistente = loja vazia */
int store_save(Store *s);                        /* grava em path.tmp e renomeia; 0 ok */
void store_close(Store *s);
Entry *store_find(Store *s, const char *key);
void store_set(Store *s, const char *key, const char *value);
int store_del(Store *s, const char *key);        /* 1 se removeu */
/* as entradas ficam sempre em ordem de chave (strcmp) */
#endif
