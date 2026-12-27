#include "sum.h"

#if defined(__SSE2__)
#include <emmintrin.h>
#endif

uint64_t sum_bytes(const unsigned char *p, size_t n) {
    uint64_t total = 0;
    size_t i = 0;
#if defined(__SSE2__)
    __m128i acc = _mm_setzero_si128();
    const __m128i zero = _mm_setzero_si128();
    for (; i + 16 <= n; i += 16) {
        const __m128i v = _mm_loadu_si128((const __m128i *)(p + i));
        acc = _mm_add_epi64(acc, _mm_sad_epu8(v, zero));
    }
    uint64_t part[2];
    _mm_storeu_si128((__m128i *)part, acc);
    total = part[0] + part[1];
#endif
    for (; i < n; i++) total += p[i];
    return total;
}

int64_t checksum(const char *p, size_t n) {
    int64_t s = 0;
    for (size_t i = 0; i < n; i++) s += (signed char)p[i];      /* plain char is unsigned on arm */
    return (s * 31) ^ (int64_t)n;
}
