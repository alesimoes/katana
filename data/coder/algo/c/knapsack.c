#include <stdlib.h>

/* 0/1 knapsack: best total value with weight <= cap; O(n cap). -1 if out of memory */
long long knapsack01(const int *weight, const int *value, int n, int cap) {
    long long *best = calloc((size_t)cap + 1, sizeof *best);
    if (!best) return -1;
    for (int i = 0; i < n; i++)
        for (int c = cap; c >= weight[i]; c--)          /* downwards: each item once */
            if (best[c - weight[i]] + value[i] > best[c]) best[c] = best[c - weight[i]] + value[i];
    long long r = best[cap];
    free(best);
    return r;
}
/* unbounded version: loop c upwards from weight[i] */

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int t = 0; t < 1000; t++) {
        int w[10], v[10], n = rand() % 10, cap = rand() % 30;
        for (int i = 0; i < n; i++) { w[i] = rand() % 10; v[i] = rand() % 20; }
        long long want = 0;
        for (int mask = 0; mask < 1 << n; mask++) {
            int tw = 0, tv = 0;
            for (int i = 0; i < n; i++) if (mask >> i & 1) { tw += w[i]; tv += v[i]; }
            if (tw <= cap && tv > want) want = tv;
        }
        assert(knapsack01(w, v, n, cap) == want);
    }
    puts("ok");
    return 0;
}
