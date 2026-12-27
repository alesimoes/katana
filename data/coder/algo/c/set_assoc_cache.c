/* Simulador de cache associativa por conjuntos com LRU: endereco = [etiqueta | conjunto | deslocamento na linha].
 * Serve para prever faltas de um padrao de acesso e ver faltas de conflito. */
#include <stdint.h>
#include <string.h>

#define CS_SETS 64
#define CS_WAYS 8
#define CS_LINE 64                    /* 64 x 8 x 64 = 32 KiB, L1 de dados comum */
typedef struct { uint64_t tag[CS_WAYS], used[CS_WAYS]; uint8_t valid[CS_WAYS], dirty[CS_WAYS]; } CsSet;
typedef struct { CsSet set[CS_SETS]; int ways; uint64_t tick, hits, misses, writebacks; } CacheSim;

void cs_init(CacheSim *c, int ways) { memset(c, 0, sizeof *c); c->ways = ways; }       /* ways de 1 (mapeada direta) a CS_WAYS */
/* 1 = acerto. Escrita com alocacao (write-allocate) e gravacao adiada (write-back) */
int cs_access(CacheSim *c, uint64_t addr, int write) {
    uint64_t line = addr / CS_LINE, tag = line / CS_SETS; CsSet *s = &c->set[line % CS_SETS]; int v = 0; c->tick++;
    for (int i = 0; i < c->ways; i++) if (s->valid[i] && s->tag[i] == tag) { s->used[i] = c->tick; s->dirty[i] |= (uint8_t)write; c->hits++; return 1; }
    for (int i = 0; i < c->ways; i++) { if (!s->valid[i]) { v = i; break; } if (s->used[i] < s->used[v]) v = i; }
    if (s->valid[v] && s->dirty[v]) c->writebacks++;
    s->valid[v] = 1; s->tag[v] = tag; s->used[v] = c->tick; s->dirty[v] = (uint8_t)write; c->misses++; return 0;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static CacheSim c; cs_init(&c, 8);
    for (uint64_t a = 0; a < 32768; a += 4) cs_access(&c, a, 0);
    assert(c.misses == 512 && c.hits == 8192 - 512);                     /* sequencial: uma falta por linha */
    for (uint64_t a = 0; a < 32768; a += 64) assert(cs_access(&c, a, 1));   /* cabe inteiro */
    for (uint64_t a = 32768; a < 65536; a += 64) assert(!cs_access(&c, a, 0));
    assert(c.writebacks == 512);
    cs_init(&c, 8); for (int r = 0; r < 10; r++) for (int i = 0; i < 9; i++) cs_access(&c, (uint64_t)i * 4096, 0);
    assert(c.hits == 0);                                                 /* 9 linhas no mesmo conjunto de 8 vias: LRU erra sempre */
    cs_init(&c, 8); for (int r = 0; r < 10; r++) for (int i = 0; i < 8; i++) cs_access(&c, (uint64_t)i * 4096, 0); assert(c.misses == 8);
    cs_init(&c, 1); for (int r = 0; r < 10; r++) for (int i = 0; i < 2; i++) cs_access(&c, (uint64_t)i * 4096, 0); assert(c.hits == 0);
    enum { N = 256 }; uint64_t row, col;                                 /* matriz por linha e por coluna */
    cs_init(&c, 8); for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) cs_access(&c, (uint64_t)(i * N + j) * 8, 0); row = c.misses;
    cs_init(&c, 8); for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) cs_access(&c, (uint64_t)(i * N + j) * 8, 0); col = c.misses;
    assert(row == N * N / 8 && col == N * N); puts("ok"); return 0;
}
