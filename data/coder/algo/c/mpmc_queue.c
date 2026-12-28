/* Fila limitada para varios produtores e varios consumidores (Vyukov): cada posicao tem um numero de sequencia que diz
 * de quem e a vez. Sem mutex; uma thread parada entre reservar e publicar segura quem chega a mesma posicao. */
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#define MQ_N 256                      /* potencia de 2 */
typedef struct { atomic_size_t seq; long val; } MqCell;
typedef struct { MqCell c[MQ_N]; _Alignas(64) atomic_size_t in; _Alignas(64) atomic_size_t out; } Mpmc;

void mq_init(Mpmc *q) { for (size_t i = 0; i < MQ_N; i++) atomic_init(&q->c[i].seq, i); atomic_init(&q->in, 0); atomic_init(&q->out, 0); }
int mq_push(Mpmc *q, long v) {        /* 0 = cheia */
    size_t p = atomic_load_explicit(&q->in, memory_order_relaxed);
    for (;;) {
        MqCell *c = &q->c[p % MQ_N];
        intptr_t d = (intptr_t)(atomic_load_explicit(&c->seq, memory_order_acquire) - p);
        if (d < 0) return 0;
        if (d > 0) p = atomic_load_explicit(&q->in, memory_order_relaxed);
        else if (atomic_compare_exchange_weak_explicit(&q->in, &p, p + 1, memory_order_relaxed, memory_order_relaxed)) {
            c->val = v; atomic_store_explicit(&c->seq, p + 1, memory_order_release); return 1;
        }
    }
}
int mq_pop(Mpmc *q, long *v) {        /* 0 = vazia */
    size_t p = atomic_load_explicit(&q->out, memory_order_relaxed);
    for (;;) {
        MqCell *c = &q->c[p % MQ_N];
        intptr_t d = (intptr_t)(atomic_load_explicit(&c->seq, memory_order_acquire) - (p + 1));
        if (d < 0) return 0;
        if (d > 0) p = atomic_load_explicit(&q->out, memory_order_relaxed);
        else if (atomic_compare_exchange_weak_explicit(&q->out, &p, p + 1, memory_order_relaxed, memory_order_relaxed)) {
            *v = c->val; atomic_store_explicit(&c->seq, p + MQ_N, memory_order_release); return 1;
        }
    }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#define N 50000
static Mpmc q; static atomic_long left = 2 * N; static atomic_char seen[2 * N];
static void *prod(void *u) { long b = (long)(intptr_t)u * N; for (long i = 0; i < N; i++) while (!mq_push(&q, b + i)) sched_yield(); return NULL; }
static void *cons(void *u) {
    long v; while (atomic_load(&left) > 0) { if (mq_pop(&q, &v)) { assert(!atomic_exchange(&seen[v], 1)); atomic_fetch_sub(&left, 1); } else sched_yield(); } return u;
}
int main(void) {
    mq_init(&q); long v; assert(!mq_pop(&q, &v));
    for (long i = 0; i < MQ_N; i++) assert(mq_push(&q, i));
    assert(!mq_push(&q, 1)); for (long i = 0; i < MQ_N; i++) assert(mq_pop(&q, &v) && v == i);
    pthread_t t[4];
    for (int i = 0; i < 2; i++) { pthread_create(&t[i], NULL, prod, (void *)(intptr_t)i); pthread_create(&t[2 + i], NULL, cons, NULL); }
    for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    for (int i = 0; i < 2 * N; i++) assert(seen[i]);
    puts("ok"); return 0;
}
