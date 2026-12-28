# Roda dentro do Blender, chamado por bl_human.py: tracos do rosto sorteados pela semente e expressoes como formas (shape keys), com os alvos CC0 do MakeHuman.
import gzip, os
import numpy as np

# tracos: (nome, menos, mais, quanto). "@" vira l e r, com o mesmo peso
TRAITS = (("nose_width", "nose/nose-scale-horiz-decr", "nose/nose-scale-horiz-incr", .45), ("nose_height", "nose/nose-scale-vert-decr", "nose/nose-scale-vert-incr", .4), ("nose_depth", "nose/nose-scale-depth-decr", "nose/nose-scale-depth-incr", .4),
          ("nose_hump", "nose/nose-hump-decr", "nose/nose-hump-incr", .5), ("nose_point", "nose/nose-point-down", "nose/nose-point-up", .4), ("nose_tip", "nose/nose-point-width-decr", "nose/nose-point-width-incr", .5),
          ("mouth_width", "mouth/mouth-scale-horiz-decr", "mouth/mouth-scale-horiz-incr", .4), ("upper_lip", "mouth/mouth-upperlip-volume-decr", "mouth/mouth-upperlip-volume-incr", .5), ("lower_lip", "mouth/mouth-lowerlip-volume-decr", "mouth/mouth-lowerlip-volume-incr", .5),
          ("cupid", "mouth/mouth-cupidsbow-decr", "mouth/mouth-cupidsbow-incr", .5), ("cheekbone", "cheek/@-cheek-bones-decr", "cheek/@-cheek-bones-incr", .5), ("cheek", "cheek/@-cheek-volume-decr", "cheek/@-cheek-volume-incr", .4),
          ("jaw", "chin/chin-width-decr", "chin/chin-width-incr", .45), ("jaw_bone", "chin/chin-bones-decr", "chin/chin-bones-incr", .45), ("chin", "chin/chin-prominent-decr", "chin/chin-prominent-incr", .4), ("chin_height", "chin/chin-height-decr", "chin/chin-height-incr", .4),
          ("eye_size", "eyes/@-eye-scale-decr", "eyes/@-eye-scale-incr", .3), ("eye_corner", "eyes/@-eye-corner2-down", "eyes/@-eye-corner2-up", .45), ("eye_gap", "eyes/@-eye-trans-in", "eyes/@-eye-trans-out", .3), ("brow_angle", "eyebrows/eyebrows-angle-down", "eyebrows/eyebrows-angle-up", .4),
          ("brow_height", "eyebrows/eyebrows-trans-down", "eyebrows/eyebrows-trans-up", .3), ("forehead", "forehead/forehead-scale-vert-decr", "forehead/forehead-scale-vert-incr", .35), ("ear", "ears/@-ear-scale-decr", "ears/@-ear-scale-incr", .4))
SHAPES = ("head/head-oval", "head/head-round", "head/head-rectangular", "head/head-square", "head/head-diamond", "head/head-triangular", "head/head-invertedtriangular")
ASYM = ("asym-brown-1", "asym-brown-2", "asym-cheek-1", "asym-eye-1", "asym-eye-4", "asym-jaw-1", "asym-mouth-1", "asym-mouth-2", "asym-nose-1", "asym-nose-4")
# formas que o arquivo leva: nome -> (alvo de musculo, quanto)
KEYS = {"blink_left": (("eye-left-closure", 1),), "blink_right": (("eye-right-closure", 1),), "eyes_wide": (("eye-left-opened-up", 1), ("eye-right-opened-up", 1)), "squint": (("eye-left-slit", 1), ("eye-right-slit", 1)),
        "brow_down": (("eyebrows-left-down", 1), ("eyebrows-right-down", 1)), "brow_up": (("eyebrows-left-up", 1), ("eyebrows-right-up", 1)), "brow_inner_up": (("eyebrows-left-inner-up", 1), ("eyebrows-right-inner-up", 1)),
        "jaw_open": (("mouth-open", 1),), "smile": (("mouth-corner-puller", 1),), "lip_raise": (("mouth-upward-retraction", .6),), "frown": (("mouth-depression", 1),), "pucker": (("mouth-pursing", 1),), "lips_part": (("mouth-parling", 1),), "lips_press": (("mouth-compression", 1),),
        "sneer": (("nose-left-elevation", 1), ("nose-right-elevation", 1))}
