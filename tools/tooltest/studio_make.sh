#!/bin/bash
# StudioMake (docs/studio/make-object.md): o pedido em palavras, o objeto por codigo e o recurso de FiveM. As etapas
# com rede (imagem e 3D) nao rodam aqui: so se confere que avisam quando falta o modelo. Por padrao so compara texto
# (--plan); VISUAL=1 tambem faz o taco e instala no servidor (minutos). Uso: tools/tooltest/studio_make.sh [katana]
K=$(realpath "${1:-./katana}"); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT; cd "$T" || exit 1; export HOME=$T KATANA_MODELS=$T/none KATANA_MODULES=-studio_tech KATANA_LOG=$T/log; unset KATANA_FIVEM_RESOURCES; N=0; F=0
has() { N=$((N+1)); case "$2" in *"$3"*) ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; echo "$2" | head -12 | sed 's/^/     /' ;; esac; }
not() { N=$((N+1)); case "$2" in *"$3"*) F=$((F+1)); echo "FAIL $1: has [$3]" ;; esac; }
yes() { N=$((N+1)); if ! eval "$2"; then F=$((F+1)); echo "FAIL $1"; fi; }
t() { "$K" tool "$1" "$2" 2>/dev/null </dev/null; }
p() { "$K" studio make-object "$@" --plan 2>&1; }

# palavras
o=$(p "faça um taco de beisebol e exporte para o FiveM"); has "bat" "$o" "object: baseball bat"; has "bat: class" "$o" "class: bat"; has "bat: by code" "$o" "made: by code"; has "bat: fivem" "$o" "fivem: yes"; has "bat: folder" "$o" "objects/taco_de_beisebol"
has "no cedilla" "$(p "faca um taco de basebol")" "class: bat"; has "a knife is a knife" "$(p "faça uma faca de cozinha")" "class: knife"; has "english" "$(p "a black baseball bat with red tape")" "made: by code"
o=$(p "taco de beisebol com pregos e purpurina"); has "detail goes to the picture" "$o" "from a drawn picture"; has "detail is translated" "$o" "object: baseball bat, with nails and purpurina"; has "unknown word is named" "$o" "only in the picture: purpurina"
o=$(p "cadeira vermelha de madeira"); has "chair" "$o" "object: red wooden chair"; has "chair: class" "$o" "class: chair"
has "size in words" "$(p "poste de luz de 5 metros de altura")" "size: 5 m"; has "size as option" "$(p "lustre de cristal" --size 80cm)" "size: 0.8 m"; has "unknown needs a size" "$(p "lustre de cristal")" "real size of \"lustre de cristal\" is not known"
has "look" "$(p "lustre de cristal" --size 0.8 --look "crystal chandelier")" "object: crystal chandelier"; has "car is forwarded" "$(p "um carro preto com chamas")" "forwarded to: katana studio vehicle"; has "toy car is not a car" "$(p "carro de brinquedo")" "class: toy"
has "person" "$(p "um homem de terno")" "StudioCharacter"; has "house" "$(p "uma casa")" "StudioWorld"; has "empty" "$(p "exporte para o fivem")" "does not say what to make"; has "bad way" "$(p "cadeira" --way code)" "is not possible for this object"; has "bad size" "$(p "cadeira" --size big)" "is not a size"
has "tool: empty" "$(t StudioMake '{}')" "request is missing"; has "no image model" "$(t StudioMake '{"request":"cadeira de madeira"}')" "is not on this machine"; has "missing photo" "$(t StudioMake '{"request":"cadeira","photo":"nope.png"}')" "cannot read the photo nope.png"
has "exporter off costs nothing" "$(KATANA_MODULES=-studio_fivem,-studio_tech t StudioMake '{"request":"taco de beisebol","fivem":true}')" "katana module on studio_fivem"; yes "nothing written" '[ ! -e objects/taco_de_beisebol/taco_de_beisebol.glb ]'

has "two colors" "$(p "tenis de corrida branco e azul")" "object: white and blue running shoe"; has "two colors in the detail" "$(p "caneca com listras vermelhas e pretas")" "red and black"

# coisas de usar: por codigo, com as partes que se mexem e os encaixes
for q in "uma moto vermelha" "bicicleta" "skate" "bola de futebol" "bola de volei" "bola de basquete" "saco de pancada" "corda de pular" "banco de supino" "barra fixa" "esteira" "rede de volei" "trave de futebol"; do has "by code: $q" "$(p "$q")" "made: by code"; done
has "a motorcycle for the game drives" "$(p "uma moto" --fivem)" "from a drawn picture"; has "a motorcycle with a detail" "$(p "moto com sidecar")" "from a drawn picture"; has "a park bench is another bench" "$(p "banco de praca")" "object: park bench"

# o que nao da para fazer e dito, sem acusar o que da
has "motion" "$(p "caixote de madeira que abre")" "NOT DONE (tell the user): parts that move"; has "motion keeps the code" "$(p "caixote de madeira que abre")" "made: by code"; has "light" "$(p "espada que brilha")" "light of its own"
has "two" "$(p "dois tacos de beisebol")" "more than one object"; has "shoots" "$(p "um arco que atira")" "behaviour"; has "text" "$(p "caneca com meu nome escrito")" "readable text"
for q in "taco de beisebol" "cadeira de tres pernas" "caixa de som" "espada de liga de metal" "capacete com acessorios"; do not "nothing refused: $q" "$(p "$q")" "NOT DONE"; done; has "three legs" "$(p "cadeira de tres pernas")" "three"

# o taco inteiro, ate o servidor
if [ "${VISUAL:-}" = 1 ]; then
mkdir -p srv/resources .katana; echo "fivem-resources=$T/srv" > .katana/katana.cfg
o=$(t StudioMake '{"request":"faça um taco de beisebol e exporte para o FiveM"}'); has "made" "$o" "studio make-object: ok"; has "ensure" "$o" "ensure taco_de_beisebol"; has "chat" "$o" "/taco_de_beisebol puts one in front"; has "not a weapon, said" "$o" "not a weapon that hits"; not "progress stays out" "$o" "[1/"; not "no defect" "$o" "DEFECT"
yes "installed" '"$K" studio fivem check "srv/resources/[katana]/taco_de_beisebol" >/dev/null 2>&1'; yes "real length" '"$K" studio import check objects/taco_de_beisebol/taco_de_beisebol.glb 2>&1 | grep -q "0\.8[45]"'
o=$("$K" studio make-object "um taco de beisebol pro fivem" 2>&1); has "again: shape kept" "$o" "shape: kept"; has "again: finish kept" "$o" "finish: kept"
rm -f objects/taco_de_beisebol/taco_de_beisebol.glb; o=$("$K" studio make-object "taco de beisebol" 2>&1); has "resumes at the finish" "$o" "finish: size"; has "resumes after the shape" "$o" "shape: kept"
has "another request keeps the first" "$(p "taco de beisebol azul")" "objects/taco_de_beisebol_2"
fi
echo "$((N-F)) of $N"; [ $F = 0 ]
