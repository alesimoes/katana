#!/bin/bash
# StudioVehicle de um pedido so: palavras em portugues e ingles, recurso de FiveM, instalacao no servidor. Sem modelo de linguagem.
# Por padrao so compara texto (--plan e erros). VISUAL=1 tambem gera os carros, a casa e o objeto e instala no servidor;
# ALL=1: as cinco carrocerias com a qualidade de verdade (minutos). Uso: tools/tooltest/studio_vehicle.sh [katana]
K=$(realpath "${1:-./katana}"); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; cd "$T" || exit 1; export HOME=$T; unset KATANA_FIVEM_RESOURCES; N=0; F=0
has() { N=$((N+1)); case "$2" in *"$3"*) ;; *) F=$((F+1)); echo "FAIL $1"; echo "$2" | head -12 | sed 's/^/     /' ;; esac; }
not() { N=$((N+1)); case "$2" in *"$3"*) F=$((F+1)); echo "FAIL $1: has $3" ;; esac; }
yes() { N=$((N+1)); if ! eval "$2"; then F=$((F+1)); echo "FAIL $1"; fi; }
t() { "$K" tool "$1" "$2" 2>&1; }
p() { "$K" studio vehicle "$1" --plan 2>&1; }

# palavras
o=$(p "crie um carro preto com chamas e gere no FiveM"); has "pt: color" "$o" '"color":"black"'; has "pt: decal" "$o" '"decal":"flames"'; has "pt: fivem" "$o" "fivem: yes"; has "pt: name" "$o" "name: sedan_black_flames"; has "pt: texture" "$o" '"texture":2048'; not "pt: nothing odd" "$o" "not understood"
o=$(p "Picape VERMELHA fosca com faixas brancas, rodas pretas e bancos de couro marrom"); has "pt: pickup" "$o" '"body":"pickup"'; has "pt: red" "$o" '"color":"red"'; has "pt: matte" "$o" '"finish":"matte"'; has "pt: stripes" "$o" '"decal":"stripes"'; has "pt: stripe color" "$o" '"decal_colors":["white"]'; has "pt: wheels" "$o" '"wheel_color":"black"'; has "pt: seats" "$o" '"interior_color":"brown"'; has "pt: no fivem" "$o" "fivem: no"
o=$(p "um sedã azul escuro sem chamas, 2 portas"); has "pt: accent" "$o" '"body":"sedan"'; has "pt: dark" "$o" '"color":"dark blue"'; has "pt: no flames" "$o" '"decal":"none"'; has "pt: doors" "$o" '"doors":2'
o=$(p "esportivo amarelo com chamas laranja e vermelhas"); has "pt: sport" "$o" '"body":"sport"'; has "pt: two flame colors" "$o" '"decal_colors":["orange","red"]'; has "pt: yellow" "$o" '"color":"yellow"'
o=$(p "picape angular prata chamada Trovão"); has "pt: wedge" "$o" '"body":"wedge"'; has "pt: named" "$o" "name: trovao"
o=$(p "carro preto e branco"); has "pt: two colors" "$o" '"decal":"two_tone"'; has "pt: second color" "$o" '"color2":"white"'
o=$(p "carro com chamas na cor preta e vidros escuros"); has "pt: color word" "$o" '"color":"black"'; not "pt: flames keep theirs" "$o" "decal_colors"; has "pt: tint" "$o" '"tint":0.85'
o=$(p "make a black car with orange flames and red wheels in FiveM"); has "en: color" "$o" '"color":"black"'; has "en: flames" "$o" '"decal_colors":["orange"]'; has "en: wheels" "$o" '"wheel_color":"red"'; has "en: fivem" "$o" "fivem: yes"
o=$(p "a matte dark green pickup truck with white stripes"); has "en: dark" "$o" '"color":"dark green"'; has "en: matte" "$o" '"finish":"matte"'; has "en: pickup" "$o" '"body":"pickup"'
o=$(p "carro preto com caveira"); has "said when not understood" "$o" "not understood: caveira"
has "color of a part it cannot paint" "$(p "carro preto com teto branco")" "not understood: color of teto"
o=$(p "um SUV branco"); has "no such body" "$o" "is not a body this makes"
o=$("$K" studio vehicle '{"request":"carro azul","color":"preto fosco","body":"picape","decal":"chamas","decal_colors":"laranja, amarelo","fivem":"true"}' --plan 2>&1); has "key wins" "$o" '"color":"black"'; has "key: finish" "$o" '"finish":"matte"'; has "key: body" "$o" '"body":"pickup"'; has "key: decal" "$o" '"decal":"flames"'; has "key: colors" "$o" '"decal_colors":["orange","yellow"]'; has "key: fivem as text" "$o" "fivem: yes"
has "tool: empty" "$(t StudioVehicle '{}')" "request is missing"; has "tool: bad color" "$(t StudioVehicle '{"color":"blurple","out":"x"}')" "is not a color"
has "off exporter costs nothing" "$(KATANA_MODULES=-studio_fivem t StudioVehicle '{"request":"carro preto","fivem":true}')" "katana module on studio_fivem"

