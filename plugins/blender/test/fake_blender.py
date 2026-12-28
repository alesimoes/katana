#!/usr/bin/env python3
"""Faz o papel do Blender nos testes: executa o script com um bpy vazio. photo e convert so gravam um arquivo com o nome pedido."""
import base64, json, os, runpy, struct, sys, traceback, types
a = sys.argv
script = a[a.index("--python") + 1]
print("Blender 5.2.5 (hash fake)")
sys.modules["bpy"] = types.ModuleType("bpy")
sys.argv = a
PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==")


def tiny_glb():
    j = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "box", "translation": [0, 1, 0]}],
         "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}], "accessors": [{"count": 36, "min": [-1, -1, -1], "max": [1, 1, 1], "componentType": 5126, "type": "VEC3"}]}
    b = json.dumps(j).encode()
    b += b" " * (-len(b) % 4)
    return b"glTF" + struct.pack("<IIII", 2, 20 + len(b), len(b), 0x4E4F534A) + b


try:
    name = os.path.basename(script)
    if name == "bl_human.py":
        op = json.loads(a[a.index("--") + 1])
        if op.get("clothes") == ["toga"]:
            print('HUMAN error: "toga" is not an installed piece of clothes\nHUMAN next: use one of: shoes01')
            sys.exit(1)
        if op.get("list"):
            print("HUMAN clothes: shoes01")
        else:
            with open(op["out"], "wb") as f:
                f.write(tiny_glb())
            print("HUMAN made: wearing %s" % op["clothes"])
    elif name in ("bl_photo.py", "bl_convert.py"):
        op = json.loads(a[a.index("--") + 1])
        with open(op["out"], "wb") as f:
            f.write(PNG if name == "bl_photo.py" else tiny_glb())
        print("PHOTO view front: ok" if name == "bl_photo.py" else "CONVERT wrote")
    else:
        runpy.run_path(script, run_name="__main__")
except Exception:
    traceback.print_exc()
    sys.exit(1)
print("Blender quit")
