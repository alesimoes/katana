"""Rasterizacao de triangulo por funcoes de aresta, com regra superior-esquerda e z-buffer. Vertices (x, y, z), com x e y inteiros em
1/16 de pixel e y para baixo."""


def edge(a, b, x, y):
    return (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])


def top_left(a, b):
    """na borda exata, o pixel e do triangulo que tem a aresta em cima ou a esquerda"""
    return b[1] < a[1] or (b[1] == a[1] and b[0] > a[0])


def raster(a, b, c, w, h):
    """gera (x, y, z) de cada pixel coberto"""
    area = edge(a, b, c[0], c[1])
    if not area:
        return
    if area < 0:
        b, c, area = c, b, -area
    xs, ys = (a[0], b[0], c[0]), (a[1], b[1], c[1])
    ta, tb, tc = (0 if top_left(*e) else 1 for e in ((b, c), (c, a), (a, b)))
    for y in range(max(0, min(ys) // 16), min(h, max(ys) // 16 + 1)):
        for x in range(max(0, min(xs) // 16), min(w, max(xs) // 16 + 1)):
            px, py = x * 16 + 8, y * 16 + 8                # centro do pixel
            u, v, t = edge(b, c, px, py), edge(c, a, px, py), edge(a, b, px, py)
            if u >= ta and v >= tb and t >= tc:
                yield x, y, (u * a[2] + v * b[2] + t * c[2]) / area


def draw(tris, w, h):
    """tris = [(a, b, c, cor)]; menor z = mais perto"""
    img, z = [[0] * w for _ in range(h)], [[float("inf")] * w for _ in range(h)]
    for a, b, c, color in tris:
        for x, y, d in raster(a, b, c, w, h):
            if d < z[y][x]:
                z[y][x], img[y][x] = d, color
    return img


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1); q = [(0, 0, 1), (256, 0, 1), (256, 256, 1), (0, 256, 1)]
    for t in range(80):                                    # leque: cada pixel exatamente uma vez
        m = (r.randrange(8, 248), r.randrange(8, 248), 1); tri = [(m, q[i], q[(i + 1) % 4])[::-1 if t & 1 else 1] for i in range(4)]
        px = [p[:2] for f in tri for p in raster(*f, 16, 16)]; assert len(px) == 256 == len(set(px))
    f = lambda z, c: ((0, 0, z), (256, 0, z), (0, 256, z), c)
    assert draw([f(5, 1), f(9, 2)], 16, 16)[0][0] == 1 == draw([f(9, 2), f(5, 1)], 16, 16)[0][0]
    assert list(raster((-99, -99, 1), (-50, -99, 1), (-99, -50, 1), 16, 16)) == []
