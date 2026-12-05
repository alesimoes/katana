"""Hourly aggregates per device."""
from collections import defaultdict
from decimal import Decimal

from .timeutil import hour_bucket


class Hourly:
    def __init__(self):
        self.count = defaultdict(int)
        self.total = defaultdict(Decimal)

    def add(self, device, utc, value):
        k = (hour_bucket(utc), device)
        self.count[k] += 1
        self.total[k] += value

    def rows(self, decimals=3):
        q = Decimal(1).scaleb(-decimals)
        for k in sorted(self.count):
            yield [k[0], k[1], str(self.count[k]), str(self.total[k].quantize(q))]
