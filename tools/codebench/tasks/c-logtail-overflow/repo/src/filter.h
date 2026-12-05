#ifndef FILTER_H
#define FILTER_H

typedef struct {
    const char *pattern;   /* NULL: tudo passa */
    int ignore_case;
    int invert;
} Filter;

int filter_match(const Filter *f, const char *line);

#endif
