enum RateLimiterError: Error, Equatable {
    case invalidConfiguration
}

/// Allows at most `limit` uses in any `window` of time; waiting tasks are served in order.
actor RateLimiter {
    private struct Waiter {
        let id: Int
        let continuation: CheckedContinuation<Void, any Error>
    }

    private let limit: Int
    private let window: Duration
    private let clock = ContinuousClock()
    private var uses: [ContinuousClock.Instant] = []
    private var waiters: [Waiter] = []
    private var nextID = 0
    private var timer: Task<Void, Never>?

    init(limit: Int, window: Duration) throws {
        guard limit >= 1, window > .zero else { throw RateLimiterError.invalidConfiguration }
        self.limit = limit
        self.window = window
    }

    deinit { timer?.cancel() }

    var waiting: Int { waiters.count }

    func tryAcquire() -> Bool {
        guard waiters.isEmpty else { return false }
        return record()
    }

    func acquire() async throws {
        try Task.checkCancellation()
        if tryAcquire() { return }
        let id = nextID
        nextID += 1
        try await withTaskCancellationHandler {
            try await withCheckedThrowingContinuation { (continuation: CheckedContinuation<Void, any Error>) in
                // cancelled between the check above and here: the handler may already have run
                if Task.isCancelled {
                    continuation.resume(throwing: CancellationError())
                    return
                }
                waiters.append(Waiter(id: id, continuation: continuation))
                schedule()
            }
        } onCancel: {
            Task { await self.cancel(id) }
        }
    }

    func withPermit<T: Sendable>(_ body: @Sendable () async throws -> T) async throws -> T {
        try await acquire()
        return try await body()
    }

    private func record() -> Bool {
        let now = clock.now
        uses.removeAll { now - $0 >= window }
        guard uses.count < limit else { return false }
        uses.append(now)
        return true
    }

    private func cancel(_ id: Int) {
        guard let i = waiters.firstIndex(where: { $0.id == id }) else { return }
        waiters.remove(at: i).continuation.resume(throwing: CancellationError())
    }

    private func schedule() {
        guard timer == nil, !waiters.isEmpty, let oldest = uses.first else { return }
        let deadline = oldest + window
        timer = Task { [weak self, clock] in
            try? await clock.sleep(until: deadline)
            await self?.serve()
        }
    }

    private func serve() {
        timer = nil
        while !waiters.isEmpty, record() {
            waiters.removeFirst().continuation.resume()
        }
        schedule()
    }
}
