#!/bin/bash
# O guia das ferramentas do estudio (data/guide, docs/studio/guide.md) contra o binario: toda ferramenta registrada tem pagina, nada do guia cita
# ferramenta, parametro ou valor que nao existe, modulo desligado some, e as chamadas marcadas com >> rodam de verdade. Sem modelo.
# Uso: tools/heavy.sh tools/tooltest/studio_guide.sh [katana] [--static]      (--static: sem rodar os exemplos)
K=$(realpath "${1:-./katana}"); D=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT
export HOME=$T/home KATANA_MODELS=$T/none KATANA_LOG=$T/log; unset KATANA_FIVEM_RESOURCES KATANA_MODULES; mkdir -p "$HOME" "$T/work"
python3 -I "$D/studio_guide.py" "$K" "$T" "$D/../../data/guide" "${2:-}"
