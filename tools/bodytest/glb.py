#!/usr/bin/env python3
"""Confere os GLB da anatomia sem usar nada do codigo em C: glb.py arquivo.glb...
Le o arquivo como um visualizador leria: acessores, pose de repouso pela arvore de nos, pele, extras de docs/body/rig.md."""
import json, struct, sys
import numpy as np
T = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
K = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

def load(path):
    d = open(path, "rb").read()
    magic, ver, n = struct.unpack_from("<III", d)
    assert magic == 0x46546C67 and ver == 2 and n == len(d), "cabecalho"
    jn, jt = struct.unpack_from("<II", d, 12); assert jt == 0x4E4F534A and jn % 4 == 0
    j = json.loads(d[20:20 + jn]); bn, bt = struct.unpack_from("<II", d, 20 + jn); assert bt == 0x004E4942 and 28 + jn + bn == n
    assert j["buffers"][0]["byteLength"] == bn
    return j, d[28 + jn:]

def acc(j, b, i):
    a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; t = T[a["componentType"]]; k = K[a["type"]]
    assert v["byteOffset"] % 4 == 0 and v["byteOffset"] + v["byteLength"] <= len(b) and a["count"] * k * t().itemsize == v["byteLength"], "vista %d" % i
    x = np.frombuffer(b, t, a["count"] * k, v["byteOffset"]).reshape(a["count"], k)
    if t is np.float32: assert np.isfinite(x).all(), "nao finito no acessor %d" % i
    if "min" in a: assert np.allclose(x.min(0), a["min"], atol=1e-6) and np.allclose(x.max(0), a["max"], atol=1e-6), "min/max"
    return x

def local(n):
    x, y, z, w = n.get("rotation", [0, 0, 0, 1]); m = np.eye(4); assert abs(x*x + y*y + z*z + w*w - 1) < 1e-6
    m[:3, :3] = [[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]]
    m[:3, 3] = n.get("translation", [0, 0, 0]); return m

def check(path):
    j, b = load(path); N = j["nodes"]; sk = j["skins"][0]; J = sk["joints"]; W = {}
    def walk(i, m): W[i] = m @ local(N[i]); [walk(c, W[i]) for c in N[i].get("children", [])]
    for r in j["scenes"][0]["nodes"]: walk(r, np.eye(4))
    assert len(W) == len(N), "no solto"
    ibm = acc(j, b, sk["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
    M = np.stack([W[i] @ ibm[k] for k, i in enumerate(J)]); size = N[0]["extras"]["body"]["height"]
    e = abs(M - np.eye(4)).max(); assert e < 1e-5 * max(1, size) + 1e-5, "o repouso nao e a identidade: %g" % e
    tris = 0; lo = np.full(3, 1e9); hi = -lo; names = []
    for p in j["meshes"][0]["primitives"]:
        a = p["attributes"]; P, nr, uv, col, jo, we, fat = [acc(j, b, a[k]) for k in ("POSITION", "NORMAL", "TEXCOORD_0", "COLOR_0", "JOINTS_0", "WEIGHTS_0", "_FAT")]; ix = acc(j, b, p["indices"]).reshape(-1, 3); mat = j["materials"][p["material"]]["name"]; names.append(mat)
        assert ix.max() == len(P) - 1 and len(np.unique(ix)) == len(P), mat + ": vertice sem uso"
        assert abs(np.linalg.norm(nr, axis=1) - 1).max() < 1e-3 and abs(we.sum(1) - 1).max() < 1e-4 and we.min() >= 0 and jo.max() < len(J) and (jo[we == 0] == 0).all(), mat + ": normal ou peso"
        assert uv.min() >= 0 and uv.max() <= 1 and fat.min() >= 0, mat + ": uv ou gordura"
        ar = np.linalg.norm(np.cross(P[ix[:, 1]] - P[ix[:, 0]], P[ix[:, 2]] - P[ix[:, 0]]), axis=1); assert ar.min() > 0, mat + ": %d triangulos sem area" % (ar == 0).sum()
        q = np.einsum("vk,vkij,vj->vi", we, M[jo], np.c_[P, np.ones(len(P))])[:, :3]; assert abs(q - P).max() < 1e-4 * max(1, size)
        tris += len(ix); lo = np.minimum(lo, P.min(0)); hi = np.maximum(hi, P.max(0))
    ms = 0
    for i in J:
        x = N[i]["extras"]; ms += x["mass_kg"]; assert x["role"] and all(l[0] <= 0 <= l[1] for l in x["limits_deg"])
    B = N[0]["extras"]["body"]; assert abs(ms / B["mass"] - 1) < .01, "massa dos ossos"
    ids = {N[i]["name"] for i in J}; assert all(m["from"] in ids and m["to"] in ids for m in B["muscles"]) and all(l["bone"] in ids for l in B["landmarks"])
    print("ok  %-34s %6d tri %3d ossos  %.3f x %.3f x %.3f m  %.4g kg  %s" % (path.split("/")[-1], tris, len(J), *(hi - lo), B["mass"], ",".join(names)))

bad = 0
for f in sys.argv[1:]:
    try: check(f)
    except (AssertionError, KeyError, IndexError, ValueError) as e: bad += 1; print("FALHOU", f, repr(e))
sys.exit(bad != 0)
