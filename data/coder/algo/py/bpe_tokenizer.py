"""Tokenizacao por pares de bytes (BPE): tokens 0-255 = bytes, 256+i = juncao i, aplicadas na ordem aprendida."""
from collections import Counter


def _merge(t, pair, new):
    out, i = [], 0
    while i < len(t):
        if i + 1 < len(t) and (t[i], t[i + 1]) == pair:
            out.append(new); i += 2
        else:
            out.append(t[i]); i += 1
    return out


def train(data, merges):
    """lista de pares; para quando nenhum par se repete"""
    t, rules = list(data), []
    while len(rules) < merges:
        c = Counter(zip(t, t[1:]))
        if not c or max(c.values()) < 2:
            break
        best = min(c, key=lambda p: (-c[p], p))            # empate: menor par
        t = _merge(t, best, 256 + len(rules)); rules.append(best)
    return rules


def encode(rules, data):
    t, rank = list(data), {p: i for i, p in enumerate(rules)}
    while len(t) > 1:
        best = min(zip(t, t[1:]), key=lambda p: rank.get(p, len(rules)))
        if best not in rank:
            break
        t = _merge(t, best, 256 + rank[best])
    return t


def decode(rules, tokens):
    text = [bytes([i]) for i in range(256)]
    for a, b in rules:
        text.append(text[a] + text[b])
    return b"".join(text[t] for t in tokens)


# --- tests ---
if __name__ == "__main__":
    import random
    m = train(b"aaabdaaabac", 3); assert m[0] == (97, 97) and len(encode(m, b"aaabdaaabac")) == 5
    r = random.Random(1); d = b"".join(r.choice([b"casa ", b"carro ", b"caminho ", b"o ", b"rato "]) for _ in range(500)); m = train(d, 60); t = encode(m, d)
    assert len(t) < len(d) / 4 and decode(m, t) == d; x = r.randbytes(2000); assert decode(m, encode(m, x)) == x and encode(m, b"") == [] and train(b"", 5) == []
