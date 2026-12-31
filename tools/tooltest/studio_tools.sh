#!/bin/sh
# As ferramentas do estudio, uma por capacidade, sem modelo (docs/studio/tools.md). Os modelos 3D do teste sao gerados aqui.
# Uso: sh tools/tooltest/studio_tools.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
cd "$T" || exit 1
export HOME="$T/home"; mkdir -p "$HOME"
N=0; F=0
has() { N=$((N+1)); case $2 in *"$3"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; esac; }
file() { N=$((N+1)); if [ -s "$2" ]; then echo "ok   $1"; else F=$((F+1)); echo "FAIL $1: $2 was not written"; fi; }
none() { N=$((N+1)); if [ -e "$2" ]; then F=$((F+1)); echo "FAIL $1: $2 should not exist"; else echo "ok   $1"; fi; }
t() { "$K" tool "$1" "$2" 2>/dev/null </dev/null; }

# todas declaradas, cada uma pelo seu modulo
o=$("$K" module show studio; for m in import finish materials physics audio view gen fivem world city era motion vehicle horse director; do "$K" module show studio_$m; done)
for n in Studio StudioParts StudioCompare StudioClusters StudioDisplacement StudioCurves StudioSplats StudioVolume StudioParticles StudioLayers StudioCloth StudioWorld StudioCity StudioMotion StudioCharacter StudioHair StudioLight StudioMechanics StudioTest StudioModel StudioAnimation StudioScene StudioExport StudioMaterial StudioPhysics StudioSound StudioRender StudioGenerate StudioFivem StudioVehicle StudioHorse StudioFinish GameProject GameMission; do has "$n is registered" "$o" "$n"; done

# efeitos fisicos (o arquivo serve de modelo para as outras) e recusas
has "physics" "$(t StudioPhysics '{"kind":"shatter","material":"glass","pieces":10,"out":"it'"'"'s/win.glb"}')" "studio part: ok"; file "physics file" "it's/win.glb"; cp "it's/win.glb" win.glb
has "physics: test bodies refused" "$(t StudioPhysics '{"kind":"ragdoll","out":"x.glb"}')" "Use one of: shatter|collapse"
has "physics: no out" "$(t StudioPhysics '{"kind":"smoke"}')" "error: out is missing"
has "option as a path refused" "$(t StudioPhysics '{"kind":"smoke","out":"--x.glb"}')" "not a valid path"

has "material" "$(t StudioMaterial '{"material":"leather","file":"win.glb","px":128,"out":"skin.glb"}')" "studio part: ok"; file "material file" skin.glb
has "material alone" "$(t StudioMaterial '{"material":"oak wood","px":128,"out":"oak.glb"}')" "studio part: ok"
has "material: missing model" "$(t StudioMaterial '{"material":"leather","file":"nope.glb","out":"n.glb"}')" "error:"; none "material: nothing written" n.glb

has "sound" "$(t StudioSound '{"kind":"sound_step","type":"gravel","out":"step.wav"}')" "studio part: ok"; file "sound file" step.wav
has "stereo music" "$(t StudioSound '{"kind":"music","type":"calm","bars":2,"channels":2,"out":"m.wav"}')" "studio part: ok"
has "sound: wrong type lists them" "$(t StudioSound '{"kind":"sound_step","type":"cheese","out":"s.wav"}')" "gravel"

has "render" "$(t StudioRender '{"file":"win.glb","tile":128,"out":"win.png"}')" "studio part: ok"; file "render file" win.png
has "render page" "$(t StudioRender '{"file":"win.glb","kind":"page","out":"win.html"}')" "studio part: ok"
has "render: chosen views" "$(t StudioRender '{"file":"win.glb","views":["front",[30,15]],"mode":"clay","tile":128,"out":"v.png"}')" "studio part: ok"
o=$(t StudioRender '{"file":"win.glb","quality":"final","out":"final.png"}'); has "render: final says no" "$o" "not available:"; none "render: final writes nothing" final.png

