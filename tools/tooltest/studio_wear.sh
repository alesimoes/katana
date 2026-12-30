#!/bin/bash
# Guarda-roupa (docs/body/wardrobe.md): palavras em portugues e ingles viram pecas, sem fazer nenhuma malha; com VISUAL=1 (dados do MakeHuman instalados,
# por tools/heavy.sh) tambem veste uma pessoa, guarda a peca e veste outra. Uso: tools/tooltest/studio_wear.sh [katana]
K=$(realpath "${1:-./katana}"); T=$(mktemp -d) || exit 1; trap 'rm -rf "${T:?}"' EXIT; cd "$T" || exit 1; export KATANA_WEAR=$T/wear KATANA_LOG=$T/log; N=0; F=0
has() { N=$((N+1)); case "$2" in *"$3"*) ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; echo "$2" | head -12 | sed 's/^/     /' ;; esac; }
not() { N=$((N+1)); case "$2" in *"$3"*) F=$((F+1)); echo "FAIL $1: has [$3]" ;; esac; }
yes() { N=$((N+1)); if ! eval "$2"; then F=$((F+1)); echo "FAIL $1"; fi; }
t() { "$K" tool "$1" "$2" 2>/dev/null </dev/null; }
w() { "$K" body wardrobe "$1" 2>&1; }

o=$(w "túnica medieval de lã marrom com capuz"); has "tunic" "$o" "tunic : tunic"; has "wool" "$o" "mat=wool dye=brown"; has "hood takes the cloth" "$o" "hood mat=wool dye=brown"; has "legs come along" "$o" "hose : hose"; not "medieval only qualifies" "$o" "belt : belt"
o=$(w "cota de malha"); has "mail" "$o" "mat=mail"; has "padding under it" "$o" "gambeson :"
o=$(w "armadura de placas"); for p in cuirass pauldrons armguards gauntlets greaves sabatons; do has "plate armor: $p" "$o" "$p :"; done
o=$(w "a strong man wearing a full suit of medieval plate armor"); has "a suit of armor" "$o" "cuirass :"; not "a suit of armor is no business suit" "$o" "coat :"; has "a suit is still one" "$(w "a dark gray suit")" "coat :"
o=$(w "vestido longo de seda vermelha sem manga"); has "dress" "$o" "mat=silk dye=red"; has "long" "$o" "hem=3"; not "no sleeves" "$o" "sleeve="
has "sneakers" "$(w "tênis branco")" "id=shoes05"; has "cap" "$(w "boné preto")" "dye=black limb=head"; has "english" "$(w "a black cap and white sneakers")" "sneakers :"; has "boots" "$(w "bota de couro")" "limb=shin"; has "crown" "$(w "coroa")" "mat=gold"
o=$(w "camisa de linho, calça de lã e cinto"); has "list 1" "$o" "undershirt :"; has "list 2" "$o" "breeches :"; has "list 3" "$o" "belt :"
has "two colors" "$(w "vestido azul com bordado dourado")" "dye=blue dye2=gold"; has "the last one wins" "$(w "bone preto, chapeu marrom")" "hat :"; not "one hat" "$(w "bone preto, chapeu marrom")" "cap :"
has "unknown" "$(w "xyzzy")" "no known piece"
mkdir -p wear; echo "sash_demo : faixa ninja|ninja sash : + layer=6 : shell limb=torso from=-.05 to=.16 gap=.3 mat=silk dye=black" > wear/mine.wear
has "own piece" "$(w "faixa ninja vermelha")" "mat=silk dye=red"; echo "bad : bad : t : cloth nope=1" > wear/mine.wear; has "own piece with a mistake" "$(w "bad")" "is not a setting of a piece"; rm -r wear
has "tool: empty" "$(t StudioWear '{}')" "request is missing"; has "tool: list" "$(t StudioWear '{"op":"list"}')" "hauberk"; has "tool: not ours" "$(t StudioWear '{"request":"coroa","on":"nope.glb"}')" "not a person made by this katana"
if [ "${VISUAL:-}" = 1 ]; then
  "$K" body make '{"kind":"human","sex":"male","age":30,"seed":3,"outfit":"casual","clothes":"tunica verde com cinto"}' a.glb 200000 > a.txt 2>&1; has "dressed" "$(cat a.txt)" "check: OK"
  o=$("$K" studio wear "tunica verde, bota de couro" --person "homem de 40 anos forte" -o p --role distant --save piece.glb 2>&1); has "person" "$o" "saved piece"; yes "piece" '[ -s piece.glb ]'
  o=$("$K" studio wear piece.glb --person "mulher baixa de 60 anos" -o r --role distant 2>&1); has "another body" "$o" "tunic"; yes "file" '[ -s r/r.glb ]'
  o=$("$K" studio wear "coroa, capa azul com bordado dourado, cota de malha, luvas" --on p/p.glb -o p2 --role distant 2>&1); has "added" "$o" "crown"; has "kept" "$o" "tunic"; has "valid with many pieces" "$("$K" studio glb p2/p2.glb 2>&1)" "ok"; not "no defect" "$o" "DEFECT: the file"
fi
echo "$((N-F)) of $N"; [ $F = 0 ]
