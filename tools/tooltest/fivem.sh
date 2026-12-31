#!/bin/bash
# modulo studio_fivem: recurso de FiveM a partir de um .glb feito aqui mesmo. Sem modelo de linguagem, sem Blender, sem placa. Uso: tools/tooltest/fivem.sh [katana]
# Por padrao so modelos pequenos escritos aqui e conferidos por texto; a casa gerada (interior e objeto) leva minutos e so roda com VISUAL=1.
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
if [ "${VISUAL:-}" = 1 ]; then
# interior: uma casa gerada aqui; o segundo leitor segue o arquivo pela descricao que ele mesmo traz
$K studio part house home.glb '{"style":"classic","size":[10,0,11],"storeys":2,"seed":3}' >/dev/null 2>&1
o=$($F make home.glb -o i1 --kind interior --name home --at 100,200,30,90 2>&1); c=$?; ok "interior is ready" '[ $c = 0 ] && [ -s i1/stream/home.ytyp ] && [ -s i1/stream/home_milo.ymap ] && [ -s i1/stream/home.ybn ] && [ -s i1/stream/_manifest.ymf ] && grep -q DLC_ITYP_REQUEST i1/fxmanifest.lua'
ok "nothing lost in the cut" 'grep -q "put together again" <<<"$o" && ! grep -q "lost or moved" <<<"$o"'
ok "check of the interior passes" '$F check i1 >/dev/null 2>&1'
cat > meta.py <<'Q'
import struct, sys, zlib
def H(s):
    h=0
    for c in s.encode(): h=(h+c)&0xffffffff; h=(h+(h<<10))&0xffffffff; h^=h>>6
    h=(h+(h<<3))&0xffffffff; h^=h>>11; return (h+(h<<15))&0xffffffff
class M:
    def __init__(s,p):
        s.p=p; s.b=open(p,"rb").read(); assert struct.unpack("<I",s.b[4:8])[0]==2; s.m=bytearray(zlib.decompress(s.b[16:],-15)); u=s.u; s.S={}
        for i in range(u("H",0x48)):
            a=s.P(0x20)+32*i; e=s.P(a+16); s.S[u("I",a)]={u("I",e+16*k):u("i",e+16*k+4) for k in range(u("H",a+30)) if u("I",e+16*k)!=0x100}
        s.B=[(u("I",s.P(0x30)+16*i),s.P(s.P(0x30)+16*i+8),u("I",s.P(0x30)+16*i+4)) for i in range(u("H",0x4C))]
    def u(s,f,o): return struct.unpack_from("<"+f,s.m,o)[0]
    def P(s,o): return s.u("Q",o)-0x50000000
    def at(s,v): return s.B[(v&0xfff)-1][1]+(v>>12)
    def f(s,t,n): return s.S[H(t)][H(n)]
    def arr(s,a,t,n): o=a+s.f(t,n); return s.at(s.u("I",o)) if s.u("H",o+8) else 0, s.u("H",o+8)
    def save(s,p): z=zlib.compressobj(9,8,-15); open(p,"wb").write(s.b[:16]+z.compress(bytes(s.m))+z.flush())
Q
ok "map read by another reader" 'python3 - <<"Q"
from meta import *
t=M("i1/stream/home.ytyp"); a,n=t.arr(t.B[0][1],"CMapTypes","archetypes"); mlo=t.at(t.u("I",a+8*(n-1))); A="CMloArchetypeDef"; r,nr=t.arr(mlo,A,"rooms"); p,np=t.arr(mlo,A,"portals"); e,ne=t.arr(mlo,A,"entities"); assert nr>5 and np>8 and ne>nr
out=0
for i in range(np):
    q=p+64*i; F,T=t.u("I",q+8),t.u("I",q+12); c=t.arr(q,"CMloPortalDef","corners")[0]; v=[[t.u("f",c+16*k+4*x) for x in range(3)] for k in range(4)]; a=[v[1][x]-v[0][x] for x in range(3)]; b=[v[2][x]-v[0][x] for x in range(3)]; n=[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]]; l=sum(x*x for x in n)**.5
    m=[(v[0][x]+v[2][x])/2-.2*n[x]/l for x in range(3)]; R=r+112*F; assert F and all(t.u("f",R+32+4*x)-.1<=m[x]<=t.u("f",R+48+4*x)+.1 for x in range(3)); out+=T==0
