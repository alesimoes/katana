#!/bin/bash
# O estudio como servidor MCP (docs/studio/mcp.md): stdio e HTTP, com um cliente de verdade em Python. Sem modelo: o objeto feito e o taco,
# que sai por codigo. Uso: tools/heavy.sh tools/tooltest/mcp_studio.sh [katana]
K=$(realpath "${1:-./katana}"); D=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT
export HOME=$T/home KATANA_MODELS=$T/none KATANA_LOG=$T/log; unset KATANA_FIVEM_RESOURCES KATANA_MCP_TOKEN KATANA_MODULES; mkdir -p "$HOME" "$T/work" "$T/outside"
python3 -I "$D/mcp_studio.py" "$K" "$T"
