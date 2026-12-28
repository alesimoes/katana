# Roda dentro do Blender: fotografa um veiculo em estudio escuro com faixas de luz (e o que mostra preto brilhante). Cycles no processador.
import bpy, math, os
from mathutils import Vector

VIEWS = {"front34": ((-4.9, 6.6, 1.55), (0, .15, .78), 50), "side": ((-12.5, 0, 1.15), (0, 0, .86), 64), "rear34": ((-5.0, -6.7, 1.95), (0, -.15, .80), 50), "front": ((0, 11, 1.25), (0, 0, .85), 85),
         "rear": ((0, -11, 1.4), (0, 0, .85), 85), "top": ((-4.5, 5.5, 6.5), (0, 0, .7), 50), "wheel": ((-3.2, 2.9, .75), (-.9, 1.7, .55), 60), "cabin": ((-.2, -.45, 1.52), (-.15, 1.1, 1.0), 20), "right": ((4.9, 6.6, 1.55), (0, .15, .78), 50),
         "mirror": ((-2.4, 2.0, 2.0), (-.95, 1.05, 1.12), 60), "tail": ((-2.6, -4.6, 1.35), (-.6, -2.6, .95), 50), "nose": ((-1.4, 5.0, 1.15), (-.25, 2.5, .80), 50)}


def panel(at, look, size, power, color=(1, 1, 1)):
    l = bpy.data.lights.new("s", "AREA")
    l.shape, l.size, l.size_y, l.energy, l.color = "RECTANGLE", size[0], size[1], power, color
    o = bpy.data.objects.new("studio_light", l)
    o.location = at
    o.rotation_euler = (Vector(look) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    bpy.context.collection.objects.link(o)
    return o


def shoot(op, out, name):
    sc = bpy.context.scene
    mine = []
    w = sc.world or bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (.011, .012, .015, 1)
    m = bpy.data.materials.new("floor")
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value, b.inputs["Roughness"].default_value = (.055, .056, .06, 1), .22
    bpy.ops.mesh.primitive_plane_add(size=80)
    f = bpy.context.object
    f.data.materials.append(m)
    mine.append(f)
    mine += [panel((0, .2, 1.70), (0, .2, 0), (.5, 1.2), 7), panel((-5.5, -.5, 7.0), (0, 0, 1.2), (9, 3), 130), panel((5.5, -.5, 7.0), (0, 0, 1.2), (9, 3), 130), panel((0, 0, 5.2), (0, 0, 0), (3.0, 7.5), 620), panel((-6.5, .5, 3.0), (0, 0, .7), (8.5, .9), 330), panel((6.5, .5, 3.0), (0, 0, .7), (8.5, .9), 330), panel((-4.5, 7.5, 2.2), (0, 1.5, .8), (5, 1.0), 220, (.92, .96, 1)),
             panel((4.5, 7.5, 2.2), (0, 1.5, .8), (5, 1.0), 220, (.92, .96, 1)), panel((0, -9, 2.8), (0, -2, .9), (6.5, 1.2), 300), panel((-9.5, 0, .9), (0, 0, .8), (11, .35), 90)]
    mine[1].visible_camera = mine[1].visible_glossy = mine[1].visible_transmission = False      # luz de dentro da cabine
    # o vidro do glTF e mistura por alfa e perde o reflexo; na foto entra vidro escuro de verdade
    for g in bpy.data.materials:
        if g.name.split(".")[0] == "glass":
            nt = g.node_tree
            keep = nt.nodes["Principled BSDF"]
            tr, gl, mx, fr = (nt.nodes.new("ShaderNode" + n) for n in ("BsdfTransparent", "BsdfGlossy", "MixShader", "Fresnel"))
            tr.inputs[0].default_value, gl.inputs["Roughness"].default_value, fr.inputs[0].default_value = (.52, .55, .58, 1), .01, 1.55
            nt.links.new(fr.outputs[0], mx.inputs[0]); nt.links.new(tr.outputs[0], mx.inputs[1]); nt.links.new(gl.outputs[0], mx.inputs[2])
            sink = nt.nodes["Material Output"].inputs[0]
            nt.links.new(mx.outputs[0], sink)
            mine.append((nt, [tr, gl, mx, fr], keep.outputs[0], sink))
    sc.render.engine = "CYCLES"
    sc.cycles.device, sc.cycles.samples, sc.cycles.use_denoising = "CPU", op.get("samples", 48), True
    sc.cycles.max_bounces, sc.cycles.transparent_max_bounces = 8, 12
    sc.render.resolution_x, sc.render.resolution_y = op.get("size", [1280, 720])
    sc.render.resolution_percentage = 100
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.look = "None"
    sc.view_settings.exposure = op.get("exposure", 0)
    sc.render.image_settings.file_format = "PNG"
    cam = bpy.data.cameras.new("c")
    co = bpy.data.objects.new("studio_cam", cam)
    bpy.context.collection.objects.link(co)
    mine.append(co)
    sc.camera = co
    views = op["shots"] if isinstance(op["shots"], list) else ["front34", "side", "rear34"]
    for v in views:
        at, look, lens = VIEWS[v]
        co.location, cam.lens = at, lens
        co.rotation_euler = (Vector(look) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        cam.clip_start = .02
        sc.render.filepath = os.path.join(out, "%s_%s.png" % (name, v))
        bpy.ops.render.render(write_still=True)
        print("TRUCK picture " + sc.render.filepath)
    for x in mine:
        if isinstance(x, tuple):
            nt, ns, src, sink = x
            nt.links.new(src, sink)
            for n in ns:
                nt.nodes.remove(n)
        else:
            bpy.data.objects.remove(x, do_unlink=True)
