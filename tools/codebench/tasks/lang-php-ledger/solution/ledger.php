<?php

declare(strict_types=1);

final class LedgerError extends RuntimeException
{
}

final class Ledger
{
    /** @var array<int|string, int> names such as "10" become integer keys */
    private array $accounts = [];

    /** Runs one command; returns the text to print, or null. */
    public function run(string ...$f): ?string
    {
        $key = ($f[0] ?? '') . '/' . count($f);
        switch ($key) {
            case '/0':
                return null;
            case 'deposit/3':
                $this->add($f[1], self::parse($f[2]));
                return null;
            case 'withdraw/3':
                $this->take($f[1], self::parse($f[2]));
                return null;
            case 'transfer/4':
                $cents = self::parse($f[3]);
                $this->take($f[1], $cents);
                $this->add($f[2], $cents);
                return null;
            case 'balance/2':
                return $f[1] . ' ' . self::show($this->accounts[$f[1]] ?? throw new LedgerError('unknown account'));
            default:
                throw new LedgerError('unknown command');
        }
    }

    /** @return list<string> */
    public function report(): array
    {
        ksort($this->accounts, SORT_STRING);
        $out = [];
        foreach ($this->accounts as $name => $cents) {
            $out[] = "= {$name} " . self::show($cents);
        }
        return $out;
    }

    private function add(string $name, int $cents): void
    {
        $this->accounts[$name] = ($this->accounts[$name] ?? 0) + $cents;
    }

    private function take(string $name, int $cents): void
    {
        $balance = $this->accounts[$name] ?? throw new LedgerError('unknown account');
        if ($balance < $cents) {
            throw new LedgerError('insufficient funds');
        }
        $this->accounts[$name] = $balance - $cents;
    }

    private static function parse(string $text): int
    {
        if (!preg_match('/\A([0-9]{1,15})(?:\.([0-9]{1,2}))?\z/', $text, $m)) {
            throw new LedgerError('bad amount');
        }
        $cents = (int) ($m[1] . str_pad($m[2] ?? '', 2, '0'));
        return $cents > 0 ? $cents : throw new LedgerError('bad amount');
    }

    private static function show(int $cents): string
    {
        return sprintf('%d.%02d', intdiv($cents, 100), $cents % 100);
    }
}

$ledger = new Ledger();
$failed = false;
for ($number = 1; ($line = fgets(STDIN)) !== false; $number++) {
    try {
        $text = $ledger->run(...preg_split('/[ \t\r\n]+/', $line, -1, PREG_SPLIT_NO_EMPTY));
        if ($text !== null) {
            echo $text, "\n";
        }
    } catch (LedgerError $e) {
        fwrite(STDERR, "line {$number}: {$e->getMessage()}\n");
        $failed = true;
    }
}
foreach ($ledger->report() as $row) {
    echo $row, "\n";
}
exit($failed ? 1 : 0);
