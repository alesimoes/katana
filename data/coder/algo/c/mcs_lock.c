/* Trava MCS: fila de espera em que cada thread gira na sua propria linha de cache; ordem de chegada garantida e trafego
 * constante por aquisicao. Em espaco de usuario, com mais threads que nucleos, prefira um mutex que dorme. */
#include <stdatomic.h>
#include <stddef.h>

typedef struct McsNode { _Alignas(64) struct McsNode *_Atomic next; atomic_int wait; } McsNode;    /* um por thread e por trava em uso */
typedef struct { McsNode *_Atomic tail; } McsLock;

void mcs_lock(McsLock *l, McsNode *me, void (*pause)(void)) {
    atomic_store_explicit(&me->next, NULL, memory_order_relaxed); atomic_store_explicit(&me->wait, 1, memory_order_relaxed);
    McsNode *prev = atomic_exchange_explicit(&l->tail, me, memory_order_acq_rel);
    if (!prev) return;
    atomic_store_explicit(&prev->next, me, memory_order_release);
    while (atomic_load_explicit(&me->wait, memory_order_acquire)) if (pause) pause();
}
void mcs_unlock(McsLock *l, McsNode *me, void (*pause)(void)) {
    McsNode *n = atomic_load_explicit(&me->next, memory_order_acquire);
    if (!n) {
        McsNode *e = me; if (atomic_compare_exchange_strong_explicit(&l->tail, &e, NULL, memory_order_release, memory_order_relaxed)) return;
        while (!(n = atomic_load_explicit(&me->next, memory_order_acquire))) if (pause) pause();       /* alguem entrou na fila e ainda vai se ligar */
    }
    atomic_store_explicit(&n->wait, 0, memory_order_release);
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
static McsLock l; static long shared; static void rest(void) { sched_yield(); }
static void *work(void *u) { McsNode n; for (int i = 0; i < 20000; i++) { mcs_lock(&l, &n, rest); shared++; mcs_unlock(&l, &n, rest); } return u; }
int main(void) {
    pthread_t t[4]; for (int i = 0; i < 4; i++) pthread_create(&t[i], NULL, work, NULL);
    for (int i = 0; i < 4; i++) pthread_join(t[i], NULL);
    assert(shared == 80000 && !atomic_load(&l.tail)); puts("ok"); return 0;      /* shared nao e atomico: o TSan acusaria falha da trava */
}
