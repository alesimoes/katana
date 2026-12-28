#!/bin/bash
# modulo studio_fivem: recurso de FiveM a partir de um .glb feito aqui mesmo. Sem modelo de linguagem, sem Blender, sem placa. Uso: tools/tooltest/fivem.sh [katana]
K=$(realpath "${1:-./katana}"); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; cd "$T" || exit 1; bad=0; n=0; export HOME=$T
ok() { n=$((n+1)); if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; bad=$((bad+1)); fi; }
python3 - <<'P'
import json, struct
def glb(path, skip=(), flip=1, scale=1):
    v = [(x*.5*scale, y*.5*scale, z*2.5*scale) for x in (-1, 1) for y in (0, 1) for z in (-1, 1)]; f = [0,1,3,0,3,2,4,6,7,4,7,5]
    b = b"".join(struct.pack("<3f", *p) for p in v) + struct.pack("<12H", *f)
    at = {"chassis": (0,0,0), "wheel_lf": (-.8,.4,-1.8), "wheel_rf": (.8,.4,-1.8), "wheel_lr": (-.8,.4,1.8), "wheel_rr": (.8,.4,1.8)}
    N = [{"name": k, "translation": [p[0], p[1], p[2]*flip]} for k, p in at.items() if k not in skip]; m = len(N)
    for i in range(m): N[i].setdefault("children", []).append(m+i); N.append({"name": N[i]["name"]+"_mesh", "mesh": 0})
    j = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": list(range(m))}], "nodes": N, "materials": [{"name": "paint"}], "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "indices": 1, "material": 0}]}],
      "accessors": [{"bufferView": 0, "componentType": 5126, "count": 8, "type": "VEC3", "min": list(v[0]), "max": list(v[7])}, {"bufferView": 1, "componentType": 5123, "count": 12, "type": "SCALAR"}],
      "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 96}, {"buffer": 0, "byteOffset": 96, "byteLength": 24}], "buffers": [{"byteLength": len(b)}]}
    s = json.dumps(j).encode(); s += b" " * (-len(s) % 4)
    open(path, "wb").write(struct.pack("<3I", 0x46546C67, 2, 28+len(s)+len(b)) + struct.pack("<2I", len(s), 0x4E4F534A) + s + struct.pack("<2I", len(b), 0x004E4942) + b)
glb("car.glb"); glb("car_col.glb"); glb("nowheel.glb", ("wheel_rr",)); glb("nowheel_col.glb"); glb("back.glb", flip=-1); glb("back_col.glb"); glb("nocol.glb")
import os; os.mkdir("game"); os.mkdir("xml"); os.mkdir("g9")
r = lambda v: struct.pack("<4s3I", b"RSC7", v, 1 << 17, 1 << 17) + bytes(64)
for d, y in (("game", 162), ("g9", 171)): open(d+"/car.yft", "wb").write(r(y)); open(d+"/car_hi.yft", "wb").write(r(y)); open(d+"/car.ytd", "wb").write(r(13))
open("xml/car.yft", "w").write('<?xml version="1.0"?><Fragment/>'); open("xml/car.ytd", "wb").write(r(13))
P
F="$K studio fivem"
o=$($F make car.glb -o r1 --name car --label "Bob's car" 2>&1); c=$?
ok "without game files it is incomplete, code 3" '[ $c = 3 ] && grep -q INCOMPLETE <<<"$o"'
ok "metas are XML and agree" 'python3 -c "
import xml.etree.ElementTree as E
a=[E.parse(\"r1/data/%s.meta\"%f).getroot() for f in (\"vehicles\",\"handling\",\"carvariations\")]
assert a[0].find(\".//modelName\").text==a[0].find(\".//handlingId\").text==a[1].find(\".//handlingName\").text==a[2].find(\".//modelName\").text==\"car\""'
ok "label is escaped" 'grep -qF "Bob\\'"'"'s car" r1/names.lua'
ok "check of the incomplete folder fails" '! $F check r1 >/dev/null 2>&1'
o=$($F make car.glb -o r2 --name car --stream game 2>&1); c=$?; ok "with game files it is ready" '[ $c = 0 ] && cmp -s game/car.yft r2/stream/car.yft'
ok "check of the ready folder passes" '$F check r2 >/dev/null 2>&1'
sed -i "s/<handlingName>car/<handlingName>other/" r2/data/handling.meta; ok "metas about different names" '! $F check r2 >/dev/null 2>&1'
ok "XML renamed as game file" '$F make car.glb -o r3 --name car --stream xml 2>&1 | grep -q "still XML"'
ok "file of the other edition" '$F make car.glb -o r4 --name car --stream g9 2>&1 | grep -q "Enhanced"'
o=$($F make nowheel.glb -o r5 --name car 2>&1); c=$?; ok "missing wheel writes nothing" '[ $c = 1 ] && [ ! -e r5 ] && grep -q "wheel_rr is missing" <<<"$o"'
ok "backwards" '$F check back.glb 2>&1 | grep -q backwards'
ok "no collision" '$F check nocol.glb 2>&1 | grep -q "no collision model"'
$F make car.glb -o r6 --name car --kind prop >/dev/null 2>&1; c=$?; ok "prop is not available" '[ $c = 3 ] && [ ! -e r6 ]'
$F make car.glb -o r7 --name "../x" >/dev/null 2>&1; c=$?; ok "bad name" '[ $c = 2 ] && [ ! -e r7 ]'
ok "module off" '! KATANA_MODULES=-studio_fivem $F check car.glb 2>&1 | grep -q "studio fivem: ok"'
echo "fivem: $((n-bad))/$n"; [ $bad = 0 ]
