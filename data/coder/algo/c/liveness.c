/* Analise de vida de variaveis: fluxo de dados para tras ate o ponto fixo. in = use | (out & ~def), out = uniao dos in dos
 * sucessores. Um uint64_t por bloco (ate 64 variaveis); para mais, use vetores de bits. */
#include <stdint.h>

typedef struct { uint64_t use, def, in, out; int succ[2]; } LvBlock;   /* use = lida antes de escrita no bloco; succ -1 = nenhum */

/* devolve o numero de passadas */
int liveness(LvBlock *b, int n) {
    int pass = 0, changed = 1;
    for (int i = 0; i < n; i++) b[i].in = b[i].out = 0;
    while (changed) {
        changed = 0; pass++;
        for (int i = n - 1; i >= 0; i--) {                             /* ordem inversa converge mais rapido */
            uint64_t out = 0;
            for (int k = 0; k < 2; k++) if (b[i].succ[k] >= 0) out |= b[b[i].succ[k]].in;
            uint64_t in = b[i].use | (out & ~b[i].def);
            changed |= in != b[i].in || out != b[i].out;
            b[i].in = in; b[i].out = out;
        }
    }
    return pass;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    enum { I = 1, S = 2, N = 4, T = 8 };
    /* 0: i=0 s=0 -> 1: se i<n vai a 2, senao 3 -> 2: t=s+i s=t i=i+1 -> 1; 3: devolve s */
    LvBlock b[4] = {{.def = I | S, .succ = {1, -1}}, {.use = I | N, .succ = {2, 3}}, {.use = S | I, .def = T | S | I, .succ = {1, -1}}, {.use = S, .succ = {-1, -1}}};
    liveness(b, 4);
    assert(b[0].in == N && b[0].out == (I | S | N));                   /* so n entra na funcao */
    assert(b[1].in == (I | S | N) && b[1].out == (I | S | N));
    assert(b[2].in == (I | S | N) && b[2].out == (I | S | N));
    assert(b[3].in == S && b[3].out == 0);
    puts("ok"); return 0;
}
