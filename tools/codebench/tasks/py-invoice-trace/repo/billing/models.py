from dataclasses import dataclass, field
from decimal import Decimal
from typing import List, Optional

from .money import ZERO


@dataclass
class Product:
    sku: str
    name: str
    price: Decimal
    tax_class: str = "standard"
    tiers: list = field(default_factory=list)          # [(min_qty, pct)], ascending


@dataclass
class Customer:
    id: str
    name: str
    region: str
    exempt: bool = False
    email: str = ""


@dataclass
class Line:
    sku: str
    name: str
    qty: int
    unit_price: Decimal
    tax_class: str
    net: Decimal = ZERO
    volume_discount: Decimal = ZERO
    coupon_discount: Decimal = ZERO
    tax: Decimal = ZERO
    tax_rate: Decimal = ZERO

    @property
    def taxable(self):
        return self.net - self.volume_discount - self.coupon_discount

    @property
    def total(self):
        return self.taxable + self.tax


@dataclass
class Invoice:
    number: str
    customer: Customer
    issued: str
    lines: List[Line] = field(default_factory=list)
    coupon: Optional[str] = None
    notes: str = ""

    @property
    def subtotal(self):
        return sum((l.net for l in self.lines), ZERO)

    @property
    def discounts(self):
        return sum((l.volume_discount + l.coupon_discount for l in self.lines), ZERO)

    @property
    def tax(self):
        return sum((l.tax for l in self.lines), ZERO)

    @property
    def total(self):
        return sum((l.total for l in self.lines), ZERO)
