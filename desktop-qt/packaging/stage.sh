#!/bin/sh
# O que vai junto do motor em qualquer pacote. Uso: stage.sh PASTA-DO-PROGRAMA PASTA-DAS-LICENCAS VERSAO-DO-QT
# O motor procura estas pastas ao lado do executavel; todo o resto (shaders, paginas, estudio, guia) vai embutido nele.
set -e
root="$(cd "$(dirname "$0")/../.." && pwd)"; bin="$1"; lic="$2"
mkdir -p "$bin/data/coder" "$bin/data/defense" "$lic"
for d in coder/kb coder/algo coder/auth coder/lang defense/net; do rm -rf "$bin/data/$d"; cp -R "$root/data/$d" "$bin/data/$d"; done
rm -rf "$bin/plugins"; cp -R "$root/plugins" "$bin/plugins"      # motores de jogo e programas de fora: so as pontes, em Python e sh
rm -rf "$bin"/plugins/*/test
cp "$root/LICENSE" "$root/tools/release/licenses/"*.txt "$root/desktop-qt/fonts/"OFL-*.txt "$lic/"
printf 'Qt %s\n' "${3:-6.8}" > "$lic/QT-VERSION.txt"
