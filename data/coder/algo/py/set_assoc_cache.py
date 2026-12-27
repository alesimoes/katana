"""Simulador de cache associativa por conjuntos com LRU e gravacao adiada (write-back)."""
from collections import OrderedDict


class CacheSim:
    def __init__(self, size=32768, ways=8, line=64):
        self.line, self.ways = line, ways
        self.sets = [OrderedDict() for _ in range(size // (ways * line))]      # etiqueta -> suja; ordem = uso
        self.hits = self.misses = self.writebacks = 0

    def access(self, addr, write=False):
        """True = acerto"""
        tag, i = divmod(addr // self.line, len(self.sets))
        s = self.sets[i]; hit = tag in s
        if hit:
            self.hits += 1; s.move_to_end(tag)
        else:
            self.misses += 1
            if len(s) == self.ways:
                self.writebacks += s.popitem(last=False)[1]
        s[tag] = s.get(tag, False) or write
        return hit


# --- tests ---
if __name__ == "__main__":
    c = CacheSim()
    for a in range(0, 32768, 4): c.access(a)
    assert (c.misses, c.hits) == (512, 8192 - 512) and all(c.access(a, True) for a in range(0, 32768, 64))
    assert not any(c.access(a) for a in range(32768, 65536, 64)) and c.writebacks == 512
    for n, hits in ((9, 0), (8, 72)):                      # 9 linhas no mesmo conjunto de 8 vias: LRU erra sempre
        c = CacheSim(); [c.access(i * 4096) for _ in range(10) for i in range(n)]; assert c.hits == hits
    row, col = CacheSim(), CacheSim()
    for i in range(128):
        for j in range(128): row.access((i * 1024 + j) * 8); col.access((j * 1024 + i) * 8)
    assert row.misses == 128 * 16 and col.misses == 128 * 128
