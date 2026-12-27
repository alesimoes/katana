"""Arvore B em memoria: insercao com divisao preventiva, busca e intervalo. Sem remocao."""
from bisect import bisect_left


class Node:
    __slots__ = ("keys", "vals", "kids")

    def __init__(self):
        self.keys, self.vals, self.kids = [], [], []      # kids vazio = folha


class BTree:
    def __init__(self, t=16):
        self.t, self.root, self.len = t, Node(), 0         # cada no guarda de t-1 a 2t-1 chaves

    def get(self, key, default=None):
        x = self.root
        while True:
            i = bisect_left(x.keys, key)
            if i < len(x.keys) and x.keys[i] == key:
                return x.vals[i]
            if not x.kids:
                return default
            x = x.kids[i]

    def _split(self, p, i):
        t, y, z = self.t, p.kids[i], Node()
        p.keys.insert(i, y.keys[t - 1]); p.vals.insert(i, y.vals[t - 1]); p.kids.insert(i + 1, z)
        z.keys, y.keys = y.keys[t:], y.keys[:t - 1]
        z.vals, y.vals = y.vals[t:], y.vals[:t - 1]
        z.kids, y.kids = y.kids[t:], y.kids[:t]

    def put(self, key, val):
        full = 2 * self.t - 1
        if len(self.root.keys) == full:
            r = Node(); r.kids = [self.root]; self.root = r; self._split(r, 0)
        x = self.root
        while True:
            i = bisect_left(x.keys, key)
            if i < len(x.keys) and x.keys[i] == key:
                x.vals[i] = val; return
            if not x.kids:
                x.keys.insert(i, key); x.vals.insert(i, val); self.len += 1; return
            if len(x.kids[i].keys) == full:
                self._split(x, i)
                continue                                   # a chave do meio subiu: procura de novo em x
            x = x.kids[i]

    def range(self, lo, hi, x=None):
        """pares com lo <= chave <= hi, em ordem"""
        x = x or self.root
        i = bisect_left(x.keys, lo)
        while True:
            if x.kids:
                yield from self.range(lo, hi, x.kids[i])
            if i >= len(x.keys) or x.keys[i] > hi:
                return
            yield x.keys[i], x.vals[i]
            i += 1


# --- tests ---
if __name__ == "__main__":
    for t in (2, 3, 16):
        b, n = BTree(t), 3001
        for i in range(n):
            b.put(i * 7919 % n, 0)
        for i in range(n):
            b.put(i, i * 3)
        assert b.len == n and all(b.get(i) == i * 3 for i in range(n)) and b.get(n) is None and b.get(-1, 5) == 5
        assert list(b.range(100, 900)) == [(i, i * 3) for i in range(100, 901)] and list(b.range(5, 4)) == []
