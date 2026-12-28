#!/bin/sh
# O estudio sozinho (sem modelo, sem navegador): descricao, fases, pecas, jogador automatico, correcao, estado em disco e conferencia de GLB.
# Uso: sh tools/studiotest/run.sh            compila tools/studiotest/main.c com os verificadores do gcc e roda; precisa de node e python3
#      sh tools/studiotest/run.sh ./katana   usa o katana pronto
R=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
if [ -n "$1" ]; then K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1"); st() { "$K" studio "$@"; }
else sh "$R/tools/genstudio.sh" && gcc -O1 -g -ffast-math -fsanitize=address,undefined -Wall -Wextra -I "$R/src" "$R/tools/studiotest/main.c" -o "$T/st" -lm || exit 1; st() { "$T/st" "$@"; }; fi
cd "$T" || exit 1
N=0; F=0
has() { N=$((N+1)); case $2 in *"$3"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; esac; }
hasnt() { N=$((N+1)); case $2 in *"$3"*) F=$((F+1)); echo "FAIL $1: unexpected [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; *) echo "ok   $1" ;; esac; }
mk() { d=$1; shift; st make "$d" --game "$1" 2>&1; }

# os quatro tipos, com chave e porta, sem erro e com vitoria gravada que tests.js repete
for k in maze rooms platformer arena; do
  o=$(mk "g_$k" "{\"title\":\"T $k\",\"kind\":\"$k\",\"seed\":5,\"levels\":2,\"things\":{\"orb\":{\"role\":\"collect\",\"count\":2},\"k1\":{\"role\":\"key\"},\"gate\":{\"role\":\"door\",\"needs\":\"k1\"},\"imp\":{\"role\":\"enemy\",\"count\":1},\"way\":{\"role\":\"goal\"}}}")
  hasnt "$k: no error" "$o" "error:"; has "$k: level 2 can be won" "$o" "level 2: can be won"; has "$k: wins replay" "$(node "g_$k/tests.js")" "2 passed, 0 failed"
done
cp g_maze/data/game.js a.js; o=$(st make g_maze); has "same rules: not played again" "$o" "the last result holds"; has "same rules: same bytes" "$(cmp g_maze/data/game.js a.js && echo same)" "same"; has "parts kept" "$o" "(0 made now)"
o=$(mk g_maze '{"colors":{"wall":"#112233"},"things":{"imp":{"look":{"kind":"cone"}}}}'); has "a new look does not replay" "$o" "the last result holds"; has "one part made" "$o" "(1 made now)"; has "status short" "$(st status g_maze)" "level 1: can be won"

# vitorias de outros tipos
o=$(mk w1 '{"kind":"arena","levels":1,"player":{"attack":"shoot"},"things":{"imp":{"role":"enemy","move":"chase","count":3}},"win":{"defeat":"imp"}}'); has "defeat with shots" "$o" "level 1: can be won"
o=$(mk w2 '{"kind":"platformer","levels":1,"things":{"imp":{"role":"enemy","count":2}},"win":{"defeat":"imp"}}'); has "defeat by jumping on" "$o" "level 1: can be won"
o=$(mk w4 '{"kind":"maze","levels":1,"things":{"way":{"role":"goal"}}}'); has "only a goal: simulated players find it" "$o" "simulated players win 100%"
o=$(mk w3 '{"kind":"arena","levels":1,"things":{"imp":{"role":"enemy","move":"chase","count":2}},"win":{"survive":20}}'); has "survive" "$o" "level 1: can be won"

# erros da descricao: dizem a chave e o que por; o que foi mandado fica gravado
o=$(mk e1 '{"kind":"mase","things":{"d":{"role":"door"},"c":{"role":"coin"}}}'); has "bad kind" "$o" "maze, rooms, arena, platformer"; has "bad role" "$o" "things.c.role"; has "door without key" "$o" "things.d is a door"; has "ends FAILED" "$o" "studio make: FAILED"
o=$(mk e1 '{"kind":"maze","levels":1,"things":{"d":null,"c":{"role":"collect"}}}'); has "a small patch corrects it" "$o" "level 1: can be won"
o=$(mk e2 '{"kind":"maze",}'); has "JSON error with place" "$o" "at character 16"; has "nothing written" "$(ls e2 2>&1)" "No such"
o=$(mk e3 '{"levels":1,"lives":3}'); has "unknown key is a warning" "$o" "warning: lives is not a key"
o=$(mk e4 '{"kind":"maze","levels":1,"size":[9,9],"things":{"c":{"role":"collect","count":60},"g":{"role":"goal"}}}'); has "no room" "$o" "has no room for every thing"
o=$(mk e5 '{"levels":1,"things":{"c":{"role":"collect","look":{"kind":"dragon"}}}}'); has "unknown look: rules still tested" "$o" "level 1: can be won"; has "unknown look: error" "$o" 'things.c.look.kind "dragon" does not exist'

