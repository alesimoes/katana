"""Taxes, line by line, on the amount after discounts."""
from . import regions
from .money import apply_rate, ZERO


def line_tax(customer, line):
    if customer.exempt:
        return ZERO, ZERO
    r = regions.rate(customer.region, line.tax_class)
    return r, apply_rate(line.taxable, r)
