/* Pilha de Treiber sem trava sobre um conjunto fixo de nos. O topo junta indice (32 bits) e contador (32 bits): o contador
 * muda a cada troca e evita o problema ABA. Com malloc/free seria preciso recuperacao segura (hazard pointers ou epocas). */
#include <stdatomic.h>
#include <stdint.h>

#define TS_N 1024
typedef struct { _Atomic uint32_t next; long val; } TsNode;
typedef struct { _Atomic uint64_t top, spare; TsNode node[TS_N + 1]; } Treiber;   /* indice 0 = vazio */

static void ts_link(Treiber *s, _Atomic uint64_t *top, uint32_t i) {
    uint64_t old = atomic_load_explicit(top, memory_order_relaxed), nw;
    do {
        atomic_store_explicit(&s->node[i].next, (uint32_t)old, memory_order_relaxed);
        nw = ((old >> 32) + 1) << 32 | i;
    } while (!atomic_compare_exchange_weak_explicit(top, &old, nw, memory_order_release, memory_order_relaxed));
}
static uint32_t ts_unlink(Treiber *s, _Atomic uint64_t *top) {
    uint64_t old = atomic_load_explicit(top, memory_order_acquire), nw;
    do {
        if (!(uint32_t)old) return 0;
        nw = ((old >> 32) + 1) << 32 | atomic_load_explicit(&s->node[(uint32_t)old].next, memory_order_relaxed);
    } while (!atomic_compare_exchange_weak_explicit(top, &old, nw, memory_order_acq_rel, memory_order_acquire));
    return (uint32_t)old;
}
void ts_init(Treiber *s) { atomic_init(&s->top, 0); atomic_init(&s->spare, 0); for (uint32_t i = 1; i <= TS_N; i++) ts_link(s, &s->spare, i); }
int ts_push(Treiber *s, long v) {     /* 0 = sem nos livres */
    uint32_t i = ts_unlink(s, &s->spare); if (!i) return 0;
    s->node[i].val = v; ts_link(s, &s->top, i); return 1;
}
int ts_pop(Treiber *s, long *v) {     /* 0 = vazia */
    uint32_t i = ts_unlink(s, &s->top); if (!i) return 0;
    *v = s->node[i].val; ts_link(s, &s->spare, i); return 1;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
static Treiber s; static atomic_long sum;
static void *work(void *u) {
    long k = (long)(intptr_t)u, v;
    for (long i = 1; i <= 50000; i++) { while (!ts_push(&s, i * k)) sched_yield(); atomic_fetch_add(&sum, i * k); if (ts_pop(&s, &v)) atomic_fetch_sub(&sum, v); }
    return NULL;
}
int main(void) {
    long v; ts_init(&s); assert(!ts_pop(&s, &v));
    for (long i = 0; i < TS_N; i++) assert(ts_push(&s, i));
    assert(!ts_push(&s, 0)); for (long i = TS_N - 1; i >= 0; i--) assert(ts_pop(&s, &v) && v == i);
    pthread_t t[4]; for (int i = 0; i < 4; i++) pthread_create(&t[i], NULL, work, (void *)(intptr_t)(i + 1));
    for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    while (ts_pop(&s, &v)) atomic_fetch_sub(&sum, v);
    assert(sum == 0); puts("ok"); return 0;
}