# fases desenhadas: sem saida, beco, parada, simbolo errado; nunca sao mudadas
M='"kind":"maze","levels":1,"things":{"c":{"role":"collect"},"g":{"role":"goal"}}'
o=$(mk m1 "{$M,\"maps\":{\"1\":[\"#########\",\"#P.*.#.G#\",\"#########\"]}}"); has "walled goal" "$o" "no way to win was found: g was not reached"; has "walled goal: next" "$o" "next: change maps.1 so that g can be reached"
o=$(mk m1 '{"maps":{"1":["#########","#P.*...G#","#########"]}}'); has "opened: can be won" "$o" "level 1: can be won"
o=$(mk m2 "{$M,\"maps\":{\"1\":[\"####\",\"#P##\",\"#*G#\",\"####\",\"#?.#\"]}}"); has "unknown symbol with place" "$o" "maps.1 row 5 column 2"
o=$(mk m3 "{$M,\"maps\":{\"1\":[\"#####\",\"#P#*#\",\"###G#\",\"#####\"]}}"); has "player closed in" "$o" "cannot move from the start"
o=$(mk m4 '{"kind":"platformer","levels":1,"things":{"g":{"role":"goal"}},"win":{"reach":"g"},"maps":{"1":["....................","....................","....................","....................","....................",".P...............G..","#########...########","#########...########","#########...########","#########...########","#########...########","#########...########","####################"]}}'); has "deep pit is a dead end" "$o" "suspected dead end at column 1"

# fases e sons feitos por outro modulo (so no programa isolado, que traz dois de mentira)
if [ -z "$1" ]; then
  o=$(mk n1 "{$M,\"maps\":{\"1\":{\"kind\":\"fakelevel\"}},\"sounds\":{\"collect\":{\"kind\":\"fakesound\"}}}"); has "level of a module is played" "$o" "level 1: can be won"; has "sound of a module" "$o" "sounds: 1 valid"; has "sound in the page" "$(cut -c1-40 n1/data/parts.js)" 'Studio.sounds["collect"]="UklGR'
  o=$(mk n1 '{"maps":{"1":{"layout":"refuse"}},"sounds":{"collect":{"mode":"loud"}}}'); has "module says no" "$o" "maps.1: refuse is not a layout"; has "module says what to do" "$o" 'next: '; has "loud sound refused" "$o" "sounds.collect: its peak"
  o=$(mk n1 '{"maps":{"1":{"layout":"other"}},"sounds":null}'); has "level with a stranger" "$o" 'a thing "nobody"'
fi
o=$(mk e6 '{"levels":1,"sounds":{"win":{"kind":"x"},"won":{"kind":"x"}}}'); has "unknown event" "$o" "sounds.win is not an event"; has "no such sound" "$o" "sounds.won.kind"

# extra.js: regra propria, erro com linha, relogio, laco sem fim fica para o prazo
echo 'Studio.extra.step = function (s) { if (s.t > 1) { nope(); } };' > g_arena/extra.js; o=$(st make g_arena); has "fault with file and line" "$o" "extra.js:1: nope is not defined"
echo 'var n = 0; Studio.extra.step = function (s) { n++; if (n > 3000 && n % 7 === 0) s.p.x = 5.5; };' > g_arena/extra.js; o=$(st make g_arena); has "hidden state is found" "$o" "studio make: FAILED"
echo 'Studio.extra.step = function (s) { s.p.hp = s.p.hp / 0 - s.p.hp / 0; };' > g_arena/extra.js; o=$(st make g_arena); has "not a number" "$o" "not a number"
echo 'Studio.extra.start = function (s) { s.x.next = 20; }; Studio.extra.step = function (s) { if (s.t > s.x.next) { s.x.next += 20; Studio.hurt(s, 1); } };' > g_arena/extra.js; o=$(st make g_arena); has "own rule plays" "$o" "level 1: can be won"

# GLB: um bom, e copias com um defeito cada
o=$(st glb g_maze/parts/k1.glb); has "good part" "$o" "studio glb: ok"
cat > bad.py <<'P'
import json, struct, sys
b = open(sys.argv[1], 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20+n]); d = bytearray(b[28+n:])
def out(name, j, d):
    t = json.dumps(j).encode(); t += b' ' * (-len(t) % 4)
    open(name, 'wb').write(struct.pack('<III', 0x46546c67, 2, 28 + len(t) + len(d)) + struct.pack('<II', len(t), 0x4e4f534a) + t + struct.pack('<II', len(d), 0x4e4942) + d)
