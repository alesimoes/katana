# SQL
checked: SQLite 3.46.1 through Python (examples run); PostgreSQL and MySQL lines were not run, 2026-12-27

## card
- Find the database first (connection string, migrations, driver): syntax differs between PostgreSQL, MySQL and SQLite.
- Values go as parameters ($1, ?, :name), never glued into the text. Table and column names from outside go through a fixed list.
- NULL: IS NULL, never = NULL; NOT IN with a NULL inside returns nothing, use NOT EXISTS. UPDATE and DELETE always with WHERE, inside a transaction.
- Check: run it on a copy or inside BEGIN ... ROLLBACK, and read EXPLAIN before calling it fast.

## idioms
- Name the columns (no SELECT * in code), explicit JOIN ... ON, CTEs (WITH) for steps, table aliases with meaning.
- Constraints in the schema: PRIMARY KEY, NOT NULL, UNIQUE, CHECK, FOREIGN KEY ... ON DELETE. Money in NUMERIC or integer cents. PostgreSQL: timestamptz, text, bigint GENERATED ALWAYS AS IDENTITY.
- Window functions for "latest per group", running totals and ranking.
- Upsert: INSERT ... ON CONFLICT (k) DO UPDATE SET v = excluded.v (PostgreSQL, SQLite); ON DUPLICATE KEY UPDATE (MySQL).
- Page by key (WHERE id > :last ORDER BY id LIMIT 50), not by a large OFFSET.
- Schema changes only through the migration tool of the project, a new file each time.

## mistakes
- A condition on the right table in WHERE turns a LEFT JOIN into an inner join: put it in ON.
- COUNT(column) ignores NULL; COUNT(*) counts rows. SUM of no rows is NULL: COALESCE(SUM(x), 0).
- Joining two one-to-many tables multiplies rows and doubles the sums: aggregate each one first.
- Without ORDER BY there is no order; add a unique column to break ties when paging.
- BETWEEN with timestamps loses the last day: ts >= :a AND ts < :b.
- SQLite does not enforce foreign keys until PRAGMA foreign_keys = ON, on every connection.
- Integer division: 1 / 2 is 0 in PostgreSQL and SQLite: 1.0 * a / b, with NULLIF(b, 0).
- MySQL compares text without case by default; PostgreSQL uses ILIKE or lower().

## memory
- Read large results with a cursor or in pages. Batch inserts: many rows per INSERT, or COPY in PostgreSQL, in one transaction.
- Indexes: columns of WHERE and JOIN, equality first, then the range. A function on the column (lower(x)) needs an index on the expression. Each index costs on every write.
- One query per item of a list (N + 1): join, or WHERE id = ANY($1).

## concurrency
- Short transactions; no network call or user wait inside. Lock rows always in the same order.
- Read then write is a race: UPDATE t SET n = n - 1 WHERE id = :id AND n > 0 and check the affected rows, or SELECT ... FOR UPDATE.
- SERIALIZABLE and deadlocks: the application must retry the whole transaction (40001, 40P01 in PostgreSQL).
- Queue in a table: FOR UPDATE SKIP LOCKED. SQLite: one writer; PRAGMA journal_mode = WAL and a busy_timeout.
- PostgreSQL: CREATE INDEX CONCURRENTLY on a live table (outside a transaction).

## check
- SQLite: sqlite3 :memory: < schema.sql ; without the program: python3 -c "import sqlite3,sys; sqlite3.connect(':memory:').executescript(open(sys.argv[1]).read())" schema.sql
- PostgreSQL: psql -X -v ON_ERROR_STOP=1 -d DB -f x.sql ; MySQL: mysql DB < x.sql
- plan: EXPLAIN QUERY PLAN (SQLite), EXPLAIN (ANALYZE, BUFFERS) (PostgreSQL; it runs the query, so writes go in BEGIN ... ROLLBACK)
- install (Debian/Ubuntu): sudo apt install sqlite3 postgresql-client

## errors
- PostgreSQL shows LINE n and a ^ under the token; the mistake is usually just before it.
- "column must appear in the GROUP BY clause": group by it or aggregate it.
- "relation does not exist": wrong schema or database, or a name created with "Upper" quotes.
- "current transaction is aborted": an earlier statement failed; ROLLBACK and look at that one.
- "violates foreign key constraint": insert the parent first, or decide what ON DELETE does.

## example
Schema with constraints, upsert, NOT EXISTS and latest per group.
```sql run
PRAGMA foreign_keys = ON;
CREATE TABLE customer (
  id   INTEGER PRIMARY KEY,
  name TEXT NOT NULL UNIQUE
);
CREATE TABLE purchase (
  id          INTEGER PRIMARY KEY,
  customer_id INTEGER NOT NULL REFERENCES customer(id) ON DELETE CASCADE,
  cents       INTEGER NOT NULL CHECK (cents > 0),
  bought_at   TEXT NOT NULL
);
CREATE INDEX purchase_customer_time ON purchase (customer_id, bought_at);
INSERT INTO customer (id, name) VALUES (1, 'ana'), (2, 'bia'), (3, 'caio');
INSERT INTO purchase (customer_id, cents, bought_at) VALUES
  (1, 500, '2026-01-01'), (1, 700, '2026-02-01'), (2, 300, '2026-01-15');
INSERT INTO customer (id, name) VALUES (3, 'caio lima')
  ON CONFLICT (id) DO UPDATE SET name = excluded.name;
CREATE TABLE expect (what TEXT NOT NULL, ok INTEGER NOT NULL CHECK (ok));

-- latest purchase of each customer
WITH ranked AS (
  SELECT customer_id, cents,
         ROW_NUMBER() OVER (PARTITION BY customer_id ORDER BY bought_at DESC, id DESC) AS rn
  FROM purchase
)
INSERT INTO expect
SELECT 'latest', (SELECT cents FROM ranked WHERE rn = 1 AND customer_id = 1) = 700;

-- customers without a purchase
INSERT INTO expect
SELECT 'no purchase', group_concat(c.name) = 'caio lima'
FROM customer AS c
WHERE NOT EXISTS (SELECT 1 FROM purchase AS p WHERE p.customer_id = c.id);

-- every customer, with zero when there is nothing
INSERT INTO expect
SELECT 'total', t.total = 0
FROM (
  SELECT c.id, COALESCE(SUM(p.cents), 0) AS total
  FROM customer AS c LEFT JOIN purchase AS p ON p.customer_id = c.id
  GROUP BY c.id
) AS t
WHERE t.id = 3;
```

## sources
https://www.postgresql.org/docs/current/ https://www.sqlite.org/lang.html https://www.sqlite.org/foreignkeys.html https://dev.mysql.com/doc/refman/8.4/en/
