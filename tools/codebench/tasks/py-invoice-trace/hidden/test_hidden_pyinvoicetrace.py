import os, subprocess, sys, unittest
from decimal import Decimal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

EXPECT = {'H-1': ['755.30', '34.06', '114.16'], 'H-2': ['2408.27', '110.23', '129.86'], 'H-3': ['2609.12', '163.72', '0.00'], 'H-4': ['57.43', '5.16', '9.23'], 'H-5': ['1372.72', '92.79', '67.37'], 'H-6': ['86.38', '6.58', '0.00']}
ORDERS = {'H-1': {'customer': {'id': 'A', 'name': 'A', 'region': 'west'}, 'items': [{'sku': 'CBL-3M', 'qty': 22}, {'sku': 'LMP-100', 'qty': 8}, {'sku': 'TEA-GRN', 'qty': 25}], 'coupon': 'SPRING12'}, 'H-2': {'customer': {'id': 'B', 'name': 'B', 'region': 'south'}, 'items': [{'sku': 'TEA-GRN', 'qty': 20}, {'sku': 'LMP-100', 'qty': 1}, {'sku': 'SRV-INST', 'qty': 26}], 'coupon': 'WELCOME5'}, 'H-3': {'customer': {'id': 'C', 'name': 'C', 'region': 'east'}, 'items': [{'sku': 'BK-ELEC', 'qty': 4}, {'sku': 'SRV-INST', 'qty': 26}, {'sku': 'CFE-500', 'qty': 2}]}, 'H-4': {'customer': {'id': 'D', 'name': 'D', 'region': 'east'}, 'items': [{'sku': 'BAT-AA', 'qty': 10}], 'coupon': 'PARTNER15'}, 'H-5': {'customer': {'id': 'E', 'name': 'E', 'region': 'e'}, 'items': [{'sku': 'SRV-VISIT', 'qty': 27}], 'coupon': 'welcome5'}, 'H-6': {'customer': {'id': 'F', 'name': 'F', 'region': 'north'}, 'items': [{'sku': 'LMP-100', 'qty': 2}]}}


class T(unittest.TestCase):
    def test_hidden_totals(self):
        from billing import invoice
        from billing.catalog import Catalog
        cat = Catalog.load(os.path.join(HERE, "data", "catalog.csv"))
        for num, o in ORDERS.items():
            inv = invoice.build(o, cat, number=num)
            self.assertEqual([str(inv.total), str(inv.tax), str(inv.discounts)], EXPECT[num], num)

    def test_reconcile_incident(self):
        env = dict(os.environ, PYTHONPATH=HERE)
        outs = []
        for num in ("INV-2026-0412", "INV-2026-0413"):
            js = os.path.join(HERE, "_h_%s.json" % num)
            p = subprocess.run([sys.executable, "-m", "billing", "build", "data/orders/%s.json" % num, "--number", num, "--json", js],
                               cwd=HERE, capture_output=True, text=True, env=env, timeout=60)
            self.assertEqual(p.returncode, 0, p.stderr)
            outs.append(js)
        p = subprocess.run([sys.executable, "-m", "billing", "reconcile", "logs/ledger-2026-11-28.txt", *outs],
                           cwd=HERE, capture_output=True, text=True, env=env, timeout=60)
        self.assertEqual(p.returncode, 0, p.stderr)

    def test_existing_tests(self):
        p = subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", "tests", "-t", "."], cwd=HERE,
                           capture_output=True, text=True, timeout=120)
        self.assertEqual(p.returncode, 0, p.stderr[-2000:])
        self.assertIn("Ran 10 tests", p.stderr)

    def test_policy_half_up(self):
        from billing.money import apply_rate
        self.assertEqual(apply_rate(Decimal("26.70"), Decimal("15")), Decimal("4.01"))
        self.assertEqual(apply_rate(Decimal("1.00"), Decimal("0.5")), Decimal("0.01"))
        self.assertEqual(apply_rate(Decimal("10.00"), Decimal("8.25")), Decimal("0.83"))


if __name__ == "__main__":
    unittest.main()
