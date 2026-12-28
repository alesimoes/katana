"""HyperLogLog: conta itens distintos com 2**p bytes; erro padrao perto de 1.04/sqrt(2**p)."""
from hashlib import blake2b
from math import log


class HyperLogLog:
    def __init__(self, p=12):
        self.p, self.r = p, bytearray(1 << p)              # p de 7 a 16 (a constante de correcao vale a partir de 128 registradores)

    def add(self, item):
        h = int.from_bytes(blake2b(item, digest_size=8).digest(), "big")
        i, rest = h >> (64 - self.p), h & ((1 << (64 - self.p)) - 1)
        self.r[i] = max(self.r[i], 64 - self.p - rest.bit_length() + 1)

    def count(self):
        m = len(self.r)
        e = 0.7213 / (1 + 1.079 / m) * m * m / sum(2.0 ** -x for x in self.r)
        zero = self.r.count(0)
        return m * log(m / zero) if e <= 2.5 * m and zero else e      # poucos itens: contagem linear

    def merge(self, o):
        self.r = bytearray(map(max, self.r, o.r))


# --- tests ---
if __name__ == "__main__":
    a, b = HyperLogLog(), HyperLogLog()
    assert a.count() == 0
    for i in list(range(100)) * 2:
        a.add(b"%d" % i)
    assert abs(a.count() - 100) < 5
    for i in range(40000):
        a.add(b"%d" % i); b.add(b"%d" % (i + 20000))
    assert abs(a.count() / 40000 - 1) < .07
    a.merge(b); assert abs(a.count() / 60000 - 1) < .07
