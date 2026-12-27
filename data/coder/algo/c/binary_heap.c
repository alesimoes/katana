#include <stdlib.h>

typedef struct { int *v; size_t n, cap; } Heap;   /* min-heap; zero-initialise */

static void sift_down(int *v, size_t n, size_t i) {
    int x = v[i];
    for (;;) {
        size_t c = 2 * i + 1;
        if (c >= n) break;
        if (c + 1 < n && v[c + 1] < v[c]) c++;
        if (v[c] >= x) break;
        v[i] = v[c]; i = c;
    }
    v[i] = x;
}

int heap_push(Heap *h, int x) {
    if (h->n == h->cap) {
        size_t cap = h->cap ? h->cap * 2 : 16;
        int *v = realloc(h->v, cap * sizeof *v);
        if (!v) return -1;
        h->v = v; h->cap = cap;
    }
    size_t i = h->n++;
    while (i && h->v[(i - 1) / 2] > x) { h->v[i] = h->v[(i - 1) / 2]; i = (i - 1) / 2; }
    h->v[i] = x;
    return 0;
}

/* removes and returns the smallest; the heap must not be empty */
int heap_pop(Heap *h) {
    int top = h->v[0];
    h->v[0] = h->v[--h->n];
    if (h->n) sift_down(h->v, h->n, 0);
    return top;
}

/* turns an array into a heap in O(n) */
void heapify(int *v, size_t n) {
    for (size_t i = n / 2; i-- > 0;) sift_down(v, n, i);
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    for (int t = 0; t < 200; t++) {
        Heap h = {0};
        int n = 1 + rand() % 80, last = -1;
        for (int i = 0; i < n; i++) assert(heap_push(&h, rand() % 50) == 0);
        while (h.n) { int x = heap_pop(&h); assert(x >= last); last = x; }
        int v[80];
        for (int i = 0; i < n; i++) v[i] = rand() % 50;
        heapify(v, n);
        for (int i = 1; i < n; i++) assert(v[(i - 1) / 2] <= v[i]);
        free(h.v);
    }
    puts("ok");
    return 0;
}
