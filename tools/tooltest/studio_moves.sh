#!/bin/bash
# Os movimentos de pessoa por texto: limites de cotovelo, joelho e ombro, corpo acima do chao, duracao, emendas e a mao no que segura.
# Nada e desenhado. Uso: tools/tooltest/studio_moves.sh [katana] ; KATANA_PERSON=pessoa.glb troca o boneco
K=$(realpath "${1:-./katana}"); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT; N=0; F=0
if [ -n "${KATANA_PERSON:-}" ]; then P=$(realpath "$KATANA_PERSON"); else P=$T/body.glb; (cd "$T" && "$K" studio part human_rig body.glb '{}') >/dev/null 2>&1; fi
bad() { F=$((F+1)); echo "FAIL $1"; }
# passam do limite por pouco e estao em docs/studio/motion.md (Limits); quem sair do limite fora desta lista e defeito novo
KNOWN=" blade2_heavy pole_thrust pole_smash "
# so no boneco cinza, de cabeca maior e bracos curtos: o rolamento encosta 6 cm da cabeca no chao, dois bracos passam da velocidade por 4%
[ -n "${KATANA_PERSON:-}" ] || KNOWN="$KNOWN roll roll_left roll_right fall_roll heavy_swing die_burst "
"$K" studio life check "$P" -v > "$T/check" 2>"$T/err"; N=$((N+1)); grep -q "movements checked" "$T/check" || { bad "check: $(head -3 "$T/err")"; exit 1; }
while read -r _ name rest; do N=$((N+1)); case "$KNOWN" in *" $name "*) ;; *) bad "$name $rest" ;; esac; done < <(grep "^FAIL" "$T/check")
for m in pistol_aim pistol_reload revolver_reload rifle_burst rifle_prone shotgun_shoot machinegun_hip die_head die_burst knockout hit_by_car_hood fall_motorcycle fall_bicycle fall_skate shot_leg fall_height slip trip explosion_back \
    ride_motorcycle mount_bicycle push_skate sit_down sleep eat surrender carry_walk limp_walk ladder_up vault swim bench_press squat deadlift pull_up shot header slide_tackle keeper_dive_left basketball_shot tennis_serve heavy_bag dance_samba; do
    N=$((N+1)); awk -v m="$m" '$1 == "ok" || $1 == "FAIL" {if ($2 == m) f = 1} END {exit !f}' "$T/check" || bad "there is no $m"; done
echo "studio_moves: $((N-F)) of $N, $(grep -c '^ok' "$T/check") movements inside the limits of a body"; [ $F = 0 ]
