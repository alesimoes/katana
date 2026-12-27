// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Par de pontos mais proximo no plano por divisao e conquista.

pub type Pt = (f64, f64);
type Best = Option<(f64, Pt, Pt)>; // distancia ao quadrado
fn d2(a: Pt, b: Pt) -> f64 { (a.0 - b.0).powi(2) + (a.1 - b.1).powi(2) }

/// p em ordem de x na entrada e de y na saida.
fn rec(p: &mut [Pt], best: &mut Best) {
    if p.len() < 2 { return; }
    let m = p.len() / 2;
    let mid = p[m].0;
    let (l, r) = p.split_at_mut(m);
    rec(l, best);
    rec(r, best);
    p.sort_by(|a, b| a.1.total_cmp(&b.1)); // estavel e adaptativa: funde as duas metades ja ordenadas em O(n)
    let limit = |b: &Best| b.map_or(f64::INFINITY, |x| x.0);
    let mut strip: Vec<Pt> = Vec::new();
    for &a in p.iter() {
        if (a.0 - mid).powi(2) >= limit(best) { continue; }
        for &b in strip.iter().rev() {
            if (a.1 - b.1).powi(2) >= limit(best) { break; }
            if d2(a, b) < limit(best) { *best = Some((d2(a, b), b, a)); }
        }
        strip.push(a);
    }
}
/// (distancia, a, b); None com menos de 2 pontos. Sem NaN.
pub fn closest_pair(mut p: Vec<Pt>) -> Option<(f64, Pt, Pt)> {
    p.sort_by(|a, b| a.0.total_cmp(&b.0).then(a.1.total_cmp(&b.1)));
    let mut best = None;
    rec(&mut p, &mut best);
    best.map(|(d, a, b)| (d.sqrt(), a, b))
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn matches_brute_force() {
        assert!(closest_pair(vec![(1.0, 1.0)]).is_none());
        let mut s = 1u32;
        let mut rnd = || { s = s.wrapping_mul(1103515245).wrapping_add(12345); ((s >> 8) % 10000) as f64 };
        for t in 0..200 {
            let p: Vec<Pt> = (0..2 + t % 90).map(|_| { let (x, y) = (rnd(), rnd()); (if t % 5 == 0 { 7.0 } else { x }, y) }).collect();
            let mut e = f64::INFINITY;
            for i in 0..p.len() { for j in 0..i { e = e.min(d2(p[i], p[j])); } }
            assert_eq!(closest_pair(p).unwrap().0, e.sqrt());
        }
    }
}
