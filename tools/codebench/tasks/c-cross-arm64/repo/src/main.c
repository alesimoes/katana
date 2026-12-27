#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "sum.h"

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: sumfile FILE\n");
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    size_t cap = 65536, n = 0, r;
    char *buf = malloc(cap);
    while (buf && (r = fread(buf + n, 1, cap - n, f)) > 0) {
        n += r;
        if (n == cap) buf = realloc(buf, cap *= 2);
    }
    fclose(f);
    if (!buf) return 1;
    printf("size %zu sum %" PRIu64 " check %" PRId64 "\n", n, sum_bytes((const unsigned char *)buf, n), checksum(buf, n));
    free(buf);
    return 0;
}
