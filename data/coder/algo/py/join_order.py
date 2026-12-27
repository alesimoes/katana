"""Ordem de juncao por programacao dinamica sobre subconjuntos (Selinger, arvores ramificadas). Custo = soma dos resultados intermediarios."""


def join_order(rows, sel):
    """rows = linhas por tabela; sel = {(i, j): seletividade} com i < j (sem entrada = 1, produto cartesiano).
    Devolve (custo, plano): plano = indice da tabela ou par (esquerda, direita). O(3^n): ate umas 14 tabelas"""
    n = len(rows); size, best = [1.0] * (1 << n), [None] * (1 << n)
    for s in range(1, 1 << n):
        i = (s & -s).bit_length() - 1; rest = s & (s - 1)
        size[s] = size[rest] * rows[i]
        for j in range(i + 1, n):
            if rest >> j & 1:
                size[s] *= sel.get((i, j), 1.0)
        if not rest:
            best[s] = (0.0, i); continue
        l = (s - 1) & s
        while l:                                           # todos os subconjuntos proprios
            r = s ^ l
            if l > r:                                      # o par e simetrico
                c = best[l][0] + best[r][0] + size[s]
                if best[s] is None or c < best[s][0]:
                    best[s] = (c, (best[l][1], best[r][1]))
            l = (l - 1) & s
    return best[-1]


# --- tests ---
if __name__ == "__main__":
    import random
    from itertools import combinations
    r = random.Random(1); assert join_order([5], {}) == (0.0, 0)
    for t in range(60):
        n = 2 + t % 4; rows = [r.randrange(1, 1000) for _ in range(n)]; sel = {p: 1 / r.randrange(1, 500) for p in combinations(range(n), 2) if r.random() < .5}

        def size(s):
            x = 1.0
            for i in s: x *= rows[i]
            for p in combinations(sorted(s), 2): x *= sel.get(p, 1.0)
            return x

        def brute(ts):                                     # junta quaisquer dois, em qualquer ordem
            return min((size(a | b) + brute([x for x in ts if x is not a and x is not b] + [a | b]) for a, b in combinations(ts, 2)), default=0)

        def cost(p):
            if isinstance(p, int): return 0, frozenset([p])
            (a, x), (b, y) = cost(p[0]), cost(p[1]); return a + b + size(x | y), x | y
        c, plan = join_order(rows, sel); e = brute([frozenset([i]) for i in range(n)])
        assert abs(c - e) <= 1e-9 * (1 + e) and abs(cost(plan)[0] - c) <= 1e-9 * (1 + c) and len(cost(plan)[1]) == n
