#!/bin/sh
# compila o teste isolado dos movimentos de pessoa: sh tools/movetest/build.sh [saida]
cd "$(dirname "$0")/../.." || exit 1
sh tools/genstudio.sh && sh tools/genmotion.sh && sh tools/gendirector.sh || exit 1
exec nice -n ${NICE:-19} gcc -std=gnu11 -O2 -mavx2 -ffast-math -fno-finite-math-only -Wall -Wno-unused-function -Wno-unused-variable -Wno-misleading-indentation -Isrc -o "${1:-tools/movetest/movetest}" tools/movetest/${2:-life}.c -lm $CFLAGS
