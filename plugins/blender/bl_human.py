# Roda dentro do Blender: faz uma pessoa com a extensao MPFB (instalada pelo usuario) e os recursos dela, com esqueleto nos nomes de docs/body/rig.md.
# So chama a API da extensao; nada dela vem neste repositorio. Eixos: Z para cima, frente em -Y; o GLB sai com Y para cima.
import bpy, bmesh, importlib, json, os, re, sys, zlib
import numpy as np
from mathutils import Matrix
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bl_common as c
import bl_face, bl_wear

op = c.options()
PARTS = ("clothes", "skins", "eyes", "teeth")          # cabelo, sobrancelha e cilio sao curvas de outro modulo (docs/studio/hair.md), nunca malha
OUTFITS = tuple(bl_wear.SETS)
# (massa muscular, peso) de 0 a 1 na escala da extensao
BUILDS = {"slim": (.42, .30), "average": (.52, .50), "athletic": (.75, .47), "strong": (.92, .60), "heavy": (.48, .85)}
BONES = {"Root": ("root", "root"), "pelvis": ("pelvis", "pelvis"), "spine_01": ("spine_1", "spine"), "spine_02": ("spine_2", "spine"), "spine_03": ("chest", "chest"), "neck_01": ("neck_1", "neck"),
         "head": ("head", "head"), "clavicle": ("clavicle", "girdle"), "upperarm": ("upper_arm", "fore_1"), "lowerarm": ("forearm", "fore_2"), "hand": ("hand", "fore_3"), "thigh": ("thigh", "hind_1"),
         "calf": ("shin", "hind_2"), "foot": ("foot", "hind_3"), "ball": ("toes", "hind_4")}


def fail(what, fix):
    print("HUMAN error: %s\nHUMAN next: %s" % (what, fix))
    sys.exit(1)


def service(name, cls):
    mods = [k for k in bpy.context.preferences.addons.keys() if k.split(".")[-1] == "mpfb"]
    if not mods:
        fail("the MPFB extension is not enabled in this Blender", "the user installs MPFB and its MakeHuman system assets in Blender (plugins/blender/README.md)")
    return getattr(importlib.import_module(mods[0] + ".services." + name), cls)


HumanService, TargetService, AssetService = service("humanservice", "HumanService"), service("targetservice", "TargetService"), service("assetservice", "AssetService")


def installed(kind):
    """nome -> arquivo de cada recurso instalado"""
    out, ext = {}, ".mhmat" if kind == "skins" else ".mhclo"
    for root in AssetService.get_asset_roots(kind):
        for d, _, files in os.walk(str(root)):
            for f in sorted(files):
                if f.endswith(ext):
                    out.setdefault(f[:-len(ext)], os.path.join(d, f))
    return out


if op.get("guides"):                                            # sobrancelha e cilio so para marcar onde os fios nascem: o estudio le o lugar e tira a malha
    PARTS += ("eyebrows", "eyelashes")
LIB = {k: installed(k) for k in PARTS}
if not LIB["skins"] or not LIB["eyes"]:
    fail("MPFB has no MakeHuman system assets", "the user installs the asset pack 'makehuman system assets' (CC0) from the MPFB panel")
if op.get("list"):
    for k in ("clothes", "skins"):
        print("HUMAN %s: %s" % (k, " ".join(sorted(LIB[k]))))
    print("HUMAN top: %s\nHUMAN bottom: %s\nHUMAN colors: %s\nHUMAN patterns: %s\nHUMAN expressions: %s" % tuple(" ".join(x) for x in (bl_wear.TOPS, bl_wear.BOTTOMS, bl_wear.COLORS, bl_wear.ALL_PATTERNS, bl_face.FACES)))
    sys.exit(0)


def pick(kind, name):
    if name in LIB[kind]:
        return LIB[kind][name]
    fail("\"%s\" is not an installed piece of %s" % (name, kind), "use one of: " + " ".join(sorted(LIB[kind])))


