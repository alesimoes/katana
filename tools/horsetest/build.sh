#!/bin/sh
# compila o teste isolado do cavalo: sh tools/horsetest/build.sh [saida]
cd "$(dirname "$0")/../.." || exit 1
sh tools/genstudio.sh && sh tools/genmotion.sh || exit 1
exec nice -n ${NICE:-19} gcc -std=gnu11 -O2 -mavx2 -mfma -mf16c -ffast-math -fno-finite-math-only -Wall -Wno-unused-function -Wno-unused-variable -Wno-misleading-indentation -Isrc -I. -o "${1:-tools/horsetest/horsetest}" tools/horsetest/main.c -lm -lpthread $CFLAGS
