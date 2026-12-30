#!/bin/sh
# O projeto de jogo sozinho (src/studio/director), sem o katana inteiro e sem modelo: gravar, conferir, montar e a missao de FiveM jogada com natives de mentira.
# Uso: sh tools/directortest/run.sh
cd "$(dirname "$0")/../.." || exit 1
R=$PWD; T=$(mktemp -d "${TMPDIR:-/tmp}/director.XXXXXX") || exit 1
trap 'rm -rf "${T:?}"' EXIT
sh tools/genstudio.sh && sh tools/gendirector.sh && ${CC:-gcc} -O1 -g -ffast-math -fsanitize=address,undefined -Wall -Wextra -Wno-unused-function -Wno-misleading-indentation -I src tools/directortest/main.c -o "$T/dr" -lm || exit 1
cd "$T" || exit 1
N=0; F=0
has() { N=$((N+1)); case $2 in *"$3"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; esac; }
hasnt() { N=$((N+1)); case $2 in *"$3"*) F=$((F+1)); echo "FAIL $1: did not want [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; *) echo "ok   $1" ;; esac; }
s() { t=$1; shift; ./dr set g "$t" "$@" 2>&1; }
c() { ./dr check g 2>&1; }

has "the fields of the tools are valid JSON" "$(python3 "$R/tools/directortest/props.py" "$R/src/studio/director/tool.c" 2>&1)" "4 valid"
has "no project" "$(./dr show g 2>&1)" "next: GameProject(op=\"new\""
has "new" "$(./dr new g '{"title":"A Volta","language":"pt"}' 2>&1)" "next: create the main place"
has "place" "$(s place '{"name":"Centro","kind":"city"}')" "next: create who the user plays"
has "place inside" "$(s place '{"name":"Casa da Maria","kind":"house","in":"Centro"}')" "created place casa_da_maria"
has "first character is the player" "$(s character '{"name":"João","look":"homem de 35 anos"}')" "role player"
has "one player only" "$(s character '{"name":"Ana","role":"player"}')" "joao is already the player"
s character '{"name":"Maria","place":"Casa da Maria"}' >/dev/null; s character '{"name":"Capanga","role":"enemy"}' >/dev/null; s vehicle '{"name":"Picape"}' >/dev/null; s item '{"name":"Carta"}' >/dev/null
has "wrong role lists them" "$(s character '{"name":"X","role":"boss"}')" "player friend enemy civil"
has "wrong key lists them" "$(s item '{"name":"X","colour":"red"}')" "has no \"colour\""
has "nothing saved after an error" "$(./dr show g x 2>&1)" "there is nothing named"
has "no such step" "$(s mission '{"title":"M","steps":[{"do":"fly","to":"Maria"}]}')" "do=\"fly\" does not exist"
has "step without its target" "$(s mission '{"title":"M","steps":[{"do":"deliver","to":"Maria"}]}')" "needs item"
has "name used twice" "$(s item '{"name":"Maria"}')" "already the name of a character"
has "mission" "$(s mission '{"title":"A carta","steps":[{"do":"go","to":"Casa da Maria"},{"do":"talk","to":"Maria","say":["Maria: Oi.","player: Oi: cade ele?"]},{"do":"get","item":"Carta"}]}')" "created mission a_carta"
has "steps as text, one step, other words" "$(s mission '{"title":"A fuga","steps":"[{\"do\":\"flee\",\"target\":\"capanga\"}]"}')" "after a_carta"
has "choice" "$(s mission '{"title":"Escolha","steps":[{"do":"choose","ask":"?","options":[{"text":"Sim","flag":"sim"},{"text":"Não","flag":"nao"}]}]}')" "created"
s mission '{"title":"Fim um","if":"sim","steps":[{"do":"drive","vehicle":"Picape","to":"Maria"}]}' >/dev/null; s mission '{"title":"Fim dois","if":"nao","after":"Escolha","steps":[{"do":"survive","seconds":5,"who":"Capanga"}]}' >/dev/null
has "check ok" "$(c)" "project check: ok"
has "reference that does not exist" "$(s mission '{"title":"Ruim","steps":[{"do":"talk","to":"Mara"}]}')" "did you mean \"maria\"?"
has "check fails" "$(c)" "project check: FAILED"
has "remove" "$(./dr remove g ruim 2>&1)" "removed mission ruim"; has "ok again" "$(c)" "project check: ok"
s mission '{"id":"a_carta","after":["fim_um"]}' >/dev/null; has "cycle" "$(c)" "in a circle"; s mission '{"id":"a_carta","after":""}' >/dev/null; has "cycle undone" "$(c)" "project check: ok"
s mission '{"title":"Nunca","if":"talvez","steps":[{"do":"go","to":"Centro"}]}' >/dev/null; has "unreachable" "$(c)" "mission nunca"; ./dr remove g nunca >/dev/null
s mission '{"title":"Tarde","after":["fim_um","fim_dois"],"steps":[{"do":"go","to":"Centro"}]}' >/dev/null; has "needs both sides of a choice" "$(c)" "mission tarde"; s mission '{"id":"tarde","any":true}' >/dev/null; has "any side" "$(c)" "project check: ok"
o=$(./dr build g --no-test 2>&1); has "build" "$o" "project build: ok"; has "stand-ins are named" "$o" "stand-ins"
echo "# meu" > g/godot/scripts/extra.gd; echo "# velho" > g/godot/scripts/main.gd; ./dr build g --no-test >/dev/null 2>&1
has "extra.gd is kept" "$(cat g/godot/scripts/extra.gd)" "# meu"; hasnt "main.gd is written again" "$(cat g/godot/scripts/main.gd)" "# velho"
has "game.json is valid" "$(python3 -c 'import json;g=json.load(open("g/godot/data/game.json"));print(len(g["missions"]))')" "6"
# o mesmo jogo para outros motores (docs/studio/targets.md)
has "a target that does not exist" "$(./dr build g '{"target":"unity"}' --no-test 2>&1)" "target is godot, web or unreal"
o=$(./dr build g '{"target":"navegador, unreal"}' --no-test 2>&1); has "two targets in one request" "$o" "project build: ok"; has "web is written" "$o" "wrote g/web"; has "unreal is written" "$o" "wrote g/unreal"; hasnt "only what was asked" "$o" "wrote g/godot"
for f in web unreal/Content/Katana; do has "$f has the neutral game" "$(cmp g/game/data/game.json g/$f/data/game.json && cmp g/game/data/rules.json g/$f/data/rules.json && cmp g/game/data/centro.ground g/$f/data/centro.ground && echo same)" "same"; done
has "the files of unreal are valid" "$(python3 -c 'import json,ast,configparser;j=json.load(open("g/unreal/Katana.uproject"));ast.parse(open("g/unreal/Content/Python/katana_import.py").read());print(j["Description"],j["Modules"][0]["Name"])' 2>&1)" "A Volta Katana"; has "ignored by git" "$(cat g/unreal/.gitignore)" "Intermediate/"
cp g/design/project.json title.json; python3 -c 'import json;p="g/design/project.json";j=json.load(open(p));j["title"]="O \"Rei\" \\ Eu";json.dump(j,open(p,"w"))'; ./dr build g '{"target":"godot, unreal"}' --no-test >/dev/null 2>&1
has "a title with quotes does not break the project files" "$(python3 -c 'import json;print(json.load(open("g/unreal/Katana.uproject"))["Description"])' 2>&1) $(grep config/name g/godot/project.godot)" "O 'Rei' / Eu"; cp title.json g/design/project.json; ./dr build g '{"target":"web, unreal"}' --no-test >/dev/null 2>&1
echo "// meu" > g/web/js/extra.js; echo "// velho" > g/web/js/game.js; echo "// meu" > g/unreal/Source/Katana/KatanaExtra.cpp; echo '{"move":{"run":6.5}}' > g/design/rules.json; ./dr build g --no-test >/dev/null 2>&1
has "the target stays in the project" "$(cat g/design/project.json)" '"web,unreal"'; has "extra.js is kept" "$(cat g/web/js/extra.js)" "// meu"; has "KatanaExtra.cpp is kept" "$(cat g/unreal/Source/Katana/KatanaExtra.cpp)" "// meu"; hasnt "game.js is written again" "$(cat g/web/js/game.js)" "// velho"
has "rules of this game, over the usual ones" "$(python3 -c 'import json;a,b=(json.load(open(f"g/{d}/data/rules.json"))["move"] for d in ("web","unreal/Content/Katana"));print(a["run"],b["run"],"walk" in a)')" "6.5 6.5 True"
echo '[1]' > g/design/rules.json; has "damaged rules are told" "$(./dr build g --no-test 2>&1)" "design/rules.json is not a JSON object"; rm g/design/rules.json; ./dr build g '{"target":"godot"}' --no-test >/dev/null 2>&1
s place '{"id":"casa_da_maria","fivem_at":[1700,3300,41]}' >/dev/null; o=$(./dr fivem g 2>&1); has "fivem" "$o" "project fivem: ok"; has "fivem says what is not converted" "$o" "no FiveM version yet"
if command -v texlua >/dev/null; then for i in 1 2; do has "fivem story played, option $i" "$(texlua "$R/tools/directortest/fivem_mock.lua" g/fivem/a_volta_story $i 2>&1 | tail -1)" "story over after 5 missions"; done; else echo "skip fivem story: no texlua"; fi
printf '{"title": ' > g/design/missions/quebrada.json; has "damaged file is named" "$(c)" "quebrada.json"

# o projeto que anda sozinho, com um katana de mentira que "baixa" a cidade
python3 - <<'P'
import json,struct
v=[(-90,0,-90),(90,0,-90),(90,0,90),(-90,0,90)]; b=b''.join(struct.pack('<3f',*p) for p in v)+struct.pack('<6H',0,2,1,0,3,2)
j={"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":"root","children":[1],"extras":{"world":{"spawn":[0,0,0],"colliders":[],"spots":{"Praca Sete":[20,0,20]}}}},{"mesh":0,"extras":{"solid":True}}],
 "materials":[{"name":"asphalt"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],"buffers":[{"byteLength":len(b)}],"bufferViews":[{"buffer":0,"byteLength":48},{"buffer":0,"byteOffset":48,"byteLength":12}],
 "accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[-90,0,-90],"max":[90,0,90]},{"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"}]}
t=json.dumps(j).encode(); t+=b' '*(-len(t)%4); open('city.glb','wb').write(struct.pack('<4sII',b'glTF',2,28+len(t)+len(b))+struct.pack('<I4s',len(t),b'JSON')+t+struct.pack('<I4s',len(b),b'BIN\0')+b)
j['nodes'][0]['extras']['world']['spots']={'gate':[0,0,-20],'great_hall':[-5,0,-50],'tavern':[-20,0,20],'smithy':[20,0,20],'drawbridge':[0,0,-10],'market':[0,0,0]}; t=json.dumps(j).encode(); t+=b' '*(-len(t)%4); open('realm.glb','wb').write(struct.pack('<4sII',b'glTF',2,28+len(t)+len(b))+struct.pack('<I4s',len(t),b'JSON')+t+struct.pack('<I4s',len(b),b'BIN\0')+b)
P
cat > fake <<'P'
#!/bin/sh
D=$(dirname "$0"); echo "$*" >> "$D/calls"
case "$2 $3" in
"city find") [ -f "$D/offline" ] && { echo "error: no internet"; exit 1; }; case $4 in Belo*) echo '{"name":"Belo Horizonte","center":[-19.92,-43.94],"size":[22000,0,30000],"areas":[{"name":"Centro","center":[-19.919,-43.938]},{"name":"Savassi","center":[-19.938,-43.934]}]}' ;; *) echo "error: no such place"; exit 1 ;; esac ;;
"city make") echo "downloading the map"; [ -f "$D/offline" ] && { echo "error: the photos did not download: no internet"; exit 1; }; sleep 2; echo "modelling 40 buildings"; sleep 1; cp "$D/city.glb" "$4"; echo "Map: (c) OpenStreetMap contributors" > "${4%.glb}-credits.txt"; : > "${4%.glb}-1.png"; cp "${5#@}" "$D/asked.json"; echo "city 180 x 180 m, 40 buildings" ;;
"part realm") cp "$D/realm.glb" "$4"; : > "${4%.glb}-1.png"; cp "${5#@}" "$D/asked-era.json"; echo "realm 240 x 240 m" ;;
"generate person") echo "error: the person was not made (no internet to download the body data)"; exit 1 ;;
"vehicle "*) echo "error: broken"; exit 1 ;;
esac
[ "$1 $2" = "game check" ] && echo "played"
exit 0
P
chmod +x fake; export KATANA_BIN="$T/fake" KATANA_PROJECT_WAIT=1.5; go() { ./dr continue bh "$@" 2>&1; }
end() { i=0; while o=$(go); case $o in "working,"*) i=$((i+1)); [ $i -lt 40 ] ;; *) false ;; esac; do :; done; }
has "a city that does not exist" "$(./dr new x '{"city":"Xanadu"}' 2>&1)" "did not find"
o=$(./dr new bh '{"city":"Belo Horizonte, MG","language":"pt"}' 2>&1); has "big city: asks the neighbourhood" "$o" "Centro, Savassi"; has "asks and stops" "$o" "ask the user now"
has "asks again while not answered" "$(go)" "Which one?"; has "title from the city" "$(cat bh/design/project.json)" '"title": "Belo Horizonte"'
o=$(go '{"area":"savassi"}'); has "starts in the background" "$o" "working, step 1 of"; has "progress of the map" "$o" "downloading the map"; end
has "report" "$o" "project build: ok"; has "person stays a stand-in" "$o" "stand-ins, plain shapes until the model is made: protagonista"; has "asks for the story" "$o" "ask what the story should be"
has "credits go with the game" "$(cat bh/godot/data/credits.txt)" "OpenStreetMap"; has "pictures are offered" "$o" "savassi-1.png"; has "request of the city" "$(cat asked.json)" '"place": "Savassi, Belo Horizonte, MG"'; has "center of the neighbourhood" "$(tr -d ' \n' < asked.json)" "[-19.938,-43.934]"
has "nothing to do" "$(go)" "nothing to do"; has "city made once" "$(grep -c 'city make' calls)" "1"
./dr set bh character '{"name":"Rita"}' >/dev/null 2>&1; ./dr set bh mission '{"title":"Encontro","steps":[{"do":"talk","to":"Rita"},{"do":"go","to":"Praca Sete"}]}' >/dev/null 2>&1
hasnt "the starter mission leaves" "$(./dr show bh 2>&1)" "primeiros_passos"; end; has "goes on after a change" "$o" "project build: ok"; has "city was not made again" "$(grep -c 'city make' calls)" "1"
touch offline; cp bh/assets/savassi/savassi.glb kept.glb; ./dr set bh place '{"id":"savassi","size":[300,0,300]}' >/dev/null 2>&1; end; has "offline is said" "$o" "the photos did not download"; has "offline keeps the city there was" "$(cmp kept.glb bh/assets/savassi/savassi.glb && echo same)" "same"; has "offline: next" "$o" "tell the user"; rm offline; end; has "goes on when the network is back" "$o" "project build: ok"
go >/dev/null; ./dr set bh place '{"id":"savassi","size":[400,0,300]}' >/dev/null 2>&1; o=$(go); has "another run" "$o" "working"; W=$(fuser "$T/bh/work/lock" 2>/dev/null); for w in $W; do kill -9 "$w"; done; sleep 4; has "a dead worker is told" "$(go)" "goes on from where it stopped"; end; has "and resumes" "$o" "project build: ok"
# um grupo tem mais de um corpo, e quem ele e na historia continua um so
./dr new lobo '{"title":"Lobo"}' >/dev/null 2>&1; l() { ./dr set lobo "$@" 2>&1; }; l place '{"name":"Mata","kind":"landscape"}' >/dev/null; l character '{"name":"Ana","look":"mulher de 30 anos"}' >/dev/null; l character '{"id":"bandido","name":"Bandido","role":"enemy","look":"homem de 35 anos, corpo forte","count":5}' >/dev/null; ./dr build lobo --no-test >/dev/null 2>&1
has "a group has three bodies" "$(python3 -c 'import json;c=json.load(open("lobo/game/data/game.json"))["characters"];print(c["bandido"]["looks"],c["bandido_2"]["twin"],"place" in c["bandido_2"],"looks" in c["ana"])' 2>&1)" "['bandido', 'bandido_2', 'bandido_3'] bandido False False"
l vehicle '{"id":"carro","name":"Carro"}' >/dev/null; l mission '{"title":"Caca","steps":[{"do":"drive","vehicle":"carro","to":[30,30]},{"do":"defeat","who":"bandido","count":3}]}' >/dev/null; ./dr build lobo '{"target":"web"}' --no-test >/dev/null 2>&1
if command -v node >/dev/null; then has "driving and a group, played in the web rules" "$(cd lobo/web && node tests.js 2>&1)" "story: 1 of 1 missions played"; else echo "skip the played story: no node"; fi
hasnt "the other bodies are not in design" "$(ls lobo/design/characters)" "bandido_2"; l character '{"id":"bandido","count":1}' >/dev/null; ./dr build lobo --no-test >/dev/null 2>&1; hasnt "one person, one body" "$(cat lobo/game/data/game.json)" "bandido_2"
# outra epoca: um pedido so, sem cidade real e sem pergunta
o=$(./dr new reino '{"era":"medieval","language":"pt"}' 2>&1); i=0; while case $o in *"working,"*) i=$((i+1)); [ $i -lt 40 ] ;; *) false ;; esac; do o=$(./dr continue reino 2>&1); done
has "medieval in one request" "$o" "project build: ok"; has "medieval: request of the place" "$(tr -d ' \n' < asked-era.json)" '"era":"medieval"'; has "medieval: pictures" "$o" "reino-1.png"; hasnt "medieval: no car" "$(ls reino/design)" "vehicles"; hasnt "medieval: no real city" "$(grep -c 'city find' calls; ls reino/design/places)" "savassi"
has "medieval: mission at the named points" "$(cat reino/design/missions/*.json)" "great_hall"; hasnt "medieval: nothing left open" "$(./dr check reino 2>&1)" "error"
has "an age that does not exist" "$(./dr new roma '{"era":"roman"}' 2>&1)" 'era="medieval"'
echo "$((N-F)) of $N"; [ $F = 0 ]
