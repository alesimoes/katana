"""Fecho convexo por cadeia monotona (Andrew); exato com inteiros."""


def cross(o, a, b):
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])


def convex_hull(points):
    """vertices em sentido anti-horario, sem colineares"""
    p = sorted(set(points))
    if len(p) < 3:
        return p

    def half(it):
        h = []
        for q in it:
            while len(h) > 1 and cross(h[-2], h[-1], q) <= 0:
                h.pop()
            h.append(q)
        return h[:-1]                                      # o ultimo e o primeiro da outra metade
    return half(p) + half(reversed(p))


# --- tests ---
if __name__ == "__main__":
    import random
    assert convex_hull([(0, 0), (2, 0), (2, 2), (0, 2), (1, 1), (1, 0), (0, 0)]) == [(0, 0), (2, 0), (2, 2), (0, 2)]
    assert convex_hull([(i, i) for i in range(4)]) == [(0, 0), (3, 3)] and convex_hull([]) == []
    r = random.Random(1)
    for _ in range(200):
        p = [(r.randrange(40), r.randrange(40)) for _ in range(40)]; h = convex_hull(p); n = len(h)
        assert all(cross(h[i], h[(i + 1) % n], h[(i + 2) % n]) > 0 for i in range(n)) and set(h) <= set(p)
        assert all(cross(h[i], h[(i + 1) % n], q) >= 0 for i in range(n) for q in p)
