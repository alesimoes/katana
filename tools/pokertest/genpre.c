/* gera as tabelas de src/games: poker_pre.inc (equidade exata antes do flop entre as 169 classes de maos iniciais, x 65535, i <= j
 * linha a linha) e poker_rank.inc (cada classe contra mao aleatoria), somando todas as mesas de cinco cartas (so uma por classe de
 * troca de naipes, com o peso dela). Uns minutos em varias threads.
 * gcc -O3 -mavx2 -o genpre tools/pokertest/genpre.c -lpthread && ./genpre src/games */
#define PK_NO_TABLES
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "../../src/games/poker_core.c"
#define NT 8
static int (*g_b)[6]; static int g_n;
static uint64_t g_w[NT][169][169], g_t[NT][169][169];      /* pontos (2 vitoria, 1 empate) e total x2 */
static void *work(void *arg) {
    const int id = (int)(long)arg;
    for (int k = id; k < g_n; k += NT) {
        uint64_t bb = 0, m = 0; for (int i = 0; i < 5; i++) { bb |= pk_bit(g_b[k][i]); m |= 1ull << g_b[k][i]; }
        const uint64_t w = (uint64_t)g_b[k][5];
        uint32_t v[PK_NC]; uint64_t mk[PK_NC]; uint8_t cl[PK_NC]; int n = 0;
        for (int i = 0; i < PK_NC; i++) if (!(pk_m52[i] & m)) { v[n] = pk_eval(bb | pk_bits[i]); mk[n] = pk_m52[i]; cl[n++] = pk_cls[i]; }
        for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) if (!(mk[i] & mk[j])) {
            const unsigned s = (v[i] > v[j]) * 2u + (v[i] == v[j]);
            g_w[id][cl[i]][cl[j]] += w * s; g_t[id][cl[i]][cl[j]] += 2 * w;
        }
    }
    return NULL;
}
int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "uso: genpre <pasta de saida>\n"); return 2; }
    pk_init();
    int pm[24][4], np = 0;
    for (int x = 0; x < 256; x++) { const int a = x >> 6, b = x >> 4 & 3, c = x >> 2 & 3, d = x & 3; if ((1 << a | 1 << b | 1 << c | 1 << d) == 15) { pm[np][0] = a; pm[np][1] = b; pm[np][2] = c; pm[np++][3] = d; } }
    g_b = malloc(sizeof *g_b * 200000); long tot = 0; int c[5];
    for (c[0] = 0; c[0] < 52; c[0]++) for (c[1] = c[0] + 1; c[1] < 52; c[1]++) for (c[2] = c[1] + 1; c[2] < 52; c[2]++) for (c[3] = c[2] + 1; c[3] < 52; c[3]++) for (c[4] = c[3] + 1; c[4] < 52; c[4]++) {
        uint64_t m = 0; for (int i = 0; i < 5; i++) m |= 1ull << c[i];
        int stab = 0, min = 1;
        for (int p = 0; p < 24 && min; p++) { uint64_t q = 0; for (int i = 0; i < 5; i++) q |= 1ull << ((c[i] & ~3) | pm[p][c[i] & 3]); if (q < m) min = 0; if (q == m) stab++; }
        if (!min) continue;
        memcpy(g_b[g_n], c, sizeof c); g_b[g_n][5] = 24 / stab; tot += 24 / stab; g_n++;
    }
    fprintf(stderr, "%d classes de mesa, %ld mesas\n", g_n, tot);
    pthread_t t[NT];
    for (long i = 0; i < NT; i++) pthread_create(&t[i], NULL, work, (void *)i);
    for (int i = 0; i < NT; i++) pthread_join(t[i], NULL);
    static double W[169][169], Q[169][169];
    for (int i = 0; i < 169; i++) for (int j = 0; j < 169; j++) for (int x = 0; x < NT; x++) {
        const double w = (double)g_w[x][i][j], q = (double)g_t[x][i][j]; W[i][j] += w; Q[i][j] += q; W[j][i] += q - w; Q[j][i] += q;
    }
    char p[600]; snprintf(p, sizeof p, "%s/poker_pre.inc", argv[1]); FILE *f = fopen(p, "w"); if (!f) return 1;
    int k = 0;
    for (int i = 0; i < 169; i++) for (int j = i; j < 169; j++, k++) fprintf(f, "%s%d", !k ? "" : k % 24 ? "," : ",\n", (int)(W[i][j] / Q[i][j] * 65535 + 0.5));
    fprintf(f, "\n"); fclose(f);
    snprintf(p, sizeof p, "%s/poker_rank.inc", argv[1]); f = fopen(p, "w"); if (!f) return 1;
    for (int i = 0; i < 169; i++) { double w = 0, q = 0; for (int j = 0; j < 169; j++) { w += W[i][j]; q += Q[i][j]; } fprintf(f, "%s%d", !i ? "" : i % 24 ? "," : ",\n", (int)(w / q * 65535 + 0.5)); }
    fprintf(f, "\n"); fclose(f);
    return 0;
}
