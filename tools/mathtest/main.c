/* programa de teste isolado da matematica avancada (sem o resto do katana): sh tools/mathtest/build.sh */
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
int main(int argc, char **argv) { return xm_cli(argc - 1, argv + 1); }
