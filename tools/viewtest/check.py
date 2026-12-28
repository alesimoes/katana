#!/usr/bin/env python3
"""Confere src/studio/view com modelos feitos aqui, um por recurso do glTF, e olha os pontos da imagem.
   sh tools/viewtest/build.sh && python3 tools/viewtest/check.py [pasta para guardar]      (precisa do PIL)"""
import io, json, math, os, struct, subprocess, sys, tempfile
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(); os.makedirs(OUT, exist_ok=True)

class G:
    def __init__(s): s.b = b''; s.j = {'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [], 'meshes': [], 'accessors': [], 'bufferViews': [], 'buffers': [{}]}
    def view(s, d, **k):
        s.b += b'\0' * (-len(s.b) % 4); s.j['bufferViews'].append({'buffer': 0, 'byteOffset': len(s.b), 'byteLength': len(d), **k}); s.b += d; return len(s.j['bufferViews']) - 1
    def acc(s, rows, t='VEC3', ct=5126, **k):
        f = {5126: 'f', 5123: 'H', 5125: 'I', 5121: 'B'}[ct]; flat = [v for r in rows for v in (r if isinstance(r, (tuple, list)) else [r])]
        s.j['accessors'].append({'bufferView': s.view(struct.pack('<%d%s' % (len(flat), f), *flat)), 'componentType': ct, 'count': len(rows), 'type': t, **k}); return len(s.j['accessors']) - 1
    def img(s, im):
        o = io.BytesIO(); im.save(o, 'PNG'); s.j.setdefault('images', []).append({'mimeType': 'image/png', 'bufferView': s.view(o.getvalue())}); s.j.setdefault('textures', []).append({'source': len(s.j['images']) - 1}); return len(s.j['textures']) - 1
    def save(s, n):
        s.b += b'\0' * (-len(s.b) % 4); s.j['buffers'][0]['byteLength'] = len(s.b); j = json.dumps(s.j).encode(); j += b' ' * (-len(j) % 4)
        p = os.path.join(OUT, n + '.glb'); open(p, 'wb').write(struct.pack('<4sII', b'glTF', 2, 28 + len(j) + len(s.b)) + struct.pack('<II', len(j), 0x4E4F534A) + j + struct.pack('<II', len(s.b), 0x004E4942) + s.b); return p
QP = [(-1, 0, 0), (1, 0, 0), (1, 2, 0), (-1, 2, 0)]; QU = [(0, 1), (1, 1), (1, 0), (0, 0)]; QI = [0, 1, 2, 0, 2, 3]
def quad(g, mat, z=0, idx=QI, **extra):
    g.j.setdefault('materials', []).append(mat); at = {'POSITION': g.acc([(x, y, z) for x, y, _ in QP]), 'NORMAL': g.acc([(0, 0, 1)] * 4), 'TEXCOORD_0': g.acc(QU, 'VEC2'), **extra}
    return {'attributes': at, 'indices': g.acc(idx, 'SCALAR', 5123), 'material': len(g.j['materials']) - 1}
def mesh(g, prims, **node): g.j['meshes'].append({'primitives': prims}); g.j['nodes'].append({'mesh': len(g.j['meshes']) - 1, **node})
def run(name, glb, ok=True, **spec):
    out = os.path.join(OUT, name + '.png'); r = subprocess.run([os.path.join(HERE, 'viewtest'), json.dumps({'kind': 'sheet', 'glb': glb, 'views': ['front'], 'tile': 256, **spec}), out], capture_output=True, text=True, timeout=120)
    assert (r.returncode == 0) == ok, (name, r.returncode, r.stdout, r.stderr[-300:]); return (Image.open(out).convert('RGB') if ok else None), r.stdout
bad = 0
def ck(name, c, info=''):
    global bad; bad += not c; print(('ok    ' if c else 'FAIL  ') + name, '' if c else info)
at = lambda im, x, y: im.getpixel((int(x * 256), 22 + int(y * 256))); lum = lambda c: sum(c) / 3
RED = {'pbrMetallicRoughness': {'baseColorFactor': [1, 0, 0, 1], 'metallicFactor': 0, 'roughnessFactor': 1}}; WHITE = {'pbrMetallicRoughness': {'metallicFactor': 0, 'roughnessFactor': .6}}

# textura: canto superior esquerdo vermelho, direito verde; embaixo azul e branco
im = Image.new('RGB', (64, 64)); [im.putpixel((x, y), [[(255, 0, 0), (0, 255, 0)], [(0, 0, 255), (255, 255, 255)]][y // 32][x // 32]) for x in range(64) for y in range(64)]
g = G(); mesh(g, [quad(g, {'extensions': {'KHR_materials_unlit': {}}, 'pbrMetallicRoughness': {'baseColorTexture': {'index': g.img(im)}}})]); p, t = run('texture', g.save('texture'))
ck('texture is not mirrored or turned', [at(p, .3, .3), at(p, .7, .3), at(p, .3, .7), at(p, .7, .7)] == [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)], [at(p, .3, .3), at(p, .7, .3), at(p, .3, .7), at(p, .7, .7)])
g.j['materials'][0]['pbrMetallicRoughness']['baseColorTexture']['extensions'] = {'KHR_texture_transform': {'offset': [.5, 0]}}; p, t = run('xform', g.save('xform')); ck('KHR_texture_transform offset', at(p, .3, .3) == (0, 255, 0), at(p, .3, .3))

# relevo: uma bolha no mapa de normais; a luz vem do alto e da esquerda
def bump():
    o = Image.new('RGB', (128, 128))
    for y in range(128):
        for x in range(128):
            u, v = (x - 63.5) / 45, (63.5 - y) / 45; r = u * u + v * v; n = (u, v, math.sqrt(1 - r)) if r < .8 else (0, 0, 1); o.putpixel((x, y), tuple(int(127.5 + 127.4 * c) for c in n))
    return o
sig = {}
for nm, tan, uvm in (('without tangents', 0, 0), ('with tangents', 1, 0), ('mirrored UV', 0, 1)):
    g = G(); m = {'normalTexture': {'index': g.img(bump())}, **WHITE}; ex = {'TANGENT': g.acc([(1, 0, 0, 1)] * 4, 'VEC4')} if tan else {}
    if uvm: ex['TEXCOORD_0'] = g.acc([(1 - u, v) for u, v in QU], 'VEC2')
    mesh(g, [quad(g, m, **ex)]); p, t = run('bump', g.save('bump' + str(tan) + str(uvm))); a, b = lum(at(p, .42, .42)), lum(at(p, .58, .58)); sig[nm] = (a, b)
    ck('bump %s is lit from the top left' % nm, a > b + 15, (a, b))
ck('computed tangents agree with stored ones', max(abs(a - b) for a, b in zip(sig['without tangents'], sig['with tangents'])) < 3, sig)

g = G(); mesh(g, [quad(g, RED, idx=[0, 2, 1, 0, 3, 2])]); f = g.save('inside'); p, t = run('inside', f, ok=False); ck('all inside out: refused with the cause', 'nothing' in t and 'faces' in t, t)
p, t = run('faces', f, mode='faces'); ck('mode faces shows it in red', at(p, .5, .5)[0] > 2 * at(p, .5, .5)[2], at(p, .5, .5))
g = G(); mesh(g, [quad(g, {**RED, 'doubleSided': True}, idx=[0, 2, 1, 0, 3, 2])]); p, t = run('double', g.save('double')); ck('doubleSided draws the back', at(p, .5, .5)[0] > 100 and 'inside out' not in t, t)

ch = Image.new('RGBA', (64, 64), (255, 0, 0, 255)); [ch.putpixel((x, y), (255, 0, 0, 0)) for x in range(32) for y in range(64)]
for mode in ('MASK', 'BLEND'):
    g = G(); a = quad(g, {'alphaMode': mode, 'extensions': {'KHR_materials_unlit': {}}, 'pbrMetallicRoughness': {'baseColorTexture': {'index': g.img(ch)}}}); b = quad(g, {'extensions': {'KHR_materials_unlit': {}}, 'pbrMetallicRoughness': {'baseColorFactor': [0, 0, 1, 1]}}, z=-.5); mesh(g, [a, b])
    p, t = run('alpha', g.save('alpha' + mode)); ck('alpha ' + mode, at(p, .3, .5) == (0, 0, 255) and at(p, .7, .5) == (255, 0, 0), (at(p, .3, .5), at(p, .7, .5)))
g = G(); a = quad(g, {'alphaMode': 'BLEND', 'extensions': {'KHR_materials_unlit': {}}, 'pbrMetallicRoughness': {'baseColorFactor': [1, 0, 0, .5]}}); b = quad(g, {'extensions': {'KHR_materials_unlit': {}}, 'pbrMetallicRoughness': {'baseColorFactor': [0, 0, 1, 1]}}, z=-.5); mesh(g, [a, b]); p, t = run('half', g.save('half')); c = at(p, .5, .5); ck('half transparent mixes once per point', abs(c[0] - 188) < 3 and abs(c[2] - 188) < 3 and len({at(p, x / 40, x / 40) for x in range(12, 29)}) == 1, c)

# forma (morph) animada e pesos esparsos
g = G(); q = quad(g, RED); g.j['accessors'].append({'componentType': 5126, 'count': 4, 'type': 'VEC3', 'sparse': {'count': 2, 'indices': {'bufferView': g.view(struct.pack('<2H', 2, 3)), 'componentType': 5123}, 'values': {'bufferView': g.view(struct.pack('<6f', 0, 2, 0, 0, 2, 0))}}}); q['targets'] = [{'POSITION': len(g.j['accessors']) - 1}]; mesh(g, [q])
g.j['animations'] = [{'name': 'grow', 'samplers': [{'input': g.acc([0., 1.], 'SCALAR'), 'output': g.acc([0., 1.], 'SCALAR')}], 'channels': [{'sampler': 0, 'target': {'node': 0, 'path': 'weights'}}]}]; f = g.save('morph')
ck('morph at rest is 2 m', 'x 2.00 x' in run('m0', f)[1]); t = run('m1', f, animation='grow', time=1)[1]; ck('morph at the end is 4 m, sparse accessor', 'x 4.00 x' in t, t)
g.j['animations'][0]['samplers'][0]['output'] = g.acc([.5, .5], 'SCALAR'); t = run('still', g.save('still'), kind='animation', frames=2)[1]; ck('a still animation is reported', 'does not move' in t, t)

# pele: o osso 1 gira 90 graus e leva a parte de cima
g = G(); q = quad(g, RED, JOINTS_0=g.acc([(0, 1, 0, 0)] * 4, 'VEC4', 5121), WEIGHTS_0=g.acc([(1, 0, 0, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 1, 0, 0)], 'VEC4')); g.j['materials'][0] = {**RED, 'doubleSided': True}; mesh(g, [q], skin=0); s2 = math.sqrt(.5); g.j['nodes'] += [{'name': 'root', 'children': [2]}, {'name': 'tip', 'translation': [0, 2, 0], 'rotation': [0, s2, 0, s2]}]; g.j['scenes'][0]['nodes'] = [0, 1]
I = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; g.j['skins'] = [{'joints': [1, 2], 'inverseBindMatrices': g.acc([I, I[:13] + [-2] + I[14:]], 'MAT4')}]; t = run('skin', g.save('skin'), bones=True)[1]; ck('skin follows the bone', '2.00 x 2.00 x 2.00' in t, t)
t = run('focus', g.save('skin'), focus='tip')[1]; ck('focus on a bone', 'ok' in t, t); t = run('nofocus', g.save('skin'), ok=False, focus='wing')[1]; ck('a wrong focus lists the names', 'root, tip' in t, t)

g = G(); mesh(g, [quad(g, RED)], translation=[0, 1, 0]); t = run('float', g.save('float'))[1]; ck('floating above the ground is reported', 'lowest point at y=1.00' in t, t)
for k in (1e-3, 1e4): g = G(); mesh(g, [quad(g, RED)], scale=[k] * 3); p, t = run('scale', g.save('scale')); ck('size %g' % (2 * k), at(p, .5, .4)[0] > 100, at(p, .5, .4))
g = G(); q = quad(g, RED); q['mode'] = 5; q['indices'] = g.acc([0, 1, 3, 2], 'SCALAR', 5123); mesh(g, [q]); p, t = run('strip', g.save('strip')); ck('triangle strip', at(p, .35, .6)[0] > 100 and at(p, .65, .4)[0] > 100, t)
g = G(); q = quad(g, RED, idx=[0, 1, 2, 0, 2, 900]); mesh(g, [q]); t = run('badidx', g.save('badidx'))[1]; ck('index outside the vertices is reported', 'do not exist' in t, t)
g = G(); mesh(g, [quad(g, RED)]); f = g.save('plain'); a = run('same1', f)[0].tobytes(); os.environ['KATANA_THREADS'] = '1'; b = run('same2', f)[0].tobytes(); ck('same picture with one thread', a == b)
for name, spec in (('mode', {'mode': 'x'}), ('views', {'views': ['sideways']}), ('tile', {'tile': 9}), ('kind', {'kind': 'photo'}), ('frames', {'kind': 'turntable', 'frames': 99}), ('noanim', {'kind': 'animation'})):
    t = run('err', f, ok=False, **spec)[1]; ck('bad request, %s: says what to do' % name, 'error: ' in t and len(t.split('next: ')[1].strip()) > 5, t)
print('%d failure(s), files in %s' % (bad, OUT)); sys.exit(bad > 0)
