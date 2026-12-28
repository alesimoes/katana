#!/bin/sh
# Mecanicas de jogo do estudio, sem modelo e sem o katana inteiro: compila so src/studio/game e confere jogos gerados de cada tipo.
# Uso: sh tools/studiotest/gameplay.sh [pasta de trabalho]. Com o Godot na maquina (KATANA_GODOT, PATH ou ~/godot), compara as duas versoes passo a passo.
R=$(cd "$(dirname "$0")/../.." && pwd); T=${1:-$(mktemp -d)}; mkdir -p "$T"; cd "$R" || exit 1
N=0; F=0
ok() { N=$((N+1)); if [ "$2" = 0 ]; then echo "ok   $1"; else echo "FAIL $1"; F=$((F+1)); fi; }
has() { printf '%s' "$2" | grep -qF -- "$3"; r=$?; [ $r = 0 ] || printf '%s\n' "$2" | tail -5 | sed 's/^/     /'; ok "$1" $r; }
sh tools/gengameplay.sh || exit 1
${CC:-gcc} ${CFLAGS:--O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined} -Wall -Wextra -Wno-misleading-indentation -I src tools/studiotest/gameplay.c -o "$T/gameplay" -lm || exit 1
export ASAN_OPTIONS=detect_leaks=1
g() { "$T/gameplay" "$@" 2>&1; echo "rc=$?"; }

o=$(node tools/studiotest/mechanics.js); has "each mechanic" "$o" ", 0 failed"
node tools/studiotest/mechanics.js damage 5 5000 > "$T/js"; "$T/gameplay" damage 5 5000 > "$T/c"; cmp -s "$T/js" "$T/c"; ok "damage: C and JS give the same 5000 numbers" $?

# erros que ensinam: a chave, o problema e um valor que funciona
bad() { o=$(g make level "$T/x.json" 1 "$2"); has "$1" "$o" "$3"; case "$o" in *"next: "?*) ;; *) ok "$1: says what to do" 1;; esac; }
bad "broken JSON" '{"kind":"level","game":{"kind":"rooms",}}' 'JSON line 1'
bad "unknown role" '{"game":{"kind":"rooms","things":{"a":{"role":"enemi"}}}}' 'things.a.role: unknown "enemi"'
bad "door without key" '{"game":{"kind":"rooms","things":{"d":{"role":"door","needs":"k"},"e":{"role":"goal"}}}}' 'there is no "k" in things'
bad "item nobody gives" '{"game":{"kind":"rooms","items":{"gem":{}},"quests":{"q":{"goals":[{"collect":"gem"}]}},"things":{"e":{"role":"goal"}}}}' 'nothing in the game gives "gem"'
bad "circle of quests" '{"game":{"kind":"rooms","things":{"e":{"role":"goal"}},"quests":{"a":{"needs":["b"],"goals":[{"reach":"e"}]},"b":{"needs":["a"],"goals":[{"reach":"e"}]}}}}' 'need each other in a circle'
bad "shop that gives money" '{"game":{"kind":"rooms","items":{"p":{}},"shops":{"s":{"stock":{"p":1},"markup":100,"payout":120}},"things":{"e":{"role":"goal"}}}}' 'free money'
bad "unknown move" '{"game":{"kind":"rooms","things":{"m":{"role":"enemy","move":"fly"},"e":{"role":"goal"}}}}' 'there is no "fly"'
bad "bad brain" '{"game":{"kind":"rooms","things":{"m":{"role":"enemy","brain":{"kind":"tree","def":["sel","runaway"]}},"e":{"role":"goal"}}}}' 'does not know "runaway"'
bad "map with a closed door" '{"game":{"kind":"rooms","maps":{"1":["#######","#P#D#E#","###k###","#######"]},"things":{"k":{"role":"key"},"d":{"role":"door","needs":"k","symbol":"D"},"e":{"role":"goal","symbol":"E"}}}}' 'cannot be reached'
bad "jump too long" '{"game":{"kind":"platformer","maps":{"1":["....................","....................","....................","....................",".P................E.","###...............##"]},"things":{"e":{"role":"goal","symbol":"E"}}}}' 'cannot be reached: the farthest place'
bad "puzzle without solution" '{"game":{"kind":"puzzle","maps":{"1":["######","#b.t.#","#..P.#","######"]},"things":{"b":{"role":"block"},"t":{"role":"target"}}}}' 'has no solution'
bad "map without start" '{"game":{"kind":"rooms","maps":{"1":["#####","#..E#","#####"]},"things":{"e":{"role":"goal","symbol":"E"}}}}' 'there are 0 starts'
o=$(g make level "$T/pit.json" 1 '{"game":{"kind":"platformer","maps":{"1":["............","............","............","............",".P........E.","####....####","####....####","####....####","####....####","############"]},"things":{"e":{"role":"goal","symbol":"E"}}}}'); has "hand map with a pit is proved" "$o" "each with a proof"
g make level "$T/a.json" 7 '{"game":{"kind":"caves"}}' > /dev/null; g make level "$T/b.json" 7 '{"game":{"kind":"caves"}}' > /dev/null; cmp -s "$T/a.json" "$T/b.json"; ok "same seed, same bytes" $?
[ "$(head -c 1 "$T/a.json")" = "{" ]; ok "level: one object, not a list" $?
o=$(g make mechanics "$T/all.js" 3 '{"game":{"kind":"maze"}}'); has "one-file mechanics" "$o" "17 mechanics"; node -e 'const M=require(process.argv[1]);const g=M.world.load(M.RULES,M.LEVELS),w=M.world.create(g,1,1,0);for(let i=0;i<300;i++)M.world.step(w,[2],g);process.exit(w.tick===300?0:1)' "$T/all.js"; ok "one-file mechanics run" $?

