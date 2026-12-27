/* Previsor de desvios: contador saturado de 2 bits e gshare (historico global misturado ao endereco). Modelo simples dos
 * processadores reais, util para estimar se um desvio sera previsivel ou se vale troca-lo por codigo sem desvio. */
#include <stdint.h>
#include <string.h>

#define BP_BITS 12
typedef struct { uint8_t t[1 << BP_BITS]; uint32_t hist; int hist_bits; long hit, miss; } Bpred;

void bp_init(Bpred *b, int hist_bits) { memset(b, 0, sizeof *b); memset(b->t, 1, sizeof b->t); b->hist_bits = hist_bits; }    /* 0 = so o contador; ate 12 = gshare */
/* informa o desvio no endereco pc; devolve se a previsao acertou */
int bp_branch(Bpred *b, uint32_t pc, int taken) {
    uint8_t *c = &b->t[(pc ^ b->hist) & ((1u << BP_BITS) - 1)]; int ok = (*c >= 2) == !!taken;
    if (taken) { if (*c < 3) ++*c; } else if (*c) --*c;      /* precisa errar duas vezes para mudar de ideia */
    b->hist = (b->hist << 1 | !!taken) & ((1u << b->hist_bits) - 1);
    if (ok) b->hit++; else b->miss++;
    return ok;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static Bpred two, g; unsigned s = 1;
#define RUN(expr, n) do { bp_init(&two, 0); bp_init(&g, 12); for (int i = 0; i < (n); i++) { int k = (expr); bp_branch(&two, 77, k); bp_branch(&g, 77, k); } } while (0)
    RUN(i % 100 != 99, 10000); assert(two.miss <= 102);      /* laco de 100 voltas: um erro por saida */
    RUN(i & 1, 10000); assert(two.miss >= 4999 && g.miss < 50);          /* alternado: so o historico resolve */
    RUN("110100"[i % 6] == '1', 10000); assert(g.miss < 100 && two.miss > 1000);
    RUN((s = s * 1103515245u + 12345u, s >> 16 & 1), 20000); assert(two.miss > 9000 && g.miss > 9000);      /* dado aleatorio: metade */
    puts("ok"); return 0;
}
