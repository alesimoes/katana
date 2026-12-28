/* Deque de roubo de trabalho (Chase e Lev, com a ordem de memoria de Le e outros): o dono poe e tira embaixo sem trava; ladroes
 * tiram em cima com CAS. Capacidade fixa. Cada nucleo tem o seu e rouba de outro quando fica sem trabalho. */
#include <stdatomic.h>
#include <stdint.h>

#define CL_N 1024                     /* potencia de 2 */
typedef struct { _Alignas(64) _Atomic int64_t top; _Alignas(64) _Atomic int64_t bottom; _Atomic long buf[CL_N]; } Deque;    /* comece zerado */

int dq_push(Deque *q, long v) {       /* so o dono; 0 = cheio */
    int64_t b = atomic_load_explicit(&q->bottom, memory_order_relaxed), t = atomic_load_explicit(&q->top, memory_order_acquire);
    if (b - t >= CL_N) return 0;
    atomic_store_explicit(&q->buf[b & (CL_N - 1)], v, memory_order_relaxed);
    atomic_store_explicit(&q->bottom, b + 1, memory_order_release); return 1;
}
int dq_pop(Deque *q, long *v) {       /* so o dono; o mais novo; 0 = vazio */
    int64_t b = atomic_load_explicit(&q->bottom, memory_order_relaxed) - 1;
    atomic_store_explicit(&q->bottom, b, memory_order_seq_cst);
    int64_t t = atomic_load_explicit(&q->top, memory_order_seq_cst); int ok = t <= b;       /* a ordem total entre estas duas linhas e essencial */
    if (ok) {
        *v = atomic_load_explicit(&q->buf[b & (CL_N - 1)], memory_order_relaxed);
        if (t < b) return 1;
        ok = atomic_compare_exchange_strong_explicit(&q->top, &t, t + 1, memory_order_seq_cst, memory_order_relaxed);        /* ultimo item: disputa com os ladroes */
    }
    atomic_store_explicit(&q->bottom, b + 1, memory_order_relaxed); return ok;
}
int dq_steal(Deque *q, long *v) {     /* qualquer thread; o mais antigo; 0 = vazio, -1 = perdeu a disputa (tente de novo) */
    int64_t t = atomic_load_explicit(&q->top, memory_order_seq_cst), b = atomic_load_explicit(&q->bottom, memory_order_seq_cst);
    if (t >= b) return 0;
    *v = atomic_load_explicit(&q->buf[t & (CL_N - 1)], memory_order_relaxed);
    return atomic_compare_exchange_strong_explicit(&q->top, &t, t + 1, memory_order_seq_cst, memory_order_relaxed) ? 1 : -1;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#define N 200000
static Deque q; static atomic_char seen[N]; static atomic_int done; static atomic_long count;
static void take(long v) { assert(!atomic_exchange(&seen[v], 1)); atomic_fetch_add(&count, 1); }
static void *thief(void *u) { long v; for (;;) { int end = atomic_load(&done), r = dq_steal(&q, &v); if (r == 1) take(v); else if (!r) { if (end) return u; sched_yield(); } } }
int main(void) {
    long v; assert(!dq_pop(&q, &v) && !dq_steal(&q, &v)); for (long i = 0; i < 3; i++) dq_push(&q, i);
    assert(dq_steal(&q, &v) == 1 && v == 0 && dq_pop(&q, &v) && v == 2 && dq_pop(&q, &v) && v == 1 && !dq_pop(&q, &v));
    for (long i = 0; i < CL_N; i++) assert(dq_push(&q, i));
    assert(!dq_push(&q, 0)); while (dq_pop(&q, &v)) { }
    pthread_t t[3]; for (int i = 0; i < 3; i++) pthread_create(&t[i], NULL, thief, NULL);
    for (long i = 0; i < N; i++) { while (!dq_push(&q, i)) if (dq_pop(&q, &v)) take(v); if (i % 3 == 0 && dq_pop(&q, &v)) take(v); }
    while (dq_pop(&q, &v)) take(v);
    atomic_store(&done, 1); for (int i = 0; i < 3; i++) pthread_join(t[i], NULL);
    while (dq_pop(&q, &v)) take(v);
    assert(count == N); puts("ok"); return 0;
}
