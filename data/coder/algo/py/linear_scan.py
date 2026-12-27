"""Alocacao de registradores por varredura linear (Poletto e Sarkar)."""
from bisect import insort


def linear_scan(intervals, nreg):
    """intervals = [(inicio, fim)] com vida em [inicio, fim); devolve, por intervalo, o registrador ou None (pilha)"""
    reg, free, active = [None] * len(intervals), list(range(nreg)), []       # active = [(fim, i)] em ordem de fim
    for i in sorted(range(len(intervals)), key=lambda i: intervals[i][0]):
        start, end = intervals[i]
        while active and active[0][0] <= start:
            free.append(reg[active.pop(0)[1]])
        if free:
            reg[i] = free.pop()
        elif active and active[-1][0] > end:               # quem termina mais tarde vai para a pilha
            j = active.pop()[1]
            reg[i], reg[j] = reg[j], None
        else:
            continue
        insort(active, (end, i))
    return reg


# --- tests ---
if __name__ == "__main__":
    import random
    assert linear_scan([(0, 10), (1, 3), (2, 5), (3, 6)], 2)[0] is None and linear_scan([], 2) == [] and linear_scan([(0, 1)], 0) == [None]
    r = random.Random(1)
    for _ in range(300):
        v = [(s, s + r.randrange(1, 20)) for s in (r.randrange(100) for _ in range(40))]; k = r.randrange(1, 9); g = linear_scan(v, k)
        for i in range(40):
            for j in range(i):
                if v[i][0] < v[j][1] and v[j][0] < v[i][1]: assert g[i] is None or g[i] != g[j]
        peak = max(sum(a <= p < b for a, b in v) for p in range(120)); assert (None in g) == (peak > k)
