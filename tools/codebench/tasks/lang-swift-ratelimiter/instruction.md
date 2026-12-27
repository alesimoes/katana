Write `RateLimiter.swift` (Swift 6 language mode, standard library only, must also build on Linux) with a sliding-window rate limiter shared by many tasks:

- `actor RateLimiter` with `init(limit: Int, window: Duration)`. A limit below 1 or a window that is not positive throws `RateLimiterError.invalidConfiguration`.
- `func tryAcquire() -> Bool`: true, and the use is recorded, if fewer than `limit` uses happened in the last `window`.
- `func acquire() async throws`: waits until a use is allowed and records it. Waiting tasks are served in order of arrival, and a `tryAcquire()` never passes in front of a waiting task. If the task is cancelled, before or during the wait, it throws `CancellationError` promptly, uses nothing and does not block the tasks behind it.
- `func withPermit<T: Sendable>(_ body: @Sendable () async throws -> T) async throws -> T`: acquires, runs the body, returns or rethrows. The body may run at the same time as others.
- `var waiting: Int { get }`: how many tasks are waiting.

`RateLimiterError` is an `Error` and `Equatable`. No busy waiting, no blocked threads, no `@unchecked Sendable` or `nonisolated(unsafe)`, and it compiles without warnings.
