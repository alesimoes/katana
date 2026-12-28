#!/bin/sh
# compila o teste isolado dos materiais do estudio: tools/mattest/mattest selftest [pasta]
cd "$(dirname "$0")"
exec nice -n 19 gcc -O2 -g -mavx2 -mfma -ffast-math -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-unknown-pragmas -I ../../src -o mattest main.c -lm -lpthread "$@"
