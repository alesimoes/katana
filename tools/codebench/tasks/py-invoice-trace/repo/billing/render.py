"""Text rendering of an invoice (what goes to the PDF service and to the e-mail body)."""
from .money import fmt

WIDTH = 72


def render(inv):
    out = []
    out.append("INVOICE %s".ljust(WIDTH - 12) % inv.number + inv.issued.rjust(12))
    out.append("Bill to: %s (%s) - region %s%s" % (inv.customer.name, inv.customer.id, inv.customer.region,
                                                  ", tax exempt" if inv.customer.exempt else ""))
    out.append("-" * WIDTH)
    out.append("%-10s %-24s %5s %10s %10s %8s" % ("SKU", "Item", "Qty", "Unit", "Net", "Tax"))
    for l in inv.lines:
        out.append("%-10s %-24s %5d %10s %10s %8s" % (l.sku, l.name[:24], l.qty, fmt(l.unit_price), fmt(l.net), fmt(l.tax)))
        if l.volume_discount:
            out.append("%-10s %-24s %27s" % ("", "  volume discount", fmt(-l.volume_discount)))
        if l.coupon_discount:
            out.append("%-10s %-24s %27s" % ("", "  coupon " + (inv.coupon or ""), fmt(-l.coupon_discount)))
    out.append("-" * WIDTH)
    for label, value in (("Subtotal", inv.subtotal), ("Discounts", -inv.discounts), ("Tax", inv.tax), ("TOTAL", inv.total)):
        out.append("%s%s" % (label.rjust(WIDTH - 14), fmt(value).rjust(14)))
    if inv.notes:
        out.append("")
        out.append("Notes: " + inv.notes)
    return "\n".join(out) + "\n"
