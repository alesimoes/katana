struct Failure: Error { let what: String }
func check(_ ok: Bool, _ what: String) throws { if !ok { throw Failure(what: what) } }

actor Log {
    var items: [Int] = []
    func add(_ i: Int) { items.append(i) }
}

func untilWaiting(_ r: RateLimiter, _ n: Int) async throws {
    for _ in 0..<2000 {
        if await r.waiting == n { return }
        try await Task.sleep(for: .milliseconds(1))
    }
    throw Failure(what: "never had \(n) waiting")
}

@main
struct Driver {
    static func main() async throws {
        for (l, w) in [(0, Duration.seconds(1)), (1, .zero), (1, .seconds(-1))] {
            do {
                _ = try RateLimiter(limit: l, window: w)
                throw Failure(what: "accepted \(l) \(w)")
            } catch let e as RateLimiterError { try check(e == .invalidConfiguration, "error") }
        }
        let clock = ContinuousClock()

        let a = try RateLimiter(limit: 2, window: .milliseconds(400))
        let t0 = clock.now
        let r = [await a.tryAcquire(), await a.tryAcquire(), await a.tryAcquire()]
        try check(r == [true, true, false], "limit \(r)")
        try await a.acquire()
        try check(clock.now - t0 >= .milliseconds(395), "acquire did not wait")

        let b = try RateLimiter(limit: 1, window: .milliseconds(500))
        let log = Log()
        try await b.acquire()
        var tasks: [Task<Void, any Error>] = []
        for i in 0..<4 {
            tasks.append(Task { try await b.acquire(); await log.add(i) })
            try await untilWaiting(b, i + 1)
        }
        let passed = await b.tryAcquire()
        try check(!passed, "tryAcquire passed the queue")
        tasks[1].cancel()
        let t1 = clock.now
        do { try await tasks[1].value; throw Failure(what: "cancelled task got a permit") } catch is CancellationError {}
        try check(clock.now - t1 < .milliseconds(400), "slow cancellation")
        for i in [0, 2, 3] { try await tasks[i].value }
        let order = await log.items
        try check(order == [0, 2, 3], "order \(order)")
        let left = await b.waiting
        try check(left == 0, "left waiting")

        let c = try RateLimiter(limit: 1, window: .seconds(3600))
        let dead = Task {
            while !Task.isCancelled { await Task.yield() }
            try await c.acquire()
        }
        dead.cancel()
        do { try await dead.value; throw Failure(what: "a cancelled task acquired") } catch is CancellationError {}
        let free = await c.tryAcquire()
        try check(free, "the cancelled task used the permit")

        let d = try RateLimiter(limit: 50, window: .seconds(5))
        let sum = try await withThrowingTaskGroup(of: Int.self) { g in
            for i in 0..<50 { g.addTask { try await d.withPermit { try await Task.sleep(for: .milliseconds(50)); return i } } }
            var s = 0
            for try await v in g { s += v }
            return s
        }
        try check(sum == 1225, "sum")
        print("ok")
    }
}
