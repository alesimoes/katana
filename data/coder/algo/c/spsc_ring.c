/* Fila circular sem trava para UM produtor e UM consumidor. Capacidade potencia de 2. C11 atomics.
 * O produtor so escreve tail, o consumidor so escreve head; release/acquire publica o conteudo da posicao. */
#include <stdatomic.h>
#include <stddef.h>

#define RING_N 1024                   /* potencia de 2 */
typedef struct {
    _Alignas(64) atomic_size_t head;  /* linhas de cache separadas: sem falso compartilhamento */
    _Alignas(64) atomic_size_t tail;
    _Alignas(64) long buf[RING_N];
} Ring;

int ring_push(Ring *r, long v) {      /* so o produtor; 0 = cheia */
    size_t t = atomic_load_explicit(&r->tail, memory_order_relaxed);
    if (t - atomic_load_explicit(&r->head, memory_order_acquire) == RING_N) return 0;
    r->buf[t % RING_N] = v;
    atomic_store_explicit(&r->tail, t + 1, memory_order_release); return 1;
}
int ring_pop(Ring *r, long *v) {      /* so o consumidor; 0 = vazia */
    size_t h = atomic_load_explicit(&r->head, memory_order_relaxed);
    if (h == atomic_load_explicit(&r->tail, memory_order_acquire)) return 0;
    *v = r->buf[h % RING_N];
    atomic_store_explicit(&r->head, h + 1, memory_order_release); return 1;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#define N 200000
static Ring r;
static void *prod(void *u) { for (long i = 0; i < N; i++) while (!ring_push(&r, i)) sched_yield(); return u; }
int main(void) {
    long v; assert(!ring_pop(&r, &v));
    for (long i = 0; i < RING_N; i++) assert(ring_push(&r, i));
    assert(!ring_push(&r, 0));
    for (long i = 0; i < RING_N; i++) assert(ring_pop(&r, &v) && v == i);
    pthread_t t; pthread_create(&t, NULL, prod, NULL);
    for (long i = 0; i < N; i++) { while (!ring_pop(&r, &v)) sched_yield(); assert(v == i); }
    pthread_join(t, NULL); puts("ok"); return 0;
}
