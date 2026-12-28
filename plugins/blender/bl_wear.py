# Roda dentro do Blender, chamado por bl_human.py: escolhe as pecas de roupa (pacote CC0 do MakeHuman instalado), separa cada uma por molde
# e pinta tecido, cor e estampa novos. Assim uma duzia de modelos vira centenas de roupas, e a marca do pacote some das camisetas.
import os
import numpy as np
import bpy

# peca -> (recurso, lado de cima ou de baixo, tecido padrao). Os moldes acima do quadril sao "top"
GARMENTS = {"tee": ("male_casualsuit04", "top", "jersey"), "loose_tee": ("male_casualsuit06", "top", "jersey"), "long_sleeve": ("male_casualsuit02", "top", "jersey"), "shirt": ("male_casualsuit03", "top", "poplin"),
            "jacket": ("male_casualsuit05", "top", "canvas"), "work_shirt": ("male_casualsuit01", "all", "poplin"), "suit": ("male_elegantsuit01", "all", "wool"), "overalls": ("male_worksuit01", "all", "denim"),
            "fitted_tee": ("female_casualsuit01", "top", "jersey"), "blouse": ("female_elegantsuit01", "top", "poplin"), "sport_top": ("female_sportsuit01", "top", "stretch"),
            "jeans": ("male_casualsuit04", "bottom", "denim"), "chinos": ("male_casualsuit04", "bottom", "twill"), "slim_jeans": ("female_casualsuit01", "bottom", "denim"), "slim_trousers": ("female_casualsuit01", "bottom", "twill"),
            "shorts": ("female_casualsuit02", "bottom", "denim"), "skirt": ("female_elegantsuit01", "bottom", "wool"), "leggings": ("female_sportsuit01", "bottom", "stretch")}
WHOLE = [k for k, v in GARMENTS.items() if v[1] == "all"]
TOPS, BOTTOMS = [k for k, v in GARMENTS.items() if v[1] != "bottom"], [k for k, v in GARMENTS.items() if v[1] == "bottom"]
# o que cada traje sorteia: homem, mulher. As calcas acompanham o molde da peca de cima
SETS = {"casual": ((("tee", "loose_tee", "long_sleeve", "shirt", "jacket", "work_shirt"), ("jeans", "jeans", "chinos")), (("fitted_tee", "blouse", "shirt", "jacket", "long_sleeve", "loose_tee"), ("slim_jeans", "slim_jeans", "slim_trousers", "skirt"))),
        "work": ((("overalls", "work_shirt"), ("jeans",)), (("overalls", "work_shirt"), ("jeans",))), "elegant": ((("suit",), ("chinos",)), (("blouse", "blouse", "suit"), ("skirt", "slim_trousers"))),
        "sport": ((("tee", "long_sleeve"), ("chinos",)), (("sport_top", "fitted_tee"), ("leggings",)))}
SHOES = {"casual": ("shoes01", "shoes02", "shoes04", "shoes05", "shoes06"), "work": ("shoes01", "shoes03", "shoes04"), "elegant": ("shoes03", "shoes04"), "sport": ("shoes05", "shoes06")}
COLORS = {"white": "#dcdad4", "black": "#1d1d20", "gray": "#84878c", "navy": "#232f4a", "blue": "#3c5f8f", "light_blue": "#8ba6bf", "red": "#9c2b2b", "burgundy": "#63202b", "green": "#31503c", "olive": "#5a5a40", "yellow": "#c79c3a", "orange": "#b5632f",
          "brown": "#5e4433", "beige": "#c2ad8c", "pink": "#c78f92", "purple": "#54406b", "teal": "#2b6268", "indigo": "#27354f"}
DYES = {"jersey": ("white", "black", "gray", "navy", "burgundy", "green", "yellow", "orange", "light_blue", "beige", "teal", "pink"), "poplin": ("white", "light_blue", "navy", "burgundy", "beige", "green", "pink", "black", "olive"), "canvas": ("olive", "navy", "brown", "beige", "black", "burgundy"),
        "wool": ("black", "navy", "gray", "brown", "burgundy", "olive"), "denim": ("wash", "wash", "indigo", "black", "gray"), "twill": ("beige", "olive", "navy", "gray", "brown", "black"), "stretch": ("black", "navy", "gray", "teal", "purple", "burgundy")}
