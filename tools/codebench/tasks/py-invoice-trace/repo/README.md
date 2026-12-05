# billing

Invoicing for the Lumen Supply back office. Python 3, standard library only.

    python3 -m billing build data/orders/sample.json
    python3 -m billing reconcile ledger.txt inv1.json inv2.json
    python3 -m unittest discover -s tests -t .

Modules: `catalog` (products and volume tiers), `pricing` (volume discounts and coupons), `regions` and `tax`
(tax rates and line taxes), `invoice` (builds an invoice from an order), `render`, `storage`, `numbering`,
`reconcile` (nightly comparison with the ledger), `money` (amounts and rounding), `cli`.
Rounding policy: every discount and tax is rounded to the cent half up, line by line.
