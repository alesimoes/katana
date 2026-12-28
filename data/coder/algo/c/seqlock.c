/* Seqlock: leitores nunca bloqueiam o escritor; se houve escrita no meio, o leitor repete. Um escritor por vez.
 * Os dados sao atomicos relaxados: ler memoria comum durante a escrita seria corrida de dados em C11. */
#include <stdatomic.h>
#include <stddef.h>

#define SQ_WORDS 4
typedef struct { atomic_uint seq; _Atomic long w[SQ_WORDS]; } Seqlock;    /* comece zerado */

void sq_write(Seqlock *s, const long *v) {                   /* varios escritores: proteja com um mutex */
    unsigned q = atomic_load_explicit(&s->seq, memory_order_relaxed);
    atomic_store_explicit(&s->seq, q + 1, memory_order_relaxed);           /* impar = escrita em andamento */
    for (int i = 0; i < SQ_WORDS; i++) atomic_store_explicit(&s->w[i], v[i], memory_order_release);     /* release: nenhum dado aparece antes do impar */
    atomic_store_explicit(&s->seq, q + 2, memory_order_release);
}
void sq_read(Seqlock *s, long *v) {
    for (;;) {
        unsigned a = atomic_load_explicit(&s->seq, memory_order_acquire);
        if (a & 1) continue;
        for (int i = 0; i < SQ_WORDS; i++) v[i] = atomic_load_explicit(&s->w[i], memory_order_acquire); /* acquire: a releitura de seq vem depois */
        if (atomic_load_explicit(&s->seq, memory_order_relaxed) == a) return;
    }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
static Seqlock s; static atomic_int done;
static void *reader(void *u) { long v[4], last = 0; while (!atomic_load(&done)) { sq_read(&s, v); assert(v[1] == 2 * v[0] && v[2] == 3 * v[0] && v[3] == -v[0] && v[0] >= last); last = v[0]; } return u; }
int main(void) {
    pthread_t t[2]; for (int i = 0; i < 2; i++) pthread_create(&t[i], NULL, reader, NULL);
    for (long i = 1; i <= 100000; i++) { sq_write(&s, (long[]){i, 2 * i, 3 * i, -i}); for (volatile int k = 0; k < 50; k++) { } }
    atomic_store(&done, 1); for (int i = 0; i < 2; i++) pthread_join(t[i], NULL);
    long v[4]; sq_read(&s, v); assert(v[0] == 100000); puts("ok"); return 0;
}
