import heapq

def dijkstra(graph, source):
    """graph: {u: [(v, weight >= 0)]}. Returns (dist, parent) for reachable nodes."""
    dist, parent = {source: 0}, {source: None}
    heap = [(0, source)]
    while heap:
        d, u = heapq.heappop(heap)
        if d > dist[u]:
            continue
        for v, w in graph.get(u, ()):
            if v not in dist or d + w < dist[v]:
                dist[v], parent[v] = d + w, u
                heapq.heappush(heap, (d + w, v))
    return dist, parent

def path_to(parent, target):
    path = []
    while target is not None:
        path.append(target)
        target = parent[target]
    return path[::-1]

# --- tests ---
import random
for _ in range(1000):
    n = random.randrange(1, 9)
    g = {u: [(v, random.randrange(10)) for v in range(n) if random.random() < 0.3] for u in range(n)}
    dist, parent = dijkstra(g, 0)
    want = {0: 0}
    for _ in range(n):
        for u in list(want):
            for v, w in g[u]:
                want[v] = min(want.get(v, 10**9), want[u] + w)
    assert dist == want
    for v in dist:
        p = path_to(parent, v)
        assert p[0] == 0 and p[-1] == v
print("ok")
