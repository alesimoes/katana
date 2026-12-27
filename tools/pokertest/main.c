/* programa de teste isolado da ferramenta Poker (sem o resto do katana): sh tools/pokertest/build.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <strings.h>
#include <time.h>
#include <sys/stat.h>
#include "../../src/math/all.c"
#include "../../src/games/poker_all.c"
int main(int argc, char **argv) { return pk_cli(argc - 1, argv + 1); }
