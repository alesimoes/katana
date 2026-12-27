import java.io.PrintStream
import kotlin.system.exitProcess

class LedgerError(reason: String) : Exception(reason)

class Ledger {
    private val accounts = sortedMapOf<String, Long>()

    /** Runs one command; returns the text to print, or null. */
    fun run(fields: List<String>): String? {
        val command = fields.firstOrNull() ?: return null
        when {
            command == "deposit" && fields.size == 3 -> add(fields[1], parse(fields[2]))
            command == "withdraw" && fields.size == 3 -> take(fields[1], parse(fields[2]))
            command == "transfer" && fields.size == 4 -> {
                val cents = parse(fields[3])
                take(fields[1], cents)
                add(fields[2], cents)
            }
            command == "balance" && fields.size == 2 -> {
                val cents = accounts[fields[1]] ?: throw LedgerError("unknown account")
                return "${fields[1]} ${show(cents)}"
            }
            else -> throw LedgerError("unknown command")
        }
        return null
    }

    fun report(): List<String> = accounts.map { (name, cents) -> "= $name ${show(cents)}" }

    private fun add(name: String, cents: Long) {
        accounts[name] = (accounts[name] ?: 0L) + cents
    }

    private fun take(name: String, cents: Long) {
        val balance = accounts[name] ?: throw LedgerError("unknown account")
        if (balance < cents) throw LedgerError("insufficient funds")
        accounts[name] = balance - cents
    }

    private fun parse(text: String): Long {
        val match = AMOUNT.matchEntire(text) ?: throw LedgerError("bad amount")
        val (whole, frac) = match.destructured
        val cents = (whole + frac.padEnd(2, '0')).toLong()
        if (cents == 0L) throw LedgerError("bad amount")
        return cents
    }

    private fun show(cents: Long) = "${cents / 100}.${(cents % 100).toString().padStart(2, '0')}"

    private companion object {
        val AMOUNT = Regex("([0-9]{1,15})(?:\\.([0-9]{1,2}))?")
    }
}

fun main() {
    val out = PrintStream(System.out, true, Charsets.UTF_8)
    val err = PrintStream(System.err, true, Charsets.UTF_8)
    val ledger = Ledger()
    var failed = false
    System.`in`.bufferedReader(Charsets.UTF_8).useLines { lines ->
        lines.forEachIndexed { i, line ->
            try {
                ledger.run(line.split(' ', '\t').filter { it.isNotEmpty() })?.let(out::println)
            } catch (e: LedgerError) {
                err.println("line ${i + 1}: ${e.message}")
                failed = true
            }
        }
    }
    ledger.report().forEach(out::println)
    if (failed) exitProcess(1)
}
