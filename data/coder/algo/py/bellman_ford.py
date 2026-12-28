def bellman_ford(nodes, edges, source):
    """edges: [(u, v, weight)]. Returns distances, or None if a negative cycle is reachable."""
    inf = float("inf")
    dist = {v: inf for v in nodes}
    dist[source] = 0
    for _ in range(len(dist) + 1):
        changed = False
        for u, v, w in edges:
            if dist[u] + w < dist[v]:
                dist[v] = dist[u] + w
                changed = True
        if not changed:
            return dist
    return None

# --- tests ---
import random
for _ in range(2000):
    n = random.randrange(1, 6)
    e = [(random.randrange(n), random.randrange(n), random.randrange(-3, 9)) for _ in range(random.randrange(10))]
    inf = float("inf")
    f = [[0 if i == j else inf for j in range(n)] for i in range(n)]
    for u, v, w in e:
        f[u][v] = min(f[u][v], w)
    for k in range(n):
        for i in range(n):
            for j in range(n):
                f[i][j] = min(f[i][j], f[i][k] + f[k][j])
    neg = any(f[i][i] < 0 and f[0][i] < inf for i in range(n))
    got = bellman_ford(range(n), e, 0)
    assert (got is None) if neg else got == {i: f[0][i] for i in range(n)}
print("ok")
