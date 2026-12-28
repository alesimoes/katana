"""FFT de base 2, iterativa, e convolucao linear por FFT."""
from cmath import exp, pi


def fft(a, inverse=False):
    """len(a) = potencia de 2; a inversa ja divide por n"""
    n = len(a)
    if not n or n & (n - 1):
        raise ValueError("o tamanho precisa ser potencia de 2")
    bits = n.bit_length() - 1
    a = [a[int(format(i, f"0{bits}b")[::-1], 2)] if bits else a[i] for i in range(n)]
    size = 2
    while size <= n:
        half = size // 2; w = [exp((2j if inverse else -2j) * pi * k / size) for k in range(half)]
        for i in range(0, n, size):
            for k in range(half):
                u, v = a[i + k], a[i + k + half] * w[k]
                a[i + k], a[i + k + half] = u + v, u - v
        size *= 2
    return [x / n for x in a] if inverse else a


def convolve(a, b):
    n = 1
    while n < len(a) + len(b) - 1:                         # completa com zeros: sem volta circular
        n *= 2
    fa, fb = fft([*a, *[0] * (n - len(a))]), fft([*b, *[0] * (n - len(b))])
    return [x.real for x in fft([x * y for x, y in zip(fa, fb)], True)[:len(a) + len(b) - 1]]


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)
    for n in (1, 2, 8, 64):
        a = [complex(r.random(), r.random()) for _ in range(n)]; b = fft(a)
        assert all(abs(b[k] - sum(a[i] * exp(-2j * pi * k * i / n) for i in range(n))) < 1e-9 for k in range(n))
        assert all(abs(x - y) < 1e-12 for x, y in zip(a, fft(b, True)))
    x, y = [r.randrange(9) for _ in range(50)], [r.randrange(9) for _ in range(13)]; o = convolve(x, y)
    assert all(abs(o[k] - sum(x[i] * y[k - i] for i in range(50) if 0 <= k - i < 13)) < 1e-9 for k in range(62))
