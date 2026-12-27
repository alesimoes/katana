#!/bin/sh
# Compila e roda os testes do catalogo avancado (data/coder/algo/advanced.txt): C com avisos, ASan e UBSan (TSan nas
# estruturas sem trava) e Python. Rust so com rustc na maquina: sem ele, os .rs ficam marcados como nao compilados.
# Uso: sh tools/tooltest/algo_adv.sh [--c|--py] [id ...]
cd "$(dirname "$0")/../.." || exit 1
ulimit -c 0 2>/dev/null
D=data/coder/algo; CC=${CC:-gcc}; ONLY=
case "$1" in --c|--py) ONLY=${1#--}; shift;; esac
T=$(mktemp -d "$PWD/.algo_adv.XXXXXX") || exit 1
trap 'rm -rf "${T:?}"' EXIT
[ $# -gt 0 ] || set -- $(awk '/^algo /{i=$2} /^status: tested/{print i}' $D/advanced.txt) # as fichas (status: card) nao tem codigo
[ $# -gt 0 ] || { echo "algo_adv: nenhuma entrada em $D/advanced.txt"; exit 1; }
ok=0; bad=0; norust=0
fail() { bad=$((bad + 1)); echo "FALHOU $*"; }
run() { # rotulo, comando...
  L=$1; shift
  if nice -n 19 timeout 120 "$@" > "$T/log" 2>&1; then ok=$((ok + 1)); else R=$?; [ $R = 124 ] && L="$L (passou de 120 s)"; fail "$L"; head -20 "$T/log"; return 1; fi
}
for i in "$@"; do
  if [ "$ONLY" != py ]; then
    SAN=address,undefined
    grep -q stdatomic "$D/c/$i.c" && SAN=thread
    run "c/$i (compilar)" "$CC" -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=$SAN -fno-sanitize-recover=all "$D/c/$i.c" -o "$T/bin" -lm -lpthread \
      && run "c/$i" "$T/bin"
  fi
  [ "$ONLY" != c ] && run "py/$i" python3 -B "$D/py/$i.py"
  [ -n "$ONLY" ] && continue
  for x in c/$i.c py/$i.py rs/$i.rs; do [ "$(grep -c -e '--- tests ---' "$D/$x")" = 1 ] || fail "$x: falta o arquivo ou a marca de testes"; done
  if command -v rustc >/dev/null 2>&1; then
    run "rs/$i (compilar)" rustc --edition 2021 --test "$D/rs/$i.rs" -o "$T/bin-rs" && run "rs/$i" "$T/bin-rs"
  else
    norust=$((norust + 1))
    head -1 "$D/rs/$i.rs" | grep -q 'NOT COMPILED' || fail "rs/$i.rs: sem o aviso de nao compilado"
  fi
done
echo "algo_adv: $ok ok, $bad falhas, $norust Rust nao compilados (sem rustc)"
[ "$bad" = 0 ]
