"""Hash consistente com nos virtuais: ao entrar ou sair um servidor, so cerca de 1/n das chaves muda de lugar."""
from bisect import bisect_left, insort
from hashlib import blake2b


def _hash(s):
    return int.from_bytes(blake2b(s.encode(), digest_size=8).digest(), "big")      # o hash() do Python muda a cada execucao


class Ring:
    def __init__(self, nodes=(), virtual=128):
        self.virtual, self.points = virtual, []
        for n in nodes:
            self.add(n)

    def add(self, node):
        for i in range(self.virtual):
            insort(self.points, (_hash(f"{node}#{i}"), node))

    def remove(self, node):
        self.points = [p for p in self.points if p[1] != node]

    def lookup(self, key, want=1):
        """ate `want` servidores distintos: o primeiro e o dono, os outros sao replicas"""
        out, i = [], bisect_left(self.points, (_hash(key),))
        for k in range(len(self.points)):
            n = self.points[(i + k) % len(self.points)][1]
            if n not in out:
                out.append(n)
                if len(out) == want:
                    break
        return out


# --- tests ---
if __name__ == "__main__":
    from collections import Counter
    r, keys = Ring(f"s{i}" for i in range(10)), [f"k{i}" for i in range(8000)]; own = {k: r.lookup(k)[0] for k in keys}
    assert Ring().lookup("x") == [] and all(500 < c < 1150 for c in Counter(own.values()).values())
    r.add("novo"); moved = [k for k in keys if r.lookup(k)[0] != own[k]]; assert 400 < len(moved) < 1150 and all(r.lookup(k) == ["novo"] for k in moved)
    r.remove("novo"); r.remove("s3")
    for k in keys: a = r.lookup(k, 3); assert len(set(a)) == 3 and (own[k] == "s3" or a[0] == own[k])
