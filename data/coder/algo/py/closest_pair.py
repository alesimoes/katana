"""Par de pontos mais proximo no plano por divisao e conquista."""
from math import inf, sqrt


def closest_pair(points):
    """(distancia, a, b); (inf, None, None) com menos de 2 pontos"""
    best = [inf, None, None]

    def rec(p):                                            # recebe em ordem de x, devolve em ordem de y
        if len(p) < 2:
            return p
        m = len(p) // 2; mid = p[m][0]
        p = sorted(rec(p[:m]) + rec(p[m:]), key=lambda q: q[1])
        strip = []
        for a in p:
            if (a[0] - mid) ** 2 < best[0]:
                for b in reversed(strip):
                    if (a[1] - b[1]) ** 2 >= best[0]:
                        break
                    d = (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2
                    if d < best[0]:
                        best[:] = d, b, a
                strip.append(a)
        return p
    rec(sorted(points))
    return sqrt(best[0]), best[1], best[2]


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1); assert closest_pair([(1, 1)]) == (inf, None, None)
    for t in range(150):
        p = [(r.randrange(5000) if t % 5 else 7, r.randrange(5000)) for _ in range(2 + t % 70)]
        d2 = min((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 for i, a in enumerate(p) for b in p[:i])
        d, a, b = closest_pair(p); assert d == sqrt(d2) and (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 == d2
