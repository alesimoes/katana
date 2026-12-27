"""Arvore de Fenwick (BIT): soma de prefixo e atualizacao pontual em O(log n)."""


class Fenwick:
    def __init__(self, a):
        self.t = [0, *a]                                   # construcao em O(n)
        for i in range(1, len(self.t)):
            j = i + (i & -i)
            if j < len(self.t):
                self.t[j] += self.t[i]

    def add(self, i, v):
        i += 1
        while i < len(self.t):
            self.t[i] += v; i += i & -i

    def sum(self, i):
        """soma de a[0:i]"""
        s = 0
        while i:
            s += self.t[i]; i &= i - 1
        return s

    def find(self, x):
        """menor i com sum(i + 1) > x, ou n; exige valores >= 0"""
        p, n = 0, len(self.t) - 1
        b = 1 << n.bit_length()
        while b:
            if p + b <= n and self.t[p + b] <= x:
                p += b; x -= self.t[p]
            b >>= 1
        return p


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)
    for n in (0, 1, 2, 100):
        a = [r.randrange(11) for _ in range(n)]; f = Fenwick(a)
        for _ in range(500):
            if n:
                i = r.randrange(n); a[i] += 5; f.add(i, 5)
            j = r.randrange(n + 1); s = sum(a[:j]); assert f.sum(j) == s
            assert f.find(s) == next((i for i in range(n) if sum(a[:i + 1]) > s), n)
