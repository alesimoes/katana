# Roda dentro do Blender (so usa numpy): pinta chamas de carro num retangulo que cobre a lateral. Nada de imagem de fora: a forma sai de linguas
# (curvas com raio que afina) unidas com transicao suave, o que da os vaos arredondados entre uma lingua e outra.
import numpy as np


def curve(ctrl, n):
    """Catmull-Rom por (s, z, raio)"""
    p = np.array(ctrl, float)
    p = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])
    out = []
    for i in range(1, len(p) - 2):
        t = np.linspace(0, 1, n, endpoint=False)[:, None]
        a, b, c, d = p[i - 1], p[i], p[i + 1], p[i + 2]
        out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
    out.append(p[-2][None])
    q = np.vstack(out)
    q[:, 2] = np.maximum(q[:, 2], .0015)
    return q


def tongue(s, z, r, length, rise, wave, heat=1.0, tip=.0015, turns=1.0, drop=False):
    """lingua que sai de (s, z), anda `length` para tras, sobe `rise` e ondula"""
    out = []
    for i in range(7):
        t = i / 6
        w = wave * np.sin(2 * np.pi * turns * t) * (1 - .25 * t)
        body = (1 - t) ** .8 * (1 + .30 * np.sin(np.pi * t)) if not drop else (np.sin(np.pi * t ** .55) ** .8 if t < 1 else 0)
        out.append((s + length * t, z + rise * t ** 1.25 + w, r * body + tip))
    return out, heat


def field(shapes, S, Z, k):
    """distancia com sinal (negativa dentro) e calor (1 na base, 0 na ponta), unidos com suavidade k"""
    acc = np.zeros(S.shape, np.float32)
    hot = np.zeros(S.shape, np.float32)
    for ctrl, heat in shapes:
        q = curve(ctrl, 7).astype(np.float32)
        best = np.full(S.shape, 9, np.float32)
        th = np.zeros(S.shape, np.float32)
        n = len(q) - 1
        for i in range(n):
            a, b = q[i], q[i + 1]
            dx, dz = b[0] - a[0], b[1] - a[1]
            h = np.clip(((S - a[0]) * dx + (Z - a[1]) * dz) / (dx * dx + dz * dz + 1e-9), 0, 1)
            d = np.hypot(S - a[0] - h * dx, Z - a[1] - h * dz) - (a[2] + (b[2] - a[2]) * h)
            m = d < best
            best[m] = d[m]
            th[m] = ((i + h) / n)[m]
        e = np.exp(np.clip(-best / k, -60, 60))
        acc += e
        h0, h1 = heat if isinstance(heat, tuple) else (heat, 0)      # calor na base e na ponta
        hot += e * (h0 + (h1 - h0) * th)
    return -k * np.log(acc + 1e-30), hot / (acc + 1e-30)


def ramp(x, stops):
    pos = [s[0] for s in stops]
    return np.stack([np.interp(x, pos, [s[1][i] for s in stops]) for i in range(3)], -1)


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def paint(shapes, holes, ghosts, box, size, seed=7):
    """box = (s0, s1, z0, z1) em metros; devolve (rgb linear, cobertura) com a linha 0 embaixo"""
    W, H = size
    s0, s1, z0, z1 = box
    S, Z = np.meshgrid(np.linspace(s0, s1, W, dtype=np.float32), np.linspace(z0, z1, H, dtype=np.float32))
    px = (s1 - s0) / W
    d, hot = field(shapes, S, Z, .017)
    if holes:                                            # olhos: gotas pretas dentro da massa
        dh, _ = field(holes, S, Z, .004)
        d = np.maximum(d, -dh)
    cov = smooth(px, -px, d)
    deep = np.clip(-d / .11, 0, 1)                      # quanto esta para dentro da borda
    x = np.clip(hot * .74 + deep * .36 - .06, 0, 1)
    rgb = ramp(x, [(0, (.13, .001, .002)), (.20, (.42, .004, .001)), (.42, (.78, .032, .001)), (.62, (.92, .115, .001)), (.82, (.98, .29, .002)), (1, (1, .55, .025))])
    rgb *= (.50 + .50 * smooth(.0, .030, -d))[..., None]     # aerografo: a borda e mais funda que o miolo
    line = smooth(.0026 + px, .0026 - px * .4, np.abs(d + .0026))       # filete claro na borda
    pin = np.array((1, .60, .12), np.float32) * (.45 + .55 * x)[..., None]
    rgb = rgb * (1 - line[..., None]) + pin * line[..., None]
    if ghosts:                                           # segunda camada, escura, atras: da profundidade no preto
        dg, hg = field(ghosts, S, Z, .02)
        cg = smooth(.012, -.05, dg) * .55 * (.25 + .75 * hg)
        under = np.array((.085, .0008, .0015), np.float32) * cg[..., None]
        rgb = rgb * cov[..., None] + under * (1 - cov[..., None])
        al = cov + (1 - cov) * cg
    else:
        rgb, al = rgb * cov[..., None], cov
    return rgb.astype(np.float32), al.astype(np.float32)


def srgb(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= .0031308, 12.92 * x, 1.055 * np.power(np.maximum(x, 1e-9), 1 / 2.4) - .055)
