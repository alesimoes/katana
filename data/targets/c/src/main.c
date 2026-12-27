#include <stdio.h>

#include "platform.h"

int main(void) {
    char text[64];
    if (!platform_describe(text, sizeof text)) return 1;
    puts(text);
    return 0;
}
