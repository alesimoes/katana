/* Paxos de decreto unico: um grupo escolhe UM valor, com maioria de aceitadores. Funcoes puras; quem chama leva as mensagens.
 * Um aceitador real grava promised, accepted e value em disco antes de responder. */
#include <stdint.h>

typedef struct { int64_t promised, accepted; int value; } PxAcceptor;          /* zerado: nada prometido nem aceito */
typedef struct { int64_t n, best; int value, promises, accepts, majority; uint64_t seen1, seen2; } PxProposer;

/* numero de proposta unico: rodada * nos + id (id de 0 a nos-1, rodada >= 1) */
int64_t px_number(int64_t round, int nodes, int id) { return round * nodes + id; }

/* fase 1b: promete ignorar propostas menores e conta o que ja aceitou */
int px_prepare(PxAcceptor *a, int64_t n, int64_t *acc_n, int *acc_v) {
    if (n <= a->promised) return 0;
    a->promised = n; *acc_n = a->accepted; *acc_v = a->value; return 1;
}
/* fase 2b */
int px_accept(PxAcceptor *a, int64_t n, int v) {
    if (n < a->promised) return 0;
    a->promised = a->accepted = n; a->value = v; return 1;
}
void px_propose(PxProposer *p, int64_t n, int value, int nodes) { *p = (PxProposer){.n = n, .value = value, .majority = nodes / 2 + 1}; }
/* promessa do aceitador `from`; 1 = maioria acabou de se formar: mande accept(n, p->value) a todos */
int px_on_promise(PxProposer *p, int from, int64_t acc_n, int acc_v) {
    if (p->seen1 >> from & 1) return 0;
    p->seen1 |= 1ull << from;
    if (acc_n > p->best && p->promises < p->majority) { p->best = acc_n; p->value = acc_v; }   /* adota o valor de maior numero ja aceito */
    return ++p->promises == p->majority;
}
/* aceite do aceitador `from`; 1 = valor escolhido */
int px_on_accepted(PxProposer *p, int from) {
    if (p->seen2 >> from & 1) return 0;
    p->seen2 |= 1ull << from; return ++p->accepts == p->majority;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
typedef struct { int kind, prop, acc, v; int64_t n, an; } M;       /* 0 prepare, 1 promise, 2 accept, 3 accepted */
int main(void) {
    enum { N = 5, P = 3 }; unsigned s = 1; int decided = 0;
#define R(k) (s = s * 1103515245u + 12345u, (int)((s >> 8) % (k)))
    for (int t = 0; t < 3000; t++) {
        PxAcceptor a[N] = {0}; PxProposer p[P] = {0}; M q[2048]; int nq = 0, round = 0, val = 0;
        for (int step = 0; step < 300; step++) {
            if (R(20) == 0 || !nq) {          /* proponente (re)comeca com numero maior */
                int i = R(P); px_propose(&p[i], px_number(++round, P, i), 100 + i, N);
                for (int k = 0; k < N && nq < 2000; k++) q[nq++] = (M){.kind = 0, .prop = i, .acc = k, .n = p[i].n};
                continue;
            }
            int j = R(nq); M m = q[j]; if (R(10)) q[j] = q[--nq];           /* as vezes repete */
            if (R(10) == 0) continue;                                      /* as vezes perde */
            PxProposer *o = &p[m.prop]; PxAcceptor *c = &a[m.acc];
            if (m.kind == 0) { if (px_prepare(c, m.n, &m.an, &m.v)) { m.kind = 1; q[nq++] = m; } }
            else if (m.kind == 1) { if (m.n == o->n && px_on_promise(o, m.acc, m.an, m.v)) for (int k = 0; k < N && nq < 2000; k++) q[nq++] = (M){.kind = 2, .prop = m.prop, .acc = k, .n = o->n, .v = o->value}; }
            else if (m.kind == 2) { if (px_accept(c, m.n, m.v)) { m.kind = 3; q[nq++] = m; } }
            else if (m.n == o->n && px_on_accepted(o, m.acc)) { if (!val) { val = o->value; decided++; } assert(val == o->value); }
        }
    }
    assert(decided > 100); puts("ok"); return 0;
}
