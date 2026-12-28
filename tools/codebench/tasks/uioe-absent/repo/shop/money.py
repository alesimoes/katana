"""Amounts in cents."""


def round_half_up(value):
    return int(value * 2 + 1) // 2


def apply_discount(cents, percent):
    """cents after a discount in percent"""
    return round_half_up(cents * (100 - percent) / 100)


def format_cents(cents):
    return "%d.%02d" % divmod(cents, 100)
