#!/bin/sh
# Instala o Katana para o usuario atual, sem administrador.
#   sh install.sh [--yes] [--no-models] [--no-mcp] [--no-setup] [--models PASTA] [--work PASTA] [--force]
#   --yes        sem perguntas: baixa os modelos que cabem nesta maquina (dezenas de GB) e registra o MCP
#   --no-models  nao baixa modelos agora    --no-mcp  nao registra nos assistentes    --no-setup  so copia o programa
# Para remover: sh ~/.local/share/katana-app/uninstall.sh
set -e
here="$(cd "$(dirname "$0")" && pwd)"
yes=0; models=1; mcp=1; setup=1; force=0; mdir=""; work=""
while [ $# -gt 0 ]; do case "$1" in
    --yes|-y) yes=1;; --no-models) models=0;; --no-mcp) mcp=0;; --no-setup) setup=0;; --force) force=1;;
    --models) mdir="$2"; shift;; --work) work="$2"; shift;;
    *) sed -n '2,6p' "$0" | cut -c3-; exit 2;;
esac; shift; done
[ "$(uname -s)-$(uname -m)" = Linux-x86_64 ] || { echo "Este pacote e para Linux x86_64."; exit 1; }
grep -qw avx2 /proc/cpuinfo || { echo "O katana precisa de um processador com AVX2."; exit 1; }
"$here/app/usr/bin/katana" version > /dev/null || { echo "O programa nao roda neste sistema (precisa de glibc 2.35 ou mais nova)."; exit 1; }

data="${XDG_DATA_HOME:-$HOME/.local/share}"; app="$data/katana-app"; bin="$HOME/.local/bin"
mkdir -p "$data/applications" "$data/icons/hicolor/256x256/apps" "$bin"
rm -rf "$app.new"; cp -R "$here/app" "$app.new"; cp "$here/uninstall.sh" "$app.new/"
rm -rf "$app.old"; [ ! -e "$app" ] || mv "$app" "$app.old"; mv "$app.new" "$app"; rm -rf "$app.old"
# comandos no PATH: o que ja existe e nao e desta instalacao fica como esta
for c in katana katana-desktop; do
    l="$bin/$c"
    if [ -e "$l" ] || [ -L "$l" ]; then case "$(readlink "$l" || true)" in "$app"/*) ;; *) [ $force = 1 ] || { echo "aviso: $l ja existe e ficou como esta (--force troca)"; continue; };; esac; fi
    ln -sfn "$app/usr/bin/$c" "$l"
done
d="$data/applications/katana-desktop.desktop"
if [ ! -e "$d" ] || grep -qF "$app/" "$d" || [ $force = 1 ]; then
    cp "$app/usr/share/icons/hicolor/256x256/apps/katana.png" "$data/icons/hicolor/256x256/apps/katana-desktop.png"
    cat > "$d" <<EOF
[Desktop Entry]
Type=Application
Name=Katana
Comment=Agente de IA e estudio 3D que rodam no seu computador
Exec="$app/usr/bin/katana-desktop"
Icon=katana-desktop
Terminal=false
Categories=Utility;
StartupWMClass=katana-desktop
EOF
    update-desktop-database "$data/applications" 2>/dev/null || true
else echo "aviso: $d ja existe e ficou como esta (--force troca)"; fi
echo "Katana instalado em $app"
case ":$PATH:" in *":$bin:"*) ;; *) echo "Para usar o comando katana no terminal, ponha $bin no PATH.";; esac
[ $setup = 1 ] || exit 0

set -- setup; [ -z "$mdir" ] || set -- "$@" "$mdir"
set -- "$@" --studio; [ -z "$work" ] || set -- "$@" --work "$work"
[ $yes = 0 ] || set -- "$@" --yes
[ $models = 1 ] || set -- "$@" --no-models
if [ $mcp = 1 ] && [ $yes = 0 ] && [ -t 0 ]; then
    printf 'Registrar o estudio (servidor MCP local) nos assistentes instalados: Claude, Codex, Grok, Gemini? [S/n] '; read -r r; case "$r" in n*|N*) mcp=0;; esac
fi
[ $mcp = 0 ] || set -- "$@" --mcp
# o codigo do setup diz se algo faltou; o programa ja esta instalado de qualquer forma
"$app/usr/bin/katana" "$@" || { echo "A preparacao nao terminou. Para continuar: $app/usr/bin/katana setup --studio"; exit 3; }
