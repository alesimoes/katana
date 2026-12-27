#include <stdlib.h>
#include <string.h>

/* values in [0, k); stable; returns -1 if out of memory */
int counting_sort(int *v, size_t n, int k) {
    size_t *count = calloc((size_t)k + 1, sizeof *count);
    int *out = malloc((n ? n : 1) * sizeof *out);
    if (!count || !out) { free(count); free(out); return -1; }
    for (size_t i = 0; i < n; i++) count[v[i] + 1]++;
    for (int x = 0; x < k; x++) count[x + 1] += count[x];
    for (size_t i = 0; i < n; i++) out[count[v[i]]++] = v[i];
    memcpy(v, out, n * sizeof *v);
    free(count); free(out);
    return 0;
}

/* LSD radix sort of unsigned 32-bit keys, one byte per pass */
int radix_sort(unsigned *v, size_t n) {
    unsigned *tmp = malloc((n ? n : 1) * sizeof *tmp);
    if (!tmp) return -1;
    for (int shift = 0; shift < 32; shift += 8) {
        size_t count[257] = {0};
        for (size_t i = 0; i < n; i++) count[((v[i] >> shift) & 255) + 1]++;
        for (int x = 0; x < 256; x++) count[x + 1] += count[x];
        for (size_t i = 0; i < n; i++) tmp[count[(v[i] >> shift) & 255]++] = v[i];
        memcpy(v, tmp, n * sizeof *v);
    }
    free(tmp);
    return 0;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int t = 0; t < 200; t++) {
        int v[60], n = rand() % 60;
        unsigned u[60];
        for (int i = 0; i < n; i++) { v[i] = rand() % 30; u[i] = (unsigned)rand() * 3u; }
        assert(counting_sort(v, n, 30) == 0 && radix_sort(u, n) == 0);
        for (int i = 1; i < n; i++) assert(v[i - 1] <= v[i] && u[i - 1] <= u[i]);
    }
    puts("ok");
    return 0;
}