c = lambda: (json.loads(json.dumps(j)), bytearray(d))
# onde cada coisa esta sai do proprio arquivo: a peca pode ser de qualquer modulo, cada um com a sua ordem
p = j['meshes'][0]['primitives'][0]
def at(a): v = j['bufferViews'][a['bufferView']]; return v.get('byteOffset', 0) + a.get('byteOffset', 0)
I = j['accessors'][p['indices']]; o = at(I); w, F = {5123: (2, '<H'), 5125: (4, '<I')}[I['componentType']]; P = at(j['accessors'][p['attributes']['POSITION']]); M = at(j['accessors'][p['attributes']['NORMAL']])
J, D = c(); D[P:P+4] = struct.pack('<f', float('nan')); out('nan.glb', J, D)
J, D = c(); D[o:o+w] = struct.pack(F, 65000 if w == 2 else 999999); out('index.glb', J, D)
J, D = c()
for i in range(o, o + I['count'] * w, 3 * w): D[i:i+w], D[i+w:i+2*w] = D[i+w:i+2*w], D[i:i+w]
out('turned.glb', J, D)
J, D = c(); D[M:M+12] = struct.pack('<fff', 0, 3, 0); out('normal.glb', J, D)
J, D = c(); J['accessors'][p['attributes']['POSITION']]['max'][1] += 1; out('minmax.glb', J, D)
J, D = c(); J['nodes'][0]['scale'] = [100, 100, 100]; J['nodes'][0]['scale'][1] = 9000; out('size.glb', J, D)
J, D = c(); J['nodes'][0]['children'] = [0]; out('loop.glb', J, D)
J, D = c(); J['accessors'][0]['count'] = 10**7; out('past.glb', J, D)
open('cut.glb', 'wb').write(b[:-40]); open('text.glb', 'w').write('hello, this is not a model')
P
python3 bad.py g_maze/parts/k1.glb
for q in "nan:NaN or infinity" "index:past the last vertex" "turned:against their normals" "normal:do not have length 1" "minmax:min or max does not match" "size:the unit is the metre" "loop:loop" "past:outside the buffer" "cut:the header says" "text:not a GLB"; do
  o=$(st glb "${q%%:*}.glb" 2>&1); has "glb ${q%%:*}" "$o" "${q#*:}"; has "glb ${q%%:*} fails" "$o" "studio glb: FAILED"
done
cp nan.glb g_maze/; o=$(mk g_maze '{"things":{"orb":{"look":{"kind":"file","path":"nan.glb"}}}}'); has "a bad file does not enter the game" "$o" "is not valid"; has "the shape stands in" "$(st glb g_maze/parts/orb.glb)" "studio glb: ok"
o=$(st catalog); has "catalog" "$o" "platformer"
if [ -z "$1" ]; then hasnt "one part off: not listed" "$(FAKE_OFF=fakesound st catalog)" "fakesound"; hasnt "shapes for tests are not offered" "$(st catalog)" "fakeshape"; has "one part off: others stay" "$(FAKE_OFF=fakesound st catalog)" "fakelevel"; fi
# classe e tecnica de cada parte, guardadas no arquivo
G=g_maze/parts/k1.glb; cp $G p.glb; M=$(st parts p.glb | sed -n '1s/ .*//p')
has "parts: guessed class is marked" "$(st parts p.glb)" "guessed from the name"
has "parts: class brings its technique" "$(st parts p.glb "$M" class=hair)" "class hair, technique curves + clusters"
has "parts: kept in the file" "$(st parts p.glb)" "class hair, technique curves + clusters"; has "parts: the file is still valid" "$(st glb p.glb)" "studio glb: ok"
has "parts: another technique" "$(st parts p.glb '*' technique=T also=D,layers out=new/q.glb)" "technique clusters + displacement,layers (chosen)"; has "parts: the original stays" "$(st parts p.glb)" "technique curves + clusters"
has "parts: back to the default" "$(st parts new/q.glb "$M" technique=default)" "class hair, technique curves + clusters"
has "parts: mesh untouched" "$(python3 -c 'import struct
def b(f):
    d=open(f,"rb").read(); return d[20+struct.unpack("<I",d[12:16])[0]:]
print("same" if b("'$G'")==b("new/q.glb") else "changed")')" "same"
has "parts: wrong class" "$(st parts p.glb "$M" class=cheese 2>&1)" "next: use one of: hair"; has "parts: wrong technique" "$(st parts p.glb "$M" technique=magic 2>&1)" "next: use one of: clusters"; has "parts: wrong part" "$(st parts p.glb nobody class=skin 2>&1)" "no part is called"
o=$(st parts techniques); has "techniques: one missing" "$(KATANA_MODULES=-studio_tech st parts techniques)" "splats (G): Gaussian splats: captured places and far scenery. Not available yet"
if [ -z "$1" ]; then has "a technique that is plugged in works" "$o" "Makes, does not draw yet"; has "a technique makes a file" "$(st part curves t.json '{}' 2>&1)" "studio part: ok"; fi
has "a technique nobody has" "$(KATANA_MODULES=-studio_tech st part splats s.bin '{}' 2>&1)" "error: no part that is on makes"
echo "studio: $N checks, $F failures"
[ "$F" -eq 0 ]