# a cara com que a pessoa sai: pesos das formas acima
FACES = {"relaxed": {"smile": .22, "squint": .10}, "neutral": {}, "smile": {"smile": .80, "squint": .35, "lip_raise": .15}, "laugh": {"smile": .90, "squint": .55, "lip_raise": .55, "jaw_open": .22}, "serious": {"brow_down": .35, "lips_press": .30, "squint": .15},
         "angry": {"brow_down": .95, "squint": .40, "sneer": .45, "lips_press": .45}, "sad": {"brow_inner_up": .85, "frown": .60, "squint": .20}, "surprised": {"brow_up": .90, "eyes_wide": .70, "jaw_open": .45}, "tired": {"blink_left": .30, "blink_right": .30, "brow_inner_up": .20, "frown": .20}}


def root(ts):
    import inspect
    d = os.path.dirname(os.path.dirname(inspect.getfile(ts)))
    return os.path.join(d, "data", "targets")


def delta(ts, name, n):
    """um alvo como (n,3), nos eixos e no tamanho do Blender"""
    out, p = np.zeros((n, 3), np.float32), os.path.join(root(ts), *name.split("/")) + ".target.gz"
    if not os.path.isfile(p):
        return out
    with gzip.open(p, "rt", encoding="utf-8", errors="replace") as f:
        for line in f:
            w = line.split()
            if len(w) == 4 and w[0].isdigit() and int(w[0]) < n:
                x, y, z = map(float, w[1:])
                out[int(w[0])] = (x * .1, -z * .1, y * .1)
    return out


def coords(o):
    v = np.empty(len(o.data.vertices) * 3, np.float32)
    o.data.vertices.foreach_get("co", v)
    return v.reshape(-1, 3)


def mixed(o):
    """vertices com as formas ligadas"""
    v = coords(o).copy()
    if o.data.shape_keys:
        ks, q = o.data.shape_keys.key_blocks, np.empty(v.size, np.float32)
        ks[0].data.foreach_get("co", q)
        base, v = q.copy(), q.reshape(-1, 3).copy()
        for k in ks[1:]:
            if k.value:
                k.data.foreach_get("co", q)
                v += (q - base).reshape(-1, 3) * k.value
    return v


def identity(ts, body, rng, age):
    """tracos so desta pessoa: sem isto, todo homem e toda mulher da mesma idade tem o mesmo rosto. Vai numa forma, somada depois com as do corpo"""
    n, d, k = len(body.data.vertices), 0, .6 if age < 14 else 1.
    for _, less, more, amp in TRAITS:
        w = float(np.clip(rng.normal(0, .5), -1, 1)) * amp * k
        t = more if w > 0 else less
        for s in ("l", "r") if "@" in t else ("",):
            d = d + delta(ts, t.replace("@", s), n) * abs(w)
    d = d + delta(ts, SHAPES[int(rng.integers(len(SHAPES)))], n) * float(rng.uniform(.1, .45)) * k
    for i in rng.choice(len(ASYM), 4, replace=False):                       # nenhum rosto e igual dos dois lados
        d = d + delta(ts, "asym/%s-%s" % (ASYM[i], "lr"[int(rng.integers(2))]), n) * float(rng.uniform(.10, .30))
    if not body.data.shape_keys:
        body.shape_key_add(name="Basis")
    key = body.shape_key_add(name="identity", from_mix=False)
    base = np.empty(n * 3, np.float32)
    body.data.shape_keys.key_blocks[0].data.foreach_get("co", base)
    key.data.foreach_set("co", base + d.ravel())
    key.value = 1.


