"""Codigo de Huffman canonico para bytes: basta guardar o comprimento de cada codigo."""
import heapq
from collections import Counter


def code_lengths(data):
    """{simbolo: comprimento}"""
    heap = [(n, s, {s: 0}) for s, n in Counter(data).items()]
    if len(heap) == 1:
        return {heap[0][1]: 1}
    heapq.heapify(heap)
    while len(heap) > 1:
        a, b = heapq.heappop(heap), heapq.heappop(heap)
        heapq.heappush(heap, (a[0] + b[0], min(a[1], b[1]), {s: d + 1 for t in (a[2], b[2]) for s, d in t.items()}))
    return heap[0][2] if heap else {}


def canonical(lengths):
    """{simbolo: (codigo, comprimento)}, por comprimento e depois por simbolo"""
    out, code, last = {}, 0, 0
    for s, n in sorted(lengths.items(), key=lambda x: (x[1], x[0])):
        code <<= n - last; out[s] = (code, n); code += 1; last = n
    return out


def encode(data):
    """(comprimentos, bytes); o receptor tambem precisa de len(data)"""
    lengths = code_lengths(data); table = {s: format(c, f"0{n}b") for s, (c, n) in canonical(lengths).items()}
    bits = "".join(table[b] for b in data); bits += "0" * (-len(bits) % 8)
    return lengths, int(bits or "0", 2).to_bytes(len(bits) // 8, "big")


def decode(lengths, blob, n):
    table = {(l, c): s for s, (c, l) in canonical(lengths).items()}
    out, code, size, longest = bytearray(), 0, 0, max(lengths.values(), default=0)
    for byte in blob:
        for i in range(7, -1, -1):
            if len(out) == n:
                return bytes(out)
            code, size = code << 1 | byte >> i & 1, size + 1
            if (size, code) in table:
                out.append(table[size, code]); code = size = 0
            elif size > longest:
                raise ValueError("dado invalido")
    if len(out) != n:
        raise ValueError("dado cortado")
    return bytes(out)


# --- tests ---
if __name__ == "__main__":
    import random
    from math import log2
    r = random.Random(1)
    for n in (0, 1, 2, 9, 5000):
        for data in (bytes(n), bytes(min(255, int(r.expovariate(.1))) for _ in range(n)), r.randbytes(n)):
            l, b = encode(data); assert decode(l, b, n) == data
            if n > 1000:                                   # entre a entropia e entropia + 1 bit por simbolo
                h = -sum(c * log2(c / n) for c in Counter(data).values()); assert h <= len(b) * 8 <= h + n + 8
                try: decode(l, b[:-2], n); raise SystemExit("devia falhar")
                except ValueError: pass
