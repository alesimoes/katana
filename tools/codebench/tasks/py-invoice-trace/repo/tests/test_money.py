import unittest
from decimal import Decimal

from billing.money import fmt, split, to_money, total


class Money(unittest.TestCase):
    def test_to_money(self):
        self.assertEqual(to_money("10"), Decimal("10.00"))
        self.assertEqual(to_money("2.345"), Decimal("2.35"))
        with self.assertRaises(TypeError):
            to_money(1.5)

    def test_fmt(self):
        self.assertEqual(fmt("1234.5"), "$1,234.50")
        self.assertEqual(fmt("-12"), "-$12.00")
        self.assertEqual(fmt("0"), "$0.00")

    def test_split(self):
        self.assertEqual(split("10.00", 3), [Decimal("3.34"), Decimal("3.33"), Decimal("3.33")])
        self.assertEqual(sum(split("0.05", 2)), Decimal("0.05"))

    def test_total(self):
        self.assertEqual(total(["1.10", "2.20", Decimal("3.30")]), Decimal("6.60"))


if __name__ == "__main__":
    unittest.main()
