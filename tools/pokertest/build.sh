#!/bin/sh
# compila o teste isolado de src/games (com src/math, sem o resto do katana): ./pokertest selftest | ./pokertest <op> '<json>'
cd "$(dirname "$0")"
exec nice -n 19 gcc -O2 -mavx2 -ffast-math -g -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-misleading-indentation -o pokertest main.c -lm "$@"
