"""Alocacao de registradores por coloracao do grafo de interferencia (Chaitin e Briggs, otimista). Sem fusao de copias."""


def color_graph(adj, cost, k):
    """adj = {no: conjunto de vizinhos}, cost = {no: custo de ir para a pilha}; devolve {no: cor ou None}"""
    left, stack = {x: set(n) for x, n in adj.items()}, []
    while left:
        x = next((x for x in left if len(left[x]) < k), None)                # grau < k: sempre tera cor
        if x is None:
            x = min(left, key=lambda x: cost[x] / len(left[x]))              # candidato: talvez ainda ache cor
        for y in left.pop(x):
            left[y].discard(x)
        stack.append(x)
    color = {}
    for x in reversed(stack):
        used = {color.get(y) for y in adj[x]}
        color[x] = next((c for c in range(k) if c not in used), None)
    return color


# --- tests ---
if __name__ == "__main__":
    import random
    ring = {0: {1, 3}, 1: {0, 2}, 2: {1, 3}, 3: {0, 2}}; c = color_graph(ring, dict.fromkeys(ring, 1), 2)
    assert None not in c.values() and c[0] == c[2] != c[1] == c[3]           # grau 2, mas cabe em 2 cores
    full = {i: {0, 1, 2, 3} - {i} for i in range(4)}; assert color_graph(full, {0: 9, 1: 1, 2: 9, 3: 9}, 3)[1] is None
    r = random.Random(1)
    for _ in range(150):
        g, k = {i: set() for i in range(30)}, r.randrange(1, 10)
        for i in range(30):
            for j in range(i):
                if r.random() < .15: g[i].add(j); g[j].add(i)
        c = color_graph(g, {i: 1 + i % 5 for i in g}, k)
        assert all(c[i] is None or c[i] != c[j] for i in g for j in g[i]) and (None not in c.values() or max(map(len, g.values())) >= k)
