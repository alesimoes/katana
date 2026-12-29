#!/usr/bin/env python3
"""Writes a small invented place for the city test: sample.osm, sample.osm.pbf, S28W041.hgt, dem.tif and damaged files.
Nothing here is real map data: the place lies in the open ocean and every name is made up. Usage: sample.py <folder>"""
import math, os, struct, sys, zlib
D = sys.argv[1]; os.makedirs(D, exist_ok=True)
LAT, LON = -27.5, -40.5
_s = math.sin(math.radians(LAT)); _w = 1 - 0.00669437999014 * _s * _s
MY = math.radians(1) * 6378137 * (1 - 0.00669437999014) / _w ** 1.5; MX = math.radians(1) * 6378137 / math.sqrt(_w) * math.cos(math.radians(LAT))
def ll(x, y): return round((LAT + y / MY) * 1e7), round((LON + x / MX) * 1e7)
def ground(x, y):
    """metres above the sea: a hill to the north west and a valley along the river"""
    return 24 + 30 * math.exp(-((x + 130) ** 2 + (y - 230) ** 2) / (2 * 130 ** 2)) + 7 * math.exp(-((x - 230) ** 2 + (y + 60) ** 2) / (2 * 90 ** 2)) - 5 * math.exp(-((x - 68) ** 2) / (2 * 28 ** 2)) + 0.6 * math.sin(x / 47) * math.cos(y / 39)
nodes, ways, rels, at = [], [], [], {}
def node(x, y, **t):
    k = ll(x, y); t = {a.replace('__', ':'): str(b) for a, b in t.items()}
    if k not in at: at[k] = len(nodes) + 1; nodes.append([at[k], k, {}])
    nodes[at[k] - 1][2].update(t); return at[k]
def way(pts, close=False, **t):
    r = [p if isinstance(p, int) else node(*p) for p in pts]; r += r[:1] if close else []
    ways.append([1000 + len(ways), r, {a.replace('__', ':'): str(b) for a, b in t.items()}]); return ways[-1][0]
