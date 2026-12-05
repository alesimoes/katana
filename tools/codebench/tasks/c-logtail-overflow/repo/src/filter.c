#include <ctype.h>
#include <string.h>
#include "filter.h"

static int contains_ci(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    if (!n) return 1;
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < n && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

int filter_match(const Filter *f, const char *line) {
    if (!f->pattern) return 1;
    int hit = f->ignore_case ? contains_ci(line, f->pattern) : strstr(line, f->pattern) != NULL;
    return f->invert ? !hit : hit;
}
