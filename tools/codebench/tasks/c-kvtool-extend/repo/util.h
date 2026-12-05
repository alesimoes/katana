#ifndef UTIL_H
#define UTIL_H
#include <stddef.h>

/* codigos de saida do kvtool */
enum { KV_OK = 0, KV_NOTFOUND = 1, KV_EXISTS = 2, KV_USAGE = 64, KV_IOERR = 70 };

void *xmalloc(size_t n);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);
int key_valid(const char *k);                    /* 1 se a chave serve: 1..64 bytes, [A-Za-z0-9_.:-] */
char *escape_field(const char *s);               /* \ -> \\, tab -> \t, quebra -> \n (para o arquivo) */
char *unescape_field(const char *s);
void die(int code, const char *fmt, ...);
#endif
