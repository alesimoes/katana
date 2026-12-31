#!/bin/bash
# StudioHorse: o pedido em palavras, os andamentos em numeros e as recusas. So texto; MAKE=1 tambem faz um cavalo (e o cavaleiro, com RIDER=pessoa.glb).
# Uso: tools/tooltest/studio_horse.sh [katana]
K=$(realpath "${1:-./katana}"); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; RIDER=${RIDER:+$(realpath "$RIDER")}; cd "$T" || exit 1; export HOME=$T; N=0; F=0
has() { N=$((N+1)); case "$2" in *"$3"*) ;; *) F=$((F+1)); echo "FAIL $1: no \"$3\""; echo "$2" | head -6 | sed 's/^/     /' ;; esac; }
not() { N=$((N+1)); case "$2" in *"$3"*) F=$((F+1)); echo "FAIL $1: has $3" ;; esac; }
t() { "$K" tool StudioHorse "$1" 2>&1; }
p() { "$K" studio horse "$1" --plan 2>&1; }
o=$(p "cavalo preto de guerra com crina longa e manta vermelha"); has "pt: coat" "$o" "coat black"; has "pt: mane" "$o" "mane 0.46"; has "pt: saddle" "$o" "saddle war"; has "pt: cloth" "$o" "blanket 1"; has "pt: red cloth" "$o" "cloth 0.27 0.01"
o=$(p "pônei malhado sem sela"); has "pony" "$o" "height 1.22"; has "pinto" "$o" "coat pinto"; has "no saddle" "$o" "saddle none"
o=$(p "égua branca com sela preta, 1,65 m"); has "white" "$o" "coat white"; has "metres" "$o" "height 1.65"; has "black leather" "$o" "leather 0.01"; has "english" "$o" "saddle english"
o=$(p "brown horse with a blue blanket and western saddle"); has "en: coat" "$o" "coat chestnut"; has "en: western" "$o" "saddle western"; has "en: blue" "$o" "cloth 0.01 0.04"
o=$(p "cavalo com armadura"); has "armor" "$o" "armor 1"; has "armor brings a saddle" "$o" "saddle war"
o=$(p "cavalo azul com asas"); has "own color" "$o" "coat own"; has "says what it does not make" "$o" "not made: wings"
o=$("$K" studio horse '{"request":"cavalo preto","coat":"gray","height":170,"saddle":"none"}' --plan 2>&1); has "key wins" "$o" "coat gray"; has "centimetres" "$o" "height 1.70"
has "bad coat" "$("$K" studio horse '{"request":"cavalo","coat":"listrado"}' --plan 2>&1)" "is not known"; has "bad height" "$("$K" studio horse '{"request":"cavalo","height":5}' --plan 2>&1)" "error"
has "tool: empty" "$(t '{}')" "request is missing"; has "tool: no such rider" "$(t '{"request":"cavalo","rider":"none.glb"}')" "cannot read none.glb"
o=$("$K" studio horse check 2>&1); has "movements" "$o" "13 movements, 0 past the limits"; not "movements ok" "$o" "FAIL"
if [ -n "$MAKE" ]; then o=$("$K" studio horse "{\"request\":\"cavalo com sela\",\"texture\":512${RIDER:+,\"rider\":\"$RIDER\"}}" -o h 2>&1); has "made" "$o" "bones"; N=$((N+1)); [ -s h/horse.glb ] || { F=$((F+1)); echo "FAIL no file"; }; [ -z "$RIDER" ] || has "rider" "$o" "27 movements on this saddle"; echo "$o" | tail -5; fi
echo "studio_horse: $N checks, $F failed"; [ $F = 0 ]
