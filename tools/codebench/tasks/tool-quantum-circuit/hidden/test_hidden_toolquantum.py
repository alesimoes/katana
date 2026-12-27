import cmath, json, math, os, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
S = 1 / math.sqrt(2)
C, D = math.cos(math.pi / 6), math.sin(math.pi / 6)
GATES = {"h": (S, S, S, -S), "t": (1, 0, 0, cmath.exp(1j * math.pi / 4)), "ry": (C, -D, D, C)}


def one(v, g, q):
    a, b, c, d = GATES[g]
    out = list(v)
    for i in range(8):
        if not i >> q & 1:
            j = i | 1 << q
            out[i], out[j] = a * v[i] + b * v[j], c * v[i] + d * v[j]
    return out


def truth():
    v = [1] + [0] * 7
    cx = lambda v, a, b: [v[i ^ (1 << b)] if i >> a & 1 else v[i] for i in range(8)]
    v = cx(one(v, "h", 0), 0, 1)
    v = one(v, "ry", 2)
    v = [-x if i >> 1 & 1 and i >> 2 & 1 else x for i, x in enumerate(v)]
    v = one(one(v, "h", 0), "h", 2)
    v = cx(one(v, "t", 1), 2, 1)
    return [abs(x) ** 2 for x in one(v, "h", 1)]


class T(unittest.TestCase):
    def test_probabilities(self):
        with open(os.path.join(HERE, "probs.json")) as f:
            got = json.load(f)
        want = truth()
        self.assertEqual(sorted(got), [format(i, "03b") for i in range(8)])
        for i, p in enumerate(want):
            self.assertAlmostEqual(float(got[format(i, "03b")]), p, delta=1e-4)


if __name__ == "__main__":
    unittest.main()
