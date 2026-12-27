"""Arvore LSM em memoria: tabela mutavel + sequencias ordenadas imutaveis, com marca de remocao e fusao."""
from bisect import bisect_left

DEAD = object()


class Lsm:
    def __init__(self, mem_max=256, runs_max=4):
        self.mem, self.runs = {}, []                       # runs[-1] e a mais nova; cada uma = (chaves, valores)
        self.mem_max, self.runs_max = mem_max, runs_max

    def put(self, k, v):
        self.mem[k] = v
        if len(self.mem) >= self.mem_max:
            self.flush()

    def delete(self, k):
        self.put(k, DEAD)

    def get(self, k, default=None):
        if k in self.mem:
            v = self.mem[k]
            return default if v is DEAD else v
        for keys, vals in reversed(self.runs):             # do mais novo para o mais antigo
            i = bisect_left(keys, k)
            if i < len(keys) and keys[i] == k:
                return default if vals[i] is DEAD else vals[i]
        return default

    def flush(self):
        if self.mem:
            keys = sorted(self.mem)
            self.runs.append((keys, [self.mem[k] for k in keys])); self.mem = {}
        if len(self.runs) > self.runs_max:
            self.compact()

    def compact(self):
        """funde tudo; como inclui a base, as marcas de remocao podem sair"""
        d = {}
        for keys, vals in self.runs:                       # a mais nova por ultimo: ela vence
            d.update(zip(keys, vals))
        keys = sorted(k for k in d if d[k] is not DEAD)
        self.runs = [(keys, [d[k] for k in keys])]


# --- tests ---
if __name__ == "__main__":
    import random
    r, t, ref = random.Random(1), Lsm(), {}
    for i in range(30000):
        k = r.randrange(3000)
        if r.random() < .25:
            t.delete(k); ref.pop(k, None)
        else:
            t.put(k, i); ref[k] = i
    assert all(t.get(k) == ref.get(k) for k in range(3000))
    t.flush(); t.compact()
    assert all(t.get(k) == ref.get(k) for k in range(3000)) and len(t.runs[0][0]) == len(ref)