m=M("i1/stream/home_milo.ymap"); e,n=m.arr(m.B[0][1],"CMapData","entities"); I,X=m.at(m.u("I",e)),m.at(m.u("I",e+8)); assert m.u("I",I+152)==out
assert abs(m.u("f",I+56)-.70711)<1e-4 and abs(m.u("f",X+56)+.70711)<1e-4 and [m.u("f",I+32+4*k) for k in range(3)]==[100,200,30]
b=open("i1/stream/_manifest.ymf","rb").read(); assert b[:4]==b"PSIN" and b.index(b"PMAP")==struct.unpack(">I",b[4:8])[0]
Q'
bend() { rm -rf ix; cp -r i1 ix; python3 -c "from meta import *
$1"; $F check ix 2>&1; }
ok "corners turned around" 'bend "t=M(\"ix/stream/home.ytyp\"); o=[b[1] for b in t.B if b[0]==0x33][0]; t.m[o:o+64]=b\"\".join(bytes(t.m[o+16*k:o+16*k+16]) for k in (3,2,1,0)); t.save(t.p)" | grep -q "turn the wrong way"'
ok "door out of its opening" 'bend "t=M(\"ix/stream/home.ytyp\"); o=[b for b in t.B if b[0]==H(\"CEntityDef\")][0]; o=o[1]+o[2]-128; t.m[o+48:o+64]=struct.pack(\"<4f\",0,0,1,0); t.save(t.p)" | grep -q "turned or moved"'
ok "object that belongs to no room" 'bend "t=M(\"ix/stream/home.ytyp\"); o=[b[1] for b in t.B if b[0]==H(\"CMloRoomDef\")][0]; struct.pack_into(\"<HH\",t.m,o+112+104,0,0); t.save(t.p)" | grep -q "it must be in one"'
ok "outside turned like the interior" 'bend "t=M(\"ix/stream/home_milo.ymap\"); o=[b[1] for b in t.B if b[0]==H(\"CEntityDef\")][0]; struct.pack_into(\"<f\",t.m,o+56,.70711); t.save(t.p)" | grep -q "not in the same place"'
rm -rf ix; cp -r i1 ix; rm ix/stream/_manifest.ymf; ok "no collision index" '$F check ix 2>&1 | grep -q "_manifest.ymf is missing"'
rm -rf ix; cp -r i1 ix; rm ix/stream/home_r1.ydr; ok "model without a file" '$F check ix 2>&1 | grep -q "has no .ydr"'
ok "interior opens as a model" '$F open i1 -o inside.glb >/dev/null 2>&1 && [ -s inside.glb ]'
ok "same interior, same bytes" '$F make home.glb -o i2 --kind interior --name home --at 100,200,30,90 >/dev/null 2>&1; diff -r i1 i2'
$F make home.glb -o i3 --kind interior --name home >/dev/null 2>&1; c=$?; ok "interior without a place" '[ $c = 2 ] && [ ! -e i3 ]'
fi
o=$($F make box.glb -o i4 --kind interior --name home --at 1,2,3,4 2>&1); c=$?; ok "model without rooms" '[ $c = 1 ] && [ ! -e i4 ] && grep -q "where its rooms are" <<<"$o"'
o=$($F make nowheel.glb -o r5 --name car 2>&1); c=$?; ok "missing wheel writes nothing" '[ $c = 1 ] && [ ! -e r5 ] && grep -q "wheel_rr is missing" <<<"$o"'
ok "backwards" '$F check back.glb 2>&1 | grep -q backwards'
ok "no collision" '$F check nocol.glb 2>&1 | grep -q "no collision model"'
# pessoa e roupa: um corpo de caixas com pele, com os nomes de osso daqui; frente em +Z, esquerda em +X, bracos em T
cat > man.py <<'Q'
import json, struct, zlib, math
J = {"root": (None,(0,0,0)), "pelvis": ("root",(0,1,0)), "spine_1": ("pelvis",(0,1.1,0)), "chest": ("spine_1",(0,1.28,0)), "neck_1": ("chest",(0,1.52,0)), "head": ("neck_1",(0,1.62,.02))}
for s, x in (("L",1),("R",-1)): J.update({f"clavicle_{s}": ("chest",(.03*x,1.48,0)), f"upper_arm_{s}": (f"clavicle_{s}",(.2*x,1.46,0)), f"forearm_{s}": (f"upper_arm_{s}",(.48*x,1.46,0)), f"hand_{s}": (f"forearm_{s}",(.74*x,1.46,0)), f"thigh_{s}": ("pelvis",(.1*x,.92,0)), f"shin_{s}": (f"thigh_{s}",(.1*x,.5,0)), f"foot_{s}": (f"shin_{s}",(.1*x,.09,-.02)), f"toes_{s}": (f"foot_{s}",(.1*x,.03,.12))})
def glb(path, parts, J=J, turn=0, skin=True, drop=(), image=None):
    N = [k for k in J if k not in drop]; ix = {k: i for i, k in enumerate(N)}; mats = []; prims = []; acc = []; views = []; b = b""
    c, s = math.cos(turn), math.sin(turn); R = lambda p: (c*p[0]+s*p[2], p[1], -s*p[0]+c*p[2]); W = {k: R(J[k][1]) for k in N}
    def put(d, ct, n, ty, **k):
        nonlocal b; b += b"\0" * (-len(b) % 4); views.append({"buffer": 0, "byteOffset": len(b), "byteLength": len(d)}); b += d; acc.append({"bufferView": len(views)-1, "componentType": ct, "count": n, "type": ty, **k}); return len(acc)-1
    for mat, boxes in parts.items():
        V, F, U, K, Q = [], [], [], [], []
        for bx in boxes:
            if bx[0] == "mesh": o = len(V); V += [R(v) for v in bx[1]]; U += bx[4]; F += [o+i for i in bx[2]]; e = [(ix[j], v) for j, v in bx[3]]+[(0,0)]*(4-len(bx[3])); K += [[a for a, _ in e]]*len(bx[1]); Q += [[v for _, v in e]]*len(bx[1]); continue
            (x0,y0,z0), (x1,y1,z1), w = bx
            o = len(V); V += [R((x,y,z)) for x in (x0,x1) for y in (y0,y1) for z in (z0,z1)]; U += [(i%2, i//4) for i in range(8)]
            F += [o+i for i in (0,1,3,0,3,2, 4,6,7,4,7,5, 0,4,5,0,5,1, 2,3,7,2,7,6, 0,2,6,0,6,4, 1,5,7,1,7,3)]
            for i in range(8): e = [(ix[j], v) for j, v in w]+[(0,0)]*(4-len(w)); K.append([a for a, _ in e]); Q.append([v for _, v in e])
        at = {"POSITION": put(b"".join(struct.pack("<3f",*v) for v in V), 5126, len(V), "VEC3", min=[min(v[k] for v in V) for k in range(3)], max=[max(v[k] for v in V) for k in range(3)]), "TEXCOORD_0": put(b"".join(struct.pack("<2f",*v) for v in U), 5126, len(U), "VEC2")}
        if skin: at["JOINTS_0"] = put(b"".join(struct.pack("<4B",*v) for v in K), 5121, len(K), "VEC4"); at["WEIGHTS_0"] = put(b"".join(struct.pack("<4f",*v) for v in Q), 5126, len(Q), "VEC4")
        prims.append({"attributes": at, "indices": put(struct.pack("<%dI"%len(F),*F), 5125, len(F), "SCALAR"), "material": len(mats)}); mats.append({"name": mat, "pbrMetallicRoughness": {"baseColorFactor": [.6,.4,.3,1], **({"metallicFactor": 1, "roughnessFactor": .35} if mat == "cuirass" else {})}})
    nodes = [{"name": k, "translation": [W[k][i]-(W[J[k][0]][i] if J[k][0] in W else 0) for i in range(3)], "children": [ix[q] for q in N if J[q][0] == k]} for k in N]
    for n in nodes:
        if not n["children"]: del n["children"]
    j = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0, len(N)] if skin else [0]}], "materials": mats, "meshes": [{"primitives": prims}]}
    if skin: j["skins"] = [{"joints": list(range(len(N))), "inverseBindMatrices": put(b"".join(struct.pack("<16f",1,0,0,0,0,1,0,0,0,0,1,0,-W[k][0],-W[k][1],-W[k][2],1) for k in N), 5126, len(N), "MAT4")}]; j["nodes"] = nodes+[{"name": "mesh", "mesh": 0, "skin": 0}]
    else: j["nodes"] = [{"name": "mesh", "mesh": 0}]
    if image:
        b += b"\0" * (-len(b) % 4); views.append({"buffer": 0, "byteOffset": len(b), "byteLength": len(image)}); b += image; j["images"] = [{"mimeType": "image/png", "bufferView": len(views)-1}]; j["textures"] = [{"source": 0}]
        for m in mats: m["pbrMetallicRoughness"] = {"baseColorTexture": {"index": 0}}
    j["accessors"] = acc; j["bufferViews"] = views; b += b"\0" * (-len(b) % 4); j["buffers"] = [{"byteLength": len(b)}]; t = json.dumps(j).encode(); t += b" " * (-len(t) % 4)
    open(path,"wb").write(struct.pack("<3I",0x46546C67,2,28+len(t)+len(b))+struct.pack("<2I",len(t),0x4E4F534A)+t+struct.pack("<2I",len(b),0x4E4942)+b)
