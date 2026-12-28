/* Busca binaria com o vetor em ordem de arvore por niveis (Eytzinger): filhos de k em 2k e 2k+1. Sem desvio imprevisivel e com
 * acessos que a pre-busca acerta: ganha da busca binaria comum em vetores grandes e imutaveis. */
#include <stddef.h>

static size_t ey_fill(const int *sorted, int *t, size_t n, size_t i, size_t k) {
    if (k <= n) { i = ey_fill(sorted, t, n, i, 2 * k); t[k] = sorted[i++]; i = ey_fill(sorted, t, n, i, 2 * k + 1); }
    return i;
}
/* t tem n+1 posicoes; t[0] nao e usada */
void ey_build(const int *sorted, int *t, size_t n) { ey_fill(sorted, t, n, 0, 1); }
/* indice em t do menor valor >= x, ou 0 se nao ha */
size_t ey_lower(const int *t, size_t n, int x) {
    size_t k = 1;
    while (k <= n) { __builtin_prefetch(t + (16 * k <= n ? 16 * k : 0)); k = 2 * k + (t[k] < x); }
    return k >> (__builtin_ctzll(~(unsigned long long)k) + 1);       /* desfaz as descidas a direita depois da ultima a esquerda */
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    int a[300], t[301];
    for (int n = 0; n <= 300; n++) {
        for (int i = 0; i < n; i++) a[i] = i / 2 * 4;            /* com repetidos */
        ey_build(a, t, (size_t)n);
        for (int x = -2; x < 2 * n + 6; x++) { int i = 0; while (i < n && a[i] < x) i++; size_t k = ey_lower(t, (size_t)n, x); assert(i == n ? k == 0 : k && t[k] == a[i]); }
    }
    puts("ok"); return 0;
}
