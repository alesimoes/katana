Write the class `shop.Inventory` for Java 17 in `src/shop/Inventory.java`, standard library only. It is used by many threads at once.

- `void add(String sku, int quantity)` adds units.
- `Optional<Reservation> reserve(Map<String, Integer> wanted)` takes all the units of the order or none: if any item is missing or short the result is empty and nothing changes. No thread may ever see half of an order taken.
- `Reservation` is a nested public type, `Inventory.Reservation`, that implements `AutoCloseable` with a `close()` that declares no checked exception. `Map<String, Integer> items()` returns an immutable copy of the order, `void confirm()` makes it final, and `close()` gives the units back if it was not confirmed. `close()` may be called more than once and from any thread: the units come back only once. `confirm()` after `close()` throws `IllegalStateException`.
- `int available(String sku)`: 0 for an unknown item. `Map<String, Integer> snapshot()`: a consistent copy, sorted by item, without items at zero.
- Null or blank `sku`, quantities below 1 and an empty order throw `IllegalArgumentException`; adding above `Integer.MAX_VALUE` throws `ArithmeticException` and changes nothing.
- It must compile with `javac -Xlint:all -Werror`, and must never deadlock.
