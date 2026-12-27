#include <stdio.h>
#include <string.h>

#include "platform.h"

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) failures++;
}

int main(void) {
    char text[64], small[4];
    const size_t n = platform_describe(text, sizeof text);
    check("starts with hello from", strncmp(text, "hello from ", 11) == 0);
    check("returns the length", n == strlen(text));
    check("the system is known", strstr(text, "unknown") == NULL);
    check("a buffer that is too small returns 0", platform_describe(small, sizeof small) == 0);
    return failures ? 1 : 0;
}