GODOT=${KATANA_GODOT:-$(command -v godot || ls -d ~/godot/Godot_v4*x86_64 2>/dev/null | tail -1)}
n=0
for d in puzzle "plataforma com pulo duplo e moedas" "arena de ondas" labirinto "caverna com goap" "rpg com loja, missoes, craft e veneno"; do
  n=$((n+1)); rm -rf "$T/web$n" "$T/god$n"
  o=$(g new "$T/web$n" "Game $n" web "$d"); has "$d: made" "$o" "game new: created"; printf '%s\n' "$o" | grep -E "^balance|^warning" | cut -c1-200 | sed 's/^/     /'
  o=$(node "$T/web$n/tests.js" 2>&1); has "$d: its tests pass" "$o" "5 passed, 0 failed"
  [ -n "$GODOT" ] || continue
  o=$(g new "$T/god$n" "Game $n" godot "$T/web$n/game.json"); has "$d: made for Godot" "$o" "game new: created"
  (export HOME="$T/home"; mkdir -p "$HOME"; "$GODOT" --headless --path "$T/god$n" --import > "$T/import$n" 2>&1; "$GODOT" --headless --path "$T/god$n" --script res://tests/run_tests.gd > "$T/tests$n" 2>&1; for s in 3 8; do "$GODOT" --headless --path "$T/god$n" --script res://tests/run_tests.gd -- trace=$s:1800 2>&1 | grep -E "^trace|ERROR"; done > "$T/tg$n")
  o=$(cat "$T/import$n" "$T/tests$n"); case "$o" in *"SCRIPT ERROR"*|*"Parse Error"*) printf '%s\n' "$o" | grep -A1 ERROR | head -8 | sed 's/^/     /'; ok "$d: no Godot errors" 1;; *) ok "$d: no Godot errors" 0;; esac
  has "$d: its Godot tests pass" "$o" "0 failed"
  for s in 3 8; do node tools/studiotest/mechanics.js trace "$T/web$n" $s 1800; done > "$T/tj$n"; cmp -s "$T/tg$n" "$T/tj$n"; ok "$d: browser and Godot agree at every one of 60 checks" $?
done
[ -n "$GODOT" ] || echo "skip Godot: not found"
echo "$((N-F)) passed, $F failed"; [ $F = 0 ]
