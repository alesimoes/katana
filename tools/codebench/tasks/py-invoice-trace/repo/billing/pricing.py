"""Discounts: volume tiers per product and coupons over the whole order (applied line by line)."""
from decimal import Decimal

from .errors import InvalidOrder
from .money import apply_rate, ZERO

COUPONS = {
    "WELCOME5": Decimal("5"),
    "SPRING12": Decimal("12.5"),
    "PARTNER15": Decimal("15"),
    "VIP17": Decimal("17.5"),
}


def tier_pct(product, qty):
    pct = Decimal(0)
    for min_qty, p in product.tiers:
        if qty >= min_qty:
            pct = p
    return pct


def volume_discount(product, line):
    pct = tier_pct(product, line.qty)
    return apply_rate(line.net, pct) if pct else ZERO


def coupon_pct(code):
    if not code:
        return Decimal(0)
    try:
        return COUPONS[code.strip().upper()]
    except KeyError:
        raise InvalidOrder("unknown coupon %s" % code)


def coupon_discount(line, pct):
    if not pct:
        return ZERO
    return apply_rate(line.net - line.volume_discount, pct)
