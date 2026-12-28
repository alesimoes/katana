"""Escalonamento de instrucoes por lista, com prioridade pelo caminho critico."""
import heapq


def list_schedule(lat, deps, width=1):
    """lat[i] = ciclos; deps[i] = instrucoes anteriores de que i depende. Devolve (ciclo de inicio de cada uma, total)"""
    n = len(lat); prio, users, wait = list(lat), [[] for _ in lat], [len(set(d)) for d in deps]
    for i in range(n - 1, -1, -1):
        for d in set(deps[i]):
            prio[d] = max(prio[d], lat[d] + prio[i]); users[d].append(i)
    start, ready, later, t = [None] * n, [(-prio[i], i) for i in range(n) if not wait[i]], [], 0
    heapq.heapify(ready)
    while ready or later:
        while later and later[0][0] <= t:                  # quem ficou pronto ate agora
            i = heapq.heappop(later)[1]; heapq.heappush(ready, (-prio[i], i))
        if not ready:
            t = later[0][0]; continue
        for _ in range(min(width, len(ready))):
            i = heapq.heappop(ready)[1]; start[i] = t
            for u in users[i]:
                wait[u] -= 1
                if not wait[u]:
                    heapq.heappush(later, (max(start[d] + lat[d] for d in deps[u]), u))
        t += 1
    return start, max((s + l for s, l in zip(start, lat)), default=0)


# --- tests ---
if __name__ == "__main__":
    import random
    lat, deps = [3, 1, 3, 1], [[], [0], [], [2]]
    assert list_schedule(lat, deps)[1] == 5 and list_schedule(lat, deps, 2)[1] == 4 and list_schedule([], [])[1] == 0
    r = random.Random(1)
    for t in range(200):
        n, w = 40, 1 + t % 4; lat = [r.randrange(1, 6) for _ in range(n)]; deps = [[r.randrange(i) for _ in range(r.randrange(4))] if i else [] for i in range(n)]
        s, end = list_schedule(lat, deps, w); far = []
        for i in range(n): far.append(lat[i] + max((far[d] for d in deps[i]), default=0))
        assert max(far) <= end <= sum(lat) and all(s.count(c) <= w for c in s) and all(s[i] >= s[d] + lat[d] for i in range(n) for d in deps[i])
