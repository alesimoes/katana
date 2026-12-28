import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;
import shop.Inventory;

public class Driver {
    static void check(boolean ok, String what) {
        if (!ok) throw new AssertionError(what);
    }

    static void fails(Class<? extends Exception> type, Runnable r, String what) {
        try {
            r.run();
        } catch (Exception e) {
            check(type.isInstance(e), what + ": " + e);
            return;
        }
        throw new AssertionError(what + ": nothing thrown");
    }

    public static void main(String[] args) throws Exception {
        Inventory inv = new Inventory();
        inv.add("b", 5);
        inv.add("a", 2);
        check(inv.reserve(Map.of("a", 1, "b", 6)).isEmpty() && inv.available("a") == 2, "all or nothing");
        check(inv.reserve(Map.of("zz", 1)).isEmpty() && inv.available("zz") == 0, "unknown item");
        Map<String, Integer> order = new HashMap<>(Map.of("a", 2, "b", 1));
        Inventory.Reservation r = inv.reserve(order).orElseThrow();
        order.clear();
        check(r.items().equals(Map.of("a", 2, "b", 1)), "items is a copy");
        fails(UnsupportedOperationException.class, () -> r.items().put("x", 1), "items is immutable");
        check(inv.snapshot().toString().equals("{b=4}"), "snapshot " + inv.snapshot());
        r.close();
        r.close();
        check(inv.snapshot().toString().equals("{a=2, b=5}"), "returned once " + inv.snapshot());
        fails(IllegalStateException.class, r::confirm, "confirm after close");
        try (Inventory.Reservation c = inv.reserve(Map.of("b", 5)).orElseThrow()) {
            c.confirm();
        }
        check(inv.available("b") == 0, "confirmed");
        fails(IllegalArgumentException.class, () -> inv.add(" ", 1), "blank");
        fails(IllegalArgumentException.class, () -> inv.add(null, 1), "null");
        fails(IllegalArgumentException.class, () -> inv.add("a", 0), "zero");
        fails(IllegalArgumentException.class, () -> inv.reserve(Map.of()), "empty order");
        fails(IllegalArgumentException.class, () -> inv.reserve(Map.of("a", -1)), "negative order");
        inv.add("max", Integer.MAX_VALUE);
        fails(ArithmeticException.class, () -> inv.add("max", 1), "overflow");
        check(inv.available("max") == Integer.MAX_VALUE, "overflow changed the stock");

        Inventory s = new Inventory();
        s.add("x", 1000);
        s.add("y", 1000);
        AtomicInteger sold = new AtomicInteger();
        ExecutorService pool = Executors.newFixedThreadPool(8);
        List<Future<?>> all = new ArrayList<>();
        for (int t = 0; t < 8; t++) {
            final int id = t;
            all.add(pool.submit(() -> {
                for (int i = 0; i < 3000; i++) {
                    Optional<Inventory.Reservation> o = s.reserve(id % 2 == 0 ? Map.of("x", 1, "y", 1) : Map.of("y", 1, "x", 1));
                    if (o.isEmpty()) continue;
                    if (i % 10 == 0) { o.get().confirm(); sold.incrementAndGet(); }
                    o.get().close();
                    o.get().close();
                    Map<String, Integer> now = s.snapshot();
                    check(now.getOrDefault("x", 0).equals(now.getOrDefault("y", 0)), "half an order seen " + now);
                }
            }));
        }
        for (Future<?> f : all) f.get(60, TimeUnit.SECONDS);
        pool.shutdown();
        check(s.available("x") == 1000 - sold.get() && s.available("y") == 1000 - sold.get(), "units lost: " + s.snapshot() + " sold " + sold);
        System.out.println("ok");
    }
}
