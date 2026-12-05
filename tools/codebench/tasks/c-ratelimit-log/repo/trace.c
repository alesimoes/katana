#include "trace.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static int g_line;

int trace_line(void) { return g_line; }

int trace_next(FILE *f, TraceRec *r) {
    char buf[256];
    while (fgets(buf, sizeof buf, f)) {
        g_line++;
        char *p = buf;
        while (isspace((unsigned char)*p)) p++;
        if (!*p || *p == '#') continue;
        errno = 0;
        char *e;
        const unsigned long long t = strtoull(p, &e, 10);
        if (e == p || errno || t > 0xffffffffULL || !isspace((unsigned char)*e)) return -1;
        p = e;
        while (isspace((unsigned char)*p)) p++;
        size_t n = strcspn(p, " \t\r\n");
        if (!n || n >= sizeof r->client) return -1;
        memcpy(r->client, p, n);
        r->client[n] = 0;
        r->tick = (uint32_t)t;
        return 1;
    }
    return 0;
}
