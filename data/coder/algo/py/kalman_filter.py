"""Filtro de Kalman de velocidade constante: posicao e velocidade a partir de medidas ruidosas de posicao."""


class Kalman:
    def __init__(self):
        self.x = self.v = self.p01 = 0.0
        self.p00 = self.p11 = 1e6                          # incerteza inicial grande: a primeira medida manda

    def predict(self, dt, q):
        """q = variancia da aceleracao"""
        self.x += dt * self.v
        self.p00 += dt * (2 * self.p01 + dt * self.p11) + q * dt ** 4 / 4
        self.p01 += dt * self.p11 + q * dt ** 3 / 2
        self.p11 += q * dt ** 2

    def update(self, z, r):
        """r = variancia do ruido da medida; devolve a inovacao"""
        y, s = z - self.x, self.p00 + r
        k0, k1 = self.p00 / s, self.p01 / s
        self.x += k0 * y; self.v += k1 * y
        self.p11 -= k1 * self.p01; self.p01 *= 1 - k0; self.p00 *= 1 - k0
        return y


# --- tests ---
if __name__ == "__main__":
    import random
    r, k, raw, est = random.Random(1), Kalman(), 0, 0
    for i in range(2000):
        pos = 5 + .2 * i; z = pos + r.gauss(0, 1); k.predict(.1, 1e-4); k.update(z, 1)
        assert k.p00 > 0 and k.p00 * k.p11 >= k.p01 ** 2
        if i > 200: raw += (z - pos) ** 2; est += (k.x - pos) ** 2
    assert est < raw / 10 and abs(k.v - 2) < .2
