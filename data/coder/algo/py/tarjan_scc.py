def tarjan_scc(graph):
    """graph: {node: [neighbours]} with every node as a key. Components in reverse topological order."""
    index, low, stack, on, out = {}, {}, [], set(), []
    for root in graph:
        if root in index:
            continue
        work = [(root, iter(graph[root]))]
        index[root] = low[root] = len(index)
        stack.append(root)
        on.add(root)
        while work:
            u, it = work[-1]
            for v in it:
                if v not in index:
                    index[v] = low[v] = len(index)
                    stack.append(v)
                    on.add(v)
                    work.append((v, iter(graph[v])))
                    break
                if v in on:
                    low[u] = min(low[u], index[v])
            else:
                work.pop()
                if work:
                    low[work[-1][0]] = min(low[work[-1][0]], low[u])
                if low[u] == index[u]:
                    comp = []
                    while not comp or comp[-1] != u:
                        comp.append(stack.pop())
                        on.discard(comp[-1])
                    out.append(comp)
    return out

# --- tests ---
import random
for _ in range(2000):
    n = random.randrange(1, 8)
    g = {u: [v for v in range(n) if random.random() < 0.2] for u in range(n)}
    reach = {u: {u, *g[u]} for u in g}
    for _ in range(n):
        for u in g:
            for v in list(reach[u]):
                reach[u] |= reach[v]
    got = sorted(sorted(c) for c in tarjan_scc(g))
    want = {tuple(v for v in g if v in reach[u] and u in reach[v]) for u in g}
    assert got == sorted(map(list, want))
print("ok")
