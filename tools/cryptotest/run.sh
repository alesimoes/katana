#!/bin/sh
# monta src/compute numa biblioteca a parte e roda vectors.py contra ela (sem modelo; alguns minutos)
# uso: sh tools/cryptotest/run.sh PASTA_DE_TRABALHO     (SAN="-fsanitize=undefined" para conferir comportamento indefinido)
W=${1:?pasta de trabalho}; mkdir -p "$W/x/compute"; W=$(cd "$W" && pwd); cd "$(dirname "$0")/../.." || exit 1
sh tools/cryptotest/fetch.sh "$W/vectors"
{ echo '#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>
#include <immintrin.h>
#include <sys/types.h>
static void die(const char*m){puts(m);exit(1);}
static void *xalloc(size_t n,size_t s){void*p=calloc(n,s);if(!p)die("m");return p;}'
sed -n '/^\/\* ---- sha256 (so libc)/,/^#ifndef _WIN32/p' src/agent/devtools.c | sed '$d'
sed -n '/^\/\* ---- inflate/,/^\/\* descomprime um fluxo zlib/p' src/vision/png.c | sed '$d'
echo '#pragma GCC visibility push(default)'
for f in cybase codec deflate hash kdf aead cymp ecc ed25519 rsa keyfile modes h2c classic ecstudy failures cytest; do echo "#include \"compute/$f.c\""; done; } > $W/lib.c
sed 's/^static \(int\|void\|size_t\|const char \*\|const CyCurve \*\|uint32_t\|uint16_t\) *\(cy_\)/\1 \2/' -i $W/lib.c
for f in src/compute/*; do sed -E 's/^static (int|void|size_t|const char \*|const CyCurve \*|uint32_t|uint16_t) ?(cy_)/\1 \2/' $f > $W/x/compute/$(basename $f); done
nice -n 19 gcc -shared -fPIC -O2 -mavx2 -ffast-math -Wall -Wno-unused-function -I"$W/x" ${SAN} $W/lib.c -o "$W/libcy.so" || exit 1
nice -n 19 python3 tools/cryptotest/vectors.py "$W"
