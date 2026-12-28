"""Relogio vetorial como dicionario {processo: contador}: diz se um evento veio antes de outro ou se foram concorrentes."""


def tick(v, me):
    """evento local ou envio: devolve o relogio novo (mande-o junto da mensagem)"""
    return {**v, me: v.get(me, 0) + 1}


def receive(v, me, msg):
    return tick({p: max(v.get(p, 0), msg.get(p, 0)) for p in v.keys() | msg.keys()}, me)


def compare(a, b):
    """'equal', 'before' (a antes de b), 'after' ou 'concurrent'"""
    less = any(a.get(p, 0) < n for p, n in b.items())
    more = any(n > b.get(p, 0) for p, n in a.items())
    return "concurrent" if less and more else "before" if less else "after" if more else "equal"


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)
    for _ in range(20):
        clock, last, at, past = {}, {}, [], []             # past[e] = eventos que aconteceram antes de e
        for e in range(100):
            p = r.randrange(5); m = r.randrange(e) if e and r.random() < .5 else None; v = clock.get(p, {})
            clock[p] = tick(v, p) if m is None else receive(v, p, at[m])
            past.append(set().union(*(past[f] | {f} for f in (last.get(p), m) if f is not None))); at.append(clock[p]); last[p] = e
        for a in range(100):
            for b in range(100): assert compare(at[a], at[b]) == ("equal" if a == b else "before" if a in past[b] else "after" if b in past[a] else "concurrent")
