/* gatelimit: reproduz um registro de requisicoes e diz quais passariam pelo limitador.
 *   gatelimit [-l LIMITE] [-w JANELA_MS] < trace
 * Linha do trace: "<tick_ms> <cliente>"; linhas vazias e comecadas por # sao ignoradas.
 * Saida: "<tick_ms> <cliente> ALLOW|DENY" para cada requisicao, e no fim "allowed=N denied=M". */
#include "limiter.h"
#include "trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    uint32_t limit = 5, window = 1000;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-l") && i + 1 < argc) limit = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "-w") && i + 1 < argc) window = (uint32_t)strtoul(argv[++i], NULL, 10);
        else { fprintf(stderr, "uso: gatelimit [-l LIMITE] [-w JANELA_MS] < trace\n"); return 2; }
    }
    Limiter l;
    lim_init(&l, limit, window);
    TraceRec r;
    long ok = 0, no = 0;
    int rc;
    while ((rc = trace_next(stdin, &r)) > 0) {
        const int a = lim_allow(&l, r.client, r.tick);
        printf("%lu %s %s\n", (unsigned long)r.tick, r.client, a ? "ALLOW" : "DENY");
        if (a) ok++; else no++;
    }
    if (rc < 0) { fprintf(stderr, "gatelimit: linha %d invalida\n", trace_line()); lim_free(&l); return 1; }
    printf("allowed=%ld denied=%ld\n", ok, no);
    lim_free(&l);
    return 0;
}
