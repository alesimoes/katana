#!/usr/bin/env python3
"""Leitor de GLB independente do gerador: confere o arquivo e, se pedido, desenha uma imagem (so numpy).
   python3 view.py peca.glb                          confere e mostra os numeros
   python3 view.py peca.glb img.png [az el dist] [--at x,y,z] [--cut y]   desenha; --cut tira o que passa da altura y"""
import json, struct, sys, zlib
import numpy as np

def load(path):
    b = open(path, 'rb').read(); bad = []
    magic, ver, total = struct.unpack('<III', b[:12]); n, t = struct.unpack('<II', b[12:20])
    if magic != 0x46546C67 or ver != 2 or total != len(b) or t != 0x4E4F534A or n % 4: bad.append('header')
    j = json.loads(b[20:20 + n]); m, t2 = struct.unpack('<II', b[20 + n:28 + n]); bin_ = b[28 + n:28 + n + m]
    if t2 != 0x4E4942 or 28 + n + m != len(b) or j['buffers'][0]['byteLength'] != m: bad.append('bin chunk')
    def acc(i):
        a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; dt = {5126: '<f4', 5123: '<u2', 5125: '<u4'}[a['componentType']]; k = {'VEC3': 3, 'VEC2': 2, 'SCALAR': 1}[a['type']]
        if v['byteOffset'] % 4 or v['byteOffset'] + v['byteLength'] > m or a['count'] * k * np.dtype(dt).itemsize > v['byteLength']: bad.append('accessor %d' % i)
        x = np.frombuffer(bin_, dt, a['count'] * k, v['byteOffset']).reshape(-1, k)
        if 'min' in a and (np.abs(x.min(0) - a['min']).max() > 1e-5 or np.abs(x.max(0) - a['max']).max() > 1e-5): bad.append('min/max %d' % i)
        return x
    tris, cols, alpha = [], [], []; seen = set()
    def walk(i, off):
        nd = j['nodes'][i]; off = off + np.array(nd.get('translation', [0, 0, 0])); seen.add(i)
        if 'mesh' in nd:
            for p in j['meshes'][nd['mesh']]['primitives']:
                v = acc(p['attributes']['POSITION']); nr = acc(p['attributes']['NORMAL']); ix = acc(p['indices']).reshape(-1)
                if not np.isfinite(v).all() or np.abs(np.linalg.norm(nr, axis=1) - 1).max() > 1e-3: bad.append('normals/NaN ' + nd['name'])
                if len(ix) % 3 or ix.max() >= len(v): bad.append('indices ' + nd['name']); continue
                f = v[ix].reshape(-1, 3, 3).astype(float); c = np.cross(f[:, 1] - f[:, 0], f[:, 2] - f[:, 0]); ar = np.linalg.norm(c, axis=1)
                if (ar < 1e-9).any(): bad.append('%d degenerate in %s/%s' % ((ar < 1e-9).sum(), nd['name'], j['materials'][p['material']]['name']))
                d = (c * nr[ix].reshape(-1, 3, 3).mean(1)).sum(1)
                if (d < -1e-9).sum(): bad.append('%d flipped in %s/%s' % ((d < -1e-9).sum(), nd['name'], j['materials'][p['material']]['name']))
                m_ = j['materials'][p['material']]['pbrMetallicRoughness']['baseColorFactor']; col = np.tile(m_[:3], (len(f), 1))
                if 'COLOR_0' in p['attributes']: col = col * acc(p['attributes']['COLOR_0'])[ix].reshape(-1, 3, 3).mean(1)
                tris.append(f + off); cols.append(col); alpha.append(np.full(len(f), m_[3]))
        for k in nd.get('children', []): walk(k, off)
    walk(0, np.zeros(3))
    if len(seen) != len(j['nodes']): bad.append('unreachable nodes')
    return j, np.concatenate(tris), np.concatenate(cols), np.concatenate(alpha), bad

