import math, os, re, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def lines():
    with open(os.path.join(HERE, "answers.txt"), encoding="utf-8") as f:
        return [re.sub(r"^\s*\d+\s*[.)]\s+", "", l).strip().strip("`") for l in f.read().strip().splitlines() if l.strip()]


def num(s):
    return float(re.search(r"-?\d+(?:\.\d+)?(?:[eE][-+]?\d+)?", s.replace(",", "")).group(0))


G = 9.80665


def drag_range(v, deg, k, h=1e-4):
    x, y, vx, vy = 0.0, 0.0, v * math.cos(math.radians(deg)), v * math.sin(math.radians(deg))
    f = lambda vx, vy: (-k * math.hypot(vx, vy) * vx, -G - k * math.hypot(vx, vy) * vy)
    while True:
        a1 = f(vx, vy)
        mx, my = vx + a1[0] * h / 2, vy + a1[1] * h / 2
        a2 = f(mx, my)
        nx, ny = x + mx * h, y + my * h
        if ny < 0:
            return x + (nx - x) * y / (y - ny)
        x, y, vx, vy = nx, ny, vx + a2[0] * h, vy + a2[1] * h


def pendulum(length, deg):
    a, b = 1.0, math.cos(math.radians(deg) / 2)
    for _ in range(40):
        a, b = (a + b) / 2, math.sqrt(a * b)
    return 2 * math.pi * math.sqrt(length / G) / a


class T(unittest.TestCase):
    def test_answers(self):
        a = lines()
        self.assertEqual(len(a), 4, a)
        want = [40 ** 2 * math.sin(math.radians(70)) / G, drag_range(40, 35, 0.01), math.sqrt(G / 0.01), pendulum(2, 60)]
        for got, ok in zip(a, want):
            got = got.replace(",", ".") if "." not in got else got
            self.assertLess(abs(num(got) - ok) / ok, 1e-3, (got, ok))


if __name__ == "__main__":
    unittest.main()