def area(pts, **t): return way(pts, True, **t)
def box(x0, y0, x1, y1, turn=0, **t):
    cx, cy, c, s = (x0 + x1) / 2, (y0 + y1) / 2, math.cos(math.radians(turn)), math.sin(math.radians(turn))
    return area([(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], **t)
def rel(members, **t): rels.append([5000 + len(rels), members, {a.replace('__', ':'): str(b) for a, b in t.items()}])
# streets
AV = dict(highway='secondary', name='Avenida Beira Rio', lanes=4, surface='asphalt')
way([(-230, 0), (-190, 0), (-130, 0), (-100, 0), (-60, 0), (-20, 0), (20, 0), (46, 0)], **AV)
way([(46, 0), (92, 0)], bridge='yes', layer=1, sidewalk='both', **AV)
way([(92, 0), (112, 0), (127, 0)], **AV)
ring = [(140 + 13 * math.cos(math.radians(a)), 13 * math.sin(math.radians(a))) for a in range(180, 540, 30)]
way(ring, True, highway='secondary', junction='roundabout', width=7)
way([(153, 0), (240, 4)], **AV)
way([(140, 13), (138, 60), (150, 130), (152, 210)], highway='residential', name='Rua do Bosque')
way([(-60, -210), (-60, -120), (-60, -70), (-60, 0), (-60, 70), (-56, 130), (-60, 210)], highway='residential', name='Rua do Comércio', sidewalk='both', width=8)
way([(-130, -210), (-130, -70), (-130, 0), (-130, 70), (-128, 132), (-120, 210)], highway='residential', name='Rua São João')
way([(-230, 74), (-130, 70), (-95, 70), (-60, 70), (-20, 70), (20, 70), (38, 74)], highway='residential', name='Rua das Acácias')
way([(-230, 140), (-128, 132), (-95, 126), (-56, 130), (30, 138)], highway='residential', name='Ladeira do Mirante', surface='sett')
way([(-230, -70), (-130, -70), (-60, -70), (20, -70), (36, -66)], highway='residential', name='Rua Dona Inês', oneway='yes')
way([(20, 0), (22, 24), (30, 48), (20, 70)], highway='living_street', name='Travessa do Porto')
way([(20, 0), (20, -30), (20, -70)], highway='residential', name='Rua da Estação')
way([(112, -210), (112, -62)], highway='tertiary', name='Via Expressa'); way([(112, -62), (112, -20), (112, 20), (112, 62)], highway='tertiary', name='Via Expressa', bridge='yes', layer=2); way([(112, 62), (112, 120), (104, 210)], highway='tertiary', name='Via Expressa')
way([(-95, 70), (-95, 78)], highway='footway'); way([(-95, 78), (-95, 118)], highway='steps', width=3); way([(-95, 118), (-95, 126)], highway='footway')
way([(-20, 0), (-20, 12), (-20, 36), (-22, 58), (-20, 70)], highway='footway', surface='paving_stones', width=3); way([(-60, 36), (-20, 36), (26, 36)], highway='footway', width=2.5)
way([(20, -30), (32, -30), (40, -30)], highway='service'); way([(180, -210), (176, 0), (182, 210)], railway='rail')
way([(158, 210), (150, 100), (120, 88), (98, 95), (84, 92)], highway='path')
# water, parks, ground
way([(80, -230), (62, -110), (68, -30), (70, 30), (60, 110), (74, 230)], waterway='river', width=15, name='Rio Manso')
area([(-52, 40), (-46, 52), (-36, 55), (-30, 48), (-34, 41), (-44, 39)], natural='water', water='pond')
area([(-53, 9), (12, 9), (18, 30), (20, 48), (12, 62), (-53, 62)], leisure='park', name='Praça da Matriz')
box(126, 66, 146, 126, natural='wood'); box(24, -62, 42, -36, amenity='parking', surface='asphalt'); box(-124, -190, -72, -140, leisure='pitch', sport='soccer'); box(-210, -64, -136, -8, landuse='residential'); box(-124, -64, -66, -8, landuse='residential'); box(-52, -132, 14, -78, landuse='residential'); box(-52, 78, 40, 124, landuse='residential'); box(122, -120, 170, -26, landuse='industrial')
box(30, 82, 40, 120, landuse='grass')
# buildings: south west blocks, rows of houses (party walls), some with data and some without
for i, x in enumerate(range(-124, -68, 9)): box(x, -62, x + 9, -52 + i % 3, building='house', addr__street='Rua Dona Inês', addr__housenumber=101 + 2 * i, **({'building__levels': 2} if i % 3 == 0 else {}))
box(-122, -24, -110, -12, building='house', building__levels=1, roof__shape='gabled', building__colour='#e9c46a', addr__housenumber=12)
area([(-106, -10), (-90, -10), (-90, -17), (-98, -17), (-98, -28), (-106, -28)], building='house', roof__shape='hipped', building__levels=2, addr__housenumber=20)
box(-86, -30, -68, -10, building='apartments', building__levels=8, name='Edifício Aurora', addr__housenumber=30)
for i, y in enumerate(range(-60, -14, 15)): box(-152, y, -141, y + 10, turn=[0, 4, -3, 0][i], building='yes', addr__housenumber=201 + 2 * i)
for i, x in enumerate(range(-208, -160, 16)): box(x, -26, x + 10, -14, turn=3 * i, building='detached', roof__shape=['gabled', 'hipped', 'flat'][i])
# south centre
box(-50, -88, -36, -78, building='retail', name='Padaria Estrela', height=4.5, addr__housenumber=5); box(-36, -92, -24, -78, building='retail', name='Farmácia Vida', building__levels=2)
box(-24, -90, -8, -78, building='commercial', name='Mercado Popular', building__levels=1); box(-6, -96, 12, -78, building='office', height=27, building__colour='#9fb4c2', roof__shape='flat')
outer = way([(-52, -64), (-52, -10), (-26, -10)]); outer2 = way([(-26, -10), (-26, -64), (-52, -64)]); inner = box(-44, -54, -34, -20)
rel([(outer, 'outer'), (outer2, 'outer'), (inner, 'inner')], type='multipolygon', building='school', name='Escola Municipal', building__levels=2)
box(-18, -34, 10, -10, building='civic', name='Museu', height=12, roof__shape='mansard', roof__height=3); box(-16, -62, -6, -48, building='house', roof__shape='gambrel', building__levels=2); box(-2, -62, 10, -50, building='yes')
# church with a tower as parts
box(-118, 12, -98, 28, building='church', name='Igreja Matriz', height=16); box(-118, 14, -103, 26, building__part='yes', height=12, roof__shape='gabled', roof__height=4); box(-103, 16, -97.5, 24, building__part='yes', height=22, roof__shape='pyramidal', roof__height=6, building__colour='white')
box(-92, 10, -70, 30, building='hotel', building__levels=5, roof__shape='flat', building__material='brick', name='Hotel Central')
box(-122, 44, -112, 58, building='house', roof__shape='skillion', building__levels=2); area([(-104, 44), (-92, 42), (-86, 50), (-90, 60), (-103, 59)], building='yes', building__levels=2, roof__shape='gabled'); box(-80, 44, -68, 60, building='house', roof__shape='hipped', roof__colour='#7a4a3a')
# north: the hillside
for i, x in enumerate(range(-50, 26, 13)): box(x, 80, x + 9, 91 + i % 2, building='house', addr__street='Rua das Acácias', addr__housenumber=300 + 2 * i, **({'roof__shape': 'gabled'} if i % 2 else {}))
for i, x in enumerate(range(-125, -100, 12)): box(x, 80, x + 9, 92, building='yes')
for i, x in enumerate(range(-92, -70, 12)): box(x, 80, x + 10, 92, building='house', building__levels=1 + i % 2)
for i, x in enumerate(range(-50, 26, 15)): box(x, 112, x + 10, 123, building='yes')
area([(-30 + 7 * math.cos(math.radians(a)), 152 + 7 * math.sin(math.radians(a))) for a in range(0, 360, 20)], building='yes', roof__shape='dome', building__levels=1, name='Observatório')
# east bank
box(124, -84, 160, -40, building='warehouse', height=9, roof__shape='gabled'); box(124, -112, 150, -92, building='industrial', roof__shape='round'); box(88, -52, 102, -40, building='roof', amenity='fuel', height=5); box(118, 22, 130, 40, building='yes', building__levels=3); box(84, 30, 98, 46, building='yes')
# what is on the street
for x in range(-220, 40, 28): node(x, 75.0 - (x + 220) * 4 / 90 if x < -130 else 75.0, power='pole')
way([(x, 75.0 - (x + 220) * 4 / 90 if x < -130 else 75.0) for x in range(-220, 40, 28)], power='minor_line'); way([(170, -180), (166, -20), (166, 130)], power='line')
for p in ((170, -180), (166, -20), (166, 130)): node(*p, power='tower')
for x in (-115, -80, -40, 0): node(x, 8.2, highway='street_lamp')
for x, y in ((-100, 0), (-60, -6), (-20, 0), (-60, 36), (-130, 60)): node(x, y, highway='crossing', crossing='marked')
way([(-60, -70), (-60, -6), (-60, 0)], highway='no'); node(-60, 0, highway='traffic_signals'); node(20, -8, highway='stop', direction='forward'); node(20, 60, highway='stop')
for i, a in enumerate(range(0, 360, 40)): node(4 + 6 * math.cos(math.radians(a)), 46 + 6 * math.sin(math.radians(a)), natural='tree', height=6 + i % 3)
for p in ((-12, 20), (-6, 50), (-28, 30)): node(*p, natural='tree', leaf_type='palm', height=9)
node(-2, 24, amenity='fountain'); node(-17, 22, amenity='bench'); node(-17, 48, amenity='bench'); node(-17, 25, amenity='waste_basket'); node(-90, 7.5, highway='bus_stop', name='Matriz'); node(-52, -7.4, emergency='fire_hydrant'); way([(-50, 12), (-24, 12)], natural='tree_row')
g = node(-140, -30, barrier='gate', width=3.4); way([(-140, -62), g, (-140, -10), (-160, -10)], barrier='wall', height=2.2); way([(122, -122), (122, -30), (164, -30)], barrier='fence'); way([(-52, 63.5), (10, 63.5)], barrier='hedge', height=1)
for x in (-23, -21.6, -18.4, -17): node(x, 8.6, barrier='bollard')
B = (ll(-215, -195), ll(215, 195))
# XML
def esc(s): return s.replace('&', '&amp;').replace('"', '&quot;').replace('<', '&lt;')
def deg(v): return ('-' if v < 0 else '') + '%d.%07d' % divmod(abs(v), 10 ** 7)
o = ['<?xml version="1.0" encoding="UTF-8"?>\n<osm version="0.6" generator="citytest sample">\n <bounds minlat="%s" minlon="%s" maxlat="%s" maxlon="%s"/>' % (deg(B[0][0]), deg(B[0][1]), deg(B[1][0]), deg(B[1][1]))]
def tags(t): return ''.join('\n  <tag k="%s" v="%s"/>' % (esc(k), esc(v)) for k, v in t.items())
for i, (la, lo), t in nodes: o.append(' <node id="%d" lat="%s" lon="%s"%s' % (i, deg(la), deg(lo), '>' + tags(t) + '\n </node>' if t else '/>'))
for i, r, t in ways: o.append(' <way id="%d">%s%s\n </way>' % (i, ''.join('\n  <nd ref="%d"/>' % n for n in r), tags(t)))
for i, m, t in rels: o.append(' <relation id="%d">%s%s\n </relation>' % (i, ''.join('\n  <member type="way" ref="%d" role="%s"/>' % q for q in m), tags(t)))
xml = '\n'.join(o) + '\n</osm>\n'; open(D + '/sample.osm', 'w', encoding='utf-8').write(xml); open(D + '/broken.osm', 'w', encoding='utf-8').write(xml[:900])
# PBF
def vi(n):
    b = b''
    while n > 127: b += bytes([n & 127 | 128]); n >>= 7
    return b + bytes([n])
def zz(n): return vi(n * 2 if n >= 0 else -n * 2 - 1)
def F(f, v): return vi(f << 3) + vi(v) if isinstance(v, int) else vi(f << 3 | 2) + vi(len(v)) + v
def delta(l): return b''.join(zz(b - a) for a, b in zip([0] + l[:-1], l))
S, SI = [b''], {}
def st(s):
    if s not in SI: SI[s] = len(S); S.append(s.encode())
    return SI[s]
kv = b''.join(b''.join(vi(st(k)) + vi(st(v)) for k, v in t.items()) + vi(0) for _, _, t in nodes)
dense = F(1, delta([n[0] for n in nodes])) + F(8, delta([n[1][0] for n in nodes])) + F(9, delta([n[1][1] for n in nodes])) + F(10, kv)
def kvs(t): return F(2, b''.join(vi(st(k)) for k in t)) + F(3, b''.join(vi(st(v)) for v in t.values()))
wg = b''.join(F(3, F(1, i) + kvs(t) + F(8, delta(r))) for i, r, t in ways)
rg = b''.join(F(4, F(1, i) + kvs(t) + F(8, b''.join(vi(st(r)) for _, r in m)) + F(9, delta([w for w, _ in m])) + F(10, vi(1) * len(m))) for i, m, t in rels)
def blob(kind, raw):
    z = F(2, len(raw)) + F(3, zlib.compress(raw)); h = F(1, kind.encode()) + F(3, len(z)); return struct.pack('>I', len(h)) + h + z
hb = b''.join(vi(f << 3) + zz(v * 100) for f, v in ((1, B[0][1]), (2, B[1][1]), (3, B[1][0]), (4, B[0][0])))
pbf = blob('OSMHeader', F(1, hb) + F(4, b'OsmSchema-V0.6') + F(4, b'DenseNodes')) + blob('OSMData', F(1, b''.join(F(1, s) for s in S)) + F(2, F(2, dense)) + F(2, wg) + F(2, rg))
open(D + '/sample.osm.pbf', 'wb').write(pbf); open(D + '/broken.osm.pbf', 'wb').write(pbf[:-400] + bytes(400))
# relief: SRTM 3" tile, and a 1" GeoTIFF the way Copernicus writes it (32 bit float, tiles, deflate, predictor 3)
def lev(la, lo): return ground((lo - LON) * MX, (la - LAT) * MY)
with open(D + '/S28W041.hgt', 'wb') as f:
    for j in range(1201):
        la = -27 - j / 1200
        f.write(b''.join(struct.pack('>h', round(lev(la, -41 + i / 1200)) if abs(i - 600) < 40 and abs(j - 600) < 40 else 24) for i in range(1201)))
def tif(path, lat, lon, cut=None):
    W = H = 128; T = 64; px = 1 / 3600; x0, y0 = lon - W / 2 * px, lat + H / 2 * px; data = []
    for ty in range(2):
        for tx in range(2):
            raw = b''
            for r in range(T):
                v = [struct.pack('>f', lev(y0 - (ty * T + r + .5) * px, x0 + (tx * T + c + .5) * px)) for c in range(T)]; b = bytes(v[c][k] for k in range(4) for c in range(T)); raw += bytes([b[0]]) + bytes((b[i] - b[i - 1]) & 255 for i in range(1, len(b)))
            data.append(zlib.compress(raw))
    extra, E = b'', []; base = 8 + sum(map(len, data)); off = []; p = 8
    for d in data: off.append(p); p += len(d)
    def e(i, ty, vals):
        nonlocal extra
        b = vals if isinstance(vals, bytes) else struct.pack('<%d%s' % (len(vals), {3: 'H', 4: 'I', 12: 'd'}[ty]), *vals); n = len(b) if ty == 2 else len(vals)
        if len(b) > 4: E.append(struct.pack('<HHII', i, ty, n, base + len(extra))); extra += b + b'\0' * (len(b) & 1)
        else: E.append(struct.pack('<HHI', i, ty, n) + b.ljust(4, b'\0'))
    e(256, 3, [W]); e(257, 3, [H]); e(258, 3, [32]); e(259, 3, [8]); e(262, 3, [1]); e(277, 3, [1]); e(317, 3, [3]); e(322, 3, [T]); e(323, 3, [T]); e(324, 4, off); e(325, 4, [len(d) for d in data]); e(339, 3, [3]); e(33550, 12, [px, px, 0.0]); e(33922, 12, [0.0, 0.0, 0.0, x0, y0, 0.0]); e(34735, 3, [1, 1, 0, 3, 1024, 0, 1, 2, 1025, 0, 1, 1, 2048, 0, 1, 4326])
    out = struct.pack('<2sHI', b'II', 42, base + len(extra)) + b''.join(data) + extra + struct.pack('<H', len(E)) + b''.join(E) + b'\0' * 4; open(path, 'wb').write(out[:cut])
tif(D + '/dem.tif', LAT, LON); tif(D + '/far.tif', LAT + 0.5, LON); tif(D + '/broken.tif', LAT, LON, 200)
print('%d points, %d ways, %d relations' % (len(nodes), len(ways), len(rels)))
