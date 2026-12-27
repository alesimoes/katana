/* Arvore LSM em memoria: escrita numa tabela ordenada pequena; cheia, vira uma sequencia imutavel; sequencias demais
 * sao fundidas numa so. Remocao grava uma marca (tombstone), descartada so na fusao que inclui a sequencia mais antiga.
 * Em disco faltam: registro previo (WAL), arquivos com fsync e um filtro de Bloom por sequencia. */
#include <stdlib.h>
#include <string.h>

#define LSM_MEM 256                   /* entradas na tabela em memoria */
#define LSM_RUNS 4                    /* sequencias antes de fundir */
typedef struct { long key, val; int dead; } LsmEnt;
typedef struct { LsmEnt *e; size_t n; } LsmRun;
typedef struct { LsmEnt mem[LSM_MEM]; size_t nmem; LsmRun run[LSM_RUNS + 1]; int nrun; } Lsm;   /* run[nrun-1] e a mais nova */

static size_t lsm_lower(const LsmEnt *e, size_t n, long k) {
    size_t lo = 0;
    while (lo < n) { size_t m = (lo + n) / 2; if (e[m].key < k) lo = m + 1; else n = m; }
    return lo;
}
/* funde a (mais antiga) com b (mais nova): na chave repetida vale b */
static LsmRun lsm_merge(LsmRun a, LsmRun b, int drop_dead) {
    LsmRun o = {malloc((a.n + b.n + 1) * sizeof(LsmEnt)), 0};
    if (!o.e) abort();
    for (size_t i = 0, j = 0; i < a.n || j < b.n;) {
        LsmEnt x;
        if (j == b.n || (i < a.n && a.e[i].key < b.e[j].key)) x = a.e[i++];
        else { if (i < a.n && a.e[i].key == b.e[j].key) i++; x = b.e[j++]; }
        if (!(x.dead && drop_dead)) o.e[o.n++] = x;
    }
    free(a.e); free(b.e); return o;
}
void lsm_flush(Lsm *t) {
    if (!t->nmem) return;
    LsmRun r = {malloc(t->nmem * sizeof(LsmEnt)), t->nmem};
    if (!r.e) abort();
    memcpy(r.e, t->mem, t->nmem * sizeof(LsmEnt));
    t->run[t->nrun++] = r; t->nmem = 0;
    if (t->nrun > LSM_RUNS) {         /* das mais novas para as mais antigas: so a ultima fusao toca a base */
        while (t->nrun > 1) { t->run[t->nrun - 2] = lsm_merge(t->run[t->nrun - 2], t->run[t->nrun - 1], t->nrun == 2); t->nrun--; }
    }
}
static void lsm_write(Lsm *t, LsmEnt x) {
    size_t i = lsm_lower(t->mem, t->nmem, x.key);
    if (i < t->nmem && t->mem[i].key == x.key) { t->mem[i] = x; return; }
    memmove(t->mem + i + 1, t->mem + i, (t->nmem - i) * sizeof(LsmEnt));
    t->mem[i] = x;
    if (++t->nmem == LSM_MEM) lsm_flush(t);
}
void lsm_put(Lsm *t, long k, long v) { lsm_write(t, (LsmEnt){k, v, 0}); }
void lsm_del(Lsm *t, long k) { lsm_write(t, (LsmEnt){k, 0, 1}); }
/* do mais novo para o mais antigo: a primeira ocorrencia decide */
int lsm_get(const Lsm *t, long k, long *v) {
    size_t i = lsm_lower(t->mem, t->nmem, k);
    const LsmEnt *x = i < t->nmem && t->mem[i].key == k ? &t->mem[i] : NULL;
    for (int r = t->nrun - 1; r >= 0 && !x; r--) {
        i = lsm_lower(t->run[r].e, t->run[r].n, k);
        if (i < t->run[r].n && t->run[r].e[i].key == k) x = &t->run[r].e[i];
    }
    if (!x || x->dead) return 0;
    *v = x->val; return 1;
}
void lsm_free(Lsm *t) { for (int i = 0; i < t->nrun; i++) free(t->run[i].e); memset(t, 0, sizeof *t); }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static Lsm t; static long ref[5000]; static char on[5000]; unsigned s = 1;
    for (int i = 0; i < 60000; i++) {
        s = s * 1103515245u + 12345u; long k = (s >> 8) % 5000;
        if ((s >> 24) % 4 == 0) { lsm_del(&t, k); on[k] = 0; } else { lsm_put(&t, k, i); ref[k] = i; on[k] = 1; }
    }
    for (int pass = 0; pass < 2; pass++) {
        for (long k = 0; k < 5000; k++) { long v = -1; int ok = lsm_get(&t, k, &v); assert(ok == on[k] && (!ok || v == ref[k])); }
        lsm_flush(&t);
    }
    lsm_free(&t); puts("ok"); return 0;
}
