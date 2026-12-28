#!/bin/sh
# compila o teste isolado dos ambientes (src/body/world_*.c): ./worldtest | ./worldtest city saida.glb 7
cd "$(dirname "$0")"
exec nice -n 19 gcc -O2 -g -mavx2 -mfma -ffast-math -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -o worldtest main.c -lm "$@"
