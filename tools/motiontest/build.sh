#!/bin/sh
# compila e roda o teste isolado de src/body/motion_*.c: sh tools/motiontest/build.sh [pasta para os .glb]
cd "$(dirname "$0")" || exit 1
nice -n 19 gcc -std=gnu11 -O2 -g -ffast-math -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -I../../src -o motiontest main.c -lm $CFLAGS || exit 1
exec nice -n 19 ./motiontest "$@"
