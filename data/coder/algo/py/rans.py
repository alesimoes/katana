"""rANS por bytes, com frequencias somando 2**12. Codifica de tras para frente, decodifica para frente."""
from collections import Counter

BITS, SUM, LOW = 12, 1 << 12, 1 << 23


def model(data):
    """frequencias que somam 4096, no minimo 1 para quem aparece; data nao vazio"""
    n = len(data); f = {s: max(1, c * SUM // n) for s, c in sorted(Counter(data).items())}
    while (d := SUM - sum(f.values())):                    # acerta a sobra no mais frequente
        b = max(f, key=f.get); f[b] += max(d, -(f[b] // 2))
    return f


def _cum(freq):
    c, out = 0, {}
    for s in sorted(freq):
        out[s] = c; c += freq[s]
    return out


def encode(freq, data):
    cum, x, out = _cum(freq), LOW, bytearray()
    for s in reversed(data):
        f = freq[s]
        while x >= ((LOW >> BITS) << 8) * f:
            out.append(x & 255); x >>= 8
        x = (x // f << BITS) + x % f + cum[s]
    for _ in range(4):
        out.append(x & 255); x >>= 8
    return bytes(reversed(out))


def decode(freq, blob, n):
    if sum(freq.values()) != SUM:
        raise ValueError("frequencias invalidas")
    cum = _cum(freq); sym = [s for s in sorted(freq) for _ in range(freq[s])]
    x, p, out = int.from_bytes(blob[:4], "big"), 4, bytearray()
    for _ in range(n):
        r = x & (SUM - 1); s = sym[r]; out.append(s)
        x = freq[s] * (x >> BITS) + r - cum[s]
        while x < LOW:
            if p >= len(blob):
                raise ValueError("dado cortado")
            x = x << 8 | blob[p]; p += 1
    if x != LOW or p != len(blob):
        raise ValueError("dado corrompido")                # o estado final serve de conferencia
    return bytes(out)


# --- tests ---
if __name__ == "__main__":
    import random
    from math import log2
    r = random.Random(1)
    for n in (1, 2, 10, 6000):
        for d in (bytes(n), r.randbytes(n), bytes(min(255, int(r.expovariate(.1))) for _ in range(n))):
            f = model(d); b = encode(f, d); assert sum(f.values()) == SUM and decode(f, b, n) == d
            h = -sum(c * log2(c / n) for c in Counter(d).values()) / 8; assert len(b) <= h * 1.03 + 8 + n * .01
            try: decode(f, b[:-1], n); raise SystemExit("devia falhar")
            except ValueError: pass
