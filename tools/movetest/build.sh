#!/bin/sh
# compila o teste isolado dos movimentos de pessoa: sh tools/movetest/build.sh [saida]
cd "$(dirname "$0")/../.." || exit 1
exec nice -n 19 gcc -std=gnu11 -O2 -mavx2 -ffast-math -Wall -Isrc -o "${1:-tools/movetest/movetest}" tools/movetest/main.c -lm $CFLAGS