def recolor(im, tint):
    """leva a cor media da imagem para tint (#rrggbb) e guarda o desenho dela"""
    want = np.array([int(tint.lstrip("#")[i:i + 2], 16) / 255 for i in (0, 2, 4)], np.float32)
    px = np.empty(len(im.pixels), np.float32)
    im.pixels.foreach_get(px)
    px = px.reshape(-1, 4)
    col = px[:, :3]
    see = px[:, 3] > .3
    px[:, :3] = np.clip((col / np.maximum(col[see].mean(0) if see.any() else col.mean(0), .02)) * want, 0, 1)
    im.pixels.foreach_set(px.ravel())
    im.pack()


def brown(im):
    """a iris castanha da biblioteca e vermelha: guarda o desenho e a claridade dela e troca o tom"""
    px = np.empty(len(im.pixels), np.float32)
    im.pixels.foreach_get(px)
    px = px.reshape(-1, 4)
    hi, lo = px[:, :3].max(1), px[:, :3].min(1)
    k = np.clip((hi - lo - .05) / .10, 0, 1) * np.clip((.40 - lo) / .15, 0, 1)
    px[:, :3] += k[:, None] * (hi[:, None] * np.array([.86, .50, .29], np.float32) - px[:, :3])
    im.pixels.foreach_set(px.ravel())
    im.pack()


# ---- o pedido
def one(key, default, choices):
    v = op.get(key, default)
    if v not in choices:
        fail('"%s": %s is not known' % (key, json.dumps(v)), 'use one of: ' + " ".join(choices))
    return v


def number(key, default, lo, hi):
    v = op.get(key, default)
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not lo <= v <= hi:
        fail('"%s": %s is not a number from %g to %g' % (key, json.dumps(v), lo, hi), 'set "%s":%g, or leave it out' % (key, default))
    return float(v)


if "skin" in op and not re.fullmatch("#[0-9a-fA-F]{6}", str(op["skin"])):
    fail('"skin": %s is not a color' % json.dumps(op["skin"]), 'write it as "skin":"#8a5a3c"')
if op.get("hair", "none") != "none":
    fail('"hair" is not made here: it is strands, never a mesh', 'leave "hair" out (docs/studio/hair.md)')
if "clothes" not in op:
    op["clothes"] = one("outfit", "casual", [*OUTFITS, "none"])
if isinstance(op["clothes"], str) and op["clothes"] not in (*OUTFITS, "none"):
    op["clothes"] = [op["clothes"]]
if not (isinstance(op["clothes"], str) or all(isinstance(x, str) for x in op["clothes"])):
    fail('"clothes" is a list of names', '"clothes":["male_casualsuit03","shoes04"]')
age, sex = number("age", 30, 1, 90), one("sex", "male", ("male", "female"))
woman = sex == "female"
if age < 18 and (op["clothes"] == "none" or isinstance(op["clothes"], list) and not any("suit" in x for x in op["clothes"])):
    fail("a person under 18 is always made with full clothes", "leave clothes out, or use an outfit: casual, work, elegant, sport")
# altura mediana por idade (m): homem, mulher
GROW = ((1, .76, .74), (2, .87, .86), (5, 1.09, 1.08), (8, 1.28, 1.28), (11, 1.44, 1.45), (13, 1.56, 1.57), (15, 1.70, 1.62), (18, 1.76, 1.63), (90, 1.76, 1.63))
tall = number("height", 1.7, .5, 2.4) if "height" in op else float(np.interp(age, [g[0] for g in GROW], [g[2 if woman else 1] for g in GROW]))
for k, known in (("top", bl_wear.TOPS), ("bottom", bl_wear.BOTTOMS), ("top_color", bl_wear.COLORS), ("bottom_color", bl_wear.COLORS), ("pattern", bl_wear.ALL_PATTERNS)):
    if k in op:
        one(k, None, tuple(known))
