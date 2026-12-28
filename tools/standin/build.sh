#!/bin/sh
# compila o gerador da quadra de mentira: sh tools/standin/build.sh && tools/standin/standin <pasta>
cd "$(dirname "$0")/../.." || exit 1
exec gcc -O2 -g -mavx2 -mfma -ffast-math -Wall -Wno-unused-function -Wno-unknown-pragmas -I . -I src tools/standin/main.c -o tools/standin/standin -lm -lpthread "$@"
