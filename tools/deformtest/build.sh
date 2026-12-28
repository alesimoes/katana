#!/bin/sh
# compila o teste isolado de src/body/deform_* (sem o resto do katana); mesmas opcoes de ponto flutuante do build.sh
cd "$(dirname "$0")"
exec nice -n 19 gcc -O2 -g -mavx2 -mfma -ffast-math -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -I ../../src -o deformtest main.c -lm "$@"
