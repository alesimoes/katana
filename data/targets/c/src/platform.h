#ifndef PLATFORM_H
#define PLATFORM_H
#include <stddef.h>

/* writes "hello from SYSTEM PROCESSOR" to buf; returns the length written, 0 when it does not fit */
size_t platform_describe(char *buf, size_t size);

#endif
