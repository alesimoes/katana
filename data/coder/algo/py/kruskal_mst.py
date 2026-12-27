def kruskal(n, edges):
    """edges: [(weight, u, v)], undirected. Returns (total, chosen edges); a forest if not connected."""
    parent = list(range(n))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    total, chosen = 0, []
    for w, u, v in sorted(edges):
        a, b = find(u), find(v)
        if a != b:
            parent[a] = b
            total += w
            chosen.append((w, u, v))
    return total, chosen

# --- tests ---
import random
from itertools import combinations

def forest(n, es):
    label = list(range(n))
    for _, u, v in es:
        if label[u] == label[v]:
            return False
        old = label[v]
        label = [label[u] if x == old else x for x in label]
    return True

for _ in range(500):
    n = random.randrange(2, 6)
    e = [(random.randrange(9), random.randrange(n), random.randrange(n)) for _ in range(random.randrange(8))]
    total, chosen = kruskal(n, e)
    size = max(k for k in range(len(e) + 1) if any(forest(n, c) for c in combinations(e, k)))
    assert len(chosen) == size
    assert total == min(sum(x[0] for x in c) for c in combinations(e, size) if forest(n, c))
print("ok")
