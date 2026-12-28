"""Vouchers have their own rule and do not touch money.py."""


class Voucher:
    def __init__(self, cents):
        self.cents = cents

    def apply_discount(self, total):
        return max(0, total - self.cents)


def redeem(voucher, total):
    return voucher.apply_discount(total)
