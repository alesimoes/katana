WITH valid AS (
  SELECT id, customer_id
  FROM orders
  WHERE status <> 'cancelled' AND created_at >= '2026-01-01' AND created_at < '2027-01-01'
),
-- one row per order before joining: items and payments would multiply each other
items AS (
  SELECT order_id, SUM(quantity * unit_cents) AS cents FROM order_item GROUP BY order_id
),
paid AS (
  SELECT order_id, SUM(cents) AS cents FROM payment GROUP BY order_id
),
totals AS (
  SELECT v.customer_id, COUNT(*) AS n, COALESCE(SUM(i.cents), 0) AS ordered, COALESCE(SUM(p.cents), 0) AS paid
  FROM valid AS v
  LEFT JOIN items AS i ON i.order_id = v.id
  LEFT JOIN paid AS p ON p.order_id = v.id
  GROUP BY v.customer_id
),
latest AS (
  SELECT customer_id, id, ROW_NUMBER() OVER (PARTITION BY customer_id ORDER BY created_at DESC, id DESC) AS rn
  FROM orders
),
products AS (
  SELECT v.customer_id, oi.product,
         ROW_NUMBER() OVER (PARTITION BY v.customer_id ORDER BY SUM(oi.quantity) DESC, oi.product) AS rn
  FROM valid AS v
  JOIN order_item AS oi ON oi.order_id = v.id
  GROUP BY v.customer_id, oi.product
)
SELECT c.id AS customer_id,
       c.name,
       COALESCE(t.n, 0) AS orders_2026,
       COALESCE(t.ordered, 0) AS ordered_cents,
       COALESCE(t.paid, 0) AS paid_cents,
       l.id AS last_order_id,
       pr.product AS top_product,
       c.id IN (SELECT referrer_id FROM customer WHERE referrer_id IS NOT NULL AND referrer_id <> id) AS referred
FROM customer AS c
LEFT JOIN totals AS t ON t.customer_id = c.id
LEFT JOIN latest AS l ON l.customer_id = c.id AND l.rn = 1
LEFT JOIN products AS pr ON pr.customer_id = c.id AND pr.rn = 1
ORDER BY ordered_cents DESC, customer_id;
