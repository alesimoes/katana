"""Arvore de segmentos com propagacao preguicosa: soma v em [l, r) e consulta (soma, minimo) de [l, r)."""
INF = float("inf")


class SegTree:
    def __init__(self, a):
        self.n = max(1, len(a))
        self.sum, self.min, self.add = [0] * (4 * self.n), [0] * (4 * self.n), [0] * (4 * self.n)
        if a:
            self._build(a, 1, 0, self.n)

    def _pull(self, x):
        self.sum[x] = self.sum[2 * x] + self.sum[2 * x + 1]
        self.min[x] = min(self.min[2 * x], self.min[2 * x + 1])

    def _build(self, a, x, lo, hi):
        if hi - lo == 1:
            self.sum[x] = self.min[x] = a[lo]; return
        m = (lo + hi) // 2
        self._build(a, 2 * x, lo, m); self._build(a, 2 * x + 1, m, hi); self._pull(x)

    def _apply(self, x, size, v):
        self.sum[x] += v * size; self.min[x] += v; self.add[x] += v

    def _push(self, x, lo, m, hi):
        if self.add[x]:
            self._apply(2 * x, m - lo, self.add[x]); self._apply(2 * x + 1, hi - m, self.add[x]); self.add[x] = 0

    def update(self, l, r, v, x=1, lo=0, hi=None):
        hi = self.n if hi is None else hi
        if r <= lo or hi <= l or l >= r:
            return
        if l <= lo and hi <= r:
            self._apply(x, hi - lo, v); return
        m = (lo + hi) // 2
        self._push(x, lo, m, hi)
        self.update(l, r, v, 2 * x, lo, m); self.update(l, r, v, 2 * x + 1, m, hi); self._pull(x)

    def query(self, l, r, x=1, lo=0, hi=None):
        hi = self.n if hi is None else hi
        if r <= lo or hi <= l or l >= r:
            return 0, INF
        if l <= lo and hi <= r:
            return self.sum[x], self.min[x]
        m = (lo + hi) // 2
        self._push(x, lo, m, hi)
        a, b = self.query(l, r, 2 * x, lo, m), self.query(l, r, 2 * x + 1, m, hi)
        return a[0] + b[0], min(a[1], b[1])


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)
    for n in (1, 2, 77):
        a = [r.randrange(-20, 30) for _ in range(n)]; t = SegTree(a)
        for _ in range(1500):
            l, h = sorted((r.randrange(n + 1), r.randrange(n + 1)))
            if r.random() < .5:
                v = r.randrange(-60, 60); t.update(l, h, v)
                for i in range(l, h):
                    a[i] += v
            else:
                assert t.query(l, h) == (sum(a[l:h]), min(a[l:h], default=INF))
