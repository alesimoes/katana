#!/bin/sh
# Versao do katana-desktop dedicada ao Gemma 4 E2B (modelo pequeno, denso, ~2.8GB).
# Perfil proprio (KATANA_DESKTOP_HOME separado) para lembrar o modelo pequeno
# sem interferir no perfil padrao (que lembra o Qwen3.6).
# Na primeira vez, escolha "gemma4e2b" no seletor de modelo; da em diante abre
# direto nele.
cd "$(dirname "$0")" || exit 1
export KATANA_DESKTOP_HOME="$HOME/.katana/desktop-pequeno"
exec ./katana-desktop "$@"
