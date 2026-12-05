/* iniget FILE SECTION KEY: imprime o valor da chave.
 * Saida: 0 achou (valor em stdout), 1 chave ausente, 2 erro (arquivo ou formato; mensagem em stderr). */
#include <stdio.h>
#include "ini.h"

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: iniget FILE SECTION KEY\n");
        return 2;
    }
    Ini ini;
    char err[512] = "";
    if (ini_load(&ini, argv[1], err, sizeof err)) {
        fprintf(stderr, "iniget: %s\n", err);
        ini_free(&ini);
        return 2;
    }
    const char *v = ini_get(&ini, argv[2], argv[3]);
    int rc = 1;
    if (v) { printf("%s\n", v); rc = 0; }
    ini_free(&ini);
    return rc;
}