def follow(path, D):
    """o quanto cada vertice de uma peca (.mhclo) anda quando o corpo anda D: media dos tres vertices em que ele se apoia"""
    out, on = [], False
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            w = line.split()
            if w and w[0] == "verts":
                on = True
            elif on and w:
                if not w[0].lstrip("-").isdigit():
                    break
                out.append(D[int(w[0])] if len(w) < 6 else sum(D[int(w[i])] * float(w[i + 3]) for i in range(3)))
    return np.array(out, np.float32)


def lower_jaw(o):
    """por vertice dos dentes: 1 na arcada de baixo, que desce com o queixo. As duas se encostam num plano que sobe para tras; cada dente vai inteiro"""
    v = coords(o)
    a = np.stack([np.ones(len(v)), v[:, 1]], 1)
    up = v[:, 2] - a @ np.linalg.lstsq(a, v[:, 2], rcond=None)[0]
    e = np.empty(len(o.data.edges) * 2, np.int32)
    o.data.edges.foreach_get("vertices", e)
    e, lab = e.reshape(-1, 2), np.arange(len(v))
    while True:
        new = lab.copy()
        low = np.minimum(lab[e[:, 0]], lab[e[:, 1]])
        np.minimum.at(new, e[:, 0], low)
        np.minimum.at(new, e[:, 1], low)
        if (new == lab).all():
            break
        lab = new
    n = np.bincount(lab, minlength=len(v))
    whole = np.bincount(lab, up, len(v))[lab] / n[lab] < .0005
    return np.where(n[lab] < 200, whole, np.clip(.5 - (up - .0005) / .003, 0, 1)).astype(np.float32)      # a gengiva e uma so: estica entre as duas


def seat_teeth(o):
    """os dentes do pacote ficam altos (o labio esconde os de cima) e a gengiva fura a bochecha quando a boca mexe: desce e estreita"""
    v = coords(o).copy()
    v[:, 0] *= .90
    v[:, 1] += .0016
    v[:, 2] -= .0032
    o.data.vertices.foreach_set("co", v.ravel())


def store(ts, body, looks, pieces):
    """guarda as formas em atributos dos vertices: assim elas passam pelos cortes e pela reducao. pieces: (objeto, arquivo, so estas formas ou None)"""
    n, race = len(body.data.vertices), looks if looks in ("african", "asian", "caucasian") else "caucasian"
    for name, parts in KEYS.items():
        D = sum(delta(ts, "expression/units/%s/%s" % (race, t), n) * w for t, w in parts)
        if not np.any(D):
            continue
        for o, path, only in [(body, None, None)] + pieces:
            if only and name not in only:
                continue
            d = D if path is None else follow(path, D)
            if only and len(d) == len(o.data.vertices):
                w, v = lower_jaw(o), coords(o)
                d = d * (w[:, None] * np.array([0, .9, .85], np.float32))
                d[:, 0] = -.16 * v[:, 0] * w * np.clip((v[:, 1] - v[:, 1].min()) / .012, 0, 1)      # a bochecha estica por cima dos molares
            if len(d) == len(o.data.vertices) and np.abs(d).max() > 1e-5:
                o.data.attributes.new("key_" + name, "FLOAT_VECTOR", "POINT").data.foreach_set("vector", d.ravel())


def finish(o, scale, face):
    """atributos -> formas do glTF, com o peso da cara pedida"""
    names = [a.name for a in o.data.attributes if a.name.startswith("key_")]
    if not names:
        return
    base, D = coords(o).ravel(), {}
    for k in names:
        d = np.empty(len(base), np.float32)
        o.data.attributes[k].data.foreach_get("vector", d)
        D[k] = d * scale
    for k in names:
        o.data.attributes.remove(o.data.attributes[k])
    o.shape_key_add(name="Basis")
    for k in KEYS:
        if "key_" + k in D:
            s = o.shape_key_add(name=k, from_mix=False)
            s.data.foreach_set("co", base + D["key_" + k])
            s.value = FACES[face].get(k, 0.)
