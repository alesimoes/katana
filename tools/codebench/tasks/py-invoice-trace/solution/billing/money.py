"""Money helpers. Every amount in the system is a Decimal with two places (cents).

Company policy (finance handbook, section 3.2): every derived amount (discounts, taxes) is rounded to the cent
with ROUND_HALF_UP, line by line, before anything is added up.
"""
from decimal import Decimal, ROUND_HALF_UP, InvalidOperation

CENT = Decimal("0.01")
ZERO = Decimal("0.00")


def to_money(value):
    """str, int or Decimal -> Decimal with two places (half up). Floats are refused on purpose."""
    if isinstance(value, float):
        raise TypeError("floats are not money: pass a str or a Decimal")
    try:
        d = Decimal(value)
    except (InvalidOperation, TypeError):
        raise ValueError("not an amount: %r" % (value,))
    return d.quantize(CENT, rounding=ROUND_HALF_UP)


def parse_rate(value):
    """percentage like "7.5" or Decimal -> Decimal (no rounding)"""
    if isinstance(value, float):
        value = repr(value)
    return Decimal(str(value))


def apply_rate(amount, pct):
    """pct percent of amount, rounded to the cent (half up, as the policy says)"""
    return (to_money(amount) * parse_rate(pct) / Decimal(100)).quantize(CENT, rounding=ROUND_HALF_UP)


def split(amount, parts):
    """splits amount in `parts` cents-exact pieces; the first pieces get the leftover cents"""
    amount = to_money(amount)
    if parts <= 0:
        raise ValueError("parts must be positive")
    cents = int(amount * 100)
    base, extra = divmod(cents, parts)
    return [Decimal(base + (1 if i < extra else 0)) / 100 for i in range(parts)]


def fmt(amount, symbol="$"):
    """1234.5 -> "$1,234.50"; negatives as "-$12.00" """
    amount = to_money(amount)
    sign = "-" if amount < 0 else ""
    whole, frac = ("%.2f" % abs(amount)).split(".")
    groups = []
    while len(whole) > 3:
        groups.insert(0, whole[-3:])
        whole = whole[:-3]
    groups.insert(0, whole)
    return "%s%s%s.%s" % (sign, symbol, ",".join(groups), frac)


def total(amounts):
    s = ZERO
    for a in amounts:
        s += to_money(a)
    return s
