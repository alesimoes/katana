#!/bin/sh
# Teste isolado da geometria do estudio, sem o resto do katana: sh tools/geotest/build.sh && ./geotest [pasta para os GLB]
cd "$(dirname "$0")/../.."
exec ${CC:-gcc} -O2 -mavx2 -mfma -ffast-math -Wall -I src $CFLAGS tools/geotest/main.c -o ${OUT:-geotest} -lm
