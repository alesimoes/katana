/* wordcount: conta palavras da entrada padrao e mostra as N mais frequentes.
 *   wordcount [-n N] [-s stopwords.txt] < texto
 * Palavras: letras ASCII, minusculas. Stopwords sao removidas no fim (hm_del).
 * Saida: "contagem palavra", da maior para a menor; empate em ordem alfabetica. */
#include "hashmap.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HashMap *g_map;

static int cmp(const void *a, const void *b) {
    const char *ka = *(const char *const *)a, *kb = *(const char *const *)b;
    long va = *hm_get(g_map, ka), vb = *hm_get(g_map, kb);
    if (va != vb) return va < vb ? 1 : -1;
    return strcmp(ka, kb);
}

int main(int argc, char **argv) {
    int top = 10;
    const char *stop = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc) top = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) stop = argv[++i];
        else { fprintf(stderr, "uso: wordcount [-n N] [-s stopwords] < texto\n"); return 2; }
    }
    HashMap m;
    hm_init(&m);
    g_map = &m;
    char w[256];
    size_t wl = 0;
    int c;
    while ((c = getchar()) != EOF) {
        if (c < 128 && isalpha(c)) {
            if (wl < sizeof w - 1) w[wl++] = (char)tolower(c);
        } else if (wl) {
            w[wl] = 0; (*hm_put(&m, w))++; wl = 0;
        }
    }
    if (wl) { w[wl] = 0; (*hm_put(&m, w))++; }
    if (stop) {
        FILE *f = fopen(stop, "r");
        if (!f) { perror(stop); hm_free(&m); return 1; }
        char line[256];
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0]) hm_del(&m, line);
        }
        fclose(f);
    }
    const char **keys = malloc((m.count + 1) * sizeof *keys);
    size_t n = hm_keys(&m, keys, m.count);
    qsort(keys, n, sizeof *keys, cmp);
    for (size_t i = 0; i < n && (int)i < top; i++) printf("%ld %s\n", *hm_get(&m, keys[i]), keys[i]);
    free(keys);
    hm_free(&m);
    return 0;
}
