"""Analisador de expressoes por precedencia (Pratt): devolve a arvore como tuplas (op, a, b)."""
import re

TOKEN = re.compile(r"\s*(?:(\d+\.?\d*|\.\d+)|([-+*/^()]))")
POWER = {"+": (10, 11), "-": (10, 11), "*": (20, 21), "/": (20, 21), "^": (41, 40)}      # direita < esquerda: associa a direita
UNARY = 30                                                 # entre * e ^: -2^2 = -(2^2)


def tokens(text):
    out, i, text = [], 0, text.rstrip()
    while i < len(text):
        m = TOKEN.match(text, i)
        if not m:
            raise SyntaxError(f"caractere inesperado na posicao {i}")
        out.append(float(m[1]) if m[1] else m[2]); i = m.end()
    return out


def parse(text):
    toks, i = tokens(text), 0

    def expr(low, depth=0):
        nonlocal i
        if depth > 200:
            raise SyntaxError("expressao funda demais")
        if i >= len(toks):
            raise SyntaxError("fim inesperado")
        t = toks[i]; i += 1
        if t == "(":
            a = expr(0, depth + 1)
            if i >= len(toks) or toks[i] != ")":
                raise SyntaxError("falta )")
            i += 1
        elif t == "-":
            a = ("neg", expr(UNARY, depth + 1))
        elif isinstance(t, float):
            a = t
        else:
            raise SyntaxError(f"esperado um valor, veio {t}")
        while i < len(toks) and toks[i] in POWER and POWER[toks[i]][0] >= low:
            op = toks[i]; i += 1
            a = (op, a, expr(POWER[op][1], depth + 1))
        return a
    tree = expr(0)
    if i < len(toks):
        raise SyntaxError("sobra texto")
    return tree


def evaluate(t):
    if isinstance(t, float):
        return t
    a = [evaluate(x) for x in t[1:]]
    return {"neg": lambda: -a[0], "+": lambda: a[0] + a[1], "-": lambda: a[0] - a[1], "*": lambda: a[0] * a[1],
            "/": lambda: a[0] / a[1], "^": lambda: a[0] ** a[1]}[t[0]]()


# --- tests ---
if __name__ == "__main__":
    for text, v in {"1 + 2 * 3": 7, "(1+2)*3": 9, "10-4-3": 3, "2^3^2": 512, "-2^2": -4, "2*-3": -6, "2^-1": .5, "8/4/2": 1, "--5": 5, " .5 ": .5}.items():
        assert evaluate(parse(text)) == v, text
    for bad in ("", "1+", "(1", "1 2", "*3", ")", ".", "2 $ 3", "(" * 500):
        try:
            parse(bad)
        except SyntaxError:
            continue
        raise AssertionError(bad)
