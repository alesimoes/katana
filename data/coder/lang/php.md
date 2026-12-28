# PHP
checked: NOT run here (no php on the machine where this was written, 2026-12-27); tools/tooltest/langguide.sh runs the examples where php exists

## card
- declare(strict_types=1); first statement of each file; types on parameters, results and properties; ?T for null.
- SQL only with prepared statements (PDO); HTML output through htmlspecialchars($x, ENT_QUOTES, 'UTF-8') or the template engine; password_hash / password_verify.
- === always; ?? for missing keys; match instead of switch.
- Check: php -l x.php, vendor/bin/phpunit, vendor/bin/phpstan analyse. Follow the framework of composer.json.

## idioms
- Constructor promotion, readonly classes for values (8.2), enums (8.1), first-class callables strlen(...), named arguments.
- PSR-4: one class per file, namespace equals the folder in composer.json, then composer dump-autoload. PSR-12 style.
- Exceptions, not false: json_decode($s, true, 512, JSON_THROW_ON_ERROR); PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION (the default since 8.0).
- DateTimeImmutable, not DateTime. random_int / random_bytes, not rand. No closing ?> in pure PHP files.
- composer require NAME adds a dependency; commit composer.lock.

## mistakes
- strpos($s, 'x') == false is true at position 0: str_contains, str_starts_with (8.0).
- foreach ($a as &$v) leaves $v tied to the last element: unset($v), or do not use the reference.
- empty("0") is true. in_array($x, $list, true) and array_search with true for a strict comparison.
- function f(C $c = null) is deprecated since 8.4: ?C $c = null.
- strlen counts bytes: mb_strlen, mb_substr for text.
- array_filter keeps the keys: array_values before json_encode, or it becomes an object.
- Dynamic properties are deprecated since 8.2: declare them.
- $_GET, $_POST and headers are outside data: filter_var with a filter, and check the result against false.
- include with a name from the user, unserialize and eval of outside data run code. Exit after header('Location: ...').
- strict_types applies to the calls made in the file, not to the functions declared in it.

## memory
- Each request starts clean; workers and long commands do not: free large arrays and avoid static caches there.
- Large data: generators (yield), fgets by line, PDO fetch row by row instead of fetchAll.

## concurrency
- A request is one process: shared state lives in the database, a cache or a file with flock($h, LOCK_EX).
- Check then write is a race between requests: a UNIQUE constraint, a transaction, or UPDATE ... WHERE stock > 0 with rowCount().
- Slow work goes to the queue of the framework, not in the request. The session file is locked: session_write_close() early.

## check
- php -l x.php (syntax); php x.php; php -S 127.0.0.1:8000 -t public (development server)
- vendor/bin/phpunit --filter NAME, or vendor/bin/pest; composer test when composer.json has the script
- vendor/bin/phpstan analyse src --level 6; vendor/bin/php-cs-fixer fix
- all errors: php -d error_reporting=-1 -d display_errors=1 x.php
- install (Debian/Ubuntu): sudo apt install php-cli php-mbstring php-xml php-sqlite3 composer

## errors
- "syntax error, unexpected": the mistake is usually a missing ; or ) on the line above.
- "Undefined array key" / "Undefined variable": ?? or fix the name; do not hide it with @.
- "Class not found": wrong namespace or use, or composer dump-autoload not run.
- "Call to a member function on null": the lookup returned null; handle it.
- "headers already sent": output before header(): a space or BOM before <?php, or an echo.
- TypeError "must be of type int, string given": convert the input where it enters.

## example
Typed values, an enum, prepared statements and validation.
```php run
<?php

declare(strict_types=1);

enum Status: string
{
    case Open = 'open';
    case Paid = 'paid';
}

final readonly class Invoice
{
    public function __construct(
        public string $customer,
        public int $cents,
        public Status $status = Status::Open,
    ) {
        if ($cents <= 0) {
            throw new InvalidArgumentException("cents must be positive, got {$cents}");
        }
    }

    /** @param array<string, mixed> $row */
    public static function fromArray(array $row): self
    {
        $cents = filter_var($row['cents'] ?? null, FILTER_VALIDATE_INT);
        if ($cents === false || !is_string($row['customer'] ?? null)) {
            throw new InvalidArgumentException('customer and cents are required');
        }
        return new self($row['customer'], $cents, Status::from($row['status'] ?? 'open'));
    }
}

/**
 * @param list<Invoice> $invoices
 * @return array<string, int>
 */
function openTotals(array $invoices): array
{
    $out = [];
    foreach ($invoices as $i) {
        if ($i->status === Status::Open) {
            $out[$i->customer] = ($out[$i->customer] ?? 0) + $i->cents;
        }
    }
    ksort($out);
    return $out;
}

function check(bool $ok, string $what): void
{
    if (!$ok) {
        fwrite(STDERR, "check failed: {$what}\n");
        exit(1);
    }
}

$json = '[{"customer":"ana","cents":"500"},{"customer":"ana","cents":200},{"customer":"bia","cents":1,"status":"paid"}]';
$rows = json_decode($json, true, 512, JSON_THROW_ON_ERROR);
check(openTotals(array_map(Invoice::fromArray(...), $rows)) === ['ana' => 700], 'totals');
try {
    Invoice::fromArray(['customer' => 'x', 'cents' => '1x']);
    check(false, 'a bad number was accepted');
} catch (InvalidArgumentException) {
}
```
A query with outside data.
```php run
<?php

declare(strict_types=1);

if (!extension_loaded('pdo_sqlite')) {
    exit(0);
}
$db = new PDO('sqlite::memory:');
$db->exec('CREATE TABLE person (id INTEGER PRIMARY KEY, name TEXT NOT NULL)');
$add = $db->prepare('INSERT INTO person (name) VALUES (:name)');
foreach (['ana', "o'brien"] as $name) {
    $add->execute(['name' => $name]);
}
$find = $db->prepare('SELECT id FROM person WHERE name = :name');
$find->execute(['name' => "o'brien"]);
$id = $find->fetchColumn();
exit((int) $id === 2 ? 0 : 1);
```

## sources
https://www.php.net/manual/en/language.types.declarations.php https://www.php.net/manual/en/migration84.deprecated.php https://www.php.net/manual/en/pdo.prepared-statements.php https://www.php-fig.org/psr/psr-12/