o=$(t StudioModel '{"file":"win.glb","kind":"model","name":"win","out":"parts"}'); has "import" "$o" "studio import: "; file "import file" parts/win.glb; file "import picture" parts/win.png
has "import: check" "$(t StudioModel '{"op":"check","file":"parts/win.glb"}')" "studio import check:"
has "import: bad kind" "$(t StudioModel '{"file":"win.glb","kind":"dragon","out":"parts"}')" "error: kind must be person, vehicle or model"
has "import: missing file" "$(t StudioModel '{"file":"nope.glb","out":"parts"}')" "error: cannot read nope.glb"
has "animation: show" "$(t StudioAnimation '{"op":"show","file":"win.glb","animation":"die","out":"die.png"}')" "studio part: ok"; file "animation picture" die.png
has "animation: unknown name" "$(t StudioAnimation '{"op":"show","file":"win.glb","animation":"dance","out":"d.png"}')" "no such animation"
has "animation: a box is not a person" "$(t StudioAnimation '{"op":"add","file":"oak.glb","out":"p2"}')" "DEFECT: "

mkdir godot; printf 'config_version=5\n[application]\nconfig/name="t"\nrun/main_scene="res://main.tscn"\n' > godot/project.godot; printf '[gd_scene format=3]\n\n[node name="Main" type="Node3D"]\n' > godot/main.tscn
has "export to godot" "$(t StudioExport '{"engine":"godot","project":"godot","file":"win.glb","name":"glass"}')" "scene: "
has "place in a scene" "$(t StudioScene '{"project":"godot","scene":"main.tscn","file":"win.glb","name":"glass","at":"2,0,-3"}')" "studio import: "; has "the scene has it" "$(cat godot/main.tscn)" "glass"
has "export: not a project" "$(mkdir -p empty; t StudioExport '{"engine":"unreal","project":"empty","file":"win.glb"}')" "error:"
has "export: other engine" "$(t StudioExport '{"engine":"other","project":"godot","file":"win.glb"}')" "error: engine must be godot or unreal"
has "export: whole game says no" "$(t StudioExport '{"engine":"godot","project":"godot","file":"empty"}')" "not available:"

has "level" "$(t StudioMechanics '{"kind":"level","game":{"kind":"caves"},"out":"level.json"}')" "studio part: ok"; file "level file" level.json
has "mechanics" "$(t StudioMechanics '{"kind":"mechanics","game":{"kind":"rooms"},"out":"m.js"}')" "studio part: ok"
has "mechanics project" "$(t StudioMechanics '{"kind":"project","game":{"kind":"caves"},"engine":"godot","out":"rpg"}')" "game new: created"; file "mechanics project file" rpg/project.godot
has "mechanics: bad game" "$(t StudioMechanics '{"kind":"level","game":{"kind":"zzz"},"out":"z.json"}')" "next: "

"$K" studio make g --game '{"kind":"arena","levels":1}' >/dev/null 2>&1
has "test a studio game" "$(t StudioTest '{"folder":"g"}')" "level 1: can be won"
has "test: no folder" "$(t StudioTest '{"folder":"nope"}')" "is not a folder"

# lugares: a colisao, os modelos do usuario e as recusas
o=$(t StudioWorld '{"kind":"house","seed":3,"px":64,"models":{"bed":"win.glb"},"out":"home.glb"}'); has "world" "$o" "studio part: ok"; file "world file" home.glb; has "world: the user models are named" "$o" "your models:"; has "world: collision is in the file" "$(grep -ac '"colliders":\[' home.glb)" "1"
has "world: missing model" "$(t StudioWorld '{"kind":"house","models":{"bed":"nope.glb"},"out":"h2.glb"}')" "error:"; none "world: nothing written" h2.glb
o=$(t StudioEra '{"kind":"cottage","era":"medieval","seed":3,"px":64,"out":"cot.glb"}'); has "era" "$o" "studio part: ok"; file "era file" cot.glb
has "era: another age" "$(t StudioEra '{"kind":"realm","era":"roman","out":"r1.glb"}')" "error:"; none "era: nothing written" r1.glb; has "era: too small" "$(t StudioEra '{"kind":"realm","size":[50,0,50],"out":"r1.glb"}')" "size"
has "city: missing map" "$(t StudioCity '{"map":"nope.osm","out":"c1.glb"}')" "error:"; none "city: nothing written" c1.glb
has "city: wrong op" "$(t StudioCity '{"op":"steal","place":"x","out":"c1"}')" "error: op"; has "city: fetch without a place" "$(t StudioCity '{"op":"fetch","out":"c1"}')" "place is missing"; none "city: no folder" c1
has "city: no place" "$(t StudioCity '{"out":"c1.glb"}')" "error:"; none "city: nothing written without a place" c1.glb
has "world: unknown thing" "$(t StudioWorld '{"kind":"house","models":{"dragon":"win.glb"},"out":"h2.glb"}')" "next:"

