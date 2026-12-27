#!/bin/sh
# compila o teste isolado de src/forensic (sem o resto do katana). sh build.sh asan: com os sanitizadores
cd "$(dirname "$0")"
F="-O2 -g -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-misleading-indentation -Wno-missing-field-initializers"; O=forensictest
[ "$1" = asan ] && { F="$F -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"; O=forensictest-asan; shift; }
sed -n '/^\/\* ---- sha256 (so libc)/,/^#ifndef _WIN32/p' ../../src/agent/devtools.c | sed '$d' > sha2.inc
exec nice -n 19 gcc $F -I ../../src -o "$O" main.c -lm "$@"
