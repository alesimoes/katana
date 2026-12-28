use std::collections::HashMap;

pub struct Route {
    pub path: String,
    pub total: u64,
    pub errors: u64,
    pub total_ms: u64,
}

fn parse(line: &str) -> Option<(&str, u16, u64)> {
    let mut fields = line.split_whitespace();
    let _method = fields.next()?;
    let route = fields.next()?;
    let status = fields.next()?.parse().ok()?;
    let ms = fields.next()?.parse().ok()?;
    Some((route.split('?').next().unwrap_or(route), status, ms))
}

/// One entry per route, the most used first (then by name), and how many lines were skipped.
pub fn summarize(text: &str) -> (Vec<Route>, usize) {
    let mut routes: HashMap<String, Route> = HashMap::new();
    let mut bad = 0;
    for line in text.lines() {
        if line.trim().is_empty() {
            continue;
        }
        let Some((path, status, ms)) = parse(line) else {
            bad += 1;
            continue;
        };
        let route = routes.entry(path.to_string()).or_insert_with(|| Route {
            path: path.to_string(),
            total: 0,
            errors: 0,
            total_ms: 0,
        });
        route.total += 1;
        route.total_ms += ms;
        if status >= 500 {
            route.errors += 1;
        }
    }
    let mut list: Vec<Route> = routes.into_values().collect();
    list.sort_by(|a, b| b.total.cmp(&a.total).then_with(|| a.path.cmp(&b.path)));
    (list, bad)
}