# movimento: o boneco de teste do proprio modulo serve de bicho com esqueleto
"$K" studio part dog_rig dog.glb '{"clips":["idle"]}' >/dev/null 2>&1
o=$(t StudioMotion '{"op":"animate","file":"dog.glb","clips":["walk","trot"],"out":"dog2.glb"}'); has "motion" "$o" "studio part: ok"; has "motion: what it is" "$o" "dog skeleton"; has "motion: feet and skin" "$o" "no foot slides"; file "motion file" dog2.glb
has "motion: seen" "$(t StudioAnimation '{"op":"show","file":"dog2.glb","animation":"trot","out":"trot.png"}')" "studio part: ok"
has "motion: no skeleton" "$(t StudioMotion '{"op":"animate","file":"oak.glb","out":"x3.glb"}')" "has no skeleton"; none "motion: nothing written" x3.glb
has "motion: a dog does not fly" "$(t StudioMotion '{"op":"animate","file":"dog.glb","clips":["fly"],"out":"x3.glb"}')" "use names from: idle, walk, trot"
o=$(t StudioMotion '{"op":"walk","file":"home.glb","to":["0,40,0"],"out":"map.png"}'); has "walk" "$o" "m2 of floor reached"; has "walk: a place in the air" "$o" "NOT reached"; file "walk map" map.png

# classe e tecnica por parte; a importacao mantem a escolha
P=$(t StudioParts '{"op":"list","file":"oak.glb"}' | sed -n '1s/ .*//p'); cp oak.glb c.glb
has "parts: set" "$(t StudioParts "{\"op\":\"set\",\"file\":\"c.glb\",\"part\":\"$P\",\"class\":\"fur\"}")" "class fur, technique curves + clusters"
t StudioModel '{"file":"c.glb","name":"c","out":"parts","lods":1}' >/dev/null; has "parts: the import keeps them" "$(t StudioParts '{"op":"list","file":"parts/c.glb"}')" "class fur, technique curves + clusters"
has "parts: nothing to set" "$(t StudioParts '{"op":"set","file":"c.glb","part":"x"}')" "error: give class, technique or also"
has "techniques" "$(t StudioParts '{"op":"techniques"}')" "splats (G)"

# comparar: a mesma camera contra outra; a referencia e a propria previa
t StudioRender '{"file":"skin.glb","views":[[30,10]],"plain":true,"tile":256,"out":"ref.png"}' >/dev/null; t StudioRender '{"file":"skin.glb","views":[[120,10]],"plain":true,"tile":256,"out":"other.png"}' >/dev/null
o=$(t StudioCompare '{"reference":"ref.png","a":"other.png","b":"clusters","file":"skin.glb","camera":[30,10],"out":"cmp"}'); has "compare: the equal one wins" "$o" "result: b (clusters) is closer"; has "compare: equal is 1" "$o" "b = clusters: similarity 1.0000"; file "compare: picture" cmp/compare.png
has "compare: nobody draws it" "$(KATANA_MODULES=-studio_tech t StudioCompare '{"reference":"ref.png","a":"clusters","b":"splats","file":"skin.glb","camera":[30,10],"out":"cmp2"}')" "not available: nothing in this katana draws splats"
has "compare: sizes" "$(t StudioCompare '{"reference":"ref.png","a":"win.png","b":"other.png","out":"cmp3"}')" "same size and framing"

