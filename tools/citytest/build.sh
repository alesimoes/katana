#!/bin/sh
# compila o teste isolado da cidade real (src/body/city_*.c): python3 sample.py pasta; ./citytest pasta
cd "$(dirname "$0")"
exec nice -n 19 gcc -O2 -g -mavx2 -mfma -ffast-math -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-misleading-indentation -o citytest main.c -lm "$@"
