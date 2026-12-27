#include <stddef.h>

/* first index i with v[i] >= x (n if none) */
size_t lower_bound(const int *v, size_t n, int x) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (v[mid] < x) lo = mid + 1; else hi = mid;
    }
    return lo;
}

/* index of x in the sorted array, or -1 */
long binary_search(const int *v, size_t n, int x) {
    size_t i = lower_bound(v, n, x);
    return i < n && v[i] == x ? (long)i : -1;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    int v[64];
    for (int n = 0; n <= 64; n++) {
        for (int i = 0; i < n; i++) v[i] = i / 3 * 2;
        for (int x = -2; x < 48; x++) {
            size_t want = 0;
            while (want < (size_t)n && v[want] < x) want++;
            assert(lower_bound(v, n, x) == want);
            assert(binary_search(v, n, x) == (want < (size_t)n && v[want] == x ? (long)want : -1));
        }
    }
    puts("ok");
    return 0;
}