# um pedido ate o servidor, com pouca qualidade para ser rapido
if [ "${VISUAL:-}" = 1 ] || [ "${ALL:-}" = 1 ]; then
Q='"lods":1,"pictures":[],"texture":512'; mkdir -p srv/resources/\[cars\]/sedan_black srv/resources/\[local\]; echo "fx_version 'cerulean'" > srv/resources/\[cars\]/sedan_black/fxmanifest.lua; echo 'ensure [katana]' > srv/server.cfg
o=$(t StudioVehicle "{\"request\":\"carro preto\",\"fivem\":true,$Q}"); has "no server: ready" "$o" "studio vehicle: ok"; has "no server: folder" "$o" "vehicles/sedan_black/fivem/sedan_black ("; has "no server: ensure" "$o" "ensure sedan_black "; has "no server: chat" "$o" "/sedan_black puts the player"; has "no server: how to configure" "$o" "fivem-resources="
yes "short answer" '[ $(wc -l <<<"$o") -le 12 ]'; yes "folder checks" '"$K" studio fivem check vehicles/sedan_black/fivem/sedan_black >/dev/null 2>&1'; yes "exact color" 'grep -q "SetVehicleCustomPrimaryColour(car, 17, 18, 20)" vehicles/sedan_black/fivem/sedan_black/names.lua'
mkdir -p .katana; echo "fivem-resources=$T/srv" > .katana/katana.cfg
o=$(t StudioVehicle "{\"request\":\"carro preto\",\"fivem\":true,$Q}"); has "server: other name" "$o" "it was kept, and this one is sedan_black_2"; has "server: installed" "$o" "srv/resources/[katana]/sedan_black_2 ("; has "server: cfg has it" "$o" "already starts it"; yes "server: foreign kept" '[ "$(cat srv/resources/\[cars\]/sedan_black/fxmanifest.lua)" = "fx_version '"'cerulean'"'" ]'; yes "server: installed resource checks" '"$K" studio fivem check "srv/resources/[katana]/sedan_black_2" >/dev/null 2>&1'
o=$(t StudioVehicle "{\"request\":\"carro preto\",\"fivem\":true,$Q}"); has "again: its own is replaced" "$o" "[katana]/sedan_black_2 ("
echo "-- mine" >> "srv/resources/[katana]/sedan_black_2/names.lua"; o=$(t StudioVehicle "{\"request\":\"carro preto\",\"fivem\":true,$Q}"); has "edited one is kept" "$o" "this one is sedan_black_3"; yes "edit is there" 'grep -q "^-- mine" "srv/resources/[katana]/sedan_black_2/names.lua"'
yes "nothing left behind" '[ -z "$(find srv vehicles -name "*.new" -o -name "*.old")" ]'
o=$(KATANA_FIVEM_RESOURCES=$T/none t StudioVehicle "{\"request\":\"hatch branco\",\"fivem\":true,$Q}"); has "missing server folder" "$o" "does not exist, so it was not installed"; has "missing server folder: still made" "$o" "studio vehicle: ok"

# casa e objeto, na mesma chamada
rm -f .katana/katana.cfg; o=$(t StudioWorld '{"kind":"house","size":[10,0,11],"seed":3,"px":64,"out":"home.glb","fivem":true}'); has "house" "$o" "studio ship: ok"; has "house: place" "$o" "chosen here and not seen in the game"; yes "house checks" '"$K" studio fivem check fivem/home >/dev/null 2>&1'
"$K" studio part crystal rock.glb '{"kind":"crystal"}' >/dev/null 2>&1; o=$(t StudioFinish '{"file":"rock.glb","class":"rock","out":"props","name":"pedra","fivem":true}'); has "prop" "$o" "studio ship: ok"; has "prop: chat" "$o" "/pedra puts one in front"

fi
if [ "${ALL:-}" = 1 ]; then for b in "sedã preto com chamas" "hatch branco com faixas vermelhas" "esportivo amarelo" "picape azul escuro" "picape angular preta com chamas"; do
    o=$(t StudioVehicle "{\"request\":\"$b\",\"fivem\":true,\"out\":\"${KEEP:-$T/all}/${b// /_}\"}"); echo "== $b"; echo "$o"; has "$b" "$o" "studio vehicle: ok"; not "$b: size" "$o" "above 16 MB"
done; fi
echo "studio vehicle: $N checks, $F failures"; [ $F = 0 ]