P = {"skin": [((-.1,1.55,-.1),(.1,1.8,.1),[("head",1)])], "hair": [((-.11,1.78,-.11),(.11,1.82,.11),[("head",1)])], "loose_tee": [((-.2,1.0,-.12),(.2,1.5,.12),[("spine_1",.5),("chest",.5)])], "slim_jeans": [], "shoes06": []}
for s, x in (("L",1),("R",-1)):
    q = lambda a, z: (min(a*x,z*x), max(a*x,z*x)); a, z = q(.2,.7); P["skin"].append(((a,1.42,-.04),(z,1.5,.04),[(f"upper_arm_{s}",.6),(f"forearm_{s}",.4)])); a, z = q(.7,.9); P["skin"].append(((a,1.44,-.04),(z,1.48,.04),[(f"hand_{s}",1)]))
    a, z = q(.03,.17); P["slim_jeans"].append(((a,.1,-.07),(z,1.0,.07),[(f"thigh_{s}",.7),(f"shin_{s}",.3)])); P["shoes06"].append(((a,0,-.08),(z,.1,.18),[(f"foot_{s}",1)]))
def tube(y0, y1, r, n, w):      # um tronco liso com 2 n n triangulos
    V = [((r+.004*math.sin(9*a)*math.sin(40*y))*math.cos(a), y, .7*r*math.sin(a)) for i in range(n+1) for y in [y0+(y1-y0)*i/n] for a in [2*math.pi*k/n for k in range(n+1)]]; m = n+1
    return ("mesh", V, [v for i in range(n) for k in range(n) for v in (i*m+k,(i+1)*m+k,i*m+k+1, i*m+k+1,(i+1)*m+k,(i+1)*m+k+1)], w, [(k/n, i/n) for i in range(n+1) for k in range(n+1)])