face = one("expression", "relaxed", tuple(bl_face.FACES))
# a semente e o proprio pedido: o mesmo pedido da a mesma pessoa, e outro pedido da outro rosto e outra roupa
seed = zlib.crc32(json.dumps({k: v for k, v in op.items() if k not in ("out", "texture", "max_tris", "guides", "expression")}, sort_keys=True).encode()) if "seed" not in op else int(number("seed", 1, 0, 4294967295))
rng, wear_rng = np.random.default_rng([seed, 1]), np.random.default_rng([seed, 2])
muscle, weight = BUILDS[one("build", "average", BUILDS)]
# a extensao mede a idade de 0 a 1: 1 ano, 10 anos, 25 anos e 90 anos
steps = ((1, 0.), (10, .1875), (25, .5), (90, 1.))
macro_age = next(a1 + (age - y0) / (y1 - y0) * (a2 - a1) for (y0, a1), (y1, a2) in zip(steps, steps[1:]) if age <= y1)
races = ("african", "asian", "caucasian")
looks = one("ancestry", "mixed", (*races, "mixed"))
race = dict(zip(races, map(float, rng.dirichlet((4, 4, 4))))) if looks == "mixed" else {r: float(r == looks) for r in races}
macro = dict(TargetService.get_default_macro_info_dict(), gender=0. if woman else 1., age=macro_age, muscle=muscle, weight=weight, proportions=.75, height=.5, race=race)
c.clear()                                                           # a cena inicial do usuario pode trazer cubo, luz e camera
body = HumanService.create_human(macro_detail_dict=macro)
bl_face.identity(TargetService, body, rng, age)
rig = HumanService.add_builtin_rig(body, "game_engine")
hip, ankle = (float((rig.matrix_world @ rig.data.bones[b].head_local).z) for b in ("thigh_l", "foot_l"))

stage = "young" if age < 40 else "middleage" if age < 60 else "old"
skin = pick("skins", op["skin_asset"]) if op.get("skin_asset") else pick("skins", "%s_%s_%s" % (stage, "caucasian" if looks == "mixed" else looks, sex))
wanted, plan = op.get("clothes", "casual"), {}                       # plan: recurso -> {"top": (peca, tecido, cor, estampa), "bottom": ...}
if isinstance(wanted, str):
    if wanted in OUTFITS:
        picks, shoes = bl_wear.choose(op, wanted, woman, age >= 18, wear_rng)
        first = bl_wear.GARMENTS[picks[0][0]][0]
        if [q[0] for q in picks] == ["fitted_tee", "shorts"]:
            first = bl_wear.GARMENTS["shorts"][0]                       # esta bermuda vem com a mesma camiseta, no comprimento certo
        for i, q in enumerate(picks):
            asset = bl_wear.GARMENTS[q[0]][0] if i else first
            if i and (first.startswith("male_casualsuit") and q[0] in ("jeans", "chinos") or first == asset):
                asset = first                                           # a mesma calca vem em todos os conjuntos masculinos
            plan.setdefault(asset, {})["bottom" if i else "top"] = q
        wanted = [*plan, shoes]
    else:
        wanted = [] if wanted == "none" else [wanted]
split, under = hip + .06, ("white", "light_blue", "black", "gray", "burgundy", "navy")[int(wear_rng.integers(6))]
todo = [("eyes", "high-poly" if "high-poly" in LIB["eyes"] else sorted(LIB["eyes"])[0]), ("teeth", "teeth_base")]
todo += [("clothes", n) for n in wanted]
for k, n in (("eyebrows", "eyebrow001"), ("eyelashes", "eyelashes01")):
    if op.get("guides") and LIB[k]:
        todo.append((k, n if n in LIB[k] else sorted(LIB[k])[0]))
pieces = [(kind, name, pick(kind, name)) for kind, name in todo]
objs = [("body", body, skin)]
tall_now = bl_face.mixed(body)[:, 2]                                # altura de cada vertice com as formas do corpo ja somadas


