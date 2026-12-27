#ifndef SUM_H
#define SUM_H
#include <stddef.h>
#include <stdint.h>

/* sum of all bytes */
uint64_t sum_bytes(const unsigned char *p, size_t n);
/* sum of the bytes read as signed numbers (-128 to 127), times 31, xor the size */
int64_t checksum(const char *p, size_t n);

#endif
