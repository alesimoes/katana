"""Previsor de desvios: contador saturado de 2 bits e gshare (historico global misturado ao endereco)."""


class Predictor:
    def __init__(self, hist_bits=0, bits=12):
        """hist_bits = 0: so o contador; ate `bits`: gshare"""
        self.t, self.mask, self.hist, self.hmask = [1] * (1 << bits), (1 << bits) - 1, 0, (1 << hist_bits) - 1
        self.hit = self.miss = 0

    def branch(self, pc, taken):
        """informa o desvio; devolve se a previsao acertou"""
        i = (pc ^ self.hist) & self.mask
        ok = (self.t[i] >= 2) == bool(taken)
        self.t[i] = min(3, self.t[i] + 1) if taken else max(0, self.t[i] - 1)      # muda de ideia so depois de dois erros
        self.hist = (self.hist << 1 | bool(taken)) & self.hmask
        self.hit += ok; self.miss += not ok
        return ok


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1)

    def run(f, n=10000):
        a, b = Predictor(), Predictor(12)
        for i in range(n): k = f(i); a.branch(77, k); b.branch(77, k)
        return a.miss, b.miss
    assert run(lambda i: i % 100 != 99)[0] <= 102
    a, b = run(lambda i: i & 1); assert a >= 4999 and b < 50
    a, b = run(lambda i: "110100"[i % 6] == "1"); assert a > 1000 and b < 100
    a, b = run(lambda i: r.random() < .5); assert a > 4500 and b > 4500
