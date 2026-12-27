"""Hierarquia de caixas (BVH) para raio contra triangulos: mediana no eixo mais longo, cruzamento de Moller e Trumbore."""
from math import inf


def sub(a, b): return a[0] - b[0], a[1] - b[1], a[2] - b[2]
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]


def ray_triangle(o, d, tri):
    """distancia ao longo de d, ou inf"""
    e1, e2 = sub(tri[1], tri[0]), sub(tri[2], tri[0])
    p = cross(d, e2); det = dot(e1, p)
    if abs(det) < 1e-12:
        return inf                                         # paralelo
    s = sub(o, tri[0]); u = dot(s, p) / det
    if not 0 <= u <= 1:
        return inf
    q = cross(s, e1); v = dot(d, q) / det
    t = dot(e2, q) / det
    return t if v >= 0 and u + v <= 1 and t > 1e-9 else inf


class Bvh:
    def __init__(self, tris):
        self.tris = tris; self.root = self._build(list(range(len(tris))))

    def _build(self, ids):
        pts = [p for i in ids for p in self.tris[i]]
        lo, hi = tuple(map(min, zip(*pts))), tuple(map(max, zip(*pts)))
        if len(ids) <= 4:
            return lo, hi, ids, None
        k = max(range(3), key=lambda k: hi[k] - lo[k])
        ids.sort(key=lambda i: sum(p[k] for p in self.tris[i])); m = len(ids) // 2
        return lo, hi, None, (self._build(ids[:m]), self._build(ids[m:]))

    @staticmethod
    def _box(n, o, d, best):
        t0, t1 = 0.0, best
        for k in range(3):
            if d[k] == 0:
                if not n[0][k] <= o[k] <= n[1][k]:
                    return inf
                continue
            a, b = sorted(((n[0][k] - o[k]) / d[k], (n[1][k] - o[k]) / d[k]))
            t0, t1 = max(t0, a), min(t1, b)
        return t0 if t0 <= t1 * (1 + 1e-12) else inf

    def hit(self, o, d):
        """(distancia, indice) do triangulo mais proximo, ou (inf, None)"""
        best, st = (inf, None), [self.root]
        while st:
            n = st.pop()
            if self._box(n, o, d, best[0]) == inf:
                continue
            if n[3]:
                st += sorted(n[3], key=lambda c: -self._box(c, o, d, best[0]))      # o mais perto sai primeiro
            else:
                best = min([best, *((ray_triangle(o, d, self.tris[i]), i) for i in n[2])], key=lambda x: x[0])
        return best


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1); v = lambda s: tuple(r.uniform(-s, s) for _ in range(3)); tris, hits = [], 0
    for _ in range(300):
        c = v(10); tris.append(tuple(tuple(a + b for a, b in zip(c, v(2))) for _ in range(3)))
    b = Bvh(tris)
    for k in range(300):
        o, d = v(15), v(1) if k % 10 else (1.0, 0.0, 0.0); t = min(ray_triangle(o, d, x) for x in tris); h = b.hit(o, d)
        assert h[0] == t and (h[1] is None) == (t == inf); hits += t < inf
    assert hits > 40 and ray_triangle((.2, .2, 0), (0, 0, 1), ((0, 0, 5), (1, 0, 5), (0, 1, 5))) == 5
