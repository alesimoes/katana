"""Filtro FIR passa-baixa por sinc com janela de Hamming; atraso de (n-1)/2 amostras."""
from math import cos, pi, sin


def lowpass(n, cut):
    """n impar; cut = corte / taxa de amostragem (0 a 0.5); transicao de cerca de 3.3/n"""
    mid = (n - 1) // 2
    h = [(2 * cut if i == mid else sin(2 * pi * cut * (i - mid)) / (pi * (i - mid))) * (.54 - .46 * cos(2 * pi * i / (n - 1))) for i in range(n)]
    s = sum(h)
    return [v / s for v in h]                              # ganho 1 em frequencia zero


def highpass(n, cut):
    h = [-v for v in lowpass(n, cut)]; h[(n - 1) // 2] += 1
    return h


def apply(h, x):
    return [sum(h[k] * x[i - k] for k in range(min(len(h), i + 1))) for i in range(len(x))]


# --- tests ---
if __name__ == "__main__":
    from cmath import exp
    gain = lambda h, f: abs(sum(v * exp(-2j * pi * f * i) for i, v in enumerate(h)))
    h, w = lowpass(101, .1), 2 * pi * .02
    assert all(abs(gain(h, f / 100) - 1) < .01 for f in range(8)) and all(gain(h, f / 100) < .005 for f in range(12, 51)) and abs(gain(h, .1) - .5) < .01
    y = apply(h, [sin(w * i) + sin(2 * pi * .3 * i) for i in range(400)]); assert all(abs(y[i] - sin(w * (i - 50))) < .01 for i in range(150, 400))
    g = highpass(101, .1); assert gain(g, 0) < .001 and abs(gain(g, .3) - 1) < .01
