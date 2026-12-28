/* Alocacao de registradores por coloracao do grafo de interferencia (Chaitin e Briggs, coloracao otimista).
 * Sem fusao de copias. Quem ficar com -1 vai para a pilha: gere carga/gravacao e rode de novo. */
#include <stdint.h>

#define GC_MAX 64
/* adj[i] = mapa de bits dos vizinhos (simetrico, sem laco); cost[i] = custo de ir para a pilha; k de 1 a 32 cores.
 * color[i] = 0..k-1, ou -1; devolve quantos ficaram sem cor */
int graph_color(const uint64_t *adj, const double *cost, int n, int k, int *color) {
    int stack[GC_MAX], ns = 0, spill = 0; uint64_t left = n == 64 ? ~0ull : (1ull << n) - 1;
    while (left) {
        int pick = -1; double best = 0;
        for (uint64_t m = left; m; m &= m - 1) {             /* grau < k: sempre tera cor, sai primeiro */
            int i = __builtin_ctzll(m);
            if (__builtin_popcountll(adj[i] & left) < k) { pick = i; break; }
        }
        if (pick < 0) for (uint64_t m = left; m; m &= m - 1) {       /* candidato: menor custo por grau */
            int i = __builtin_ctzll(m); double c = cost[i] / __builtin_popcountll(adj[i] & left);
            if (pick < 0 || c < best) { pick = i; best = c; }
        }
        left &= ~(1ull << pick); stack[ns++] = pick;
    }
    for (int i = 0; i < n; i++) color[i] = -1;
    while (ns) {
        int i = stack[--ns]; uint32_t used = 0;
        for (uint64_t m = adj[i]; m; m &= m - 1) { int j = __builtin_ctzll(m); if (color[j] >= 0) used |= 1u << color[j]; }
        uint32_t freec = ~used & (k == 32 ? ~0u : (1u << k) - 1);
        if (freec) color[i] = __builtin_ctz(freec); else spill++;
    }
    return spill;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    int c[GC_MAX]; double w[GC_MAX]; for (int i = 0; i < GC_MAX; i++) w[i] = 1 + i % 5;
    uint64_t ring[4] = {2 | 8, 1 | 4, 2 | 8, 1 | 4};         /* ciclo de 4: grau 2, mas cabe em 2 cores (otimista) */
    assert(graph_color(ring, w, 4, 2, c) == 0 && c[0] == c[2] && c[1] == c[3] && c[0] != c[1]);
    uint64_t full[4] = {14, 13, 11, 7}; double cost[4] = {9, 1, 9, 9};
    assert(graph_color(full, cost, 4, 3, c) == 1 && c[1] == -1);     /* sai o mais barato */
    unsigned s = 6;
    for (int t = 0; t < 300; t++) {
        uint64_t a[40] = {0}; int k = 2 + t % 10, maxd = 0;
        for (int i = 0; i < 40; i++) for (int j = 0; j < i; j++) { s = s * 1103515245u + 12345u; if ((s >> 8) % 100 < 15) { a[i] |= 1ull << j; a[j] |= 1ull << i; } }
        int sp = graph_color(a, w, 40, k, c), cnt = 0;
        for (int i = 0; i < 40; i++) { int d = __builtin_popcountll(a[i]); if (d > maxd) maxd = d; cnt += c[i] < 0; for (int j = 0; j < i; j++) if (a[i] >> j & 1) assert(c[i] < 0 || c[i] != c[j]); }
        assert(cnt == sp && (maxd >= k || !sp));
    }
    puts("ok"); return 0;
}
