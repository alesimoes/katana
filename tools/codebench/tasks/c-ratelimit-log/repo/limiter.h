#ifndef LIMITER_H
#define LIMITER_H
#include <stdint.h>

/* janela fixa por cliente: a primeira requisicao abre a janela; ate `limit` requisicoes passam
 * enquanto o tempo desde a abertura for menor que `window_ms`. O relogio e o contador de ticks
 * do equipamento (ms, 32 bits, da a volta a cada ~49,7 dias). */
typedef struct {
    char client[32];
    uint32_t start;
    uint32_t used;
    int in_use;
} Bucket;

typedef struct {
    Bucket *b;
    int nb, cap;
    uint32_t limit, window_ms;
} Limiter;

void lim_init(Limiter *l, uint32_t limit, uint32_t window_ms);
void lim_free(Limiter *l);
int lim_allow(Limiter *l, const char *client, uint32_t now);   /* 1 = passa, 0 = barra */
#endif
