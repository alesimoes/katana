#!/bin/sh
# Registro de modulos com modulos falsos (modreg_test.c) e o gerador da lista (tools/genmodules.sh). Nao precisa do katana compilado.
cd "$(dirname "$0")/../.." || exit 2
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/home/.katana"
${CC:-gcc} -O0 -g -Wall -fsanitize=address,undefined -I src tools/tooltest/modreg_test.c -o "$T/t" || exit 1

HOME="$T/home" KATANA_MODULES= "$T/t" || F=1
# o gerador, com uma pasta de mentira
mkdir -p "$T/g/tools" "$T/g/src/modules"; cp tools/genmodules.sh "$T/g/tools/"; M=$T/g/src/modules
mk() { printf 'static const Module MOD_%s = {\n    .name = "%s",\n%s};\n' "$1" "$1" "${2:+    .needs = \"$2\",
}" > "$M/$1.c"; }
t() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: wanted [$2], got [$3]"; F=1; fi; }
gen() { KATANA_WITHOUT="$1" sh "$T/g/tools/genmodules.sh" "$T/out" 2>"$T/err"; }
inc() { sed -n 's/#include "modules\/\(.*\)\.c"/\1/p' "$T/out" | tr '\n' ' '; }
mk alpha zeta; mk mid; mk zeta mid
gen ""; t "bases come first" "mid zeta alpha " "$(inc)"
gen "zeta"; t "left out with what needs it" "mid " "$(inc)"
gen "nosuch"; t "unknown name in KATANA_WITHOUT fails" 1 $?
mk mid alpha; gen ""; t "a circle fails" 1 $?
mk mid nothing; gen ""; t "a base that does not exist fails" 1 $?
mk mid; echo '/* x */' > "$M/broken.c"; gen ""; t "a file without MOD_<name> fails" 1 $?
[ "${F:-0}" = 0 ] && echo "OK" || { echo "FAILED"; exit 1; }
