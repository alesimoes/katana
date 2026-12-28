from collections import deque

def max_flow(edges, source, sink):
    """edges: [(u, v, capacity)], source != sink. Edmonds-Karp: shortest augmenting paths."""
    cap = {source: {}, sink: {}}
    for u, v, c in edges:
        cap.setdefault(u, {}).setdefault(v, 0)
        cap.setdefault(v, {}).setdefault(u, 0)
        cap[u][v] += c
    total = 0
    while True:
        parent = {source: None}
        queue = deque([source])
        while queue and sink not in parent:
            u = queue.popleft()
            for v, c in cap[u].items():
                if c > 0 and v not in parent:
                    parent[v] = u
                    queue.append(v)
        if sink not in parent:
            return total
        path, v = [], sink
        while parent[v] is not None:
            path.append((parent[v], v))
            v = parent[v]
        push = min(cap[u][v] for u, v in path)
        for u, v in path:
            cap[u][v] -= push
            cap[v][u] += push
        total += push

# --- tests ---
import random
for _ in range(500):
    n = random.randrange(2, 7)
    e = [(random.randrange(n), random.randrange(n), random.randrange(10)) for _ in range(random.randrange(12))]
    cut = min(sum(c for u, v, c in e if mask >> u & 1 and not mask >> v & 1)
              for mask in range(1 << n) if mask & 1 and not mask >> (n - 1) & 1)
    assert max_flow(e, 0, n - 1) == cut
print("ok")
