#include <stddef.h>

#define RING_CAP 1024        /* must be a power of two */
typedef struct { int v[RING_CAP]; size_t head, tail; } Ring;   /* zero-initialise; head and tail only grow */

size_t ring_len(const Ring *r) { return r->tail - r->head; }

int ring_push(Ring *r, int x) {          /* 0 if full */
    if (ring_len(r) == RING_CAP) return 0;
    r->v[r->tail++ & (RING_CAP - 1)] = x;
    return 1;
}

int ring_pop(Ring *r, int *x) {          /* 0 if empty */
    if (r->head == r->tail) return 0;
    *x = r->v[r->head++ & (RING_CAP - 1)];
    return 1;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    static Ring r;
    int in = 0, out = 0, x;
    for (int t = 0; t < 100000; t++) {
        if ((t / 1500) % 2 == 0 ? t % 7 : !(t % 7)) {
            int ok = ring_push(&r, in);
            assert(ok == (in - out < RING_CAP));
            in += ok;
        } else {
            int ok = ring_pop(&r, &x);
            assert(ok == (in > out));
            if (ok) assert(x == out++);
        }
        assert(ring_len(&r) == (size_t)(in - out));
    }
    puts("ok");
    return 0;
}