def bare(before, where):
    """a ultima peca posta deixa de esconder a pele nestes vertices; o que ja estava escondido antes dela continua"""
    for g in body.vertex_groups:
        if g.name.startswith("Delete"):
            g.remove([int(i) for i in np.nonzero(where)[0] if int(i) not in before.get(g.name, ())])


for kind, name, path in pieces:
    # sem material da extensao: os materiais sao refeitos abaixo, no que o glTF sabe guardar
    hid = {g.name: {v.index for v in body.data.vertices if any(q.group == g.index for q in v.groups)} for g in body.vertex_groups if g.name.startswith("Delete")}
    o = HumanService.add_mhclo_asset(path, body, asset_type=kind, subdiv_levels=0, material_type="NONE")
    o.name = o.data.name = name if kind == "clothes" else kind
    if name in plan and len(plan[name]) == 1 and len(plan) > 1:         # so metade deste conjunto e usada: a pele que a outra metade cobria volta
        side = next(iter(plan[name]))
        bl_wear.cut(o, side, split)
        bare(hid, tall_now > split + .10 if side == "bottom" else tall_now < split)
    if name.startswith("shoes") and any(q[0] in ("skirt", "shorts") for w in plan.values() for q in w.values()):      # perna de fora: a meia do pacote acaba no tornozelo
        bare(hid, tall_now > ankle + .01)
        c.drop(o, lambda v: v.co.z > ankle + .035)
    mat = None
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            w = line.split()
            if len(w) > 1 and w[0] == "material":
                mat = os.path.join(os.path.dirname(path), w[1])
                break
    if kind == "eyes":
        mat = next((os.path.join(d, f) for r in AssetService.get_asset_roots("eyes") for d, _, fs in os.walk(str(r)) for f in fs if f == op.get("eyes", "brown") + ".mhmat"), mat)
    objs.append((kind, o, mat))
body.name = body.data.name = "body"


# ---- materiais: cor, transparencia e relevo em um Principled so
def skin_tone():
    """as peles do pacote sao duas, quase branca e quase vermelha: o tom sai de uma faixa por ascendencia, sorteado pela semente"""
    a, b = {"african": ("#8a5f49", "#4f3429"), "asian": ("#d8b091", "#b98a68"), "caucasian": ("#dcb39a", "#c4957a"), "mixed": ("#c99e80", "#8f6549")}[looks]
    t = float(rng.uniform())
    return "#" + "".join("%02x" % round(int(a[i:i + 2], 16) * (1 - t) + int(b[i:i + 2], 16) * t) for i in (1, 3, 5))


def textures(mhmat):
    out = {}
    if mhmat and os.path.isfile(mhmat):
        with open(mhmat, encoding="utf-8", errors="replace") as f:
            for line in f:
                w = line.strip().split(None, 1)
                if len(w) == 2 and w[0] in ("diffuseTexture", "normalmapTexture", "aomapTexture"):
                    p = os.path.join(os.path.dirname(mhmat), w[1].strip())
                    if os.path.isfile(p):
                        out[w[0]] = p
    return out


