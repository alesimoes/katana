# Swift
checked: Swift 6.4.3 on Linux (examples compiled in Swift 6 language mode with warnings as errors and run), 2026-12-27

## card
- struct and enum first, class only for identity; let by default; guard let for early exit; no ! and no try! outside tests.
- [weak self] in closures that are stored or outlive the call.
- Swift 6: data crossing tasks must be Sendable; shared mutable state goes in an actor; UI code is @MainActor. Do not silence with @unchecked Sendable or nonisolated(unsafe).
- Check: swift build, swift test; one file: swiftc -typecheck x.swift

## idioms
- enum with associated values for states; exhaustive switch without default. Codable for JSON.
- throws with an error enum; Result only to store an outcome. defer for cleanup.
- if let x { } (short form), if and switch as expressions (5.9), some P for one hidden type, any P for a stored mix.
- Protocol with default methods in an extension instead of a base class. private by default; public only in libraries.
- Tests: Swift Testing (import Testing, @Test, #expect) in new packages, XCTest where the project has it.
- On Linux: URLSession needs import FoundationNetworking; UIKit, SwiftUI and Combine do not exist.

## mistakes
- String has no integer index: s.first, s.prefix(3), s.index(s.startIndex, offsetBy: n), or Array(s).
- array[i] out of range crashes: check indices.contains(i). dictionary[k] is optional: dictionary[k, default: 0] += 1.
- Structs are copied: changing the copy does not change the array element; use items[i].name = x.
- try? hides the reason of the failure: do/catch when it matters.
- Int and Double do not mix: Double(n) * 0.5. Overflow crashes: &+ or addingReportingOverflow.
- DispatchQueue inside async code: use await, Task and actors.
- Changing a struct inside its method needs mutating.

## memory
- Reference counting, no garbage collector: two objects with strong references to each other never go away. Delegates and parents are weak.
- unowned only when the other object certainly lives longer; otherwise it crashes.
- [weak self] then guard let self else { return }. Tasks stored in self also keep self alive until they end.

## concurrency
- async let for a fixed number of parallel calls; withThrowingTaskGroup for a list; both cancel and wait for the children.
- After every await inside an actor the state may have changed: check it again (reentrancy).
- Cancellation is cooperative: try Task.checkCancellation() in loops; Task.sleep throws when cancelled.
- withCheckedContinuation must be resumed exactly once on every path.
- Never block with a semaphore inside async code.

## check
- swift build ; swift test --filter NAME ; swift run ; new package: swift package init --type executable
- one file: swiftc -typecheck x.swift ; swiftc -swift-version 6 x.swift -o x && ./x
- data races at run time: swift test --sanitize=thread
- Apple apps: xcodebuild -scheme NAME build (only on macOS)
- install: https://www.swift.org/install/ (swiftly, no root)

## errors
- "value of optional type 'T?' must be unwrapped": guard let, if let or ??.
- "sending 'x' risks causing data races", "non-Sendable type": make it a struct, an actor, or keep it in one isolation domain.
- "sending 'group' risks causing data races" on group.reduce: collect with for await v in group.
- "actor-isolated property can not be referenced from a nonisolated context": await the access, or move the code into the actor.
- "cannot find 'X' in scope": missing import, or a file outside the target folder (Sources/TARGET).
- "the compiler is unable to type-check this expression in reasonable time": split it and annotate the types.
- "escaping closure captures mutating 'self' parameter": copy the value first, or use a class or an actor.

## example
An actor cache, typed errors and a task group.
```swift run
enum ParseError: Error, Equatable {
    case missingSeparator(line: Int)
    case badNumber(line: Int, text: String)
}

func totals(_ text: String) throws -> [String: Int] {
    var out: [String: Int] = [:]
    for (i, line) in text.split(separator: "\n", omittingEmptySubsequences: false).enumerated() {
        if line.allSatisfy(\.isWhitespace) { continue }
        guard let sep = line.firstIndex(of: "=") else { throw ParseError.missingSeparator(line: i + 1) }
        let name = String(line[..<sep])
        let text = String(line[line.index(after: sep)...])
        guard let value = Int(text) else { throw ParseError.badNumber(line: i + 1, text: text) }
        out[name, default: 0] += value
    }
    return out
}

actor Cache {
    private var values: [Int: Int] = [:]
    private(set) var misses = 0

    func square(_ n: Int) -> Int {
        if let v = values[n] { return v }
        misses += 1
        values[n] = n * n
        return n * n
    }
}

@main
struct Main {
    static func main() async throws {
        let sums = try totals("a=1\n\nb=2\na=3")
        precondition(sums == ["a": 4, "b": 2])
        do {
            _ = try totals("a=1\nx")
            preconditionFailure("the bad line was accepted")
        } catch let error as ParseError {
            precondition(error == .missingSeparator(line: 2))
        }
        let cache = Cache()
        let sum = await withTaskGroup(of: Int.self) { group in
            for i in 0..<20 { group.addTask { await cache.square(i % 5) } }
            var total = 0
            for await v in group { total += v }
            return total
        }
        let misses = await cache.misses
        precondition(sum == 120 && misses == 5)
    }
}
```

## sources
https://docs.swift.org/swift-book/ https://www.swift.org/documentation/api-design-guidelines/ https://www.swift.org/migration/documentation/migrationguide/ https://docs.swift.org/swiftpm/
