# Kotlin
checked: NOT compiled here (no kotlinc on the machine where this was written, 2026-12-27); tools/tooltest/langguide.sh compiles the examples where kotlinc exists

## card
- val by default; read-only List/Map in signatures; data class for values; sealed interface plus when without else for states.
- No !!: use ?., ?:, requireNotNull with a message, or let the type be non-null. Values from Java may be null even when the type does not say so.
- Coroutines: structured (coroutineScope, viewModelScope), never GlobalScope; do not catch CancellationException without rethrowing it.
- Check: ./gradlew build or ./gradlew test (the wrapper of the project)

## idioms
- when, if and try are expressions. Named and default arguments instead of overloads and builders.
- require(cond) { "message" } for arguments, check(cond) { "message" } for state.
- use { } closes resources. Extension functions for helpers; one scope function at a time (let for a nullable, apply to configure).
- buildList, buildString, associateBy, groupBy, sumOf; asSequence() for long chains over large data.
- @JvmInline value class UserId(val v: String) avoids mixing identifiers.
- Exposed state is read-only: private val _state = MutableStateFlow(x); val state = _state.asStateFlow().

## mistakes
- return inside a forEach lambda leaves the outer function: return@forEach, or a for loop.
- == compares content, === references. Arrays compare by reference: contentEquals.
- lateinit on primitives does not compile; reading before it is set throws.
- data class with a mutable var or an array used as a map key.
- list.toMutableList() copies: changing the copy does not change the original.
- Smart cast does not work on a var property that can change: copy to a local val.
- 1 / 2 is 0; Int does not convert to Long by itself: toLong().
- Java style: static (use companion object or top level), new, semicolons, getters by hand.
- runBlocking inside a suspend function or on the UI thread blocks it: coroutineScope or withContext.

## memory
- As on the JVM: listeners, static references and caches leak. On Android never keep an Activity or a View in a singleton or a ViewModel.
- lifecycleScope / viewModelScope cancel the work with their owner.

## concurrency
- coroutineScope { val a = async { f() }; val b = async { g() }; a.await() + b.await() } runs in parallel and cancels both if one fails; supervisorScope when they are independent.
- withContext(Dispatchers.IO) around blocking calls; Dispatchers.Default for CPU work.
- Shared state: Mutex.withLock from kotlinx.coroutines (not synchronized around a suspend call), or confine it to one coroutine.
- Loops check isActive or call ensureActive(): cancellation is cooperative. withTimeout(ms).
- Library, not built in: org.jetbrains.kotlinx:kotlinx-coroutines-core in build.gradle.kts.

## check
- ./gradlew build ; ./gradlew test --tests 'pkg.NameTest' ; Android: ./gradlew assembleDebug testDebugUnitTest lint
- one file: kotlinc x.kt -include-runtime -d x.jar && java -jar x.jar ; script: kotlinc -script x.kts
- warnings as errors: kotlinc -Werror
- install: sdk install kotlin (SDKMAN, no root) or sudo snap install --classic kotlin

## errors
- "Only safe (?.) or non-null asserted (!!.) calls are allowed": handle the null with ?: or an if.
- "Smart cast to 'X' is impossible": copy the property to a val.
- "Unresolved reference": missing import, or missing dependency in build.gradle.kts.
- "'when' expression must be exhaustive": add the missing case, not else.
- "Suspend function should be called only from a coroutine": make the caller suspend, or launch in a scope.
- "Inconsistent JVM-target compatibility": the same version in java and kotlin: kotlin { jvmToolchain(17) }.

## example
Sealed results, parsing without !!, and grouping.
```kotlin run
sealed interface Parsed {
    data class Ok(val name: String, val value: Int) : Parsed
    data class Bad(val line: Int, val reason: String) : Parsed
}

fun parseLine(number: Int, line: String): Parsed {
    val name = line.substringBefore('=', missingDelimiterValue = "").trim()
    if (name.isEmpty()) return Parsed.Bad(number, "expected name=number")
    val value = line.substringAfter('=').trim().toIntOrNull()
        ?: return Parsed.Bad(number, "not a number")
    return Parsed.Ok(name, value)
}

fun totals(text: String): Map<String, Int> {
    val out = sortedMapOf<String, Int>()
    text.lineSequence().forEachIndexed { i, line ->
        if (line.isBlank()) return@forEachIndexed
        when (val p = parseLine(i + 1, line)) {
            is Parsed.Ok -> out[p.name] = (out[p.name] ?: 0) + p.value
            is Parsed.Bad -> throw IllegalArgumentException("line ${p.line}: ${p.reason}")
        }
    }
    return out
}

fun main() {
    check(totals("a = 1\n\nb=2\na=3") == mapOf("a" to 4, "b" to 2))
    val error = runCatching { totals("a=1\nx") }.exceptionOrNull()
    check(error?.message == "line 2: expected name=number") { "unexpected: $error" }
    println("ok")
}
```

## sources
https://kotlinlang.org/docs/idioms.html https://kotlinlang.org/docs/coding-conventions.html https://kotlinlang.org/docs/coroutines-basics.html https://kotlinlang.org/docs/command-line.html
