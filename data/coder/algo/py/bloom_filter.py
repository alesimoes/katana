"""Filtro de Bloom: 'talvez esteja' ou 'com certeza nao esta'. Aceita bytes."""
from hashlib import blake2b
from math import ceil, log


class Bloom:
    def __init__(self, n, fp=0.01):
        """n itens esperados, fp = taxa de falso positivo desejada"""
        self.m = max(8, ceil(-max(1, n) * log(fp) / log(2) ** 2))
        self.k = max(1, round(self.m / max(1, n) * log(2)))
        self.bits = bytearray((self.m + 7) // 8)

    def _pos(self, item):
        d = blake2b(item, digest_size=16).digest()
        h, g = int.from_bytes(d[:8], "little"), int.from_bytes(d[8:], "little") | 1
        return ((h + i * g) % self.m for i in range(self.k))

    def add(self, item):
        for p in self._pos(item):
            self.bits[p >> 3] |= 1 << (p & 7)

    def __contains__(self, item):
        return all(self.bits[p >> 3] >> (p & 7) & 1 for p in self._pos(item))


# --- tests ---
if __name__ == "__main__":
    b = Bloom(3000, 0.01)
    for i in range(3000):
        b.add(b"%d" % i)
    assert all(b"%d" % i in b for i in range(3000))
    assert sum(b"%d" % i in b for i in range(3000, 33000)) < 450        # perto de 300
