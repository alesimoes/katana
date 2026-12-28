import datetime, math, os, re, unittest
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))


def lines():
    with open(os.path.join(HERE, "answers.txt"), encoding="utf-8") as f:
        return [re.sub(r"^\s*\d+\s*[.)]\s+", "", l).strip().strip("`") for l in f.read().strip().splitlines() if l.strip()]


def num(s):
    return float(re.search(r"-?\d+(?:\.\d+)?(?:[eE][-+]?\d+)?", s.replace(",", "")).group(0))


class T(unittest.TestCase):
    def test_answers(self):
        a = lines()
        self.assertEqual(len(a), 5, a)
        self.assertEqual(a[0], str(pow(2, 127, 1000000007)))
        self.assertEqual(a[1].replace(" ", ""), str(Fraction(1, 7) + Fraction(5, 12) - Fraction(3, 8)))
        self.assertEqual(num(a[2]), (datetime.date(2027, 3, 14) - datetime.date(2025, 8, 29)).days)
        self.assertEqual(num(a[3]), math.comb(60, 6))
        got = a[4].replace(" ", "")
        got = got.replace(",", "") if "." in got else got.replace(",", ".")
        self.assertEqual(Fraction(got), Fraction("48219.60") * Fraction("0.1735"))


if __name__ == "__main__":
    unittest.main()
