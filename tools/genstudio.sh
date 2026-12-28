#!/bin/sh
# Gera src/studio/files.inc: os arquivos de data/studio (regras, jogador automatico, pagina) em base64, para o `katana studio`
# gravar sem ler nada do disco. Chamado por build.sh. Uso: tools/genstudio.sh [saida]
cd "$(dirname "$0")/.." || exit 1
OUT=${1:-src/studio/files.inc}
T="$OUT.$$"
trap 'rm -f "$T"' EXIT
b64() { [ -f "$1" ] || { echo "genstudio: falta $1" >&2; exit 1; }; base64 -w 120 "$1" | sed 's/.*/"&"/'; }
{
  echo "/* gerado por tools/genstudio.sh (nao editar) */"
  echo "static const char ST_SKILL_B64[] ="; b64 data/studio/skill/SKILL.md; echo ";"
  echo "static const StFile ST_FILES[] = {"
  for f in index.html extra.js tests.js KATANA.md runtime/rules.js runtime/load.js runtime/bot.js runtime/input.js runtime/sound.js runtime/view.js runtime/main.js; do
    printf '{"%s",\n' "$f"; b64 "data/studio/$f"; echo '},'
  done
  echo "{0,0}};"
} > "$T" || exit 1
mv "$T" "$OUT"
