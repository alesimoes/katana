"""Alocador buddy (contabilidade de enderecos): blocos em potencias de 2, divididos ao alocar e fundidos ao liberar."""


class Buddy:
    def __init__(self, min_order=5, max_order=16):
        self.lo, self.hi = min_order, max_order
        self.free = {k: set() for k in range(min_order, max_order + 1)}
        self.free[max_order].add(0); self.used = {}        # used: endereco -> ordem

    def alloc(self, n):
        """endereco, ou None se nao couber"""
        k = max(self.lo, (max(n, 1) - 1).bit_length())
        j = next((j for j in range(k, self.hi + 1) if self.free[j]), None)
        if j is None:
            return None
        off = self.free[j].pop()
        while j > k:                                       # devolve a metade de cima
            j -= 1; self.free[j].add(off + (1 << j))
        self.used[off] = k
        return off

    def release(self, off):
        k = self.used.pop(off)                             # KeyError = endereco invalido ou ja liberado
        while k < self.hi and off ^ (1 << k) in self.free[k]:
            self.free[k].remove(off ^ (1 << k)); off &= ~(1 << k); k += 1
        self.free[k].add(off)


# --- tests ---
if __name__ == "__main__":
    import random
    b, r, live = Buddy(), random.Random(1), {}
    assert b.alloc(1 << 16) == 0 and b.alloc(1) is None; b.release(0); assert b.alloc((1 << 16) + 1) is None
    for i in range(8000):
        if live and r.random() < .5:
            b.release(live.pop(r.choice(list(live)))[0])
        else:
            n = r.randrange(1, 1500); o = b.alloc(n)
            if o is not None: live[i] = o, n
        if i % 50 == 0:
            s = sorted(live.values()); assert all(x + n <= y for (x, n), (y, _) in zip(s, s[1:]))      # sem sobreposicao
    for o, _ in live.values(): b.release(o)
    assert b.free[16] == {0} and not b.used
    try: b.release(0); raise SystemExit("devia falhar")
    except KeyError: pass
