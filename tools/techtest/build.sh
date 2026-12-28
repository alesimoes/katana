#!/bin/sh
# compila so src/studio/tech (segundos, em vez do katana inteiro). O leitor de JSON sai de src/app/convert.c, sem copia no git.
#   sh tools/techtest/build.sh [-fsanitize=address,undefined ...]   ->   tools/techtest/techtest <tecnica> ...  (o mesmo que katana studio-tech)
cd "$(dirname "$0")/../.." || exit 1
D=tools/techtest
sed -n '/^enum { J_NULL/,/^static const char \*jstr/p' src/app/convert.c > $D/json.inc
grep -q '^static const char \*jstr' $D/json.inc || { echo "techtest: o trecho do JSON em convert.c nao foi achado" >&2; exit 1; }
exec gcc -O2 -g -mavx2 -mfma -mf16c -ffast-math -Wall -Wno-unused-function -Wno-unused-variable -I . -I src -I vk/include $D/main.c -o $D/techtest -lm -lpthread -ldl "$@"
