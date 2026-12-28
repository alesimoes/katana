/* Alocacao de registradores por varredura linear (Poletto e Sarkar): intervalos de vida ordenados pelo inicio; sem registrador
 * livre, vai para a pilha o intervalo que termina mais tarde. */
#include <stdlib.h>

typedef struct { int start, end, reg, slot; } LsIval;       /* vivo em [start, end); saida: reg >= 0, ou reg -1 e slot >= 0 */

static int ls_by_start(const void *a, const void *b) {
    const LsIval *x = *(LsIval *const *)a, *y = *(LsIval *const *)b;
    return x->start != y->start ? (x->start > y->start) - (x->start < y->start) : (x > y) - (x < y);
}
/* nreg de 1 a 64; devolve quantos foram para a pilha, ou -1 sem memoria */
int linear_scan(LsIval *v, int n, int nreg) {
    LsIval **ord = malloc((size_t)(n ? n : 1) * sizeof *ord), *act[64]; int na = 0, spill = 0;
    unsigned long long free_regs = nreg == 64 ? ~0ull : (1ull << nreg) - 1;
    if (!ord) return -1;
    for (int i = 0; i < n; i++) ord[i] = &v[i];
    qsort(ord, (size_t)n, sizeof *ord, ls_by_start);
    for (int i = 0; i < n; i++) {
        LsIval *x = ord[i]; x->reg = x->slot = -1;
        while (na && act[0]->end <= x->start) {             /* act em ordem de fim: libera os vencidos */
            free_regs |= 1ull << act[0]->reg; na--;
            for (int k = 0; k < na; k++) act[k] = act[k + 1];
        }
        if (na == nreg) {
            LsIval *last = act[na - 1];
            if (last->end > x->end) { x->reg = last->reg; last->reg = -1; last->slot = spill++; na--; }
            else { x->slot = spill++; continue; }
        } else { x->reg = __builtin_ctzll(free_regs); free_regs &= free_regs - 1; }
        int k = na++; while (k > 0 && act[k - 1]->end > x->end) { act[k] = act[k - 1]; k--; }
        act[k] = x;
    }
    free(ord); return spill;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    LsIval a[4] = {{0, 10, 0, 0}, {1, 3, 0, 0}, {2, 5, 0, 0}, {3, 6, 0, 0}};
    assert(linear_scan(a, 4, 2) == 1 && a[0].reg == -1);    /* o mais longo sai */
    unsigned s = 2;
    for (int t = 0; t < 500; t++) {
        LsIval v[40]; int peak = 0, regs = 1 + t % 8;
        for (int i = 0; i < 40; i++) { s = s * 1103515245u + 12345u; v[i].start = (s >> 8) % 100; v[i].end = v[i].start + 1 + (s >> 20) % 20; }
        int sp = linear_scan(v, 40, regs);
        for (int p = 0; p < 130; p++) { int c = 0; for (int i = 0; i < 40; i++) c += v[i].start <= p && p < v[i].end; if (c > peak) peak = c; }
        assert(peak > regs ? sp > 0 : sp == 0);
        for (int i = 0; i < 40; i++) {
            assert((v[i].reg >= 0) != (v[i].slot >= 0) && v[i].reg < regs);
            for (int j = 0; j < i; j++) if (v[i].start < v[j].end && v[j].start < v[i].end) assert(v[i].reg < 0 || v[i].reg != v[j].reg);
        }
    }
    puts("ok"); return 0;
}
