"""Tax rates per region and tax class (percent). Kept in code: finance changes them twice a year."""
from decimal import Decimal

from .errors import UnknownRegion

RATES = {
    "north": {"standard": Decimal("8.25"), "food": Decimal("2.5"), "books": Decimal("0"), "service": Decimal("6")},
    "south": {"standard": Decimal("7.5"), "food": Decimal("1.5"), "books": Decimal("0"), "service": Decimal("5")},
    "east": {"standard": Decimal("9.875"), "food": Decimal("3.125"), "books": Decimal("1"), "service": Decimal("7.25")},
    "west": {"standard": Decimal("6.35"), "food": Decimal("0"), "books": Decimal("0"), "service": Decimal("4.5")},
}

ALIASES = {"n": "north", "s": "south", "e": "east", "w": "west"}


def normalize(region):
    r = (region or "").strip().lower()
    r = ALIASES.get(r, r)
    if r not in RATES:
        raise UnknownRegion(region)
    return r


def rate(region, tax_class):
    table = RATES[normalize(region)]
    return table.get(tax_class, table["standard"])
