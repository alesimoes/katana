#!/bin/sh
# compila o teste isolado de src/studio/view (sem o resto do katana). O leitor de JSON sai de src/app/convert.c, sem copia no git.
#   sh tools/viewtest/build.sh [-fsanitize=address,undefined ...]
#   viewtest <pedido JSON> <saida.png|.html>     |     viewtest fuzz <arquivo.glb> <quantos>
cd "$(dirname "$0")/../.." || exit 1
D=tools/viewtest
sed -n '/^enum { J_NULL/,/^static const char \*jstr/p' src/app/convert.c > $D/json.inc
grep -q '^static const char \*jstr' $D/json.inc || { echo "viewtest: convert.c mudou, o trecho do JSON nao foi achado" >&2; exit 1; }
sh tools/genview.sh || exit 1
exec nice -n 19 gcc -O2 -g -mavx2 -mfma -mf16c -ffast-math -Wall -Wno-unused-function -Wno-unused-variable -I . -I src -I vk/include $D/main.c -o $D/viewtest -lm -lpthread -ldl "$@"
