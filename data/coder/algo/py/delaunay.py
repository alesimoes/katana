"""Triangulacao de Delaunay por insercao (Bowyer e Watson), O(n^2), com inteiros exatos. O triangulo externo e finito: um
triangulo muito fino da borda pode faltar quando pontos do contorno sao quase colineares."""


def orient(a, b, c):
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def in_circle(a, b, c, d):
    """> 0: d dentro do circulo por a, b, c (anti-horario)"""
    (ax, ay), (bx, by), (cx, cy) = ((p[0] - d[0], p[1] - d[1]) for p in (a, b, c))
    return (ax * ax + ay * ay) * (bx * cy - cx * by) - (bx * bx + by * by) * (ax * cy - cx * ay) + (cx * cx + cy * cy) * (ax * by - bx * ay)


def delaunay(points):
    """pontos inteiros distintos; devolve triplas de indices em sentido anti-horario"""
    n, big = len(points), 10 ** 6 * (1 + max((abs(c) for p in points for c in p), default=0))
    p = [*points, (-big, -big), (big, -big), (0, big)]
    tris = {(n, n + 1, n + 2)}
    for i in range(n):
        bad = [t for t in tris if in_circle(p[t[0]], p[t[1]], p[t[2]], p[i]) > 0]
        edges = {(t[k], t[(k + 1) % 3]) for t in bad for k in range(3)}
        tris.difference_update(bad)
        tris.update((a, b, i) for a, b in edges if (b, a) not in edges and orient(p[a], p[b], p[i]) > 0)      # so a borda do buraco
    return [t for t in tris if max(t) < n]


# --- tests ---
if __name__ == "__main__":
    import random
    assert len(delaunay([(0, 0), (10, 0), (10, 10), (0, 10)])) == 2 and delaunay([(0, 0), (1, 1)]) == []
    r = random.Random(1)
    for n in range(3, 40):
        p = list({(r.randrange(2000), r.randrange(2000)) for _ in range(n)}); t = delaunay(p); area = 0
        for a, b, c in t:
            o = orient(p[a], p[b], p[c]); assert o > 0; area += o
            assert all(in_circle(p[a], p[b], p[c], q) <= 0 for q in p)       # circulo vazio
        s = sorted(p); h = []
        for it in (s, s[::-1]):                            # area do fecho convexo
            k = len(h)
            for q in it:
                while len(h) > k + 1 and orient(h[-2], h[-1], q) <= 0: h.pop()
                h.append(q)
            h.pop()
        hull = sum(h[i - 1][0] * h[i][1] - h[i][0] * h[i - 1][1] for i in range(len(h))); assert .99 * hull < area <= hull
