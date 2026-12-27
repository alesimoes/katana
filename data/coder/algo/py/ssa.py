"""Construcao de SSA (Cytron e outros): phis na fronteira de dominancia iterada e renomeacao pela arvore de dominadores.
Bloco = lista de (dst, op, args); bloco 0 = entrada, sem predecessores. Forma minima: pode sobrar phi morto."""


def _dominators(succ):
    n, order, seen = len(succ), [], set()

    def dfs(x):
        seen.add(x)
        for y in succ[x]:
            if y not in seen:
                dfs(y)
        order.append(x)
    dfs(0)
    num = {x: i for i, x in enumerate(order)}
    pred = [[x for x in order if y in succ[x]] for y in range(n)]
    idom, changed = {0: 0}, True
    while changed:
        changed = False
        for x in reversed(order[:-1]):
            d = None
            for a in pred[x]:
                if a not in idom: continue
                if d is None: d = a; continue
                while a != d:
                    while num[a] < num[d]: a = idom[a]
                    while num[d] < num[a]: d = idom[d]
            if idom.get(x) != d: idom[x] = d; changed = True
    return idom, pred


def build_ssa(blocks, succ):
    """devolve (blocos novos, phis): phis[b] = {variavel: (nome novo, {predecessor: nome})}. Nome 'x.0' = indefinido"""
    idom, pred = _dominators(succ)
    front = {x: set() for x in idom}
    for x in idom:
        for a in pred[x]:
            while a != idom[x]:
                front[a].add(x); a = idom[a]
    phis = {x: {} for x in idom}
    for v in {i[0] for x in idom for i in blocks[x] if i[0]}:
        work = [x for x in idom if any(i[0] == v for i in blocks[x])]
        while work:                                        # um phi tambem define v: volta para a fila
            for y in front[work.pop()]:
                if v not in phis[y]:
                    phis[y][v] = None; work.append(y)
    count, out = {}, {}

    def fresh(v):
        count[v] = count.get(v, 0) + 1
        return f"{v}.{count[v]}"

    def rename(x, cur):
        cur = dict(cur)
        for v in phis[x]:
            cur[v] = fresh(v)
            phis[x][v] = (cur[v], phis[x][v][1] if phis[x][v] else {})
        out[x] = []
        for dst, op, args in blocks[x]:
            args = [cur.get(a, f"{a}.0") if isinstance(a, str) else a for a in args]
            if dst: cur[dst] = fresh(dst)
            out[x].append((cur[dst] if dst else None, op, args))
        for y in succ[x]:
            for v in phis[y]:
                if phis[y][v] is None: phis[y][v] = (None, {})
                phis[y][v][1][x] = cur.get(v, f"{v}.0")
        for y in idom:
            if y and idom[y] == x: rename(y, cur)
    rename(0, {})
    return out, phis


# --- tests ---
if __name__ == "__main__":
    import random
    blocks = [[("i", "=", [0])], [], [("i", "+", ["i", 1])], [(None, "ret", ["i"])]]
    out, phis = build_ssa(blocks, [[1], [2, 3], [1], []])
    name, args = phis[1]["i"]; assert args == {0: out[0][0][0], 2: out[2][0][0]} and out[2][0][2][0] == name == out[3][0][2][0]
    r, total = random.Random(1), 0
    for _ in range(300):                                   # executa os dois programas pelo mesmo caminho
        blk = [[(r.choice("abcd"), "+", [r.choice("abcd"), r.choice("abcd")]) for _ in range(r.randrange(4))] for _ in range(7)]
        succ = [[1]] + [r.sample(range(1, 7), r.randrange(3)) for _ in range(6)]
        out, phis = build_ssa(blk, succ); total += sum(map(len, phis.values()))
        defs = [i[0] for b in out.values() for i in b] + [p[0] for b in phis.values() for p in b.values()]
        assert len(defs) == len(set(defs))
        var, val, x, prev, tick = {}, {}, 0, None, 0
        for _ in range(40):
            new = {p[0]: val.get(p[1][prev]) for p in phis[x].values()}
            val.update(new); assert all(val[p[0]] == var.get(v) for v, p in phis[x].items())
            for (d, _, a), (e, _, b) in zip(blk[x], out[x]):
                assert [var.get(y) for y in a] == [val.get(y) for y in b]
                tick += 1; var[d] = val[e] = tick
            if not succ[x]: break
            prev, x = x, r.choice(succ[x])
    assert total > 100
