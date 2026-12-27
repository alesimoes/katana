"""Dominadores imediatos (Cooper, Harvey e Kennedy) e fronteira de dominancia. Bloco 0 = entrada."""


def dominators(succ):
    """devolve (idom, fronteira); idom[0] = 0 e None para bloco inalcancavel"""
    n, order, seen = len(succ), [], {0}
    stack = [(0, iter(succ[0]))]
    while stack:                                           # pos-ordem sem recursao
        x, it = stack[-1]
        y = next((y for y in it if y not in seen), None)
        if y is None:
            order.append(x); stack.pop()
        else:
            seen.add(y); stack.append((y, iter(succ[y])))
    num = {x: i for i, x in enumerate(order)}
    pred = [set() for _ in range(n)]
    for x in order:
        for y in succ[x]:
            pred[y].add(x)
    idom = [None] * n; idom[0] = 0
    changed = True
    while changed:
        changed = False
        for x in reversed(order[:-1]):
            d = None
            for a in pred[x]:
                if idom[a] is None:
                    continue
                if d is None:
                    d = a; continue
                while a != d:
                    while num[a] < num[d]: a = idom[a]
                    while num[d] < num[a]: d = idom[d]
            if idom[x] != d:
                idom[x] = d; changed = True
    front = [set() for _ in range(n)]
    for x in order:
        for a in pred[x]:
            while x == 0 or a != idom[x]:                  # sobe ate o dominador de x
                front[a].add(x)
                if a == 0: break
                a = idom[a]
    return idom, front


# --- tests ---
if __name__ == "__main__":
    import random
    assert dominators([[1, 2], [3], [3], [1, 4], []])[0] == [0, 0, 0, 0, 3]
    r = random.Random(1)
    for _ in range(200):
        n = 9; g = [r.sample(range(n), r.randrange(3)) for _ in range(n)]; idom, front = dominators(g)

        def reach(avoid):
            seen, st = set(), [0]
            while st:
                x = st.pop()
                if x != avoid and x not in seen: seen.add(x); st += g[x]
            return seen
        every = reach(None); dom = {a: every - reach(a) for a in every}      # definicao: sem a, b fica inalcancavel
        for b in range(n):
            if b not in every: assert idom[b] is None; continue
            up = {b}; x = b
            while x: x = idom[x]; up.add(x)
            assert up == {a for a in every if b in dom[a]}
        for a in every:
            assert front[a] == {y for x in dom[a] for y in g[x] if y == a or y not in dom[a]}
