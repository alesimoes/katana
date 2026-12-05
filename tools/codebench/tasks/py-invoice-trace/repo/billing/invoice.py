"""Builds an invoice from an order: {"customer": {...}, "items": [{"sku", "qty"}], "coupon": ..., "date": ...}."""
from . import pricing, tax
from .errors import InvalidOrder
from .models import Customer, Invoice, Line
from .money import to_money
from .numbering import Sequence
from .regions import normalize


def parse_customer(d):
    try:
        return Customer(id=str(d["id"]), name=d["name"], region=normalize(d["region"]),
                        exempt=bool(d.get("exempt", False)), email=d.get("email", ""))
    except KeyError as e:
        raise InvalidOrder("customer without %s" % e)


def merge_items(items):
    """same sku twice in an order becomes one line (quantities added), in first-seen order"""
    order, qty = [], {}
    for it in items:
        sku = str(it["sku"]).upper()
        q = int(it["qty"])
        if q <= 0:
            raise InvalidOrder("quantity must be positive: %s" % sku)
        if sku not in qty:
            order.append(sku)
            qty[sku] = 0
        qty[sku] += q
    return [(s, qty[s]) for s in order]


def build(order, catalog, seq=None, number=None):
    if not order.get("items"):
        raise InvalidOrder("order without items")
    customer = parse_customer(order["customer"])
    date = order.get("date", "2026-01-01")
    if number is None:
        number = (seq or Sequence()).next(int(date[:4]))
    inv = Invoice(number=number, customer=customer, issued=date, coupon=order.get("coupon"), notes=order.get("notes", ""))
    cpct = pricing.coupon_pct(inv.coupon)
    for sku, qty in merge_items(order["items"]):
        p = catalog.get(sku)
        line = Line(sku=p.sku, name=p.name, qty=qty, unit_price=p.price, tax_class=p.tax_class)
        line.net = to_money(p.price * qty)
        line.volume_discount = pricing.volume_discount(p, line)
        line.coupon_discount = pricing.coupon_discount(line, cpct)
        line.tax_rate, line.tax = tax.line_tax(customer, line)
        inv.lines.append(line)
    return inv
