#include <stddef.h>
#include <stdlib.h>

/* three-way partition of v[lo..hi) around a random pivot: [lo,lt) < p, [lt,gt) == p, [gt,hi) > p */
static void partition3(int *v, size_t lo, size_t hi, size_t *lt, size_t *gt) {
    int p = v[lo + (size_t)rand() % (hi - lo)];
    size_t a = lo, i = lo, b = hi;
    while (i < b) {
        int x = v[i];
        if (x < p) { v[i++] = v[a]; v[a++] = x; }
        else if (x > p) { v[i] = v[--b]; v[b] = x; }
        else i++;
    }
    *lt = a; *gt = b;
}

static void qs(int *v, size_t lo, size_t hi) {
    while (hi - lo > 1) {
        size_t lt, gt;
        partition3(v, lo, hi, &lt, &gt);
        if (lt - lo < hi - gt) { qs(v, lo, lt); lo = gt; }   /* recurse on the smaller side */
        else { qs(v, gt, hi); hi = lt; }
    }
}

void quick_sort(int *v, size_t n) { qs(v, 0, n); }

/* k-th smallest (k from 0, k < n); reorders v */
int quick_select(int *v, size_t n, size_t k) {
    size_t lo = 0, hi = n;
    for (;;) {
        size_t lt, gt;
        partition3(v, lo, hi, &lt, &gt);
        if (k < lt) hi = lt;
        else if (k >= gt) lo = gt;
        else return v[k];
    }
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int t = 0; t < 500; t++) {
        int v[60], w[60], n = 1 + rand() % 59;
        for (int i = 0; i < n; i++) v[i] = w[i] = rand() % 15;
        quick_sort(v, n);
        for (int i = 1; i < n; i++) assert(v[i - 1] <= v[i]);
        int k = rand() % n;
        assert(quick_select(w, n, k) == v[k]);
    }
    puts("ok");
    return 0;
}
