"""CRDT conjunto com remocao observada (OR-Set otimizado, sem marcas de apagado): replicas convergem ao trocar estado em qualquer
ordem. Numa inclusao concorrente com uma remocao, a inclusao vence."""


class OrSet:
    def __init__(self, me):
        self.me, self.dots, self.seen = me, {}, {}         # dots: item -> {replica: contador}; seen: replica -> maior contador visto

    def __contains__(self, x):
        return x in self.dots

    def add(self, x):
        self.seen[self.me] = n = self.seen.get(self.me, 0) + 1
        self.dots[x] = {self.me: n}

    def remove(self, x):
        self.dots.pop(x, None)                             # apaga so o que esta replica ja viu

    def merge(self, o):
        out = {}
        for x in self.dots.keys() | o.dots.keys():
            a, b, d = self.dots.get(x, {}), o.dots.get(x, {}), {}
            for r in a.keys() | b.keys():
                p, q = a.get(r, 0), b.get(r, 0)
                if p != q:                                 # visto pelo outro lado e ausente la: foi removido
                    if p <= o.seen.get(r, 0): p = 0
                    if q <= self.seen.get(r, 0): q = 0
                if max(p, q): d[r] = max(p, q)
            if d: out[x] = d
        self.dots = out
        for r, n in o.seen.items():
            self.seen[r] = max(n, self.seen.get(r, 0))


# --- tests ---
if __name__ == "__main__":
    import copy, random
    a, b = OrSet("a"), OrSet("b"); a.add(5); b.merge(a); assert 5 in b; b.remove(5); a.merge(b); assert 5 not in a
    a.add(7); b.merge(a); a.remove(7); b.add(7); c = copy.deepcopy(a); a.merge(b); b.merge(c); assert 7 in a and a.dots == b.dots
    r = random.Random(1)
    for _ in range(100):
        s, tags, dead = [OrSet(i) for i in range(4)], [{} for _ in range(4)], [set() for _ in range(4)]      # modelo: marcas unicas e mortas
        for i in range(150 + 32):
            k, o, x, op = r.randrange(4), r.randrange(4), r.randrange(5), r.randrange(3)
            if i >= 150: k, o, op = (i - 150) % 4, (i - 150) // 4 % 4, 2
            if op == 0: s[k].add(x); tags[k][i] = x
            elif op == 1: s[k].remove(x); dead[k] |= {t for t, y in tags[k].items() if y == x}
            else: s[k].merge(s[o]); tags[k].update(tags[o]); dead[k] |= dead[o]
            assert set(s[k].dots) == {y for t, y in tags[k].items() if t not in dead[k]}
        assert all(x.dots == s[0].dots for x in s)
