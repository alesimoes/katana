-- SQLite. Money in cents. Dates are ISO text (YYYY-MM-DD HH:MM:SS), UTC.
CREATE TABLE customer (
  id      INTEGER PRIMARY KEY,
  name    TEXT NOT NULL,
  referrer_id INTEGER REFERENCES customer(id)      -- who brought this customer, may be NULL
);
CREATE TABLE orders (
  id          INTEGER PRIMARY KEY,
  customer_id INTEGER NOT NULL REFERENCES customer(id),
  created_at  TEXT NOT NULL,
  status      TEXT NOT NULL CHECK (status IN ('open', 'paid', 'cancelled'))
);
CREATE TABLE order_item (
  order_id   INTEGER NOT NULL REFERENCES orders(id),
  product    TEXT NOT NULL,
  quantity   INTEGER NOT NULL,
  unit_cents INTEGER NOT NULL
);
CREATE TABLE payment (                              -- an order may be paid in parts
  id       INTEGER PRIMARY KEY,
  order_id INTEGER NOT NULL REFERENCES orders(id),
  cents    INTEGER NOT NULL
);
