"""Um veiculo em .glb (com _lod1.._lod4 e _col ao lado) vira o fragmento do GTA, pela extensao Sollumz instalada no Blender.
  blender -b --python export.py -- '{"glb":"truck.glb","name":"wedge","out":"dir","format":"CWXML"|"NATIVE","mass":3100,"dry":false}'
Sem o Sollumz (ou com "dry") monta e confere armadura, pesos, niveis, colisao e texturas, grava <name>.blend, <name>.ytd.xml e os .dds, e para ai com codigo 3.
Este arquivo nao tem codigo do Sollumz: so usa o que ele registra no Blender. Escrito contra a versao 2.9.1 lida na internet; o ramo que
exporta NAO foi executado ainda. O Sollumz e GPL e nao vem com o katana (README.md)."""
import importlib
import json
import math
import os
import re
import sys
import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import textures  # noqa: E402

LODS = ["sollumz_veryhigh", "sollumz_high", "sollumz_medium", "sollumz_low", "sollumz_verylow"]
WHEELS = ("wheel_lf", "wheel_rf", "wheel_lr", "wheel_rr")
# limite de giro em graus (eixo, minimo, maximo); sem ele o Sollumz nao cria a junta e a porta nao abre
JOINT = {"door_dside_f": ("z", -65, 0), "door_dside_r": ("z", -65, 0), "door_pside_f": ("z", 0, 65), "door_pside_r": ("z", 0, 65), "bonnet": ("x", 0, 55), "boot": ("x", -90, 0)}
SHARE = {"chassis": .72, "wheel": .02, "door": .025, "bonnet": .03, "boot": .03, "window": .002, "windscreen": .004}      # parte da massa total por peca


def log(*a):
    print("FIVEM", *a, flush=True)


def load(path):
    """importa um .glb; devolve (nos vazios com nome de osso: matriz e pai, malhas com o osso de cada uma)"""
    old = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in old]
    bpy.context.view_layer.update()
    clean = lambda s: re.sub(r"\.\d{3}$", "", s)
    bones = {clean(o.name): (o.matrix_world.copy(), clean(o.parent.name) if o.parent else None) for o in new if o.type == "EMPTY"}
    meshes = []
    for o in new:
        if o.type != "MESH":
            continue
        up = o.parent
        while up and up.type != "EMPTY":
            up = up.parent
        me = o.data.copy()
        me.transform(o.matrix_world)
        meshes.append((clean(up.name) if up else "chassis", me))
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
    return bones, meshes


def armature(name, bones):
    arm = bpy.data.armatures.new(name)
    ob = bpy.data.objects.new(name, arm)
    bpy.context.scene.collection.objects.link(ob)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT")
    order, left = [], dict(bones)
    if "chassis" not in left:
        raise SystemExit("FIVEM error: the model has no node named chassis")
    order.append("chassis")
    left.pop("chassis")
    while left:      # pai antes do filho, chassis primeiro: a ordem dos ossos e a do arquivo
        now = [b for b in left if left[b][1] not in left]
        if not now:
            raise SystemExit("FIVEM error: the hierarchy has a loop")
        for b in now:
            order.append(b)
            left.pop(b)
    for b in order:
        e = arm.edit_bones.new(b)
        at = bones[b][0].translation
        e.head, e.tail = at, at + Vector((0, .1, 0))      # osso ao longo de +Y e sem rolagem: eixos iguais aos do mundo
        e.roll = 0
        if b != "chassis":
            up = bones[b][1]
            e.parent = arm.edit_bones[up if up in order else "chassis"]
    bpy.ops.object.mode_set(mode="OBJECT")
    for b, (axis, lo, hi) in JOINT.items():
        if b in ob.pose.bones:
            c = ob.pose.bones[b].constraints.new("LIMIT_ROTATION")
            c.owner_space = "LOCAL"
            for a in "xyz":
                setattr(c, "use_limit_" + a, True)
            setattr(c, "min_" + axis, math.radians(lo))
            setattr(c, "max_" + axis, math.radians(hi))
    return ob


def spec(mat):
    k = mat.get("katana") if mat else None
    return dict(k) if k is not None else {}


