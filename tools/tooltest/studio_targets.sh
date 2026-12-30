#!/bin/bash
# Um projeto de jogo para os tres motores (docs/studio/targets.md): os mesmos dados, as mesmas provas de luta e a mesma historia no navegador (node e,
# havendo, um navegador sem tela), em Unreal (as regras em C++, sem o motor) e em Godot (KATANA_GODOT). Sem modelo de linguagem e sem rede.
# Por padrao: boneco de caixas pronto, sem armas, tudo conferido por texto. VISUAL=1: boneco do katana, armas, a historia no navegador sem tela
# e no Godot (minutos). Uso: tools/tooltest/studio_targets.sh [katana]     KATANA_KEEP=pasta guarda o projeto montado
K=$(realpath "${1:-./katana}"); R=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d) || exit 1; S=; trap '[ -n "$S" ] && kill "$S" 2>/dev/null; rm -rf "${T:?}"' EXIT; cd "$T" || exit 1
export HOME=$T/home KATANA_LOG=$T/log KATANA_BIN=$K; mkdir -p "$HOME"; N=0; F=0
has() { N=$((N+1)); case "$2" in *"$3"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; echo "$2" | tail -15 | sed 's/^/     /' ;; esac; }
not() { N=$((N+1)); case "$2" in *"$3"*) F=$((F+1)); echo "FAIL $1: has [$3] in:"; echo "$2" | grep -F -- "$3" | head -8 | sed 's/^/     /' ;; *) echo "ok   $1" ;; esac; }
p() { "$K" studio project "$@" 2>&1; }

# um jogo pequeno: conversa, carro, luta, coisas para pegar e uma escolha
p new g '{"title":"Tres Motores","language":"pt","target":"web"}' >/dev/null; p set g place '{"name":"Campo","kind":"city"}' >/dev/null
V=${VISUAL:-}; A1=; A2=; BOW=      # BOW: quem atira com o arco e com a besta nas provas da luta
if [ "$V" = 1 ]; then A1="espada, arco"; A2=besta; BOW="lia ze"; "$K" studio part human_rig body.glb '{}' >/dev/null 2>&1; else cp "$R/tools/tooltest/fixtures/man.glb" body.glb; fi
[ -s body.glb ] || { echo "FAIL no body to test with"; exit 1; }
p set g character '{"name":"Lia","role":"player","weapon":"'"$A1"'","health":200}' >/dev/null; p set g character '{"name":"Ze","at":[6,6],"weapon":"'"$A2"'"}' >/dev/null; p set g character '{"name":"Rufino","role":"enemy","style":"boxing","at":[-20,-20],"health":40}' >/dev/null
for i in lia ze rufino; do mkdir -p g/assets/$i; cp body.glb g/assets/$i/$i.glb; done
p set g character '{"name":"Sombra","role":"enemy","at":[25,-25],"health":40}' >/dev/null      # sem modelo: a forma lisa tambem luta e apanha
p set g vehicle '{"name":"Jipe","at":[12,0]}' >/dev/null; p set g item '{"name":"Mapa"}' >/dev/null
p set g mission '{"title":"O mapa","giver":"Ze","steps":[{"do":"get","item":"Mapa","at":[-8,10]},{"do":"deliver","item":"Mapa","to":"Ze"},{"do":"drive","vehicle":"Jipe","to":[45,-40]}]}' >/dev/null
p set g mission '{"title":"A briga","steps":[{"do":"defeat","who":"Rufino"},{"do":"defeat","who":"Sombra"},{"do":"choose","ask":"E agora?","options":[{"text":"Poupar","flag":"poupou"},{"text":"Prender","flag":"prendeu"}]}]}' >/dev/null
p set g mission '{"title":"Paz","if":"poupou","steps":[{"do":"talk","to":"Ze"}]}' >/dev/null; p set g mission '{"title":"Lei","if":"prendeu","after":"A briga","steps":[{"do":"go","to":[20,20]}]}' >/dev/null
has "check" "$(p check g)" "project check: ok"
o=$(p build g '{"target":"all"}' --no-test); has "one request, three engines" "$o" "project build: ok"; for t in godot web unreal; do has "$t is written" "$o" "wrote g/$t"; done; has "people who move" "$o" "3 people who move and fight"
has "same data in all" "$(for f in game.json rules.json campo.ground motion/lia.json motion/ze.json motion/rufino.json; do for d in godot web unreal/Content/Katana; do cmp g/game/data/$f g/$d/data/$f || echo different; done; done; echo end)" "end"
not "none is different" "$(for f in game.json rules.json campo.ground motion/lia.json; do for d in godot web unreal/Content/Katana; do cmp -s g/game/data/$f g/$d/data/$f || echo "different $d $f"; done; done)" "different"

