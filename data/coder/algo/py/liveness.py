"""Analise de vida de variaveis por lista de trabalho: in = use | (out - def), out = uniao dos in dos sucessores."""


def liveness(use, define, succ):
    """use[b] = lidas antes de escritas no bloco; define[b] = escritas; succ[b] = sucessores. Devolve (in, out)"""
    n = len(succ)
    pred = [[] for _ in range(n)]
    for b in range(n):
        for s in succ[b]:
            pred[s].append(b)
    live_in, live_out, work = [set() for _ in range(n)], [set() for _ in range(n)], set(range(n))
    while work:
        b = work.pop()
        live_out[b] = set().union(*(live_in[s] for s in succ[b]))
        new = use[b] | (live_out[b] - define[b])
        if new != live_in[b]:
            live_in[b] = new; work.update(pred[b])         # so quem depende deste bloco volta para a fila
    return live_in, live_out


# --- tests ---
if __name__ == "__main__":
    # 0: i=0 s=0 -> 1: se i<n vai a 2, senao 3 -> 2: t=s+i s=t i=i+1 -> 1; 3: devolve s
    i, o = liveness([set(), {"i", "n"}, {"s", "i"}, {"s"}], [{"i", "s"}, set(), {"t", "s", "i"}, set()], [[1], [2, 3], [1], []])
    assert i == [{"n"}, {"i", "s", "n"}, {"i", "s", "n"}, {"s"}] and o == [{"i", "s", "n"}, {"i", "s", "n"}, {"i", "s", "n"}, set()]
    import random
    r = random.Random(1)
    for _ in range(200):                                   # contra a definicao: ha caminho ate uma leitura sem escrita antes
        n = 7; succ = [r.sample(range(n), r.randrange(3)) for _ in range(n)]
        use, df = [set(r.sample("abc", r.randrange(3))) for _ in range(n)], [set(r.sample("abc", r.randrange(3))) for _ in range(n)]
        got, _ = liveness(use, df, succ)
        for b in range(n):
            for v in "abc":
                seen, st, ok = set(), [b], False
                while st:
                    x = st.pop()
                    if x in seen: continue
                    seen.add(x)
                    if v in use[x]: ok = True; break
                    if v not in df[x]: st += succ[x]
                assert (v in got[b]) == ok
