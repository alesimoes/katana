/* Tokenizacao por pares de bytes (BPE): treina juntando o par mais frequente e codifica aplicando as juncoes na ordem aprendida.
 * Tokens 0-255 = bytes; 256+i = juncao i. Versao simples O(n x juncoes); em producao, use fila de prioridade e separe por palavras. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define BP_MAX 1024
typedef struct { int a[BP_MAX], b[BP_MAX], n; } Bpe;

static size_t bp_merge(int *t, size_t n, int a, int b, int id) {
    size_t k = 0; for (size_t i = 0; i < n; k++) { if (i + 1 < n && t[i] == a && t[i + 1] == b) { t[k] = id; i += 2; } else t[k] = t[i++]; }
    return k;
}
/* aprende ate `merges` juncoes; para quando nenhum par se repete. 0 = sem memoria */
int bpe_train(Bpe *m, const uint8_t *text, size_t n, int merges) {
    int *t = malloc((n + 1) * sizeof *t), dim = 256 + BP_MAX; int *cnt = malloc((size_t)dim * (size_t)dim * sizeof *cnt); m->n = 0;
    if (!t || !cnt) { free(t); free(cnt); return 0; }
    for (size_t i = 0; i < n; i++) t[i] = text[i];
    while (m->n < merges && m->n < BP_MAX) {
        int best = 1, x = 0, y = 0; for (size_t i = 0; i + 1 < n; i++) cnt[t[i] * dim + t[i + 1]] = 0;
        for (size_t i = 0; i + 1 < n; i++) { int c = ++cnt[t[i] * dim + t[i + 1]]; if (c > best || (c == best && c > 1 && (t[i] < x || (t[i] == x && t[i + 1] < y)))) { best = c; x = t[i]; y = t[i + 1]; } }     /* empate: menor par */
        if (best < 2) break;
        m->a[m->n] = x; m->b[m->n] = y; n = bp_merge(t, n, x, y, 256 + m->n); m->n++;
    }
    free(t); free(cnt); return 1;
}
/* out tem n posicoes; devolve quantos tokens */
size_t bpe_encode(const Bpe *m, const uint8_t *text, size_t n, int *out) {
    for (size_t i = 0; i < n; i++) out[i] = text[i];
    for (int i = 0; i < m->n; i++) n = bp_merge(out, n, m->a[i], m->b[i], 256 + i);
    return n;
}
/* devolve o tamanho total; escreve so ate cap */
size_t bpe_decode(const Bpe *m, const int *t, size_t n, uint8_t *out, size_t cap) {
    size_t o = 0; int st[BP_MAX + 2];
    for (size_t i = 0; i < n; i++) { int k = 0; st[k++] = t[i]; while (k) { int x = st[--k]; if (x < 256) { if (o < cap) out[o] = (uint8_t)x; o++; } else { st[k++] = m->b[x - 256]; st[k++] = m->a[x - 256]; } } }
    return o;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    static Bpe m; const char *s = "aaabdaaabac"; int t[4000]; uint8_t d[4000]; assert(bpe_train(&m, (const uint8_t *)s, 11, 3));
    assert(m.n == 3 && m.a[0] == 'a' && m.b[0] == 'a' && bpe_encode(&m, (const uint8_t *)s, 11, t) == 5);        /* exemplo classico: XdXac */
    static uint8_t x[4000]; unsigned r = 1; const char *w[] = {"casa ", "carro ", "caminho ", "o ", "rato "};
    size_t n = 0; while (n < 3900) { r = r * 1103515245u + 12345u; const char *p = w[(r >> 8) % 5]; memcpy(x + n, p, strlen(p)); n += strlen(p); }
    assert(bpe_train(&m, x, n, 60)); size_t k = bpe_encode(&m, x, n, t); assert(k < n / 4 && bpe_decode(&m, t, k, d, sizeof d) == n && !memcmp(d, x, n));
    for (size_t i = 0; i < 3000; i++) { r = r * 1103515245u + 12345u; x[i] = (uint8_t)(r >> 16); } k = bpe_encode(&m, x, 3000, t); assert(bpe_decode(&m, t, k, d, sizeof d) == 3000 && !memcmp(d, x, 3000));      /* qualquer byte volta */
    assert(bpe_encode(&m, x, 0, t) == 0 && bpe_train(&m, x, 0, 5) && m.n == 0); puts("ok"); return 0;
}
