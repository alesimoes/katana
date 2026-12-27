"""Expressao regular por automato de Thompson: O(texto x expressao), sem retrocesso exponencial. Literais, . * + ? | ( ) e \\."""


class Regex:
    def __init__(self, pattern):
        self.kind, self.a, self.b = [], [], []             # kind: texto = casa o caractere, True = qualquer, None = vazia, False = aceita
        self.p, self.i = pattern, 0
        self.start, out = self._alt(0)
        if self.i < len(pattern):
            raise ValueError("sobra na posicao %d" % self.i)
        self.a[out] = self._new(False)

    def _new(self, kind, a=None, b=None):
        self.kind.append(kind); self.a.append(a); self.b.append(b)
        return len(self.kind) - 1

    def _alt(self, depth):
        if depth > 100:
            raise ValueError("parenteses demais")
        s, e = self._seq(depth)
        while self.p[self.i:self.i + 1] == "|":
            self.i += 1; s2, e2 = self._seq(depth); out = self._new(None)
            self.a[e] = self.a[e2] = out; s, e = self._new(None, s, s2), out
        return s, e

    def _seq(self, depth):
        s = e = self._new(None)
        while self.i < len(self.p) and self.p[self.i] not in "|)":
            c = self.p[self.i]; self.i += 1
            if c == "(":
                x, y = self._alt(depth + 1)
                if self.p[self.i:self.i + 1] != ")": raise ValueError("falta )")
                self.i += 1
            else:
                if c in "*+?": raise ValueError("nada para repetir")
                if c == "\\":
                    c = self.p[self.i:self.i + 1]; self.i += 1
                    if not c: raise ValueError("\\ no fim")
                elif c == ".": c = True
                y = self._new(None); x = self._new(c, y)
            while self.p[self.i:self.i + 1] in ("*", "+", "?"):
                op = self.p[self.i]; self.i += 1
                out = self._new(None); split = self._new(None, x, out)
                self.a[y] = out if op == "?" else split
                x, y = x if op == "+" else split, out
            self.a[e] = x; e = y
        return s, e

    def _close(self, states):
        on, st = set(), list(states)
        while st:
            x = st.pop()
            if x is not None and x not in on:
                on.add(x)
                if self.kind[x] is None: st += (self.a[x], self.b[x])
        return on

    def match(self, text):
        """casa o texto inteiro"""
        cur = self._close([self.start])
        for c in text:
            cur = self._close([self.a[x] for x in cur if self.kind[x] is True or self.kind[x] == c])
            if not cur: return False
        return any(self.kind[x] is False for x in cur)


# --- tests ---
if __name__ == "__main__":
    import random, re
    for bad in ("(", ")", "*a", "a|*", "a)", "\\"):
        try: Regex(bad)
        except ValueError: continue
        raise AssertionError(bad)
    assert Regex("a?" * 25 + "a" * 25).match("a" * 25) and Regex(r"a\*b").match("a*b") and Regex("").match("") and not Regex("").match("a")
    r = random.Random(1)
    for p in ("a*b", "(a|b)*abb", "a(bc|d)+e?", "(ab?)*c|a.b", "((a|b)+c)*", "(a*)*b", ".*a.b?", "a||b", "()a"):
        x, y = Regex(p), re.compile(p)
        for _ in range(400): t = "".join(r.choice("abcde" if "e" in p else "abc") for _ in range(r.randrange(8))); assert x.match(t) == bool(y.fullmatch(t)), (p, t)
