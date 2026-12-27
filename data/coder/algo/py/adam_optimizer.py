"""AdamW sobre listas de numeros, com corte da norma do gradiente."""
from math import hypot, sqrt


class AdamW:
    def __init__(self, n, lr=1e-3, b1=0.9, b2=0.999, eps=1e-8, decay=0.0):
        self.lr, self.b1, self.b2, self.eps, self.decay, self.t = lr, b1, b2, eps, decay, 0
        self.m, self.v = [0.0] * n, [0.0] * n

    def step(self, w, g):
        """atualiza w no lugar"""
        self.t += 1
        c1, c2 = 1 - self.b1 ** self.t, 1 - self.b2 ** self.t      # corrige o inicio em zero
        for i, d in enumerate(g):
            self.m[i] = self.b1 * self.m[i] + (1 - self.b1) * d
            self.v[i] = self.b2 * self.v[i] + (1 - self.b2) * d * d
            w[i] -= self.lr * (self.m[i] / c1 / (sqrt(self.v[i] / c2) + self.eps) + self.decay * w[i])


def clip_norm(g, limit):
    """(gradiente com norma ate limit, norma original)"""
    n = hypot(*g)
    return ([d * limit / n for d in g] if n > limit else g), n


# --- tests ---
if __name__ == "__main__":
    w = [1.0, 1.0]; AdamW(2, .1, eps=1e-12).step(w, [1000, -.001]); assert abs(w[0] - .9) < 1e-9 and abs(w[1] - 1.1) < 1e-6
    x, o = [-1.2, 1.0], AdamW(2, .01)
    for _ in range(20000): d = x[1] - x[0] ** 2; o.step(x, [-400 * x[0] * d - 2 * (1 - x[0]), 200 * d])      # Rosenbrock
    assert abs(x[0] - 1) < 1e-2 and abs(x[1] - 1) < 2e-2
    z, o = [4.0], AdamW(1, .1, decay=.5); [o.step(z, [0.0]) for _ in range(10)]; assert abs(z[0] - 4 * .95 ** 10) < 1e-12
    g, n = clip_norm([3, 4], 1); assert n == 5 and abs(hypot(*g) - 1) < 1e-15 and clip_norm([3, 4], 9)[0] == [3, 4]
