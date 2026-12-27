"""Busca com o vetor em ordem de arvore por niveis (Eytzinger). O ganho de cache aparece em linguagem compilada; em Python, use bisect."""


def build(sorted_values):
    """t[0] nao e usado; filhos de k em 2k e 2k+1"""
    t, it = [None] * (len(sorted_values) + 1), iter(sorted_values)

    def fill(k):
        if k < len(t):
            fill(2 * k); t[k] = next(it); fill(2 * k + 1)
    fill(1)
    return t


def lower(t, x):
    """indice em t do menor valor >= x, ou 0"""
    k = 1
    while k < len(t):
        k = 2 * k + (t[k] < x)
    while k & 1:                                           # desfaz as descidas a direita do fim
        k >>= 1
    return k >> 1


# --- tests ---
if __name__ == "__main__":
    from bisect import bisect_left
    for n in range(70):
        a = [i // 2 * 4 for i in range(n)]; t = build(a)
        for x in range(-2, 2 * n + 6):
            i, k = bisect_left(a, x), lower(t, x); assert (k == 0) if i == n else t[k] == a[i]
