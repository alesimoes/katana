package shop;

import java.util.Map;
import java.util.Optional;
import java.util.TreeMap;

/** Stock of items shared by many threads. One lock guards everything, so an order is taken whole or not at all. */
public final class Inventory {
    private final Object lock = new Object();
    private final TreeMap<String, Integer> stock = new TreeMap<>();

    public void add(String sku, int quantity) {
        check(sku, quantity);
        synchronized (lock) {
            stock.put(sku, Math.addExact(stock.getOrDefault(sku, 0), quantity));
        }
    }

    public Optional<Reservation> reserve(Map<String, Integer> wanted) {
        if (wanted == null || wanted.isEmpty()) throw new IllegalArgumentException("the order is empty");
        wanted.forEach(Inventory::check);
        Map<String, Integer> order = Map.copyOf(wanted);
        synchronized (lock) {
            for (Map.Entry<String, Integer> e : order.entrySet()) {
                if (stock.getOrDefault(e.getKey(), 0) < e.getValue()) return Optional.empty();
            }
            order.forEach((sku, n) -> stock.merge(sku, -n, Integer::sum));
        }
        return Optional.of(new Reservation(order));
    }

    public int available(String sku) {
        checkSku(sku);
        synchronized (lock) {
            return stock.getOrDefault(sku, 0);
        }
    }

    public Map<String, Integer> snapshot() {
        synchronized (lock) {
            TreeMap<String, Integer> copy = new TreeMap<>(stock);
            copy.values().removeIf(n -> n == 0);
            return copy;
        }
    }

    private static void checkSku(String sku) {
        if (sku == null || sku.isBlank()) throw new IllegalArgumentException("sku is blank");
    }

    private static void check(String sku, Integer quantity) {
        checkSku(sku);
        if (quantity == null || quantity < 1) throw new IllegalArgumentException("quantity must be at least 1: " + quantity);
    }

    /** Units taken from the stock; they go back on close() unless confirmed. */
    public final class Reservation implements AutoCloseable {
        private enum State { OPEN, CONFIRMED, CLOSED }

        private final Map<String, Integer> items;
        private State state = State.OPEN;

        private Reservation(Map<String, Integer> items) {
            this.items = items;
        }

        public Map<String, Integer> items() {
            return items;
        }

        public void confirm() {
            synchronized (lock) {
                if (state == State.CLOSED) throw new IllegalStateException("the reservation was closed");
                state = State.CONFIRMED;
            }
        }

        @Override
        public void close() {
            synchronized (lock) {
                if (state == State.OPEN) items.forEach((sku, n) -> stock.merge(sku, n, Math::addExact));
                state = State.CLOSED;
            }
        }
    }
}
