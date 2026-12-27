// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Triangulacao de Delaunay por insercao (Bowyer e Watson), O(n^2), exata para coordenadas em [-10000, 10000]. O triangulo externo e
//! finito: um triangulo muito fino da borda pode faltar quando pontos do contorno sao quase colineares.
use std::collections::HashSet;

pub type Pt = (i64, i64);
pub fn orient(a: Pt, b: Pt, c: Pt) -> i64 { (b.0 - a.0) * (c.1 - a.1) - (b.1 - a.1) * (c.0 - a.0) }
/// > 0: d dentro do circulo por a, b, c (anti-horario).
pub fn in_circle(a: Pt, b: Pt, c: Pt, d: Pt) -> i128 {
    let t = |p: Pt| ((p.0 - d.0) as i128, (p.1 - d.1) as i128);
    let ((ax, ay), (bx, by), (cx, cy)) = (t(a), t(b), t(c));
    (ax * ax + ay * ay) * (bx * cy - cx * by) - (bx * bx + by * by) * (ax * cy - cx * ay) + (cx * cx + cy * cy) * (ax * by - bx * ay)
}
/// Pontos distintos; devolve triplas de indices em sentido anti-horario.
pub fn delaunay(points: &[Pt]) -> Vec<[usize; 3]> {
    const BIG: i64 = 100_000_000;
    let (n, mut p) = (points.len(), points.to_vec());
    p.extend([(-BIG, -BIG), (BIG, -BIG), (0, BIG)]);
    let mut tris = vec![[n, n + 1, n + 2]];
    for i in 0..n {
        let mut edges = HashSet::new();
        tris.retain(|t| {
            let keep = in_circle(p[t[0]], p[t[1]], p[t[2]], p[i]) <= 0;
            if !keep { for k in 0..3 { edges.insert((t[k], t[(k + 1) % 3])); } }
            keep
        });
        for &(a, b) in &edges { // so a borda do buraco
            if !edges.contains(&(b, a)) && orient(p[a], p[b], p[i]) > 0 { tris.push([a, b, i]); }
        }
    }
    tris.retain(|t| t.iter().all(|&v| v < n));
    tris
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn empty_circles() {
        assert_eq!(delaunay(&[(0, 0), (10, 0), (10, 10), (0, 10)]).len(), 2);
        let p: Vec<Pt> = (0..60i64).map(|i| (i * 7919 % 1009, i * 104729 % 1013)).collect();
        let t = delaunay(&p);
        assert!(t.len() > 60);
        for [a, b, c] in t { assert!(orient(p[a], p[b], p[c]) > 0 && p.iter().all(|&q| in_circle(p[a], p[b], p[c], q) <= 0)); }
    }
}
