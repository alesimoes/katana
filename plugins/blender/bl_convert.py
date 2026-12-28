# Roda dentro do Blender: le um modelo, ajusta (altura, chao, giro, triangulos) e grava em outro formato.
import bpy, math, os, sys
from mathutils import Matrix
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bl_common as c

op = c.options()
c.load(op["file"])


def tris():
    n = 0
    for o in c.meshes():
        o.data.calc_loop_triangles()
        n += len(o.data.loop_triangles)
    return n


def move_roots(m):
    for o in bpy.context.scene.objects:
        if o.parent is None:
            o.matrix_world = m @ o.matrix_world
    bpy.context.view_layer.update()


if op.get("rotate_z"):
    move_roots(Matrix.Rotation(math.radians(op["rotate_z"]), 4, "Z"))
if op.get("height"):
    P = c.points()
    h = float(P[:, 2].max() - P[:, 2].min())
    if h <= 0:
        raise RuntimeError("the model is flat: its height is 0, so it cannot be scaled to a height")
    move_roots(Matrix.Scale(op["height"] / h, 4))
if op.get("ground"):
    P = c.points()
    lo, hi = P.min(0), P.max(0)
    move_roots(Matrix.Translation((-float(lo[0] + hi[0]) / 2, -float(lo[1] + hi[1]) / 2, -float(lo[2]))))
if op.get("max_tris"):
    before = tris()
    if before > op["max_tris"]:
        for o in c.meshes():
            if o.data.shape_keys:
                print("CONVERT note: %s has shape keys and was not reduced" % o.name)
                continue
            if o.data.users > 1:
                o.data = o.data.copy()
            bpy.context.view_layer.objects.active = o
            md = o.modifiers.new("reduce", "DECIMATE")
            md.ratio = op["max_tris"] / before
            o.modifiers.move(len(o.modifiers) - 1, 0)       # antes do esqueleto
            bpy.ops.object.modifier_apply(modifier=md.name)
    print("CONVERT triangles: %d -> %d" % (before, tris()))

out, ext = op["out"], os.path.splitext(op["out"])[1].lower()
if ext == ".glb":
    kw = dict(filepath=out, export_format="GLB", export_yup=True, export_apply=False, export_extras=True)
    if bpy.data.actions:
        kw["export_animations"] = True
        if any(o.animation_data and o.animation_data.nla_tracks for o in bpy.data.objects):
            kw["export_animation_mode"] = "NLA_TRACKS"
    else:
        kw["export_apply"] = not any(o.data.shape_keys for o in c.meshes())
    bpy.ops.export_scene.gltf(**kw)
elif ext == ".fbx":
    bpy.ops.export_scene.fbx(filepath=out, path_mode="COPY", embed_textures=True)
elif ext == ".obj":
    bpy.ops.wm.obj_export(filepath=out, path_mode="COPY")
elif ext == ".stl":
    bpy.ops.wm.stl_export(filepath=out)
elif ext == ".blend":
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=out, copy=True)
print("CONVERT wrote %s" % out)