def layers(me):
    """nomes que o jogo espera: UVMap 0 e 1, Color 1 (alfa = numero da luz). A pintura usa o segundo UV para o desenho."""
    if not me.uv_layers:
        me.uv_layers.new(name="UVMap 0")
    me.uv_layers[0].name = "UVMap 0"
    n = len(me.loops)
    uv = np.empty(n * 2, np.float32)
    me.uv_layers[0].uv.foreach_get("vector", uv)
    while len(me.uv_layers) > 1:
        me.uv_layers.remove(me.uv_layers[1])
    me.uv_layers.new(name="UVMap 1").uv.foreach_set("vector", uv)
    for c in list(me.color_attributes):
        me.color_attributes.remove(c)
    light = np.array([int(spec(m).get("light_id", 0)) for m in me.materials] or [0], np.float32)
    mi = np.zeros(len(me.polygons), np.int32)
    me.polygons.foreach_get("material_index", mi)
    tot = np.zeros(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_total", tot)
    col = np.ones((n, 4), np.float32)
    col[:, 3] = np.repeat(light[mi], tot) / 255
    me.color_attributes.new("Color 1", "BYTE_COLOR", "CORNER").data.foreach_set("color_srgb", col.ravel())


def merge(parts, name, order=None):
    """junta malhas numa so; order = lista de ossos para os pesos (corpo), None = sem pesos (roda)"""
    obs = []
    for bone, me in parts:
        ob = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(ob)
        if order is not None:
            ob.vertex_groups.new(name=bone).add(range(len(me.vertices)), 1.0, "REPLACE")
        obs.append(ob)
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1:
        bpy.ops.object.join()
    ob = obs[0]
    ob.name = ob.data.name = name
    tri = ob.modifiers.new("t", "TRIANGULATE")
    tri.keep_custom_normals = True
    bpy.ops.object.modifier_apply(modifier="t")
    layers(ob.data)
    return ob


def follow(ob, arm, bone):
    c = ob.constraints.new("COPY_TRANSFORMS")
    c.target, c.subtarget = arm, bone
    c.mix_mode, c.target_space, c.owner_space = "BEFORE_FULL", "POSE", "LOCAL"


def share(bone):
    for k, v in SHARE.items():
        if bone.startswith(k):
            return v
    return .01


def pixels(img, limit=4096):
    w, h = img.size
    a = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(a)
    return np.rint(np.clip(a.reshape(h, w, 4)[::-1], 0, 1) * 255).astype(np.uint8)


def flat(r, g, b, a=1.0):
    enc = lambda v: 12.92 * v if v < .0031308 else 1.055 * v ** (1 / 2.4) - .055
    px = np.empty((16, 16, 4), np.uint8)
    px[:] = [round(255 * min(1, max(0, enc(v)))) for v in (r, g, b)] + [round(255 * a)]
    return px


def images(name, glb, mats):
    """uma textura por material: a imagem do GLB ou a cor lisa. A pintura sai branca (a cor vem do jogo) com o desenho a parte."""
    out, use = {}, {}
    sign = glb[:-4] + "_sign_1.png"
    for m in mats:
        s, bsdf = spec(m), next((n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None) if m.node_tree else None
        col = bsdf.inputs["Base Color"] if bsdf else None
        key = "%s_%s" % (name, re.sub(r"\W", "_", m.name.split(".")[0].lower()))
        img = next((n.image for n in m.node_tree.nodes if n.type == "TEX_IMAGE" and n.image), None) if m.node_tree else None
        if s.get("layer") == "PRIMARY" and os.path.exists(sign):
            out[key] = flat(1, 1, 1)
            out[name + "_sign_1"] = pixels(bpy.data.images.load(sign))
            use[m.name] = {"DiffuseSampler": key, "DiffuseSampler2": name + "_sign_1"}
        else:
            c = col.default_value if col else (.5, .5, .5, 1)
            out[key] = pixels(img) if img else flat(*c[:3], bsdf.inputs["Alpha"].default_value if bsdf else 1)
            use[m.name] = {"DiffuseSampler": key}
    out[name + "_spec"] = flat(.8, .8, .8)
    return out, use


def sollumz():
    for k in bpy.context.preferences.addons.keys():
        if "sollumz" in k.lower():
            return k
    return None


def dress(add, arm, drawable, body, wheels, cols, use, folder, op):
    """marca tudo com os tipos do Sollumz; os nomes sao os da versao 2.9.1"""
    mod = lambda p: importlib.import_module(add + "." + p)
    make, cmat, draw = mod("ydr.shader_materials"), mod("ybn.collision_materials"), mod("tools.drawablehelper")
    arm.sollum_type, drawable.sollum_type = "sollumz_fragment", "sollumz_drawable"
    dp = drawable.drawable_properties
    dp.lod_dist_high, dp.lod_dist_med, dp.lod_dist_low, dp.lod_dist_vlow = 35, 80, 160, 500
    ready = {}

    def shader(m):
        if m.name not in ready:
            s = spec(m)
            n = make.create_shader(s.get("gta", "vehicle_generic") + ".sps")
            n.name = m.name + "_gta"
            for node in n.node_tree.nodes:
                if node.type != "TEX_IMAGE":
                    continue
                t = use.get(m.name, {}).get(node.name) or (op["name"] + "_spec" if node.name == "SpecSampler" else None)
                if t:
                    node.image = bpy.data.images.load(os.path.join(folder, t + ".dds"), check_existing=True)
                    node.texture_properties.embedded = False
            if s.get("layer") and hasattr(n, "sz_paint_layer"):
                n.sz_paint_layer = s["layer"]
            ready[m.name] = n
        return ready[m.name]

    for lod_objs in [body] + list(wheels.values()):
        top = lod_objs[min(lod_objs)]
        top.sollum_type = "sollumz_drawable_model"
        for k, o in sorted(lod_objs.items()):
            for i, m in enumerate(o.data.materials):
                o.data.materials[i] = shader(m)
        for k, o in sorted(lod_objs.items()):
            top.sz_lods.get_lod(LODS[k]).mesh = o.data
            if o is not top:
                bpy.data.objects.remove(o, do_unlink=True)
        top.sz_lods.active_lod_level = LODS[1] if 1 in lod_objs else LODS[min(lod_objs)]
    for w in wheels.values():
        w[min(w)].sollumz_is_physics_child_mesh = True
    names = [c.name for c in cmat.collisionmats]
    comp = cols[0].parent
    comp.sollum_type = "sollumz_bound_composite"
    for o in cols:
        o.sollum_type = "sollumz_bound_geometry"
        want = spec(o.data.materials[0]).get("gta_collision", "CAR_METAL") if o.data.materials else "CAR_METAL"
        o.data.materials.clear()
        o.data.materials.append(cmat.create_collision_material_from_index(names.index(want)))
        o.child_properties.mass = o["mass"]
        if want.startswith("CAR_GLASS"):
            o.child_properties.shattermap_mode = "MANUAL_NO_SHATTERMAP"
        for f in ("vehicle_not_bvh",):
            setattr(o.composite_flags1, f, True)
        for f in ("map_weapon", "map_dynamic", "map_vehicle", "vehicle_not_bvh", "vehicle_bvh", "ped", "ragdoll", "object", "projectile", "explosion", "test_weapon", "test_camera", "test_ai", "test_script"):
            setattr(o.composite_flags2, f, True)
    solid = {o["bone"] for o in cols}
    for b in arm.data.bones:
        draw.set_recommended_bone_properties(b)
        if b.name in solid:
            b.sollumz_use_physics = True


def main():
    op = json.loads(sys.argv[sys.argv.index("--") + 1])
    glb, name, out = os.path.abspath(op["glb"]), op["name"], os.path.abspath(op["out"])
    if not re.fullmatch(r"[a-z][a-z0-9_]{0,23}", name):
        raise SystemExit("FIVEM error: name takes a-z 0-9 _")
    os.makedirs(out, exist_ok=True)
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    files = {0: glb}
    for k in range(1, 5):
        p = "%s_lod%d.glb" % (glb[:-4], k)
        if os.path.exists(p):
            files[k] = p
    colf = glb[:-4] + "_col.glb"
    if not os.path.exists(colf):
        raise SystemExit("FIVEM error: no collision model: " + colf)
    if 1 not in files:
        files = {1: glb}      # sem copias: o proprio modelo e o nivel principal
    arm, order, body, wheels, bones = None, None, {}, {}, None
    for k, p in sorted(files.items()):
        b, meshes = load(p)
        if arm is None:
            bones, arm = b, armature(name, b)
            order = [x.name for x in arm.data.bones]
            drawable = bpy.data.objects.new(name + ".mesh", None)
            bpy.context.scene.collection.objects.link(drawable)
            drawable.parent = arm
        rest = [(x if x in order else "chassis", me) for x, me in meshes if not x.startswith("wheel_")]
        body[k] = merge(rest, "%s_body_%d" % (name, k), order)
        body[k].parent = drawable
        body[k].modifiers.new("skeleton", "ARMATURE").object = arm
        for w in ("wheel_lf",):      # o jogo repete a roda da frente esquerda nas outras tres
            mine = [(x, me) for x, me in meshes if x == w]
            if not mine:
                continue
            for _, me in mine:
                me.transform(Matrix.Translation(-bones[w][0].translation))
            o = merge(mine, "%s_%s_%d" % (name, w, k))
            o.parent = drawable
            follow(o, arm, w)
            wheels.setdefault(w, {})[k] = o
        log("level %d: body %d triangles, %d bones with mesh, wheel %d triangles" % (k, len(body[k].data.polygons), len(body[k].vertex_groups), len(wheels["wheel_lf"][k].data.polygons) if k in wheels.get("wheel_lf", {}) else 0))
    comp = bpy.data.objects.new(name + ".col", None)
    bpy.context.scene.collection.objects.link(comp)
    comp.parent = arm
    cols, parts = [], [(x if x in order else "chassis", me) for x, me in load(colf)[1]]
    total = sum(share(b) for b in {b for b, _ in parts})
    for i, (b, me) in enumerate(parts):
        me.transform(Matrix.Translation(-bones[b][0].translation))
        o = bpy.data.objects.new("%s.col.%d" % (b, i), me)
        bpy.context.scene.collection.objects.link(o)
        o.parent = comp
        o["bone"], o["mass"] = b, op.get("mass", 2200) * share(b) / total / sum(1 for x, _ in parts if x == b)
        follow(o, arm, b)
        cols.append(o)
    bpy.context.view_layer.update()
    # o que foi montado tem de cair no mesmo lugar do modelo
    far = 0
    for w in wheels:
        for o in wheels[w].values():
            far = max(far, (o.matrix_world.translation - bones[w][0].translation).length)
    for o in cols:
        far = max(far, (o.matrix_world.translation - bones[o["bone"]][0].translation).length)
    if far > 1e-4:
        raise SystemExit("FIVEM error: a part is %.4f m away from its bone" % far)
    log("collision: %d solids on %d bones, %.0f kg" % (len(cols), len({o["bone"] for o in cols}), sum(o["mass"] for o in cols)))
    mats = {m.name: m for lod in [body] + list(wheels.values()) for o in lod.values() for m in o.data.materials if m}
    mats = {m.name: m for m in mats.values()}
    px, use = images(name, glb, mats.values())
    textures.dictionary(out, name, px)
    log("textures: %d in %s.ytd.xml" % (len(px), name))
    add = sollumz()
    if op.get("dry") or not add:
        for o in cols:
            o.hide_render = True
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, name + ".blend"))
        log("NOT EXPORTED:", "dry run" if op.get("dry") else "the Sollumz extension is not installed in this Blender (plugins/fivem/README.md)")
        log("the assembled scene is in", os.path.join(out, name + ".blend"))
        sys.stdout.flush()
        os._exit(3)
    dress(add, arm, drawable, body, wheels, cols, use, os.path.join(out, name), op)
    arm.name = name
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.sollumz.export_assets(directory=out, direct_export=True, use_custom_settings=True, target_formats={op.get("format", "CWXML")}, target_versions={"GEN8"}, limit_to_selected=True, export_ytyps=False, export_ymaps=False, export_ytds=False)
    ext = ".yft" if op.get("format") == "NATIVE" else ".yft.xml"
    miss = [f for f in (name + ext, name + "_hi" + ext) if not os.path.exists(os.path.join(out, f))]
    if miss:
        raise SystemExit("FIVEM error: Sollumz did not write " + ", ".join(miss) + "; read its messages above")
    log("exported:", ", ".join(sorted(f for f in os.listdir(out) if f.startswith(name))))


main()
