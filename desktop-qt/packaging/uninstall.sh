#!/bin/sh
# Remove o Katana instalado por install.sh. Modelos, conversas (~/.katana) e a pasta do estudio ficam.
data="${XDG_DATA_HOME:-$HOME/.local/share}"; app="$data/katana-app"; bin="$HOME/.local/bin"
[ -x "$app/usr/bin/katana" ] || { echo "Katana nao esta instalado em $app"; exit 1; }
"$app/usr/bin/katana" setup --remove-mcp
for c in katana katana-desktop; do case "$(readlink "$bin/$c")" in "$app"/*) rm -f "$bin/$c";; esac; done
d="$data/applications/katana-desktop.desktop"
if grep -qsF "$app/" "$d"; then rm -f "$d" "$data/icons/hicolor/256x256/apps/katana-desktop.png"; fi
rm -rf "$app"
echo "Katana removido. Ficaram: $HOME/.katana (modelos e conversas) e a pasta do estudio."
