/* kvtool: armazenamento chave-valor num arquivo de texto.
 *   kvtool [-f ARQUIVO] COMANDO ...
 * O arquivo padrao e $KVTOOL_DB ou ./kv.db. Saida: 0 ok, 1 nao encontrada, 2 ja existe, 64 uso, 70 E/S. */
#include "cmd.h"
#include "store.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *path = getenv("KVTOOL_DB");
    if (!path || !*path) path = "kv.db";
    int i = 1;
    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        if (!strcmp(argv[i], "-f") && i + 1 < argc) { path = argv[i + 1]; i += 2; }
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { cmd_usage_all(); return KV_OK; }
        else { cmd_usage_all(); return KV_USAGE; }
    }
    if (i >= argc) { cmd_usage_all(); return KV_USAGE; }
    const Command *c = cmd_find(argv[i]);
    if (!c) { fprintf(stderr, "kvtool: comando desconhecido: %s\n", argv[i]); cmd_usage_all(); return KV_USAGE; }
    const int nargs = argc - i - 1;
    if (nargs < c->min_args || nargs > c->max_args) { fprintf(stderr, "uso: kvtool %s\n", c->usage); return KV_USAGE; }
    Store s;
    if (store_open(&s, path) != 0) die(KV_IOERR, "nao consegui ler %s", path);
    int rc = c->run(&s, nargs, argv + i + 1);
    if (rc == KV_OK && store_save(&s) != 0) { fprintf(stderr, "kvtool: nao consegui gravar %s\n", path); rc = KV_IOERR; }
    store_close(&s);
    return rc;
}
