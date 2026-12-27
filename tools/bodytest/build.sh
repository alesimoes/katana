#!/bin/sh
# compila so a anatomia de src/body, com as opcoes do katana: tools/bodytest/build.sh [saida]
cd "$(dirname "$0")/../.." || exit 1
exec ${CC:-gcc} -O2 -mavx2 -mfma -mf16c -ffast-math -g -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-misleading-indentation -I src tools/bodytest/main.c -o "${1:-tools/bodytest/bodytest}" -lm
