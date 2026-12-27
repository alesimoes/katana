# Roda dentro do Blender: fotos de um modelo, varias vistas numa prancha so. Luz neutra, fundo cinza, camera ortografica.
import bpy, math, os, sys
import numpy as np
from mathutils import Vector
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bl_common as c

op = c.options()
c.load(op["file"])
sc = bpy.context.scene
if op.get("animation"):
    act = bpy.data.actions.get(op["animation"])
    if not act:
        raise RuntimeError("no animation named %r; the file has: %s" % (op["animation"], ", ".join(a.name for a in bpy.data.actions) or "none"))
    for o in bpy.data.objects:
        if o.animation_data:
            for t in o.animation_data.nla_tracks:
                t.mute = True
            if o.type == "ARMATURE" or not any(x.type == "ARMATURE" for x in bpy.data.objects):
                o.animation_data.action = act
                if getattr(act, "slots", None):
                    o.animation_data.action_slot = act.slots[0]
if "frame" in op:
    sc.frame_set(op["frame"])
for o in list(bpy.data.objects):
    if o.type in ("LIGHT", "CAMERA"):
        bpy.data.objects.remove(o, do_unlink=True)

P = c.points()
lo, hi = P.min(0), P.max(0)
R = max(float(np.linalg.norm(hi - lo)), 1e-4)
sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.cycles.samples = op["samples"]
try:
    sc.cycles.use_denoising = True
except Exception:
    pass
sc.cycles.max_bounces = 4
sc.cycles.transparent_max_bounces = 64      # cabelo em cartoes: com o limite padrao o raio morre e pinta de preto
sc.render.use_compositing = False
sc.render.use_sequencer = False
sc.render.film_transparent = True
sc.render.resolution_x = sc.render.resolution_y = op["size"]
sc.render.resolution_percentage = 100
sc.render.image_settings.file_format = "PNG"
sc.render.image_settings.color_mode = "RGBA"
sc.view_settings.view_transform = "Standard"
sc.view_settings.exposure = 0
w = bpy.data.worlds.new("photo")
sc.world = w
if not w.node_tree:
    w.use_nodes = True
bg = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
bg.inputs[0].default_value = (0.8, 0.85, 0.9, 1)
bg.inputs[1].default_value = 0.5
cd = bpy.data.cameras.new("photo")
cd.type = "ORTHO"
cam = bpy.data.objects.new("photo", cd)
sc.collection.objects.link(cam)
sc.camera = cam
cd.clip_start, cd.clip_end = R * 0.01, R * 10
sun_d = bpy.data.lights.new("photo", "SUN")
sun_d.energy, sun_d.angle = 2.0, 0.2
sun = bpy.data.objects.new("photo_sun", sun_d)
sc.collection.objects.link(sun)

# angulo em volta do modelo (0 = de frente: o modelo olha para -Y) e elevacao da camera
VIEWS = {"front": (0, 0), "threequarter": (35, 12), "right": (-90, 0), "left": (90, 0), "back": (180, 0), "top": (0, 89.9), "head": (20, 3)}
S, cells = op["size"], []
for name in op["views"]:
    az, el = (math.radians(v) for v in VIEWS[name])
    d = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el)))
    Q = P[P[:, 2] > hi[2] - 0.2 * (hi[2] - lo[2])] if name == "head" else P
    rot = (-d).to_track_quat("-Z", "Y")
    M = np.array(rot.to_matrix())
    q = Q @ M                                   # coordenadas nos eixos da camera
    a, b = q.min(0), q.max(0)
    mid = Vector(M @ ((a + b) / 2))
    cam.rotation_euler = rot.to_euler()
    cam.location = mid + d * R * 3
    cd.ortho_scale = max(float(b[0] - a[0]), float(b[1] - a[1]), 1e-4) * 1.08
    sun.rotation_euler = (rot @ Vector((0.5, 0.7, 1)).to_track_quat("Z", "Y")).to_euler()
    tmp = os.path.join(bpy.app.tempdir, name + ".png")
    sc.render.filepath = tmp
    bpy.ops.render.render(write_still=True)
    im = bpy.data.images.load(tmp, check_existing=False)
    px = np.empty(S * S * 4, np.float32)
    im.pixels.foreach_get(px)
    px = px.reshape(S, S, 4)
    al = px[..., 3:]
    cover = float((al > 0.5).mean())
    rgb = px[..., :3]
    mean = (rgb * al).sum((0, 1)) / max(float(al.sum()), 1e-6)
    cell = rgb * al + 0.42 * (1 - al)
    cell[:2] = cell[:, :2] = 0.15               # borda entre as vistas
    cells.append(cell)
    print("PHOTO view %s: model covers %.0f%% of the frame, mean colour (%d, %d, %d)" % ((name, cover * 100) + tuple(int(v * 255) for v in mean)))

cols = 1 if len(cells) == 1 else 2 if len(cells) <= 4 else 3
rows = (len(cells) + cols - 1) // cols
sheet = np.full((rows * S, cols * S, 4), 1.0, np.float32)
sheet[..., :3] = 0.15
for k, cell in enumerate(cells):
    r, q = divmod(k, cols)
    y = (rows - 1 - r) * S                      # a linha 0 da imagem fica embaixo
    sheet[y:y + S, q * S:(q + 1) * S, :3] = cell
res = bpy.data.images.new("sheet", cols * S, rows * S, alpha=False)
res.pixels.foreach_set(sheet.ravel())
res.filepath_raw = op["out"]
res.file_format = "PNG" if op["out"].lower().endswith(".png") else "JPEG"
res.save()
print("PHOTO sheet %d columns x %d rows, left to right, top to bottom: %s" % (cols, rows, ", ".join(op["views"])))