PATTERNS = {"jersey": ("plain", "plain", "melange", "melange", "breton"), "poplin": ("plain", "stripes", "plaid", "oxford", "plaid"), "wool": ("plain", "herringbone", "pinstripe")}
ALL_PATTERNS = ("plain", "melange", "breton", "stripes", "plaid", "oxford", "herringbone", "pinstripe")
ROUGH = {"jersey": .92, "poplin": .84, "canvas": .80, "wool": .95, "denim": .88, "twill": .86, "stretch": .62}
SCANS = {"jersey": "cotton_jersey", "poplin": "stretch_poplin", "canvas": "caban", "wool": "caban", "twill": "rough_linen", "stretch": "bi_stretch"}


def rgb(h):
    return np.array([int(h.lstrip("#")[i:i + 2], 16) / 255 for i in (0, 2, 4)], np.float32)


def choose(op, outfit, woman, adult, rng):
    """[(peca, tecido, cor, estampa)] e o sapato. O que o pedido diz vale; o resto sai da semente"""
    tops, bottoms = SETS[outfit][woman and adult]
    top = op.get("top") or tops[int(rng.integers(len(tops)))]
    if woman and adult and top == "tee":
        top = "fitted_tee"
    out, low = [], "jeans" if top == "work_shirt" else None
    if GARMENTS[top][1] != "all":
        low = op.get("bottom") or bottoms[int(rng.integers(len(bottoms)))]
        if woman and adult:
            low = {"jeans": "slim_jeans", "chinos": "slim_trousers"}.get(low, low)
    if low == "shorts" and not (woman and adult):               # no pacote so ha a bermuda feminina, curta
        low = "jeans"
    if top == "sport_top" and not (woman and adult):
        top = "tee"
    used = None
    for g, side in ((top, "top"), (low, "bottom")):
        if not g:
            continue
        cloth = GARMENTS[g][2]
        dyes = [c for c in (("black", "navy", "gray", "navy", "brown") if g == "suit" else DYES[cloth]) if c != used]
        dye = op.get(side + "_color") or dyes[int(rng.integers(len(dyes)))]
        pats = PATTERNS.get(cloth, ("plain",))
        pat = (op.get("pattern") if side == "top" else None) or pats[int(rng.integers(len(pats)))]
        out.append((g, cloth, dye, pat))
        used = dye
    shoes = SHOES[outfit]
    return out, shoes[int(rng.integers(len(shoes)))]


# ---- moldes da peca
def panels(o):
    """por face: numero do molde (ilha de UV)"""
    me = o.data
    nl = len(me.loops)
    uv, lv = np.empty(nl * 2, np.float32), np.empty(nl, np.int32)
    me.uv_layers[0].data.foreach_get("uv", uv)
    me.loops.foreach_get("vertex_index", lv)
    q = np.round(uv.reshape(-1, 2) * 8192).astype(np.int64)
    _, node = np.unique(lv.astype(np.int64) << 32 | q[:, 0] << 16 | q[:, 1], return_inverse=True)
    lab = np.arange(node.max() + 1)
    start, total = np.empty(len(me.polygons), np.int32), np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_start", start)
    me.polygons.foreach_get("loop_total", total)
    face = np.repeat(np.arange(len(start)), total)
    while True:                                                 # o menor rotulo se espalha pela face e pelos cantos comuns
        f = np.full(len(start), 1 << 40)
        np.minimum.at(f, face, lab[node])
        new = lab.copy()
        np.minimum.at(new, node, f[face])
        if (new == lab).all():
            break
        lab = new
    _, isl = np.unique(f, return_inverse=True)
    return isl, uv.reshape(-1, 2), lv, start, total


def lower(z, isl, split, name):
    """por molde: e da peca de baixo? O meio dele fica abaixo de split; no casaco, os bolsos tambem, mas nao descem ate a coxa"""
    n = isl.max() + 1
    s, c, lo = np.zeros(n), np.zeros(n), np.full(n, 9.)
    np.add.at(s, isl, z)
    np.add.at(c, isl, 1)
    np.minimum.at(lo, isl, z)
    return (s / c < split) & ((lo < split - .14) | (name != GARMENTS["jacket"][0]))


def cut(o, side, split):
    """deixa so os moldes de cima ou de baixo: o que tem o meio abaixo de split e calca, saia ou bermuda"""
    import bmesh
    isl, _, lv, start, total = panels(o)
    z = np.array([v.co.z for v in o.data.vertices], np.float32)
    low = lower(z[lv], np.repeat(isl, total), split, o.name)
    gone = low if side == "top" else ~low
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if gone[isl[f.index]]], context="FACES")
    bm.to_mesh(o.data)
    bm.free()


