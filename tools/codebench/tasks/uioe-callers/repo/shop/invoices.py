"""Invoices from closed orders."""
from .money import apply_discount as discounted, format_cents


def invoice_total(order):
    return discounted(order["cents"], order.get("percent", 0))


def invoice_text(order):
    return "Invoice %s: %s" % (order["id"], format_cents(invoice_total(order)))
