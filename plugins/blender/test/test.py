#!/usr/bin/env python3
"""Testes do plugin do Blender. Sem argumentos usa um Blender de mentira; --real /caminho/do/blender faz tambem um modelo pequeno."""
import os, sys, tempfile, time
HERE = os.path.dirname(os.path.realpath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "common"))
from test_client import Check, Client
SERVER = os.path.join(HERE, "..", "server.py")
ok = Check()

CUBE = '''import bpy
for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)
def box(name, size, at, color):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    o = bpy.context.active_object; o.name = name; o.scale = size
    m = bpy.data.materials.new(name)
    if not m.node_tree: m.use_nodes = True
    next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = color
    o.data.materials.append(m)
box("body", (1, .5, 2), (3, 0, 5), (.8, .1, .1, 1))
box("nose", (.2, .2, .2), (3, -.3, 5.5), (.1, .1, .8, 1))
bpy.ops.export_scene.gltf(filepath="box.glb", export_format="GLB", export_yup=True, export_apply=True)
print("made box.glb")
'''


def write(d, name, s):
    with open(os.path.join(d, name), "w") as f:
        f.write(s)


def fake(d):
    env = dict(os.environ, KATANA_BLENDER=os.path.join(HERE, "fake_blender.py"), KATANA_MCP_TIMEOUT="17")
    c = Client(SERVER, env, d)
    ok("handshake and six tools", len(c.rpc("tools/list", {})["tools"]) == 6)
    e, t, _ = c.call("run", code="print('hello from bpy')")
    ok("run returns the output", not e and "hello from bpy" in t and "Blender quit" not in t, t)
    write(d, "bad.py", "import bpy\ndef f():\n    raise KeyError('bpy_prop_collection[key]: key \"Specular\" not found')\nf()\n")
    e, t, _ = c.call("run", script="bad.py")
    ok("an exception names the line and the fix", e and "bad.py line 3" in t and "Specular IOR Level" in t, t)
    e, t, _ = c.call("run", code="x = (")
    ok("a syntax error does not start Blender", e and "was not started" in t, t)
    e, t, _ = c.call("run", script="none.py")
    ok("missing script", e and "not found" in t, t)
    e, t, _ = c.call("run", code="import os, signal; os.kill(os.getpid(), signal.SIGSEGV)")
    ok("a crash is reported", e and "signal 11" in t, t)
    e, t, _ = c.call("convert", file="bad.py", out="x.glb")
    ok("wrong input type", e and "unsupported" in t, t)
    write(d, "m.obj", "")
    e, t, _ = c.call("convert", file="m.obj", out="sub/x.glb")
    ok("convert writes and describes", not e and "12 triangles" in t and "height 2.000" in t and os.listdir(d + "/sub") == ["x.glb"], t)
    e, t, _ = c.call("info", file="sub/x.glb")
    ok("info warns about the missing material", not e and "no material" in t and "stand on" not in t, t)
    e, t, _ = c.call("info", file="bad.py")
    ok("info refuses another format", e and "not a GLB" in t, t)
    e, t, n = c.call("photo", file="sub/x.glb", views="front", out="p.png")
    ok("photo returns the picture", not e and n == 1 and os.path.isfile(d + "/p.png"), t)
    e, t, _ = c.call("photo", file="sub/x.glb", views=["inside"])
    ok("an unknown view lists the views", e and "threequarter" in t, t)
    e, t, _ = c.call("human", out="who/man.glb", sex="male", age=30)
    ok("human writes the person and names the next step", not e and "relaxed face, wearing " in t and "katana body check" in t and os.listdir(d + "/who") == ["man.glb"], t)
    e, t, _ = c.call("human", list=True)
    ok("human lists the installed pieces", not e and "shoes01" in t, t)
    e, t, _ = c.call("human", out="who/b.glb", clothes=["toga"])
    ok("human passes on a readable refusal", e and "not an installed piece" in t and "use one of" in t, t)
    e, t, _ = c.call("human", sex="male")
    ok("human needs an output", e and "give out" in t, t)
    t0 = time.time()
    e, t, _ = c.call("run", code="import time; print('working', flush=True); time.sleep(60)")
    ok("a long job returns before the client's limit", not e and "still running" in t and time.time() - t0 < 10, t)
    jid = t.split()[1]
    e, t, _ = c.call("run", code="print(1)")
    ok("only one Blender at a time", e and jid in t, t)
    e, t, _ = c.call("job", id=jid, cancel=True)
    ok("cancel", not e and "cancelled" in t, t)
    e, t, _ = c.call("run", code="import os, time; open('pid', 'w').write(str(os.getpid())); time.sleep(60)")
    pid = int(open(d + "/pid").read())
    ok("the server ends with its input", c.close() == 0)
    time.sleep(0.3)
    ok("no Blender is left behind", not os.path.exists("/proc/%d" % pid) or " Z " in open("/proc/%d/stat" % pid).read())
    c = Client(SERVER, dict(env, KATANA_BLENDER="/nowhere/blender"), d)
    e, t, _ = c.call("run", code="print(1)")
    ok("Blender missing", e and "KATANA_BLENDER" in t, t)
    c.close()


def real(d, blender):
    c = Client(SERVER, dict(os.environ, KATANA_BLENDER=blender, KATANA_BLENDER_THREADS="2", KATANA_BLENDER_NICE="19"), d)
    write(d, "box.py", CUBE)
    e, t, _ = c.call("run", script="box.py")
    ok("real: a script exports a GLB", not e and "made box.glb" in t, t)
    print(t)
    e, t, _ = c.call("convert", file="box.glb", out="box2.glb", height=1.8, ground=True, rotate_z=90)
    ok("real: convert sets height and ground", not e and "height 1.800" in t and "lowest point at height 0.000" in t.replace("-0.000", "0.000"), t)
    print(t)
    e, t, n = c.call("photo", file="box.glb", size=96, samples=2, out="box.jpg")
    ok("real: photo of four views", not e and n == 1 and t.count("covers") == 4, t)
    print(t)
    e, t, _ = c.call("human", out="who.glb", sex="female", age=40, max_tris=12000)
    ok("real: a person, or why not", ("53 bones" in t and "stand on" not in t and "height 1.6" in t) if not e else ("MPFB" in t), t)
    print(t)
    e, t, _ = c.call("run", code="import bpy\nbpy.context.scene.render.engine = 'NOPE'\n")
    ok("real: readable error", e and "line 2" in t and "NOPE" in t, t)
    print(t)
    c.close()


with tempfile.TemporaryDirectory(dir=os.environ.get("KATANA_TEST_DIR")) as d:
    fake(d)
    if "--real" in sys.argv:
        real(d, sys.argv[sys.argv.index("--real") + 1])
        if os.environ.get("KATANA_TEST_KEEP"):
            import shutil
            shutil.copy(d + "/box.jpg", os.environ["KATANA_TEST_KEEP"])
ok.end()
