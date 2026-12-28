#!/bin/sh
# Uma pessoa pelo caminho inteiro, so com a descricao (precisa do Blender com MPFB; KATANA_BLENDER=/caminho). Uso: sh tools/gentest/person.sh ./katana <pasta> ["descricao"]
K=$1; D=$2; W=${3:-a 30-year-old woman with wavy brown hair}; F=0
[ -x "$K" ] && [ -n "$D" ] || { echo "uso: sh tools/gentest/person.sh ./katana <pasta> [descricao]" >&2; exit 2; }
o=$("$K" tool StudioCharacter "{\"description\":\"$W\",\"out\":\"$D\"}" 2>&1); printf '%s\n' "$o"; n=$(basename "$D")
for f in "$n.glb" "${n}_lod1.glb" "${n}_lod2.glb" "$n.kgroom" "${n}_portrait.png" "${n}_sheet.png"; do [ -s "$D/$f" ] || { echo "FAIL $f was not written"; F=1; }; done
"$K" studio glb "$D/$n.glb" || F=1
case $o in *"studio generate: ok"*) ;; *) echo "FAIL not ok"; F=1 ;; esac
t=$(printf '%s\n' "$o" | sed -n 's/^file: .*, \([0-9]*\) triangles.*/\1/p'); [ "${t:-0}" -ge 100000 ] && [ "$t" -le 200000 ] || { echo "FAIL $t triangles, wanted 100000 to 200000"; F=1; }
[ $F -eq 0 ] && echo "person: ok, look at the pictures"; exit $F
