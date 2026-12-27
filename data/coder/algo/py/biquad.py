"""Filtro IIR de segunda ordem (biquad), forma direta II transposta."""
from math import cos, pi, sin


class Biquad:
    def __init__(self, kind, f, q=0.7071067811865475):
        """kind = 'low' ou 'high'; f = frequencia / taxa de amostragem; q padrao = Butterworth"""
        w, c = 2 * pi * f, cos(2 * pi * f)
        al = sin(w) / (2 * q); a0 = 1 + al
        s = (1 - c) if kind == "low" else -(1 + c)
        self.b0 = self.b2 = abs(s) / 2 / a0; self.b1 = s / a0
        self.a1, self.a2, self.z1, self.z2 = -2 * c / a0, (1 - al) / a0, 0.0, 0.0

    def step(self, x):
        y = self.b0 * x + self.z1
        self.z1 = self.b1 * x - self.a1 * y + self.z2; self.z2 = self.b2 * x - self.a2 * y
        return y


# --- tests ---
if __name__ == "__main__":
    def gain(kind, f):
        b = Biquad(kind, .05); return max(abs(y) for i in range(6000) if (y := b.step(sin(2 * pi * f * i))) and i > 3000)
    q = .5 ** .5
    assert abs(gain("low", .001) - 1) < 1e-3 and abs(gain("low", .05) - q) < 2e-3 and gain("low", .4) < .01      # -3 dB no corte
    assert gain("high", .001) < 1e-3 and abs(gain("high", .05) - q) < 2e-3 and abs(gain("high", .37) - 1) < 1e-2
