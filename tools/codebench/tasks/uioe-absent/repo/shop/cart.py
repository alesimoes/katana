"""Shopping cart."""
from .money import apply_discount, format_cents


class Cart:
    def __init__(self):
        self.lines = []

    def add(self, sku, cents, count=1):
        self.lines.append((sku, cents, count))

    def total(self, percent=0):
        full = sum(c * n for _, c, n in self.lines)
        return apply_discount(full, percent)

    def text(self):
        return format_cents(self.total())
