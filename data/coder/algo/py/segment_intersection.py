"""Cruzamento de segmentos e ponto em poligono; exatos com inteiros ou Fraction."""


def side(o, a, b):
    c = (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    return (c > 0) - (c < 0)


def in_box(a, b, p):
    return min(a[0], b[0]) <= p[0] <= max(a[0], b[0]) and min(a[1], b[1]) <= p[1] <= max(a[1], b[1])


def intersect(a, b, c, d):
    """inclui toque na ponta e sobreposicao colinear"""
    p, q, r, s = side(a, b, c), side(a, b, d), side(c, d, a), side(c, d, b)
    if p != q and r != s:
        return True
    return any(not o and in_box(u, v, w) for o, u, v, w in ((p, a, b, c), (q, a, b, d), (r, c, d, a), (s, c, d, b)))


def point_in_polygon(v, p):
    """1 = dentro, 0 = na borda, -1 = fora"""
    inside = False
    for a, b in zip(v[-1:] + v[:-1], v):
        s = side(a, b, p)
        if not s and in_box(a, b, p):
            return 0
        if (a[1] > p[1]) != (b[1] > p[1]) and (s > 0) == (b[1] > a[1]):
            inside = not inside
    return 1 if inside else -1


# --- tests ---
if __name__ == "__main__":
    import random
    from fractions import Fraction as F
    assert intersect((0, 0), (2, 2), (1, 1), (3, 3)) and not intersect((0, 0), (1, 1), (2, 2), (3, 3)) and not intersect((0, 0), (0, 0), (1, 0), (2, 0))
    r = random.Random(1)
    for _ in range(5000):
        a, b, c, d = ((r.randrange(9), r.randrange(9)) for _ in range(4)); rx, ry, sx, sy = b[0] - a[0], b[1] - a[1], d[0] - c[0], d[1] - c[1]
        den = rx * sy - ry * sx
        if den:
            t, u = F((c[0] - a[0]) * sy - (c[1] - a[1]) * sx, den), F((c[0] - a[0]) * ry - (c[1] - a[1]) * rx, den)
            assert intersect(a, b, c, d) == (0 <= t <= 1 and 0 <= u <= 1)
    ell = [(0, 0), (4, 0), (4, 2), (2, 2), (2, 4), (0, 4)]
    for poly in (ell, ell[::-1]):
        for x in range(-1, 6):
            for y in range(-1, 6):
                inn, cl = x > 0 and y > 0 and (x < 4 and y < 2 or x < 2 and y < 4), x >= 0 and y >= 0 and (x <= 4 and y <= 2 or x <= 2 and y <= 4)
                assert point_in_polygon(poly, (x, y)) == (1 if inn else 0 if cl else -1)