def image(path, data=False):
    im = bpy.data.images.load(path, check_existing=True)
    big = max(im.size)
    lim = int(op.get("texture", 2048))
    if big > lim:
        im.scale(max(1, im.size[0] * lim // big), max(1, im.size[1] * lim // big))
        im.pack()
    if data:
        im.colorspace_settings.name = "Non-Color"
    return im


def occlusion(nt, im):
    """sombra das dobras: o exportador do glTF a le de um grupo com este nome"""
    g = bpy.data.node_groups.get("glTF Material Output")
    if not g:
        g = bpy.data.node_groups.new("glTF Material Output", "ShaderNodeTree")
        g.interface.new_socket("Occlusion", in_out="INPUT", socket_type="NodeSocketFloat")
    n, t = nt.nodes.new("ShaderNodeGroup"), nt.nodes.new("ShaderNodeTexImage")
    n.node_tree, t.image = g, im
    nt.links.new(t.outputs["Color"], n.inputs[0])


ROUGH = {"body": .55, "eyes": .15, "clothes": .85, "teeth": .3, "eyebrows": .8, "eyelashes": .8}
for kind, o, mhmat in objs:
    m = bpy.data.materials.new("skin" if kind == "body" else o.name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Roughness"].default_value = .5 if o.name.startswith("shoes") else ROUGH[kind]
    tx = textures(mhmat)
    tint = (op.get("skin") or skin_tone()) if kind == "body" else None
    if "diffuseTexture" in tx:
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = t0 = image(tx["diffuseTexture"])
        if tint:
            recolor(t.image, tint)
        if kind == "eyes" and os.path.basename(tx["diffuseTexture"]) == "brown_eye.png":
            brown(t.image)
        nt.links.new(t.outputs["Color"], bsdf.inputs["Base Color"])
        if kind in ("eyebrows", "eyelashes"):
            nt.links.new(t.outputs["Alpha"], bsdf.inputs["Alpha"])
        if kind == "eyes":                              # cornea: recorte pela transparencia da imagem
            cut = nt.nodes.new("ShaderNodeMath")
            cut.operation, cut.inputs[1].default_value = "GREATER_THAN", .35
            nt.links.new(t.outputs["Alpha"], cut.inputs[0])
            nt.links.new(cut.outputs[0], bsdf.inputs["Alpha"])
            m.use_backface_culling = False
    if "aomapTexture" in tx:
        occlusion(nt, image(tx["aomapTexture"], True))
    if "normalmapTexture" in tx:
        t, n = nt.nodes.new("ShaderNodeTexImage"), nt.nodes.new("ShaderNodeNormalMap")
        t.image = image(tx["normalmapTexture"], True)
        nt.links.new(t.outputs["Color"], n.inputs["Color"])
        nt.links.new(n.outputs["Normal"], bsdf.inputs["Normal"])
    o.data.materials.clear()
    o.data.materials.append(m)
    if o.name in plan:                                                  # tecidos novos; cada um vira um material, com a mesma imagem
        names, which = bl_wear.redo(o, t0, dict(plan[o.name], split=split, under=under), wear_rng, os.environ.get("KATANA_FABRICS", ""))
        for i, nm in enumerate(names):
            q = m if i == 0 else m.copy()
            q.name = nm
            next(x for x in q.node_tree.nodes if x.type == "BSDF_PRINCIPLED").inputs["Roughness"].default_value = bl_wear.ROUGH[nm.rsplit("_", 1)[1]]
            if i:
                o.data.materials.append(q)
        o.data.polygons.foreach_set("material_index", which)

# ---- malhas prontas: formas somadas, pele coberta pela roupa e geometria auxiliar fora
TargetService.bake_targets(body)
for k, o, _ in objs:
    if k == "teeth":
        bl_face.seat_teeth(o)
bl_face.store(TargetService, body, looks, [(o, p, ("jaw_open",) if k == "teeth" else None) for (k, o, _), (_, _, p) in zip(objs[1:], pieces) if k in ("teeth", "eyebrows", "eyelashes")])
for _, o, _ in objs:
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    for md in list(o.modifiers):
        if md.type == "MASK":
            bpy.ops.object.modifier_apply(modifier=md.name)
        elif md.type == "SUBSURF":
            o.modifiers.remove(md)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    if o.name.startswith("shoes"):                                  # meia por baixo da calca: some acima da barra, para nao furar o pano
        for side in (-1, 1):
            z = [v.co.z for k, q, _ in objs if k == "clothes" and not q.name.startswith("shoes") for v in q.data.vertices if v.co.x * side > 0]
            if z:
                bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.x * side > 0 and v.co.z > min(z) + .02], context="VERTS")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(o.data)
    bm.free()
    for p in o.data.polygons:
        p.use_smooth = True


# ---- triangulos: cada peca encolhe na mesma proporcao; olhos e dentes primeiro
def tris(o):
    return len(o.data.polygons)


limit = int(number("max_tris", 200000, 1, 200000))
total = sum(tris(o) for _, o, _ in objs)
if total > limit:
    small = [o for k, o, _ in objs if k in ("eyes", "teeth")]
    rest = [o for _, o, _ in objs if o not in small]
    s0, r0 = sum(map(tris, small)), sum(map(tris, rest))
    ks = min(1., max(.12, .5 * limit / total))
    kr = (limit * .985 - s0 * ks) / r0
    if kr < .08:
        fail("%d triangles are too few for this person" % limit, "set max_tris to %d" % (int(total * .1) // 1000 * 1000 + 3000))
    for o in small + rest:
        k = ks if o in small else kr
        if k < 1:
            bpy.context.view_layer.objects.active = o
            md = o.modifiers.new("reduce", "DECIMATE")
            md.ratio = k
            o.modifiers.move(len(o.modifiers) - 1, 0)
            bpy.ops.object.modifier_apply(modifier=md.name)

# ---- esqueleto: nomes e papeis do formato do katana (os grupos de vertices acompanham o nome do osso)
for b in rig.data.bones:
    base, side = (b.name[:-2], b.name[-1].upper()) if b.name[-2:] in ("_l", "_r") else (b.name, "")
    if base in BONES:
        new, role = BONES[base]
    else:                                                           # dedos: index_01 -> index_1
        f, _, n = base.rpartition("_")
        new, role = "%s_%d" % (f, int(n)), "finger"
    b.name = new + ("_" + side if side else "")
    b["role"] = role
for _, o, _ in objs:
    for g in [g for g in o.vertex_groups if g.name not in rig.data.bones]:
        o.vertex_groups.remove(g)

# ---- altura pedida, chao em zero, centro nos pes
bpy.context.view_layer.update()
P = c.points()
lo, hi = P.min(0), P.max(0)
head = [o for k, o, _ in objs if k == "body"][0]
top = max((head.matrix_world @ v.co).z for v in head.data.vertices)     # a altura e da pessoa
s = tall / (top - float(lo[2]))
fit = Matrix.Translation((0, 0, -float(lo[2]) * s)) @ Matrix.Scale(s, 4)
where = {o: fit @ o.matrix_world for o in [rig] + [o for _, o, _ in objs]}     # escala dentro da malha e dos ossos: o motor de jogo recebe tudo sem transformacao
for o, m in where.items():
    o.data.transform(m)
    o.matrix_parent_inverse = Matrix()
    o.matrix_basis = Matrix()
    if o.type == "MESH":
        bl_face.finish(o, s, face)
    for k in [k for k in o.keys() if k.startswith(("MPFB", "Mh"))]:
        del o[k]
rig.name = rig.data.name = "rig"
H = (top - float(lo[2])) * s
bmi = float(np.interp(age, (2, 8, 18, 30), (16.3, 15.9, 21.5, 23.5))) * {"slim": .82, "average": 1., "athletic": 1.06, "strong": 1.22, "heavy": 1.42}[op.get("build", "average")]
rig["body"] = {"species": "human", "sex": sex, "age": age, "height": round(H, 4)}
rig["collision"] = {"shape": "capsule", "size": [round(.27 * H, 3), round(H, 3), round(.17 * H, 3)], "mass": round(bmi * H * H, 1)}

keep = {rig} | {o for _, o, _ in objs}
for o in list(bpy.data.objects):
    if o not in keep:
        bpy.data.objects.remove(o, do_unlink=True)
bpy.ops.export_scene.gltf(filepath=op["out"], export_format="GLB", export_yup=True, export_apply=False, export_extras=True, export_animations=False, export_image_format="AUTO")
said = ["%s %s%s" % (q[2], "" if q[3] == "plain" else q[3] + " ", q[0]) for w in plan.values() for q in w.values()] + [w for w in wanted if w not in plan]
print("HUMAN made: %s, %g years, %.2f m, %d triangles, %d bones, %s face, wearing %s" % (sex, age, H, sum(tris(o) for _, o, _ in objs), len(rig.data.bones), face, ", ".join(said) or "nothing"))
