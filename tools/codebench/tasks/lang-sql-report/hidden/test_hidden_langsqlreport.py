import os
import sqlite3
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCHEMA = """
CREATE TABLE customer (id INTEGER PRIMARY KEY, name TEXT NOT NULL, referrer_id INTEGER REFERENCES customer(id));
CREATE TABLE orders (id INTEGER PRIMARY KEY, customer_id INTEGER NOT NULL REFERENCES customer(id), created_at TEXT NOT NULL,
  status TEXT NOT NULL CHECK (status IN ('open', 'paid', 'cancelled')));
CREATE TABLE order_item (order_id INTEGER NOT NULL REFERENCES orders(id), product TEXT NOT NULL, quantity INTEGER NOT NULL, unit_cents INTEGER NOT NULL);
CREATE TABLE payment (id INTEGER PRIMARY KEY, order_id INTEGER NOT NULL REFERENCES orders(id), cents INTEGER NOT NULL);
"""
COLS = ["customer_id", "name", "orders_2026", "ordered_cents", "paid_cents", "last_order_id", "top_product", "referred"]


class T(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.db.executescript(SCHEMA)

    def tearDown(self):
        self.db.close()

    def report(self):
        with open(os.path.join(HERE, "report.sql"), encoding="utf-8") as f:
            sql = f.read()
        before = self.db.total_changes
        cur = self.db.execute(sql)
        self.assertEqual([c[0] for c in cur.description], COLS)
        rows = cur.fetchall()
        self.assertEqual(self.db.total_changes, before)
        return rows

    def test_empty(self):
        self.assertEqual(self.report(), [])

    def test_report(self):
        self.db.executescript("""
INSERT INTO customer VALUES (1, 'ana', NULL), (2, 'bia', 1), (3, 'caio', NULL), (4, 'duda', 2), (5, 'edu', 5);
INSERT INTO orders VALUES (1, 1, '2026-01-01 00:00:00', 'paid'), (2, 1, '2026-12-31 23:59:59', 'open'), (3, 1, '2025-12-31 23:59:59', 'paid'),
  (4, 1, '2026-05-05 10:00:00', 'cancelled'), (5, 2, '2027-01-01 00:00:00', 'open'), (6, 2, '2026-02-02 08:00:00', 'open'),
  (7, 4, '2026-03-03 09:00:00', 'cancelled'), (8, 4, '2026-03-03 09:00:00', 'cancelled'), (9, 5, '2026-03-04 09:00:00', 'paid');
INSERT INTO order_item VALUES (1, 'pen', 2, 100), (1, 'ink', 1, 500), (2, 'ink', 1, 500), (3, 'desk', 9, 9000), (4, 'desk', 9, 9000), (5, 'desk', 1, 1), (7, 'pen', 1, 100);
INSERT INTO payment (order_id, cents) VALUES (1, 300), (1, 400), (2, 50), (3, 81000), (9, 10);
""")
        self.assertEqual(self.report(), [
            (1, "ana", 2, 1200, 750, 2, "ink", 1),
            (2, "bia", 1, 0, 0, 5, None, 1),
            (3, "caio", 0, 0, 0, None, None, 0),
            (4, "duda", 0, 0, 0, 8, None, 0),
            (5, "edu", 1, 0, 10, 9, None, 0),
        ])

    def test_fast(self):
        self.db.executemany("INSERT INTO customer VALUES (?, 'c', NULL)", ((i,) for i in range(2000)))
        self.db.executemany("INSERT INTO orders VALUES (?, ?, '2026-06-01 00:00:00', 'paid')", ((i, i % 2000) for i in range(20000)))
        self.db.executemany("INSERT INTO order_item VALUES (?, ?, 1, 10)", ((i, "p%d" % (i % 7)) for i in range(20000)))
        self.db.executemany("INSERT INTO payment (order_id, cents) VALUES (?, 10)", ((i,) for i in range(20000)))
        t = time.process_time()
        rows = self.report()
        self.assertLess(time.process_time() - t, 5)
        self.assertEqual((len(rows), rows[0][:6]), (2000, (0, "c", 10, 100, 100, 18000)))


if __name__ == "__main__":
    unittest.main()
