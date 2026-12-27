/* Juncao por dispersao (inner join por igualdade): monta a tabela com o lado menor e percorre o outro.
 * Se o lado menor nao couber na memoria, particione os dois lados pelo hash e junte cada par de particoes. */
#include <stdint.h>
#include <stdlib.h>

typedef struct { int64_t key; long row; } HjRow;
typedef void (*HjEmit)(long build_row, long probe_row, void *u);

static uint64_t hj_hash(int64_t k) { uint64_t h = (uint64_t)k; h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ull; return h ^ h >> 33; }
/* emite cada par com chave igual (chaves repetidas geram todos os pares); nb < 2^31; devolve os pares, ou -1 sem memoria */
long hash_join(const HjRow *build, size_t nb, const HjRow *probe, size_t np, HjEmit emit, void *u) {
    size_t cap = 16; while (cap < nb * 2) cap *= 2;
    int32_t *head = malloc(cap * sizeof *head), *next = malloc((nb + 1) * sizeof *next); long out = -1;
    if (head && next) {
        out = 0; for (size_t i = 0; i < cap; i++) head[i] = -1;
        for (size_t i = nb; i-- > 0;) { size_t h = hj_hash(build[i].key) & (cap - 1); next[i] = head[h]; head[h] = (int32_t)i; }
        for (size_t i = 0; i < np; i++) for (int32_t j = head[hj_hash(probe[i].key) & (cap - 1)]; j >= 0; j = next[j])
            if (build[j].key == probe[i].key) { emit(build[j].row, probe[i].row, u); out++; }
    }
    free(head); free(next); return out;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
static char seen[200][300];
static void got(long a, long b, void *u) { (void)u; assert(!seen[a][b]); seen[a][b] = 1; }
int main(void) {
    HjRow a[200], b[300]; unsigned s = 1;
    for (int t = 0; t < 50; t++) {
        long e = 0; memset(seen, 0, sizeof seen);
        for (int i = 0; i < 200; i++) { s = s * 1103515245u + 12345u; a[i] = (HjRow){(int64_t)((s >> 8) % (10 + t * 10)) - 5, i}; }
        for (int i = 0; i < 300; i++) { s = s * 1103515245u + 12345u; b[i] = (HjRow){(int64_t)((s >> 8) % (10 + t * 10)) - 5, i}; }
        for (int i = 0; i < 200; i++) for (int j = 0; j < 300; j++) e += a[i].key == b[j].key;
        assert(hash_join(a, 200, b, 300, got, NULL) == e);
        for (int i = 0; i < 200; i++) for (int j = 0; j < 300; j++) assert(seen[i][j] == (a[i].key == b[j].key));
    }
    assert(hash_join(a, 0, b, 300, got, NULL) == 0 && hash_join(a, 200, b, 0, got, NULL) == 0);
    puts("ok"); return 0;
}
