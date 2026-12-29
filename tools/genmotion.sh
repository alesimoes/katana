#!/bin/sh
# Gera src/studio/motion/files.inc: os movimentos, as armas e o combate do jogo em Godot (data/motion) em base64, para o binario nao ler
# nada do disco (docs/studio/motion.md). Chamado por build.sh. Uso: tools/genmotion.sh [saida]
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/studio/motion/files.inc}
T="$OUT.$$"
trap 'rm -f "$T"' EXIT
{
  echo "/* gerado por tools/genmotion.sh (nao editar): data/motion em base64 */"
  echo "static const StFile MV_FILES[] = {"
  for f in $(cd data/motion && find . -type f | sed 's|^\./||' | LC_ALL=C sort); do
    printf '{"%s",\n' "$f"; base64 -w 120 "data/motion/$f" | sed 's/.*/"&"/'; echo '},'
  done
  echo "{0,0}};"
} > "$T" || exit 1
mv "$T" "$OUT"
