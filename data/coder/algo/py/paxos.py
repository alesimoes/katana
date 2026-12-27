"""Paxos de decreto unico: um grupo escolhe UM valor, com maioria de aceitadores. Quem chama leva as mensagens.
Um aceitador real grava o estado em disco antes de responder."""


class Acceptor:
    def __init__(self):
        self.promised, self.accepted, self.value = 0, 0, None

    def prepare(self, n):
        """fase 1b: (numero aceito, valor) se prometeu; None se recusou"""
        if n <= self.promised:
            return None
        self.promised = n
        return self.accepted, self.value

    def accept(self, n, v):
        """fase 2b"""
        if n < self.promised:
            return False
        self.promised = self.accepted = n; self.value = v
        return True


class Proposer:
    def __init__(self, n, value, nodes):
        """n unico e crescente: rodada * nos + id, com rodada >= 1"""
        self.n, self.value, self.majority = n, value, nodes // 2 + 1
        self.promises, self.accepts, self.best = set(), set(), 0

    def on_promise(self, src, acc_n, acc_v):
        """True uma vez, quando a maioria se forma: mande accept(n, value) a todos"""
        if src in self.promises or len(self.promises) >= self.majority:
            return False
        self.promises.add(src)
        if acc_n > self.best:                              # obrigatorio adotar o valor ja aceito de maior numero
            self.best, self.value = acc_n, acc_v
        return len(self.promises) == self.majority

    def on_accepted(self, src):
        """True uma vez, quando o valor foi escolhido"""
        new = src not in self.accepts
        self.accepts.add(src)
        return new and len(self.accepts) == self.majority


# --- tests ---
if __name__ == "__main__":
    import random
    r, decided = random.Random(1), 0
    for _ in range(600):
        acc, prop, box, chosen, rnd = [Acceptor() for _ in range(5)], {}, [], None, 0
        for _ in range(250):
            if r.random() < .05 or not box:
                rnd += 1; i = r.randrange(3); p = prop[i] = Proposer(rnd * 3 + i, f"v{i}", 5)
                box += [("prep", i, a, p.n, None) for a in range(5)]; continue
            j = r.randrange(len(box)); m = box[j]
            if r.random() < .9: box.pop(j)                 # as vezes repete
            if r.random() < .1: continue                   # as vezes perde
            kind, i, a, n, x = m; p = prop[i]
            if kind == "prep":
                got = acc[a].prepare(n)
                if got: box.append(("prom", i, a, n, got))
            elif kind == "acc":
                if acc[a].accept(n, x): box.append(("ok", i, a, n, None))
            elif n == p.n and kind == "prom":
                if p.on_promise(a, *x): box += [("acc", i, b, n, p.value) for b in range(5)]
            elif n == p.n and p.on_accepted(a):
                decided += chosen is None; chosen = chosen or p.value; assert chosen == p.value
    assert decided > 50
