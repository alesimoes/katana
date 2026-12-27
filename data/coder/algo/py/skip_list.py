"""Skip list: mapa ordenado com niveis sorteados (probabilidade 1/4)."""
import random


class SkipList:
    MAX = 16

    def __init__(self, seed=None):
        self.head = [None, None, [None] * self.MAX]        # no = [chave, valor, proximos]
        self.rng, self.len = random.Random(seed), 0

    def _seek(self, k):
        x, prev = self.head, [None] * self.MAX
        for i in range(self.MAX - 1, -1, -1):
            while x[2][i] is not None and x[2][i][0] < k:
                x = x[2][i] if len(x[2]) > i else x
            prev[i] = x
        y = x[2][0]
        return prev, y if y is not None and y[0] == k else None

    def get(self, k, default=None):
        y = self._seek(k)[1]
        return y[1] if y else default

    def put(self, k, v):
        prev, y = self._seek(k)
        if y:
            y[1] = v; return
        lv = 1
        while lv < self.MAX and self.rng.random() < .25:
            lv += 1
        y = [k, v, [prev[i][2][i] for i in range(lv)]]
        for i in range(lv):
            prev[i][2][i] = y
        self.len += 1

    def delete(self, k):
        prev, y = self._seek(k)
        if not y:
            return False
        for i, nx in enumerate(y[2]):
            prev[i][2][i] = nx
        self.len -= 1
        return True

    def items(self, lo=None):
        """pares em ordem a partir de lo"""
        x = self.head[2][0] if lo is None else self._seek(lo)[0][0][2][0]
        while x is not None:
            yield x[0], x[1]
            x = x[2][0]


# --- tests ---
if __name__ == "__main__":
    r, s, ref = random.Random(1), SkipList(2), {}
    for i in range(20000):
        k = r.randrange(1000)
        if r.random() < .5:
            s.put(k, i); ref[k] = i
        else:
            assert s.delete(k) == (ref.pop(k, None) is not None)
    assert list(s.items()) == sorted(ref.items()) and s.len == len(ref)
    assert all(s.get(k) == ref.get(k) for k in range(1000)) and list(s.items(500)) == sorted((k, v) for k, v in ref.items() if k >= 500)
