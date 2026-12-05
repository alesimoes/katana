"""python3 -m billing.cli build ORDER.json [--catalog data/catalog.csv] [--number N] [--json OUT]
   python3 -m billing.cli reconcile LEDGER.txt INVOICE.json..."""
import argparse
import json
import sys

from . import invoice, reconcile, render, storage
from .catalog import Catalog
from .errors import BillingError


def main(argv=None):
    ap = argparse.ArgumentParser(prog="billing")
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("order")
    b.add_argument("--catalog", default="data/catalog.csv")
    b.add_argument("--number")
    b.add_argument("--json")
    r = sub.add_parser("reconcile")
    r.add_argument("ledger")
    r.add_argument("invoices", nargs="+")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "build":
            with open(a.order, encoding="utf-8") as f:
                order = json.load(f)
            inv = invoice.build(order, Catalog.load(a.catalog), number=a.number)
            sys.stdout.write(render.render(inv))
            if a.json:
                storage.save(inv, a.json)
        else:
            with open(a.ledger, encoding="utf-8") as f:
                ledger = reconcile.parse_ledger(f.read())
            n = reconcile.check([storage.load(p) for p in a.invoices], ledger)
            print("%d invoices match the ledger" % n)
    except BillingError as e:
        print("billing: %s: %s" % (type(e).__name__, e), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
