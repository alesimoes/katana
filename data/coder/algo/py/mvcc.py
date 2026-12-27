"""Controle de concorrencia por versoes (MVCC) com isolamento de snapshot: o primeiro a confirmar vence. Nao impede write skew:
para serializavel, valide tambem as leituras. Uso por uma thread, ou com uma trava em begin e commit."""

DEAD = object()


class Conflict(Exception):
    pass


class Store:
    def __init__(self):
        self.versions, self.clock = {}, 0                  # chave -> [(instante, valor)] em ordem crescente

    def begin(self):
        return Txn(self)

    def vacuum(self, oldest):
        """descarta o que ninguem mais ve; oldest = menor start das transacoes abertas"""
        for k, v in list(self.versions.items()):
            i = max((i for i, (ts, _) in enumerate(v) if ts <= oldest), default=0)
            del v[:i]
            if v[0][1] is DEAD and v[0][0] <= oldest:
                del v[0]
            if not v:
                del self.versions[k]


class Txn:
    def __init__(self, store):
        self.s, self.start, self.writes = store, store.clock, {}

    def get(self, k, default=None):
        v = self.writes.get(k)
        if k not in self.writes:
            v = next((x for ts, x in reversed(self.s.versions.get(k, ())) if ts <= self.start), DEAD)
        return default if v is DEAD else v

    def put(self, k, v):
        self.writes[k] = v

    def delete(self, k):
        self.writes[k] = DEAD

    def commit(self):
        """Conflict: nada foi gravado; repita a transacao inteira"""
        for k in self.writes:
            v = self.s.versions.get(k)
            if v and v[-1][0] > self.start:
                raise Conflict(k)
        if self.writes:
            for k, x in self.writes.items():
                self.s.versions.setdefault(k, []).append((self.s.clock + 1, x))
            self.s.clock += 1                              # so agora fica visivel


# --- tests ---
if __name__ == "__main__":
    import random
    s = Store(); a = s.begin(); a.put("x", 10); b = s.begin(); a.commit(); assert b.get("x") is None      # snapshot
    a, b, c = s.begin(), s.begin(), s.begin(); a.put("x", 11); b.put("x", 12); b.put("y", 1); a.commit()
    try: b.commit(); raise SystemExit("devia falhar")
    except Conflict: pass
    s.vacuum(c.start); assert c.get("x") == 10 and s.begin().get("x") == 11 and s.begin().get("y") is None
    a = s.begin(); a.delete("x"); a.commit(); assert s.begin().get("x") is None and c.get("x") == 10; s.vacuum(s.clock); assert not s.versions
    a = s.begin(); [a.put(k, 100) for k in range(8)]; a.commit()
    r, t, ok, no = random.Random(1), [s.begin() for _ in range(4)], 0, 0
    for i in range(6000):
        k = r.randrange(4); x = t[k]
        if r.random() < .6:
            p, q = r.sample(range(8), 2); u, v = x.get(p), x.get(q); x.put(p, u - 1); x.put(q, v + 1)
        else:
            assert sum(x.get(j) for j in range(8)) == 800
            try: x.commit(); ok += 1
            except Conflict: no += 1
            t[k] = s.begin()
        if i % 200 == 0: s.vacuum(min(y.start for y in t))
    assert ok > 100 and no > 100
