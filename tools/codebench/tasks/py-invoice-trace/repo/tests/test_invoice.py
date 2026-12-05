import os
import unittest
from decimal import Decimal

from billing import invoice, render, storage
from billing.catalog import Catalog
from billing.errors import InvalidOrder, UnknownProduct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CAT = Catalog.load(os.path.join(ROOT, "data", "catalog.csv"))


def order(items, region="north", **kw):
    d = {"customer": {"id": "C1", "name": "Test", "region": region}, "items": items, "date": "2026-05-01"}
    d.update(kw)
    return d


class Build(unittest.TestCase):
    def test_simple(self):
        inv = invoice.build(order([{"sku": "LMP-100", "qty": 2}]), CAT, number="X-1")
        self.assertEqual(inv.subtotal, Decimal("79.80"))
        self.assertEqual(inv.tax, Decimal("6.58"))
        self.assertEqual(inv.total, Decimal("86.38"))

    def test_books_untaxed(self):
        inv = invoice.build(order([{"sku": "BK-ELEC", "qty": 1}], region="south"), CAT, number="X-2")
        self.assertEqual(inv.total, Decimal("45.50"))

    def test_exempt(self):
        o = order([{"sku": "SRV-INST", "qty": 2}])
        o["customer"]["exempt"] = True
        self.assertEqual(invoice.build(o, CAT, number="X-3").total, Decimal("170.00"))

    def test_merge_same_sku(self):
        inv = invoice.build(order([{"sku": "bat-aa", "qty": 1}, {"sku": "BAT-AA", "qty": 3}]), CAT, number="X-4")
        self.assertEqual(len(inv.lines), 1)
        self.assertEqual(inv.lines[0].qty, 4)

    def test_errors(self):
        with self.assertRaises(UnknownProduct):
            invoice.build(order([{"sku": "NOPE", "qty": 1}]), CAT, number="X")
        with self.assertRaises(InvalidOrder):
            invoice.build(order([{"sku": "LMP-100", "qty": 0}]), CAT, number="X")
        with self.assertRaises(InvalidOrder):
            invoice.build(order([{"sku": "LMP-100", "qty": 1}], coupon="BOGUS"), CAT, number="X")

    def test_render_and_storage(self):
        inv = invoice.build(order([{"sku": "LMP-220", "qty": 1}]), CAT, number="X-5")
        txt = render.render(inv)
        self.assertIn("INVOICE X-5", txt)
        self.assertIn("TOTAL", txt)
        import tempfile
        p = os.path.join(tempfile.mkdtemp(), "i.json")
        storage.save(inv, p)
        self.assertEqual(storage.load(p).total, inv.total)


if __name__ == "__main__":
    unittest.main()
