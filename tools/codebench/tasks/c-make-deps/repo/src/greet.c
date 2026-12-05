#include <stdio.h>
#include "config.h"
#include "greet.h"

void greet(const char *name) {
    for (int i = 0; i < REPEAT; i++) printf("%s, %s\n", GREETING, name);
}
