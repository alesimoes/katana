#!/bin/sh
# Gera src/app/game_files.inc: o esqueleto de jogo de navegador (data/game/web) e a skill game-new; a mesa de poker (data/game/poker) vai para
# src/games/table_files.inc. Tudo em base64, para o `katana game new` (src/app/game.c) e o `katana game poker` (src/games/table.c) gravar sem ler nada do disco. Chamado por build.sh. Uso: tools/gengame.sh [saida]
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/app/game_files.inc}
T="$OUT.$$"
trap 'rm -f "$T"' EXIT
add() {  # nome na pasta do jogo, caminho de origem
  [ -f "$2" ] || { echo "gengame: falta $2" >&2; exit 1; }
  printf '{"%s",\n' "$1"
  base64 -w 120 "$2" | sed 's/.*/"&"/'
  echo '},'
}
{
  echo "/* gerado por tools/gengame.sh (nao editar): esqueleto de jogo e skill, em base64 */"
  echo "static const GameFile GAME_FILES[] = {"
  for f in KATANA.md index.html src/logic.js src/input.js src/draw.js src/sound.js src/main.js tests.js; do add "$f" "data/game/web/$f"; done
  echo "{0,0}};"
  echo "static const char GAME_SKILL_B64[] ="
  base64 -w 120 data/game/skill/SKILL.md | sed 's/.*/"&"/'
  echo ";"
} > "$T" || exit 1
mv "$T" "$OUT"
# a mesa de poker, num arquivo so do modulo pokertable
{
  echo "/* gerado por tools/gengame.sh (nao editar): a mesa de poker, em base64 */"
  echo "static const GameFile GAME_POKER[] = {"
  (cd data/game/poker && find . -type f ! -path "./.katana/*" | sed "s#^./##" | LC_ALL=C sort) | while read -r f; do add "$f" "data/game/poker/$f"; done
  echo "{0,0}};"
} > "$T" || exit 1
mv "$T" src/games/table_files.inc
