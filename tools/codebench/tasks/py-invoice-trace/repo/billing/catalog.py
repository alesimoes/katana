"""Product catalog, loaded from a CSV: sku,name,price,tax_class,tiers (tiers like "10:5;50:8")."""
import csv
import io

from .errors import UnknownProduct
from .models import Product
from .money import to_money, parse_rate


def parse_tiers(text):
    tiers = []
    text = (text or "").strip()
    if not text:
        return tiers
    for part in text.split(";"):
        q, p = part.split(":")
        tiers.append((int(q), parse_rate(p)))
    tiers.sort()
    return tiers


class Catalog:
    def __init__(self, products=()):
        self._by_sku = {}
        for p in products:
            self.add(p)

    def add(self, product):
        self._by_sku[product.sku.upper()] = product

    def get(self, sku):
        try:
            return self._by_sku[sku.upper()]
        except KeyError:
            raise UnknownProduct(sku)

    def __contains__(self, sku):
        return sku.upper() in self._by_sku

    def __len__(self):
        return len(self._by_sku)

    def skus(self):
        return sorted(self._by_sku)

    @classmethod
    def from_csv(cls, text):
        cat = cls()
        for row in csv.DictReader(io.StringIO(text)):
            cat.add(Product(sku=row["sku"].strip(), name=row["name"].strip(), price=to_money(row["price"].strip()),
                            tax_class=(row.get("tax_class") or "standard").strip(), tiers=parse_tiers(row.get("tiers"))))
        return cat

    @classmethod
    def load(cls, path):
        with open(path, encoding="utf-8") as f:
            return cls.from_csv(f.read())
