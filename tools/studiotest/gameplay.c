/* binario isolado do modulo de mecanicas (src/studio/game), para testar sem compilar o katana inteiro. Uso em gameplay.sh:
 *   new <pasta> <titulo> <web|godot> <descricao>    make <tipo> <saida> <semente> <json>    damage <semente> <n>   (sorteios e danos, para comparar com o JS) */
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "studio/game/all.c"
static const struct { StMake f; const char *kinds, *help, *example; } MAKER = {ST_MAKER_GAME};
int main(int c, char **v) {
    if (c == 6 && !strcmp(v[1], "new")) return game_mechanics(v[2], v[3], v[4], v[5]);
    if (c == 6 && !strcmp(v[1], "make")) { StAsk q = {"part", v[2], v[5], v[3], {0, 0, 0}, strtoull(v[4], NULL, 10), ST_TRIS_PART}; StGot g; const int ok = MAKER.f(&q, &g); printf(ok ? "%s\n" : "error: %s\nnext: %s\n", ok ? g.note : g.error, g.next); return !ok; }
    if (c == 4 && !strcmp(v[1], "damage")) { uint32_t s = (uint32_t)strtoul(v[2], NULL, 10); for (int i = 0; i < atoi(v[3]); i++) { const GkHit h = {60 + i % 90, i % 30, i % 50, 150 + i % 100}; printf("%d\n", gk_damage(&s, 5 + i % 40, i % 70, &h, i % 9 * 10)); } return 0; }
    printf("%s\n%s\n", MAKER.kinds, MAKER.example); return 2;
}
