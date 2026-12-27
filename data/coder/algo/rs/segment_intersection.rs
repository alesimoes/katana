// NOT COMPILED: written without a Rust compiler at hand; build it and run its tests before relying on it.
//! Cruzamento de segmentos e ponto em poligono, exatos com coordenadas inteiras ate 2^30.

pub type Pt = (i64, i64);
/// 1 = b a esquerda de o->a, -1 = a direita, 0 = colinear.
fn side(o: Pt, a: Pt, b: Pt) -> i64 { ((a.0 - o.0) * (b.1 - o.1) - (a.1 - o.1) * (b.0 - o.0)).signum() }
fn in_box(a: Pt, b: Pt, p: Pt) -> bool { a.0.min(b.0) <= p.0 && p.0 <= a.0.max(b.0) && a.1.min(b.1) <= p.1 && p.1 <= a.1.max(b.1) }

/// Inclui toque na ponta e sobreposicao colinear.
pub fn intersect(a: Pt, b: Pt, c: Pt, d: Pt) -> bool {
    let (p, q, r, s) = (side(a, b, c), side(a, b, d), side(c, d, a), side(c, d, b));
    (p != q && r != s) || (p == 0 && in_box(a, b, c)) || (q == 0 && in_box(a, b, d)) || (r == 0 && in_box(c, d, a)) || (s == 0 && in_box(c, d, b))
}
/// 1 = dentro, 0 = na borda, -1 = fora.
pub fn point_in_polygon(v: &[Pt], p: Pt) -> i32 {
    let mut inside = false;
    for i in 0..v.len() {
        let (a, b) = (v[(i + v.len() - 1) % v.len()], v[i]);
        let s = side(a, b, p);
        if s == 0 && in_box(a, b, p) { return 0; }
        if (a.1 > p.1) != (b.1 > p.1) && (s > 0) == (b.1 > a.1) { inside = !inside; }
    }
    if inside { 1 } else { -1 }
}

// --- tests ---
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn cases() {
        assert!(intersect((0, 0), (4, 4), (0, 4), (4, 0)) && intersect((0, 0), (2, 2), (1, 1), (3, 3)) && intersect((0, 0), (2, 0), (2, 0), (2, 5)));
        assert!(!intersect((0, 0), (1, 1), (2, 2), (3, 3)) && !intersect((0, 0), (4, 0), (2, 1), (2, 5)) && !intersect((0, 0), (0, 0), (1, 0), (2, 0)));
        let mut l = vec![(0, 0), (4, 0), (4, 2), (2, 2), (2, 4), (0, 4)];
        for _ in 0..2 {
            assert_eq!([(1, 1), (3, 1), (3, 3), (2, 3), (0, 0), (-1, 2), (1, 3)].map(|p| point_in_polygon(&l, p)), [1, 1, -1, 0, 0, -1, 1]);
            l.reverse();
        }
    }
}