def draw(T, C, A, out, az, el, dist, at, W=1100, H=720):
    az, el = np.radians(az), np.radians(el); d = np.array([np.sin(az) * np.cos(el), np.sin(el), np.cos(az) * np.cos(el)]); eye = at + d * dist
    r = np.cross([0, 1, 0], d); r /= np.linalg.norm(r); u = np.cross(d, r); V = (T - eye) @ np.stack([r, u, -d], 1); keep = (V[:, :, 2] > 0.15).all(1); T, C, A, V = T[keep], C[keep], A[keep], V[keep]
    n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); n /= np.linalg.norm(n, axis=1)[:, None] + 1e-12; back = ((T[:, 0] - eye) * n).sum(1) > 0
    L = np.array([0.45, 0.8, 0.4]); L /= np.linalg.norm(L); nn = np.where(back[:, None], -n, n); sh = 0.42 + 0.25 * nn[:, 1] + 0.75 * np.clip(nn @ L, 0, 1); K = np.clip(C * sh[:, None] * 1.25, 0, 1) ** (1 / 2.2)
    f = 1.1 * H; X = W / 2 + V[:, :, 0] / V[:, :, 2] * f; Y = H / 2 - V[:, :, 1] / V[:, :, 2] * f; Zi = 1 / V[:, :, 2]
    img = np.tile(np.array([0.70, 0.80, 0.9]), (H, W, 1)); zb = np.zeros((H, W))
    for i in np.lexsort((np.zeros(len(A)), A < 0.99)):
        x, y, z = X[i], Y[i], Zi[i]; x0, x1 = max(0, int(x.min())), min(W - 1, int(x.max()) + 1); y0, y1 = max(0, int(y.min())), min(H - 1, int(y.max()) + 1)
        if x0 > x1 or y0 > y1: continue
        D = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if abs(D) < 1e-9: continue
        px, py = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5); a = ((px - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) / D; b = ((x[1] - x[0]) * (py - y[0]) - (px - x[0]) * (y[1] - y[0])) / D
        w = z[0] * (1 - a - b) + z[1] * a + z[2] * b; s = (a >= 0) & (b >= 0) & (a + b <= 1) & (w > zb[y0:y1 + 1, x0:x1 + 1]); q = img[y0:y1 + 1, x0:x1 + 1]; q[s] = q[s] * (1 - A[i]) + K[i] * A[i]
        if A[i] > 0.99: zb[y0:y1 + 1, x0:x1 + 1][s] = w[s]
    px = (img * 255).astype(np.uint8); raw = b''.join(b'\0' + px[y].tobytes() for y in range(H)); ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 6)) + ch(b'IEND', b''))

if __name__ == '__main__':
    a = sys.argv[1:]; opt = {}
    for k in ('--at', '--cut'):
        if k in a: i = a.index(k); opt[k] = a[i + 1]; del a[i:i + 2]
    j, T, C, A, bad = load(a[0]); lo, hi = T.reshape(-1, 3).min(0), T.reshape(-1, 3).max(0)
    print('%s: %d triangles, %d nodes, %d primitives, box %s to %s, %s' % (a[0].split('/')[-1], len(T), len(j['nodes']), sum(len(m['primitives']) for m in j['meshes']), lo.round(2), hi.round(2), 'BAD: ' + '; '.join(bad[:6]) if bad else 'ok'))
    if len(a) > 1:
        if '--cut' in opt: c = float(opt['--cut']); k = (T[:, :, 1].max(1) <= c + 1e-3) & (T[:, :, 1].min(1) < c - 0.02); T, C, A = T[k], C[k], A[k]
        at = np.array([float(x) for x in opt['--at'].split(',')]) if '--at' in opt else (lo + hi) / 2; az, el, ds = (list(map(float, a[2:5])) + [35, 32, 0][len(a) - 2:])[:3]
        draw(T, C, A, a[1], az, el, ds or np.linalg.norm(hi - lo) * 0.95, at)
    sys.exit(bool(bad))
