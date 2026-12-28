#!/bin/sh
# teste isolado do som do estudio (sem o resto do katana): sh tools/studio/audiotest/build.sh && tools/studio/audiotest/audiotest
# audiotest: confere tudo | audiotest make <arquivo.wav> '<json>' [semente] | audiotest set <pasta>: um arquivo de cada, para ouvir | audiotest check <arquivo.wav>
cd "$(dirname "$0")"
exec nice -n 19 gcc -O2 -g -ffast-math -Wall -Wextra -Wno-unused-parameter -I ../../../src -o audiotest main.c -lm "$@"
