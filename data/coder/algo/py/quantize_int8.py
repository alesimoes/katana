"""Quantizacao simetrica em int8 por bloco, uma escala por bloco."""
BLOCK = 32


def quantize(x):
    """[(escala, [inteiros de -127 a 127])]"""
    out = []
    for i in range(0, len(x), BLOCK):
        b = x[i:i + BLOCK]; s = max(map(abs, b)) / 127
        out.append((s, [round(v / s) if s else 0 for v in b]))
    return out


def restore(q):
    return [s * v for s, b in q for v in b]


def dot(a, b):
    """soma em inteiros dentro do bloco; so a escala e real"""
    return sum(sa * sb * sum(x * y for x, y in zip(qa, qb)) for (sa, qa), (sb, qb) in zip(a, b))


# --- tests ---
if __name__ == "__main__":
    import random
    from math import hypot
    r = random.Random(1); x, y = [0.0] * 32 + [r.gauss(0, 1) for _ in range(1000)], [r.gauss(0, 2) for _ in range(1032)]
    a, b = quantize(x), quantize(y)
    assert all(abs(u - v) <= a[i // 32][0] * .50001 for i, (u, v) in enumerate(zip(x, restore(a)))) and a[0] == (0, [0] * 32)
    assert all(-127 <= v <= 127 for _, q in a + b for v in q)
    assert abs(dot(a, b) - sum(u * v for u, v in zip(x, y))) < .005 * hypot(*x) * hypot(*y)
