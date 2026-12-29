#!/bin/sh
# Confere as pecas do gerador de objetos 3D contra a referencia em numpy, em modelos minusculos de pesos aleatorios (docs/trellis.md).
# uso: tools/trellis/selftest.sh [pasta de trabalho]   (padrao: ${TMPDIR:-/tmp}/katana-trellis-test; e apagada e refeita)
cd "$(dirname "$0")/../.." || exit 1
D=${1:-${TMPDIR:-/tmp}/katana-trellis-test}
rm -rf "$D" && mkdir -p "$D" || exit 1
python3 tools/trellis/tiny_ref.py "$D" || exit 1
for m in ss_flow slat_flow dino ss_dec shape_dec tex_dec; do ./katana trellis convert "$D/src/$m.safetensors" "$D/$m.gguf" || exit 1; done
exec ./katana trellis selftest "$D"
