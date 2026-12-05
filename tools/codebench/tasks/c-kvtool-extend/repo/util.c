#include "util.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) die(KV_IOERR, "sem memoria");
    return p;
}

void *xrealloc(void *p, size_t n) {
    p = realloc(p, n ? n : 1);
    if (!p) die(KV_IOERR, "sem memoria");
    return p;
}

char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *d = xmalloc(n);
    memcpy(d, s, n);
    return d;
}

int key_valid(const char *k) {
    size_t n = strlen(k);
    if (n == 0 || n > 64) return 0;
    for (const char *p = k; *p; p++) {
        const char c = *p;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '.' || c == ':' || c == '-'))
            return 0;
    }
    return 1;
}

char *escape_field(const char *s) {
    char *o = xmalloc(strlen(s) * 2 + 1), *q = o;
    for (const char *p = s; *p; p++) {
        if (*p == '\\') { *q++ = '\\'; *q++ = '\\'; }
        else if (*p == '\t') { *q++ = '\\'; *q++ = 't'; }
        else if (*p == '\n') { *q++ = '\\'; *q++ = 'n'; }
        else *q++ = *p;
    }
    *q = 0;
    return o;
}

char *unescape_field(const char *s) {
    char *o = xmalloc(strlen(s) + 1), *q = o;
    for (const char *p = s; *p; p++) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 't') *q++ = '\t';
            else if (*p == 'n') *q++ = '\n';
            else *q++ = *p;
        } else *q++ = *p;
    }
    *q = 0;
    return o;
}

void die(int code, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("kvtool: ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    exit(code);
}
