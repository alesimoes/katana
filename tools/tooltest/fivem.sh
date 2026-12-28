#!/bin/bash
# modulo studio_fivem: recurso de FiveM a partir de um .glb feito aqui mesmo. Sem modelo de linguagem, sem Blender, sem placa. Uso: tools/tooltest/fivem.sh [katana]
K=$(realpath "${1:-./katana}"); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; cd "$T" || exit 1; bad=0; n=0; export HOME=$T
ok() { n=$((n+1)); if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; bad=$((bad+1)); fi; }
python3 - <<'P'
import json, struct, zlib
def glb(path, skip=(), flip=1, scale=1, image=None, more={}):
    v = [(x*.5*scale, y*.5*scale, z*2.5*scale) for x in (-1, 1) for y in (0, 1) for z in (-1, 1)]; f = [0,1,3,0,3,2, 4,6,7,4,7,5, 0,4,5,0,5,1, 2,3,7,2,7,6, 0,2,6,0,6,4, 1,5,7,1,7,3]
    uv = [(p[2]/5+.5, p[1]) for p in v]; b = b"".join(struct.pack("<3f", *p) for p in v) + struct.pack("<36H", *f) + b"".join(struct.pack("<2f", *t) for t in uv)
    at = {"chassis": (0,0,0), "wheel_lf": (-.8,.4,-1.8), "wheel_rf": (.8,.4,-1.8), "wheel_lr": (-.8,.4,1.8), "wheel_rr": (.8,.4,1.8), "door_dside_f": (-.6,.5,-1), **more}
    N = [{"name": k, "translation": [p[0], p[1], p[2]*flip]} for k, p in at.items() if k not in skip]; m = len(N)
    for i in range(m): N[i].setdefault("children", []).append(m+i); N.append({"name": N[i]["name"]+"_mesh", "mesh": 0})
    j = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": list(range(m))}], "nodes": N, "materials": [{"name": "paint"}], "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 2}, "indices": 1, "material": 0}]}],
      "accessors": [{"bufferView": 0, "componentType": 5126, "count": 8, "type": "VEC3", "min": list(v[0]), "max": list(v[7])}, {"bufferView": 1, "componentType": 5123, "count": 36, "type": "SCALAR"}, {"bufferView": 2, "componentType": 5126, "count": 8, "type": "VEC2"}],
      "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 96}, {"buffer": 0, "byteOffset": 96, "byteLength": 72}, {"buffer": 0, "byteOffset": 168, "byteLength": 64}]}
    if image:
        w, h = image; raw = b"".join(b"\0" + bytes(c for x in range(w) for c in (255*x//w, 255*y//h, 90)) for y in range(h)); ck = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t+d))
        png = b"\x89PNG\r\n\x1a\n" + ck(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + ck(b"IDAT", zlib.compress(raw)) + ck(b"IEND", b""); j["bufferViews"].append({"buffer": 0, "byteOffset": len(b), "byteLength": len(png)})
        j["images"] = [{"name": "map", "mimeType": "image/png", "bufferView": 3}]; j["textures"] = [{"source": 0}]; j["materials"][0]["pbrMetallicRoughness"] = {"baseColorTexture": {"index": 0}}; b += png + b"\0" * (-len(png) % 4)
    j["buffers"] = [{"byteLength": len(b)}]
    s = json.dumps(j).encode(); s += b" " * (-len(s) % 4)
    open(path, "wb").write(struct.pack("<3I", 0x46546C67, 2, 28+len(s)+len(b)) + struct.pack("<2I", len(s), 0x4E4F534A) + s + struct.pack("<2I", len(b), 0x004E4942) + b)
glb("car.glb"); glb("car_lod1.glb"); glb("car_col.glb"); glb("nowheel.glb", ("wheel_rr",)); glb("nowheel_col.glb"); glb("back.glb", flip=-1); glb("back_col.glb"); glb("nocol.glb"); glb("box.glb", image=(100, 64)); glb("gate.glb", more={"boot": (0,.4,2)}); glb("gate_col.glb", more={"boot": (0,.4,2)})
P
F="$K studio fivem"
o=$($F make car.glb -o r1 --name car --label "Bob's car" 2>&1); c=$?
ok "vehicle is ready" '[ $c = 0 ] && [ -s r1/stream/car.yft ] && [ -s r1/stream/car_hi.yft ] && [ -s r1/stream/car.ytd ]'
ok "metas are XML and agree" 'python3 -c "
import xml.etree.ElementTree as E
a=[E.parse(\"r1/data/%s.meta\"%f).getroot() for f in (\"vehicles\",\"handling\",\"carvariations\")]
assert a[0].find(\".//modelName\").text==a[0].find(\".//handlingId\").text==a[1].find(\".//handlingName\").text==a[2].find(\".//modelName\").text==\"car\""'
ok "label is escaped" 'grep -qF "Bob\'"'"'s car" r1/names.lua'
ok "check of the folder passes" '$F check r1 >/dev/null 2>&1'
# outro leitor, sem nada do modulo: paginas, raiz, esqueleto e massa do arquivo
ok "read by another reader" 'python3 - r1/stream/car.yft <<"Q"
import struct, sys, zlib
b=open(sys.argv[1],"rb").read(); ver,fs,fg=struct.unpack("<3I",b[4:16]); assert b[:4]==b"RSC7" and ver==162 and fs>>28==10 and fg>>28==2
size=lambda f:(0x2000<<(f&15))*(((f>>4)&1)*16+((f>>5)&3)*8+((f>>7)&15)*4+((f>>11)&63)*2+((f>>17)&127)+((f>>24)&1)/2+((f>>25)&1)/4+((f>>26)&1)/8+((f>>27)&1)/16)
m=zlib.decompress(b[16:],-15); assert len(m)==size(fs)+size(fg)
u=lambda f,o:struct.unpack_from("<"+f,m,o)[0]; P=lambda o:u("Q",o)-0x50000000
d=P(0x30); sk=P(d+0x18); n=u("H",sk+0x5E); bo=P(sk+0x20); names=[]; tags=[]
for i in range(n): a=P(bo+80*i+0x38); names.append(m[a:m.index(b"\0",a)].decode()); tags.append(u("H",bo+80*i+0x44))
T=dict(zip(names,tags)); assert T["chassis"]==0 and T["wheel_lf"]==27922 and T["wheel_rf"]==26418 and T["wheel_lr"]==27902 and T["wheel_rr"]==26398 and T["door_dside_f"]==60963
ph=P(P(0xF0)+0x10); assert m[ph+0x11E]==6 and abs(sum(u("f",P(P(ph+0xD0)+8*i)+8) for i in range(6))-2200)<1
lf=names.index("wheel_lf"); assert [round(u("f",bo+80*lf+16+4*k),3) for k in range(3)]==[-.8,1.8,.4]
def H(s):
    h=0
    for c in s.lower().encode(): h=(h+c)&0xffffffff; h=(h+(h<<10))&0xffffffff; h^=h>>6
    h=(h+(h<<3))&0xffffffff; h^=h>>11; return (h+(h<<15))&0xffffffff
s=P(P(P(d+0x10)+0x10)); q=P(s); z=u("H",s+0x14); g={u("I",q+z+4*i):m[q+16*i+1] for i in range(m[s+0x10])}
assert [g[H(k)] for k in ("DiffuseSampler","DamageSampler","BoundRadius","matDiffuseColor")]==[0,2,162,167] and u("I",d+0x80)&1<<m[s+0x11] and u("I",0xBC+d)==0x7f800001
Q'
o=$($F open r1/stream/car.yft -o back2.glb 2>&1); c=$?; ok "back to a model" '[ $c = 0 ] && [ -s back2.glb ]'
ok "all the triangles, four wheels" 'python3 -c "
import struct,json
b=open(\"back2.glb\",\"rb\").read(); j=json.loads(b[20:20+struct.unpack(\"<I\",b[12:16])[0]]); t=lambda n:j[\"accessors\"][j[\"meshes\"][n[\"mesh\"]][\"primitives\"][0][\"indices\"]][\"count\"]//3
assert sum(map(t,j[\"nodes\"]))==72, sum(map(t,j[\"nodes\"]))"'
cp -r r1 r2; sed -i "s/<handlingName>car/<handlingName>other/" r2/data/handling.meta; ok "metas about different names" '! $F check r2 >/dev/null 2>&1'
cp -r r1 r3; python3 -c "
b=bytearray(open('r3/stream/car.yft','rb').read()); import zlib,struct; m=bytearray(zlib.decompress(bytes(b[16:]),-15)); struct.pack_into('<Q',m,0x30,0x5FFFFFF0); z=zlib.compressobj(9,8,-15); open('r3/stream/car.yft','wb').write(bytes(b[:16])+z.compress(bytes(m))+z.flush())"
ok "pointer outside the file" '$F check r3 2>&1 | grep -q "outside the file"'
cp -r r1 r8; python3 -c "
b=bytearray(open('r8/stream/car.yft','rb').read()); import zlib,struct; m=bytearray(zlib.decompress(bytes(b[16:]),-15)); struct.pack_into('<I',m,struct.unpack_from('<Q',m,0x30)[0]-0x50000000+0x80,0xFF00); z=zlib.compressobj(9,8,-15); open('r8/stream/car.yft','wb').write(bytes(b[:16])+z.compress(bytes(m))+z.flush())"
ok "drawing order not listed" '$F check r8 2>&1 | grep -q "drawing orders"'
$F make gate.glb -o r9 --name gate >/dev/null 2>&1; ok "tailgate hinged below opens down" 'python3 - r9/stream/gate.yft <<"Q"
import struct, sys, zlib
m=zlib.decompress(open(sys.argv[1],"rb").read()[16:],-15); u=lambda f,o:struct.unpack_from("<"+f,m,o)[0]; P=lambda o:u("Q",o)-0x50000000; j=P(P(0x30)+0x90); a=P(j+0x10)
L={u("H",a+192*i+8):(u("f",a+192*i+0x5C),u("f",a+192*i+0x68)) for i in range(u("H",j+0x30))}; assert L[31608][0]==0 and L[31608][1]>1.5
Q'
cp -r r1 r4; head -c 900 r1/stream/car.yft > r4/stream/car.yft; ok "cut file" '$F check r4 2>&1 | grep -q "cut or damaged"'
echo '<?xml version="1.0"?>' > r4/stream/car.yft; ok "XML renamed as game file" '$F check r4 2>&1 | grep -q "still XML"'
python3 -c "b=bytearray(open('r1/stream/car.yft','rb').read()); b[4]=171; open('r4/stream/car.yft','wb').write(b)"; ok "file of the other edition" '$F check r4 2>&1 | grep -q "Enhanced"'
o=$($F make box.glb -o p1 --name box --kind prop 2>&1); c=$?; ok "prop is ready" '[ $c = 0 ] && [ -s p1/stream/box.ydr ] && [ -s p1/stream/box.ytd ] && grep -q RegisterArchetypes p1/props.lua && $F check p1 >/dev/null 2>&1'
ok "image resized and kept" 'grep -Eq "[3-9][0-9]\.[0-9] dB or better" <<<"$o"'
ok "same request, same bytes" '$F make box.glb -o p2 --name box --kind prop >/dev/null 2>&1; diff -r p1 p2'
o=$($F make nowheel.glb -o r5 --name car 2>&1); c=$?; ok "missing wheel writes nothing" '[ $c = 1 ] && [ ! -e r5 ] && grep -q "wheel_rr is missing" <<<"$o"'
ok "backwards" '$F check back.glb 2>&1 | grep -q backwards'
ok "no collision" '$F check nocol.glb 2>&1 | grep -q "no collision model"'
$F make car.glb -o r6 --name car --kind ped >/dev/null 2>&1; c=$?; ok "ped is not available" '[ $c = 3 ] && [ ! -e r6 ]'
$F make car.glb -o r7 --name "../x" >/dev/null 2>&1; c=$?; ok "bad name" '[ $c = 2 ] && [ ! -e r7 ]'
ok "module off" '! KATANA_MODULES=-studio_fivem $F check car.glb 2>&1 | grep -q "studio fivem: ok"'
echo "fivem: $((n-bad))/$n"; [ $bad = 0 ]
