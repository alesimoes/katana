// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Fecho convexo por cadeia monotona (Andrew); exato com coordenadas ate 2^30.

pub type Pt = (i64, i64);
pub fn cross(o: Pt, a: Pt, b: Pt) -> i64 { (a.0 - o.0) * (b.1 - o.1) - (a.1 - o.1) * (b.0 - o.0) }

fn half(points: impl Iterator<Item = Pt>) -> Vec<Pt> {
    let mut h: Vec<Pt> = Vec::new();
    for p in points {
        while h.len() > 1 && cross(h[h.len() - 2], h[h.len() - 1], p) <= 0 { h.pop(); }
        h.push(p);
    }
    h.pop(); // o ultimo e o primeiro da outra metade
    h
}
/// Vertices em sentido anti-horario, sem colineares.
pub fn convex_hull(mut p: Vec<Pt>) -> Vec<Pt> {
    p.sort_unstable();
    p.dedup();
    if p.len() < 3 { return p; }
    let mut h = half(p.iter().copied());
    h.extend(half(p.iter().rev().copied()));
    h
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn hull() {
        assert_eq!(convex_hull(vec![(0, 0), (2, 0), (2, 2), (0, 2), (1, 1), (1, 0), (0, 0)]), [(0, 0), (2, 0), (2, 2), (0, 2)]);
        assert_eq!(convex_hull((0..4).map(|i| (i, i)).collect()), [(0, 0), (3, 3)]);
        let p: Vec<Pt> = (0..200i64).map(|i| (i * 7919 % 101, i * 104729 % 97)).collect();
        let h = convex_hull(p.clone());
        for i in 0..h.len() { assert!(p.iter().all(|&q| cross(h[i], h[(i + 1) % h.len()], q) >= 0)); }
    }
}