def big():      # 2048 x 2048 com transparencia: 5,3 MB comprimida, uma por peca
    ck = lambda t, d: struct.pack(">I", len(d))+t+d+struct.pack(">I", zlib.crc32(t+d)); raw = b"".join(b"\0"+bytes((200, y//8, 90, 200))*2048 for y in range(2048)); return b"\x89PNG\r\n\x1a\n"+ck(b"IHDR",struct.pack(">IIBBBBB",2048,2048,8,6,0,0,0))+ck(b"IDAT",zlib.compress(raw))+ck(b"IEND",b"")
def png(path):
    ck = lambda t, d: struct.pack(">I", len(d))+t+d+struct.pack(">I", zlib.crc32(t+d)); raw = b"".join(b"\0"+bytes((20,60,200))*32 for _ in range(32)); open(path,"wb").write(b"\x89PNG\r\n\x1a\n"+ck(b"IHDR",struct.pack(">IIBBBBB",32,32,8,2,0,0,0))+ck(b"IDAT",zlib.compress(raw))+ck(b"IEND",b""))
if __name__ == "__main__":
    glb("man.glb", P); glb("collar.glb", {**{k: v for k, v in P.items() if k != "loose_tee"}, "odd_wool": P["loose_tee"], "under_poplin": [((-.08,1.5,-.08),(.08,1.55,.08),[("neck_1",1)])], "chinos_twill": [((-.15,.9,-.1),(.15,1.0,.1),[("pelvis",1)])]}); glb("rich.glb", P, image=big()); glb("side.glb", P, turn=math.pi/2); k9 = lambda v: tuple(.9*c for c in v); glb("small.glb", {m: [(k9(a), k9(b), w) for a, b, w in q] for m, q in P.items()}, J={k: (p, k9(v)) for k, (p, v) in J.items()})
    glb("dense.glb", {**P, "loose_tee": [tube(1.0, 1.5, .2, 220, [("spine_1",.5),("chest",.5)])]}); glb("densetee.glb", {"loose_tee": [tube(1.0, 1.5, .2, 220, [("spine_1",.5),("chest",.5)])]})
    glb("vest.glb", {"kevlar": [((-.22,1.05,-.15),(.22,1.45,.15),[("chest",1)])]}); png("vest_b.png")
    glb("plate.glb", {"plate": [((-.2,1.1,.12),(.2,1.45,.16),[])]}, skin=False); glb("hat.glb", {"helmet": [((-.12,.1,-.12),(.12,.25,.2),[])]}, skin=False)
    C = {f"cape_{c}_{e}": (f"cape_{c}_{e-1}" if e else "chest", (-.18+.12*c, 1.45-.25*e, -.16-.03*e)) for c in range(4) for e in range(4)}; ring = [(math.sin(math.pi*c/4), math.cos(math.pi*c/4)) for c in range(8)]
    C.update({f"skirt_{c}_{e}": (f"skirt_{c}_{e-1}" if e else "pelvis", ((.2+.05*e)*x, .95-.25*e, (.16+.05*e)*z)) for c, (x, z) in enumerate(ring) for e in range(3)})
    piece = lambda k: [((q[0]-.05, q[1]-.24, q[2]-.01), (q[0]+.05, q[1], q[2]+.01), [(n, 1)]) for n, (_, q) in C.items() if n.startswith(k)]
    glb("caped.glb", {**P, "cape_wool": piece("cape"), "dress_wool": piece("skirt")}, J={**J, **C})
    glb("steel.glb", {**P, "cuirass": [("mesh", [(x*(.35+.65*math.sin(math.pi*(y-1)/.5)), y, z*(.35+.65*math.sin(math.pi*(y-1)/.5))) for x, y, z in V], *q) for _, V, *q in [tube(1.0, 1.5, .24, 24, [("chest",1)])]]})      # um barril: em cima olha para o ceu, embaixo para o chao
    Y = {}
    sw = lambda k: k and (k[:-1]+{"L":"R","R":"L"}[k[-1]] if k[-2:] in ("_L","_R") else k)
    for k, (p, v) in J.items(): Y[sw(k)] = (sw(p), v)
    glb("mirror.glb", P, J=Y)
    fit = dict(SKEL_L_Hand=[-.5,.1,.2], SKEL_R_Hand=[.5,.1,.2]); json.dump(fit, open("fit.json","w"))
Q
python3 man.py
cat > ydd.py <<'Q'
import struct, zlib
def H(s):
    h=0
    for c in s.lower().encode(): h=(h+c)&0xffffffff; h=(h+(h<<10))&0xffffffff; h^=h>>6
    h=(h+(h<<3))&0xffffffff; h^=h>>11; return (h+(h<<15))&0xffffffff
class F:
    def __init__(s,p): s.b=open(p,"rb").read(); s.ver=struct.unpack("<I",s.b[4:8])[0]; s.m=zlib.decompress(s.b[16:],-15)
    def u(s,f,o): return struct.unpack_from("<"+f,s.m,o)[0]
    def P(s,o): return s.u("Q",o)-0x50000000
    def s_(s,o): a=s.P(o); return s.m[a:s.m.index(b"\0",a)].decode()
    def bones(s,k): n=s.u("H",k+0x5E); b=s.P(k+0x20); return [(s.s_(b+80*i+0x38),s.u("H",b+80*i+0x44),s.u("h",b+80*i+0x32),[s.u("f",b+80*i+4*k) for k in range(4)],[s.u("f",b+80*i+16+4*k) for k in range(3)]) for i in range(n)]
    def dic(s): n=s.u("H",0x28); return {s.u("I",s.P(0x20)+4*i): s.P(s.P(0x30)+8*i) for i in range(n)}
    def verts(s,d):      # (posicao, normal, {osso: peso}) de cada ponto
        o=[]; m=s.P(s.P(s.P(d+0x50))); g=s.P(m+8)
        for i in range(s.u("H",m+0x10)):
            q=s.P(g+8*i); vb=s.P(q+0x18); st=s.u("H",vb+8); a=s.P(vb+0x10); f=s.u("I",s.P(vb+0x30)); ids=[s.u("H",s.P(q+0x68)+2*k) for k in range(s.u("H",q+0x72))]
            for v in range(s.u("I",vb+0x18)): e=a+v*st; sk=bool(f&2); o.append(([s.u("f",e+4*k) for k in range(3)],[s.u("f",e+12+8*sk+4*k) for k in range(3)],{ids[s.m[e+16+k]]:s.m[e+12+k] for k in range(4) if s.m[e+12+k]} if sk else None))
        return o
    def texs(s,d): t=s.P(s.P(d+0x10)+8); return [s.s_(s.P(s.P(t+0x30)+8*i)+0x28) for i in range(s.u("H",t+0x28))] if t>0 else []
def rot(q,v): x,y,z,w=q; t=[2*(y*v[2]-z*v[1]),2*(z*v[0]-x*v[2]),2*(x*v[1]-y*v[0])]; return [v[0]+w*t[0]+y*t[2]-z*t[1],v[1]+w*t[1]+z*t[0]-x*t[2],v[2]+w*t[2]+x*t[1]-y*t[0]]
def world(B):
    W=[]
    for n,t,p,q,l in B:
        if p<0: W.append((lambda v,q=q,l=l: [a+b for a,b in zip(rot(q,v),l)])); continue
        W.append((lambda v,q=q,l=l,f=W[p]: f([a+b for a,b in zip(rot(q,v),l)])))
    return {B[i][0]: W[i] for i in range(len(B))}
Q
o=$($F make man.glb -o m1 --name bob --kind ped 2>&1); c=$?; ok "person is ready" '[ $c = 0 ] && [ -s m1/stream/bob.ydd ] && [ -s m1/stream/bob.yft ] && [ -s m1/stream/bob.ytd ] && [ -s m1/stream/bob.ymt ] && grep -q PED_METADATA_FILE m1/fxmanifest.lua && $F check m1 >/dev/null 2>&1'
ok "peds.meta is XML" 'python3 -c "
import xml.etree.ElementTree as E
r=E.parse(\"m1/peds.meta\").getroot(); assert r.find(\".//InitDatas/Item/Name\").text==\"bob\" and r.find(\".//Pedtype\").text==\"CIVMALE\""'
ok "person read by another reader" 'python3 - <<"Q"
from ydd import *
y,d=F("m1/stream/bob.yft"),F("m1/stream/bob.ydd"); assert (y.ver,d.ver)==(162,165); B=y.bones(y.P(y.P(0x30)+0x18)); D=d.dic(); assert set(D)=={H(k+"_000_u") for k in ("head","uppr","lowr","feet","jbib","hair")}
assert len(B)==98 and d.bones(d.P(D[H("head_000_u")]+0x18))==B and d.u("Q",D[H("lowr_000_u")]+0x18)==0
T={n:t for n,t,*_ in B}; assert [T[k] for k in ("SKEL_ROOT","SKEL_Pelvis","SKEL_Head","SKEL_L_Hand","SKEL_R_Hand","IK_Root","FB_Jaw_000")]==[0,11816,31086,18905,57005,56604,46240]
W=world(B); near=lambda a,b: all(abs(x-z)<2e-3 for x,z in zip(a,b)); at=lambda n,v=(0,0,0): W[n](list(v))
assert near(at("SKEL_L_Hand"),(-.74,0,.46)) and near(at("SKEL_R_Foot"),(.1,-.02,-.91)) and near(at("SKEL_Head"),(0,.02,.62))
for a,b in (("SKEL_L_UpperArm","SKEL_L_Forearm"),("SKEL_R_Thigh","SKEL_R_Calf"),("SKEL_Spine3","SKEL_Neck_1")): p,q=at(a),at(b); l=sum((x-z)**2 for x,z in zip(p,q))**.5; assert near(at(a,(l,0,0)),q)
o=at("SKEL_L_Thigh"); assert at("SKEL_L_Thigh",(0,1,0))[1]-o[1]>.99
N=[b[0] for b in B]; V=d.verts(D[H("lowr_000_u")]); assert len(V)==16 and all(sum(w.values())==255 and {N[k] for k in w} in ({"SKEL_L_Thigh","SKEL_L_Calf"},{"SKEL_R_Thigh","SKEL_R_Calf"}) and (p[0]<0)==any(N[k][5]=="L" for k in w) for p,n,w in V)
V=d.verts(D[H("feet_000_u")]); assert max(p[1] for p,_,_ in V)>.17 and abs(min(p[2] for p,_,_ in V)+1)<1e-3
Q'
$F make side.glb -o m2 --name bob --kind ped >/dev/null 2>&1; ok "person turned to the side comes out straight" 'python3 - <<"Q"
from ydd import *
a,b=[F(p+"/stream/bob.ydd") for p in ("m1","m2")]; k=H("feet_000_u"); assert all(abs(x-z)<1e-4 for p,q in zip(a.verts(a.dic()[k]),b.verts(b.dic()[k])) for x,z in zip(p[0]+p[1],q[0]+q[1]))
Q'
ok "smaller person is resized to the hip of the game" '$F make small.glb -o m6 --name bob --kind ped 2>&1 | grep -q "resized x 1.111" && python3 - <<"Q"
from ydd import *
a,b=[F(p+"/stream/bob.ydd") for p in ("m1","m6")]; k=H("feet_000_u"); assert all(abs(x-z)<1e-3 for p,q in zip(a.verts(a.dic()[k]),b.verts(b.dic()[k])) for x,z in zip(p[0],q[0]))
A,B=[world(y.bones(y.P(y.P(0x30)+0x18))) for y in (F(p+"/stream/bob.yft") for p in ("m1","m6"))]; assert all(abs(x-z)<1e-3 for n in A if n[:5]=="SKEL_" for x,z in zip(A[n]([0,0,0]),B[n]([0,0,0])))      # olhos e queixo sem junta crescem com a cabeca
Q'
o=$($F make rich.glb -o m7 --name bob --kind ped 2>&1); c=$?; ok "textures of a person fit in 16 MB, the face keeps its size" '[ $c = 0 ] && grep -q "reduced from" <<<"$o" && ! grep -q "above 16 MB" <<<"$o" && python3 - <<"Q"
from ydd import *
f=F("m7/stream/bob.ytd"); W={f.s_(t+0x28): f.u("H",t+0x50) for t in (f.P(f.P(0x30)+8*i) for i in range(f.u("H",0x28)))}; assert W["head_diff_000_a_uni"]==2048 and W["lowr_diff_000_a_uni"]==1024,W
Q'
o=$($F make dense.glb -o m8 --name bob --kind ped 2>&1); c=$?; ok "a heavy person is made lighter, with copies for distance" '[ $c = 0 ] && ! grep -q "heavy for a person" <<<"$o" && python3 - <<"Q"
import re,sys,subprocess
from ydd import *
f=F("m8/stream/bob.ydd"); d=f.dic()[H("jbib_000_u")]; n=[]
for L in range(4):
    a=f.u("Q",d+0x50+8*L); assert a; m=f.P(f.P(a-0x50000000)); g=f.P(m+8); n.append(sum(f.u("I",f.P(g+8*i)+0x58)//3 for i in range(f.u("H",m+0x10))))
D=[f.u("f",d+0x70+4*L) for L in range(4)]; assert 20000<n[0]<=64000 and n[0]>2*n[1]>4*n[2]>4*n[3]>0 and D==sorted(D) and D[0]<20,(n,D)
V=f.verts(d); assert all(abs(((p[0]/.2)**2+(p[1]/.14)**2)**.5-1)<.04 and sum(w.values())==255 and len(w)==2 for p,_,w in V)
Q'
o=$($F make densetee.glb -o w9 --name street --kind clothes --sex m 2>&1); c=$?; ok "a heavy garment is made lighter" '[ $c = 0 ] && grep -q "96800 triangles became 1[0-9]*$" <<<"$o" && ! grep -q "heavy" <<<"$o"'
cp man.glb hairy.glb; echo broken > hairy.kgroom; o=$($F make hairy.glb -o m9 --name bob --kind ped 2>&1); c=$?; ok "hair that does not open is a warning, not a failure" '[ $c = 0 ] && grep -q "goes without it" <<<"$o"'
o=$($F make steel.glb -o m11 --name bob --kind ped 2>&1); c=$?; ok "metal has the reflection painted in, light above and dark below, and only metal" '[ $c = 0 ] && grep -q "metal: 1 materials" <<<"$o" && ! grep -q "metal:" <<<"$($F make man.glb -o m12 --name bob --kind ped 2>&1)" && $F open m11 -o m11.glb >/dev/null 2>&1 && python3 - <<"Q"
import struct,json,zlib
b=open("m11.glb","rb").read(); n=struct.unpack("<I",b[12:16])[0]; j=json.loads(b[20:20+n]); b=b[28+n:]; k=[i for i in j["images"] if "task_diff" in i["name"]]; assert len(k)==1,[i["name"] for i in j["images"]]
v=j["bufferViews"][k[0]["bufferView"]]; p=b[v["byteOffset"]:v["byteOffset"]+v["byteLength"]]; w,h=struct.unpack(">II",p[16:24]); z=b""; o=8
while o<len(p): l=struct.unpack(">I",p[o:o+4])[0]; z+=p[o+8:o+8+l] if p[o+4:o+8]==b"IDAT" else b""; o+=12+l
r=zlib.decompress(z); q=(len(r)//h-1)//w; L=[]; u=bytearray(w*q)
for y in range(h):
    f=r[y*(w*q+1)]; c=bytearray(r[y*(w*q+1)+1:(y+1)*(w*q+1)])
    for i in range(w*q):
        A=c[i-q] if i>=q else 0; B=u[i]; C=u[i-q] if i>=q else 0; P=A+B-C; c[i]=(c[i]+[0,A,B,(A+B)//2,min((abs(P-A),0,A),(abs(P-B),1,B),(abs(P-C),2,C))[2]][f])&255
    u=c; L.append(sum(c[0::q])/w)
q=h//4; dn,up=sum(L[:q])/q,sum(L[-q:])/q; assert max(L)<200 and up>dn+20,(max(L),dn,up); assert any("metallicRoughnessTexture" in m["pbrMetallicRoughness"] for m in j["materials"])
Q'
ok "same person, same bytes" '$F make man.glb -o m3 --name bob --kind ped >/dev/null 2>&1; diff -r m1 m3'
o=$($F make caped.glb -o m10 --name bob --kind ped 2>&1); c=$?; ok "cape and skirt become bones with springs" '[ $c = 0 ] && grep -q "swing: 20 bones" <<<"$o" && $F check m10 >/dev/null 2>&1 && grep -q "<ExpressionName>bob<" m10/peds.meta && grep -q "<ExpressionSetName>null<" m10/peds.meta && [ ! -e m1/stream/bob.yed ] && grep -q "<ExpressionName>null<" m1/peds.meta && python3 - <<"Q"
from ydd import *
import math
y,e,d=[F("m10/stream/bob."+x) for x in ("yft","yed","ydd")]; assert e.ver==25; B=y.bones(y.P(y.P(0x30)+0x18)); T={t:n for n,t,*_ in B}; N=[b[0] for b in B]; assert len(B)==118 and len(T)==118
D=e.dic(); assert set(D)=={H("bob")}; x=D[H("bob")]; assert e.s_(x+0x60)=="pack:/bob.expr"; n=e.u("H",x+0x48); sp,tr,st=e.P(x+0x40),e.P(x+0x30),e.P(e.P(x+0x20)); assert n==20 and e.u("H",x+0x38)==40 and e.u("H",x+0x28)==1
# o fluxo: hash, bytes, bytes, quantas instrucoes; molas de 176 bytes com as pistas; por fim uma instrucao por byte
assert e.u("I",st+4)==176*n and e.u("I",st+8)==0 and e.u("H",st+12)==n+1 and e.m[st+16+176*n:st+17+177*n]==b"\x0e"*n+b"\0"; crc=0
for i in range(n):
    a=st+16+176*i; b=e.m[a:a+160]; t=e.u("H",a+0x9c); assert b==e.m[sp+160*i:sp+160*i+160] and T[t].startswith(("cape_","skirt_")); r,p=e.u("I",a+160),e.u("I",a+164)
    assert (e.u("H",tr+4*r),e.m[tr+4*r+2],e.m[tr+4*r+3])==(t,1,1) and (e.u("H",tr+4*p),e.m[tr+4*p+2],e.m[tr+4*p+3])==(t,0,0)
    for k in (1<<16|t,t): crc=zlib.crc32(struct.pack("<I",k),crc)
    lo,hi=[[e.u("f",a+o+4*k) for k in range(3)] for o in (0x60,0x70)]; assert all(-.35<u<=0<=v<1.2 for u,v in zip(lo,hi)) and lo[2]>-.06 and hi[2]>.3
assert crc==e.u("I",x+0x74)
# abrir para fora: girar no z do osso leva a ponta para tras (capa) ou para longe do meio (saia)
W=world(B); O=lambda k,v=(0,0,0): W[k](list(v)); q=(math.cos(.5),math.sin(.5),0)
assert O("cape_1_0",q)[1]<O("cape_1_0",(1,0,0))[1]-.3
for c in range(8): o,a,b=O(f"skirt_{c}"),O(f"skirt_{c}",(1,0,0)),O(f"skirt_{c}",q); assert (b[0]-a[0])*o[0]+(b[1]-a[1])*o[1]>0,c
K=set()
for v in d.dic().values(): K|={N[k] for p,_,w in d.verts(v) for k in w}
assert {k for k in N if k.startswith(("cape_","skirt_"))}<=K
Q'
o=$($F make mirror.glb -o m4 --name bob --kind ped 2>&1); c=$?; ok "left and right swapped" '[ $c = 1 ] && [ ! -e m4 ] && grep -q "swapped" <<<"$o"'
o=$($F make car.glb -o r6 --name car --kind ped 2>&1); c=$?; ok "person without bones" '[ $c = 1 ] && [ ! -e r6 ] && grep -q "has no skin" <<<"$o"'
cp -r m1 m5; cp m1/stream/bob.ytd m5/stream/bob.ydd; ok "wrong file as models" '! $F check m5 >/dev/null 2>&1'; rm m5/stream/bob.ymt; ok "person without the list of parts" '$F check m5 2>&1 | grep -q "bob.ymt is missing"'
ok "person opens as a model" '$F open m1 -o bob.glb >/dev/null 2>&1 && [ -s bob.glb ]'
o=$($F make man.glb -o w1 --name street --kind clothes 2>&1); c=$?; S=w1/stream/mp_m_freemode_01_mp_m_street
ok "clothes are ready, two bodies" '[ $c = 0 ] && for p in mp_m mp_f; do for q in jbib lowr feet; do [ -s "w1/stream/${p}_freemode_01_${p}_street^${q}_000_u.ydd" ] && [ -s "w1/stream/${p}_freemode_01_${p}_street^${q}_diff_000_a_uni.ytd" ] || exit 1; done; [ -s w1/stream/${p}_freemode_01_${p}_street.ymt ] || exit 1; done; ! ls w1/stream | grep -q uppr && $F check w1 >/dev/null 2>&1'
ok "clothes read by another reader" 'python3 - <<"Q"
from ydd import *; import zlib, struct
S="w1/stream/mp_m_freemode_01_mp_m_street"; d=F(S+"^jbib_000_u.ydd"); D=d.dic(); assert set(D)=={H("jbib_000_u")}; a=D[H("jbib_000_u")]; assert d.u("Q",a+0x18)==0 and {"jbib_normal_000","jbib_spec_000"}<=set(d.texs(a)) and "jbib_diff_000_a_uni" not in d.texs(a)
assert all(set(w)<={35,36,37,38} and sum(w.values())==255 for _,_,w in d.verts(a)); d=F(S+"^lowr_000_u.ydd"); assert all(set(w) in ({2,3},{14,15}) for _,_,w in d.verts(d.dic()[H("lowr_000_u")]))
y=F(S+".ymt"); assert y.ver==2; R=y.P(y.P(0x30)+8); assert list(y.m[R+4:R+16])==[255]*4+[0,255,1]+[255]*4+[2] and y.u("I",R+104)==H("mp_m_street") and y.u("H",R+24)==3 and y.u("H",R+56)==3
Q'
ok "clothes open as a model, one body" '$F open w1 -o street.glb >/dev/null 2>&1 && python3 -c "
import json,struct
b=open(\"street.glb\",\"rb\").read(); j=json.loads(b[20:20+struct.unpack(\"<I\",b[12:16])[0]]); n=sum(j[\"accessors\"][p[\"indices\"]][\"count\"] for m in j[\"meshes\"] for p in m[\"primitives\"]); assert n==180,n"'
ok "a collar on the neck is not a new head, the waist of trousers is not a top" '$F make collar.glb -o wc --name dress --kind clothes --sex m >/dev/null 2>&1 && ls wc/stream | grep -q "jbib_000_u.ydd" && ls wc/stream | grep -q "lowr_000_u.ydd" && ! ls wc/stream | grep -q "head_" '
o=$($F make vest.glb -o w2 --name vest --kind clothes --slot task --sex m 2>&1); c=$?; ok "armour in two colors" '[ $c = 0 ] && [ -s "w2/stream/mp_m_freemode_01_mp_m_vest^task_diff_000_b_uni.ytd" ] && ! ls w2/stream | grep -q mp_f && grep -q "with 2 textures" <<<"$o"'
rm "w2/stream/mp_m_freemode_01_mp_m_vest^task_diff_000_b_uni.ytd"; ok "color without a file" '$F check w2 2>&1 | grep -q "b_uni.ytd is missing"'
$F make plate.glb -o w3 --name plate --kind clothes --slot task >/dev/null 2>&1; c=$?; ok "hard piece asks for its bone" '[ $c = 1 ]'
ok "hard piece on one bone" '$F make plate.glb -o w4 --name plate --kind clothes --slot task --bone SKEL_Spine3 --sex m >/dev/null 2>&1 && python3 - <<"Q"
from ydd import *
d=F("w4/stream/mp_m_freemode_01_mp_m_plate^task_000_u.ydd"); V=d.verts(d.dic()[H("task_000_u")]); assert all(w=={38:255} for _,_,w in V) and abs(max(p[1] for p,_,_ in V)-.16)<1e-4 and abs(max(p[2] for p,_,_ in V)-.45)<1e-4
Q'
ok "helmet as prop" '$F make hat.glb -o w5 --name hat --kind clothes --slot p_head --sex f >/dev/null 2>&1 && python3 - <<"Q"
from ydd import *
S="w5/stream/mp_f_freemode_01_p_mp_f_hat^p_head_"; d=F(S+"000.ydd"); F(S+"diff_000_a.ytd"); V=d.verts(d.dic()[H("p_head_000")]); assert all(w is None for _,_,w in V) and abs(max(p[0] for p,_,_ in V)-.25)<1e-4 and abs(max(p[1] for p,_,_ in V)-.2)<1e-4
y=F("w5/stream/mp_f_freemode_01_mp_f_hat.ymt"); R=y.P(y.P(0x30)+8); assert y.m[R+64]==1 and list(y.m[R+4:R+16])==[255]*12
Q'
ok "body given by hand" '$F make man.glb -o w6 --name street --kind clothes --sex m --only skin --slot uppr --fit fit.json >/dev/null 2>&1 && python3 - <<"Q"
from ydd import *
d=F("w6/stream/mp_m_freemode_01_mp_m_street^uppr_000_u.ydd"); V=[p for p,_,w in d.verts(d.dic()[H("uppr_000_u")]) if set(w)=={42}]; c=[sum(p[k] for p in V)/len(V) for k in range(3)]; assert len(V)==8 and all(abs(a-b)<.12 for a,b in zip(c,(-.5,.1,.2))),c
Q'
$F make man.glb -o w7 --name street --kind clothes --slot cape >/dev/null 2>&1; c=$?; ok "slot that does not exist" '[ $c = 2 ] && [ ! -e w7 ]'
$F make box.glb -o w8 --name gun --kind weapon >/dev/null 2>&1; c=$?; ok "a weapon that shoots is not available" '[ $c = 3 ] && [ ! -e w8 ]'
ok "prop in the hand" '$F make box.glb -o w9 --name gun --kind prop --hold >/dev/null 2>&1 && grep -q AttachEntityToEntity w9/props.lua'
# mapa de mundo aberto: um chao de 300 m com 81 predios
python3 - <<'Q'
import json,struct
v=[];f=[]
def box(x,z,w,h,y=0):
    o=len(v)
    for a in (x-w,x+w):
        for b in (y,y+h):
            for c in (z-w,z+w): v.append((a,b,c))
    for t in (0,1,3,0,3,2,4,6,7,4,7,5,0,4,5,0,5,1,2,3,7,2,7,6,0,2,6,0,6,4,1,5,7,1,7,3): f.append(o+t)
box(0,0,150,.5,-.5)
for i in range(-4,5):
    for k in range(-4,5): box(i*30,k*30,6,10+(i*k)%7)
b=b"".join(struct.pack("<3f",*p) for p in v); n=len(b); b+=struct.pack("<%dI"%len(f),*f)
j={"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":"city","mesh":0}],"materials":[{"name":"concrete"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],"accessors":[{"bufferView":0,"componentType":5126,"count":len(v),"type":"VEC3","min":[min(p[k] for p in v) for k in range(3)],"max":[max(p[k] for p in v) for k in range(3)]},{"bufferView":1,"componentType":5125,"count":len(f),"type":"SCALAR"}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":n},{"buffer":0,"byteOffset":n,"byteLength":len(b)-n}],"buffers":[{"byteLength":len(b)}]}
s=json.dumps(j).encode(); s+=b" "*(-len(s)%4)
open("city.glb","wb").write(struct.pack("<3I",0x46546C67,2,28+len(s)+len(b))+struct.pack("<2I",len(s),0x4E4F534A)+s+struct.pack("<2I",len(b),0x4E4942)+b)
Q
o=$($F make city.glb -o c1 --name town --kind map --at -3000,6000,30 2>&1); c=$?; ok "open-world map" '[ $c = 0 ] && ls c1/stream/*.ymap c1/stream/*.ybn >/dev/null && $F check c1 >/dev/null 2>&1 && $F open c1 -o city_back.glb >/dev/null 2>&1 && [ -s city_back.glb ]'
mem() { python3 - "$@" <<'Q'
import struct, sys
size=lambda f:(0x200<<(f&15))*((f>>27&1)+(f>>26&1)*2+(f>>25&1)*4+(f>>24&1)*8+(f>>17&127)*16+(f>>11&63)*32+(f>>7&15)*64+(f>>5&3)*128+(f>>4&1)*256)
for p in sys.argv[1:]: s,g=map(size,struct.unpack("<2I",open(p,"rb").read(16)[8:])); assert max(s,g)<=16<<20,(p,s,g)
Q
}
ok "map: every file fits in 16 MB" 'mem c1/stream/*.y[tdb][dnr]'
if [ "${VISUAL:-}" = 1 ]; then
# casa inteira como objeto: textura e malha passam de 16 MB e sao reduzidas; a colisao e a do gerador
o=$($F make home.glb -o h1 --name home --kind prop 2>&1); c=$?; ok "house as an object fits in 16 MB" '[ $c = 0 ] && ! grep -q "above 16 MB" <<<"$o" && grep -Eq "textures: .*MB in the .glb sizes" <<<"$o" && mem h1/stream/home*.ydr h1/stream/home.ytd && $F check h1 >/dev/null 2>&1'
cat > same.py <<'Q'
import json, struct, sys
def box(p):
    b=open(p,"rb").read(); j=json.loads(b[20:20+struct.unpack("<I",b[12:16])[0]]); N=j["nodes"]; lo=[1e9]*3; hi=[-1e9]*3
    def go(i,t):
        n=N[i]; t=[a+b for a,b in zip(t,n.get("translation",[0]*3))]
        if "mesh" in n and "rotation" not in n:
            for q in j["meshes"][n["mesh"]]["primitives"]:
                a=j["accessors"][q["attributes"]["POSITION"]]; lo[:]=[min(x,y+z) for x,y,z in zip(lo,a["min"],t)]; hi[:]=[max(x,y+z) for x,y,z in zip(hi,a["max"],t)]
        for c in n.get("children",[]): go(c,t)
    for r in j["scenes"][0]["nodes"]: go(r,[0]*3)
    return lo+hi
a=box(sys.argv[1]); P=[box(p) for p in sys.argv[2:]]; b=[min(p[k] for p in P) for k in range(3)]+[max(p[k] for p in P) for k in range(3,6)]; assert all(abs(x-y)<.05 for x,y in zip(a,b)),(a,b)
Q
$F make box.glb -o h2o --name one --kind prop >/dev/null 2>&1; for f in h1/stream/*.ydr; do $F open $f -o h1_$(basename $f .ydr).glb >/dev/null 2>&1; done; ok "house: same size when opened again" 'python3 same.py home.glb h1_*.glb'
ok "house: every part is described and put together" '[ $(ls h1/stream/*.ydr | wc -l) = $(grep -c "assetName = " h1/props.lua) ] && [ $(ls h1/stream/*.ydr | wc -l) -gt 1 ] && grep -q AttachEntityToEntity h1/props.lua && ! grep -q AttachEntityToEntity h2o/props.lua'
rm h1/stream/home_p2.ydr; ok "house: a missing part is a defect" '! $F check h1 >/dev/null 2>&1'
fi
# muitos solidos soltos: 300 caixas num objeto so viram poucos, com todas as faces
python3 - <<'Q'
import json, struct
b=open("box.glb","rb").read(); n=struct.unpack("<I",b[12:16])[0]; j=json.loads(b[20:20+n]); m=[x["mesh"] for x in j["nodes"] if "mesh" in x][0]
j["nodes"]=[{"name":"b%d"%i,"mesh":m,"translation":[i%20*9,0,i//20*9]} for i in range(300)]; j["scenes"]=[{"nodes":list(range(300))}]; j["scene"]=0
def save(p,j): t=json.dumps(j).encode(); t+=b" "*(-len(t)%4); r=b[20+n:]; open(p,"wb").write(struct.pack("<3I",0x46546C67,2,20+len(t)+len(r))+struct.pack("<2I",len(t),0x4E4F534A)+t+r)
save("many.glb",j); j["nodes"][0]["extras"]={"world":{"kind":"city"}}; save("town.glb",j)
Q
o=$($F make many.glb -o h2 --name many --kind prop 2>&1); c=$?; ok "300 solids in one object" '[ $c = 0 ] && ! grep -q "at most 250" <<<"$o" && $F check h2 >/dev/null 2>&1 && grep -q "belongs in --kind map" <<<"$o"'
# do modelo ao servidor: pessoa e roupa num pedido so, com o tipo lido do arquivo
mkdir -p srv/resources; ship() { KATANA_FIVEM_RESOURCES=$PWD/srv/resources $K studio ship "$@" 2>&1; }; I="srv/resources/[katana]"
o=$(ship man.glb --name bob --sex male); ok "person into the server" 'grep -q "^kind: ped" <<<"$o" && grep -q "studio ship: ok" <<<"$o" && grep -q "/bob turns the player into the person" <<<"$o" && $F check "$I/bob" >/dev/null 2>&1 && ls "$I/bob/stream" | grep -q "\.ydd"'
o=$(ship man.glb --kind clothes --name street --sex m); ok "clothes into the server" 'grep -q "studio ship: ok" <<<"$o" && grep -q "/street dresses the player" <<<"$o" && $F check "$I/street" >/dev/null 2>&1 && ls "$I/street/stream" | grep -q mp_m_ && ! ls "$I/street/stream" | grep -q mp_f_'
o=$(ship vest.glb --kind clothes --name vest --slot task); ok "armour into the server" 'grep -q "studio ship: ok" <<<"$o" && ls "$I/vest/stream" | grep -q "task_000_u.ydd"'
o=$(ship man.glb --name bob); ok "the same person again takes the place of the old one" 'grep -q "studio ship: ok" <<<"$o" && [ -d "$I/bob" ] && [ ! -e "$I/bob_2" ]'
o=$(ship town.glb --name town); ok "a city is a map without being told" 'grep -q "^kind: map" <<<"$o" && grep -q "studio ship: ok" <<<"$o"'
if [ "${VISUAL:-}" = 1 ]; then
o=$(ship home.glb --name casa); ok "a house with rooms is an interior without being told" 'grep -q "^kind: interior" <<<"$o" && grep -q "studio ship: ok" <<<"$o"'
fi
ship man.glb --kind ped --slot task >/dev/null; c=$?; ok "option of another kind" '[ $c = 2 ]'
ship man.glb --kind hat >/dev/null; c=$?; ok "kind that does not exist" '[ $c = 2 ]'
o=$(KATANA_FIVEM_RESOURCES=$PWD/srv/resources $K tool StudioCharacter '{"description":"a man","out":"p","fivem":true,"kind":"hat"}' 2>&1); ok "tool: kind of a person" 'grep -q "ped, clothes or both" <<<"$o" && [ ! -e p ]'
$F make car.glb -o r7 --name "../x" >/dev/null 2>&1; c=$?; ok "bad name" '[ $c = 2 ] && [ ! -e r7 ]'
ok "module off" '! KATANA_MODULES=-studio_fivem $F check car.glb 2>&1 | grep -q "studio fivem: ok"'
echo "fivem: $((n-bad))/$n"; [ $bad = 0 ]
