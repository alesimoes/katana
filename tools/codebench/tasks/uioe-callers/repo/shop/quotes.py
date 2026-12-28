"""Quotes sent before an order."""
from . import money


def quote_line(name, cents, partner):
    # partners get 8 percent; apply_discount rounds half up
    price = money.apply_discount(cents, 8 if partner else 0)
    return "%s: %s" % (name, money.format_cents(price))
