# C#
checked: NOT compiled here (no dotnet on the machine where this was written, 2026-12-27); tools/tooltest/langguide.sh runs the examples where dotnet exists

## card
- Read the .csproj first: TargetFramework, Nullable, ImplicitUsings. Nullable on: fix the warning, do not add ! to hide it.
- async all the way: await, never .Result or .Wait(); async Task, not async void (only event handlers); pass the CancellationToken on.
- using var for IDisposable; record for data; throw; (not throw ex;) to rethrow.
- Check: dotnet build, dotnet test; one file without a project (.NET 10): dotnet run x.cs

## idioms
- File-scoped namespaces, records with with, pattern matching (is { Length: > 0 }, switch expressions), required and init properties, collection expressions [1, 2].
- ArgumentNullException.ThrowIfNull(x) at public entry points. nameof instead of names in strings.
- IReadOnlyList<T> in results; IEnumerable<T> only when it is lazy on purpose; do not enumerate it twice.
- decimal for money (12.5m); DateTimeOffset or DateTime.UtcNow for instants.
- HttpClient: one shared instance or IHttpClientFactory, not one per request.
- Dependencies through the constructor; dotnet add package NAME instead of editing versions by memory.

## mistakes
- LINQ is lazy: the query runs again on every enumeration and sees later changes. ToList() to fix the result.
- Changing a List while a foreach walks it throws InvalidOperationException: RemoveAll.
- First() throws when empty; FirstOrDefault() returns default, which for int is 0.
- == on objects typed as object compares references; string == compares text. Comparing text for machines: StringComparison.Ordinal.
- double.Parse and ToString depend on the culture of the machine: pass CultureInfo.InvariantCulture.
- A struct is copied: changing the copy taken from a list does not change the list.
- new Random() in a loop: Random.Shared. SQL by concatenation: parameters.
- catch (Exception) { } hides the bug.

## memory
- The garbage collector does not close files, sockets or handles: using. A class that owns one implements IDisposable.
- Events keep the subscriber alive: remove with -=. Static collections grow for ever.
- Span<T> / ReadOnlySpan<char> avoid copies in hot code; they cannot cross an await in a variable.

## concurrency
- await Task.WhenAll(tasks) for parallel I/O; Parallel.ForEachAsync with MaxDegreeOfParallelism for a limit; Task.Run only for CPU work.
- No await inside lock (it does not compile): SemaphoreSlim.WaitAsync with Release in finally.
- Interlocked.Increment, ConcurrentDictionary.AddOrUpdate; Channel<T> for producer and consumer.
- Library code: ConfigureAwait(false). A task that is not awaited loses its exception.

## check
- dotnet build (warnings as errors: -warnaserror); dotnet test --filter NAME; dotnet run --project src/App
- dotnet format --verify-no-changes ; new: dotnet new console -n App, dotnet new xunit -n App.Tests
- one file (.NET 10 SDK or newer): dotnet run --file x.cs ; packages with #:package Name@1.2.3 on the first lines
- install: https://learn.microsoft.com/dotnet/core/install/linux (Ubuntu: sudo apt install dotnet-sdk-10.0)

## errors
- CS8600/CS8602/CS8618 nullable: test for null, make the type T?, or initialize (required) the property.
- CS0103/CS0246 name or type not found: missing using, project reference or package.
- CS1061 no such member: often a Task that was not awaited, or using System.Linq missing.
- CS4014 call not awaited: add await. CS0029 cannot convert: read both types; Task<T> to T means a missing await.
- NETSDK1045: the installed SDK is older than the TargetFramework. NU1101: the package name does not exist.

## example
Records, a parser with a typed error, and limited parallel work.
```csharp run
using System.Collections.Concurrent;
using System.Globalization;

var totals = Ledger.Totals(["a=1.50", "", "b=2", "a=3"]);
Check(totals["a"] == 4.5m && totals.Count == 2, "totals");

try
{
    Ledger.Totals(["a=1", "x"]);
    Check(false, "the bad line was accepted");
}
catch (LedgerException e)
{
    Check(e.Line == 2, "line number");
}

var squares = new ConcurrentDictionary<int, int>();
await Parallel.ForEachAsync(
    Enumerable.Range(1, 10),
    new ParallelOptions { MaxDegreeOfParallelism = 3 },
    async (n, token) =>
    {
        await Task.Delay(1, token);
        squares[n] = n * n;
    });
Check(squares.Values.Sum() == 385, "squares");

static void Check(bool ok, string what)
{
    if (!ok) throw new InvalidOperationException($"check failed: {what}");
}

public sealed class LedgerException(int line, string message) : Exception($"line {line}: {message}")
{
    public int Line { get; } = line;
}

public static class Ledger
{
    public static IReadOnlyDictionary<string, decimal> Totals(IEnumerable<string> lines)
    {
        ArgumentNullException.ThrowIfNull(lines);
        var result = new SortedDictionary<string, decimal>(StringComparer.Ordinal);
        var number = 0;
        foreach (var line in lines)
        {
            number++;
            if (string.IsNullOrWhiteSpace(line)) continue;
            if (line.Split('=', 2) is not [var name, var text])
                throw new LedgerException(number, "expected name=amount");
            if (!decimal.TryParse(text, NumberStyles.Number, CultureInfo.InvariantCulture, out var amount))
                throw new LedgerException(number, $"bad amount '{text}'");
            result[name] = result.GetValueOrDefault(name) + amount;
        }
        return result;
    }
}
```

## sources
https://learn.microsoft.com/dotnet/csharp/ https://learn.microsoft.com/dotnet/core/sdk/file-based-apps https://learn.microsoft.com/dotnet/csharp/asynchronous-programming/ https://learn.microsoft.com/dotnet/csharp/nullable-references
