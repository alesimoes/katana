#!/bin/bash
# Movimento e luta de pessoas (docs/studio/motion.md) pela ferramenta que o modelo chama e pelos comandos, sem modelo de linguagem e sem rede.
# Usa o boneco do proprio katana; com KATANA_PERSON=pessoa.glb usa essa. As armas sao feitas numa pasta nova (cerca de 20 s cada uma).
# Com Godot (KATANA_GODOT), as regras da luta e as teclas do jogador num jogo montado. Uso: tools/tooltest/studio_motion.sh [katana]
K=$(realpath "${1:-./katana}"); R=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT; cd "$T" || exit 1
export HOME=$T/home KATANA_LOG=$T/log KATANA_BIN=$K; unset KATANA_MOTION_LIB; mkdir -p "$HOME"; N=0; F=0
has() { N=$((N+1)); case "$2" in *"$3"*) ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; echo "$2" | head -12 | sed 's/^/     /' ;; esac; }
not() { N=$((N+1)); case "$2" in *"$3"*) F=$((F+1)); echo "FAIL $1: has [$3]" ;; esac; }
t() { "$K" tool "$1" "$2" 2>/dev/null </dev/null; }

# lista e palavras
has "module" "$("$K" module show studio_motion)" "StudioMotion"
o=$("$K" studio life list); for w in idle walk run jump crouch roll jab cross hook uppercut front_kick side_kick roundhouse low_kick flying_kick ginga au half_moon compasso martelo sweep esquiva sword_cut bow_draw xbow_reload; do has "list $w" "$o" "$w "; done
for w in sword katana machete knife axe bat spear staff shield bow crossbow; do has "weapon $w" "$o" " $w"; done
o=$("$K" studio life list "voadora"); has "word in portuguese" "$o" "flying_kick"; not "only what was asked" "$o" "jab"
for w in espada katana faca machado lança bastão escudo arco besta flecha virote; do has "make-object $w by code" "$("$K" studio make-object "$w" --plan 2>&1)" "made: by code"; done
not "a kitchen knife is not a weapon" "$("$K" studio make-object "faca de cozinha" --plan 2>&1)" "made: by code"

# pela ferramenta, num pedido so
P=${KATANA_PERSON:-}; [ -n "$P" ] && P=$(realpath "$P") || { "$K" studio part human_rig body.glb '{}' >/dev/null 2>&1; P=$T/body.glb; }; cp "$P" hero.glb || exit 1
o=$(t StudioMotion '{"file":"hero.glb","request":"capoeirista com faca, bravo"}'); has "one request" "$o" "studio life: ok"; has "style" "$o" "style capoeira"; has "mood" "$o" "angry"; has "weapon" "$o" "knife"; has "read back" "$o" "joints within 0."; has "by code" "$o" "0 of them from the animation library"
o=$(t StudioMotion '{"file":"hero.glb","style":"boxing","moves":"andar, jab, uppercut","out":"few.glb","sheet":"few.png"}'); has "few" "$o" "3 movements"; N=$((N+1)); [ -s few.png ] || { F=$((F+1)); echo "FAIL sheet"; }
# andar sem mancar: as duas pernas iguais com meio ciclo de diferenca, o pe apoiado preso ao chao, com ou sem arma, em qualquer corpo
most() { N=$((N+1)); local v; v=$(sed -n "s/.*$3 at most \([0-9.]*\) mm.*/\1/p" <<< "$2" | head -1); awk -v v="${v:-999}" -v m="$4" 'BEGIN{exit !(v+0 <= m)}' || { F=$((F+1)); echo "FAIL $1: ${v:-nothing} mm, at most $4"; }; }
for who in "weight 1 age 28 mood calm" "weight 1.4 age 60 mood tired" "weight 0.9 age 20 mood happy"; do set -- $who
    o=$("$K" studio life hero.glb --weight $2 --age $4 --mood $6 --moves "walk,run,sprint,crouch_walk,guard_walk" -o gait.glb 2>&1); has "gaits, $who" "$o" "5 movements"
    most "limps, $who" "$o" "left and right steps differ by" 3; most "foot slides, $who" "$o" "planted feet slide" 16; most "shoulders, $who" "$o" "hands of the two sides differ by" 3; done
has "no file" "$(t StudioMotion '{}')" "StudioMotion("
has "not there" "$(t StudioMotion '{"file":"none.glb"}')" "error"
has "wrong style" "$(t StudioMotion '{"file":"hero.glb","style":"sumo"}')" "error"
has "wrong mood" "$("$K" studio life hero.glb --mood verde)" "there is no mood"
has "wrong move" "$("$K" studio life hero.glb --moves "voar de costas")" "there is no movement"
# um golpe novo, so com dados
echo '{"moves":[{"name":"elbow","words":"cotovelada","group":"punch","style":"mix","base":"guard","time":0.5,"keys":[[0.18,{"reachR":[0.02,0.1,0.62],"elbowR":80},"hit"]],"hit":{"at":[0.15,0.22],"part":"handR","damage":11,"level":"high"}}]}' > mine.json
has "a strike of the user" "$("$K" studio life hero.glb --add mine.json --moves cotovelada -o e.glb)" "1 movements"
# desligado, o resto continua
"$K" module off studio_motion >/dev/null; o=$("$K" studio life list 2>&1); not "off" "$o" "flying_kick"; "$K" module on studio_motion >/dev/null; has "on again" "$("$K" studio life list)" "flying_kick"

# no jogo
if [ -n "${KATANA_GODOT:-}" ]; then
    "$K" studio life hero.glb --weapon "espada, katana, facao, faca, machado, taco, lanca, bastao, escudo, arco, besta, pistola, revolver, rifle, escopeta, metralhadora" --style mix --weight 1 --age 30 --mood calm -o full.glb >/dev/null; "$K" studio project new g '{"title":"Prova","language":"pt"}' >/dev/null
    "$K" studio project set g place '{"name":"Praca","kind":"city"}' >/dev/null; "$K" studio project set g character '{"name":"Lia","role":"player","weapon":"espada, arco"}' >/dev/null; mkdir -p g/assets/lia; cp hero.glb g/assets/lia/lia.glb; "$K" studio project set g chapter '{"title":"Um"}' >/dev/null; "$K" studio project set g character '{"name":"Ze","at":[6,6]}' >/dev/null
    "$K" studio project set g mission '{"title":"Oi","steps":[{"do":"talk","to":"Ze"}]}' >/dev/null; o=$("$K" studio project build g --no-test 2>&1); has "build" "$o" "project build: ok"
    has "life in the game" "$("$K" studio life game full.glb g/godot hero)" "life in the game: hero"
    G() { timeout 240 "$KATANA_GODOT" --headless --fixed-fps 60 --path g/godot "$@" 2>&1; }
    G --import >/dev/null; o=$(G --script "$R/tools/movetest/fight.gd" -- hero hero hero hero hero); echo "$o" | grep "^FAIL\|^fight:"; not "rules of the fight" "$o" "FAIL"; has "the fight ran" "$o" "fight:"
    o=$(G --script "$R/tools/movetest/hands.gd"); echo "$o" | grep "^FAIL"; has "keys of the player" "$o" " 0 failed"
else echo "skip the fight in the game: set KATANA_GODOT"; fi
echo "studio_motion: $((N-F)) of $N"; [ $F = 0 ]
