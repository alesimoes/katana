#!/bin/sh
# compila tools/bodytest sem o resto do katana: sh tools/bodytest/build.sh <saida> [opcoes do gcc]
cd "$(dirname "$0")/../.." || exit 1
D=tools/bodytest; OUT=${1:?saida}; shift
{ sed -n '/^enum { J_NULL/,/^static const char \*jstr/p' src/app/convert.c; echo 'static void (*g_cmd_tap)(const char *, size_t);'; sed -n '/^static int shq(/,/^}/p;/^static char \*run_capture(/,/^}/p;/^static const char \*tail_lines(/,/^}/p' src/agent/devtools.c; sed -n '/^static const uint8_t \*map_file(/,/^}/p' src/engine/model.c; sed -n '/^static void mkdir_parents(const char \*file) {$/,/^}/p' src/agent/tools.c
  sed -n '/^typedef struct .*DtZip;/p;/^static int zp_open(/,/^}/p;/^static size_t zp_entry(/,/^}/p' src/agent/doctext.c; } > $D/parts.inc
exec nice -n 19 gcc -O1 -g -mavx2 -mfma -mf16c -ffast-math -Wall -Wno-unused-function -Wno-unused-variable -Wno-misleading-indentation -I src -I . $D/main.c -o "$OUT" -lm -lpthread -ldl "$@"
