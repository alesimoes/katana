"""LZ77 por bytes. Formato, em sequencias: [literais: varint][bytes][tamanho-4: varint][distancia: 2 bytes LE]; a ultima tem so
os literais. E o mesmo formato da versao em C. Em Python use zlib para trabalho de verdade."""
WIN = 65535


def _put(out, v):
    while v > 127:
        out.append(v & 127 | 128); v >>= 7
    out.append(v)


def compress(data):
    out, last, i, lit, n = bytearray(), {}, 0, 0, len(data)
    while i + 4 <= n:
        k = data[i:i + 4]; m = last.get(k); last[k] = i
        if m is None or i - m > WIN:
            i += 1; continue
        l = 4
        while i + l < n and data[m + l] == data[i + l]:
            l += 1
        _put(out, i - lit); out += data[lit:i]; _put(out, l - 4); out += (i - m).to_bytes(2, "little")
        i += l; lit = i
    _put(out, n - lit); out += data[lit:]
    return bytes(out)


def decompress(blob, limit=1 << 30):
    """ValueError se o dado estiver corrompido ou passar de limit bytes"""
    out, i = bytearray(), 0

    def get():
        nonlocal i
        v = s = 0
        while True:
            if i >= len(blob) or s > 28:
                raise ValueError("dado cortado")
            b = blob[i]; i += 1; v |= (b & 127) << s; s += 7
            if b < 128:
                return v
    while True:
        l = get()
        if l > len(blob) - i or len(out) + l > limit:
            raise ValueError("literais fora do limite")
        out += blob[i:i + l]; i += l
        if i == len(blob):
            return bytes(out)
        m = get() + 4; d = int.from_bytes(blob[i:i + 2], "little"); i += 2
        if i > len(blob) or not 0 < d <= len(out) or len(out) + m > limit:
            raise ValueError("copia invalida")
        start = len(out) - d
        for k in range(m):                                 # um a um: a copia pode se sobrepor
            out.append(out[start + k])


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)
    for n in (0, 1, 3, 4, 5, 3000):
        for d in (r.randbytes(n), b"a" * n, (b"o rato roeu a roupa " * n)[:n], bytes(r.choice(b"ab") for _ in range(n))):
            c = compress(d); assert decompress(c) == d and len(c) <= n + n // 64 + 32
            for _ in range(30):                            # corrompido: erro limpo ou outro dado, nunca outra excecao
                b = bytearray(c); b[r.randrange(len(b))] = r.randrange(256)
                try: decompress(bytes(b), 10000)
                except ValueError: pass
    assert len(compress(b"a" * 3000)) < 12
