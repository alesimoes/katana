#!/bin/sh
# Gera src/studio/director/files.inc: o jogo em Godot, o cliente de FiveM e a skill do projeto de jogo (data/director) em base64, para
# src/studio/director/build.c gravar sem ler nada do disco. Chamado por build.sh. Uso: tools/gendirector.sh [saida]
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/studio/director/files.inc}
T="$OUT.$$"
trap 'rm -f "$T"' EXIT
{
  echo "/* gerado por tools/gendirector.sh (nao editar): data/director em base64 */"
  echo "static const StFile DR_FILES[] = {"
  for f in $(cd data/director && find . -type f | sed 's|^\./||' | LC_ALL=C sort); do
    printf '{"%s",\n' "$f"; base64 -w 120 "data/director/$f" | sed 's/.*/"&"/'; echo '},'
  done
  printf '{"rules.json",\n'; base64 -w 120 data/motion/rules.json | sed 's/.*/"&"/'; echo '},'      # as regras de movimento e luta, as mesmas em todo motor
  for f in sway far; do printf '{"godot/scripts/%s.gd",\n' $f; base64 -w 120 data/motion/godot/$f.gd | sed 's/.*/"&"/'; echo '},'; done      # o pano que balanca e as copias de longe, tambem para quem nao tem os movimentos
  echo "{0,0}};"
} > "$T" || exit 1
mv "$T" "$OUT"
