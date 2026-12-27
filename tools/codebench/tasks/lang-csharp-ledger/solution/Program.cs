using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

var utf8 = new UTF8Encoding(encoderShouldEmitUTF8Identifier: false);
using var input = new StreamReader(Console.OpenStandardInput(), utf8);
using var output = new StreamWriter(Console.OpenStandardOutput(), utf8) { NewLine = "\n" };
using var errors = new StreamWriter(Console.OpenStandardError(), utf8) { NewLine = "\n" };

var ledger = new Ledger();
var number = 0;
var failed = false;
while (input.ReadLine() is { } line)
{
    number++;
    try
    {
        if (ledger.Run(line.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries)) is { } text) output.WriteLine(text);
    }
    catch (LedgerException e)
    {
        failed = true;
        errors.WriteLine($"line {number}: {e.Message}");
    }
}
foreach (var (name, cents) in ledger.Accounts) output.WriteLine($"= {name} {Ledger.Show(cents)}");
return failed ? 1 : 0;

sealed class LedgerException(string reason) : Exception(reason);

sealed partial class Ledger
{
    private readonly SortedDictionary<string, long> accounts = new(StringComparer.Ordinal);

    public IEnumerable<KeyValuePair<string, long>> Accounts => accounts;

    public static string Show(long cents) => string.Create(CultureInfo.InvariantCulture, $"{cents / 100}.{cents % 100:00}");

    /// <summary>Runs one command; returns the text to print, or null.</summary>
    public string? Run(string[] fields)
    {
        switch (fields)
        {
            case []:
                return null;
            case ["deposit", var name, var value]:
                Add(name, Parse(value));
                return null;
            case ["withdraw", var name, var value]:
                Take(name, Parse(value));
                return null;
            case ["transfer", var from, var to, var value]:
                var cents = Parse(value);
                Take(from, cents);
                Add(to, cents);
                return null;
            case ["balance", var name]:
                return accounts.TryGetValue(name, out var balance) ? $"{name} {Show(balance)}" : throw new LedgerException("unknown account");
            default:
                throw new LedgerException("unknown command");
        }
    }

    private void Add(string name, long cents) => accounts[name] = accounts.GetValueOrDefault(name) + cents;

    private void Take(string name, long cents)
    {
        if (!accounts.TryGetValue(name, out var balance)) throw new LedgerException("unknown account");
        if (balance < cents) throw new LedgerException("insufficient funds");
        accounts[name] = balance - cents;
    }

    private static long Parse(string text)
    {
        var m = Amount().Match(text);
        if (!m.Success) throw new LedgerException("bad amount");
        var cents = long.Parse(m.Groups[1].Value + m.Groups[2].Value.PadRight(2, '0'), CultureInfo.InvariantCulture);
        return cents > 0 ? cents : throw new LedgerException("bad amount");
    }

    [GeneratedRegex(@"\A([0-9]{1,15})(?:\.([0-9]{1,2}))?\z")]
    private static partial Regex Amount();
}
