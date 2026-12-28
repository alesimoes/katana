#!/bin/sh
# teste isolado de src/studio/phys (sem o resto do katana e sem modelo). ./build.sh compila e roda; ./build.sh cross tambem confere que
# o resultado e o mesmo, bit a bit, sem otimizacao e com as opcoes do katana. Saida em $OUT (padrao: uma pasta temporaria no disco)
cd "$(dirname "$0")" || exit 1
OUT=${OUT:-$(pwd)/out}; mkdir -p "$OUT"; CC=${CC:-gcc}
W="-Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation"
nice -n 19 "$CC" -O2 -mavx2 -mfma -ffast-math $W -o "$OUT/studiophys" main.c -lm || exit 1
nice -n 19 "$OUT/studiophys" "$OUT" || exit 1
[ "$1" = cross ] || exit 0
nice -n 19 "$CC" -O0 $W -o "$OUT/studiophys0" main.c -lm || exit 1
A=$(nice -n 19 "$OUT/studiophys" "$OUT" hash); B=$(nice -n 19 "$OUT/studiophys0" "$OUT" hash)
if [ "$A" = "$B" ]; then echo "ok   mesmos bits em -O0 e em -O2 -mfma -ffast-math: $A"; else echo "FALHA bits diferentes: $A / $B"; exit 1; fi
