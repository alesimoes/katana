#!/bin/sh
# compila o teste isolado de src/audit (sem o resto do katana). sh build.sh asan: com os sanitizadores
cd "$(dirname "$0")" || exit 1
F="-O1 -g -w"; O=audittest
[ "$1" = asan ] && { F="$F -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"; O=audittest-asan; shift; }
sed -n '/^static int ign_ends/,/^static int ign_secret_sniff/p' ../../src/coder/ignore.c | sed '$d' | grep -v '^/\*' > ign.inc
exec nice -n 19 gcc $F -I ../../src -o "$O" main.c -lm "$@"