# ---- tecido
def noise(rng, n, cell):
    k = max(2, n // cell)
    g = rng.standard_normal((k + 1, k + 1)).astype(np.float32)
    x = np.linspace(0, k, n, endpoint=False, dtype=np.float32)
    i = x.astype(int)
    f = x - i
    f = f * f * (3 - 2 * f)
    a = g[i][:, i] * (1 - f) + g[i][:, i + 1] * f
    b = g[i + 1][:, i] * (1 - f) + g[i + 1][:, i + 1] * f
    return a * (1 - f[:, None]) + b * f[:, None]


def blur(a, r):
    for ax in (0, 1):
        c = np.cumsum(np.concatenate([np.repeat(a.take([0], ax), r + 1, ax), a, np.repeat(a.take([-1], ax), r, ax)], ax), ax, dtype=np.float64)
        n = a.shape[ax]
        a = ((c.take(range(2 * r + 1, 2 * r + 1 + n), ax) - c.take(range(n), ax)) / (2 * r + 1)).astype(np.float32)
    return a


def edge(x, w):
    """0 a 1 com borda macia: x em metros"""
    return np.clip(x / w + .5, 0, 1)


def band(x, period, width, soft=.0007):
    """1 dentro de listras de largura width a cada period"""
    d = np.abs((x / period) % 1 - .5) * period
    return edge(width / 2 - d, soft)


def paint(X, Y, base, pat, luck, grain):      # luck: dois numeros de 0 a 1, os mesmos em todos os moldes da roupa
    """cor de cada texel do molde; X atravessa a peca, Y sobe por ela, em metros"""
    c = np.repeat(base[None], len(X), 0)
    light = float(base.mean())
    other = np.clip(base * .35, 0, 1) if light > .45 else np.clip(base * .35 + .62, 0, 1)      # segunda cor: o contrario em claridade
    if pat == "breton":
        c = c + (other - c) * band(Y, .024, .009)[:, None]
    elif pat == "stripes":
        c = c + (other - c) * (band(X, .013, .0036) * .85)[:, None]
    elif pat == "pinstripe":
        c = c + (np.clip(base + .28, 0, 1) - c) * (band(X, .015, .0014) * .55)[:, None]
    elif pat == "plaid":
        P = (.042, .058, .074)[int(luck[0] * 3)]
        accent = np.array([[.72, .60, .36], [.60, .16, .15], [.80, .80, .76]], np.float32)[int(luck[1] * 3)]
        a, b = band(X, P, P * .46), band(Y, P, P * .46)
        c = c + (other * .6 + base * .4 - c) * ((a + b) * .42)[:, None]
        t = np.maximum(band(X + P * .5, P, .0028), band(Y + P * .5, P, .0028))
        c = c + (accent - c) * (t * .55)[:, None]
    elif pat == "herringbone":
        z = np.abs(((X / .012) % 1) - .5) * .012
        c = c * (1 + .09 * (band(Y + z, .0036, .0018) - .5))[:, None]
    elif pat == "oxford":
        c = c * .82 + .18
    k = .10 if pat == "melange" else .03
    return c * (1 + k * grain)[:, None]


def scan(cloth, folder):
    """claridade de um tecido fotografado (folder: as pastas de Poly Haven, CC0, se o usuario tiver), 30 cm de lado"""
    p = os.path.join(folder, SCANS.get(cloth, "") + "_diff_1k.jpg") if folder else ""
    if not os.path.isfile(p):
        return None
    im = bpy.data.images.load(p, check_existing=False)
    im.scale(384, 384)
    a = np.empty(384 * 384 * 4, np.float32)
    im.pixels.foreach_get(a)
    bpy.data.images.remove(im)
    a = a.reshape(384, 384, 4)[:, :, :3].mean(2)
    return np.clip(a / blur(a, 60), .6, 1.5)


def redo(o, im, parts, rng, folder=""):
    """pinta a imagem im (compartilhada pela peca o) e devolve o material de cada face. parts: {"top": (peca, tecido, cor, estampa), "bottom": ...}"""
    n = im.size[0]
    if im.size[1] != n:
        im.scale(n, n)
    px = np.empty(n * n * 4, np.float32)
    im.pixels.foreach_get(px)
    px = px.reshape(n, n, 4)
    src, out = px[:, :, :3].copy(), px[:, :, :3]
    isl, uv, lv, start, total = panels(o)
    co = np.empty(len(o.data.vertices) * 3, np.float32)
    o.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    t = uv * n
    who = np.full((n, n), -1, np.int32)
    tri = [(s, s + k, s + k + 1, isl[i]) for i, (s, c) in enumerate(zip(start, total)) for k in range(1, c - 1)]
    ni = isl.max() + 1
    AX, AY = np.zeros((ni, 2)), np.zeros((ni, 2))
    wide, uvw = np.zeros(ni), np.zeros(ni)
    mid, cnt = np.zeros((ni, 3)), np.zeros(ni)
    np.add.at(mid, np.repeat(isl, total), co[lv])
    np.add.at(cnt, np.repeat(isl, total), 1)
    mid /= cnt[:, None]
    pad, high = 5., mid[:, 2].max() - .45
    for a, b, c, k in tri:
        A, B, C = t[a], t[b], t[c]
        D = (B[0] - A[0]) * (C[1] - A[1]) - (C[0] - A[0]) * (B[1] - A[1])
        if abs(D) < 1e-6:
            continue
        x0, x1 = max(0, int(min(A[0], B[0], C[0]) - pad)), min(n - 1, int(max(A[0], B[0], C[0]) + pad))
        y0, y1 = max(0, int(min(A[1], B[1], C[1]) - pad)), min(n - 1, int(max(A[1], B[1], C[1]) + pad))
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
        w1 = ((gx - A[0]) * (C[1] - A[1]) - (C[0] - A[0]) * (gy - A[1])) / D
        w2 = ((B[0] - A[0]) * (gy - A[1]) - (gx - A[0]) * (B[1] - A[1])) / D
        per = max(np.hypot(*(B - A)), np.hypot(*(C - A)), np.hypot(*(C - B)))
        s = pad * per / abs(D)
        w0 = 1 - w1 - w2
        near = (w0 > -s) & (w1 > -s) & (w2 > -s)
        inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        cell = who[y0:y1 + 1, x0:x1 + 1]
        cell[inside | near & (cell < 0)] = k
        # para onde "sobe" a peca neste molde: Z no tronco e nas pernas, o eixo do braco nas mangas
        P0, e1, e2 = co[lv[a]], co[lv[b]] - co[lv[a]], co[lv[c]] - co[lv[a]]
        arm = abs(mid[k][0]) > .20 and mid[k][2] > high
        up = np.array([-.72 * np.sign(mid[k][0]), 0, .69]) if arm else np.array([0, 0, 1.])
        h1, h2 = e1 @ up, e2 @ up
        g = np.array([h1 * (C[1] - A[1]) - h2 * (B[1] - A[1]), h2 * (B[0] - A[0]) - h1 * (C[0] - A[0])]) / D
        AY[k] += g * abs(D)
        wide[k] += np.linalg.norm(np.cross(e1, e2))
        uvw[k] += abs(D)
    low = lower(co[lv][:, 2], np.repeat(isl, total), parts["split"], o.name)
    names, mats = [], np.zeros(len(isl), np.int32)
    grains = [noise(rng, n, 2), noise(rng, n, 6)]
    grain = np.clip(grains[0] * .7 + grains[1] * .5, -2, 2)
    scans, luck = {}, rng.uniform(0, 1, 2)
    for k in range(ni):
        m = who == k
        if not m.any() or uvw[k] <= 0:
            continue
        side = "bottom" if "bottom" in parts and ("top" not in parts or low[k]) else "top"
        garment, cloth, dye, pat = parts[side]
        yy, xx = np.nonzero(m)
        mu = float(np.sqrt(wide[k] / uvw[k]))                    # metros por texel
        d = AY[k] / max(np.linalg.norm(AY[k]), 1e-9)
        Y, X = (xx * d[0] + yy * d[1]) * mu, (xx * d[1] - yy * d[0]) * mu
        c0 = src[yy, xx]
        lum = c0 @ np.array([.3, .59, .11], np.float32)
        med = np.median(c0, 0)
        ml = max(float(np.median(lum)), .02)
        hue = np.abs(c0 / np.maximum(c0.sum(1, keepdims=True), .02) - med / max(med.sum(), .02)).sum(1)     # quanto a cor foge da do pano: etiqueta, linha, estampa
        inner = garment == "jacket" and ml < .16 or garment == "shirt" or garment == "blouse"
        if garment == "jacket" and ml < .16:                                                        # a camisa por baixo do casaco
            cloth, dye, pat = "poplin", parts["under"], "plain"
        if garment == "suit":
            if ml > .25:                                                                            # camisa, gravata e punhos: a gravata e a parte colorida
                sat = c0.max(1) - c0.min(1)
                tie = np.clip((sat - .10) / .10, 0, 1)[:, None]
                want = rgb(COLORS[parts["under"]])
                out[yy, xx] = c0 * (1 - tie) + tie * np.clip(want * (.55 + .9 * lum[:, None] / .45), 0, 1)
                cloth = "poplin"
            else:
                det = .85 * np.clip(lum / ml, .25, 1.5) ** .8
                keep = np.clip((.45 - lum / ml) / .2, 0, 1)[:, None]                                # botoes e forro
                out[yy, xx] = paint(X, Y, rgb(COLORS[dye]), pat, luck, grain[yy, xx]) * det[:, None] * (1 - keep) + c0 * keep
        elif garment == "overalls":
            if ml > .9 or ml < .16:
                cloth = "jersey" if ml > .9 else "canvas"
                if ml > .9:
                    out[yy, xx] = paint(X, Y, rgb(COLORS[parts["under"]]), "plain", luck, grain[yy, xx])
            elif dye != "wash":
                out[yy, xx] = rgb(COLORS[dye]) * np.clip(lum / ml, .3, 1.7)[:, None]
        elif inner or garment == "jacket" and hue.mean() > .3:
            # o tecido listrado sai; ficam os botoes: manchas claras mais largas que uma listra
            box = np.zeros((n, n), np.float32)
            box[yy, xx] = np.clip((lum - .45) / .15, 0, 1) * (hue < .25)
            b = np.clip((blur(blur(box, 4), 2)[yy, xx] - .62) / .15, 0, 1)[:, None]
            out[yy, xx] = paint(X, Y, rgb(COLORS[dye]), pat, luck, grain[yy, xx]) * (1 - b) + np.array([.80, .78, .73], np.float32) * b
        elif garment == "shorts" and med[2] < med[0] * 1.1:                                         # molde do botao, rosa no pacote: metal escuro
            out[yy, xx] = np.array([.40, .37, .32], np.float32) * np.clip(lum / .55, .2, 1.3)[:, None]
        elif cloth in ("denim", "twill"):
            if dye != "wash":
                odd = np.clip((hue - .22) / .12, 0, 1)[:, None]
                det = np.clip(lum / ml, .3, 2.2) ** .75 if cloth == "denim" else np.clip(lum / ml, .45, 1.2) ** .25
                out[yy, xx] = paint(X, Y, rgb(COLORS[dye]), "plain", luck, grain[yy, xx]) * det[:, None] * (1 - odd) + c0 * odd
        elif garment == "work_shirt":
            out[yy, xx] = paint(X, Y, rgb(COLORS[dye]), pat, luck, grain[yy, xx]) * (np.clip(lum / ml, .4, 1.6) ** .9)[:, None]
        else:                                                                                       # malha: fica a sombra do pano, saem o logotipo e as faixas
            f = np.zeros((n, n), np.float32)
            f[yy, xx] = 0 if garment == "loose_tee" else np.clip(lum / ml, .7, 1.3) - 1            # nesta o logotipo e quase da cor do pano
            bad = np.zeros((n, n), np.float32)
            bad[yy, xx] = (hue > .10) | (np.abs(lum / ml - 1) > .28)
            keep = 1 - np.clip(blur(bad, 5)[yy, xx] * 6, 0, 1)
            out[yy, xx] = paint(X, Y, rgb(COLORS[dye]), pat, luck, grain[yy, xx]) * (1 + f[yy, xx] * keep * .8)[:, None]
        if cloth not in scans:
            scans[cloth] = scan(cloth, folder)
        if scans[cloth] is not None and dye != "wash":
            q = scans[cloth]
            out[yy, xx] *= q[(Y / .30 * 384).astype(int) % 384, (X / .30 * 384).astype(int) % 384][:, None]
        name = "%s_%s" % (garment if cloth == GARMENTS[garment][2] else "under", cloth)
        if name not in names:
            names.append(name)
        mats[isl == k] = names.index(name)
    np.clip(out, 0, 1, out)
    px[:, :, 3] = 1
    im.pixels.foreach_set(px.ravel())
    im.pack()
    return names, mats
