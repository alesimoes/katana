#!/bin/sh
# compila so o modulo studio_finish, em segundos: sh tools/finishtest/build.sh <saida> [opcoes do gcc]
cd "$(dirname "$0")/../.." || exit 1
D=tools/finishtest; OUT=${1:?saida}; shift
sed -n '/^enum { J_NULL/,/^static const char \*jstr/p' src/app/convert.c > $D/json.inc
exec nice -n 10 gcc -O2 -g -mavx2 -mfma -mf16c -ffast-math -Wall -Wno-unused-function -Wno-unused-variable -Wno-misleading-indentation -I src -I . $D/main.c -o "$OUT" -lm -lpthread "$@"