# as provas da luta, nas tres linguagens; o arco e do jogador, a besta do Ze
if command -v node >/dev/null; then o=$(node "$R/tools/movetest/fight.mjs" g/web lia rufino $BOW 2>&1); not "fight in the browser rules" "$o" "FAIL"; has "it ran" "$o" "fight:"; W=$(echo "$o" | tail -1); else echo "skip fight in JavaScript: no node"; fi
if command -v g++ >/dev/null; then g++ -std=c++17 -O1 -Wall -Wextra -Wshadow -I g/unreal/Source/Katana/Rules "$R/tools/movetest/fight.cpp" -o fight 2>&1 | head -5; o=$(./fight g/unreal/Content/Katana/data lia rufino $BOW 2>&1); not "fight in the Unreal rules" "$o" "FAIL"; has "same number of checks" "$o" "${W:-fight:}"; fi
g++ -std=c++17 -O1 -Wall -Wextra -Wshadow g/unreal/Tests/rules_test.cpp -o story 2>&1 | head -5; o=$(./story 2>&1); has "Unreal: the story, in its own C++" "$o" "4 of 4 missions played"; has "Unreal: models read back" "$o" "files read back"; not "Unreal: no error" "$o" "error:"
o=$("$K" game check g/unreal 2>&1); has "Unreal: game check runs that test" "$o" "tests: ok"
[ -n "${KATANA_UNREAL:-}" ] || has "Unreal: says the engine did not run" "$o" "NOT RUN"

# o jogo no navegador
if [ "$V" = 1 ]; then
o=$("$K" game check g/web --timeout 300 2>&1); if echo "$o" | grep -qi "no browser\|NOT RUN"; then echo "skip the browser: none found"; else has "browser: the story" "$o" "4 of 4 missions played"; not "browser: nothing fails" "$o" "FAILED"; echo "$o" | tail -5 | sed 's/^/     /'; fi
fi
"$K" game run g/web --port 18765 --no-open > run.log 2>&1 & S=$!; for i in 1 2 3 4 5 6 7 8 9 10; do grep -q 18765 run.log && break; sleep 0.3; done
c() { curl -s -o "${2:-/dev/null}" -w '%{http_code}' --path-as-is "${@:3}" "http://127.0.0.1:18765$1"; }
has "served" "$(c /)" 200; c /data/game.json got.json >/dev/null; has "data arrives whole" "$(cmp got.json g/web/data/game.json && echo same)" same; has "model arrives" "$(c /assets/lia.glb)" 200
echo secret > g/secret.txt; ln -s ../secret.txt g/web/out.txt; echo x > g/web/.hidden; for u in /../secret.txt /%2e%2e/secret.txt /out.txt /.hidden /none.js; do has "not served: $u" "$(c $u)" 40; done; has "another host name is refused" "$(c / /dev/null -H 'Host: evil.example')" 403
kill "$S" 2>/dev/null; wait "$S" 2>/dev/null; S=; rm g/web/out.txt g/web/.hidden
o=$("$K" tool GameProject '{"op":"build","folder":"g","target":"unity"}' 2>/dev/null </dev/null); has "a wrong target, through the tool" "$o" "target is godot, web or unreal"

if [ "$V" = 1 ] && [ -n "${KATANA_GODOT:-}" ]; then
    G() { timeout 280 "$KATANA_GODOT" --headless --fixed-fps 60 --path g/godot "$@" 2>&1; }
    G --import >/dev/null; o=$(G --script "$R/tools/movetest/fight.gd" -- lia rufino $BOW); not "fight in Godot" "$o" "FAIL"; has "same number of checks in Godot" "$o" "${W:-fight:}"; o=$("$K" game check g/godot --no-shot --timeout 600 2>&1); has "Godot: the story, to the end" "$o" "tests: ok"; not "Godot: nothing fails" "$o" "FAILED"
else echo "skip Godot: set VISUAL=1 and KATANA_GODOT"; fi
[ -n "${KATANA_KEEP:-}" ] && { rm -rf "${KATANA_KEEP:?}/g"; mkdir -p "$KATANA_KEEP"; cp -a g "$KATANA_KEEP/"; }
echo "studio_targets: $((N-F)) of $N"; [ $F = 0 ]
