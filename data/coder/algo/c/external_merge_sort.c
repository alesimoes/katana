/* Ordenacao externa: arquivo de int64 maior que a memoria. Gera sequencias ordenadas do tamanho da memoria e as intercala
 * com uma arvore de perdedores (uma comparacao por nivel). Uma passada de intercalacao, ate 64 sequencias. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define XS_WAYS 64
#define XS_BUF 1024                   /* itens lidos por vez de cada sequencia */
typedef struct { int64_t *buf; size_t pos, n; long at, left; } XsRun;

static int xs_cmp(const void *a, const void *b) { int64_t x = *(const int64_t *)a, y = *(const int64_t *)b; return (x > y) - (x < y); }
static int xs_fill(FILE *f, XsRun *r) {                      /* 0 = erro de leitura */
    size_t k = r->left < XS_BUF ? (size_t)r->left : XS_BUF; r->pos = 0; r->n = k; if (!k) return 1;
    if (fseek(f, r->at * (long)sizeof(int64_t), SEEK_SET) || fread(r->buf, sizeof(int64_t), k, f) != k) return 0;
    r->at += (long)k; r->left -= (long)k; return 1;
}
/* a vem antes de b? sequencia esgotada perde de todas; empate pelo indice */
static int xs_less(const XsRun *r, int a, int b) {
    if (!r[a].n || !r[b].n) return r[a].n ? 1 : r[b].n ? 0 : a < b;
    int64_t x = r[a].buf[r[a].pos], y = r[b].buf[r[b].pos]; return x != y ? x < y : a < b;
}
/* mem = itens na memoria; 1 = ok, 0 = erro de disco, de memoria ou sequencias demais */
int external_sort(FILE *in, FILE *out, size_t mem) {
    FILE *tmp = tmpfile(); int64_t *m = malloc(mem * sizeof *m), *all = NULL; XsRun r[XS_WAYS]; int nr = 0, ok = tmp && m; long at = 0; size_t k;
    while (ok && (k = fread(m, sizeof *m, mem, in)) > 0) {
        if (nr == XS_WAYS) { ok = 0; break; }
        qsort(m, k, sizeof *m, xs_cmp); ok = fwrite(m, sizeof *m, k, tmp) == k;
        r[nr++] = (XsRun){.at = at, .left = (long)k}; at += (long)k;
    }
    ok = ok && !ferror(in) && !fflush(tmp); free(m);
    if (ok && nr) ok = (all = malloc((size_t)nr * XS_BUF * sizeof *all)) != NULL;
    for (int i = 0; ok && i < nr; i++) { r[i].buf = all + (size_t)i * XS_BUF; ok = xs_fill(tmp, &r[i]); }
    if (ok && nr) {
        int lose[XS_WAYS], win[2 * XS_WAYS];                 /* folhas em nr..2nr-1; lose[k] = perdedor do no k */
        for (int i = 0; i < nr; i++) win[nr + i] = i;
        for (int i = nr - 1; i > 0; i--) { int a = win[2 * i], b = win[2 * i + 1], w = xs_less(r, a, b); win[i] = w ? a : b; lose[i] = w ? b : a; }
        for (int w = nr > 1 ? win[1] : 0; ok && r[w].n;) {
            ok = fwrite(&r[w].buf[r[w].pos], sizeof(int64_t), 1, out) == 1;
            if (++r[w].pos == r[w].n) ok = ok && xs_fill(tmp, &r[w]);
            for (int i = (w + nr) / 2; i > 0; i /= 2) if (xs_less(r, lose[i], w)) { int t = lose[i]; lose[i] = w; w = t; }       /* so o caminho ate a raiz */
        }
    }
    free(all); if (tmp) fclose(tmp);
    return ok && !fflush(out);
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
int main(void) {
    static int64_t a[60000], b[60000]; uint64_t s = 1; const size_t d[][2] = {{0, 100}, {1, 100}, {100, 100}, {101, 100}, {60000, 1000}, {60000, 1009}, {5000, 4999}};
    for (int t = 0; t < 7; t++) {
        size_t n = d[t][0]; for (size_t i = 0; i < n; i++) { s = s * 6364136223846793005ull + 1442695040888963407ull; a[i] = t & 1 ? (int64_t)s : (int64_t)(s >> 60); }
        FILE *f = tmpfile(), *g = tmpfile(); assert(f && g); assert(fwrite(a, 8, n, f) == n); rewind(f); assert(external_sort(f, g, d[t][1])); rewind(g);
        assert(fread(b, 8, 60000, g) == n); qsort(a, n, 8, xs_cmp); for (size_t i = 0; i < n; i++) assert(a[i] == b[i]);
        fclose(f); fclose(g);
    }
    puts("ok"); return 0;
}
