#!/bin/sh
# recipiente .kpak e play.h, sozinhos, com os verificadores do gcc: sh tools/playtest/run.sh
R=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT
gcc -O1 -g -ffast-math -fsanitize=address,undefined -Wall -Wextra -I "$R/src" "$R/tools/playtest/main.c" -o "$T/t" -lm && "$T/t" "$T"
