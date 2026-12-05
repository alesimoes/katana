"""Invoices saved as JSON (amounts as strings, never floats)."""
import json
from decimal import Decimal

from .models import Customer, Invoice, Line


def to_dict(inv):
    return {
        "number": inv.number, "issued": inv.issued, "coupon": inv.coupon, "notes": inv.notes,
        "customer": vars(inv.customer).copy(),
        "lines": [{k: (str(v) if isinstance(v, Decimal) else v) for k, v in vars(l).items()} for l in inv.lines],
        "total": str(inv.total),
    }


def from_dict(d):
    lines = []
    for ld in d["lines"]:
        ld = dict(ld)
        for k in ("unit_price", "net", "volume_discount", "coupon_discount", "tax", "tax_rate"):
            ld[k] = Decimal(ld[k])
        lines.append(Line(**ld))
    return Invoice(number=d["number"], customer=Customer(**d["customer"]), issued=d["issued"], lines=lines,
                   coupon=d.get("coupon"), notes=d.get("notes", ""))


def save(inv, path):
    with open(path, "w", encoding="utf-8") as f:
        json.dump(to_dict(inv), f, indent=2)


def load(path):
    with open(path, encoding="utf-8") as f:
        return from_dict(json.load(f))
