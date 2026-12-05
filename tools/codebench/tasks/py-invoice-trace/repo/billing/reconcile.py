"""Nightly check: every invoice total must match what the ledger (the accounting system) booked for it."""
from decimal import Decimal

from .errors import ReconcileError
from .money import to_money


def parse_ledger(text):
    """ledger export: "<invoice number>;<amount>" per line"""
    out = {}
    for n, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        num, amount = line.split(";")
        out[num.strip()] = to_money(amount.strip())
    return out


def check(invoices, ledger):
    problems = []
    for inv in invoices:
        booked = ledger.get(inv.number)
        if booked is None:
            problems.append("%s missing in ledger" % inv.number)
        elif booked != inv.total:
            problems.append("%s total %s != ledger %s" % (inv.number, inv.total, booked))
    if problems:
        raise ReconcileError("; ".join(problems))
    return len(invoices)
