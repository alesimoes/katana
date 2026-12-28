#!/bin/sh
# Gera src/studio/game/files.inc: as mecanicas de jogo (data/studio/game e o esqueleto de data/game/web) em base64, para src/studio/game/export.c
# gravar sem ler nada do disco. Chamado por build.sh. Uso: tools/gengameplay.sh [saida]
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/studio/game/files.inc}
T="$OUT.$$"
trap 'rm -f "$T"' EXIT
{
  echo "/* gerado por tools/gengameplay.sh (nao editar): mecanicas de jogo em base64 */"
  echo "static const struct { const char *path, *b64; } GK_FILES[] = {"
  for f in $(cd data/studio/game && find . -type f | sed 's|^\./||' | LC_ALL=C sort); do
    printf '{"%s",\n' "$f"; base64 -w 120 "data/studio/game/$f" | sed 's/.*/"&"/'; echo '},'
  done
  for f in index.html src/input.js src/sound.js; do printf '{"skeleton/%s",\n' "$f"; base64 -w 120 "data/game/web/$f" | sed 's/.*/"&"/'; echo '},'; done
  echo "{0,0}};"
} > "$T" || exit 1
mv "$T" "$OUT"
