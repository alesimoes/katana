/* Controle de concorrencia por versoes (MVCC) com isolamento de snapshot: leitor nao trava escritor. Cada transacao le o
 * que estava confirmado quando comecou; em conflito de escrita, o primeiro a confirmar vence. Uso por uma thread (ou sob
 * um mutex). Nao impede write skew: para serializavel, valide tambem as leituras. */
#include <stdlib.h>
#include <string.h>

#define MV_KEYS 64
typedef struct MvVer { long val, ts; int dead; struct MvVer *old; } MvVer;     /* da mais nova para a mais antiga */
typedef struct { MvVer *head[MV_KEYS]; long clock; } MvStore;
typedef struct { MvStore *s; long start; long val[MV_KEYS]; char wrote[MV_KEYS]; } MvTxn;     /* wrote: 1 = valor, 2 = apagado */

void mv_begin(MvTxn *t, MvStore *s) { memset(t, 0, sizeof *t); t->s = s; t->start = s->clock; }
int mv_get(const MvTxn *t, int k, long *v) {
    if (t->wrote[k]) { *v = t->val[k]; return t->wrote[k] == 1; }              /* le o que ela mesma escreveu */
    const MvVer *x = t->s->head[k]; while (x && x->ts > t->start) x = x->old;
    if (!x || x->dead) return 0;
    *v = x->val; return 1;
}
void mv_put(MvTxn *t, int k, long v) { t->val[k] = v; t->wrote[k] = 1; }
void mv_del(MvTxn *t, int k) { t->wrote[k] = 2; }
/* 1 = confirmada; 0 = conflito: nada foi gravado, comece outra transacao. Abandonar = so nao chamar */
int mv_commit(MvTxn *t) {
    MvStore *s = t->s; int any = 0;
    for (int k = 0; k < MV_KEYS; k++) if (t->wrote[k]) { any = 1; if (s->head[k] && s->head[k]->ts > t->start) return 0; }
    if (!any) return 1;
    long ts = s->clock + 1;
    for (int k = 0; k < MV_KEYS; k++) if (t->wrote[k]) {
        MvVer *x = malloc(sizeof *x); if (!x) abort();
        *x = (MvVer){t->val[k], ts, t->wrote[k] == 2, s->head[k]}; s->head[k] = x;
    }
    s->clock = ts; return 1;                                                   /* so agora fica visivel */
}
/* descarta versoes que ninguem mais ve; oldest = menor start entre as transacoes abertas (ou clock) */
void mv_vacuum(MvStore *s, long oldest) {
    for (int k = 0; k < MV_KEYS; k++) {
        MvVer **p = &s->head[k]; while (*p && (*p)->ts > oldest) p = &(*p)->old;
        if (!*p) continue;
        MvVer *x = (*p)->old; (*p)->old = NULL;
        if ((*p)->dead) { free(*p); *p = NULL; }
        while (x) { MvVer *o = x->old; free(x); x = o; }
    }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    MvStore s = {0}; MvTxn a, b, c; long v;
    mv_begin(&a, &s); mv_put(&a, 1, 10); mv_put(&a, 2, 20); assert(mv_get(&a, 1, &v) && v == 10);
    mv_begin(&b, &s); assert(!mv_get(&b, 1, &v)); assert(mv_commit(&a)); assert(!mv_get(&b, 1, &v));          /* snapshot */
    mv_begin(&a, &s); mv_begin(&b, &s); mv_begin(&c, &s);
    mv_put(&a, 1, 11); mv_put(&b, 1, 12); mv_put(&b, 2, 99); assert(mv_commit(&a) && !mv_commit(&b));         /* o primeiro vence */
    assert(mv_get(&c, 1, &v) && v == 10); mv_vacuum(&s, c.start); assert(mv_get(&c, 1, &v) && v == 10);
    mv_begin(&a, &s); assert(mv_get(&a, 1, &v) && v == 11 && mv_get(&a, 2, &v) && v == 20);                   /* nada do conflito vazou */
    mv_del(&a, 1); assert(!mv_get(&a, 1, &v) && mv_commit(&a)); assert(mv_get(&c, 1, &v) && v == 10);
    mv_begin(&a, &s); assert(!mv_get(&a, 1, &v)); mv_vacuum(&s, s.clock); assert(!s.head[1] && s.head[2] && !s.head[2]->old);
    unsigned r = 1; mv_begin(&a, &s); for (int k = 0; k < 8; k++) mv_put(&a, k, 100); assert(mv_commit(&a));  /* transferencias: a soma nao muda */
    MvTxn t[4]; for (int i = 0; i < 4; i++) mv_begin(&t[i], &s);
    int ok = 0, no = 0;
    for (int i = 0; i < 20000; i++) {
        r = r * 1103515245u + 12345u; MvTxn *x = &t[(r >> 8) % 4]; int p = (r >> 12) % 8, q = (r >> 16) % 8; long y, z;
        if ((r >> 20) % 3) { if (p != q) { assert(mv_get(x, p, &y) && mv_get(x, q, &z)); mv_put(x, p, y - 1); mv_put(x, q, z + 1); } }
        else { long sum = 0; for (int k = 0; k < 8; k++) { assert(mv_get(x, k, &y)); sum += y; } assert(sum == 800); if (mv_commit(x)) ok++; else no++; mv_begin(x, &s); }
        if (i % 500 == 0) { long o = s.clock; for (int k = 0; k < 4; k++) if (t[k].start < o) o = t[k].start; mv_vacuum(&s, o); }
    }
    assert(ok > 100 && no > 100);
    for (int k = 0; k < MV_KEYS; k++) while (s.head[k]) { MvVer *o = s.head[k]->old; free(s.head[k]); s.head[k] = o; }
    puts("ok"); return 0;
}
