#include <stdlib.h>

/* length of the longest strictly increasing subsequence, O(n log n); -1 if out of memory */
int lis_length(const int *v, int n) {
    int *tail = malloc((n ? n : 1) * sizeof *tail), len = 0;     /* tail[k]: smallest end of a run of length k+1 */
    if (!tail) return -1;
    for (int i = 0; i < n; i++) {
        int lo = 0, hi = len;
        while (lo < hi) { int m = (lo + hi) / 2; if (tail[m] < v[i]) lo = m + 1; else hi = m; }
        tail[lo] = v[i];
        if (lo == len) len++;
    }
    free(tail);
    return len;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int t = 0; t < 1000; t++) {
        int v[20], best[20], n = rand() % 20, want = 0;
        for (int i = 0; i < n; i++) {
            v[i] = rand() % 10;
            best[i] = 1;
            for (int j = 0; j < i; j++) if (v[j] < v[i] && best[j] + 1 > best[i]) best[i] = best[j] + 1;
            if (best[i] > want) want = best[i];
        }
        assert(lis_length(v, n) == want);
    }
    puts("ok");
    return 0;
}
