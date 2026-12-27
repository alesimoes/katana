"""Numeracao local de valores: contas repetidas, constantes e identidades num bloco basico. Inteiros sem limite (em C, com volta)."""
from operator import add, mul, sub

OPS = {"+": add, "-": sub, "*": mul}


def value_number(ins):
    """ins = [("const", v) | ("arg", i) | (op, a, b)], com a e b indices anteriores.
    Devolve (reescritas, same): same[i] = primeira instrucao com o mesmo valor; so same[i] == i precisa existir"""
    out, same, table = [], [], {}
    for i, x in enumerate(ins):
        alias = None
        if x[0] in OPS:
            op, a, b = x[0], same[x[1]], same[x[2]]
            p, q = (out[k][1] if out[k][0] == "const" else None for k in (a, b))
            if p is not None and q is not None: x = ("const", OPS[op](p, q))
            elif op == "-" and a == b or op == "*" and 0 in (p, q): x = ("const", 0)
            elif q == {"+": 0, "-": 0, "*": 1}[op]: alias = a
            elif op != "-" and p == {"+": 0, "*": 1}[op]: alias = b
            else: x = (op, *sorted((a, b))) if op != "-" else (op, a, b)      # comutativa: ordem unica
        if alias is None:
            alias = table.setdefault(x, i)
        out.append(out[alias] if alias < i else x); same.append(alias)
    return out, same


# --- tests ---
if __name__ == "__main__":
    import random
    out, same = value_number([("arg", 0), ("arg", 1), ("+", 0, 1), ("+", 1, 0), ("-", 2, 3), ("+", 0, 4)])
    assert same[3] == 2 and out[4] == ("const", 0) and same[5] == 0
    r, saved = random.Random(1), 0

    def run(v, arg):
        o = []
        for x in v: o.append(x[1] if x[0] == "const" else arg[x[1]] if x[0] == "arg" else OPS[x[0]](o[x[1]], o[x[2]]))
        return o
    for _ in range(300):
        v = [("arg", r.randrange(3)) if r.random() < .5 else ("const", r.randrange(-1, 3)) for _ in range(4)]
        for i in range(4, 40): v.append((r.choice("+-*"), r.randrange(max(0, i - 12), i), r.randrange(max(0, i - 12), i)) if r.random() < .8 else ("arg", r.randrange(3)))
        out, same = value_number(v); arg = [r.randrange(-9, 9) for _ in range(3)]; e = run(v, arg)
        assert run(out, arg) == e == [e[s] for s in same]; saved += sum(s != i for i, s in enumerate(same))
    assert saved > 1000
