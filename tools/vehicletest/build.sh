#!/bin/sh
# compila so o gerador de veiculos (segundos, em vez do katana inteiro): sh tools/vehicletest/build.sh   ->   $OUT ou tools/vehicletest/vehicletest
cd "$(dirname "$0")/../.." || exit 1
D=tools/vehicletest
sed -n '/^enum { J_NULL/,/^static const char \*jstr/p' src/app/convert.c > $D/json.inc
grep -q '^static const char \*jstr' $D/json.inc || { echo "vehicletest: o trecho do JSON em convert.c nao foi achado" >&2; exit 1; }
exec ${CC:-gcc} -O2 -g -mavx2 -mfma -mf16c -ffast-math -Wall -Wno-misleading-indentation -Wno-unused-function -Wno-unused-variable -I . -I src -I vk/include $D/main.c -o ${OUT:-$D/vehicletest} -lm -lpthread -ldl "$@"
