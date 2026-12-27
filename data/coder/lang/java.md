# Java
checked: OpenJDK 17.0.21 (examples compiled with -Xlint:all -Werror and run with -ea); lines marked 21 were not run, 2026-12-27

## card
- Look at the Java version of the project (maven.compiler.release, toolchain) before using records (16), sealed types (17), pattern switch and virtual threads (21).
- equals for objects (== compares references, also String and Integer); equals and hashCode together, or a record.
- try-with-resources for everything that closes; never swallow an exception; Optional only as a return type.
- Check: ./mvnw -q test or ./gradlew test (the wrapper of the project); one file: java X.java

## idioms
- record for data; List.of / Map.of / List.copyOf for immutable collections (they reject null); final fields.
- Streams for transformations (toList() since 16), plain loops for side effects.
- switch expressions with -> and no default over sealed types and enums, so that a new case fails to compile.
- java.time, never Date or Calendar. Path and Files, never File. StringBuilder in loops, text blocks for long text.
- Unchecked exceptions for bugs, checked or domain exceptions for what the caller can handle; always pass the cause.
- Generics: List<String>, never raw List; ? extends T to read, ? super T to write.

## mistakes
- Integer a == b works up to 127 and fails above: equals, or int.
- Unboxing null (int x = map.get(k)) throws NullPointerException: getOrDefault.
- Removing inside a for-each: ConcurrentModificationException. Use removeIf.
- Arrays.asList has fixed size; List.of is immutable; copy to new ArrayList<>(...) to change it.
- a - b in a comparator overflows: Integer.compare, Comparator.comparingInt(...).thenComparing(...).
- new BigDecimal(0.1) is not 0.1: new BigDecimal("0.1"); compare with compareTo.
- SQL by concatenation: PreparedStatement with ?.
- The public class name must equal the file name, and the package must equal the folder.
- getBytes() and readers: pass StandardCharsets.UTF_8 (the default is UTF-8 only since 18).

## memory
- Leaks are references kept alive: static maps, listeners never removed, ThreadLocal in pools (remove() in finally), non-static inner classes.
- Files.lines and Files.walk hold a file open: put them in try-with-resources.
- Out of memory: -Xmx, and -XX:+HeapDumpOnOutOfMemoryError to see what holds the memory.

## concurrency
- ExecutorService instead of new Thread; shut it down (since 19 it works in try-with-resources). 21: Executors.newVirtualThreadPerTaskExecutor() for blocking I/O, without pooling the threads.
- Future.get() to see the exception of a task. InterruptedException: restore with Thread.currentThread().interrupt() and stop.
- ConcurrentHashMap.merge / computeIfAbsent for atomic updates (get followed by put is a race). AtomicLong, LongAdder.
- volatile makes a write visible but i++ is still not atomic. wait() always in a while loop; prefer BlockingQueue and CountDownLatch.
- SimpleDateFormat is not thread safe; DateTimeFormatter is.

## check
- Maven: ./mvnw -q compile, ./mvnw -q test -Dtest=NAME ; Gradle: ./gradlew test --tests NAME ; use mvn or gradle only when there is no wrapper.
- without a build tool: javac -Xlint:all -d out $(find src -name '*.java') && java -ea -cp out pkg.Main
- one file: java X.java (since 11); assert needs -ea.
- install (Debian/Ubuntu): sudo apt install openjdk-21-jdk maven

## errors
- "cannot find symbol": read the symbol: and location: lines; missing import, a typo, or a class of a newer JDK.
- "package x does not exist": dependency missing in pom.xml / build.gradle, or javac without -cp.
- "unreported exception": handle it or declare throws. "incompatible types: possible lossy conversion": an explicit cast or the wider type.
- "class file has wrong version 65.0, should be 61.0": 61 is Java 17, 65 is Java 21; run and compile with the same JDK.
- Could not find or load main class: run from the root of the classpath with the full name (java -cp out pkg.Main).
- Stack trace: read the last "Caused by:" first.

## example
Records, a sealed type and grouping.
```java run
import java.util.List;
import java.util.Map;
import java.util.TreeMap;
import java.util.stream.Collectors;

public class Main {
    sealed interface Event permits Deposit, Withdrawal {}
    record Deposit(String account, long cents) implements Event {
        Deposit {
            if (cents <= 0) throw new IllegalArgumentException("cents must be positive: " + cents);
        }
    }
    record Withdrawal(String account, long cents) implements Event {}
    private record Move(String account, long cents) {}

    private static Move toMove(Event e) {
        if (e instanceof Deposit d) return new Move(d.account(), d.cents());
        if (e instanceof Withdrawal w) return new Move(w.account(), -w.cents());
        throw new IllegalStateException("unhandled event " + e);
    }

    static Map<String, Long> balances(List<Event> events) {
        return events.stream().map(Main::toMove)
                .collect(Collectors.groupingBy(Move::account, TreeMap::new, Collectors.summingLong(Move::cents)));
    }

    public static void main(String[] args) {
        Map<String, Long> b = balances(List.of(new Deposit("a", 500), new Withdrawal("a", 200), new Deposit("b", 1)));
        assert b.equals(Map.of("a", 300L, "b", 1L)) : b;
        boolean refused = false;
        try {
            new Deposit("a", 0);
        } catch (IllegalArgumentException e) {
            refused = true;
        }
        assert refused;
    }
}
```
Tasks in a pool, with the errors seen and the pool closed.
```java run
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

public class Main {
    static Map<String, Integer> count(List<String> lines) throws InterruptedException {
        Map<String, Integer> out = new ConcurrentHashMap<>();
        ExecutorService pool = Executors.newFixedThreadPool(4);
        try {
            List<Future<?>> running = new ArrayList<>();
            for (String line : lines) {
                running.add(pool.submit(() -> {
                    for (String w : line.split("\\s+")) out.merge(w, 1, Integer::sum);
                }));
            }
            for (Future<?> f : running) f.get();
        } catch (ExecutionException e) {
            throw new IllegalStateException("counting failed", e.getCause());
        } finally {
            pool.shutdownNow();
        }
        return out;
    }

    public static void main(String[] args) throws InterruptedException {
        assert count(List.of("a b a", "b c")).equals(Map.of("a", 2, "b", 2, "c", 1));
    }
}
```

## sources
https://docs.oracle.com/en/java/javase/21/docs/api/ https://dev.java/learn/ https://openjdk.org/jeps/444 https://openjdk.org/jeps/400 https://maven.apache.org/guides/
