/* ---------- studio/api.h: contrato entre a espinha do estudio e os modulos de pecas (docs/studio/architecture.md) ----------
 * Cada parte (src/studio/geo, mat, phys, game, audio, view, import) e um modulo do katana (src/modules/studio_*.c, docs/modules.md), comeca com
 * #include "studio/api.h" e diz o que faz com um #define no fim do seu all.c, que o arquivo do modulo poe no encaixe "studio.part" (StMaker):
 *     #define ST_MAKER_GEO geo_make, "crystal|rock|tower", "hard-surface and organic props", "{\"kind\":\"crystal\",\"sides\":6}"
 * ou seja: funcao, tipos que faz separados por |, uma linha de ajuda, um exemplo curto. A espinha so ve as partes
 * ligadas; uma ausente ou desligada nao quebra nada. O modulo escreve UM arquivo no caminho pedido; quem confere e a espinha, nunca o proprio modulo. */
#ifndef KATANA_STUDIO_API_H
#define KATANA_STUDIO_API_H
#include <stdint.h>

#define ST_FORMAT 1                 /* versao de game.json ("format") */
#define ST_TRIS_PART 20000          /* teto das formas geradas (dado de teste) quando o pedido nao diz outro; modelo importado nao tem teto */

typedef struct {                    /* o que a espinha pede */
    const char *id;                 /* nome da peca no projeto: a-z 0-9 _ */
    const char *kind;               /* um dos tipos anunciados */
    const char *spec;               /* objeto JSON com os parametros, como o modelo escreveu; pode ter chaves de outros modulos */
    const char *out;                /* arquivo a gravar: .glb (malha, material, animacao) ou .wav (som) */
    double size[3];                 /* caixa pedida em metros: x, y (altura), z; 0 = livre */
    uint64_t seed;                  /* o mesmo pedido com a mesma semente grava os mesmos bytes */
    long max_tris;                  /* teto de triangulos pedido; 0 = sem teto: um modelo de fora entra com a malha inteira */
} StAsk;
typedef struct {                    /* o que o modulo devolve */
    char note[600];                 /* uma ou duas linhas: o que foi feito, com numeros */
    char error[300];                /* se falhou: o que esta errado, com a chave do JSON */
    char next[200];                 /* se falhou: a proxima acao concreta, com um valor que funciona */
} StGot;
typedef int (*StMake)(const StAsk *ask, StGot *got);      /* 1 = gravou; 0 = falhou (error e next preenchidos) */
typedef struct {                    /* uma parte do estudio, no encaixe "studio.part" */
    StMake fn; const char *kinds, *help, *example;      /* os quatro valores do ST_MAKER_* */
    int test;                       /* 1 = formas para teste: funcionam se pedidas pelo nome, mas o catalogo nao as oferece */
    const char *verb; int (*cmd)(int argc, char **argv);      /* subcomando proprio: katana studio <verb> ... */
} StMaker;
/* uma tecnica de desenho (docs/studio/representation.md), no encaixe "studio.tech". name: clusters, displacement, curves, splats, volume, particles,
 * layers, cloth; ou hair, light, render, para as ferramentas StudioHair, StudioLight e StudioRender(quality="final"). Tecnica que ninguem oferece
 * responde "not available" sozinha: por a implementacao no encaixe e tudo o que falta para a ferramenta dela passar a funcionar.
 *   make: ask->kind = name; ask->spec = os argumentos da ferramenta (file = o .glb, part = o material); grava ask->out
 *   draw: grava em ask->out (.png, sem texto) a cena do pedido {"file","part","technique","camera":[yaw,pitch],"light","width","height"}: a comparacao usa */
typedef struct { const char *name; StMake make, draw; const char *help, *example; } StTech;
#ifndef KATANA_GAME_MECH            /* o mesmo tipo de app/game.c, para o encaixe "game.mechanics" */
#define KATANA_GAME_MECH
typedef struct { int (*run)(const char *dir, const char *title, const char *engine, const char *what); } GameMech;
#endif
#endif
