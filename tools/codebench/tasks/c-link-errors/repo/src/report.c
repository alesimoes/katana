#include "report.h"

#include <stdio.h>

#include "shape.h"

void report(const char *shape, const char *what, double value) {
    char *name = strdup(shape);
    if (!name) return;
    printf("%s %s %.3f calls %d\n", name, what, value, shape_calls);
    free(name);
}
