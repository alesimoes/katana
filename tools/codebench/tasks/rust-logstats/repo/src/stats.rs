use std::collections::HashMap;

pub struct Route {
    pub path: String,
    pub total: u64,
    pub errors: u64,
    pub total_ms: u64,
}

/// One entry per route, the most used first.
pub fn summarize(text: &str) -> Vec<Route> {
    let mut routes: HashMap<String, Route> = HashMap::new();
    for line in text.lines() {
        let fields: Vec<&str> = line.split_whitespace().collect();
        let path = fields[1].to_string();
        let status: u16 = fields[2].parse().unwrap();
        let ms: u64 = fields[3].parse().unwrap();
        let route = routes.entry(path.clone()).or_insert(Route { path, total: 0, errors: 0, total_ms: 0 });
        route.total += 1;
        route.total_ms += ms;
        if status >= 500 {
            route.errors += 1;
        }
    }
    let mut list: Vec<Route> = routes.into_values().collect();
    list.sort_by(|a, b| b.total.cmp(&a.total));
    list
}