# o que ainda nao existe diz isso e nao grava nada (deixa de valer para a tecnica que ganhar implementacao)
no() { n=$1; f=$2; shift 2; o=$(KATANA_MODULES=-studio_tech t "$n" "$1"); has "$n says no" "$o" "not available:"; none "$n writes nothing" "$f"; }
H=$(t StudioParts '{"op":"techniques"}')
for x in Clusters:clusters Displacement:displacement Curves:curves Layers:layers Cloth:cloth; do case $H in *"${x#*:} ("*"Not available yet"*) no "Studio${x%%:*}" "x_${x#*:}.glb" "{\"file\":\"win.glb\",\"part\":\"#1\",\"out\":\"x_${x#*:}.glb\"}" ;; esac; done
no StudioSplats sp.bin '{"photos":"empty","out":"sp.bin"}'; no StudioVolume v.bin '{"look":"fog","out":"v.bin"}'; no StudioParticles pa.bin '{"look":"rain","out":"pa.bin"}'
no StudioLight li.json '{"light":"sunset","out":"li.json"}'
has "hair: a pane of glass has no head" "$(t StudioHair '{"file":"win.glb","style":"long","out":"hair.kgroom"}')" "error: no head was found"; none "hair writes nothing" hair.kgroom
has "hair: out" "$(t StudioHair '{"file":"win.glb","out":"hair.glb"}')" "ending in .kgroom"
has "hair off" "$(KATANA_MODULES=-studio_gpu t StudioHair '{"file":"win.glb","out":"hair.kgroom"}')" "not available:"

# gerar pronto (a pessoa inteira esta em tools/gentest/person.sh)
o=$(KATANA_MODULES=-body t StudioCharacter '{"description":"a tall woman","out":"hero"}'); has "character says no without the body module" "$o" "not available:"; none "character writes nothing" hero/hero.glb
has "character: role" "$(t StudioCharacter '{"role":"best","out":"hero"}')" "use main, medium or distant"
has "generate: needs a model" "$(t StudioGenerate '{"kind":"vehicle","description":"a red car","model":"","out":"car"}')" "not available:"
o=$(t StudioGenerate '{"kind":"object","model":"skin.glb","out":"chest","relief":512}'); has "generate an object" "$o" "studio generate: "; has "generate: what is missing is said" "$o" "pending: techniques"; file "generate file" chest/chest.glb; file "generate picture" chest/chest_sheet.png
has "generate: class kept" "$(t StudioParts '{"op":"list","file":"chest/chest.glb"}')" "class leather"
has "generate: pictures module off" "$(KATANA_MODULES=-studio_view t StudioGenerate '{"kind":"object","model":"win.glb","out":"c2","relief":0}')" "pending: pictures"
has "character style: missing photo" "$(t StudioCharacter '{"op":"style","photo":"nope.jpg","out":"s.json"}')" "error:"

# veiculo do zero, sem modelo 3D
o=$(t StudioVehicle '{"body":"hatch","color":"red","decal":"flames","texture":512,"lods":1,"pictures":[],"wings":2,"out":"car"}'); has "vehicle" "$o" "studio vehicle: ok"; has "vehicle: paint without overlap" "$o" "uv: no overlap"; has "vehicle: unknown key is said" "$o" "ignored, not a parameter: wings"
file "vehicle file" car/hatch.glb; file "vehicle copy" car/hatch_lod1.glb; file "vehicle collision" car/hatch_col.glb; o=$(t StudioParts '{"op":"list","file":"car/hatch.glb"}'); has "vehicle: valid file" "$o" "class paint, technique"; case $o in *"guessed from the name"*) has "vehicle: every class is written" "guessed" "none guessed" ;; *) has "vehicle: every class is written" "$o" "class" ;; esac
has "vehicle: body" "$(t StudioVehicle '{"body":"boat","out":"car2"}')" "sedan, hatch, sport, pickup or wedge"; has "vehicle: color" "$(t StudioVehicle '{"color":"blurple","out":"car2"}')" "is not a color"; has "vehicle: size" "$(t StudioVehicle '{"length":20,"out":"car2"}')" "a number from"; none "vehicle writes nothing on error" car2

# parte desligada
has "part off: its tool refuses" "$(KATANA_MODULES=-studio_audio t StudioSound '{"kind":"music","out":"a.wav"}')" "turned off the module studio_audio"
has "mechanics off" "$(KATANA_MODULES=-studio_mechanics t StudioMechanics '{"kind":"level","game":{},"out":"l2.json"}')" "error: no part that is on makes"
echo "studio tools: $N checks, $F failures"
[ "$F" -eq 0 ]
