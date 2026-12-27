#!/usr/bin/env python3
"""Confere os GLB do mattest com codigo que nao e o que os escreveu: estrutura, limites, normais, volume, UV e imagens (PIL).
Uso: python3 tools/mattest/glbcheck.py arquivo.glb [...]"""
import io, json, struct, sys
import numpy as np
from PIL import Image

CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}

def check(path):
    f = open(path, 'rb').read()
    magic, ver, total = struct.unpack_from('<4sII', f)
    assert magic == b'glTF' and ver == 2 and total == len(f), 'header'
    jl, jt = struct.unpack_from('<I4s', f, 12)
    assert jt == b'JSON' and jl % 4 == 0
    j = json.loads(f[20:20 + jl])
    bl, bt = struct.unpack_from('<I4s', f, 20 + jl)
    b = f[28 + jl:]
    assert bt == b'BIN\0' and bl == len(b) == j['buffers'][0]['byteLength'] and bl % 4 == 0
    for v in j['bufferViews']:
        assert v['byteOffset'] % 4 == 0 and v['byteOffset'] + v['byteLength'] <= bl
    def acc(i):
        a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; t = np.dtype(CT[a['componentType']]); n = NC[a['type']]
        st = v.get('byteStride', t.itemsize * n); o = v['byteOffset'] + a.get('byteOffset', 0)
        assert o + st * (a['count'] - 1) + t.itemsize * n <= v['byteOffset'] + v['byteLength']
        return np.stack([np.frombuffer(b, t, n, o + st * k) for k in range(a['count'])]), a
    tris = 0; vol = 0
    for m in j['meshes']:
        for p in m['primitives']:
            at = p['attributes']; P, a = acc(at['POSITION']); N, _ = acc(at['NORMAL']); U, _ = acc(at['TEXCOORD_0'])
            assert np.allclose(P.min(0), a['min'], atol=1e-6) and np.allclose(P.max(0), a['max'], atol=1e-6), 'min/max'
            assert np.isfinite(P).all() and np.isfinite(U).all() and np.allclose(np.linalg.norm(N, axis=1), 1, atol=1e-4)
            I = acc(p['indices'])[0].ravel() if 'indices' in p else np.arange(len(P)); assert I.max() < len(P) and len(I) % 3 == 0
            T = P[I].reshape(-1, 3, 3).astype(float); F = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); L = np.linalg.norm(F, axis=1)
            assert (L > 1e-12).all(), 'triangulo sem area'
            assert (np.einsum('ij,ij->i', F, N[I].reshape(-1, 3, 3).mean(1)) > 0).all(), 'normal contra o lado do triangulo'
            vol += np.einsum('ij,ij->i', T[:, 0], np.cross(T[:, 1], T[:, 2])).sum() / 6; tris += len(T)
            if 'TANGENT' in at:
                G, _ = acc(at['TANGENT']); assert np.allclose(np.linalg.norm(G[:, :3], axis=1), 1, atol=1e-4) and np.abs(np.einsum('ij,ij->i', G[:, :3], N)).max() < 1e-4
                # tangente e bitangente contra a derivada da UV: +u na tangente, -v (para cima na imagem) na bitangente
                u = U[I].reshape(-1, 3, 2).astype(float); d1, d2 = u[:, 1] - u[:, 0], u[:, 2] - u[:, 0]; e1, e2 = T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]; det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
                ok = np.abs(det) > 1e-9; tu = (e1 * d2[:, 1:] - e2 * d1[:, 1:]) / np.where(ok, det, 1)[:, None]; tv = (e2 * d1[:, :1] - e1 * d2[:, :1]) / np.where(ok, det, 1)[:, None]
                g = G[I].reshape(-1, 3, 4)[:, 0]; bt = np.cross(N[I].reshape(-1, 3, 3)[:, 0], g[:, :3]) * g[:, 3:]
                assert (np.einsum('ij,ij->i', tu, g[:, :3])[ok] > 0).all() and (np.einsum('ij,ij->i', tv, bt)[ok] < 0).all(), 'tangente'
            assert 0 <= p['material'] < len(j['materials'])
    ims = []
    for im in j['images']:
        v = j['bufferViews'][im['bufferView']]; q = Image.open(io.BytesIO(b[v['byteOffset']:v['byteOffset'] + v['byteLength']])); q.load(); ims.append((im['name'], q))
    used = set()
    for m in j['materials']:
        used |= set(m.get('extensions', {})); pb = m['pbrMetallicRoughness']
        for t in (pb['baseColorTexture'], pb['metallicRoughnessTexture'], m['normalTexture'], m['occlusionTexture']): assert ims[j['textures'][t['index']]['source']]
        n = np.asarray(ims[j['textures'][m['normalTexture']['index']]['source']][1]).reshape(-1, 3) / 127.5 - 1; assert np.abs(np.linalg.norm(n, axis=1) - 1).max() < 0.03
    assert used == set(j.get('extensionsUsed', [])) and 'extensionsRequired' not in j
    for n in j['nodes']:
        at = n.get('extras', {}).get('atlas')
        if at:
            nodes = {q['name']: q['mesh'] for q in j['nodes'] if 'mesh' in q}
            for k, it in at['items'].items():
                U, _ = acc(j['meshes'][nodes[k]]['primitives'][0]['attributes']['TEXCOORD_0']); u = it['uv']; assert np.allclose([*U.min(0), *U.max(0)], u)
                x0, y0, x1, y1 = [round(u[i] * at['size'][i % 2]) for i in range(4)]; d = at['padding']; c = np.asarray(ims[0][1])[..., :3].astype(int)
                assert (c[y0:y1, x0 - d:x0] == c[y0:y1, x1 - d:x1]).all() and (c[y0:y1, x1:x1 + d] == c[y0:y1, x0:x0 + d]).all(), 'margem do atlas'
    if len(j['materials']) > 1: raise AssertionError('sobrou material sem uso')
    print(f"ok   {path.split('/')[-1]}: {tris} triangles, volume {vol:.4f} m3, {len(ims)} images, {len(f) // 1024} KB, {sorted(used)}")

bad = 0
for p in sys.argv[1:]:
    try: check(p)
    except Exception as e: bad += 1; print('FAIL', p, type(e).__name__, e)
sys.exit(bad != 0)
