#!/bin/sh
# compila tools/gentest sem o resto do katana: sh tools/gentest/build.sh <saida> [opcoes do gcc]
cd "$(dirname "$0")/../.." || exit 1
D=tools/gentest; OUT=${1:?saida}; shift
sed -n '/^enum { J_NULL/,/^static const char \*jstr/p' src/app/convert.c > $D/json.inc
{ echo 'static void (*g_cmd_tap)(const char *, size_t);'; sed -n '/^static int shq(/,/^}/p;/^static char \*run_capture(/,/^}/p;/^static const char \*tail_lines(/,/^}/p' src/agent/devtools.c
  sed -n '/^static const uint8_t \*map_file(/,/^}/p' src/engine/model.c; sed -n '/^static void mkdir_parents(const char \*file) {$/,/^}/p' src/agent/tools.c; sed -n '/^static .*agent_home(.*{$/,/^}/p' src/agent/tools.c; sed -n '/^static int ex_rmtree(const char \*p) {/,/^}/p' src/agent/extend.c; } > $D/agent.inc
sed -n '/^typedef struct .*DtZip;/p;/^static int zp_open(/,/^}/p;/^static size_t zp_entry(/,/^}/p' src/agent/doctext.c > $D/zip.inc
sh tools/genview.sh && sh tools/genstudio.sh || exit 1
exec nice -n 19 gcc -O2 -g -mavx2 -mfma -mf16c -ffast-math -Wall -Wno-unused-function -Wno-unused-variable -Wno-misleading-indentation -I src -I . -I vk/include $D/main.c -o "$OUT" -lm -lpthread -ldl "$@"
