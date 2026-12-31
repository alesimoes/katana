#!/bin/bash
# Os movimentos de pessoa por texto: limites de cotovelo, joelho e ombro, corpo acima do chao, duracao, emendas e a mao no que segura.
# Nada e desenhado. Uso: tools/tooltest/studio_moves.sh [katana] ; KATANA_PERSON=pessoa.glb troca o boneco
K=$(realpath "${1:-./katana}"); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT; N=0; F=0
if [ -n "${KATANA_PERSON:-}" ]; then P=$(realpath "$KATANA_PERSON"); else P=$T/body.glb; (cd "$T" && "$K" studio part human_rig body.glb '{}') >/dev/null 2>&1; fi
bad() { F=$((F+1)); echo "FAIL $1"; }
"$K" studio life check "$P" -v > "$T/check" 2>"$T/err"; N=$((N+1)); grep -q "movements checked" "$T/check" || { bad "check: $(head -3 "$T/err")"; exit 1; }
while read -r _ name rest; do N=$((N+1)); bad "$name $rest"; done < <(grep "^FAIL" "$T/check")
for m in pistol_aim pistol_reload revolver_reload rifle_burst rifle_prone shotgun_shoot machinegun_hip die_head die_burst knockout hit_by_car_hood fall_motorcycle fall_bicycle fall_skate shot_leg fall_height slip trip explosion_back \
    ride_motorcycle mount_bicycle push_skate sit_down sleep eat surrender carry_walk limp_walk ladder_up vault swim bench_press squat deadlift pull_up shot header slide_tackle keeper_dive_left basketball_shot tennis_serve heavy_bag dance_samba; do
    N=$((N+1)); awk -v m="$m" '$1 == "ok" || $1 == "FAIL" {if ($2 == m) f = 1} END {exit !f}' "$T/check" || bad "there is no $m"; done
# maos, pes, assento e bola encostados na coisa que o movimento usa (12 mm)
for m in "ride_motorcycle motorcycle" "ride_motorcycle_left motorcycle" "mount_motorcycle motorcycle" "ride_bicycle bicycle" "ride_bicycle_fast bicycle" "ride_skate skateboard" "skate_ollie skateboard" "shot football" "juggle football" "throw_in football" \
    "volleyball_spike volleyball" "volleyball_serve volleyball" "basketball_dribble basketball" "basketball_shot basketball" "heavy_bag heavy_bag" "jump_rope jump_rope" "bench_press bench" "pull_up high_bar" "treadmill treadmill"; do set -- $m
    N=$((N+1)); awk -v m="$1" -v g="| $2:" '$2 == m && index($0, g) && !/OFF THE THING/ {f = 1} END {exit !f}' "$T/check" || bad "$1 does not touch the $2"; done
echo "studio_moves: $((N-F)) of $N, $(grep -c '^ok' "$T/check") movements inside the limits of a body"; [ $F = 0 ]
