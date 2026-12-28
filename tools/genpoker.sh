#!/bin/sh
# Gera data/game/poker/src/mathwasm.js: a matematica de src/games/poker_core.c em WebAssembly, em base64, para a mesa de poker do
# navegador (docs/games.md). O arquivo gerado fica no git: so precisa de clang e wasm-ld quem muda a matematica.
# Uso: tools/genpoker.sh [saida]; CLANG troca o compilador, POKER_CFLAGS acrescenta opcoes.
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-data/game/poker/src/mathwasm.js}
T=$(mktemp) || exit 1
trap 'rm -f "$T" "$OUT.$$"' EXIT
"${CLANG:-clang}" --target=wasm32 -std=gnu11 -O2 ${POKER_CFLAGS} -nostdlib -ffreestanding -fno-builtin-memset -fno-builtin-memcpy -Wall -Wno-unused-function \
  -Wl,--no-entry -Wl,--strip-all -o "$T" src/games/pokerwasm.c || exit 1
{
  echo "// gerado por tools/genpoker.sh (nao editar): src/games/poker_core.c em WebAssembly"
  echo 'var Poker = typeof Poker === "undefined" ? {} : Poker;'
  echo 'Poker.WASM = ['
  base64 -w 120 "$T" | sed 's/.*/"&",/'
  echo '].join("");'
} > "$OUT.$$" && mv "$OUT.$$" "$OUT"
