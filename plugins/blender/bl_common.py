# Roda dentro do Blender: partes comuns de photo.py e convert.py.
import bpy, json, os, sys


def options():
    return json.loads(sys.argv[sys.argv.index("--") + 1])


def clear():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)


def load(path):
    ext = os.path.splitext(path)[1].lower()
    if ext == ".blend":
        bpy.ops.wm.open_mainfile(filepath=path, load_ui=False, use_scripts=False)
    else:
        clear()
        if ext in (".glb", ".gltf"):
            bpy.ops.import_scene.gltf(filepath=path)
        elif ext == ".fbx":
            bpy.ops.wm.fbx_import(filepath=path) if hasattr(bpy.types, "WM_OT_fbx_import") else bpy.ops.import_scene.fbx(filepath=path)
        elif ext == ".obj":
            bpy.ops.wm.obj_import(filepath=path)
        elif ext == ".stl":
            bpy.ops.wm.stl_import(filepath=path)
        elif ext == ".ply":
            bpy.ops.wm.ply_import(filepath=path)
        else:
            raise RuntimeError("unsupported file type " + ext)
    drop_bone_shapes()
    if not meshes():
        raise RuntimeError("no mesh was found in " + path)


def drop_bone_shapes():
    # o importador de glTF cria uma malha para desenhar os ossos; nao faz parte do modelo
    c = bpy.data.collections.get("glTF_not_exported")
    shapes = set(c.objects) if c else set()
    for a in [o for o in bpy.data.objects if o.type == "ARMATURE"]:
        for b in a.pose.bones:
            if b.custom_shape:
                shapes.add(b.custom_shape)
                b.custom_shape = None
    for o in shapes:
        bpy.data.objects.remove(o, do_unlink=True)


def meshes():
    return [o for o in bpy.context.scene.objects if o.type == "MESH" and not o.hide_render]


def drop(o, gone):
    """apaga os vertices em que gone(v) vale"""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if gone(v)], context="VERTS")
    bm.to_mesh(o.data)
    bm.free()


def points():
    """Vertices de todas as malhas no mundo, com modificadores e pose."""
    import numpy as np
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    out = []
    for o in meshes():
        e = o.evaluated_get(dg)
        me = e.to_mesh()
        if len(me.vertices):
            v = np.empty(len(me.vertices) * 3, np.float32)
            me.vertices.foreach_get("co", v)
            m = np.array(e.matrix_world)
            out.append(v.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3])
        e.to_mesh_clear()
    if not out:
        raise RuntimeError("the meshes have no vertices")
    return np.concatenate(out)
