#!/bin/sh
# Studio sem modelo: a ferramenta, o fluxo game, a skill e, se houver navegador, a pagina de um jogo de verdade.
# O motor do estudio tem o teste dele: tools/studiotest/run.sh. Uso: sh tools/tooltest/studio.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
cd "$T" || exit 1
export HOME="$T/home"; mkdir -p "$HOME"
N=0; F=0
has() { N=$((N+1)); case $2 in *"$3"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; esac; }
t() { "$K" tool Studio "$1" 2>/dev/null </dev/null; }

has "catalog" "$(t '{"op":"catalog"}')" "platformer"
has "op unknown" "$(t '{"op":"build"}')" "error: op must be make, status, catalog or draw"
has "folder missing" "$(t '{"op":"make"}')" "error: folder is missing"
o=$(t "{\"op\":\"make\",\"folder\":\"it's here\",\"game\":{\"title\":\"Ember \\\"Vault\\\"\",\"kind\":\"arena\",\"levels\":1,\"things\":{\"ember\":{\"role\":\"collect\",\"count\":3}}}}")
has "game as object" "$o" "level 1: can be won"; has "title in the page" "$(grep '<title>' "it's here/index.html")" 'Ember "Vault"'
if command -v google-chrome >/dev/null || command -v chromium >/dev/null; then has "page passes" "$o" "studio make: ok"; has "picture" "$(ls "it's here/.katana/game")" "shot.png"; fi
has "game as text" "$(t '{"op":"make","folder":"b","game":"{\"kind\":\"cave\"}"}')" "next: set kind to one of: maze, rooms, arena, platformer"
has "status after a stop" "$(t '{"op":"status","folder":"b"}')" "next: set kind"
has "game kept" "$(ls "it's here/.katana")" "game"
if command -v google-chrome >/dev/null || command -v chromium >/dev/null; then echo 'window.addEventListener("load", function () { lost(); });' > "b/extra.js"; o=$(t '{"op":"make","folder":"b","game":{"kind":"arena","levels":1}}'); has "error in the page or in the rules" "$o" "studio make: FAILED"; fi
has "module off: the tool refuses" "$(KATANA_MODULES=-studio t '{"op":"catalog"}')" "turned off the module studio"
has "module off: the parts go with it" "$(KATANA_MODULES=-studio "$K" module list | grep '^ *studio_import')" " off "
has "generated shapes are said to be placeholders" "$o" "placeholders:"
cat > sim.txt <<'S'
U	make me a small 3D maze game
C	Skill	{"skill":"studio","args":"folder=vault"}	Loaded skill: studio (base directory: built-in)\nsteps:
C	Studio	{"op":"catalog"}	kind: maze
C	Studio	{"op":"make","folder":"vault"}	Vault: maze\nerror: things.d is a door\nnext: add a key\nstudio make: FAILED
C	Studio	{"op":"make","folder":"vault"}	Vault: maze\nnext: send it\nstudio make: ok
C	SendUserFile	{"files":["vault/.katana/game/shot.png"]}	sent
S
o=$("$K" flow sim sim.txt 2>&1 | grep 'state:' | sed 's/ *state: //' | tr '\n' ' '); has "flow" "$o" "design design fix mechanic deliver"
has "skill" "$("$K" tool Skill '{"skill":"studio","args":"folder=vault"}' 2>&1)" 'Studio(op="make", folder="vault"'
echo "studio tool: $N checks, $F failures"
[ "$F" -eq 0 ]
