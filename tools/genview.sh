#!/bin/sh
# Gera src/studio/view/page.inc: a pagina de ver modelos 3D (data/studio/view/page.html) em base64, para o estudio gravar sem
# ler nada do disco. Chamado por build.sh. Uso: tools/genview.sh [saida]
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/studio/view/page.inc}
T="$OUT.$$"
trap 'rm -f "$T"' EXIT
[ -f data/studio/view/page.html ] || { echo "genview: falta data/studio/view/page.html" >&2; exit 1; }
{
  echo "/* gerado por tools/genview.sh (nao editar): pagina de ver modelos 3D, em base64 */"
  echo "static const char VIEW_PAGE_B64[] ="
  base64 -w 120 data/studio/view/page.html | sed 's/.*/"&"/'
  echo ";"
} > "$T" || exit 1
mv "$T" "$OUT"
