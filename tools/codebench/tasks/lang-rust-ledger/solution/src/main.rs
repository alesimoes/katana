use std::collections::BTreeMap;
use std::io::{self, BufRead, Write};
use std::process::ExitCode;

type Accounts = BTreeMap<String, i64>;

/// Parses a positive decimal with at most two places into cents.
fn parse_cents(s: &str) -> Option<i64> {
    let (whole, frac) = match s.split_once('.') {
        Some((_, "")) => return None,
        Some((w, f)) => (w, f),
        None => (s, ""),
    };
    let digits = |t: &str| t.bytes().all(|b| b.is_ascii_digit());
    if whole.is_empty() || whole.len() > 15 || frac.len() > 2 || !digits(whole) || !digits(frac) {
        return None;
    }
    let cents = format!("{whole}{frac:0<2}").parse::<i64>().ok()?;
    (cents > 0).then_some(cents)
}

fn show(cents: i64) -> String {
    format!("{}.{:02}", cents / 100, cents % 100)
}

fn take(accounts: &mut Accounts, name: &str, cents: i64) -> Result<(), &'static str> {
    let balance = accounts.get_mut(name).ok_or("unknown account")?;
    if *balance < cents {
        return Err("insufficient funds");
    }
    *balance -= cents;
    Ok(())
}

fn run(accounts: &mut Accounts, line: &str, out: &mut impl Write) -> io::Result<Result<(), &'static str>> {
    let fields: Vec<&str> = line.split_whitespace().collect();
    let amount = |s: &str| parse_cents(s).ok_or("bad amount");
    let result = match fields.as_slice() {
        [] => Ok(()),
        ["deposit", name, value] => amount(value).map(|c| *accounts.entry(name.to_string()).or_insert(0) += c),
        ["withdraw", name, value] => amount(value).and_then(|c| take(accounts, name, c)),
        ["transfer", from, to, value] => amount(value).and_then(|c| {
            take(accounts, from, c)?;
            *accounts.entry(to.to_string()).or_insert(0) += c;
            Ok(())
        }),
        ["balance", name] => match accounts.get(*name) {
            Some(c) => {
                writeln!(out, "{name} {}", show(*c))?;
                Ok(())
            }
            None => Err("unknown account"),
        },
        _ => Err("unknown command"),
    };
    Ok(result)
}

fn main() -> io::Result<ExitCode> {
    let mut accounts = Accounts::new();
    let mut out = io::BufWriter::new(io::stdout().lock());
    let mut failed = false;
    for (i, line) in io::stdin().lock().lines().enumerate() {
        if let Err(reason) = run(&mut accounts, &line?, &mut out)? {
            eprintln!("line {}: {reason}", i + 1);
            failed = true;
        }
    }
    for (name, cents) in &accounts {
        writeln!(out, "= {name} {}", show(*cents))?;
    }
    out.flush()?;
    Ok(if failed { ExitCode::FAILURE } else { ExitCode::SUCCESS })
}
