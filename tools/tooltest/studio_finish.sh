#!/bin/sh
# katana studio finish sem modelo (docs/studio/finish.md): um objeto pequeno feito aqui passa por tudo e e lido de volta.
# Uso: sh tools/tooltest/studio_finish.sh ./katana
K=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
export KATANA_LOG=${KATANA_LOG:-$(mktemp)}
T=$(mktemp -d) || exit 1
trap 'rm -rf "${T:?}"' EXIT
cd "$T" || exit 1
export HOME="$T/home"; mkdir -p "$HOME"
N=0; F=0
has() { N=$((N+1)); case $2 in *"$3"*) echo "ok   $1" ;; *) F=$((F+1)); echo "FAIL $1: wanted [$3] in:"; printf '%s\n' "$2" | sed 's/^/     /' ;; esac; }
file() { N=$((N+1)); if [ -s "$2" ]; then echo "ok   $1"; else F=$((F+1)); echo "FAIL $1: $2 was not written"; fi; }
t() { "$K" tool "$1" "$2" 2>/dev/null </dev/null; }

"$K" studio part chest c.glb '{"height":1}' >/dev/null 2>&1; file "source" c.glb
o=$(t StudioFinish '{"file":"c.glb","class":"crate","out":"parts","name":"chest","texture":256,"tris":300}')
has "finish" "$o" "studio finish: "; has "scale" "$o" "in metres"; has "uv" "$o" "no overlap"; has "collision" "$o" "convex solids"
for f in chest.glb chest_col.glb chest.png; do file "$f" "parts/$f"; done
has "read back" "$("$K" studio import check parts/chest.glb)" "studio import check:"
o=$(t StudioFinish '{"file":"c.glb","class":"table","out":"p2","name":"t","texture":256,"mesh":"shell","size":0.5,"axis":"height"}'); has "new surface" "$o" "new closed surface"; has "size asked" "$o" "0.500 high"; has "closed" "$o" "0 open edges, closed"
o=$(t StudioFinish '{"file":"c.glb","class":"sedan","out":"p3","name":"t","texture":256}'); has "a chest is not a car" "$o" "DEFECT: wheels were not separated"
has "unknown class" "$(t StudioFinish '{"file":"c.glb","class":"dragonfruit","out":"p4"}')" "is not a class"
has "missing file" "$(t StudioFinish '{"file":"nope.glb","class":"chair","out":"p4"}')" "error: cannot read nope.glb"
has "class is needed" "$(t StudioFinish '{"file":"c.glb","out":"p4"}')" "error: class is missing"
has "bad option" "$("$K" studio finish c.glb -o p5 --pivot nose 2>&1)" "error: --pivot takes one of"
has "off" "$(KATANA_MODULES=-studio_finish t StudioFinish '{"file":"c.glb","class":"crate","out":"p6"}' 2>&1; KATANA_MODULES=-studio_finish "$K" module 2>&1)" "studio_finish"
echo "$((N-F)) of $N"; [ $F = 0 ]
