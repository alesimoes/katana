def find_cycle(graph):
    """graph: {node: [neighbours]}. Returns one cycle as a list of nodes, or None."""
    colour, path = {}, []
    for root in graph:
        if root in colour:
            continue
        colour[root] = 1
        path.append(root)
        stack = [iter(graph.get(root, ()))]
        while stack:
            for v in stack[-1]:
                if colour.get(v) == 1:
                    return path[path.index(v):]
                if v not in colour:
                    colour[v] = 1
                    path.append(v)
                    stack.append(iter(graph.get(v, ())))
                    break
            else:
                colour[path.pop()] = 2
                stack.pop()
    return None

# --- tests ---
import random
for _ in range(2000):
    n = random.randrange(1, 7)
    g = {u: [v for v in range(n) if random.random() < 0.2] for u in range(n)}
    reach = {u: set(g[u]) for u in g}
    for _ in range(n):
        for u in g:
            for v in list(reach[u]):
                reach[u] |= reach[v]
    c = find_cycle(g)
    assert (c is not None) == any(u in reach[u] for u in g)
    if c:
        assert all(c[(i + 1) % len(c)] in g[c[i]] for i in range(len(c)))
print("ok")
