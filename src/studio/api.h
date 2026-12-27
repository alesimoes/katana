/* ---------- studio/api.h: contrato entre a espinha do estudio e os modulos de pecas (docs/studio/architecture.md) ----------
 * Um modulo (src/body, src/studio/geo, mat, phys, game, audio, view) e incluido em src/katana.c ANTES de studio/all.c, comeca com
 * #include "studio/api.h" e se anuncia com um #define no fim do seu all.c:
 *     #define ST_MAKER_GEO geo_make, "crystal|rock|tower", "hard-surface and organic props", "{\"kind\":\"crystal\",\"sides\":6}"
 * ou seja: funcao, tipos que faz separados por |, uma linha de ajuda, um exemplo curto. A espinha so olha os #define: um modulo
 * ausente nao quebra a compilacao. O modulo escreve UM arquivo no caminho pedido; quem confere e a espinha, nunca o proprio modulo. */
#ifndef KATANA_STUDIO_API_H
#define KATANA_STUDIO_API_H
#include <stdint.h>

#define ST_FORMAT 1                 /* versao de game.json ("format") */
#define ST_TRIS_PART 20000          /* teto de triangulos de uma peca, se o pedido nao disser outro */

typedef struct {                    /* o que a espinha pede */
    const char *id;                 /* nome da peca no projeto: a-z 0-9 _ */
    const char *kind;               /* um dos tipos anunciados */
    const char *spec;               /* objeto JSON com os parametros, como o modelo escreveu; pode ter chaves de outros modulos */
    const char *out;                /* arquivo a gravar: .glb (malha, material, animacao) ou .wav (som) */
    double size[3];                 /* caixa pedida em metros: x, y (altura), z; 0 = livre */
    uint64_t seed;                  /* o mesmo pedido com a mesma semente grava os mesmos bytes */
    long max_tris;                  /* teto de triangulos */
} StAsk;
typedef struct {                    /* o que o modulo devolve */
    char note[200];                 /* uma linha: o que foi feito, com numeros */
    char error[300];                /* se falhou: o que esta errado, com a chave do JSON */
    char next[200];                 /* se falhou: a proxima acao concreta, com um valor que funciona */
} StGot;
typedef int (*StMake)(const StAsk *ask, StGot *got);      /* 1 = gravou; 0 = falhou (error e next preenchidos) */
#endif
