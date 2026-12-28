"""Monthly report."""
from .invoices import invoice_total


def month_total(orders):
    return sum(invoice_total(o) for o in orders)
