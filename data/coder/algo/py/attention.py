"""Atencao causal com varias cabecas: softmax(Q K^T / sqrt(d)) V, em Python puro (listas [seq][heads*d])."""
from math import exp, sqrt


def softmax(x):
    m = max(x); e = [exp(v - m) for v in x]; s = sum(e)    # subtrai o maximo para nao estourar
    return [v / s for v in e]


def attention(q, k, v, heads, start=0):
    """linhas start.. da saida; na geracao passo a passo, k e v ficam guardados e so a ultima linha e calculada"""
    d, out = len(q[0]) // heads, []
    for t in range(start, len(q)):
        row = []
        for h in range(heads):
            s = slice(h * d, (h + 1) * d)
            w = softmax([sum(a * b for a, b in zip(q[t][s], k[j][s])) / sqrt(d) for j in range(t + 1)])      # so ate t
            row += [sum(w[j] * v[j][i] for j in range(t + 1)) for i in range(s.start, s.stop)]
        out.append(row)
    return out


# --- tests ---
if __name__ == "__main__":
    import random
    r = random.Random(1); q, k, v = ([[r.uniform(-2, 2) for _ in range(8)] for _ in range(6)] for _ in range(3))
    o = attention(q, k, v, 2); assert all(abs(a - b) < 1e-12 for a, b in zip(o[0], v[0]))
    assert [attention(q[:t + 1], k[:t + 1], v[:t + 1], 2, t)[0] for t in range(6)] == o      # futuro nao muda o passado
    z = attention([[0.0] * 8] * 6, k, v, 2)[-1]; assert all(abs(z[i] - sum(x[i] for x in v) / 6) < 1e-12 for i in range(8))
    assert softmax([1000, 1000, -1000]) == [.5, .5, 0]
