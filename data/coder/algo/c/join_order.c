/* Ordem de juncao por programacao dinamica sobre subconjuntos (Selinger, com arvores ramificadas). Custo = soma dos tamanhos dos
 * resultados intermediarios. Os produtos cartesianos entram, so que caros. Ate 16 tabelas: O(3^n). */
#include <math.h>
#include <stdlib.h>

#define JO_MAX 16
typedef struct { double rows, cost; int left; } JoPlan;      /* left = subconjunto da esquerda; 0 = tabela sozinha */

/* rows[i] = linhas da tabela; sel[i][j] = seletividade da juncao (1 = sem condicao), simetrica. Devolve plano por subconjunto
 * (indice = mapa de bits; o final e [(1<<n)-1]; libere com free), ou NULL */
JoPlan *join_order(const double *rows, const double sel[][JO_MAX], int n) {
    if (n < 1 || n > JO_MAX) return NULL;
    JoPlan *p = calloc((size_t)1 << n, sizeof *p); if (!p) return NULL;
    for (int s = 1; s < 1 << n; s++) {
        int i = __builtin_ctz((unsigned)s), rest = s & (s - 1);
        if (!rest) { p[s].rows = rows[i]; continue; }
        p[s].rows = p[rest].rows * rows[i]; for (int m = rest; m; m &= m - 1) p[s].rows *= sel[i][__builtin_ctz((unsigned)m)];
        p[s].cost = INFINITY;
        for (int l = (s - 1) & s; l; l = (l - 1) & s) {      /* todos os subconjuntos proprios */
            if (l < (s ^ l)) continue;                       /* o par (l, r) e simetrico */
            double c = p[l].cost + p[s ^ l].cost + p[s].rows; if (c < p[s].cost) { p[s].cost = c; p[s].left = l; }
        }
    }
    return p;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static double R[JO_MAX], S[JO_MAX][JO_MAX];
static double size(int s) { double r = 1; for (int i = 0; i < 6; i++) if (s >> i & 1) { r *= R[i]; for (int j = 0; j < i; j++) if (s >> j & 1) r *= S[i][j]; } return r; }
static double brute(int *t, int n) {                         /* junta quaisquer dois resultados, em qualquer ordem */
    if (n == 1) return 0;
    double b = INFINITY;
    for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) { int u[6], k = 0; for (int q = 0; q < n; q++) if (q != i && q != j) u[k++] = t[q]; u[k++] = t[i] | t[j]; b = fmin(b, size(t[i] | t[j]) + brute(u, k)); }
    return b;
}
int main(void) {
    unsigned s = 1;
    for (int t = 0; t < 40; t++) {
        int n = 1 + t % 5; for (int i = 0; i < 6; i++) { s = s * 1103515245u + 12345u; R[i] = 1 + (s >> 8) % 1000; for (int j = 0; j < i; j++) { s = s * 1103515245u + 12345u; S[i][j] = S[j][i] = (s >> 8) % 3 ? 1 : 1.0 / (1 + (s >> 12) % 500); } }
        JoPlan *p = join_order(R, S, n); int one[6] = {1, 2, 4, 8, 16, 32}; double e = brute(one, n), g = p[(1 << n) - 1].cost; assert(fabs(g - e) <= 1e-9 * (1 + e)); free(p);
    }
    assert(!join_order(R, S, 17)); puts("ok"); return 0;
}
