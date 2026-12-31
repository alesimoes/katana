#!/bin/bash
# O que a pessoa leva e o que o pedido perde (docs/studio/hold.md), so em texto: as frases, e a linha NOT DONE das partes do estudio.
# Uso: tools/heavy.sh bash tools/tooltest/studio_hold.sh [katana]      Sem modelo de linguagem; compila tools/holdtest na pasta temporaria.
K=$(realpath "${1:-./katana}"); R=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT; bad=0
ok() { if grep -qF -- "$3" <<<"$2"; then echo "ok   $1"; else echo "FAIL $1: wanted \"$3\", got: $(head -c 400 <<<"$2")"; bad=1; fi; }
no() { if grep -qF -- "$3" <<<"$2"; then echo "FAIL $1: \"$3\" should not be there: $(grep -F -- "$3" <<<"$2" | head -2)"; bad=1; else echo "ok   $1"; fi; }
gcc -O1 -w -I"$R/src" "$R/tools/holdtest/main.c" -o "$T/words" && "$T/words" || bad=1
cd "$T" || exit 1
o=$("$K" studio part gem a.glb '{"size":[0.1,0.1,0.1]}' 2>&1); no "a request with known fields" "$o" "NOT DONE"
o=$("$K" studio part house h.glb '{"size":[8,6,10],"dragon":"yes"}' 2>&1); ok "house: a field nobody reads" "$o" "has no field dragon"
o=$("$K" studio part sound_fx s.wav '{"fx":"coin","echo_of_dogs":3}' 2>&1); ok "sound: a field nobody reads" "$o" "has no field echo_of_dogs"
o=$("$K" studio part material m.glb '{"material":"leather","glitter":1}' 2>&1); ok "material: a field nobody reads" "$o" "has no field glitter"
o=$("$K" studio part shatter p.glb '{"shape":"box","pieces":5,"explosion":"big"}' 2>&1); ok "physics: a field nobody reads" "$o" "has no field explosion"
o=$("$K" studio vehicle "carro preto com teto solar e aerofolio" --plan 2>&1); ok "vehicle: words nobody knows" "$o" "not understood"
exit $bad
