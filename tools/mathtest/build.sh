#!/bin/sh
# compila o teste isolado de src/math (sem o resto do katana): ./mathtest selftest | ./mathtest <op> '<json>'
cd "$(dirname "$0")"
exec nice -n 19 gcc -O2 -g -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -o mathtest main.c -lm "$@"
