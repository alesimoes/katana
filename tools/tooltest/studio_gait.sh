#!/bin/bash
# O andar em numeros, so texto, em segundos: ninguem manca, patina nem quebra o ombro, com ou sem arma. Nada e desenhado e nenhuma arma e feita.
# Uso: tools/tooltest/studio_gait.sh pessoa.glb [outra.glb ...]
[ $# -ge 1 ] || { echo "usage: tools/tooltest/studio_gait.sh person.glb" >&2; exit 2; }
R=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT; bad=0
NICE=0 sh "$R/tools/movetest/build.sh" "$T/movetest" || exit 1
for p in "$@"; do echo "$p"; "$T/movetest" gait "$p" | grep -E "legs differ|^FAIL|^gait:"; [ "${PIPESTATUS[0]}" = 0 ] || bad=1; done; exit $bad
