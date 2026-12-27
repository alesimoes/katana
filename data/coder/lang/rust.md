# Rust
checked: NOT compiled here (no rustc or cargo on the machine where this was written, 2026-12-27); tools/tooltest/langguide.sh compiles the examples where rustc exists

## card
- Parameters borrow (&str, &[T], &T); return owned values. Clone only when two owners are really needed, not to silence the borrow checker.
- Errors: Result with ? and a real error type; unwrap/expect only in tests or where a comment proves it cannot fail.
- match on enums without a catch-all _; iterators instead of index loops; no unsafe unless asked.
- Add crates with cargo add NAME (do not guess versions). Check: cargo check, then cargo clippy --all-targets, cargo test.

## idioms
- Structs own their data (String, Vec<T>). A struct with a lifetime is for short-lived views; if lifetimes spread everywhere, own the data.
- impl From<E> for MyError makes ? convert. Libraries: an error enum implementing std::error::Error (or the thiserror crate); programs: Box<dyn Error> or the anyhow crate if the project has it.
- let Some(x) = opt else { return Err(...) }; for early exit. if let / while let for one case.
- collect::<Result<Vec<_>, _>>()? stops at the first error of an iterator.
- map.entry(k).or_insert(0) instead of contains_key followed by insert.
- #[derive(Debug, Clone, PartialEq)] on data types; Default when it makes sense.
- Unit tests in #[cfg(test)] mod tests { use super::*; } in the same file; integration tests in tests/.
- New projects: edition = "2024" (Rust 1.85 or newer). Keep the edition an existing Cargo.toml has.

## mistakes
- Inventing crate names, versions or features: run cargo add, then read the docs of the resolved version (cargo doc --open or docs.rs).
- s[0] on a String does not compile and s[0..1] panics inside a character: use chars(), char_indices(), bytes() or get(0..1).
- as between integers truncates silently: use try_from / try_into, or from when it always fits.
- Integer overflow panics in debug and wraps in release: checked_add, saturating_add or wrapping_add when the input is not trusted.
- Holding a borrow across a change of the same collection: finish the read (copy the index or value out) before the change.
- &String and &Vec<T> as parameters: take &str and &[T].
- Early drop: let _ = lock.lock() releases at once; let _guard = keeps it to the end of the scope.
- Ignoring a Result: handle it or write let _ = with the reason.
- Edition 2024: extern "C" blocks need unsafe extern, std::env::set_var is unsafe, gen is a reserved word, references to static mut are denied.

## memory
- One owner moves; Box<T> for recursive types and trait objects; Rc<T>/Arc<T> for shared ownership, Weak for the back pointer of a tree or graph.
- A graph or a doubly linked structure is simpler as Vec<Node> with usize indices than with references.
- Change behind a shared reference: Cell/RefCell in one thread (RefCell panics on a double borrow), Mutex/RwLock between threads.
- std::mem::take(&mut self.items) moves a field out of &mut self and leaves the default.
- Cow<'_, str> when most calls return the input unchanged.

## concurrency
- std::thread::scope lets threads borrow local data; thread::spawn needs move and 'static data (Arc::clone before the closure).
- Arc<Mutex<T>>: lock, copy out what is needed, let the guard drop. Never hold a std Mutex guard across .await: use tokio::sync::Mutex or a smaller scope.
- std::sync::mpsc: drop the original sender or the receiver loop never ends.
- async does nothing until awaited; block only inside tokio::task::spawn_blocking; one runtime per program.
- LazyLock (1.80) and OnceLock (1.70) replace the lazy_static crate.

## check
- cargo check (fast, no code generation); cargo check --message-format=short gives one line per error; cargo clippy --all-targets -- -D warnings
- cargo test; cargo test NAME -- --nocapture; cargo fmt
- one file without a project: rustc --edition 2021 x.rs -o x && ./x; its tests: rustc --edition 2021 --test x.rs -o t && ./t
- new project: cargo new NAME, or cargo init in the current folder
- install: curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh (installs rustc, cargo, clippy and rustfmt under the home folder, no root)

## errors
- The compiler text after "help:" is usually the fix. rustc --explain E0382 explains a code.
- E0382 use of moved value: borrow (&x) in the first use, or clone if both really need it.
- E0499/E0502 two borrows, one mutable: end the first one earlier (copy the value out, inner scope) or split the struct into fields.
- E0505/E0597/E0515 moved, dropped or returned while borrowed: the reference outlives the value; return the owned value.
- E0308 mismatched types: a ; after the last expression returns (); String where &str is expected needs &s; the opposite needs .to_string().
- E0277 trait bound: read which trait. ? in a function that does not return Result; Send missing: an Rc or a guard is alive across threads or an await.
- E0106 missing lifetime: return an owned value, or name the lifetime of the parameter the result comes from.
- E0433/E0432 unresolved: missing use, missing mod in the parent file, or a crate not in Cargo.toml.

## example
An error type, parsing with ?, and tests.
```rust run
use std::collections::BTreeMap;
use std::fmt;
use std::num::ParseIntError;

#[derive(Debug, PartialEq)]
enum ParseError {
    MissingSeparator { line: usize },
    BadNumber { line: usize, source: ParseIntError },
}

impl fmt::Display for ParseError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::MissingSeparator { line } => write!(f, "line {line}: expected name=number"),
            Self::BadNumber { line, source } => write!(f, "line {line}: {source}"),
        }
    }
}

impl std::error::Error for ParseError {}

/// Adds up the values of each name in `name=number` lines; blank lines are skipped.
fn totals(text: &str) -> Result<BTreeMap<String, i64>, ParseError> {
    let mut out = BTreeMap::new();
    for (i, raw) in text.lines().enumerate() {
        let line = i + 1;
        if raw.trim().is_empty() {
            continue;
        }
        let Some((name, value)) = raw.split_once('=') else {
            return Err(ParseError::MissingSeparator { line });
        };
        let value: i64 = value
            .trim()
            .parse()
            .map_err(|source| ParseError::BadNumber { line, source })?;
        *out.entry(name.trim().to_string()).or_insert(0) += value;
    }
    Ok(out)
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let t = totals("a = 1\n\nb=2\na=3\n")?;
    assert_eq!(t.get("a"), Some(&4));
    assert_eq!(t.len(), 2);
    assert_eq!(totals("a=1\nx"), Err(ParseError::MissingSeparator { line: 2 }));
    assert!(totals("a=z").is_err());
    Ok(())
}
```
Scoped threads that borrow local data.
```rust run
use std::sync::Mutex;
use std::thread;

fn main() {
    let words = ["a", "bb", "ccc", "dddd"];
    let total = Mutex::new(0usize);
    thread::scope(|s| {
        for chunk in words.chunks(2) {
            let total = &total;
            s.spawn(move || {
                let part: usize = chunk.iter().map(|w| w.len()).sum();
                *total.lock().unwrap() += part; // poisoned only if another thread panicked
            });
        }
    });
    assert_eq!(total.into_inner().unwrap(), 10);
}
```

## sources
https://doc.rust-lang.org/book/ https://doc.rust-lang.org/std/ https://doc.rust-lang.org/edition-guide/rust-2024/ https://doc.rust-lang.org/cargo/commands/cargo-check.html https://doc.rust-lang.org/error_codes/ https://rust-lang.github.io/api-guidelines/
