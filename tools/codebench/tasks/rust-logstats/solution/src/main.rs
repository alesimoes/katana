mod stats;

use std::process::exit;

fn usage(message: &str) -> ! {
    eprintln!("{message}\nuso: logstats [--top N] ARQUIVO");
    exit(2);
}

fn main() {
    let mut file: Option<String> = None;
    let mut top = usize::MAX;
    let mut args = std::env::args().skip(1);
    while let Some(arg) = args.next() {
        if arg == "--top" {
            top = match args.next().and_then(|n| n.parse().ok()) {
                Some(n) => n,
                None => usage("--top precisa de um numero"),
            };
        } else if file.is_none() {
            file = Some(arg);
        } else {
            usage("argumento a mais");
        }
    }
    let file = match file {
        Some(file) => file,
        None => usage("falta o arquivo"),
    };
    let text = match std::fs::read(&file) {
        Ok(bytes) => String::from_utf8_lossy(&bytes).into_owned(),
        Err(e) => {
            eprintln!("{file}: {e}");
            exit(1);
        }
    };
    let (routes, bad) = stats::summarize(&text);
    for route in routes.iter().take(top) {
        println!("{} {} {} {}", route.path, route.total, route.errors, route.total_ms / route.total);
    }
    if bad > 0 {
        eprintln!("{bad} linhas ignoradas");
    }
}
