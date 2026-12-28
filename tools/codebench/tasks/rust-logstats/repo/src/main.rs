mod stats;

use std::process::exit;

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if args.len() != 1 {
        eprintln!("uso: logstats ARQUIVO");
        exit(2);
    }
    let text = std::fs::read_to_string(&args[0]).unwrap();
    for route in stats::summarize(&text) {
        println!("{} {} {} {}", route.path, route.total, route.errors, route.total_ms / route.total);
    }
}
