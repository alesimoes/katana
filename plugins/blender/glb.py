"""Leitura do cabecalho de um .glb sem abrir o Blender: numeros, materiais, texturas, ossos, animacoes, medidas e avisos."""
import json, os, struct


def load(path):
    size = os.path.getsize(path)
    with open(path, "rb") as f:
        h = f.read(20)
        if len(h) < 20 or h[:4] != b"glTF":
            raise ValueError("not a GLB file (it does not start with 'glTF')")
        ver, total, n, kind = struct.unpack("<IIII", h[4:20])
        if ver != 2 or kind != 0x4E4F534A:
            raise ValueError("not a glTF 2.0 binary file")
        if total > size or n > size:
            raise ValueError("the file is truncated: the header says %d bytes, the file has %d" % (total, size))
        return json.loads(f.read(n))


def mat_mul(a, b):              # matrizes 4x4 em ordem de coluna, como no glTF
    return [sum(a[k * 4 + r] * b[c * 4 + k] for k in range(4)) for c in range(4) for r in range(4)]


def node_matrix(n):
    if "matrix" in n:
        return n["matrix"]
    x, y, z, w = n.get("rotation", (0, 0, 0, 1))
    s, t = n.get("scale", (1, 1, 1)), n.get("translation", (0, 0, 0))
    r = [1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w),
         2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)]
    return [r[0] * s[0], r[1] * s[0], r[2] * s[0], 0, r[3] * s[1], r[4] * s[1], r[5] * s[1], 0,
            r[6] * s[2], r[7] * s[2], r[8] * s[2], 0, t[0], t[1], t[2], 1]


def describe(path):
    j = load(path)
    nodes, meshes, acc = j.get("nodes", []), j.get("meshes", []), j.get("accessors", [])
    lo, hi, rows, tris_total, no_uv = [1e30] * 3, [-1e30] * 3, [], 0, []
    scenes = j.get("scenes") or [{"nodes": list(range(len(nodes)))}]
    stack = [(i, [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]) for i in scenes[j.get("scene", 0)].get("nodes", [])]
    seen = 0
    while stack and seen < 100000:
        i, parent = stack.pop()
        seen += 1
        nd = nodes[i]
        m = mat_mul(parent, node_matrix(nd))
        stack += [(c, m) for c in nd.get("children", [])]
        if "mesh" not in nd:
            continue
        if "skin" in nd:
            m = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]     # malha com esqueleto: o no nao conta (regra do glTF)
        me, tris = meshes[nd["mesh"]], 0
        for p in me.get("primitives", []):
            a = acc[p["attributes"]["POSITION"]]
            cnt = acc[p["indices"]]["count"] if "indices" in p else a["count"]
            tris += {4: cnt // 3, 5: max(0, cnt - 2), 6: max(0, cnt - 2)}.get(p.get("mode", 4), 0)
            mt = j["materials"][p["material"]] if "material" in p else {}
            if "Texture\"" in json.dumps(mt) and "TEXCOORD_0" not in p["attributes"] and me.get("name") not in no_uv:
                no_uv.append(me.get("name", "?"))
            if "min" in a and "max" in a:
                for k in range(8):
                    c = [a["max" if k >> d & 1 else "min"][d] for d in range(3)]
                    for d in range(3):
                        v = m[d] * c[0] + m[4 + d] * c[1] + m[8 + d] * c[2] + m[12 + d]
                        lo[d], hi[d] = min(lo[d], v), max(hi[d], v)
        tris_total += tris
        rows.append((tris, nd.get("name") or me.get("name") or "?"))
    out = ["%s: %.2f MB, %d triangles, %d mesh objects, %d materials, %d images" %
           (path, os.path.getsize(path) / 1048576, tris_total, len(rows), len(j.get("materials", [])), len(j.get("images", [])))]
    warn = []
    if rows:
        w, h, d = (hi[k] - lo[k] for k in range(3))
        out.append("size in metres: width %.3f, height %.3f, depth %.3f; lowest point at height %.3f%s" %
                   (w, h, d, lo[1], " (rest pose)" if j.get("skins") else ""))
        if max(w, h, d) > 100 or max(w, h, d) < 0.01:
            warn.append("the size looks wrong for metres; convert with height=<metres>")
        if abs(lo[1]) > 0.02 * max(h, 0.01):
            warn.append("the model does not stand on height 0; convert with ground=true")
        rows.sort(reverse=True)
        out.append("largest objects: " + ", ".join("%s %d" % (n[:40], t) for t, n in rows[:8]))
    else:
        warn.append("there is no mesh in the file")
    mats = []
    for m in j.get("materials", [])[:10]:
        p = m.get("pbrMetallicRoughness", {})
        tx = [k for k, d in (("color", p.get("baseColorTexture")), ("metal-rough", p.get("metallicRoughnessTexture")),
                             ("normal", m.get("normalTexture")), ("emissive", m.get("emissiveTexture"))) if d]
        mats.append("%s[%s%s]" % (m.get("name", "?")[:40], "+".join(tx) or "plain", " " + m["alphaMode"] if m.get("alphaMode", "OPAQUE") != "OPAQUE" else ""))
    if mats:
        out.append("materials: " + ", ".join(mats))
    elif rows:
        warn.append("there is no material: every viewer shows it plain white")
    for s in j.get("skins", [])[:2]:
        jn = [nodes[k].get("name", "?") for k in s.get("joints", [])]
        out.append("skeleton: %d bones (%s%s)" % (len(jn), ", ".join(jn[:8]), ", ..." if len(jn) > 8 else ""))
    an = [a.get("name", "?")[:40] for a in j.get("animations", [])]
    if an:
        out.append("animations: " + ", ".join(an[:12]))
    if no_uv:
        warn.append("textured but without a UV map: " + ", ".join(map(str, no_uv[:5])))
    return "\n".join(out + ["warning: " + w for w in warn])[:2300]
