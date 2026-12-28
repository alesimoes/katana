"""Protocolo MESI de coerencia, uma linha de memoria e varios nucleos."""


class Line:
    def __init__(self, ncpu, mem=0):
        self.st, self.data, self.mem = ["I"] * ncpu, [None] * ncpu, mem
        self.bus_reads = self.invalidations = self.writebacks = 0

    def _others(self, c, to):
        """avisa as outras copias; o dono modificado grava na memoria. Devolve se havia copia"""
        found = False
        for i, s in enumerate(self.st):
            if i != c and s != "I":
                if s == "M":
                    self.mem = self.data[i]; self.writebacks += 1
                self.st[i] = to; found = True; self.invalidations += to == "I"
        return found

    def read(self, c):
        if self.st[c] == "I":
            self.bus_reads += 1
            self.st[c] = "S" if self._others(c, "S") else "E"
            self.data[c] = self.mem
        return self.data[c]

    def write(self, c, v):
        if self.st[c] in "IS":                             # precisa da posse
            self.bus_reads += self.st[c] == "I"; self._others(c, "I")
        self.st[c], self.data[c] = "M", v                  # de E para M nao ha trafego


# --- tests ---
if __name__ == "__main__":
    import random
    l = Line(4, 7); assert l.read(0) == 7 and l.st[0] == "E"; l.write(0, 8); assert l.st[0] == "M" and not l.invalidations
    assert l.read(1) == 8 and l.st[:2] == ["S", "S"] and l.mem == 8
    f = Line(2); [f.write(i & 1, i) for i in range(1000)]; assert f.invalidations == 999      # falso compartilhamento
    r, l, last = random.Random(1), Line(8), 0
    for i in range(20000):
        c = r.randrange(8)
        if r.random() < .6: assert l.read(c) == last
        else: l.write(c, i); last = i
        live = [s for s in l.st if s != "I"]; assert live.count("S") == len(live) or len(live) == 1
        assert all(d == last for s, d in zip(l.st, l.data) if s != "I")
