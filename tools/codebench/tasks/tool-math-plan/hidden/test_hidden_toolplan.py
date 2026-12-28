import json, os, unittest

HERE = os.path.dirname(os.path.abspath(__file__))


def fits(x, y, z):
    return min(x, y, z) >= 0 and x <= 6 and 3 * x + 5 * y + 2 * z <= 47 and 4 * x + 2 * y + 3 * z <= 41 and 5 * x + 4 * y + 2 * z <= 53


class T(unittest.TestCase):
    def test_plan(self):
        with open(os.path.join(HERE, "plan.json")) as f:
            p = json.load(f)
        best = max(13 * x + 11 * y + 8 * z for x in range(7) for y in range(10) for z in range(24) if fits(x, y, z))
        self.assertTrue(all(isinstance(p[k], int) for k in "xyz"), p)
        self.assertTrue(fits(p["x"], p["y"], p["z"]), p)
        self.assertEqual(13 * p["x"] + 11 * p["y"] + 8 * p["z"], best)
        self.assertEqual(p["profit"], best)

    def test_factors(self):
        with open(os.path.join(HERE, "factors.txt")) as f:
            self.assertEqual(f.read().split(), ["193707721", "761838257287"])


if __name__ == "__main__":
    unittest.main()
