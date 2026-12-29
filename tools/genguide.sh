#!/bin/sh
# Gera src/studio/guide/files.inc: o guia das ferramentas do estudio (data/guide) em base64, para src/studio/guide/guide.c (docs/studio/guide.md).
# Chamado por build.sh. Uso: tools/genguide.sh [saida]
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/studio/guide/files.inc}
T="$OUT.$$"
trap 'rm -f "$T"' EXIT
{
  echo "/* gerado por tools/genguide.sh (nao editar): data/guide em base64 */"
  echo "static const StFile GD_FILES[] = {"
  for f in $(cd data/guide && find . -name '*.md' | sed 's|^\./||' | LC_ALL=C sort); do
    printf '{"%s",\n' "$f"; base64 -w 120 "data/guide/$f" | sed 's/.*/"&"/'; echo '},'
  done
  echo "{0,0}};"
} > "$T" || exit 1
mv "$T" "$OUT"
