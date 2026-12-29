#!/bin/sh
# compila so a ferramenta de outras epocas: sh tools/eratest/build.sh   ->   $OUT ou tools/eratest/eratest
cd "$(dirname "$0")/../.." || exit 1
D=tools/citytest
sed -n '/^enum { J_NULL/,/^static const char \*jstr/p' src/app/convert.c > $D/json.inc
grep '^static const uint8_t \*map_file' tools/vehicletest/main.c > $D/map.inc
sed -n '/^static int shq(/,/^}/p' src/agent/devtools.c > $D/shq.inc
grep '^static int stt_in(' src/studio/tools.c > $D/in.inc
exec nice -n 19 ${CC:-gcc} -O2 -g -mavx2 -mfma -mf16c -ffast-math -Wall -Wno-misleading-indentation -Wno-unused-function -Wno-unused-variable -Wno-unknown-pragmas -I . -I src -I vk/include tools/eratest/studio.c -o ${OUT:-tools/eratest/eratest} -lm -lpthread -ldl "$@"
