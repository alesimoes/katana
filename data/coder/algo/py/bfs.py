from collections import deque

def bfs(graph, source):
    """graph: {node: [neighbours]}. Returns (dist, parent) for reachable nodes."""
    dist, parent = {source: 0}, {source: None}
    queue = deque([source])
    while queue:
        u = queue.popleft()
        for v in graph.get(u, ()):
            if v not in dist:
                dist[v], parent[v] = dist[u] + 1, u
                queue.append(v)
    return dist, parent

# --- tests ---
import random
for _ in range(500):
    n = random.randrange(1, 10)
    g = {u: [v for v in range(n) if random.random() < 0.2] for u in range(n)}
    dist, parent = bfs(g, 0)
    want = {0: 0}
    for _ in range(n):
        for u in list(want):
            for v in g[u]:
                want[v] = min(want.get(v, 99), want[u] + 1)
    assert dist == want
    assert all(p is None or (v in g[p] and dist[v] == dist[p] + 1) for v, p in parent.items())
print("ok")
