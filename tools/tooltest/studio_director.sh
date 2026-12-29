#!/bin/sh
# O projeto de jogo pelas ferramentas que o modelo chama (docs/studio/director.md), sem modelo. As regras em si: tools/directortest/run.sh
# Com Godot na maquina (KATANA_GODOT), o jogo montado e jogado do comeco ao fim. Uso: sh tools/tooltest/studio_director.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
cd "$T" || exit 1
export HOME="$T/home"; mkdir -p "$HOME"
N=0; F=0
has() { N=$((N+1)); case $2 in *"$3"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; esac; }
t() { "$K" tool "$1" "$2" 2>/dev/null </dev/null; }

o=$("$K" module show studio_director); for n in GameProject GameThing GameChapter GameMission; do has "$n is registered" "$o" "$n"; done
has "skill" "$(t Skill '{"skill":"game-project"}')" "GameThing"
has "no op" "$(t GameProject '{}')" "next: GameProject(op=\"new\""
has "no project" "$(t GameProject '{"op":"show"}')" "next: GameProject(op=\"new\""
has "new names its folder" "$(t GameProject '{"op":"new","title":"Ruas de Pedra","about":"Uma filha procura o pai.","language":"pt"}')" "in ruas_de_pedra"
has "folder is found alone" "$(t GameThing '{"type":"place","name":"Centro","kind":"city"}')" "created place centro"
has "quotes and accents" "$(t GameThing '{"type":"character","name":"Lia d'"'"'Ávila","look":"mulher de 25 anos"}')" "role player"
t GameThing '{"type":"character","name":"Zé","look":"homem de 60 anos"}' >/dev/null; t GameThing '{"type":"vehicle","name":"Fusca","look":"hatch azul"}' >/dev/null; t GameThing '{"type":"item","name":"Foto"}' >/dev/null
has "wrong type" "$(t GameThing '{"type":"mission","name":"x"}')" "GameMission"
has "chapter" "$(t GameChapter '{"title":"A chegada","when":"1998","hour":17,"weather":"rain"}')" "created chapter a_chegada"
has "mission" "$(t GameMission '{"title":"O começo","steps":[{"do":"talk","to":"Zé","say":["Zé: Seu pai passou aqui."]},{"do":"get","item":"Foto"},{"do":"drive","vehicle":"Fusca","to":"Zé"}]}')" "created mission o_comeco, chapter a_chegada, 3 step(s)"
has "mission with a mistake" "$(t GameMission '{"title":"Outra","steps":[{"do":"talk","to":"Zeca"}]}')" "still open"
has "remove" "$(t GameMission '{"title":"Outra","remove":true}')" "removed mission outra"
has "show one" "$(t GameProject '{"op":"show","only":"Fusca"}')" "hatch azul"
has "check" "$(t GameProject '{"op":"check"}')" "project check: ok"
o=$(t GameProject '{"op":"build"}'); case $o in *"NOT PLAYED"*) echo "skip the played game: no Godot" ;; *) has "built and played to the end" "$o" "project build: ok"; has "every mission" "$o" "1 of 1 missions played" ;; esac
has "fivem" "$(t GameProject '{"op":"fivem"}')" "project fivem: ok"
has "off" "$(KATANA_MODULES=-studio_director "$K" tool GameProject '{"op":"show"}' 2>&1)" "studio_director"
echo "$((N-F)) of $N"; [ $F = 0 ]
