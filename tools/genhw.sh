#!/bin/sh
# Gera src/hw/hwdata.inc: as notas por arquitetura (src/hw/catalog/*.md) e os kernels de exemplo (src/hw/kernels/*)
# como texto dentro do binario, para a ferramenta Hardware (src/tools/hardware.c) responder sem ler nada do disco.
# Chamado por build.sh. Uso: tools/genhw.sh [saida]
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/hw/hwdata.inc}
T=$(mktemp "${OUT}.XXXXXX") || exit 1
trap 'rm -f "$T"' EXIT
esc() { sed 's/\\/\\\\/g; s/"/\\"/g; s/??/?\\?/g'; }
body() { esc < "$1" | sed 's/^/"/; s/$/\\n"/'; }
{
  echo "/* gerado por tools/genhw.sh (nao editar): notas de arquitetura e kernels de exemplo da ferramenta Hardware */"
  echo "static const HwdDoc HWD_DOCS[] = {"
  for f in src/hw/catalog/*.md; do
    n=$(basename "$f" .md)
    printf '{0, "%s", "%s.md", "%s",\n' "$n" "$n" "$(head -1 "$f" | sed 's/^# [^:]*: *//' | esc)"
    body "$f"; echo "},"
  done
  for f in src/hw/kernels/*; do
    b=$(basename "$f"); n=${b%.*}
    printf '{1, "%s", "%s", "%s",\n' "$n" "$b" "$(grep -m1 '^/\* ' "$f" | sed 's/^\/\* //' | esc)"
    body "$f"; echo "},"
  done
  echo "};"
} > "$T" || exit 1
mv "$T" "$OUT"; trap - EXIT
