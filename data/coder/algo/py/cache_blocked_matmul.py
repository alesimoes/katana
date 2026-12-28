"""Produto de matrizes em blocos, ordem i-k-j. Em Python puro mostra a estrutura (o ganho de cache aparece em linguagem compilada;
aqui, use numpy)."""


def matmul(a, b, block=64):
    n, m, p = len(a), len(b), len(b[0]) if b else 0
    c = [[0] * p for _ in range(n)]
    for ii in range(0, n, block):
        for kk in range(0, m, block):
            for jj in range(0, p, block):
                for i in range(ii, min(ii + block, n)):
                    out = c[i]
                    for k in range(kk, min(kk + block, m)):
                        x, row = a[i][k], b[k]
                        for j in range(jj, min(jj + block, p)):
                            out[j] += x * row[j]
    return c


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)
    for n, m, p in ((1, 1, 1), (3, 9, 5), (8, 8, 8), (17, 10, 23)):
        a, b = [[r.randrange(-9, 9) for _ in range(m)] for _ in range(n)], [[r.randrange(-9, 9) for _ in range(p)] for _ in range(m)]
        e = [[sum(a[i][k] * b[k][j] for k in range(m)) for j in range(p)] for i in range(n)]
        assert matmul(a, b, 4) == e == matmul(a, b)
