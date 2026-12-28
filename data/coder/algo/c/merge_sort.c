#include <stdlib.h>
#include <string.h>

static void merge_rec(int *v, int *tmp, size_t n) {
    if (n < 2) return;
    size_t m = n / 2, i = 0, j = m, o = 0;
    merge_rec(v, tmp, m);
    merge_rec(v + m, tmp, n - m);
    memcpy(tmp, v, m * sizeof *v);
    while (i < m && j < n) v[o++] = v[j] < tmp[i] ? v[j++] : tmp[i++];   /* ties take the left: stable */
    while (i < m) v[o++] = tmp[i++];
}

/* returns 0 on success, -1 if out of memory */
int merge_sort(int *v, size_t n) {
    if (n < 2) return 0;
    int *tmp = malloc(n / 2 * sizeof *tmp);
    if (!tmp) return -1;
    merge_rec(v, tmp, n);
    free(tmp);
    return 0;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int t = 0; t < 300; t++) {
        int v[50], n = rand() % 50, sum = 0, sum2 = 0;
        for (int i = 0; i < n; i++) { v[i] = rand() % 20; sum += v[i]; }
        assert(merge_sort(v, n) == 0);
        for (int i = 0; i < n; i++) { sum2 += v[i]; if (i) assert(v[i - 1] <= v[i]); }
        assert(sum == sum2);
    }
    puts("ok");
    return 0;
}
