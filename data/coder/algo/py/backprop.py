"""Retropropagacao numa rede de uma camada oculta (tanh, saida linear, erro quadratico medio), sem bibliotecas."""
import random
from math import tanh


class Net:
    def __init__(self, nin, nhid, nout, seed=0):
        r = random.Random(seed)
        self.w1 = [[r.uniform(-1, 1) for _ in range(nin + 1)] for _ in range(nhid)]      # ultima coluna = vies
        self.w2 = [[r.uniform(-1, 1) for _ in range(nhid + 1)] for _ in range(nout)]

    def forward(self, x):
        h = [tanh(sum(w * v for w, v in zip(row, [*x, 1]))) for row in self.w1]
        return h, [sum(w * v for w, v in zip(row, [*h, 1])) for row in self.w2]

    def grad(self, xs, ts):
        """(perda media, gradiente de w1, gradiente de w2)"""
        g1, g2, loss, m = [[0.0] * len(r) for r in self.w1], [[0.0] * len(r) for r in self.w2], 0.0, len(xs)
        for x, t in zip(xs, ts):
            h, y = self.forward(x)
            dy = [2 * (a - b) / m for a, b in zip(y, t)]
            loss += sum((a - b) ** 2 for a, b in zip(y, t)) / m
            for k, d in enumerate(dy):
                for j, v in enumerate([*h, 1]):
                    g2[k][j] += d * v
            for j, hj in enumerate(h):
                d = sum(dk * self.w2[k][j] for k, dk in enumerate(dy)) * (1 - hj * hj)   # derivada de tanh
                for i, v in enumerate([*x, 1]):
                    g1[j][i] += d * v
        return loss, g1, g2

    def step(self, g1, g2, lr):
        for w, g in ((self.w1, g1), (self.w2, g2)):
            for rw, rg in zip(w, g):
                for i, d in enumerate(rg):
                    rw[i] -= lr * d


# --- tests ---
if __name__ == "__main__":
    xs, ts, n = [(0, 0), (0, 1), (1, 0), (1, 1)], [(0,), (1,), (1,), (0,)], Net(2, 8, 1, 3)
    _, g1, g2 = n.grad(xs, ts)
    for w, g in ((n.w1, g1), (n.w2, g2)):                  # diferenca finita central
        for rw, rg in zip(w, g):
            for i in range(len(rw)):
                o = rw[i]; rw[i] = o + 1e-5; a = n.grad(xs, ts)[0]; rw[i] = o - 1e-5; b = n.grad(xs, ts)[0]; rw[i] = o
                assert abs((a - b) / 2e-5 - rg[i]) < 1e-6
    for _ in range(4000):
        loss, g1, g2 = n.grad(xs, ts); n.step(g1, g2, .1)
    assert loss < 1e-2
